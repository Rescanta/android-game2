#include "World/GrassRing.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/FPSCharacter.h"

// ------------------------------------------------------------------ rules

float FGrassRingRules::Density(float DistM)
{
	if (DistM >= RadiusM)
	{
		return 0.f;
	}
	if (DistM <= NearM)
	{
		return NearDensity;
	}
	return FMath::Lerp(NearDensity, FarDensity, (DistM - NearM) / (RadiusM - NearM));
}

float FGrassRingRules::ScaleAt(float DistM)
{
	return FMath::Lerp(1.f, 1.6f, FMath::Clamp((DistM - NearM) / (RadiusM - NearM), 0.f, 1.f));
}

FIntPoint FGrassRingRules::CellOf(const FVector2D& WorldMetres)
{
	return FIntPoint(FMath::FloorToInt(WorldMetres.X / CellM), FMath::FloorToInt(WorldMetres.Y / CellM));
}

float FGrassRingRules::ExpectedCount()
{
	// Integrate density over the disc in 0.25 m rings.
	float Sum = 0.f;
	for (float R = 0.125f; R < RadiusM; R += 0.25f)
	{
		Sum += Density(R) * UE_TWO_PI * R * 0.25f;
	}
	return Sum;
}

// ------------------------------------------------------------------ component

const FName UGrassRingComponent::LayerTag(TEXT("GrassRing"));

UGrassRingComponent::UGrassRingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
	bTickInEditor = false;
}

void UGrassRingComponent::Init(USceneComponent* AttachTo, const TArray<UStaticMesh*>& Meshes, UMaterialInterface* InMaterial, FGrassCellGenerator InGenerator)
{
	Generator = MoveTemp(InGenerator);
	UMaterialInterface* Mat = InMaterial;
	if (InMaterial)
	{
		// Sink the tufts near the edge of the patch (see M_Grass; FadeCenter follows the patch in Refresh).
		Material = UMaterialInstanceDynamic::Create(InMaterial, this);
		Material->SetScalarParameterValue(TEXT("FadeStart"), FGrassRingRules::FadeStartM * 100.f);
		Material->SetScalarParameterValue(TEXT("FadeEnd"), FGrassRingRules::FadeEndM * 100.f);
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

void UGrassRingComponent::Refresh(const FVector& Center, bool bForce)
{
	if (Layers.Num() == 0)
	{
		return;
	}
	if (!bForce && bHasCenter && FVector::DistSquared2D(Center, LastCenter) < FMath::Square(FGrassRingRules::RebuildMoveM * 100.f))
	{
		return;
	}
	bHasCenter = true;
	LastCenter = Center;
	for (TArray<FTransform>& T : Scratch)
	{
		T.Reset();
	}
	const FVector2D C(Center.X / 100.f, Center.Y / 100.f);
	const float R = FGrassRingRules::RadiusM;
	const FIntPoint Min = FGrassRingRules::CellOf(C - FVector2D(R, R));
	const FIntPoint Max = FGrassRingRules::CellOf(C + FVector2D(R, R));
	Visible = 0;
	for (int32 CY = Min.Y; CY <= Max.Y; ++CY)
	{
		for (int32 CX = Min.X; CX <= Max.X; ++CX)
		{
			for (const FGrassCandidate& G : GetCell(FIntPoint(CX, CY)))
			{
				const float Dist = FVector2D::Distance(C, FVector2D(G.Location.X, G.Location.Y) / 100.f);
				if (G.Keep >= FGrassRingRules::KeepChance(Dist) || G.Variant >= Scratch.Num())
				{
					continue;
				}
				if (G.Variant == 0 && Dist > FGrassRingRules::HeavyVariantM)
				{
					continue;
				}
				Scratch[G.Variant].Add(FTransform(FRotator(0.f, G.Yaw, 0.f), G.Location, FVector(G.Scale * FGrassRingRules::ScaleAt(Dist))));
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

FVector UGrassRingComponent::PickCenter(bool& bOutScoped) const
{
	bOutScoped = false;
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Cam)
	{
		return LastCenter;
	}
	const FVector Eye = Cam->GetCameraLocation();
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Player && Player->IsScoped())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GrassScope), false, Player);
		const FVector End = Eye + Cam->GetCameraRotation().Vector() * FGrassRingRules::ScopeReachM * 100.f;
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params))
		{
			bOutScoped = true;
			return Hit.ImpactPoint;
		}
	}
	return Eye;
}

void UGrassRingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	bool bScoped = false;
	const FVector Center = PickCenter(bScoped);
	// Entering/leaving the scope moves the patch at once (one rebuild), not after the usual distance.
	Refresh(Center, bScoped != bWasScoped);
	bWasScoped = bScoped;
}
