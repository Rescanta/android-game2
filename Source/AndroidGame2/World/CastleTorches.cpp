#include "World/CastleTorches.h"

#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace CastleTorchLocal
{
	// Matches T_Flame flipbook grid (8 columns x 4 rows = 32 seamless real fire frames).
	constexpr int32 Columns = 8;
	constexpr int32 Rows = 4;
	constexpr int32 Frames = Columns * Rows;

	FVector2D CellUV(int32 Frame, float U, float V)
	{
		const int32 F = ((Frame % Frames) + Frames) % Frames;
		constexpr float Pad = 0.015f;
		return FVector2D(
			(F % Columns + FMath::Lerp(Pad, 1.f - Pad, U)) / float(Columns),
			(F / Columns + FMath::Lerp(1.f - Pad, Pad, V)) / float(Rows));
	}

	float OrganicFlicker(float Time, float Phase)
	{
		return 0.5f * FMath::Sin(Time * 6.3f + Phase)
			+ 0.3f * FMath::Sin(Time * 13.7f + Phase * 2.13f)
			+ 0.2f * FMath::Sin(Time * 23.1f + Phase * 0.71f);
	}
}

UCastleFlameComponent::UCastleFlameComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UCastleFlameComponent::AddFlame(const FFlameEmitter& Emitter)
{
	Emitters.Add(Emitter);
}

void UCastleFlameComponent::AddFlickerLight(UPointLightComponent* Light, float BaseIntensity, float Phase)
{
	if (Light)
	{
		Lights.Add({ Light, BaseIntensity, Phase });
	}
}

void UCastleFlameComponent::BuildMesh()
{
	if (Emitters.Num() == 0 || Meshes.Num() > 0)
	{
		return;
	}
	UMaterialInterface* FireMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Flame.M_Flame"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!FireMat)
	{
		return;
	}

	TMap<FIntVector, int32> GroupAt;
	for (int32 i = 0; i < Emitters.Num(); ++i)
	{
		const FVector& P = Emitters[i].WorldPos;
		const FIntVector Key(FMath::FloorToInt(P.X / GroupCm), FMath::FloorToInt(P.Y / GroupCm), FMath::FloorToInt(P.Z / StoreyCm));
		const int32* Known = GroupAt.Find(Key);
		const int32 g = Known ? *Known : GroupAt.Add(Key, Groups.AddDefaulted());
		Groups[g].Flames.Add(i);
	}

	for (int32 g = 0; g < Groups.Num(); ++g)
	{
		FGroup& Group = Groups[g];
		FBox Box(ForceInit);
		for (int32 i : Group.Flames)
		{
			const FFlameEmitter& E = Emitters[i];
			Box += FBox(E.WorldPos - FVector(E.WidthCm, E.WidthCm, 0.f), E.WorldPos + FVector(E.WidthCm, E.WidthCm, E.HeightCm * 1.1f));
		}
		Group.Center = Box.GetCenter();
		Group.RadiusCm = Box.GetExtent().Size();

		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Mesh->SetupAttachment(this);
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);

		const int32 NumVerts = Group.Flames.Num() * 4;
		TArray<FVector> V, N;
		V.Init(FVector::ZeroVector, NumVerts);
		N.Init(FVector::UpVector, NumVerts);
		TArray<FVector2D> UV;
		UV.Init(FVector2D::ZeroVector, NumVerts);
		TArray<FLinearColor> C;
		C.Init(FLinearColor::White, NumVerts);
		TArray<int32> Tris;
		Tris.Reserve(Group.Flames.Num() * 6);
		for (int32 q = 0; q < NumVerts; q += 4)
		{
			Tris.Append({ q, q + 2, q + 1, q + 1, q + 2, q + 3 });
		}
		Mesh->CreateMeshSection_LinearColor(0, V, Tris, N, UV, UV, UV, UV, C, TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, FireMat);

		// Populate immediately facing the player spawn direction so frame 0 (and offscreen shots) always show upright flames.
		UpdateQuads(g, FVector(-5700.f, -3100.f, 220.f));
	}
}

bool UCastleFlameComponent::IsInView(const FVector& Center, float RadiusCm, const FVector& Eye, const FVector& Forward)
{
	const FVector To = Center - Eye;
	const float Dist = To.Size();
	if (Dist <= RadiusCm + AlwaysWithinCm)
	{
		return true;
	}
	const float Angle = FMath::Acos(FMath::Clamp(float(FVector::DotProduct(To / Dist, Forward)), -1.f, 1.f));
	return Angle - FMath::Asin(RadiusCm / Dist) <= FMath::DegreesToRadians(ViewHalfAngleDeg);
}

void UCastleFlameComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FVector Eye(-5700.f, -3100.f, 220.f);
	FVector Forward = FVector::ZeroVector;
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator Look;
			PC->GetPlayerViewPoint(Eye, Look);
			Forward = Look.Vector();
		}
	}
	Animate(DeltaTime, Eye, Forward);
}

void UCastleFlameComponent::Animate(float DeltaTime, const FVector& Eye, const FVector& Forward)
{
	Clock += FMath::Clamp(DeltaTime, 0.f, 0.05f);
	++FrameNumber;
	FlamesAnimated = 0;
	LightsAnimated = 0;
	const bool bAll = Forward.IsNearlyZero();

	// Subtle organic warm torchlight flicker on the room lights (gentle +/- 7% so walls stay cozy, never strobing).
	for (const FFlickerLight& L : Lights)
	{
		UPointLightComponent* Comp = L.Light.Get();
		if (Comp && (bAll || IsInView(Comp->GetComponentLocation(), Comp->AttenuationRadius, Eye, Forward)))
		{
			const float W = CastleTorchLocal::OrganicFlicker(Clock, L.Phase);
			Comp->SetIntensity(L.BaseIntensity * (1.f + 0.07f * W));
			++LightsAnimated;
		}
	}

	for (int32 g = 0; g < Meshes.Num(); ++g)
	{
		const FGroup& Group = Groups[g];
		if (!bAll)
		{
			if (!IsInView(Group.Center, Group.RadiusCm, Eye, Forward))
			{
				continue;
			}
			// In that direction but not drawn lately = behind walls: seldom, taking turns (so it is never far out of date when it comes into view).
			const bool bNear = FVector::Dist(Group.Center, Eye) <= Group.RadiusCm + AlwaysWithinCm;
			if (!bNear && !Meshes[g]->WasRecentlyRendered(0.25f) && (FrameNumber + g) % HiddenEvery != 0)
			{
				continue;
			}
		}
		UpdateQuads(g, Eye);
		FlamesAnimated += Group.Flames.Num();
	}
}

void UCastleFlameComponent::UpdateQuads(int32 GroupIndex, const FVector& Eye)
{
	using namespace CastleTorchLocal;
	const TArray<int32>& Flames = Groups[GroupIndex].Flames;
	const int32 Count = Flames.Num();
	const int32 NumVerts = Count * 4;

	TArray<FVector> V, N;
	V.SetNumUninitialized(NumVerts);
	N.SetNumUninitialized(NumVerts);
	TArray<FVector2D> UV0, UV1;
	UV0.SetNumUninitialized(NumVerts);
	UV1.SetNumUninitialized(NumVerts);
	TArray<FLinearColor> Col;
	Col.SetNumUninitialized(NumVerts);

	const TArray<FVector2D> EmptyUV;
	const TArray<FProcMeshTangent> EmptyTan;

	for (int32 q = 0; q < Count; ++q)
	{
		const int32 i = Flames[q];
		const FFlameEmitter& E = Emitters[i];
		// Cylindrical billboard: stays upright (+Z) while always facing the camera horizontally.
		FVector ToEye = Eye - E.WorldPos;
		ToEye.Z = 0.f;
		const FVector Forward = ToEye.IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : ToEye.GetSafeNormal();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();

		const float Flicker = OrganicFlicker(Clock, E.Phase);
		const float HalfW = E.WidthCm * (0.5f + 0.04f * Flicker);
		const float Tall = E.HeightCm * (1.0f + 0.09f * Flicker);
		const float Sway = E.WidthCm * 0.11f * FMath::Sin(Clock * 5.2f + E.Phase * 1.7f);

		const FVector Base = E.WorldPos;
		const FVector Tip = Base + FVector(0.f, 0.f, Tall) + Right * Sway;
		const FVector Side = Right * HalfW;

		const float RawFrame = Clock * E.Speed + E.Phase * 7.3f;
		const int32 F0 = FMath::FloorToInt(RawFrame);
		const float Frac = RawFrame - float(F0);
		const bool bMirror = (i & 1) != 0;
		const float U0 = bMirror ? 1.f : 0.f;
		const float U1 = bMirror ? 0.f : 1.f;

		// M_Flame vertex color channels: R = blend to next frame, G = heat tint, A = brightness/strength.
		const FLinearColor VC(Frac, FMath::Clamp(E.Hot + 0.06f * Flicker, 0.1f, 1.f), 0.f, E.Strength);

		const int32 BaseV = q * 4;
		V[BaseV + 0] = Base - Side;
		V[BaseV + 1] = Base + Side;
		V[BaseV + 2] = Tip - Side;
		V[BaseV + 3] = Tip + Side;

		N[BaseV + 0] = Forward;
		N[BaseV + 1] = Forward;
		N[BaseV + 2] = Forward;
		N[BaseV + 3] = Forward;

		UV0[BaseV + 0] = CellUV(F0, U0, 0.f);
		UV0[BaseV + 1] = CellUV(F0, U1, 0.f);
		UV0[BaseV + 2] = CellUV(F0, U0, 1.f);
		UV0[BaseV + 3] = CellUV(F0, U1, 1.f);

		UV1[BaseV + 0] = CellUV(F0 + 1, U0, 0.f);
		UV1[BaseV + 1] = CellUV(F0 + 1, U1, 0.f);
		UV1[BaseV + 2] = CellUV(F0 + 1, U0, 1.f);
		UV1[BaseV + 3] = CellUV(F0 + 1, U1, 1.f);

		Col[BaseV + 0] = VC;
		Col[BaseV + 1] = VC;
		Col[BaseV + 2] = VC;
		Col[BaseV + 3] = VC;
	}

	Meshes[GroupIndex]->UpdateMeshSection_LinearColor(0, V, N, UV0, UV1, EmptyUV, EmptyUV, Col, EmptyTan);
}
