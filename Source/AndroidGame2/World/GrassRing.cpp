#include "World/GrassRing.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/FPSCharacter.h"

// ------------------------------------------------------------------ rules

float FGrassPatchSpec::Density(float DistM) const
{
	if (DistM >= RadiusM || DistM < InnerM)
	{
		return 0.f;
	}
	if (DistM <= NearM)
	{
		return NearDensity;
	}
	return FMath::Lerp(NearDensity, FarDensity, (DistM - NearM) / (RadiusM - NearM));
}

float FGrassPatchSpec::ScaleAt(float DistM) const
{
	return FMath::Lerp(ScaleNear, ScaleFar, FMath::Clamp((DistM - NearM) / (RadiusM - NearM), 0.f, 1.f));
}

FIntPoint FGrassPatchSpec::CellOf(const FVector2D& WorldMetres) const
{
	return FIntPoint(FMath::FloorToInt(WorldMetres.X / CellM), FMath::FloorToInt(WorldMetres.Y / CellM));
}

float FGrassPatchSpec::ExpectedCount() const
{
	// Integrate density over the disc in 0.25 m rings.
	float Sum = 0.f;
	for (float R = 0.125f; R < RadiusM; R += 0.25f)
	{
		Sum += Density(R) * UE_TWO_PI * R * 0.25f;
	}
	return Sum;
}

FGrassPatchSpec FGrassRingRules::Spec()
{
	FGrassPatchSpec S;
	S.RadiusM = RadiusM;
	S.FadeM = FadeM;
	S.CellM = CellM;
	S.NearM = NearM;
	S.NearDensity = NearDensity;
	S.FarDensity = FarDensity;
	S.HeavyVariantM = HeavyVariantM;
	S.RebuildMoveM = RebuildMoveM;
	return S;
}

FGrassPatchSpec FGrassFarRules::Spec()
{
	FGrassPatchSpec S;
	S.RadiusM = RadiusM;
	S.InnerM = InnerM;
	S.FadeM = FadeM;
	S.CellM = CellM;
	S.NearM = InnerM;
	S.NearDensity = NearDensity;
	S.FarDensity = FarDensity;
	S.ScaleNear = 1.f;
	S.ScaleFar = 1.7f;
	S.RebuildMoveM = RebuildMoveM;
	return S;
}

// ------------------------------------------------------------------ component

const FName UGrassRingComponent::LayerTag(TEXT("GrassRing"));

UGrassRingComponent::UGrassRingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
	bTickInEditor = false;
}

void UGrassRingComponent::Init(USceneComponent* AttachTo, const TArray<UStaticMesh*>& Meshes, UMaterialInterface* InMaterial, FGrassCellGenerator InGenerator,
	const FGrassPatchSpec& InSpec, EGrassPatchMode InMode)
{
	Generator = MoveTemp(InGenerator);
	Spec = InSpec;
	Mode = InMode;
	UMaterialInterface* Mat = InMaterial;
	if (InMaterial)
	{
		// Sink the clumps near the edge of the patch (see M_Grass / M_GrassFar; FadeCenter follows the patch in Refresh).
		Material = UMaterialInstanceDynamic::Create(InMaterial, this);
		Material->SetScalarParameterValue(TEXT("FadeStart"), Spec.FadeStartM() * 100.f);
		Material->SetScalarParameterValue(TEXT("FadeEnd"), Spec.FadeEndM() * 100.f);
		Material->SetScalarParameterValue(TEXT("InStart"), FGrassFarRules::InStartM * 100.f);
		Material->SetScalarParameterValue(TEXT("InEnd"), FGrassFarRules::InEndM * 100.f);
		Mat = Material;
	}
	for (UStaticMesh* Mesh : Meshes)
	{
		UInstancedStaticMeshComponent* L = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		L->SetupAttachment(AttachTo);
		L->SetStaticMesh(Mesh);
		L->SetMaterial(0, Mat);
		L->SetMobility(EComponentMobility::Movable);
		L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		L->SetCastShadow(false);
		L->ComponentTags.Add(LayerTag);
		L->RegisterComponent();
		Layers.Add(L);
	}
	Scratch.SetNum(Layers.Num());
}

const TArray<FGrassCandidate>& UGrassRingComponent::GetCell(const FIntPoint& Cell)
{
	if (TArray<FGrassCandidate>* Found = Cache.Find(Cell))
	{
		return *Found;
	}
	if (Cache.Num() > 600)
	{
		Cache.Reset(); // walked far: forget old cells (they regenerate identically)
	}
	TArray<FGrassCandidate>& Out = Cache.Add(Cell);
	if (Generator)
	{
		Generator(Cell, Out);
	}
	return Out;
}

void UGrassRingComponent::Clear()
{
	if (bHasCenter || Visible > 0)
	{
		for (UInstancedStaticMeshComponent* L : Layers)
		{
			L->ClearInstances();
		}
	}
	bHasCenter = false;
	Visible = 0;
}

void UGrassRingComponent::SetDensityScale(float InScale)
{
	const float Clamped = FMath::Clamp(InScale, 0.f, 1.f);
	if (FMath::IsNearlyEqual(DensityScale, Clamped))
	{
		return;
	}
	DensityScale = Clamped;
	if (DensityScale <= 0.f)
	{
		const bool bHadCenter = bHasCenter;
		Clear();
		bHasCenter = bHadCenter; // remember the last centre so turning grass back on restores it immediately
	}
	else if (bHasCenter)
	{
		Refresh(LastCenter, true, LastSkip, LastSkipRadiusM);
	}
}

void UGrassRingComponent::SetReachesIn(bool bIn)
{
	const float Inner = bIn ? 0.f : FGrassFarRules::InnerM;
	if (Spec.InnerM == Inner)
	{
		return;
	}
	Spec.InnerM = Inner; // (the cached cells hold candidates for everywhere, the hole is only cut in Refresh)
	if (Material)
	{
		// Below zero: fully risen at every distance.
		Material->SetScalarParameterValue(TEXT("InStart"), bIn ? -200.f : FGrassFarRules::InStartM * 100.f);
		Material->SetScalarParameterValue(TEXT("InEnd"), bIn ? -100.f : FGrassFarRules::InEndM * 100.f);
	}
	if (bHasCenter && DensityScale > 0.f)
	{
		Refresh(LastCenter, true, LastSkip, LastSkipRadiusM);
	}
}

void UGrassRingComponent::Refresh(const FVector& Center, bool bForce, const FVector& SkipNear, float SkipRadiusM)
{
	if (Layers.Num() == 0)
	{
		return;
	}
	if (DensityScale <= 0.f)
	{
		Clear();
		LastCenter = Center;
		LastSkip = SkipNear;
		LastSkipRadiusM = SkipRadiusM;
		bHasCenter = true;
		return;
	}
	const float Move = Spec.RebuildMoveM * 100.f;
	if (!bForce && bHasCenter && FVector::DistSquared2D(Center, LastCenter) < FMath::Square(Move)
		&& (SkipRadiusM <= 0.f || FVector::DistSquared2D(SkipNear, LastSkip) < FMath::Square(Move)))
	{
		return;
	}
	bHasCenter = true;
	LastCenter = Center;
	LastSkip = SkipNear;
	LastSkipRadiusM = SkipRadiusM;
	for (TArray<FTransform>& T : Scratch)
	{
		T.Reset();
	}
	const FVector2D C(Center.X / 100.f, Center.Y / 100.f);
	const FVector2D Skip(SkipNear.X / 100.f, SkipNear.Y / 100.f);
	const float SkipSq = FMath::Square(SkipRadiusM);
	const float R = Spec.RadiusM;
	const FIntPoint Min = Spec.CellOf(C - FVector2D(R, R));
	const FIntPoint Max = Spec.CellOf(C + FVector2D(R, R));
	Visible = 0;
	for (int32 CY = Min.Y; CY <= Max.Y; ++CY)
	{
		for (int32 CX = Min.X; CX <= Max.X; ++CX)
		{
			for (const FGrassCandidate& G : GetCell(FIntPoint(CX, CY)))
			{
				const FVector2D P(G.Location.X / 100.f, G.Location.Y / 100.f);
				const float Dist = FVector2D::Distance(C, P);
				if (G.Keep >= Spec.KeepChance(Dist) * DensityScale || G.Variant >= Scratch.Num())
				{
					continue;
				}
				if (G.Variant == 0 && Dist > Spec.HeavyVariantM)
				{
					continue;
				}
				if (SkipSq > 0.f && FVector2D::DistSquared(P, Skip) < SkipSq)
				{
					continue;
				}
				Scratch[G.Variant].Add(FTransform(FRotator(0.f, G.Yaw, 0.f), G.Location, FVector(G.Scale * Spec.ScaleAt(Dist))));
				++Visible;
			}
		}
	}
	for (int32 i = 0; i < Layers.Num(); ++i)
	{
		Layers[i]->ClearInstances();
		Layers[i]->AddInstances(Scratch[i], false, true, false);
	}
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("FadeCenter"), FLinearColor(Center.X, Center.Y, Center.Z, 0.f));
	}
}

namespace GrassRingLocal
{
	/** At most one grass ring (3D near, 2D far, or sniper patch) rebuilds its ISM buffer on any single frame. */
	uint64 LastRebuildFrame = MAX_uint64;
}

void UGrassRingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (DensityScale <= 0.f)
	{
		return;
	}
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Cam)
	{
		return;
	}
	const FVector Eye = Cam->GetCameraLocation();
	// Further ahead of the player than behind (both the 3D patch and the 2D ring round it).
	const FVector Center = FGrassRingRules::PatchCenter(Eye, Cam->GetCameraRotation().Vector());
	const float MoveSq = FMath::Square(Spec.RebuildMoveM * 100.f);
	if (Mode == EGrassPatchMode::Camera)
	{
		const bool bNeedsRebuild = !bHasCenter || FVector::DistSquared2D(Center, LastCenter) >= MoveSq;
		if (bNeedsRebuild)
		{
			if (GrassRingLocal::LastRebuildFrame == GFrameCounter)
			{
				return; // another grass ring already rebuilt this frame; wait until next tick
			}
			GrassRingLocal::LastRebuildFrame = GFrameCounter;
			Refresh(Center);
		}
		return;
	}
	// Sniper patch: only while a scoped rifle is in hand, on the ground it points at (before and while aiming).
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || !Player->GetArsenal().GetSpec().bScope)
	{
		Clear();
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GrassScope), false, Player);
	const FVector End = Eye + Cam->GetCameraRotation().Vector() * FGrassRingRules::ScopeReachM * 100.f;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params)
		|| FVector::Dist2D(Hit.ImpactPoint, Center) < FGrassRingRules::AimSkipNearCameraM * 100.f)
	{
		Clear(); // sky, or close enough that the camera's own patch covers it
		return;
	}
	const bool bNeedsRebuild = !bHasCenter
		|| FVector::DistSquared2D(Hit.ImpactPoint, LastCenter) >= MoveSq
		|| FVector::DistSquared2D(Center, LastSkip) >= MoveSq;
	if (bNeedsRebuild)
	{
		if (GrassRingLocal::LastRebuildFrame == GFrameCounter)
		{
			return;
		}
		GrassRingLocal::LastRebuildFrame = GFrameCounter;
		Refresh(Hit.ImpactPoint, false, Center, FGrassRingRules::AimSkipNearCameraM);
	}
}
