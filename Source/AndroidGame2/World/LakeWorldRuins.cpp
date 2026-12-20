#include "World/LakeWorld.h"
#include "World/RuinsLayout.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace RuinsBuildLocal
{
	constexpr float CM = 100.f;

	inline FQuat YawQ(float Deg) { return FRotator(0.f, Deg, 0.f).Quaternion(); }
}

void ALakeWorld::BuildRuins()
{
	BuildRuinsTerrain();
	BuildRuinsSkyAndFog();
	BuildRuinsArchitecture();
	BuildRuinsRubbleAndDust();
	BuildRuinsBoundary();
}

// ------------------------------------------------------------------ Combat Pit Floor & Rising Rubble Banks

void ALakeWorld::BuildRuinsTerrain()
{
	using namespace RuinsBuildLocal;
	const float Half = RuinsLayout::WorldHalfM;
	constexpr float Sp = 2.0f; // crisp 2 m terrain grid for cracked pit + rubble banks
	const int32 N = FMath::CeilToInt(2.f * Half / Sp);
	const int32 V = N + 1;
	auto Coord = [&](int32 I) { return -Half + I * Sp; };

	TArray<float> H;
	TArray<FColor> Cols;
	H.SetNumUninitialized(V * V);
	Cols.SetNumUninitialized(V * V);
	for (int32 J = 0; J <= N; ++J)
	{
		for (int32 I = 0; I <= N; ++I)
		{
			const float X = Coord(I), Y = Coord(J);
			H[J * V + I] = RuinsLayout::TerrainHeight(X, Y);
			const float Rub = RuinsLayout::TerrainRubbleWeight(X, Y);
			Cols[J * V + I] = FColor(uint8(FMath::Clamp(Rub, 0.f, 1.f) * 255.f), 0, 0, 255);
		}
	}
	auto SampleH = [&](int32 I, int32 J) { return H[FMath::Clamp(J, 0, N) * V + FMath::Clamp(I, 0, N)]; };

	UMaterialInterface* FloorMat = MatRuinsFloor ? MatRuinsFloor.Get() : MatConcrete.Get();
	constexpr int32 Chunk = 32;
	for (int32 CJ = 0; CJ < N; CJ += Chunk)
	{
		for (int32 CI = 0; CI < N; CI += Chunk)
		{
			const int32 I1 = FMath::Min(CI + Chunk, N);
			const int32 J1 = FMath::Min(CJ + Chunk, N);
			const int32 W = I1 - CI + 1;

			TArray<FVector> Verts, Normals;
			TArray<FVector2D> UVs;
			TArray<FColor> VCols;
			TArray<int32> Tris;
			Verts.Reserve(W * (J1 - CJ + 1));
			Normals.Reserve(W * (J1 - CJ + 1));
			UVs.Reserve(W * (J1 - CJ + 1));
			VCols.Reserve(W * (J1 - CJ + 1));

			for (int32 J = CJ; J <= J1; ++J)
			{
				for (int32 I = CI; I <= I1; ++I)
				{
					const float X = Coord(I), Y = Coord(J);
					Verts.Add(FVector(X * CM, Y * CM, SampleH(I, J) * CM));
					const FVector Norm(-(SampleH(I + 1, J) - SampleH(I - 1, J)) / (2.f * Sp),
						-(SampleH(I, J + 1) - SampleH(I, J - 1)) / (2.f * Sp), 1.f);
					Normals.Add(Norm.GetSafeNormal());
					UVs.Add(FVector2D(X / 3.f, Y / 3.f));
					VCols.Add(Cols[J * V + I]);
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
			UProceduralMeshComponent* PM = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			PM->SetupAttachment(Root);
			PM->bUseAsyncCooking = false;
			PM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			PM->SetCollisionObjectType(ECC_WorldStatic);
			PM->SetCollisionResponseToAllChannels(ECR_Block);
			PM->SetCastShadow(false);
			PM->CreateMeshSection(0, Verts, Tris, Normals, UVs, VCols, TArray<FProcMeshTangent>(), true);
			if (FloorMat)
			{
				PM->SetMaterial(0, FloorMat);
			}
			PM->RegisterComponent();
			Generated.Add(PM);
		}
	}
}

// ------------------------------------------------------------------ Brooding Storm Sky Dome & Dusty Battle Haze

void ALakeWorld::BuildRuinsSkyAndFog()
{
	using namespace RuinsBuildLocal;
	// Brooding dark storm-cloud sky dome with dramatic silver cloud break (unlit two-sided sphere so mobile ES3.1
	// renders the exact stormy overcast backdrop of the reference video!).
	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		UMaterialInterface* SkyMat = MatStormSky ? MatStormSky.Get() : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Sky.M_Sky"));
		if (SkyMat)
		{
			UStaticMeshComponent* Dome = NewObject<UStaticMeshComponent>(this, TEXT("RuinsStormSky"), RF_Transient);
			Dome->SetupAttachment(Root);
			Dome->SetStaticMesh(Sphere);
			Dome->SetMaterial(0, SkyMat);
			// Engine sphere is 100 cm diameter -> 220 m radius encloses the entire ruined colosseum cleanly.
			Dome->SetRelativeLocation(FVector(0.f, 0.f, -20.f * CM));
			Dome->SetRelativeScale3D(FVector(440.f));
			Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Dome->SetCastShadow(false);
			Dome->RegisterComponent();
			Generated.Add(Dome);
		}
	}

	// Moody dusty slate-grey battle haze hugging the arena floor & softening the outer shattered colonnade.
	// Reuse the existing height fog component instead of stacking a second one.
	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetVisibility(true);
		Fog->SetRelativeLocation(FVector(0.f, 0.f, 400.f));
		Fog->SetFogDensity(0.0055f);
		Fog->SetFogHeightFalloff(0.28f);
		Fog->SetFogMaxOpacity(0.72f);
		Fog->SetStartDistance(1500.f);
		Fog->SetFogInscatteringColor(FLinearColor(0.36f, 0.38f, 0.40f));
		Fog->MarkRenderStateDirty();
	}
}

// ------------------------------------------------------------------ Shattered Circular Stadium Colonnade & Ring Beams

void ALakeWorld::BuildRuinsArchitecture()
{
	using namespace RuinsBuildLocal;
	const FVector O = GetActorLocation();
	UMaterialInterface* Conc = MatRuinsConcrete ? MatRuinsConcrete.Get() : MatConcrete.Get();
	UMaterialInterface* DarkConc = MatRuinsConcreteDark ? MatRuinsConcreteDark.Get() : Conc;

	auto PlacePillar = [&](const RuinsLayout::FPillar& P, UMaterialInterface* Mat, float ShadowStrength)
	{
		const FRotator Rot(P.LeanPitchDeg, P.YawDeg, P.LeanRollDeg);
		const FVector Loc = O + FVector(P.XY.X, P.XY.Y, P.BaseZ) * CM;
		if (RuinsPillarMeshes.Num() > 0)
		{
			UStaticMesh* Mesh = RuinsPillarMeshes[P.Variant % RuinsPillarMeshes.Num()];
			AddMeshInstance(Mesh, Mat, FTransform(Rot.Quaternion(), Loc, FVector(P.WidthM, P.WidthM, P.HeightM)), true);
		}
		else if (CubeMesh)
		{
			AddBox(Mat, Loc + FVector(0.f, 0.f, P.HeightM * 0.5f * CM), FVector(P.WidthM, P.WidthM, P.HeightM) * CM, Rot.Quaternion());
		}
		ShadowCasters.Add(FShadowCaster::MakeTrunk(P.XY, P.WidthM * 0.65f, P.HeightM, ShadowStrength));
	};

	// Inner shattered colonnade ring (26 jagged concrete stadium pillars).
	for (const RuinsLayout::FPillar& P : RuinsLayout::InnerRingPillars())
	{
		PlacePillar(P, Conc, 0.62f);
	}

	// Outer towering silhouette monoliths (18 massive broken piers rising into the storm clouds).
	for (const RuinsLayout::FPillar& P : RuinsLayout::OuterRingPillars())
	{
		PlacePillar(P, DarkConc, 0.48f);
	}

	// Fractured horizontal concrete ring-beams spanning between the inner pillars (with collapsed breaches & dips!).
	for (const RuinsLayout::FRingBeam& B : RuinsLayout::RingBeams())
	{
		const FVector Mid = O + (B.StartM + B.EndM) * 0.5f * CM;
		const FVector Delta = (B.EndM - B.StartM) * CM;
		const float LenM = Delta.Size() / CM;
		if (LenM < 1.f)
		{
			continue;
		}
		const FQuat Rot = Delta.GetSafeNormal().Rotation().Quaternion();
		if (RuinsBeamMesh)
		{
			// SM_RuinsBeam spans X in [-0.5, +0.5], Y thickness 0.65 m, Z height 0.85 m.
			AddMeshInstance(RuinsBeamMesh, Conc,
				FTransform(Rot, Mid, FVector(LenM * 1.06f, B.ThicknessM / 0.65f, B.HeightM / 0.85f)), false);
		}
		else
		{
			AddBox(Conc, Mid, FVector(LenM * 1.04f, B.ThicknessM, B.HeightM) * CM, Rot);
		}
		// Add a shadow caster box along each intact upper/lower ring beam.
		const FVector2D MidXY((B.StartM.X + B.EndM.X) * 0.5f, (B.StartM.Y + B.EndM.Y) * 0.5f);
		const float YawRad = FMath::Atan2(B.EndM.Y - B.StartM.Y, B.EndM.X - B.StartM.X);
		ShadowCasters.Add(FShadowCaster::MakeBox(MidXY, FVector2D(LenM * 0.5f, B.ThicknessM * 0.6f), YawRad, FMath::Max(B.StartM.Z, B.EndM.Z), 0.50f));
	}
}

// ------------------------------------------------------------------ Rubble Slopes, Jagged Slabs, Cover & Ground Dust

void ALakeWorld::BuildRuinsRubbleAndDust()
{
	using namespace RuinsBuildLocal;
	const FVector O = GetActorLocation();
	UMaterialInterface* Conc = MatRuinsConcrete ? MatRuinsConcrete.Get() : MatConcrete.Get();
	UMaterialInterface* DarkConc = MatRuinsConcreteDark ? MatRuinsConcreteDark.Get() : Conc;
	UMaterialInterface* RubMat = MatRuinsRubble ? MatRuinsRubble.Get() : Conc;
	FRandomStream Rng(7788991);

	auto AddSlab = [&](const FVector& PosM, const FRotator& Rot, const FVector& ScaleM, UMaterialInterface* Mat, bool bCollide)
	{
		if (RuinsSlabMeshes.Num() > 0)
		{
			UStaticMesh* Mesh = RuinsSlabMeshes[Rng.RandHelper(RuinsSlabMeshes.Num())];
			AddMeshInstance(Mesh, Mat, FTransform(Rot.Quaternion(), O + PosM * CM, ScaleM), bCollide);
		}
		else if (bCollide)
		{
			AddBox(Mat, O + PosM * CM, FVector(ScaleM.X, ScaleM.Y, ScaleM.Z * 0.26f) * CM, Rot.Quaternion());
		}
	};

	auto AddRubble = [&](const FVector& PosM, const FRotator& Rot, const FVector& ScaleM, UMaterialInterface* Mat, bool bCollide)
	{
		if (RuinsRubbleMeshes.Num() > 0)
		{
			UStaticMesh* Mesh = RuinsRubbleMeshes[Rng.RandHelper(RuinsRubbleMeshes.Num())];
			AddMeshInstance(Mesh, Mat, FTransform(Rot.Quaternion(), O + PosM * CM, ScaleM), bCollide);
		}
		else if (RockMeshes.Num() > 0)
		{
			UStaticMesh* Mesh = RockMeshes[Rng.RandHelper(RockMeshes.Num())];
			AddMeshInstance(Mesh, Mat, FTransform(Rot.Quaternion(), O + PosM * CM, ScaleM), bCollide);
		}
	};

	// 1. Tactical mid-ring broken concrete cover slabs (solid, well-spaced, clear of spawn & rim).
	for (const RuinsLayout::FCoverSlab& C : RuinsLayout::CoverSlabs())
	{
		const float GZ = RuinsLayout::TerrainHeight(C.XY.X, C.XY.Y);
		// Primary tilted concrete slab jutting out of the cracked floor.
		AddSlab(FVector(C.XY.X, C.XY.Y, GZ + C.HeightM * 0.42f), FRotator(C.TiltDeg, C.YawDeg, Rng.FRandRange(-10.f, 10.f)),
			FVector(C.LengthM, C.WidthM, C.HeightM * 1.6f), Conc, true);
		ShadowCasters.Add(FShadowCaster::MakeBox(C.XY, FVector2D(C.LengthM * 0.5f, C.WidthM * 0.5f), FMath::DegreesToRadians(C.YawDeg), C.HeightM + 0.5f, 0.55f));
		// Small jagged concrete fragments clustered around the slab base (non-blocking visual polish).
		for (int32 k = 0; k < 4; ++k)
		{
			const float A = Rng.FRandRange(0.f, UE_TWO_PI);
			const float D = Rng.FRandRange(0.9f, 2.1f);
			const FVector2D P = C.XY + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D;
			const float PZ = RuinsLayout::TerrainHeight(P.X, P.Y);
			AddRubble(FVector(P.X, P.Y, PZ - 0.04f), FRotator(Rng.FRandRange(-20.f, 20.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-20.f, 20.f)),
				FVector(Rng.FRandRange(0.45f, 1.05f), Rng.FRandRange(0.40f, 0.95f), Rng.FRandRange(0.30f, 0.70f)), RubMat, false);
		}
	}

	// 2. Dense rising collapsed rubble slopes ringing the combat pit (R = 34.5..52 m):
	//    massive jagged tilted concrete slabs + packed sharp rubble chunks + fallen snapped beams!
	for (int32 i = 0; i < 210; ++i)
	{
		const float A = UE_TWO_PI * (float(i) / 210.f) + Rng.FRandRange(-0.04f, 0.04f);
		const float Rad = Rng.FRandRange(34.8f, 51.5f);
		const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
		const float GZ = RuinsLayout::TerrainHeight(X, Y);
		// Tilt slabs dramatically inward/upward out of the rubble mound, grounded solidly in the bank!
		const float Yaw = FMath::RadiansToDegrees(A) + Rng.FRandRange(-75.f, 75.f);
		const float Pitch = Rng.FRandRange(18.f, 56.f);
		const float Roll = Rng.FRandRange(-30.f, 30.f);
		const float Sx = Rng.FRandRange(2.8f, 6.8f);
		const float Sy = Rng.FRandRange(2.0f, 5.0f);
		const float Sz = Rng.FRandRange(1.6f, 3.2f);
		AddSlab(FVector(X, Y, GZ + Rng.FRandRange(-0.4f, 0.45f)), FRotator(Pitch, Yaw, Roll),
			FVector(Sx, Sy, Sz), (i % 3 == 0) ? DarkConc : Conc, false);
	}

	// Sharp angular concrete rubble mounds packing the perimeter banks (grounded cleanly into the slope).
	for (int32 i = 0; i < 320; ++i)
	{
		const float A = Rng.FRandRange(0.f, UE_TWO_PI);
		const float Rad = Rng.FRandRange(33.8f, 52.f);
		const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
		const float GZ = RuinsLayout::TerrainHeight(X, Y);
		const float S = Rng.FRandRange(1.0f, 3.8f);
		AddRubble(FVector(X, Y, GZ - 0.35f), FRotator(Rng.FRandRange(-30.f, 30.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-30.f, 30.f)),
			FVector(S * Rng.FRandRange(0.85f, 1.4f), S * Rng.FRandRange(0.85f, 1.35f), S * Rng.FRandRange(0.65f, 1.25f)),
			(i % 4 == 0) ? DarkConc : RubMat, false);
	}

	// Snapped fallen concrete beam fragments resting diagonally across the collapsed rubble slopes!
	if (RuinsBeamMesh)
	{
		for (int32 i = 0; i < 32; ++i)
		{
			const float A = UE_TWO_PI * (float(i) / 32.f) + Rng.FRandRange(-0.08f, 0.08f);
			const float Rad = Rng.FRandRange(37.5f, 48.f);
			const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
			const float GZ = RuinsLayout::TerrainHeight(X, Y);
			const FRotator Rot(Rng.FRandRange(12.f, 42.f), FMath::RadiansToDegrees(A) + Rng.FRandRange(-60.f, 60.f), Rng.FRandRange(-25.f, 25.f));
			AddMeshInstance(RuinsBeamMesh, (i % 2 == 0) ? Conc : DarkConc,
				FTransform(Rot.Quaternion(), O + FVector(X, Y, GZ + 0.5f) * CM, FVector(Rng.FRandRange(5.f, 9.5f), 1.4f, 1.3f)), false);
		}
	}

	// 3. Walkable arena floor detail: scattered low broken concrete shards & flat rubble chips (NO collision so you
	//    sprint & strafe smoothly over them while the pit floor feels genuinely littered with shattered concrete!).
	for (int32 i = 0; i < 155; ++i)
	{
		const float A = Rng.FRandRange(0.f, UE_TWO_PI);
		// Denser near the rubble rim, sparser right at spawn centre.
		const float Rad = FMath::Sqrt(Rng.FRandRange(0.03f, 0.96f)) * (RuinsLayout::ArenaRadius - 0.8f);
		const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
		const float GZ = RuinsLayout::TerrainHeight(X, Y);
		const float W = Rng.FRandRange(0.32f, 1.15f);
		const float H = Rng.FRandRange(0.08f, 0.28f);
		AddRubble(FVector(X, Y, GZ - 0.03f), FRotator(Rng.FRandRange(-10.f, 10.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-10.f, 10.f)),
			FVector(W, W * Rng.FRandRange(0.65f, 1.25f), H), (i % 3 == 0) ? Conc : RubMat, false);
	}

	// 4. Low drifting warm-grey battle dust wisps hugging the outer floor & rubble banks (fades softly near camera).
	if (SpriteQuadMesh && MatDustWisp)
	{
		for (int32 i = 0; i < 42; ++i)
		{
			const float A = UE_TWO_PI * (float(i) / 42.f) + Rng.FRandRange(-0.06f, 0.06f);
			const float Rad = Rng.FRandRange(25.f, 41.f);
			const float X = FMath::Cos(A) * Rad, Y = FMath::Sin(A) * Rad;
			const float GZ = RuinsLayout::TerrainHeight(X, Y);
			// SM_Sprite lies in YZ plane facing +X -> rotate yaw so it faces inward toward the arena centre!
			const float FaceInYaw = FMath::RadiansToDegrees(A) + 180.f + Rng.FRandRange(-20.f, 20.f);
			const float WidthM = Rng.FRandRange(9.f, 17.f);
			const float HeightM = Rng.FRandRange(3.2f, 6.2f);
			AddMeshInstance(SpriteQuadMesh, MatDustWisp,
				FTransform(YawQ(FaceInYaw), O + FVector(X, Y, GZ - 0.25f) * CM, FVector(1.f, WidthM, HeightM)), false);
		}
	}
}

// ------------------------------------------------------------------ Invisible Circular Arena Boundary

void ALakeWorld::BuildRuinsBoundary()
{
	using namespace RuinsBuildLocal;
	if (!CubeMesh)
	{
		return;
	}
	// Keeps player and spear enemies inside the circular combat pit (R = 35 m) while shots pass cleanly out.
	UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this, TEXT("RuinsBoundary"), RF_Transient);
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

	const FVector O = GetActorLocation();
	constexpr int32 Segs = 36;
	const float Rad = RuinsLayout::ArenaRadius + 0.5f;
	const float Chord = 2.f * Rad * FMath::Sin(UE_PI / Segs) + 0.6f;
	for (int32 i = 0; i < Segs; ++i)
	{
		const float A = UE_TWO_PI * float(i) / float(Segs);
		const FVector Pos = O + FVector(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad, 12.f) * CM;
		const float Yaw = FMath::RadiansToDegrees(A) + 90.f;
		Wall->AddInstance(FTransform(YawQ(Yaw), Pos, FVector(Chord, 1.0f, 24.f)), true);
	}
}
