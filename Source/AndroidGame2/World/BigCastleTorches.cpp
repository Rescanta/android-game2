#include "World/BigCastleTorches.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace BigCastleTorchLocal
{
	constexpr float CM = 100.f;
	constexpr int32 Columns = 8;
	constexpr int32 Rows = 4;
	constexpr int32 Frames = Columns * Rows;

	FVector2D FlipCorner(int32 Frame, float U, float V)
	{
		const int32 F = ((Frame % Frames) + Frames) % Frames;
		constexpr float Edge = 0.015f;
		return FVector2D(
			(F % Columns + FMath::Lerp(Edge, 1.f - Edge, U)) / float(Columns),
			(F / Columns + FMath::Lerp(1.f - Edge, Edge, V)) / float(Rows));
	}

	float FlickerWave(float Time, uint32 Seed)
	{
		const float S = float(Seed % 97) * 0.73f;
		const float A = FMath::Sin(Time * 6.4f + S);
		const float B = FMath::Sin(Time * 11.7f + S * 1.9f) * 0.55f;
		const float C = FMath::Sin(Time * 19.3f + S * 3.1f) * 0.25f;
		return (A + B + C) / 1.8f; // [-1 .. +1]
	}
}

UBigCastleTorchesComponent::UBigCastleTorchesComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UBigCastleTorchesComponent::Setup(const FVector& InOriginCm, const TArray<BigCastleLayout::FTorchSpec>& InTorches)
{
	using namespace BigCastleTorchLocal;
	OriginCm = InOriginCm;
	Torches = InTorches;
	FlameNodes.Reset();

	// Build flame quad descriptors for every wall sconce, iron brazier, hanging fire cage, and hearth.
	for (const BigCastleLayout::FTorchSpec& T : Torches)
	{
		const FVector Base = OriginCm + T.PosM * CM;
		FRandomStream Rng(T.Seed * 7919u + 17u);
		if (T.Kind == BigCastleLayout::ETorchKind::WallSconce)
		{
			// Main dancing flame + offset lick so every sconce feels lush and alive.
			FlameNodes.Add({ Base + FVector(0.f, 0.f, 4.f), 58.f * T.FlameScale, 36.f * T.FlameScale, Rng.FRandRange(0.f, 32.f), Rng.FRandRange(21.f, 27.f), 0.92f, 1.0f, false });
			FlameNodes.Add({ Base + FVector(Rng.FRandRange(-4.f, 4.f), Rng.FRandRange(-4.f, 4.f), 12.f), 42.f * T.FlameScale, 26.f * T.FlameScale, Rng.FRandRange(0.f, 32.f), Rng.FRandRange(24.f, 30.f), 0.78f, 0.85f, true });
		}
		else if (T.Kind == BigCastleLayout::ETorchKind::Brazier || T.Kind == BigCastleLayout::ETorchKind::HangingCage)
		{
			// Central roaring plume + 3 ring tongues inside the iron brazier bowl.
			FlameNodes.Add({ Base + FVector(0.f, 0.f, 6.f), 96.f * T.FlameScale, 60.f * T.FlameScale, Rng.FRandRange(0.f, 32.f), Rng.FRandRange(20.f, 25.f), 0.95f, 1.0f, false });
			for (int32 k = 0; k < 3; ++k)
			{
				const float Ang = UE_TWO_PI * (float(k) / 3.f) + Rng.FRandRange(0.f, 0.5f);
				const float Rad = 17.f * T.FlameScale;
				FlameNodes.Add({ Base + FVector(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 2.f), 68.f * T.FlameScale, 44.f * T.FlameScale, Rng.FRandRange(0.f, 32.f), Rng.FRandRange(22.f, 28.f), 0.80f, 0.90f, (k & 1) != 0 });
			}
		}
		else // HearthFire
		{
			// Wide roaring medieval fireplace fire across burning logs.
			for (int32 k = -2; k <= 2; ++k)
			{
				const float Off = float(k) * 32.f;
				const float Tall = (k == 0 ? 128.f : (FMath::Abs(k) == 1 ? 105.f : 82.f));
				FlameNodes.Add({ Base + FVector(Off * 0.45f, Off * 0.75f, 2.f), Tall, Tall * 0.65f, Rng.FRandRange(0.f, 32.f), Rng.FRandRange(20.f, 27.f), 0.92f - FMath::Abs(k) * 0.08f, 1.0f, (k & 1) != 0 });
			}
		}
	}

	// Single dynamic procedural mesh using existing cooked M_Flame (0 extra textures).
	if (UMaterialInterface* FireMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Flame.M_Flame"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		FlameMesh = NewObject<UProceduralMeshComponent>(GetOwner(), TEXT("BigCastleFlames"), RF_Transient);
		FlameMesh->SetupAttachment(this);
		FlameMesh->SetUsingAbsoluteLocation(true);
		FlameMesh->SetUsingAbsoluteRotation(true);
		FlameMesh->SetUsingAbsoluteScale(true);
		FlameMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FlameMesh->SetGenerateOverlapEvents(false);
		FlameMesh->SetCastShadow(false);
		FlameMesh->RegisterComponent();

		const int32 N = MaxFlameQuads * 4;
		TArray<FVector> V, Normals;
		V.Init(FVector::ZeroVector, N);
		Normals.Init(FVector::UpVector, N);
		TArray<FVector2D> UV;
		UV.Init(FVector2D::ZeroVector, N);
		TArray<FLinearColor> Colors;
		Colors.Init(FLinearColor(0.f, 0.f, 0.f, 0.f), N);
		TArray<int32> Tris;
		Tris.Reserve(MaxFlameQuads * 6);
		for (int32 q = 0; q < N; q += 4)
		{
			Tris.Append({ q, q + 2, q + 1, q + 1, q + 2, q + 3 });
		}
		FlameMesh->CreateMeshSection_LinearColor(0, V, Tris, Normals, UV, UV, UV, UV, Colors, TArray<FProcMeshTangent>(), false);
		FlameMesh->SetMaterial(0, FireMat);
	}

	// Mobile-safe pool of 16 movable warm flickering PointLightComponents on default lighting channel 0
	// (UE 5.9 Mobile ES3.1 forward shading applies movable point lights on channel 0!).
	LightPool.Reset();
	LightPool.Reserve(LightPoolSize);
	for (int32 i = 0; i < LightPoolSize; ++i)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(GetOwner(), *FString::Printf(TEXT("BigCastleTorchLight_%d"), i), RF_Transient);
		L->SetupAttachment(this);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(120.f);
		L->SetAttenuationRadius(1800.f);
		L->SetLightColor(FLinearColor(1.0f, 0.58f, 0.22f));
		L->SetCastShadows(false);
		L->SetLightingChannels(true, false, false);
		L->RegisterComponent();
		LightPool.Add(L);
	}

	// Initial lighting & flame pass centered on the player spawn so frame 0 is already warmly lit.
	const FVector SpawnEye = OriginCm + FVector(BigCastleLayout::PlayerSpawnXY().X * CM, BigCastleLayout::PlayerSpawnXY().Y * CM, 175.f);
	UpdateForView(SpawnEye, 0.016f);
}

void UBigCastleTorchesComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace BigCastleTorchLocal;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FVector Eye = OriginCm + FVector(BigCastleLayout::PlayerSpawnXY().X * CM, BigCastleLayout::PlayerSpawnXY().Y * CM, 175.f);
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(World, 0))
		{
			Eye = Cam->GetCameraLocation();
		}
		else if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* P = PC->GetPawn())
			{
				Eye = P->GetActorLocation() + FVector(0.f, 0.f, 66.f);
			}
		}
	}
	UpdateForView(Eye, DeltaTime);
}

void UBigCastleTorchesComponent::UpdateForView(const FVector& EyeWorldCm, float DeltaSeconds)
{
	using namespace BigCastleTorchLocal;
	Clock += FMath::Clamp(DeltaSeconds, 0.f, 0.1f);

	// 1. Dynamically assign the 16 pooled point lights to the 16 closest torches around the camera,
	//    strongly preferring torches on the same storey (weighted Z delta) so Floor 1 lights never steal Floor 2 slots!
	if (LightPool.Num() > 0 && Torches.Num() > 0)
	{
		struct FTorchDist { int32 Index; float SortSq; float TrueDistSq; };
		TArray<FTorchDist> Ranked;
		Ranked.Reserve(Torches.Num());
		for (int32 i = 0; i < Torches.Num(); ++i)
		{
			const FVector Pos = OriginCm + Torches[i].PosM * CM;
			const FVector D = Pos - EyeWorldCm;
			const float TrueSq = float(D.SizeSquared());
			const float WeightedZ = float(D.Z) * 3.2f;
			const float SortSq = float(D.X * D.X + D.Y * D.Y) + WeightedZ * WeightedZ;
			Ranked.Add({ i, SortSq, TrueSq });
		}
		const int32 ActiveCount = FMath::Min(LightPool.Num(), Ranked.Num());
		Ranked.Sort([](const FTorchDist& A, const FTorchDist& B) { return A.SortSq < B.SortSq; });

		// Every light has faded out by the time its torch is as far away as the first one that gets none: they change places
		// unseen (at full strength the walls lit up and went dark at once, about twice for every metre walked).
		const float OutOfTurn = ActiveCount < Ranked.Num() ? FMath::Sqrt(Ranked[ActiveCount].SortSq) : UE_BIG_NUMBER;
		const float FadeBand = FMath::Clamp(OutOfTurn * 0.4f, 1.f, 4.f * CM);

		for (int32 slot = 0; slot < LightPool.Num(); ++slot)
		{
			UPointLightComponent* Light = LightPool[slot];
			if (!IsValid(Light))
			{
				continue;
			}
			if (slot >= ActiveCount)
			{
				Light->SetVisibility(false);
				continue;
			}
			const BigCastleLayout::FTorchSpec& T = Torches[Ranked[slot].Index];
			const float DistM = FMath::Sqrt(Ranked[slot].TrueDistSq) / CM;
			// Smooth outer distance fade so lights never pop noticeably as you move down long galleries.
			const float DistFade = FMath::Clamp(1.f - (DistM - 38.f) / 14.f, 0.f, 1.f);
			const float TurnFade = FMath::SmoothStep(0.f, 1.f, (OutOfTurn - FMath::Sqrt(Ranked[slot].SortSq)) / FadeBand);
			const float Wave = FlickerWave(Clock, T.Seed);
			const float Flicker = 1.f + 0.14f * Wave;
			const FVector LightPos = OriginCm + T.PosM * CM + FVector(T.WallOut.X * 55.f, T.WallOut.Y * 55.f, 52.f);

			Light->SetWorldLocation(LightPos);
			Light->SetAttenuationRadius((T.LightRadiusM - 1.5f) * CM);
			// Physically balanced warm medieval torchlight pools (real mobile ES3.1 point lights at EV100 = 0.85):
			// rich amber-orange fireglow (~18-36 cd) that highlights carved stone without blowing out to white!
			Light->SetIntensity(T.LightIntensity * 0.26f * Flicker * DistFade * TurnFade);
			Light->SetVisibility(DistFade * TurnFade > 0.f); // (a dark one would still cost the phone its pixels)
			Light->SetLightColor(FLinearColor(1.0f, 0.44f + 0.06f * Wave, 0.11f + 0.04f * Wave));
		}
	}

	// 2. Update the single M_Flame procedural mesh with the closest animated billboarded flames (sorted far -> near).
	if (!IsValid(FlameMesh) || FlameNodes.Num() == 0)
	{
		return;
	}
	struct FQuadSort { int32 Index; float DistSq; };
	TArray<FQuadSort> Visible;
	Visible.Reserve(FlameNodes.Num());
	constexpr float MaxViewDistSq = (72.f * CM) * (72.f * CM);
	for (int32 i = 0; i < FlameNodes.Num(); ++i)
	{
		const FVector D = FlameNodes[i].BaseWorldCm - EyeWorldCm;
		if (FMath::Abs(D.Z) > 5.5f * CM)
		{
			continue; // skip flames sealed behind another storey's stone floor slab
		}
		const float DSq = float(D.SizeSquared());
		if (DSq <= MaxViewDistSq)
		{
			Visible.Add({ i, DSq });
		}
	}
	Visible.Sort([](const FQuadSort& A, const FQuadSort& B) { return A.DistSq < B.DistSq; });
	if (Visible.Num() > MaxFlameQuads)
	{
		Visible.SetNum(MaxFlameQuads);
	}
	// Back-to-front draw order for clean alpha-composite overlap.
	Algo::Reverse(Visible);

	const int32 N = MaxFlameQuads * 4;
	TArray<FVector> V;
	V.Init(FVector::ZeroVector, N);
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, N);
	TArray<FVector2D> UV0, UV1;
	UV0.Init(FVector2D::ZeroVector, N);
	UV1.Init(FVector2D::ZeroVector, N);
	TArray<FLinearColor> Colors;
	Colors.Init(FLinearColor(0.f, 0.f, 0.f, 0.f), N);

	const FVector MeshOrigin = EyeWorldCm;
	for (int32 q = 0; q < Visible.Num(); ++q)
	{
		const FFlameNode& Node = FlameNodes[Visible[q].Index];
		const float Sway = FMath::Sin(Clock * 5.2f + Node.Phase * 2.1f);
		const float Stretch = 1.f + 0.13f * FMath::Sin(Clock * 8.7f + Node.Phase);
		const float Tall = Node.TallCm * Stretch;
		const float HalfW = Node.WidthCm * 0.5f;

		const FVector Mid = Node.BaseWorldCm + FVector(0.f, 0.f, Tall * 0.5f);
		FVector ToCam = (EyeWorldCm - Mid);
		ToCam.Z = 0.f;
		const FVector Forward = ToCam.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
		const FVector TipDir = (FVector::UpVector + Right * (Sway * 0.11f)).GetSafeNormal();

		const FVector BaseLocal = Node.BaseWorldCm - MeshOrigin;
		const float FrameF = Node.Phase + Clock * Node.Speed;
		const int32 F0 = FMath::FloorToInt32(FrameF);
		const float Frac = FrameF - float(F0);
		const float NearFade = FMath::Clamp((FMath::Sqrt(Visible[q].DistSq) - 40.f) / 90.f, 0.f, 1.f);
		const FLinearColor Col(Frac, Node.Hot, 0.f, Node.Strength * NearFade);

		for (int32 c = 0; c < 4; ++c)
		{
			const float U = (c & 1) ? 1.f : 0.f;
			const float T = (c & 2) ? 1.f : 0.f;
			V[q * 4 + c] = BaseLocal + TipDir * (Tall * T) + Right * ((U * 2.f - 1.f) * HalfW);
			UV0[q * 4 + c] = FlipCorner(F0, Node.bMirror ? 1.f - U : U, T);
			UV1[q * 4 + c] = FlipCorner(F0 + 1, Node.bMirror ? 1.f - U : U, T);
			Colors[q * 4 + c] = Col;
		}
	}
	FlameMesh->SetWorldLocation(MeshOrigin);
	FlameMesh->UpdateMeshSection_LinearColor(0, V, Normals, UV0, UV1, TArray<FVector2D>(), TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
}
