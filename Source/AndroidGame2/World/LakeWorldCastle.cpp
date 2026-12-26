// Castle Defence: full 3D hilltop medieval citadel built procedurally at load time from CastleLayout.
// Warm honeyed ashlar limestone walls, pale carved alabaster arches/quoins/columns, deep charcoal-slate
// cliff foundations, sunlit shadowed courtyard flagstones, central octagonal turquoise fountain, pink-blossom
// garden parterres, vaulted enterable Great Hall, sweeping stone staircases, 360-degree walkable ramparts,
// high sniper watchtowers crowned by royal slate-blue flared spires & gleaming gold finials, billowing
// crimson & cobalt heraldic banners, and an open North Sky-Terrace overlooking a 3D alpine valley & mountain lake.

#include "World/LakeWorld.h"
#include "Enemy/EnemyBase.h"
#include "World/CastleLayout.h"
#include "World/TreeImpostors.h"
#include "World/FountainJets.h"
#include "Audio/GameAudio.h"
#include "Player/ShotEffects.h"
#include "Player/FPSCharacter.h"
#include "Game/CastleSurvivalRules.h"

#include "Components/BoxComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogCastleWorld, Log, All);

namespace CastleBuildLocal
{
	constexpr float CM = 100.f; // metres -> cm (unique name for UE unity builds)

	inline FQuat YawQ(float Degrees)
	{
		return FQuat(FVector::UpVector, FMath::DegreesToRadians(Degrees));
	}

	/** Builds a clean flat-capped regular N-gon prism (vertical walls + top cap, zero z-fighting) as a PMC. */
	UProceduralMeshComponent* AddPrism(AActor* Owner, USceneComponent* Root, const FVector& CenterCm, float RadiusCm,
		float Z0Cm, float Z1Cm, int32 Sides, UMaterialInterface* Mat, bool bCollide, float AngleOffsetRad = 0.f)
	{
		TArray<FVector> V, N;
		TArray<FVector2D> UV;
		TArray<int32> T;
		// Side quads (flat-shaded per face for crisp octagonal/polygonal light catching).
		// Continuous cylindrical UVs: integer tiles around the circumference (~4.8 m per tile) and matching 1:1 vertical scale
		// so the golden stone lion relief wraps cleanly around towers at the same scale as the walls.
		const float CircumferenceCm = UE_TWO_PI * RadiusCm;
		const float TilesAround = static_cast<float>(FMath::Max(2, FMath::RoundToInt(CircumferenceCm / 480.f)));
		const float TileSizeCm = CircumferenceCm / TilesAround;
		const float V0 = -Z0Cm / TileSizeCm;
		const float V1 = -Z1Cm / TileSizeCm;
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A0 = UE_TWO_PI * i / Sides + AngleOffsetRad;
			const float A1 = UE_TWO_PI * (i + 1) / Sides + AngleOffsetRad;
			const FVector P0(CenterCm.X + FMath::Cos(A0) * RadiusCm, CenterCm.Y + FMath::Sin(A0) * RadiusCm, Z0Cm);
			const FVector P1(CenterCm.X + FMath::Cos(A1) * RadiusCm, CenterCm.Y + FMath::Sin(A1) * RadiusCm, Z0Cm);
			const FVector P2(P0.X, P0.Y, Z1Cm);
			const FVector P3(P1.X, P1.Y, Z1Cm);
			const float AMid = (A0 + A1) * 0.5f;
			const FVector Out(FMath::Cos(AMid), FMath::Sin(AMid), 0.f);
			const float U0 = TilesAround * static_cast<float>(Sides - i) / Sides;
			const float U1 = TilesAround * static_cast<float>(Sides - i - 1) / Sides;
			const int32 Base = V.Num();
			V.Append({ P0, P1, P2, P3 });
			N.Append({ Out, Out, Out, Out });
			UV.Append({ FVector2D(U0, V0), FVector2D(U1, V0), FVector2D(U0, V1), FVector2D(U1, V1) });
			T.Append({ Base, Base + 2, Base + 1, Base + 1, Base + 2, Base + 3 });
		}
		// Top cap (+Z facing up).
		const int32 TopCenter = V.Num();
		V.Add(FVector(CenterCm.X, CenterCm.Y, Z1Cm));
		N.Add(FVector::UpVector);
		UV.Add(FVector2D(0.5f, 0.5f));
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A = UE_TWO_PI * i / Sides + AngleOffsetRad;
			V.Add(FVector(CenterCm.X + FMath::Cos(A) * RadiusCm, CenterCm.Y + FMath::Sin(A) * RadiusCm, Z1Cm));
			N.Add(FVector::UpVector);
			UV.Add(FVector2D(0.5f + 0.5f * FMath::Cos(A), 0.5f + 0.5f * FMath::Sin(A)));
		}
		for (int32 i = 0; i < Sides; ++i)
		{
			const int32 A = TopCenter + 1 + i;
			const int32 B = TopCenter + 1 + (i + 1) % Sides;
			// Upward winding in Unreal (+Z): (Center, B, A).
			T.Append({ TopCenter, B, A });
		}
		// Bottom cap (-Z facing down) so overhanging tower decks and cornices are solid when viewed from below.
		const int32 BotCenter = V.Num();
		V.Add(FVector(CenterCm.X, CenterCm.Y, Z0Cm));
		N.Add(FVector::DownVector);
		UV.Add(FVector2D(0.5f, 0.5f));
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A = UE_TWO_PI * i / Sides + AngleOffsetRad;
			V.Add(FVector(CenterCm.X + FMath::Cos(A) * RadiusCm, CenterCm.Y + FMath::Sin(A) * RadiusCm, Z0Cm));
			N.Add(FVector::DownVector);
			UV.Add(FVector2D(0.5f + 0.5f * FMath::Cos(A), 0.5f + 0.5f * FMath::Sin(A)));
		}
		for (int32 i = 0; i < Sides; ++i)
		{
			const int32 A = BotCenter + 1 + i;
			const int32 B = BotCenter + 1 + (i + 1) % Sides;
			// Downward winding in Unreal (-Z): (Center, A, B).
			T.Append({ BotCenter, A, B });
		}
		UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
		PMC->SetupAttachment(Root);
		PMC->bUseAsyncCooking = false;
		PMC->SetMobility(EComponentMobility::Static);
		if (bCollide)
		{
			PMC->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		}
		else
		{
			PMC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		PMC->CreateMeshSection(0, V, T, N, UV, TArray<FColor>(), TArray<FProcMeshTangent>(), bCollide);
		if (Mat)
		{
			PMC->SetMaterial(0, Mat);
		}
		PMC->RegisterComponent();
		return PMC;
	}

	/** Flat rectangular grass slab with black vertex colour so M_Terrain renders pure Grass (T_CastleGrass), not gravel/dirt/path. */
	UProceduralMeshComponent* AddGrassSlab(AActor* Owner, USceneComponent* Root, const FVector& OriginCm,
		float X0M, float X1M, float Y0M, float Y1M, float ZTopM, UMaterialInterface* Mat)
	{
		const float X0 = OriginCm.X + X0M * CM, X1 = OriginCm.X + X1M * CM;
		const float Y0 = OriginCm.Y + Y0M * CM, Y1 = OriginCm.Y + Y1M * CM;
		const float Z = OriginCm.Z + ZTopM * CM;
		const TArray<FVector> V = { { X0, Y0, Z }, { X1, Y0, Z }, { X0, Y1, Z }, { X1, Y1, Z } };
		const TArray<FVector> N = { FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector };
		const TArray<FVector2D> UV = { { X0M / 2.5f, Y0M / 2.5f }, { X1M / 2.5f, Y0M / 2.5f }, { X0M / 2.5f, Y1M / 2.5f }, { X1M / 2.5f, Y1M / 2.5f } };
		const TArray<FColor> C = { FColor(0, 0, 0, 255), FColor(0, 0, 0, 255), FColor(0, 0, 0, 255), FColor(0, 0, 0, 255) };
		const TArray<int32> T = { 0, 2, 1, 1, 2, 3 };
		UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
		PMC->SetupAttachment(Root);
		PMC->bUseAsyncCooking = false;
		PMC->SetMobility(EComponentMobility::Static);
		PMC->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		PMC->CreateMeshSection(0, V, T, N, UV, C, TArray<FProcMeshTangent>(), true);
		if (Mat)
		{
			PMC->SetMaterial(0, Mat);
		}
		PMC->RegisterComponent();
		return PMC;
	}

	/**
	 * A whole flight of steps as one mesh: risers, sides, back (and vaulted underside) in Stone, treads in Tread. The big side
	 * that faces away from the middle of the castle is in Away (the user's photo of a field stone wall); the grand stairs in the
	 * very middle have no such side.
	 */
	UProceduralMeshComponent* AddFlight(AActor* Owner, USceneComponent* Root, const FVector& OriginCm, const CastleLayout::FStairFlight& S,
		UMaterialInterface* Stone, UMaterialInterface* Tread, UMaterialInterface* Away, bool bIndoors, bool bVaulted = false)
	{
		struct FSection
		{
			TArray<FVector> V, N;
			TArray<int32> T;
			void Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Normal) // A-B-C-D round the edge
			{
				const int32 i = V.Num();
				V.Append({ A, B, C, D });
				N.Append({ Normal, Normal, Normal, Normal });
				// Unreal's front face: clockwise seen from outside.
				if ((FVector::CrossProduct(B - A, C - A) | Normal) > 0.f)
				{
					T.Append({ i, i + 2, i + 1, i, i + 3, i + 2 });
				}
				else
				{
					T.Append({ i, i + 1, i + 2, i, i + 2, i + 3 });
				}
			}
		};
		FSection Body, Top, Outer;
		const FVector2D Dir = (S.EndXY - S.StartXY).GetSafeNormal();
		const FVector2D Side(-Dir.Y, Dir.X);
		const float Run = S.TreadDepth(), Rise = S.RiserHeight(), Base = S.StartZ - 0.15f;
		auto At = [&](float Along, float Across, float Z) { return OriginCm + FVector(S.StartXY + Dir * Along + Side * Across, Z) * CM; };
		const float W = S.Width * 0.5f;
		const float OffMiddle = FVector2D::DotProduct((S.StartXY + S.EndXY) * 0.5f, Side);
		// The top step of the upper flights reaches a little into the landing's floor: just below it, or the two flicker.
		const float TopZ = S.EndZ - (S.bLower ? 0.f : 0.015f);
		for (int32 i = 0; i < S.Steps; ++i)
		{
			const float X0 = i * Run, X1 = X0 + Run, Z0 = S.StartZ + i * Rise;
			const float Z1 = i == S.Steps - 1 ? TopZ : Z0 + Rise;
			const float StepBase = bVaulted ? FMath::Max(S.StartZ, Z1 - 0.65f) : Base;
			Body.Quad(At(X0, -W, i ? Z0 : StepBase), At(X0, W, i ? Z0 : StepBase), At(X0, W, Z1), At(X0, -W, Z1), FVector(-Dir, 0.f));
			Top.Quad(At(X0, -W, Z1), At(X0, W, Z1), At(X1, W, Z1), At(X1, -W, Z1), FVector::UpVector);
			for (const float LR : { -1.f, 1.f })
			{
				(OffMiddle * LR > 0.5f ? Outer : Body).Quad(At(X0, LR * W, StepBase), At(X1, LR * W, StepBase), At(X1, LR * W, Z1), At(X0, LR * W, Z1), FVector(Side * LR, 0.f));
			}
			if (bVaulted)
			{
				Body.Quad(At(X0, -W, StepBase), At(X1, -W, StepBase), At(X1, W, StepBase), At(X0, W, StepBase), FVector::DownVector);
				if (i > 0)
				{
					const float PrevBase = FMath::Max(S.StartZ, Z0 - 0.65f);
					if (StepBase > PrevBase + 0.001f)
					{
						Body.Quad(At(X0, -W, PrevBase), At(X0, W, PrevBase), At(X0, W, StepBase), At(X0, -W, StepBase), FVector(Dir, 0.f));
					}
				}
			}
		}
		const float EndBase = bVaulted ? FMath::Max(S.StartZ, S.EndZ - 0.65f) : Base;
		Body.Quad(At(S.Steps * Run, -W, EndBase), At(S.Steps * Run, W, EndBase), At(S.Steps * Run, W, TopZ), At(S.Steps * Run, -W, TopZ), FVector(Dir, 0.f));
		UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
		PMC->SetupAttachment(Root);
		PMC->bUseAsyncCooking = false;
		PMC->SetMobility(EComponentMobility::Static);
		PMC->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		PMC->SetLightingChannels(!bIndoors, bIndoors, false); // see ALakeWorld::Shade
		PMC->CreateMeshSection(0, Body.V, Body.T, Body.N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		PMC->CreateMeshSection(1, Top.V, Top.T, Top.N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		PMC->SetMaterial(0, Stone);
		PMC->SetMaterial(1, Tread);
		if (Outer.V.Num() > 0)
		{
			PMC->CreateMeshSection(2, Outer.V, Outer.T, Outer.N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
			PMC->SetMaterial(2, Away);
		}
		PMC->ComponentTags.Add(TEXT("CastleStair"));
		PMC->RegisterComponent();
		return PMC;
	}

	/**
	 * A flight's handrail on one side (LR -1 / 1): one sloping wall in the user's field stone, from below the steps' edge (or the
	 * floor) to RailTopM above it all the way, so no gap is left beside the steps. It reaches 1 cm into them.
	 */
	UProceduralMeshComponent* AddHandrail(AActor* Owner, USceneComponent* Root, const FVector& OriginCm, const CastleLayout::FStairFlight& S,
		float LR, float Thick, float PastEnds, UMaterialInterface* Mat, bool bIndoors)
	{
		constexpr float RailTopM = 1.05f, BelowM = 0.45f, IntoStepsM = 0.01f, IntoFloorM = 0.1f;
		const FVector2D Dir = (S.EndXY - S.StartXY).GetSafeNormal();
		const FVector2D Side = FVector2D(-Dir.Y, Dir.X) * LR;
		const float Run = FVector2D::Distance(S.StartXY, S.EndXY), Slope = (S.EndZ - S.StartZ) / Run;
		const float In = S.Width * 0.5f - IntoStepsM, Out = S.Width * 0.5f + Thick;
		// The outline seen from the side: along the flight, height.
		const float FloorZ = S.StartZ - IntoFloorM, X0 = -PastEnds, X1 = Run + PastEnds;
		const float XFoot = (BelowM - IntoFloorM) / Slope; // where the lower edge leaves the floor
		const FVector2D Outline[] = { { X0, FloorZ }, { XFoot, FloorZ }, { X1, S.StartZ + X1 * Slope - BelowM },
			{ X1, S.StartZ + X1 * Slope + RailTopM }, { X0, S.StartZ + X0 * Slope + RailTopM } };
		constexpr int32 Num = UE_ARRAY_COUNT(Outline);
		auto At = [&](const FVector2D& P, float Across) { return OriginCm + FVector(S.StartXY + Dir * P.X + Side * Across, P.Y) * CM; };
		TArray<FVector> V, N;
		TArray<int32> T;
		auto Face = [&](std::initializer_list<FVector> Points, const FVector& Normal) // a convex polygon
		{
			const int32 First = V.Num();
			for (const FVector& P : Points)
			{
				V.Add(P);
				N.Add(Normal);
			}
			// Unreal's front face: clockwise seen from outside.
			const bool bTurn = (FVector::CrossProduct(V[First + 1] - V[First], V[First + 2] - V[First]) | Normal) > 0.f;
			for (int32 i = First + 1; i + 1 < V.Num(); ++i)
			{
				T.Append({ First, bTurn ? i + 1 : i, bTurn ? i : i + 1 });
			}
		};
		for (const float Across : { In, Out })
		{
			// (Fanned from the foot's bend, so no triangle is a sliver.)
			Face({ At(Outline[1], Across), At(Outline[2], Across), At(Outline[3], Across), At(Outline[4], Across), At(Outline[0], Across) }, FVector(Side * (Across == Out ? 1.f : -1.f), 0.f));
		}
		for (int32 i = 0; i < Num; ++i)
		{
			const FVector2D &A = Outline[i], &B = Outline[(i + 1) % Num];
			const FVector2D E = (B - A).GetSafeNormal();
			Face({ At(A, In), At(B, In), At(B, Out), At(A, Out) }, FVector(Dir * E.Y, -E.X)); // (the outline runs anticlockwise)
		}
		UProceduralMeshComponent* PMC = NewObject<UProceduralMeshComponent>(Owner, NAME_None, RF_Transient);
		PMC->SetupAttachment(Root);
		PMC->bUseAsyncCooking = false;
		PMC->SetMobility(EComponentMobility::Static);
		PMC->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		PMC->SetLightingChannels(!bIndoors, bIndoors, false); // see ALakeWorld::Shade
		PMC->CreateMeshSection(0, V, T, N, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
		PMC->SetMaterial(0, Mat);
		PMC->ComponentTags.Add(TEXT("CastleHandrail"));
		PMC->RegisterComponent();
		return PMC;
	}
}

void ALakeWorld::BuildCastle()
{
	using namespace CastleBuildLocal;
	// Fallback safety if castle assets were not regenerated yet.
	if (!MatCastleStone) { MatCastleStone = MatPlaster; }
	if (!MatCastleStoneTrim) { MatCastleStoneTrim = MatConcrete; }
	if (!MatCastleStoneDark) { MatCastleStoneDark = MatRock; }
	if (!MatCastleCobble) { MatCastleCobble = MatConcrete; }
	if (!MatCastleSteps) { MatCastleSteps = MatCastleCobble; }
	if (!MatCastleRailStone) { MatCastleRailStone = MatCastleStoneTrim; }
	if (!MatCastleTower) { MatCastleTower = MatCastleStone; }
	if (!MatCastleTowerBox) { MatCastleTowerBox = MatCastleStone; }
	if (!MatCastleFloor) { MatCastleFloor = MatCastleCobble; }
	if (!MatCastleSlateRoof) { MatCastleSlateRoof = MatRoof; }
	if (!MatCastleSlateCone) { MatCastleSlateCone = MatRoof; }
	if (!MatCastleWood) { MatCastleWood = MatWood; }
	if (!MatCastleGold) { MatCastleGold = MatMetal; }
	if (!MatCastleIron) { MatCastleIron = MatMetal; }
	if (!MatCastleGlass) { MatCastleGlass = MatGlass; }
	if (TexCastleGrass)
	{
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(MatTerrain))
		{
			MID->SetTextureParameterValue(TEXT("Grass"), TexCastleGrass);
			MID->SetScalarParameterValue(TEXT("GrassTile"), 250.f);
			MID->SetVectorParameterValue(TEXT("GrassTint"), FLinearColor::White);
			MID->SetVectorParameterValue(TEXT("GrassTintFar"), FLinearColor::White);
		}
	}

	// Crisp alpine morning/afternoon atmospheric clarity (keeps castle razor-sharp while distant peaks gain blue depth).
	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetVisibility(true);
		Fog->SetFogDensity(0.0014f);
		Fog->SetFogHeightFalloff(0.06f);
		Fog->SetStartDistance(6500.f);
		Fog->SetFogInscatteringColor(FLinearColor(0.58f, 0.74f, 0.96f));
		Fog->MarkRenderStateDirty();
	}

	BuildCastleOutsideTerrain();
	BuildCastleValleyWater();
	BuildCastleLowerWalls();
	BuildCastleYard();
	BuildCastleLowerRooms();
	BuildCastleCourtyard();
	BuildCastleNorthTerrace();
	BuildCastleCurtainWalls();
	BuildCastleTowers();
	BuildCastleKeep();
	BuildCastleStairs();
	BuildCastleOutsideScenery();
	BuildGrassRing();
	// No invisible parapet safety barrier: players can walk/jump off the castle and die on the fall.
}

// ------------------------------------------------------------------ outside crag, valley & mountain lake

void ALakeWorld::BuildCastleOutsideTerrain()
{
	using namespace CastleBuildLocal;
	const float Sp = 4.f; // 4 m grid over 500 x 500 m = crisp cliffs & rolling alpine hills, super light on mobile
	const int32 NX = FMath::CeilToInt(2.f * Terrain.HalfX / Sp);
	const int32 NY = FMath::CeilToInt(2.f * Terrain.HalfY / Sp);
	const int32 VX = NX + 1;
	auto X = [&](int32 I) { return -Terrain.HalfX + I * Sp; };
	auto Y = [&](int32 J) { return -Terrain.HalfY + J * Sp; };

	TArray<float> Heights;
	TArray<FColor> Colors;
	Heights.SetNumUninitialized(VX * (NY + 1));
	Colors.SetNumUninitialized(VX * (NY + 1));
	for (int32 J = 0; J <= NY; ++J)
	{
		for (int32 I = 0; I <= NX; ++I)
		{
			const float GX = X(I), GY = Y(J);
			// Under the castle the ground lies just below the yard storey's floor.
			const bool bUnderCastle = GX > CastleLayout::WardSouthX - 1.2f && GX < CastleLayout::WallNorthX + 0.6f
				&& GY > CastleLayout::WallWestY - 1.2f && GY < CastleLayout::WallEastY + 1.2f;
			Heights[J * VX + I] = bUnderCastle ? CastleLayout::LowZ - 0.9f : Terrain.Height(GX, GY);
			const FLinearColor W = Terrain.SurfaceWeights(GX, GY);
			Colors[J * VX + I] = FColor(uint8(W.R * 255.f), uint8(W.G * 255.f), uint8(W.B * 255.f), 255);
		}
	}
	auto H = [&](int32 I, int32 J) { return Heights[FMath::Clamp(J, 0, NY) * VX + FMath::Clamp(I, 0, NX)]; };

	constexpr int32 Chunk = 32;
	for (int32 CJ = 0; CJ < NY; CJ += Chunk)
	{
		for (int32 CI = 0; CI < NX; CI += Chunk)
		{
			const int32 I1 = FMath::Min(CI + Chunk, NX);
			const int32 J1 = FMath::Min(CJ + Chunk, NY);
			const int32 W = I1 - CI + 1;
			TArray<FVector> Verts, Normals;
			TArray<FVector2D> UVs;
			TArray<FColor> VColors;
			TArray<int32> Tris;
			for (int32 J = CJ; J <= J1; ++J)
			{
				for (int32 I = CI; I <= I1; ++I)
				{
					const float GX = X(I), GY = Y(J);
					Verts.Add(FVector(GX * CM, GY * CM, H(I, J) * CM));
					const FVector Nrm(-(H(I + 1, J) - H(I - 1, J)) / (2.f * Sp), -(H(I, J + 1) - H(I, J - 1)) / (2.f * Sp), 1.f);
					Normals.Add(Nrm.GetSafeNormal());
					UVs.Add(FVector2D(GX / 3.f, GY / 3.f));
					VColors.Add(Colors[J * VX + I]);
				}
			}
			for (int32 J = 0; J < J1 - CJ; ++J)
			{
				for (int32 I = 0; I < I1 - CI; ++I)
				{
					const int32 A = J * W + I, B = A + 1, C = A + W, D = C + 1;
					Tris.Append({ A, C, B, B, C, D });
				}
			}
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			Mesh->SetupAttachment(Root);
			Mesh->bUseAsyncCooking = false;
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Mesh->SetMobility(EComponentMobility::Static);
			Mesh->CreateMeshSection(0, Verts, Tris, Normals, UVs, VColors, TArray<FProcMeshTangent>(), true);
			Mesh->SetMaterial(0, MatTerrain);
			Mesh->RegisterComponent();
			Generated.Add(Mesh);
		}
	}
}

void ALakeWorld::BuildCastleValleyWater()
{
	using namespace CastleBuildLocal;
	if (!MatWater)
	{
		return;
	}
	// Shimmering alpine mountain lake nestled in the North valley directly below the open Sky-Terrace!
	constexpr int32 NX = 34, NY = 44;
	const float X0 = 56.f, X1 = 178.f;
	const float Y0 = -80.f, Y1 = 84.f;
	const float WaterZ = CastleLayout::ValleyWaterZ;
	TArray<FVector> Verts, Normals;
	TArray<FColor> Colors;
	TArray<int32> Tris;
	for (int32 J = 0; J <= NY; ++J)
	{
		for (int32 I = 0; I <= NX; ++I)
		{
			const float GX = FMath::Lerp(X0, X1, float(I) / NX);
			const float GY = FMath::Lerp(Y0, Y1, float(J) / NY);
			Verts.Add(FVector(GX * CM, GY * CM, WaterZ * CM));
			Normals.Add(FVector::UpVector);
			const float Depth = FMath::Clamp((WaterZ - CastleLayout::TerrainHeight(GX, GY)) / 2.8f, 0.f, 1.f);
			Colors.Add(FColor(uint8(FMath::RoundToInt(Depth * 255.f)), 0, 0, 255));
		}
	}
	const int32 W = NX + 1;
	for (int32 J = 0; J < NY; ++J)
	{
		for (int32 I = 0; I < NX; ++I)
		{
			const int32 A = J * W + I, B = A + 1, C = A + W, D = C + 1;
			Tris.Append({ A, C, B, B, C, D });
		}
	}
	TArray<FProcMeshTangent> Tangents;
	Tangents.Init(FProcMeshTangent(1.f, 0.f, 0.f), Verts.Num());
	UProceduralMeshComponent* Water = NewObject<UProceduralMeshComponent>(this, TEXT("CastleValleyWater"), RF_Transient);
	Water->SetupAttachment(Root);
	Water->bUseAsyncCooking = false;
	Water->CreateMeshSection(0, Verts, Tris, Normals, TArray<FVector2D>(), Colors, Tangents, false);
	Water->SetMaterial(0, MatWater);
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);
	Water->SetMobility(EComponentMobility::Static);
	Water->RegisterComponent();
	Generated.Add(Water);
}

// ------------------------------------------------------------------ courtyard, fountain, gardens & braziers

void ALakeWorld::BuildCastleCourtyard()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	const float GZ = CastleLayout::GroundZ;

	auto BoxM = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1, float YawDeg = 0.f)
	{
		if (X1 - X0 < 0.01f || Y1 - Y0 < 0.01f || Z1 - Z0 < 0.01f)
		{
			return;
		}
		const FVector C = O + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM;
		AddBox(Mat, C, FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * CM, YawQ(YawDeg));
	};

	// (The courtyard's floor is the ceiling of the storey under it: BuildCastleLowerWalls.)

	// Pale carved ivory architectural paving borders along the Royal Cross-Avenues (subtle 2 cm flush inlay).
	for (const float SideY : { -4.4f, 4.4f })
	{
		BoxM(MatCastleStoneTrim, CastleLayout::KeepFrontX + 0.5f, CastleLayout::FountainCenter().X - 7.8f, SideY - 0.35f, SideY + 0.35f, GZ - 0.08f, GZ + 0.025f);
		BoxM(MatCastleStoneTrim, CastleLayout::FountainCenter().X + 7.8f, CastleLayout::TerraceInnerX - 4.3f, SideY - 0.35f, SideY + 0.35f, GZ - 0.08f, GZ + 0.025f);
	}
	for (const float SideX : { CastleLayout::FountainCenter().X - 4.0f, CastleLayout::FountainCenter().X + 4.0f })
	{
		BoxM(MatCastleStoneTrim, SideX - 0.35f, SideX + 0.35f, CastleLayout::WallWestY + 5.5f, -7.8f, GZ - 0.08f, GZ + 0.025f);
		BoxM(MatCastleStoneTrim, SideX - 0.35f, SideX + 0.35f, 7.8f, CastleLayout::WallEastY - 5.5f, GZ - 0.08f, GZ + 0.025f);
	}

	// ----- Central Octagonal Royal Fountain Plaza -----
	{
		const FVector2D FC = CastleLayout::FountainCenter();
		const FVector C = O + FVector(FC.X * CM, FC.Y * CM, 0.f);
		const float Rot8 = UE_PI / 8.f;
		// Two low walkable octagonal terrace steps (22 cm rise each — effortless to stride across!).
		Generated.Add(AddPrism(this, Root, C, CastleLayout::FountainDaisRadius * CM, (GZ - 0.1f) * CM, (GZ + 0.22f) * CM, 8, MatCastleSteps, true, Rot8));
		Generated.Add(AddPrism(this, Root, C, (CastleLayout::FountainDaisRadius - 1.15f) * CM, (GZ + 0.18f) * CM, (GZ + 0.44f) * CM, 8, MatCastleSteps, true, Rot8));
		// Octagonal carved stone basin rim built from 8 crisp mitered wall segments so the water basin is genuinely recessed!
		const float RimZ0 = GZ + 0.44f;
		const float RimZ1 = GZ + 1.18f;
		const float BR = CastleLayout::FountainBasinRadius;
		for (int32 i = 0; i < 8; ++i)
		{
			const float A0 = UE_TWO_PI * i / 8.f + Rot8;
			const float A1 = UE_TWO_PI * (i + 1) / 8.f + Rot8;
			const FVector2D P0(FC.X + FMath::Cos(A0) * BR, FC.Y + FMath::Sin(A0) * BR);
			const FVector2D P1(FC.X + FMath::Cos(A1) * BR, FC.Y + FMath::Sin(A1) * BR);
			const FVector2D Mid = (P0 + P1) * 0.5f;
			const float Len = FVector2D::Distance(P0, P1) + 0.26f;
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(P1.Y - P0.Y, P1.X - P0.X));
			AddBox(MatCastleStoneTrim, O + FVector(Mid.X, Mid.Y, (RimZ0 + RimZ1) * 0.5f) * CM, FVector(Len, 0.52f, RimZ1 - RimZ0) * CM, YawQ(Yaw));
			// Overhanging molded coping capstone on each basin side.
			AddBox(MatCastleStoneTrim, O + FVector(Mid.X, Mid.Y, RimZ1 + 0.08f) * CM, FVector(Len + 0.14f, 0.68f, 0.16f) * CM, YawQ(Yaw));
			// Corner decorative stone piers with small gilded spheres.
			AddBox(MatCastleStoneTrim, O + FVector(P0.X, P0.Y, (RimZ0 + RimZ1 + 0.14f) * 0.5f) * CM, FVector(0.76f, 0.76f, RimZ1 - RimZ0 + 0.22f) * CM, YawQ(FMath::RadiansToDegrees(A0)));
		}
		// Shimmering turquoise fountain water surface inside the octagonal basin.
		{
			TArray<FVector> WV, WN;
			TArray<FColor> WC;
			TArray<int32> WT;
			const float WZ = (RimZ1 - 0.16f) * CM;
			WV.Add(FVector(C.X, C.Y, WZ));
			WN.Add(FVector::UpVector);
			WC.Add(FColor(145, 0, 0, 255)); // vivid royal turquoise centre
			for (int32 i = 0; i < 8; ++i)
			{
				const float A = UE_TWO_PI * i / 8.f + Rot8;
				WV.Add(FVector(C.X + FMath::Cos(A) * (BR - 0.18f) * CM, C.Y + FMath::Sin(A) * (BR - 0.18f) * CM, WZ));
				WN.Add(FVector::UpVector);
				WC.Add(FColor(55, 0, 0, 255)); // bright sunlit rim edge
			}
			for (int32 i = 0; i < 8; ++i)
			{
				WT.Append({ 0, 1 + (i + 1) % 8, 1 + i });
			}
			TArray<FProcMeshTangent> WTan;
			WTan.Init(FProcMeshTangent(1.f, 0.f, 0.f), WV.Num());
			UProceduralMeshComponent* Pool = NewObject<UProceduralMeshComponent>(this, TEXT("FountainWater"), RF_Transient);
			Pool->SetupAttachment(Root);
			Pool->bUseAsyncCooking = false;
			Pool->CreateMeshSection(0, WV, WT, WN, TArray<FVector2D>(), WC, WTan, false);
			Pool->SetMaterial(0, MatWater);
			Pool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Pool->SetCastShadow(false);
			Pool->SetMobility(EComponentMobility::Static);
			Pool->RegisterComponent();
			Generated.Add(Pool);
		}
		// Multi-tiered carved limestone central fountain spire + gilded royal finial + bright crystalline water jets.
		Generated.Add(AddPrism(this, Root, C, 1.35f * CM, RimZ0 * CM, (RimZ0 + 0.95f) * CM, 8, MatCastleStoneTrim, true, Rot8));
		if (CastleColumnMesh)
		{
			AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(FC.X, FC.Y, RimZ0 + 0.90f) * CM, FVector(1.3f, 1.3f, 1.65f)), true);
		}
		// Upper wide octagonal catch-bowl.
		Generated.Add(AddPrism(this, Root, C, 1.75f * CM, (RimZ0 + 2.45f) * CM, (RimZ0 + 2.75f) * CM, 8, MatCastleStoneTrim, false, Rot8));
		Generated.Add(AddPrism(this, Root, C, 0.85f * CM, (RimZ0 + 2.75f) * CM, (RimZ0 + 3.45f) * CM, 8, MatCastleStoneTrim, false, Rot8));
		if (CastleFinialMesh)
		{
			AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(FC.X, FC.Y, RimZ0 + 3.40f) * CM, FVector(0.95f, 0.95f, 1.45f)), false);
		}
		// 4 graceful shimmering crystal water arcs spilling from the upper bowl into the lower pool.
		if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			UMaterialInstanceDynamic* JetMat = UMaterialInstanceDynamic::Create(Emissive, this);
			JetMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 1.45f, 1.95f, 1.f));
			for (int32 k = 0; k < 4; ++k)
			{
				const float Ang = UE_HALF_PI * k + UE_PI * 0.25f;
				const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
				const FVector P0 = O + FVector(FC.X + Dir.X * 1.45f, FC.Y + Dir.Y * 1.45f, RimZ0 + 2.55f) * CM;
				const FVector P1 = O + FVector(FC.X + Dir.X * 2.25f, FC.Y + Dir.Y * 2.25f, RimZ0 + 2.15f) * CM;
				const FVector P2 = O + FVector(FC.X + Dir.X * 2.75f, FC.Y + Dir.Y * 2.75f, RimZ1 - 0.15f) * CM;
				AddCylinder(JetMat, P0, P1, 5.f);
				AddCylinder(JetMat, P1, P2, 5.5f);
			}
		}
		// Running water: droplets pour along the 4 arcs and leap from the top (one instanced mesh, moved each frame).
		if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
			if (Sphere)
			{
				UMaterialInstanceDynamic* DropMat = UMaterialInstanceDynamic::Create(Emissive, this);
				DropMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 1.5f, 2.1f, 1.f));
				UFountainJetsComponent* Jets = NewObject<UFountainJetsComponent>(this, TEXT("FountainJets"), RF_Transient);
				Jets->SetupAttachment(Root);
				Jets->SetStaticMesh(Sphere);
				Jets->SetMaterial(0, DropMat);
				Jets->Setup(O + FVector(FC.X, FC.Y, 0.f) * CM, RimZ0 * CM, RimZ1 * CM);
				Jets->RegisterComponent();
				Generated.Add(Jets);
				FountainJets = Jets;
			}
		}
		ShadowCasters.Add(FShadowCaster::MakeTrunk(FC, 2.4f, 4.8f, 0.58f));
	}

	// ----- Four Symmetrical Framed Garden Parterres (lush green lawns, mossy boulders, carved stone benches) -----
	UStaticMesh* const BoulderMeshes[] = {
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boulder/SM_Boulder_0.SM_Boulder_0")),
		LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boulder/SM_Boulder_1.SM_Boulder_1")),
	};
	TArray<FTransform> BoulderT[UE_ARRAY_COUNT(BoulderMeshes)];
	int32 BoulderCount = 0;
	FRandomStream GardenRng(Seed + 41);
	for (const CastleLayout::FGardenBed& Bed : CastleLayout::GardenBeds())
	{
		const float CurbT = 0.42f;
		const float CurbH = 0.42f;
		// Four carved ivory curb walls surrounding the garden bed.
		BoxM(MatCastleStoneTrim, Bed.X0, Bed.X1, Bed.Y0, Bed.Y0 + CurbT, GZ, GZ + CurbH);
		BoxM(MatCastleStoneTrim, Bed.X0, Bed.X1, Bed.Y1 - CurbT, Bed.Y1, GZ, GZ + CurbH);
		BoxM(MatCastleStoneTrim, Bed.X0, Bed.X0 + CurbT, Bed.Y0, Bed.Y1, GZ, GZ + CurbH);
		BoxM(MatCastleStoneTrim, Bed.X1 - CurbT, Bed.X1, Bed.Y0, Bed.Y1, GZ, GZ + CurbH);
		// Corner coping blocks.
		for (const float CX : { Bed.X0 + 0.22f, Bed.X1 - 0.22f })
		{
			for (const float CY : { Bed.Y0 + 0.22f, Bed.Y1 - 0.22f })
			{
				BoxM(MatCastleStoneTrim, CX - 0.32f, CX + 0.32f, CY - 0.32f, CY + 0.32f, GZ, GZ + CurbH + 0.12f);
			}
		}
		// Rich emerald lawn slab tucked cleanly inside the curb (4 cm proud of courtyard floor -> zero z-fighting,
		// black vertex colour so M_Terrain shows T_CastleGrass, and real swaying 3D GrassRing blades root directly on top!).
		Generated.Add(CastleBuildLocal::AddGrassSlab(this, Root, O, Bed.X0 + CurbT, Bed.X1 - CurbT, Bed.Y0 + CurbT, Bed.Y1 - CurbT, GZ + 0.04f, MatTerrain));

		// Carved stone garden bench along the inner fountain-facing side of each garden bed.
		const float BenchY = Bed.Y0 < 0.f ? Bed.Y1 + 0.55f : Bed.Y0 - 0.55f;
		const float BenchX = (Bed.X0 + Bed.X1) * 0.5f;
		BoxM(MatCastleStoneTrim, BenchX - 1.35f, BenchX + 1.35f, BenchY - 0.32f, BenchY + 0.32f, GZ + 0.44f, GZ + 0.54f);
		BoxM(MatCastleStoneTrim, BenchX - 1.05f, BenchX - 0.80f, BenchY - 0.26f, BenchY + 0.26f, GZ, GZ + 0.44f);
		BoxM(MatCastleStoneTrim, BenchX + 0.80f, BenchX + 1.05f, BenchY - 0.26f, BenchY + 0.26f, GZ, GZ + 0.44f);

		// Mossy boulders in the garden corners (tools/art/boulder.py), solid: each has an invisible box like the Lake's rocks.
		const FVector2D Corners[] = {
			{ Bed.X0 + 1.4f, Bed.Y0 + 1.4f },
			{ Bed.X1 - 1.4f, Bed.Y1 - 1.4f },
			{ Bed.X0 + 1.6f, Bed.Y1 - 1.5f },
			{ Bed.X1 - 1.6f, Bed.Y0 + 1.5f },
		};
		for (const FVector2D& P : Corners)
		{
			const int32 Kind = BoulderCount++ % UE_ARRAY_COUNT(BoulderMeshes);
			UStaticMesh* const Mesh = BoulderMeshes[Kind];
			if (!Mesh)
			{
				continue;
			}
			const float S = GardenRng.FRandRange(0.85f, 1.15f);
			const FTransform T(YawQ(GardenRng.FRandRange(0.f, 360.f)), O + FVector(P.X, P.Y, GZ) * CM, FVector(S));
			BoulderT[Kind].Add(T);
			UBoxComponent* const Box = MakeStoneCollider(this, Root, Mesh, T, false);
			Box->ComponentTags.Add(TEXT("Boulder"));
			Generated.Add(Box);
			ShadowCasters.Add(FShadowCaster::MakeBlob(P, 0.5f * S, 0.f, 0.75f * S, 0.55f));
		}
	}
	for (int32 k = 0; k < UE_ARRAY_COUNT(BoulderMeshes); ++k)
	{
		if (BoulderMeshes[k])
		{
			MakeFoliage(BoulderMeshes[k], BoulderMeshes[k]->GetMaterial(0), false, false, 0.f)->AddInstances(BoulderT[k], false, true, false);
		}
	}

	// ----- Six Ornamental Medieval Fire Braziers (fountain plaza + North Sky-Terrace) -----
	UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInstanceDynamic* EmberMat = nullptr;
	UMaterialInstanceDynamic* FlameMat = nullptr;
	if (Emissive)
	{
		EmberMat = UMaterialInstanceDynamic::Create(Emissive, this);
		EmberMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(7.5f, 1.9f, 0.25f, 1.f));
		FlameMat = UMaterialInstanceDynamic::Create(Emissive, this);
		FlameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(11.f, 5.2f, 0.7f, 1.f));
	}
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	const TArray<FVector2D> Braziers = CastleLayout::BrazierSpots();
	for (int32 i = 0; i < Braziers.Num(); ++i)
	{
		const FVector2D& B = Braziers[i];
		const float BZ = B.X >= CastleLayout::TerraceInnerX ? CastleLayout::TerraceZ : GZ;
		// Stone plinth + iron fire bowl.
		BoxM(MatCastleStoneTrim, B.X - 0.65f, B.X + 0.65f, B.Y - 0.65f, B.Y + 0.65f, BZ, BZ + 0.35f);
		if (CastleBrazierMesh)
		{
			AddMeshInstance(CastleBrazierMesh, MatCastleIron, FTransform(FQuat::Identity, O + FVector(B.X, B.Y, BZ + 0.35f) * CM, FVector(1.1f, 1.1f, 1.15f)), true);
		}
		if (Sphere && EmberMat)
		{
			AddMeshInstance(Sphere, EmberMat, FTransform(FQuat::Identity, O + FVector(B.X, B.Y, BZ + 1.48f) * CM, FVector(0.62f, 0.62f, 0.22f)), false);
		}
		if (Cone && FlameMat)
		{
			AddMeshInstance(Cone, FlameMat, FTransform(FQuat::Identity, O + FVector(B.X, B.Y, BZ + 1.78f) * CM, FVector(0.32f, 0.32f, 0.62f)), false);
			AddMeshInstance(Cone, EmberMat, FTransform(YawQ(35.f), O + FVector(B.X + 0.12f, B.Y - 0.08f, BZ + 1.66f) * CM, FVector(0.22f, 0.22f, 0.42f)), false);
		}
	}
}

// ------------------------------------------------------------------ North Open Sky-Terrace (Anti-Flyer Defense Front)

void ALakeWorld::BuildCastleNorthTerrace()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	const float GZ = CastleLayout::GroundZ;
	const float TZ = CastleLayout::TerraceZ;
	const float X0 = CastleLayout::TerraceInnerX;
	const float X1 = CastleLayout::TerraceOuterX;
	const float HY = CastleLayout::TerraceHalfY;

	auto BoxM = [&](UMaterialInterface* Mat, float AX0, float AX1, float AY0, float AY1, float AZ0, float AZ1)
	{
		const FVector C = O + FVector((AX0 + AX1) * 0.5f, (AY0 + AY1) * 0.5f, (AZ0 + AZ1) * 0.5f) * CM;
		AddBox(Mat, C, FVector(AX1 - AX0, AY1 - AY0, AZ1 - AZ0) * CM);
	};

	// Main elevated North Sky-Terrace promenade deck (1.5 m above courtyard for commanding sightlines over the valley).
	BoxM(MatCastleStone, X0, X1 + 0.3f, -HY - 2.f, HY + 2.f, GZ - 0.2f, TZ - 0.14f);
	BoxM(MatCastleCobble, X0, X1 + 0.4f, -HY - 2.f, HY + 2.f, TZ - 0.14f, TZ);
	// Pale ivory molded coping lip along both the inner courtyard edge and outer cliff overhang.
	BoxM(MatCastleStoneTrim, X0 - 0.18f, X0 + 0.42f, -HY - 1.f, -6.2f, TZ - 0.18f, TZ + 0.04f);
	BoxM(MatCastleStoneTrim, X0 - 0.18f, X0 + 0.42f,  6.2f, HY + 1.f, TZ - 0.18f, TZ + 0.04f);
	BoxM(MatCastleStoneTrim, X1 - 0.25f, X1 + 0.55f, -HY - 2.04f, HY + 2.04f, TZ - 0.28f, TZ + 0.04f);

	// Low carved courtyard-side balustrade flanking the grand 12 m central staircase.
	for (const float Side : { -1.f, 1.f })
	{
		const float A0 = Side < 0.f ? -15.5f : 6.4f;
		const float A1 = Side < 0.f ? -6.4f : 15.5f;
		BoxM(MatCastleStoneTrim, X0 + 0.05f, X0 + 0.55f, A0, A1, TZ, TZ + 0.22f);
		BoxM(MatCastleStoneTrim, X0 + 0.05f, X0 + 0.55f, A0, A1, TZ + 0.80f, TZ + 0.96f);
		for (float PY = A0 + 0.6f; PY <= A1 - 0.5f; PY += 1.65f)
		{
			if (CastleColumnMesh)
			{
				AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(X0 + 0.30f, PY, TZ + 0.20f) * CM, FVector(0.32f, 0.32f, 0.62f)), true);
			}
		}
		// Sculpted stone piers flanking the grand staircase entrance, topped with gleaming golden finials.
		const float PierY = Side * 6.35f;
		BoxM(MatCastleStoneTrim, X0 - 0.4f, X0 + 0.8f, PierY - 0.6f, PierY + 0.6f, GZ, TZ + 1.45f);
		if (CastleFinialMesh)
		{
			AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(X0 + 0.2f, PierY, TZ + 1.45f) * CM, FVector(0.65f, 0.65f, 0.95f)), false);
		}
	}

	// WIDE OPEN VALLEY-FACING CRENELLATED BATTLEMENT (waist-high 0.92 m parapet + spaced sculpted merlons).
	// Unobstructed 48-metre-wide sky panorama so approaching flying enemies stand out against the blue sky & peaks!
	const float ParapetX0 = X1 - 0.65f;
	const float ParapetX1 = X1 + 0.35f;
	BoxM(MatCastleStone, ParapetX0, ParapetX1, -HY - 1.5f, HY + 1.5f, TZ, TZ + 0.92f);
	BoxM(MatCastleStoneTrim, ParapetX0 - 0.08f, ParapetX1 + 0.08f, -HY - 1.54f, HY + 1.54f, TZ + 0.88f, TZ + 1.00f);
	// Spaced sculpted beveled merlons with wide 2.1 m open shooting embrasures between them.
	for (float MY = -HY + 1.5f; MY <= HY - 1.4f; MY += 3.3f)
	{
		if (CastleCrenelMesh)
		{
			AddMeshInstance(CastleCrenelMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector((ParapetX0 + ParapetX1) * 0.5f, MY, TZ + 0.98f) * CM, FVector(1.05f, 1.15f, 0.85f)), true);
		}
		else
		{
			BoxM(MatCastleStoneTrim, ParapetX0, ParapetX1, MY - 0.55f, MY + 0.55f, TZ + 0.98f, TZ + 1.82f);
		}
	}

	// Monumental exterior North cliff-face buttresses and machicolation corbels anchoring the Sky-Terrace over the crag!
	for (float BY = -HY + 1.f; BY <= HY - 0.9f; BY += 5.5f)
	{
		BoxM(MatCastleStoneDark, X1 + 0.2f, X1 + 2.4f, BY - 0.85f, BY + 0.85f, CastleLayout::FoundationZ, CastleLayout::LowZ + 1.8f);
		BoxM(MatCastleStone, X1 + 0.2f, X1 + 1.65f, BY - 0.72f, BY + 0.72f, CastleLayout::LowZ + 1.2f, TZ - 0.25f);
		BoxM(MatCastleStoneTrim, X1 + 0.2f, X1 + 1.82f, BY - 0.80f, BY + 0.80f, -2.75f, -2.40f);
	}
	// Royal crimson & blue banners hung from the outer cliff wall facing the valley (visible from the towers!).
	if (CastleBannerMesh && MatCastleBannerRed && MatCastleBannerBlue)
	{
		int32 bIdx = 0;
		for (const float BY : { -16.5f, -5.5f, 5.5f, 16.5f })
		{
			UMaterialInterface* BMat = (bIdx++ % 2 == 0) ? MatCastleBannerRed.Get() : MatCastleBannerBlue.Get();
			AddMeshInstance(CastleBannerMesh, BMat, FTransform(FQuat::Identity, O + FVector(X1 + 0.65f, BY, TZ + 0.5f) * CM, FVector(1.0f, 1.9f, 5.2f)), false);
		}
	}
}

// ------------------------------------------------------------------ East & West Curtain Walls, Cloisters & Side Turrets

void ALakeWorld::BuildCastleCurtainWalls()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	const float GZ = CastleLayout::GroundZ;
	const float RZ = CastleLayout::RampartZ;

	auto BoxM = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1)
	{
		if (X1 - X0 < 0.01f || Y1 - Y0 < 0.01f || Z1 - Z0 < 0.01f)
		{
			return;
		}
		const FVector C = O + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM;
		AddBox(Mat, C, FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * CM);
	};

	for (const float Sign : { -1.f, 1.f })
	{
		const float WallY = Sign * CastleLayout::WallEastY; // -30 or +30
		const float OutY = WallY + Sign * 1.6f;             // outer cliff face (+31.6 / -31.6)
		const float InWallY = WallY - Sign * 1.4f;          // inner curtain wall face (+28.6 / -28.6)
		const float CloisterY = WallY - Sign * CastleLayout::CloisterDepth; // inner arcade column line (+25.4 / -25.4)
		auto YMin = [](float A, float B) { return FMath::Min(A, B); };
		auto YMax = [](float A, float B) { return FMath::Max(A, B); };

		// Solid outer curtain wall (honeyed limestone; it goes on down past the lower storeys, BuildCastleLowerWalls), with
		// a dark skirting along the cloister inside.
		BoxM(MatCastleStoneDark, -26.53f, 25.0f, YMin(InWallY - Sign * 0.07f, InWallY + Sign * 0.1f), YMax(InWallY - Sign * 0.07f, InWallY + Sign * 0.1f), GZ, GZ + 1.1f);
		// Over the stairwell the skirting goes on down to where the storey below begins: a clean edge all along the hole.
		for (const CastleLayout::FStairHole& H : CastleLayout::StairHoles())
		{
			if (H.bTop && H.X0 > -26.5f && H.Y0 * Sign > 0.f)
			{
				BoxM(MatCastleStoneDark, H.X0, H.X1, YMin(InWallY - Sign * 0.07f, InWallY + Sign * 0.1f), YMax(InWallY - Sign * 0.07f, InWallY + Sign * 0.1f), GZ - 0.35f, GZ + 0.2f); // overlaps: no pinholes at the joint
			}
		}
		BoxM(MatCastleStone, -26.5f, 33.4f, YMin(InWallY, OutY), YMax(InWallY, OutY), GZ - 0.35f, RZ - 0.12f);
		// Carved pale-ivory string-course & overhanging machicolation cornice beneath the parapet.
		BoxM(MatCastleStoneTrim, -26.58f, 29.0f, YMin(OutY - Sign * 0.1f, OutY + Sign * 0.45f), YMax(OutY - Sign * 0.1f, OutY + Sign * 0.45f), RZ - 0.45f, RZ - 0.02f);

		// Spacious walkable rampart deck spanning from the outer wall across the top of the cloister arcade all the way to the NW/NE towers!
		const float DeckInY = CloisterY - Sign * 0.55f;
		BoxM(MatCastleCobble, -26.54f, CastleLayout::WallNorthX, YMin(DeckInY, OutY + Sign * 0.35f), YMax(DeckInY, OutY + Sign * 0.35f), RZ - 0.36f, RZ);
		// Warm dark-oak coffered ceiling under the cloister walkway.
		BoxM(MatCastleWood, -25.5f, 25.5f, YMin(CloisterY, InWallY), YMax(CloisterY, InWallY), RZ - 0.52f, RZ - 0.36f);

		// Outer crenellated battlements (waist-high wall + beveled merlons overlooking the East/West valleys!).
		const float Par0 = OutY - Sign * 0.65f;
		const float Par1 = OutY + Sign * 0.30f;
		BoxM(MatCastleStone, -25.5f, 28.0f, YMin(Par0, Par1), YMax(Par0, Par1), RZ, RZ + 0.98f);
		BoxM(MatCastleStoneTrim, -25.54f, 28.04f, YMin(Par0 - Sign * 0.06f, Par1 + Sign * 0.06f), YMax(Par0 - Sign * 0.06f, Par1 + Sign * 0.06f), RZ + 0.94f, RZ + 1.05f);
		for (float MX = -24.f; MX <= 26.5f; MX += 2.75f)
		{
			if (FMath::Abs(MX) < 2.4f)
			{
				continue; // open entry into the mid-wall projecting turret!
			}
			if (CastleCrenelMesh)
			{
				AddMeshInstance(CastleCrenelMesh, MatCastleStoneTrim, FTransform(YawQ(90.f), O + FVector(MX, (Par0 + Par1) * 0.5f, RZ + 1.04f) * CM, FVector(1.0f, 1.15f, 0.92f)), true);
			}
			else
			{
				BoxM(MatCastleStoneTrim, MX - 0.55f, MX + 0.55f, YMin(Par0, Par1), YMax(Par0, Par1), RZ + 1.04f, RZ + 1.95f);
			}
		}

		// Inner courtyard-facing low safety parapet along the rampart deck (with wide openings at all stair landings!).
		const auto InnerRail = [&](float AX0, float AX1)
		{
			const float RY0 = DeckInY;
			const float RY1 = DeckInY + Sign * 0.42f;
			BoxM(MatCastleStoneTrim, AX0, AX1, YMin(RY0, RY1), YMax(RY0, RY1), RZ, RZ + 0.72f);
		};
		InnerRail(-22.5f, 3.6f);  // South of the grand staircase landing
		InnerRail(7.6f, 24.4f);   // Between grand staircase landing and North terrace connector stairs

		// Exterior stone buttresses & machicolation corbels every 6.5 m.
		for (float BX = -23.f; BX <= 24.f; BX += 6.5f)
		{
			if (FMath::Abs(BX) < 4.f)
			{
				continue;
			}
			BoxM(MatCastleStoneDark, BX - 0.75f, BX + 0.75f, YMin(OutY, OutY + Sign * 1.9f), YMax(OutY, OutY + Sign * 1.9f), CastleLayout::FoundationZ, CastleLayout::LowZ + 1.8f);
			BoxM(MatCastleStone, BX - 0.62f, BX + 0.62f, YMin(OutY, OutY + Sign * 1.25f), YMax(OutY, OutY + Sign * 1.25f), CastleLayout::LowZ + 1.2f, RZ - 0.45f);
		}

		// Ground-level Arcaded Cloister Galleries: octagonal stone columns + real pointed Gothic arches!
		const float Bay = 4.6f;
		const float ArchStart = -23.0f;
		const int32 NumBays = 10;
		for (int32 b = 0; b <= NumBays; ++b)
		{
			const float PX = ArchStart + b * Bay;
			if (CastleColumnMesh)
			{
				AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(PX, CloisterY, GZ) * CM, FVector(0.95f, 0.95f, 3.15f)), true);
			}
			else
			{
				BoxM(MatCastleStoneTrim, PX - 0.38f, PX + 0.38f, CloisterY - 0.38f, CloisterY + 0.38f, GZ, GZ + 3.15f);
			}
			if (b < NumBays)
			{
				const float MidX = PX + Bay * 0.5f;
				if (CastleArchMesh)
				{
					// SM_CastleArch opens along its X axis and spans Y (-0.5..+0.5): rotate 90 deg so the arch faces +/-Y!
					AddMeshInstance(CastleArchMesh, MatCastleStoneTrim,
						FTransform(YawQ(90.f), O + FVector(MidX, CloisterY, GZ + 3.05f) * CM, FVector(0.76f, Bay, 2.15f)), false);
				}
				// Solid stone frieze band tying arches smoothly into the rampart slab.
				BoxM(MatCastleStone, PX, PX + Bay, CloisterY - 0.34f, CloisterY + 0.34f, GZ + 5.05f, RZ - 0.32f);
			}
		}

		// Mid-wall Projecting Turret at (0, ±32.6): octagonal limestone shaft + royal-blue flared spire + gold finial!
		{
			const FVector2D TC(0.f, WallY + Sign * 2.6f);
			const FVector TCenter = O + FVector(TC.X, TC.Y, 0.f) * CM;
			const float TR = 3.2f;
			Generated.Add(AddPrism(this, Root, TCenter, (TR + 0.35f) * CM, CastleLayout::FoundationZ * CM, (CastleLayout::LowZ + 1.8f) * CM, 8, MatCastleStoneDark, true, UE_PI / 8.f));
			Generated.Add(AddPrism(this, Root, TCenter, TR * CM, (CastleLayout::LowZ + 1.7f) * CM, (RZ + 4.8f) * CM, 8, MatCastleTower, true, UE_PI / 8.f));
			Generated.Add(AddPrism(this, Root, TCenter, (TR + 0.35f) * CM, (RZ + 4.4f) * CM, (RZ + 4.95f) * CM, 8, MatCastleStoneTrim, false, UE_PI / 8.f));
			if (CastleRoofConeMesh)
			{
				AddMeshInstance(CastleRoofConeMesh, MatCastleSlateCone, FTransform(FQuat::Identity, O + FVector(TC.X, TC.Y, RZ + 4.90f) * CM, FVector(TR + 0.65f, TR + 0.65f, 6.4f)), false);
			}
			if (CastleFinialMesh)
			{
				AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(TC.X, TC.Y, RZ + 11.20f) * CM, FVector(0.85f, 0.85f, 1.8f)), false);
			}
			if (CastleBannerMesh && MatCastleBannerBlue)
			{
				// Courtyard-facing royal blue banner hanging proudly off the mid-wall turret!
				AddMeshInstance(CastleBannerMesh, MatCastleBannerBlue,
					FTransform(YawQ(Sign > 0.f ? -90.f : 90.f), O + FVector(0.f, CloisterY - Sign * 0.45f, RZ + 0.3f) * CM, FVector(1.0f, 1.7f, 4.4f)), false);
			}
			ShadowCasters.Add(FShadowCaster::MakeTrunk(TC, TR + 0.3f, RZ + 10.f, 0.55f));
		}

		// Shadow caster for the curtain wall + cloister mass.
		ShadowCasters.Add(FShadowCaster::MakeBox(FVector2D(1.f, WallY - Sign * 1.4f), FVector2D(28.f, 3.2f), 0.f, RZ + 1.5f, 0.58f));
	}
}

// ------------------------------------------------------------------ Four Monumental Corner Bastion Watchtowers

void ALakeWorld::BuildCastleTowers()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	const float GZ = CastleLayout::GroundZ;
	const float RZ = CastleLayout::RampartZ;
	const float LookoutZ = GZ + CastleLayout::LookoutHeight;

	for (const CastleLayout::FTower& T : CastleLayout::CornerTowers())
	{
		const FVector C = O + FVector(T.Center.X, T.Center.Y, 0.f) * CM;
		const float R = T.Radius;
		const float Rot12 = UE_PI / 12.f;

		// Monumental battered dark-stone base drum anchored into the cliffside.
		Generated.Add(AddPrism(this, Root, C, (R + 0.65f) * CM, CastleLayout::FoundationZ * CM, (CastleLayout::LowZ + 2.f) * CM, 12, MatCastleStoneDark, true, Rot12));
		// Main tower shaft rising past the lower storeys to the rampart deck (RZ = 5.9 m).
		Generated.Add(AddPrism(this, Root, C, R * CM, (CastleLayout::LowZ + 1.9f) * CM, (RZ - 0.15f) * CM, 12, MatCastleTower, true, Rot12));
		Generated.Add(AddPrism(this, Root, C, (R + 0.3f) * CM, (GZ - 0.4f) * CM, (GZ + 0.1f) * CM, 12, MatCastleStoneTrim, false, Rot12));
		// Pale ivory string-course ring + widened rampart-level circular deck (2 cm below RZ so the rampart cobble meets it cleanly).
		Generated.Add(AddPrism(this, Root, C, (R + 0.45f) * CM, (RZ - 0.35f) * CM, (RZ - 0.02f) * CM, 12, MatCastleStoneTrim, true, Rot12));

		if (T.bLookout)
		{
			// NORTH BASTION SNIPER WATCHTOWERS (NW & NE):
			// Open walkable lower rampart deck -> stairs climb to the high open-air Sniper Lookout deck (LookoutZ = 10.1 m),
			// crowned by slender octagonal belfry columns supporting a soaring royal-blue flared conical spire!
			// Supporting inner stone core cylinder beneath the lookout deck (solid base from RZ to LookoutZ).
			Generated.Add(AddPrism(this, Root, C, (R - 0.35f) * CM, RZ * CM, (LookoutZ - 0.25f) * CM, 12, MatCastleTower, true, Rot12));
			// Widened machicolated Sniper Lookout circular fighting platform at LookoutZ (10.1 m).
			Generated.Add(AddPrism(this, Root, C, (R + 0.55f) * CM, (LookoutZ - 0.38f) * CM, LookoutZ * CM, 12, MatCastleStoneTrim, true, Rot12));
			Generated.Add(AddPrism(this, Root, C, (R + 0.32f) * CM, (LookoutZ - 0.04f) * CM, (LookoutZ + 0.02f) * CM, 12, MatCastleCobble, true, Rot12));

			// Low crenellated parapet around the Sniper Lookout deck (8-fold rhythm so belfry columns sit cleanly
			// at the 8 vertices and beveled merlons sit cleanly at the midpoints — zero overlap! Stair entry open on South).
			const float PR = R + 0.18f;
			for (int32 s = 0; s < 8; ++s)
			{
				const float Ang = UE_TWO_PI * s / 8.f;
				const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
				// Skip the stair entry sector facing South (-X) so the player walks right onto the sniper platform!
				if (Dir.X < -0.72f)
				{
					continue;
				}
				const FVector2D Mid = T.Center + Dir * PR;
				const float Yaw = FMath::RadiansToDegrees(Ang) + 90.f;
				AddBox(MatCastleTowerBox, O + FVector(Mid.X, Mid.Y, LookoutZ + 0.46f) * CM, FVector(PR * UE_TWO_PI / 8.f + 0.35f, 0.52f, 0.92f) * CM, YawQ(Yaw));
				if (CastleCrenelMesh)
				{
					AddMeshInstance(CastleCrenelMesh, MatCastleStoneTrim, FTransform(YawQ(Yaw), O + FVector(Mid.X, Mid.Y, LookoutZ + 0.92f) * CM, FVector(0.88f, 1.05f, 0.72f)), true);
				}
			}

			// 8 graceful pale-ivory belfry columns placed cleanly at the 8 vertices between the merlons!
			const float RoofBaseZ = LookoutZ + 4.2f;
			for (int32 k = 0; k < 8; ++k)
			{
				const float Ang = UE_TWO_PI * k / 8.f + UE_PI / 8.f;
				const FVector2D P = T.Center + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * (R - 0.12f);
				if (CastleColumnMesh)
				{
					AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(P.X, P.Y, LookoutZ) * CM, FVector(0.74f, 0.74f, 4.2f)), true);
				}
			}
			// Carved stone ring cornice + soaring royal slate-blue flared conical spire + gleaming burnished gold finial!
			Generated.Add(AddPrism(this, Root, C, (R + 0.65f) * CM, (RoofBaseZ - 0.1f) * CM, (RoofBaseZ + 0.65f) * CM, 12, MatCastleStoneTrim, false, Rot12));
			if (CastleRoofConeMesh)
			{
				AddMeshInstance(CastleRoofConeMesh, MatCastleSlateCone, FTransform(FQuat::Identity, O + FVector(T.Center.X, T.Center.Y, RoofBaseZ + 0.60f) * CM, FVector(R + 1.15f, R + 1.15f, 9.6f)), false);
			}
			if (CastleFinialMesh)
			{
				AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(T.Center.X, T.Center.Y, RoofBaseZ + 10.10f) * CM, FVector(1.1f, 1.1f, 2.5f)), false);
			}
		}
		else
		{
			// SOUTH CITADEL CORNER TOWERS (SW & SE):
			// Soaring monumental honeyed-limestone fortress drums rising to 14.3 m with lancet windows, carved
			// machicolations, steep royal-blue conical spires and golden finials!
			const float TopZ = GZ + T.Height;
			Generated.Add(AddPrism(this, Root, C, (R - 0.25f) * CM, RZ * CM, TopZ * CM, 12, MatCastleTower, true, Rot12));
			// Mid-shaft ivory molding ring & upper corbelled gallery cornice.
			Generated.Add(AddPrism(this, Root, C, (R + 0.12f) * CM, (RZ + 3.6f) * CM, (RZ + 3.95f) * CM, 12, MatCastleStoneTrim, false, Rot12));
			Generated.Add(AddPrism(this, Root, C, (R + 0.62f) * CM, (TopZ - 0.5f) * CM, (TopZ + 0.45f) * CM, 12, MatCastleStoneTrim, false, Rot12));
			// Tall Gothic dark-glass lancet windows facing into the courtyard & outward.
			for (int32 w = 0; w < 6; ++w)
			{
				const float Ang = UE_TWO_PI * w / 6.f;
				const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
				const FVector2D WP = T.Center + Dir * (R - 0.22f);
				const float Yaw = FMath::RadiansToDegrees(Ang);
				AddBox(MatCastleStoneTrim, O + FVector(WP.X, WP.Y, RZ + 5.7f) * CM, FVector(0.32f, 1.35f, 2.85f) * CM, YawQ(Yaw));
				AddBox(MatCastleGlass, O + FVector(WP.X + Dir.X * 0.08f, WP.Y + Dir.Y * 0.08f, RZ + 5.7f) * CM, FVector(0.24f, 0.92f, 2.40f) * CM, YawQ(Yaw));
			}
			// Steep royal slate-blue flared spire + golden finial.
			if (CastleRoofConeMesh)
			{
				AddMeshInstance(CastleRoofConeMesh, MatCastleSlateCone, FTransform(FQuat::Identity, O + FVector(T.Center.X, T.Center.Y, TopZ + 0.40f) * CM, FVector(R + 1.15f, R + 1.15f, 10.6f)), false);
			}
			if (CastleFinialMesh)
			{
				AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(T.Center.X, T.Center.Y, TopZ + 10.90f) * CM, FVector(1.15f, 1.15f, 2.6f)), false);
			}
		}

		// Dramatic billowing heraldic banners hung on the courtyard-facing diagonal of every corner tower!
		if (CastleBannerMesh && MatCastleBannerRed && MatCastleBannerBlue)
		{
			const FVector2D ToCenter = (-T.Center).GetSafeNormal();
			const FVector2D BP = T.Center + ToCenter * (R + 0.15f);
			const float BYaw = FMath::RadiansToDegrees(FMath::Atan2(ToCenter.Y, ToCenter.X));
			const float BZ = T.bLookout ? (LookoutZ - 0.35f) : (RZ + 5.8f);
			UMaterialInterface* BMat = T.bLookout ? MatCastleBannerBlue.Get() : MatCastleBannerRed.Get();
			AddMeshInstance(CastleBannerMesh, BMat, FTransform(YawQ(BYaw), O + FVector(BP.X, BP.Y, BZ) * CM, FVector(1.0f, 1.95f, 5.2f)), false);
		}

		ShadowCasters.Add(FShadowCaster::MakeTrunk(T.Center, R + 0.5f, GZ + T.Height + 7.f, 0.62f));
	}
}

// ------------------------------------------------------------------ South Grand Royal Keep & Enterable Vaulted Great Hall

void ALakeWorld::BuildCastleKeep()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	const float GZ = CastleLayout::GroundZ;
	const float RZ = CastleLayout::RampartZ;
	const float FX = CastleLayout::KeepFrontX; // -27.5
	const float BX = CastleLayout::KeepBackX;  // -41.5
	const float HY = CastleLayout::KeepHalfY;  // 15.5

	auto BoxM = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1, const FQuat& Rot = FQuat::Identity)
	{
		if (X1 - X0 < 0.01f || Y1 - Y0 < 0.01f || Z1 - Z0 < 0.01f)
		{
			return;
		}
		const FVector C = O + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM;
		AddBox(Mat, C, FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * CM, Rot);
	};

	// ----- South Curtain Wall Wings connecting Keep <-> SW & SE Corner Towers (completes 360° rampart loop!) -----
	for (const float Sign : { -1.f, 1.f })
	{
		const float Y0 = Sign < 0.f ? (CastleLayout::WallWestY + 1.f) : HY;
		const float Y1 = Sign < 0.f ? -HY : (CastleLayout::WallEastY - 1.f);
		BoxM(MatCastleStoneDark, -32.0f, -27.8f, Y0, Y1, GZ - 0.35f, GZ + 1.1f);
		BoxM(MatCastleStone, -31.8f, -28.0f, Y0, Y1, GZ + 1.1f, RZ - 0.25f);
		BoxM(MatCastleCobble, -32.14f, -26.5f, Sign < 0.f ? Y0 - 0.04f : Y0, Sign < 0.f ? Y1 : Y1 + 0.04f, RZ - 0.32f, RZ);
		// Outer South battlement parapet + merlons, open where the stairs come up from the ward's roof terrace.
		constexpr float GapA0 = 18.6f, GapA1 = 22.4f;
		BoxM(MatCastleStone, -32.1f, -31.2f, Y0, Sign < 0.f ? -GapA1 : GapA0, RZ, RZ + 1.0f);
		BoxM(MatCastleStone, -32.1f, -31.2f, Sign < 0.f ? -GapA0 : GapA1, Y1, RZ, RZ + 1.0f);
		for (float MY = Y0 + 1.5f; MY <= Y1 - 1.4f; MY += 2.7f)
		{
			if (CastleCrenelMesh && (FMath::Abs(MY) < GapA0 - 0.6f || FMath::Abs(MY) > GapA1 + 0.6f))
			{
				AddMeshInstance(CastleCrenelMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(-31.65f, MY, RZ + 1.0f) * CM, FVector(1.0f, 1.15f, 0.9f)), true);
			}
		}
		// Courtyard-side low rail (stops where the corner deck begins, so the way round the tower stays wide open!).
		const float RailY0 = Sign < 0.f ? -21.9f : (HY + 0.3f);
		const float RailY1 = Sign < 0.f ? (-HY - 0.3f) : 21.9f;
		BoxM(MatCastleStoneTrim, -27.0f, -26.5f, RailY0, RailY1, RZ, RZ + 0.72f);
		// Spacious inner corner deck wrapping smoothly around the SW / SE corner tower drum!
		const float CY0 = Sign < 0.f ? -26.5f : 22.0f;
		const float CY1 = Sign < 0.f ? -22.0f : 26.5f;
		BoxM(MatCastleCobble, -27.2f, -22.0f, CY0, CY1, RZ - 0.36f, RZ);
		if (CastleColumnMesh)
		{
			AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim,
				FTransform(FQuat::Identity, O + FVector(-22.6f, Sign * 22.6f, GZ) * CM, FVector(0.95f, 0.95f, RZ - GZ - 0.32f)), true);
		}
	}

	// ----- Ground Floor: Enterable Vaulted Great Hall (3 grand Gothic arched portals opening onto the courtyard!) -----
	// Meets the courtyard MatCastleFloor slab cleanly at KeepFrontX - 1.0 (no coplanar Z-fighting overlap).
	BoxM(MatCastleCobble, BX + 1.0f, FX - 1.0f, -HY, HY, GZ - 0.35f, GZ);
	// Back & side exterior walls of the Great Hall (all end inside the deck above, whose floor they flickered through).
	const float WallTop = RZ - 0.1f;
	BoxM(MatCastleStone, BX, BX + 1.8f, -HY, -3.5f, GZ, WallTop);
	BoxM(MatCastleStone, BX, BX + 1.8f,  3.5f,  HY, GZ, WallTop);
	BoxM(MatCastleStone, BX, BX + 1.8f, -3.6f, 3.6f, GZ + 4.4f, WallTop);
	BoxM(MatCastleStone, BX, FX, -HY - 0.4f, -HY + 1.4f, GZ, WallTop);
	BoxM(MatCastleStone, BX, FX,  HY - 1.4f,  HY + 0.4f, GZ, WallTop);

	// Massive Dark-Oak & Wrought-Iron Royal Portcullis Gate recessed in the South back wall! Its own components (not
	// batched) so the day-4 giant of CASTLE DEFENCE can smash it (BreakCastleGate).
	auto GatePart = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1)
	{
		if (!CubeMesh)
		{
			return;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(CubeMesh);
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetWorldLocation(O + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM);
		C->SetWorldScale3D(FVector(X1 - X0, Y1 - Y0, Z1 - Z0));
		C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		C->RegisterComponent();
		Generated.Add(C);
		CastleGateParts.Add(C);
	};
	GatePart(MatCastleWood, BX + 0.15f, BX + 0.65f, -3.5f, 3.5f, GZ, GZ + 4.45f);
	// Vertical & horizontal wrought-iron portcullis grate bars in front of the heavy oak doors.
	for (float GY = -3.1f; GY <= 3.15f; GY += 0.62f)
	{
		GatePart(MatCastleIron, BX + 0.80f, BX + 0.94f, GY - 0.07f, GY + 0.07f, GZ, GZ + 4.35f);
	}
	for (float GZBar = GZ + 0.65f; GZBar <= GZ + 3.95f; GZBar += 0.78f)
	{
		GatePart(MatCastleIron, BX + 0.78f, BX + 0.96f, -3.4f, 3.4f, GZBar - 0.06f, GZBar + 0.06f);
	}
	// What is left of it once a giant has broken in: jagged stumps on the hinges, bent bars, planks flung into the hall.
	const struct { bool bIron; FVector Pos; FVector Size; FRotator Rot; } Wreck[] = {
		{ false, FVector(0.40f, -3.20f, 1.55f), FVector(0.45f, 0.55f, 3.10f), FRotator(0.f, 0.f, -4.f) },
		{ false, FVector(0.42f, -2.72f, 0.75f), FVector(0.40f, 0.50f, 1.50f), FRotator(0.f, 8.f, -11.f) },
		{ false, FVector(0.40f,  3.22f, 1.90f), FVector(0.45f, 0.50f, 3.80f), FRotator(0.f, 0.f, 3.f) },
		{ false, FVector(0.45f,  2.78f, 0.55f), FVector(0.40f, 0.52f, 1.10f), FRotator(0.f, -10.f, 14.f) },
		{ false, FVector(0.40f, -2.65f, 4.10f), FVector(0.40f, 0.95f, 0.45f), FRotator(0.f, 0.f, -13.f) },
		{ false, FVector(2.60f, -2.30f, 0.09f), FVector(2.90f, 0.55f, 0.16f), FRotator(0.f, 27.f, 0.f) },
		{ false, FVector(3.90f,  1.90f, 0.09f), FVector(2.30f, 0.50f, 0.16f), FRotator(0.f, -38.f, 0.f) },
		{ false, FVector(1.90f,  2.60f, 0.20f), FVector(1.70f, 0.48f, 0.15f), FRotator(9.f, 64.f, 0.f) },
		{ false, FVector(5.60f, -0.70f, 0.09f), FVector(1.30f, 0.42f, 0.15f), FRotator(0.f, 81.f, 0.f) },
		{ true,  FVector(1.00f, -2.95f, 1.20f), FVector(0.13f, 0.13f, 2.40f), FRotator(-14.f, 0.f, -7.f) },
		{ true,  FVector(1.05f,  2.95f, 0.95f), FVector(0.13f, 0.13f, 1.90f), FRotator(-20.f, 0.f, 9.f) },
		{ true,  FVector(3.10f,  0.60f, 0.07f), FVector(2.60f, 0.13f, 0.12f), FRotator(0.f, 52.f, 0.f) },
		{ true,  FVector(4.50f, -2.60f, 0.07f), FVector(1.90f, 0.13f, 0.12f), FRotator(0.f, -24.f, 0.f) },
	};
	for (const auto& W : Wreck)
	{
		if (!CubeMesh)
		{
			break;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(CubeMesh);
		if (UMaterialInterface* Mat = W.bIron ? MatCastleIron : MatCastleWood)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetWorldLocationAndRotation(O + (FVector(BX, 0.f, GZ) + W.Pos) * CM, W.Rot);
		C->SetWorldScale3D(W.Size);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetVisibility(false);
		C->RegisterComponent();
		Generated.Add(C);
		CastleGateWreck.Add(C);
	}
	if (CastleArchMesh)
	{
		AddMeshInstance(CastleArchMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(BX + 1.15f, 0.f, GZ + 2.5f) * CM, FVector(1.38f, 7.2f, 2.5f)), false);
	}

	// Front Arcade Wall of the Great Hall: 3 monumental Gothic portals (Y = -7.1, 0.0, +7.1; wide open bays!).
	BoxM(MatCastleStone, FX - 1.4f, FX + 0.2f, -HY, -10.4f, GZ, WallTop);
	BoxM(MatCastleStone, FX - 1.4f, FX + 0.2f,  10.4f, HY, GZ, WallTop);
	for (const float PY : { -10.4f, -3.8f, 3.8f, 10.4f })
	{
		BoxM(MatCastleStoneTrim, FX - 1.5f, FX + 0.35f, PY - 0.72f, PY + 0.72f, GZ, GZ + 3.15f);
	}
	const struct { float Y0; float Y1; } Portals[] = { { -10.4f, -3.8f }, { -3.8f, 3.8f }, { 3.8f, 10.4f } };
	for (const auto& P : Portals)
	{
		const float MidY = (P.Y0 + P.Y1) * 0.5f;
		const float Span = P.Y1 - P.Y0;
		if (CastleArchMesh)
		{
			AddMeshInstance(CastleArchMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(FX - 0.55f, MidY, GZ + 2.95f) * CM, FVector(1.75f, Span, 2.55f)), false);
		}
	}
	// Interior Great Hall vaulted ceiling beams & grand octagonal pillars.
	BoxM(MatCastleWood, BX + 1.5f, FX, -HY + 1.2f, HY - 1.2f, RZ - 0.55f, RZ - 0.32f);
	for (const float CX : { -36.5f, -32.2f })
	{
		for (const float CY : { -6.5f, 6.5f })
		{
			if (CastleColumnMesh)
			{
				AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(CX, CY, GZ) * CM, FVector(1.25f, 1.25f, RZ - GZ - 0.45f)), true);
			}
		}
	}
	// Warm amber candlelight glow inside the vaulted Great Hall (mobile has no GI bounce!).
	for (const float LY : { -7.5f, 0.f, 7.5f })
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		Light->SetupAttachment(Root);
		Light->SetWorldLocation(O + FVector(-33.5f, LY, GZ + 3.6f) * CM);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(36.f);
		Light->SetAttenuationRadius(1250.f);
		Light->SetLightColor(FLinearColor(1.f, 0.80f, 0.50f));
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		Generated.Add(Light);
	}

	// ----- Second Level: Royal Keep Balcony & Central Overlook Terrace (Z = RampartZ = 5.9 m) -----
	// Full stone deck covering the entire Great Hall roof including the side wings beside the upper Donjon!
	BoxM(MatCastleCobble, BX - 0.2f, FX + 0.8f, -HY - 0.5f, HY + 0.5f, RZ - 0.35f, RZ);
	// Low stone coping parapet capping the outer side-wing terraces behind the flanking Donjon turrets.
	for (const float Sign : { -1.f, 1.f })
	{
		BoxM(MatCastleStoneTrim, BX - 0.2f, -32.2f, Sign > 0.f ? (HY - 0.4f) : (-HY - 0.4f), Sign > 0.f ? (HY + 0.4f) : (-HY + 0.4f), RZ, RZ + 0.85f);
		BoxM(MatCastleStoneTrim, BX - 0.2f, BX + 0.6f, Sign > 0.f ? 11.4f : -HY, Sign > 0.f ? HY : -11.4f, RZ, RZ + 0.85f);
	}
	// Projecting central Royal Overlook Balcony jutting out toward the fountain!
	BoxM(MatCastleStoneTrim, FX + 0.2f, FX + 3.4f, -5.8f, 5.8f, RZ - 0.48f, RZ);
	BoxM(MatCastleCobble, FX + 0.17f, FX + 3.1f, -5.5f, 5.5f, RZ - 0.06f, RZ + 0.02f);
	// Stepped corbels supporting the central balcony overhang.
	for (float CY = -4.6f; CY <= 4.7f; CY += 2.3f)
	{
		BoxM(MatCastleStoneTrim, FX + 0.1f, FX + 2.9f, CY - 0.32f, CY + 0.32f, RZ - 0.95f, RZ - 0.48f);
		BoxM(MatCastleStoneTrim, FX + 0.1f, FX + 1.8f, CY - 0.28f, CY + 0.28f, RZ - 1.45f, RZ - 0.95f);
	}
	// Carved stone crenellated parapet along the Royal Balcony overlooking the courtyard.
	BoxM(MatCastleStoneTrim, FX + 2.85f, FX + 3.40f, -5.8f, 5.8f, RZ, RZ + 0.92f);
	BoxM(MatCastleStoneTrim, FX + 0.2f, FX + 3.40f, -5.8f, -5.3f, RZ, RZ + 0.92f);
	BoxM(MatCastleStoneTrim, FX + 0.2f, FX + 3.40f,  5.3f,  5.8f, RZ, RZ + 0.92f);
	BoxM(MatCastleStoneTrim, FX + 0.2f, FX + 0.72f, -HY, -5.8f, RZ, RZ + 0.85f);
	BoxM(MatCastleStoneTrim, FX + 0.2f, FX + 0.72f,  5.8f,  HY, RZ, RZ + 0.85f);
	for (float MY = -4.5f; MY <= 4.6f; MY += 3.0f)
	{
		if (CastleCrenelMesh)
		{
			AddMeshInstance(CastleCrenelMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(FX + 3.12f, MY, RZ + 0.92f) * CM, FVector(0.85f, 1.0f, 0.72f)), true);
		}
	}

	// ----- Upper Royal Citadel Donjon (soaring honeyed-limestone palace keep with royal-blue gable roof & twin spire turrets!) -----
	const float DX0 = BX - 1.0f;  // -42.5
	const float DX1 = -32.2f;     // front facade sits cleanly behind the walkable 5.5 m Royal Balcony!
	const float DHY = 11.4f;
	const float DonjonTop = 19.2f;
	BoxM(MatCastleStone, DX0, DX1, -DHY, DHY, RZ, DonjonTop - 0.1f);
	// Horizontal pale-ivory architectural string-courses dividing the Donjon into noble stories.
	for (const float BandZ : { RZ + 4.8f, RZ + 9.6f, DonjonTop - 0.55f })
	{
		BoxM(MatCastleStoneTrim, DX0 - 0.25f, DX1 + 0.30f, -DHY - 0.30f, DHY + 0.30f, BandZ, BandZ + 0.55f);
	}
	// Stepped corner quoins (alternating pale ivory dressed corner stones on the front facade edges!).
	for (const float Side : { -1.f, 1.f })
	{
		for (int32 q = 0; q < 14; ++q)
		{
			const float QZ0 = RZ + q * 0.95f;
			const float QW = (q % 2 == 0) ? 1.35f : 0.85f;
			const float QY = Side * (DHY - QW * 0.5f + 0.14f);
			BoxM(MatCastleStoneTrim, DX1 - 0.6f, DX1 + 0.22f, QY - QW * 0.5f, QY + QW * 0.5f, QZ0, QZ0 + 0.78f);
		}
	}
	// Tall Gothic Royal Lancet Windows across the courtyard-facing Donjon facade (neatly framed inside each story below eaves).
	for (const float RowZ : { RZ + 1.1f, RZ + 5.6f, RZ + 9.7f })
	{
		const float WH = RowZ > RZ + 9.f ? 2.15f : 2.95f;
		for (const float WY : { -6.6f, 0.f, 6.6f })
		{
			const float WW = (FMath::Abs(WY) < 0.5f) ? 2.8f : 1.9f;
			BoxM(MatCastleStoneTrim, DX1 - 0.15f, DX1 + 0.30f, WY - WW * 0.5f - 0.25f, WY + WW * 0.5f + 0.25f, RowZ - 0.22f, RowZ + WH + 0.25f);
			BoxM(MatCastleGlass, DX1 - 0.05f, DX1 + 0.36f, WY - WW * 0.5f, WY + WW * 0.5f, RowZ, RowZ + WH);
			// Crisp ivory window cross mullions.
			BoxM(MatCastleStoneTrim, DX1 + 0.25f, DX1 + 0.42f, WY - 0.09f, WY + 0.09f, RowZ + 0.02f, RowZ + WH - 0.02f);
			BoxM(MatCastleStoneTrim, DX1 + 0.25f, DX1 + 0.42f, WY - WW * 0.5f + 0.02f, WY + WW * 0.5f - 0.02f, RowZ + WH * 0.58f - 0.08f, RowZ + WH * 0.58f + 0.08f);
			if (CastleArchMesh)
			{
				AddMeshInstance(CastleArchMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(DX1 + 0.18f, WY, RowZ + WH - 0.15f) * CM, FVector(0.52f, WW + 0.48f, 0.90f)), false);
			}
		}
	}

	// Steeply Pitched Royal Slate-Blue Gable Roof (ridge running East-West along Y, 48° pitch!) + gleaming Golden Ridge Cresting!
	{
		const float PitchDeg = 48.f;
		const float Pitch = FMath::DegreesToRadians(PitchDeg);
		const float SpanX = DX1 - DX0;
		const float Over = 0.85f;
		const float HalfRun = SpanX * 0.5f + Over;
		const float MidX = (DX0 + DX1) * 0.5f;
		const float EaveZ = DonjonTop - Over * FMath::Tan(Pitch);
		const float RidgeZ = DonjonTop + (SpanX * 0.5f) * FMath::Tan(Pitch);
		const float SlabLen = HalfRun / FMath::Cos(Pitch) + 0.25f;
		const float Thick = 0.32f;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Sign = Side == 0 ? 1.f : -1.f; // front (+X) vs back (-X)
			const float EaveX = Side == 0 ? (DX1 + Over) : (DX0 - Over);
			const FVector Eave(EaveX, 0.f, EaveZ);
			const FVector Ridge(MidX, 0.f, RidgeZ);
			const FVector Normal(Sign * FMath::Sin(Pitch), 0.f, FMath::Cos(Pitch));
			const FVector Center = (Eave + Ridge) * 0.5f + Normal * (Thick * 0.5f);
			const FQuat Rot(FVector::RightVector, Sign * Pitch);
			AddBox(MatCastleSlateRoof, O + Center * CM, FVector(SlabLen, DHY * 2.f + 1.8f, Thick) * CM, Rot);
		}
		// Stepped limestone gable ends sealing both Y ends under the steep blue roof.
		constexpr int32 GableSteps = 10;
		const float GH = (RidgeZ - DonjonTop) / GableSteps;
		for (int32 k = 0; k < GableSteps; ++k)
		{
			const float Z0 = DonjonTop + k * GH;
			const float Half = FMath::Max(SpanX * 0.5f - (k + 0.9f) * GH / FMath::Tan(Pitch), 0.15f);
			BoxM(MatCastleStone, MidX - Half, MidX + Half, -DHY, -DHY + 0.9f, Z0, Z0 + GH);
			BoxM(MatCastleStone, MidX - Half, MidX + Half,  DHY - 0.9f,  DHY, Z0, Z0 + GH);
		}
		// Gleaming Golden Ridge Beam & Twin Roof Spire Finials!
		BoxM(MatCastleGold, MidX - 0.24f, MidX + 0.24f, -DHY - 0.5f, DHY + 0.5f, RidgeZ - 0.15f, RidgeZ + 0.45f);
		for (const float FY : { -8.5f, 0.f, 8.5f })
		{
			if (CastleFinialMesh)
			{
				const float S = FMath::Abs(FY) < 0.5f ? 1.35f : 0.9f;
				AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(MidX, FY, RidgeZ + 0.40f) * CM, FVector(S, S, S * 2.4f)), false);
			}
		}
	}

	// Twin Soaring Keep Flanking Spire Turrets framing the Royal Donjon (rising 31.5 m into the sky!!).
	for (const float Sign : { -1.f, 1.f })
	{
		const FVector2D TC(DX1 + 0.4f, Sign * DHY);
		const FVector C = O + FVector(TC.X, TC.Y, 0.f) * CM;
		const float TR = 3.1f;
		const float TTop = 21.8f;
		Generated.Add(AddPrism(this, Root, C, (TR + 0.3f) * CM, RZ * CM, (RZ + 1.2f) * CM, 12, MatCastleStoneTrim, true, UE_PI / 12.f));
		Generated.Add(AddPrism(this, Root, C, TR * CM, (RZ + 1.1f) * CM, TTop * CM, 12, MatCastleTower, true, UE_PI / 12.f));
		Generated.Add(AddPrism(this, Root, C, (TR + 0.42f) * CM, (TTop - 0.45f) * CM, (TTop + 0.35f) * CM, 12, MatCastleStoneTrim, false, UE_PI / 12.f));
		if (CastleRoofConeMesh)
		{
			AddMeshInstance(CastleRoofConeMesh, MatCastleSlateCone, FTransform(FQuat::Identity, O + FVector(TC.X, TC.Y, TTop + 0.30f) * CM, FVector(TR + 0.78f, TR + 0.78f, 8.6f)), false);
		}
		if (CastleFinialMesh)
		{
			AddMeshInstance(CastleFinialMesh, MatCastleGold, FTransform(FQuat::Identity, O + FVector(TC.X, TC.Y, TTop + 8.80f) * CM, FVector(0.95f, 0.95f, 2.3f)), false);
		}
	}

	// The Keep's back, over the ward's roof terrace: a carved portal round the gate, banners beside it, three rows of
	// lancet windows in the Donjon and buttresses at its corners.
	for (const float Sign : { -1.f, 1.f })
	{
		BoxM(MatCastleStoneTrim, BX - 0.45f, BX + 0.2f, Sign * 4.1f - 0.55f, Sign * 4.1f + 0.55f, GZ, GZ + 4.7f);
		BoxM(MatCastleStoneTrim, BX - 0.55f, BX + 0.2f, Sign * 4.1f - 0.7f, Sign * 4.1f + 0.7f, GZ, GZ + 0.5f);
		BoxM(MatCastleStone, BX - 0.9f, BX + 0.2f, Sign * 15.f - 0.8f, Sign * 15.f + 0.8f, GZ, RZ - 0.6f);
		BoxM(MatCastleStone, DX0 - 0.7f, DX0 + 0.2f, Sign * 10.6f - 0.8f, Sign * 10.6f + 0.8f, RZ - 0.6f, DonjonTop - 1.8f);
		BoxM(MatCastleStoneTrim, DX0 - 0.85f, DX0 + 0.2f, Sign * 10.6f - 0.9f, Sign * 10.6f + 0.9f, DonjonTop - 1.8f, DonjonTop - 1.4f);
		if (CastleBannerMesh && MatCastleBannerRed && MatCastleBannerBlue)
		{
			AddMeshInstance(CastleBannerMesh, Sign > 0.f ? MatCastleBannerRed : MatCastleBannerBlue, FTransform(YawQ(180.f), O + FVector(BX - 0.15f, Sign * 8.8f, RZ - 0.7f) * CM, FVector(1.f, 1.9f, 4.2f)), false);
		}
	}
	BoxM(MatCastleStoneTrim, BX - 0.6f, BX + 0.2f, -4.8f, 4.8f, GZ + 4.45f, GZ + 4.85f);
	BoxM(MatCastleStoneTrim, DX0 - 0.3f, BX + 0.2f, -HY - 0.54f, HY + 0.54f, RZ - 0.45f, RZ + 0.05f);
	for (const float RowZ : { RZ + 1.1f, RZ + 5.6f, RZ + 9.8f })
	{
		const float WH = RowZ > RZ + 9.f ? 1.9f : 2.7f;
		for (const float WY : { -6.4f, 0.f, 6.4f })
		{
			BoxM(MatCastleGlass, DX0 - 0.12f, DX0 + 0.1f, WY - 0.85f, WY + 0.85f, RowZ, RowZ + WH);
			BoxM(MatCastleStoneTrim, DX0 - 0.3f, DX0 + 0.1f, WY - 1.15f, WY + 1.15f, RowZ - 0.3f, RowZ);
			if (CastleArchMesh)
			{
				AddMeshInstance(CastleArchMesh, MatCastleStoneTrim, FTransform(FQuat::Identity, O + FVector(DX0 - 0.1f, WY, RowZ + WH - 0.5f) * CM, FVector(0.42f, 2.3f, 0.95f)), false);
			}
		}
	}

	// Two Monumental Crimson Royal Banners billowing proudly down the Keep facade!
	if (CastleBannerMesh && MatCastleBannerRed)
	{
		for (const float BY : { -3.5f, 3.5f })
		{
			AddMeshInstance(CastleBannerMesh, MatCastleBannerRed, FTransform(FQuat::Identity, O + FVector(DX1 + 0.55f, BY, DonjonTop - 1.2f) * CM, FVector(1.0f, 2.35f, 7.4f)), false);
		}
	}

	ShadowCasters.Add(FShadowCaster::MakeBox(FVector2D((DX0 + DX1) * 0.5f, 0.f), FVector2D((DX1 - DX0) * 0.5f + 2.5f, HY), 0.f, DonjonTop + 5.f, 0.65f));
}

// ------------------------------------------------------------------ All Walkable Stone Staircases

void ALakeWorld::BuildCastleStairs()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	const TArray<CastleLayout::FStairFlight> Flights = CastleLayout::Stairs();

	for (int32 f = 0; f < Flights.Num(); ++f)
	{
		const CastleLayout::FStairFlight& S = Flights[f];
		const FVector2D Delta = S.EndXY - S.StartXY;
		const float Run = Delta.Size();
		if (Run < 0.1f || S.Steps <= 0)
		{
			continue;
		}
		const FVector2D Dir = Delta / Run;
		const FVector2D Side(-Dir.Y, Dir.X);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		const FQuat Rot = YawQ(Yaw);

		if (S.bLower)
		{
			// One of the lower storeys' flights: solid steps (one mesh with carved lion stone below and step stone on treads),
			// plus a sloping handrail on the open side (the others stand against the outer wall; the one up to the rampart is open on both).
			const bool bIndoors = FMath::Abs(S.StartXY.Y) > 25.f;
			UMaterialInterface* const Stone = bIndoors ? Shade(MatCastleStone) : MatCastleStone.Get();
			UMaterialInterface* const Steps = bIndoors ? Shade(MatCastleSteps) : MatCastleSteps.Get();
			Generated.Add(AddFlight(this, Root, O, S, Stone, Steps, bIndoors ? Shade(MatCastleRailStone) : MatCastleRailStone.Get(), bIndoors));
			for (const float LR : { -1.f, 1.f })
			{
				const FVector2D P = (S.StartXY + S.EndXY) * 0.5f + Side * (LR * (S.Width * 0.5f + 0.15f));
				if (!bIndoors || FMath::Abs(P.Y) < FMath::Abs(S.StartXY.Y))
				{
					Generated.Add(AddHandrail(this, Root, O, S, LR, 0.27f, 0.03f, bIndoors ? Shade(MatCastleRailStone) : MatCastleRailStone.Get(), bIndoors));
				}
			}
			continue;
		}

		// Upper flights: one seamless mesh with carved lion stone below the steps and step stone on treads.
		// Elevated rampart-to-lookout flights use a vaulted 0.65 m stringer so there's open headroom underneath.
		const bool bLookoutFlight = S.StartZ > CastleLayout::TerraceZ + 0.5f;
		Generated.Add(AddFlight(this, Root, O, S, MatCastleStone, MatCastleSteps, MatCastleRailStone, false, bLookoutFlight));

		// Clean top landing platform connecting the top step seamlessly into the destination terrace/rampart/lookout!
		const bool bGrandFlight = (f == 0 || f == 1);
		if (bGrandFlight)
		{
			const float SignY = S.StartXY.Y < 0.f ? -1.f : 1.f;
			const FVector2D LandC = S.EndXY + Dir * 1.7f + FVector2D(0.f, SignY * 0.8f);
			AddBox(MatCastleCobble, O + FVector(LandC.X, LandC.Y, S.EndZ - 0.18f) * CM, FVector(3.6f, S.Width + 2.0f, 0.36f) * CM, Rot);
			// Carved stone columns supporting the landing balcony cleanly down to the courtyard!
			for (const float OX : { -1.3f, 1.3f })
			{
				if (CastleColumnMesh)
				{
					AddMeshInstance(CastleColumnMesh, MatCastleStoneTrim,
						FTransform(FQuat::Identity, O + FVector(LandC.X + OX, S.EndXY.Y - SignY * (S.Width * 0.5f - 0.25f), CastleLayout::GroundZ) * CM, FVector(0.85f, 0.85f, S.EndZ - CastleLayout::GroundZ - 0.32f)), true);
				}
			}
		}
		else if (bLookoutFlight)
		{
			// Stone bridge extending from top step (X=25.0) straight onto the NW/NE circular sniper lookout deck!
			const FVector2D BridgeC = S.EndXY + Dir * 2.2f;
			AddBox(MatCastleStone, O + FVector(BridgeC.X, BridgeC.Y, S.EndZ - 0.27f) * CM, FVector(4.6f, S.Width + 0.3f, 0.36f) * CM, Rot);
			AddBox(MatCastleSteps, O + FVector(BridgeC.X, BridgeC.Y, S.EndZ - 0.055f) * CM, FVector(4.6f, S.Width + 0.3f, 0.08f) * CM, Rot);
		}

		// Handrails on both sides (not on the grand stairs in the middle and up to the lookouts).
		if (!bLookoutFlight && S.Width < 10.f)
		{
			for (const float LR : { -1.f, 1.f })
			{
				Generated.Add(AddHandrail(this, Root, O, S, LR, 0.36f, 0.075f, MatCastleRailStone, false));
			}
		}
	}
}

// ------------------------------------------------------------------ Outside 3D Mountains & 3D/2D Valley Forest + Courtyard Blossom Trees

void ALakeWorld::BuildCastleOutsideScenery()
{
	using namespace CastleBuildLocal;
	const FVector O = GetActorLocation();
	FRandomStream Rng(Seed + 77);

	// 1. Ring of Broad, Natural Distant 3D Alpine Mountain Ranges framing the valley horizon!
	// Deliberately dips into a wide sunlit alpine valley pass directly North (|Theta| < 0.42) so the open
	// Sky-Terrace showcases huge crisp blue sky + the sparkling valley lake + clean sightlines for flying enemies!
	if (MountainMeshes.Num() > 0 && MatMountain)
	{
		TArray<TArray<FTransform>> PeakT;
		PeakT.SetNum(MountainMeshes.Num());
		constexpr int32 NumPeaks = 44;
		constexpr float Deeper = 28.f; // they stand on the deep valley's floor
		const FVector2D Middle((CastleLayout::WallNorthX + CastleLayout::WardSouthX) * 0.5f, 0.f);
		auto Outline = [](float Theta) // from the castle's middle to its outer wall in that direction
		{
			return FMath::Min((CastleLayout::WallNorthX - CastleLayout::WardSouthX) * 0.5f / FMath::Max(FMath::Abs(FMath::Cos(Theta)), 0.01f),
				CastleLayout::OuterOutY / FMath::Max(FMath::Abs(FMath::Sin(Theta)), 0.01f));
		};
		for (int32 i = 0; i < NumPeaks; ++i)
		{
			const float Theta = -UE_PI + UE_TWO_PI * (float(i) + Rng.FRandRange(-0.22f, 0.22f)) / NumPeaks;
			const float AbsNorth = FMath::Abs(Theta); // 0 = dead North (+X)
			const bool bNorthPass = AbsNorth < 0.38f;
			const float BaseZ = -26.f - Deeper;
			const float Width = Rng.FRandRange(100.f, 150.f);
			// Its foot (it is ~1.2 x Width in radius) stays well clear of the castle's outline.
			const float Dist = Outline(Theta) + (bNorthPass ? 95.f : 70.f) + Width * 1.15f + Rng.FRandRange(0.f, 25.f);
			const FVector2D P = Middle + FVector2D(FMath::Cos(Theta), FMath::Sin(Theta)) * Dist;
			const float Height = Deeper + (bNorthPass ? Rng.FRandRange(46.f, 68.f) : Rng.FRandRange(64.f, 102.f));
			const int32 Variant = Rng.RandRange(0, MountainMeshes.Num() - 1);
			PeakT[Variant].Add(FTransform(YawQ(Rng.FRandRange(0.f, 360.f)), O + FVector(P.X, P.Y, BaseZ) * CM, FVector(Width, Width * Rng.FRandRange(0.8f, 1.25f), Height)));
		}
		// Outer towering panoramic alpine range (visible from high up when carried by a flyer over the cliffs!)
		constexpr int32 OuterPeaks = 32;
		for (int32 i = 0; i < OuterPeaks; ++i)
		{
			const float Theta = -UE_PI + UE_TWO_PI * (float(i) + 0.5f) / OuterPeaks;
			const float Dist = Outline(Theta) + Rng.FRandRange(330.f, 395.f);
			const FVector2D P = Middle + FVector2D(FMath::Cos(Theta), FMath::Sin(Theta)) * Dist;
			const float Width = Rng.FRandRange(145.f, 220.f);
			const float Height = Deeper + Rng.FRandRange(95.f, 145.f);
			const int32 Variant = Rng.RandRange(0, MountainMeshes.Num() - 1);
			PeakT[Variant].Add(FTransform(YawQ(Rng.FRandRange(0.f, 360.f)), O + FVector(P.X, P.Y, -32.f - Deeper) * CM, FVector(Width, Width * Rng.FRandRange(0.85f, 1.2f), Height)));
		}
		for (int32 v = 0; v < MountainMeshes.Num(); ++v)
		{
			if (PeakT[v].Num() > 0)
			{
				MakeFoliage(MountainMeshes[v], MatMountain, false, false, 0.f)->AddInstances(PeakT[v], false, true, false);
			}
		}
	}

	// 1b. The crag the castle stands on, seen from high up when a flyer carries somebody off and throws them down: big
	// boulders all over its slopes, and soft mist hanging in the valley round its foot.
	if (RockMeshes.Num() > 0)
	{
		TArray<TArray<FTransform>> RockT;
		RockT.SetNum(RockMeshes.Num());
		for (int32 i = 0; i < 90; ++i)
		{
			// A point of the castle's outline (North, East, South, West side), then outwards.
			const float HX = (CastleLayout::WallNorthX - CastleLayout::WardSouthX) * 0.5f, HY = CastleLayout::OuterOutY;
			const float MX = (CastleLayout::WallNorthX + CastleLayout::WardSouthX) * 0.5f;
			const float Out = Rng.FRandRange(3.5f, 34.f);
			const int32 Side = i % 6; // the long sides get twice as many
			const float Sign = Side % 2 ? 1.f : -1.f;
			const FVector2D P = Side < 2 ? FVector2D(MX + Sign * (HX + Out), Rng.FRandRange(-HY - Out, HY + Out)) : FVector2D(MX + Rng.FRandRange(-HX - Out, HX + Out), Sign * (HY + Out));
			if (P.X < CastleLayout::WardSouthX && FMath::Abs(P.Y) < 8.f)
			{
				continue; // the road to the main gate
			}
			const float Scale = Rng.FRandRange(3.5f, 9.f);
			RockT[i % RockMeshes.Num()].Add(FTransform(FRotator(Rng.FRandRange(-25.f, 25.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-25.f, 25.f)).Quaternion(),
				O + FVector(P.X, P.Y, CastleLayout::TerrainHeight(P.X, P.Y) - Scale * 0.12f) * CM, FVector(Scale, Scale * Rng.FRandRange(0.8f, 1.2f), Scale * Rng.FRandRange(0.8f, 1.3f))));
		}
		for (int32 v = 0; v < RockMeshes.Num(); ++v)
		{
			if (RockT[v].Num() > 0)
			{
				MakeFoliage(RockMeshes[v], MatRock, false, false, 0.f)->AddInstances(RockT[v], false, true, false);
			}
		}
	}
	if (UMaterialInterface* FogMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_FogSheet.M_FogSheet"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UMaterialInstanceDynamic* MistMat = UMaterialInstanceDynamic::Create(FogMat, this);
		MistMat->SetVectorParameterValue(TEXT("FogColor"), FLinearColor(0.62f, 0.72f, 0.84f, 1.f));
		// Flat discs, thickest in the middle and gone at the rim (the vertex colour's alpha): one mesh for all of them.
		TArray<FVector> V, N;
		TArray<FColor> C;
		TArray<int32> T;
		constexpr int32 Sides = 14;
		for (int32 i = 0; i < 26; ++i)
		{
			const float Ang = UE_TWO_PI * float(i) / 26.f + Rng.FRandRange(-0.1f, 0.1f);
			const FVector2D Dir(FMath::Cos(Ang), FMath::Sin(Ang));
			const float Far = Rng.FRandRange(34.f, 105.f);
			const FVector2D At = FVector2D(-31.f, 0.f) + Dir * FVector2D(66.f, 32.f) + Dir * Far;
			const FVector Mid = O + FVector(At.X, At.Y, Rng.FRandRange(-37.f, -29.f)) * CM;
			const float RX = Rng.FRandRange(20.f, 36.f), RY = RX * Rng.FRandRange(0.6f, 0.9f), Turn = Rng.FRandRange(0.f, UE_PI);
			const int32 First = V.Add(Mid);
			N.Add(FVector::UpVector);
			C.Add(FColor(255, 255, 255, uint8(Rng.RandRange(70, 105))));
			for (int32 k = 0; k < Sides; ++k)
			{
				const float A = UE_TWO_PI * k / Sides;
				V.Add(Mid + FVector(FVector2D(FMath::Cos(A) * RX, FMath::Sin(A) * RY).GetRotated(FMath::RadiansToDegrees(Turn)), 0.f) * CM);
				N.Add(FVector::UpVector);
				C.Add(FColor(255, 255, 255, 0));
				T.Append({ First, First + 1 + (k + 1) % Sides, First + 1 + k });
			}
		}
		UProceduralMeshComponent* Mist = NewObject<UProceduralMeshComponent>(this, TEXT("CastleMist"), RF_Transient);
		Mist->SetupAttachment(Root);
		Mist->bUseAsyncCooking = false;
		Mist->CreateMeshSection(0, V, T, N, TArray<FVector2D>(), C, TArray<FProcMeshTangent>(), false);
		Mist->SetMaterial(0, MistMat);
		Mist->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mist->SetCastShadow(false);
		Mist->SetMobility(EComponentMobility::Static);
		Mist->RegisterComponent();
		Generated.Add(Mist);
	}

	// 2. Courtyard Ornamental Blossom Trees (ALWAYS full 3D!) + Outside Valley Pine/Broadleaf Forest (with 3D/2D TreeSwap!).
	TreeSwap = nullptr;
	const bool bNice = NiceLeafy.Num() > 0 && NicePine.Num() > 0 && NiceTwisted.Num() > 0 && MatNiceBark && MatNiceLeaves;
	if (!bNice)
	{
		return;
	}
	TMap<UStaticMesh*, TArray<FTransform>> HeroT; // 4 courtyard hero trees: never downgraded to dark 2D billboards
	TMap<UStaticMesh*, TArray<FTransform>> NiceT; // outside valley forest trees: auto 3D/2D swap
	TArray<FTransform> CourtyardTrunkCollide;
	auto AddNice = [&](const FVector2D& P, int32 Kind, float Scale, bool bHeroCourtyard)
	{
		const TArray<TObjectPtr<UStaticMesh>>& Pool = Kind == 0 ? NiceLeafy : (Kind == 1 ? NiceTwisted : NicePine);
		UStaticMesh* Mesh = Pool[Rng.RandRange(0, Pool.Num() - 1)];
		const FQuat Yaw = YawQ(Rng.FRandRange(0.f, 360.f));
		const float Z = CastleLayout::TerrainHeight(P.X, P.Y);
		const FVector Base = O + FVector(P.X, P.Y, Z - 0.12f) * CM;
		(bHeroCourtyard ? HeroT : NiceT).FindOrAdd(Mesh).Add(FTransform(Yaw, Base, FVector(Scale)));
		if (bHeroCourtyard)
		{
			CourtyardTrunkCollide.Add(FTransform(Yaw, Base, FVector(0.32f * Scale, 0.32f * Scale, 3.f)));
			const FBox Box = Mesh->GetBoundingBox();
			const float Top = Box.Max.Z * Scale / CM;
			const float Rad = FMath::Max(Box.GetSize().X, Box.GetSize().Y) * 0.5f * Scale / CM * 0.78f;
			const float Ctr = FMath::Max(Top - Rad, Rad * 0.9f);
			TArray<FShadowCaster>& Casters = CastleLayout::InYard(P.X, P.Y) ? YardShadowCasters : ShadowCasters;
			Casters.Add(FShadowCaster::MakeBlob(P, Rad, Ctr - Rad, Ctr + Rad, 0.45f));
			Casters.Add(FShadowCaster::MakeTrunk(P, 0.2f * Scale, Ctr, 0.5f));
		}
	};

	// Four gorgeous ornamental trees inside the 4 framed courtyard garden beds (alternating pink blossom & lush leafy!).
	const TArray<CastleLayout::FGardenBed> Beds = CastleLayout::GardenBeds();
	for (int32 i = 0; i < Beds.Num(); ++i)
	{
		const FVector2D Center((Beds[i].X0 + Beds[i].X1) * 0.5f, (Beds[i].Y0 + Beds[i].Y1) * 0.5f);
		const bool bBlossom = (i == 0 || i == 3); // diagonal symmetry: 2 vibrant pink blossom, 2 rich green leafy!
		AddNice(Center, bBlossom ? 1 : 0, bBlossom ? 0.54f : 1.08f, true);
	}
	// Two more on the closed yard's lawns, one pink and one green.
	for (const CastleLayout::FGardenBed& Bed : CastleLayout::YardBeds())
	{
		const bool bBlossom = Bed.Y0 < 0.f;
		AddNice(FVector2D((Bed.X0 + Bed.X1) * 0.5f, (Bed.Y0 + Bed.Y1) * 0.5f), bBlossom ? 1 : 0, bBlossom ? 0.62f : 1.15f, true);
	}
	for (TPair<UStaticMesh*, TArray<FTransform>>& Pair : HeroT)
	{
		const bool bPine = NicePine.Contains(Pair.Key);
		const bool bTwisted = NiceTwisted.Contains(Pair.Key);
		UHierarchicalInstancedStaticMeshComponent* Layer = MakeFoliage(Pair.Key, bTwisted && MatNiceBarkTwisted ? MatNiceBarkTwisted.Get() : MatNiceBark.Get(), false, false, 0.f);
		UMaterialInterface* Leaves = bPine ? MatNicePine.Get() : (bTwisted ? MatNiceBlossom.Get() : MatNiceLeaves.Get());
		Layer->SetMaterial(1, Leaves ? Leaves : MatNiceLeaves.Get());
		Layer->AddInstances(Pair.Value, false, true, false);
		for (int32 i = 0; i < Pair.Value.Num(); ++i)
		{
			FFellableTree& Known = TreesByFoot.Add(FootKey(Pair.Value[i].GetLocation()));
			Known.Mesh = Pair.Key;
			Known.MeshT = Pair.Value[i];
			Known.Bark = Layer->GetMaterial(0);
			Known.Leaves = Layer->GetMaterial(1);
			Known.Layer = Layer;
			Known.LayerInstance = i;
		}
	}

	// Scenic pine & broadleaf forest dotting the outside alpine hills & valley lakeshore (never inside castle or water).
	for (int32 Try = 0; Try < 680; ++Try)
	{
		const FVector2D P(Rng.FRandRange(-205.f, 205.f), Rng.FRandRange(-205.f, 205.f));
		if (P.X > CastleLayout::WardSouthX - 22.f && P.X < CastleLayout::WallNorthX + 22.f
			&& P.Y > CastleLayout::WallWestY - 22.f && P.Y < CastleLayout::WallEastY + 22.f)
		{
			continue; // keep the dramatic rocky castle crag uncluttered so the fortress silhouette shines!
		}
		if (CastleLayout::IsOverValleyLake(P.X, P.Y) || (P.X < CastleLayout::WardSouthX && FMath::Abs(P.Y) < 7.f)) // (the road)
		{
			continue;
		}
		if (CastleLayout::TerrainHeight(P.X, P.Y) < CastleLayout::ValleyWaterZ + 1.0f)
		{
			continue;
		}
		// Keep a clear open valley vista corridor directly North over the mountain lake so approaching flyers stay crystal clear!
		if (P.X > 40.f && P.X < 145.f && FMath::Abs(P.Y) < 34.f && Rng.FRand() < 0.72f)
		{
			continue;
		}
		const int32 Kind = Rng.FRand() < 0.75f ? 2 : 0; // pines + lush broadleaf forest outside (pink blossom stays special to the castle gardens!)
		const float Scale = Kind == 2 ? Rng.FRandRange(1.25f, 1.95f) : Rng.FRandRange(1.1f, 1.6f);
		AddNice(P, Kind, Scale, false);
	}

	// Hook all trees into UTreeImpostorComponent: crisp 3D nearby / through sniper scope, ultra-light 2D cards afar!
	TArray<UInstancedStaticMeshComponent*> ModelLayers, PictureLayers;
	TArray<UTreeImpostorComponent::FTree> Trees;
	TArray<UStaticMesh*> PictureMeshes;
	for (int32 i = 0; i < FTreeImpostorRules::NumPictures; ++i)
	{
		PictureMeshes.Add(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Lake/Meshes/SM_TreeCard_%d.SM_TreeCard_%d"), i, i), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	UMaterialInterface* CardMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_TreeCard.M_TreeCard"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 i = 0; i < PictureMeshes.Num(); ++i)
	{
		PictureLayers.Add(PictureMeshes[i] && CardMat ? MakeFoliage(PictureMeshes[i], CardMat, false, false, 0.f) : nullptr);
	}
	for (TPair<UStaticMesh*, TArray<FTransform>>& Pair : NiceT)
	{
		const bool bPine = NicePine.Contains(Pair.Key);
		const bool bTwisted = NiceTwisted.Contains(Pair.Key);
		UHierarchicalInstancedStaticMeshComponent* Layer = MakeFoliage(Pair.Key, bTwisted && MatNiceBarkTwisted ? MatNiceBarkTwisted.Get() : MatNiceBark.Get(), false, false, 0.f);
		UMaterialInterface* Leaves = bPine ? MatNicePine.Get() : (bTwisted ? MatNiceBlossom.Get() : MatNiceLeaves.Get());
		Layer->SetMaterial(1, Leaves ? Leaves : MatNiceLeaves.Get());
		const int32 Model = ModelLayers.Add(Layer);
		const int32 Picture = FTreeImpostorRules::PictureFor(Pair.Key->GetName());
		const FBox Box = Pair.Key->GetBoundingBox();
		const FVector Size = Box.GetSize();
		const float Extent = FMath::Max(Size.Z, FMath::Max(Size.X, Size.Y)) * 1.02f;
		for (const FTransform& T : Pair.Value)
		{
			if (!PictureLayers.IsValidIndex(Picture) || !PictureLayers[Picture])
			{
				Layer->AddInstance(T);
				continue;
			}
			UTreeImpostorComponent::FTree Tree;
			Tree.Model = Model;
			Tree.Picture = Picture;
			Tree.Transform = T;
			const float S = T.GetScale3D().Z;
			Tree.CardTransform = FTransform(T.GetRotation(), T.GetLocation() + FVector(0, 0, Box.Min.Z * S), FVector(Extent * S / 100.f));
			Trees.Add(Tree);
		}
	}
	if (Trees.Num() > 0)
	{
		UTreeImpostorComponent* Swap = NewObject<UTreeImpostorComponent>(this, NAME_None, RF_Transient);
		Swap->RegisterComponent();
		Generated.Add(Swap);
		Swap->Init(ModelLayers, PictureLayers, MoveTemp(Trees));
		Swap->Update(GetPlayerSpawnTransform().GetLocation() + FVector(0, 0, 170.f), false, FVector::ForwardVector);
		TreeSwap = Swap;
	}
	if (CourtyardTrunkCollide.Num() > 0 && TrunkMesh)
	{
		UHierarchicalInstancedStaticMeshComponent* Collide = MakeFoliage(TrunkMesh, MatBark, true, false, 0.f);
		Collide->SetVisibility(false);
		Collide->SetHiddenInGame(true);
		Collide->AddInstances(CourtyardTrunkCollide, false, true, false);
		RegisterTrunks(Collide, CourtyardTrunkCollide);
	}
}

// ------------------------------------------------------------------ Invisible Outer Safety Parapet Barrier

void ALakeWorld::BuildCastleBoundary()
{
	using namespace CastleBuildLocal;
	if (!CubeMesh)
	{
		return;
	}
	// Keeps the player safely inside the castle battlements & Sky-Terrace (cannot jump off the cliff),
	// while ECC_Visibility & ECC_Camera are IGNORED so bullets, lasers, sniper shots and rockets shoot
	// cleanly straight out over the battlements into the open valley sky!
	UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this, TEXT("CastleBoundary"), RF_Transient);
	Wall->SetupAttachment(Root);
	Wall->SetStaticMesh(CubeMesh);
	Wall->SetMobility(EComponentMobility::Static);
	Wall->SetCollisionObjectType(ECC_WorldStatic);
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Wall->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Wall->SetVisibility(false);
	Wall->SetHiddenInGame(true);
	Wall->SetCastShadow(false);
	Wall->RegisterComponent();
	Generated.Add(Wall);
	CastleBoundary = Wall;

	const FVector O = GetActorLocation();
	auto Rail = [&](float X0, float X1, float Y0, float Y1, float Z0, float Z1)
	{
		const FVector C = O + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM;
		Wall->AddInstance(FTransform(FQuat::Identity, C, FVector(X1 - X0, Y1 - Y0, Z1 - Z0)), true);
	};
	// North Sky-Terrace outer edge (X = 33.4, spanning between the two North Bastion Watchtowers).
	Rail(CastleLayout::WallNorthX + 0.1f, CastleLayout::WallNorthX + 1.0f, -26.f, 26.f, 1.f, 28.f);
	// East and West outer rampart edges (Y = ±31.8), stopping cleanly where the NW/NE watchtower safety rings begin
	// so the rail never slices across the walkable lookout decks.
	const float NorthStopX = CastleLayout::WallNorthX - CastleLayout::TowerRadius;
	Rail(CastleLayout::WardSouthX - 1.f, NorthStopX, CastleLayout::WallWestY - 2.2f, CastleLayout::WallWestY - 1.3f, 0.f, 28.f);
	Rail(CastleLayout::WardSouthX - 1.f, NorthStopX, CastleLayout::WallEastY + 1.3f, CastleLayout::WallEastY + 2.2f, 0.f, 28.f);
	// The ward's South edge.
	Rail(CastleLayout::WardSouthX - 1.f, CastleLayout::WardSouthX - 0.2f, -32.f, 32.f, 0.f, 28.f);
	// Outer ring around the NW & NE Sniper Watchtower upper decks so you can't fall off the lookouts either!
	for (const CastleLayout::FTower& T : CastleLayout::CornerTowers())
	{
		if (!T.bLookout)
		{
			continue;
		}
		for (int32 s = 0; s < 12; ++s)
		{
			const float A = UE_TWO_PI * s / 12.f;
			const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
			if (Dir.X < -0.68f)
			{
				continue; // leave stair entry wide open!
			}
			const FVector2D P = T.Center + Dir * (T.Radius + 0.5f);
			const float Yaw = FMath::RadiansToDegrees(A) + 90.f;
			Wall->AddInstance(FTransform(YawQ(Yaw), O + FVector(P.X, P.Y, 16.f) * CM, FVector((T.Radius + 0.5f) * UE_TWO_PI / 12.f + 0.4f, 0.8f, 16.f)), true);
		}
	}
}

void ALakeWorld::SetCastleGateBroken(bool bBroken)
{
	bCastleGateBroken = bBroken;
	for (UStaticMeshComponent* Part : CastleGateParts)
	{
		if (Part)
		{
			Part->SetVisibility(!bBroken);
			Part->SetCollisionEnabled(bBroken ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
		}
	}
	for (UStaticMeshComponent* Part : CastleGateWreck)
	{
		if (Part)
		{
			Part->SetVisibility(bBroken);
		}
	}
}

void ALakeWorld::BreakCastleGate()
{
	if (bCastleGateBroken)
	{
		return;
	}
	FVector Mid = FVector::ZeroVector;
	for (const UStaticMeshComponent* Part : CastleGateParts)
	{
		if (Part)
		{
			Mid += Part->GetComponentLocation() / FMath::Max(1, CastleGateParts.Num());
		}
	}
	SetCastleGateBroken(true);
	// Splinters and dust burst out of the gateway, with a crash.
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		for (int32 i = 0; i < 6; ++i)
		{
			FImpactInfo Burst;
			Burst.Kind = EImpactKind::Dust;
			Burst.Point = Mid + FVector(FMath::FRandRange(-60.f, 120.f), FMath::FRandRange(-300.f, 300.f), FMath::FRandRange(-150.f, 150.f));
			Burst.Normal = FVector::ForwardVector;
			Burst.Color = i % 2 ? FLinearColor(0.32f, 0.22f, 0.13f) : FLinearColor(0.45f, 0.45f, 0.47f);
			Burst.Scale = 4.f;
			Fx->SpawnImpact(Burst);
		}
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGateBurst(Mid);
	}
	AFPSCharacter::ShakeViews(GetWorld(), Mid, CastleSurvivalRules::GateBurstShake);
}
