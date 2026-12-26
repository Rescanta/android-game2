// Labyrinth game mode: 3-storey, 4-zone helical braided directed stone labyrinth (World/LabyrinthLayout.h).
// Walls wear the user's natural fieldstone wall photo (MI_LabyrinthWall) and floors wear the user's chunky
// stone-block photo (MI_CastleRailStone). Floors 0 & 1 are enclosed under stone ceilings (lighting channel 1:
// uniform downward fill + warm wall sconces so there is no sun compass underground); Floor 2 opens to the sky
// with towering 5.6 m stone walls hiding the Golden Exit Portal Archway until the final chamber.

#include "World/LakeWorld.h"
#include "World/LabyrinthLayout.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace LabyrinthBuildLocal
{
	using namespace LabyrinthLayout;
	constexpr float CM = 100.f;

	/** Subtracts rectangular holes (stairwells & drop shafts) from a base floor slab rectangle without overlap. */
	TArray<FBox2D> SubtractHoles(const FBox2D& Base, const TArray<FBox2D>& Holes)
	{
		TArray<FBox2D> Out = { Base };
		for (const FBox2D& H : Holes)
		{
			TArray<FBox2D> Next;
			Next.Reserve(Out.Num() + 4);
			for (const FBox2D& R : Out)
			{
				if (H.Min.X >= R.Max.X - 0.005 || H.Max.X <= R.Min.X + 0.005
					|| H.Min.Y >= R.Max.Y - 0.005 || H.Max.Y <= R.Min.Y + 0.005)
				{
					Next.Add(R);
					continue;
				}
				const double X0 = FMath::Max(R.Min.X, H.Min.X);
				const double X1 = FMath::Min(R.Max.X, H.Max.X);
				auto Emit = [&](double AX0, double AX1, double AY0, double AY1)
				{
					if (AX1 - AX0 > 0.01 && AY1 - AY0 > 0.01)
					{
						Next.Add(FBox2D(FVector2D(AX0, AY0), FVector2D(AX1, AY1)));
					}
				};
				Emit(R.Min.X, X0, R.Min.Y, R.Max.Y);
				Emit(X1, R.Max.X, R.Min.Y, R.Max.Y);
				Emit(X0, X1, R.Min.Y, H.Min.Y);
				Emit(X0, X1, H.Max.Y, R.Max.Y);
			}
			Out = MoveTemp(Next);
		}
		return Out;
	}

	/** Grid vertex X/Y coordinate in labyrinth-local metres (Edge in 0..GridX / 0..GridY). */
	float VertexX(int32 EdgeX) { return -HalfExtentM + float(EdgeX) * CellSizeM; }
	float VertexY(int32 EdgeY) { return -HalfExtentM + float(EdgeY) * CellSizeM; }

	/** World-local 2D bounding box of a stairwell cutout in the upper floor slab (s in [0.40, 9.00], perp in [-2.10, +2.10]). */
	FBox2D StairCutoutRect(const FStaircase& S)
	{
		const FVector2D AC = FMaze::CellCenterXY(S.AX, S.AY);
		const FVector2D DirVec{ float(DirDX[S.Dir]), float(DirDY[S.Dir]) };
		const FVector2D Perp(-DirVec.Y, DirVec.X);
		const FVector2D EntryEdge = AC - DirVec * (CellSizeM * 0.5f);
		const float HalfW = ClearWidthM * 0.5f;
		const FVector2D P0 = EntryEdge + DirVec * HalfWallM - Perp * HalfW;
		const FVector2D P1 = EntryEdge + DirVec * (StairLandingM + StairRunM) + Perp * HalfW;
		return FBox2D(
			FVector2D(FMath::Min(P0.X, P1.X), FMath::Min(P0.Y, P1.Y)),
			FVector2D(FMath::Max(P0.X, P1.X), FMath::Max(P0.Y, P1.Y)));
	}

	FBox2D DropCutoutRect(int32 X, int32 Y)
	{
		const FVector2D C = FMaze::CellCenterXY(X, Y);
		return FBox2D(C - FVector2D(DropHoleHalfM, DropHoleHalfM), C + FVector2D(DropHoleHalfM, DropHoleHalfM));
	}
}

void ALakeWorld::BuildLabyrinth()
{
	using namespace LabyrinthLayout;
	using namespace LabyrinthBuildLocal;

	const FMaze& Maze = GetMaze(Terrain.LabyrinthLevel);
	const FVector O = GetActorLocation();

	UMaterialInterface* const WallSun = MatLabyrinthWall ? MatLabyrinthWall.Get() : MatCastleRailStone.Get();
	UMaterialInterface* const FloorSun = MatCastleRailStone ? MatCastleRailStone.Get() : WallSun;
	UMaterialInterface* const WallIn = Shade(WallSun);
	UMaterialInterface* const FloorIn = Shade(FloorSun);
	UMaterialInterface* const IronMat = MatMetal ? MatMetal.Get() : WallIn;
	UMaterialInterface* const IronIn = Shade(IronMat);

	UMaterialInterface* EmissiveBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInstanceDynamic* FlameMat = nullptr;
	UMaterialInstanceDynamic* PortalMat = nullptr;
	UMaterialInstanceDynamic* GoldTrimMat = nullptr;
	if (EmissiveBase)
	{
		FlameMat = UMaterialInstanceDynamic::Create(EmissiveBase, this, TEXT("LabyrinthTorchFlame_Shade"));
		FlameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(4.5f, 1.85f, 0.32f, 1.f));
		PortalMat = UMaterialInstanceDynamic::Create(EmissiveBase, this, TEXT("LabyrinthExitPortal"));
		PortalMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.45f, 0.96f, 0.16f, 1.f));
		GoldTrimMat = UMaterialInstanceDynamic::Create(EmissiveBase, this, TEXT("LabyrinthExitGold"));
		GoldTrimMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.58f, 0.10f, 1.f));
	}

	auto BoxM = [&](UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1, bool bCollide = true)
	{
		if (X1 - X0 < 0.005f || Y1 - Y0 < 0.005f || Z1 - Z0 < 0.005f)
		{
			return;
		}
		const FVector Center = O + FVector((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, (Z0 + Z1) * 0.5f) * CM;
		const FVector Size = FVector(X1 - X0, Y1 - Y0, Z1 - Z0) * CM;
		if (bCollide)
		{
			AddBox(Mat, Center, Size);
		}
		else if (CubeMesh)
		{
			AddMeshInstance(CubeMesh, Mat, FTransform(FQuat::Identity, Center, Size / 100.f), false);
		}
	};

	// ------------------------------------------------------------------ 1. Floor & Ceiling Slabs (Zero Overlap)
	const FBox2D FullSlab(FVector2D(-HalfExtentM - HalfWallM, -HalfExtentM - HalfWallM),
		FVector2D(HalfExtentM + HalfWallM, HalfExtentM + HalfWallM));

	// Floor 0: single solid foundation slab underneath everything.
	BoxM(FloorIn, FullSlab.Min.X, FullSlab.Max.X, FullSlab.Min.Y, FullSlab.Max.Y, -SlabThickM, 0.f);

	// Floors 1 and 2: subtract stairwell voids & drop-shaft holes, then emit merged non-overlapping rectangles.
	for (int32 F = 1; F < NumFloors; ++F)
	{
		TArray<FBox2D> Holes;
		for (const FStaircase& S : Maze.Stairs)
		{
			if (S.LowerFloor == F - 1)
			{
				Holes.Add(StairCutoutRect(S));
			}
		}
		for (const FDropShaft& D : Maze.Drops)
		{
			// Cut out Floor F whenever the drop starts at F OR plunges straight through F (2-storey drop 2 -> 0).
			if (D.TopFloor == F || (D.TopFloor > F && D.BottomFloor < F))
			{
				Holes.Add(DropCutoutRect(D.X, D.Y));
			}
		}
		const TArray<FBox2D> Pieces = SubtractHoles(FullSlab, Holes);
		const float ZTop = FMaze::FloorZ(F);
		const float ZBot = ZTop - SlabThickM;
		if (F < NumFloors - 1)
		{
			for (const FBox2D& R : Pieces)
			{
				BoxM(FloorIn, R.Min.X, R.Max.X, R.Min.Y, R.Max.Y, ZBot, ZTop);
			}
		}
		else
		{
			// Floor 2 separates indoor Floor 1 ceiling (channel 1) from sunlit Floor 2 stone floor (channel 0).
			const float ZMid = ZBot + SlabThickM * 0.5f;
			for (const FBox2D& R : Pieces)
			{
				BoxM(FloorIn, R.Min.X, R.Max.X, R.Min.Y, R.Max.Y, ZBot, ZMid);
				BoxM(FloorSun, R.Min.X, R.Max.X, R.Min.Y, R.Max.Y, ZMid, ZTop);
			}
		}
	}

	// ------------------------------------------------------------------ 2. Merged Stone Walls & Junction Posts
	for (int32 F = 0; F < NumFloors; ++F)
	{
		const float Z0 = FMaze::FloorZ(F);
		const float Z1 = (F < NumFloors - 1) ? (FMaze::FloorZ(F + 1) - SlabThickM) : (FMaze::FloorZ(F) + TopWallHeightM);
		UMaterialInterface* const WMat = (F < NumFloors - 1) ? WallIn : WallSun;

		auto IsJunctionPost = [&](int32 VX, int32 VY) -> bool
		{
			const bool bW = (VX > 0) && Maze.HasWallY(F, VX - 1, VY);
			const bool bE = (VX < GridX) && Maze.HasWallY(F, VX, VY);
			const bool bS = (VY > 0) && Maze.HasWallX(F, VX, VY - 1);
			const bool bN = (VY < GridY) && Maze.HasWallX(F, VX, VY);
			if (!bW && !bE && !bS && !bN)
			{
				return false;
			}
			// Straight-through interior vertices merge directly into their horizontal or vertical wall run!
			if (bW && bE && !bN && !bS) { return false; }
			if (bN && bS && !bW && !bE) { return false; }
			return true;
		};

		// Junction / corner / endpoint posts (0.80 x 0.80 m).
		for (int32 VY = 0; VY <= GridY; ++VY)
		{
			for (int32 VX = 0; VX <= GridX; ++VX)
			{
				if (IsJunctionPost(VX, VY))
				{
					const float PX = VertexX(VX), PY = VertexY(VY);
					BoxM(WMat, PX - HalfWallM, PX + HalfWallM, PY - HalfWallM, PY + HalfWallM, Z0, Z1);
				}
			}
		}

		// Merged contiguous horizontal walls (along X at each row border EdgeY).
		for (int32 EdgeY = 0; EdgeY <= GridY; ++EdgeY)
		{
			const float PY = VertexY(EdgeY);
			int32 X = 0;
			while (X < GridX)
			{
				if (!Maze.HasWallY(F, X, EdgeY))
				{
					++X;
					continue;
				}
				const int32 StartX = X;
				++X;
				while (X < GridX && Maze.HasWallY(F, X, EdgeY) && !IsJunctionPost(X, EdgeY))
				{
					++X;
				}
				BoxM(WMat, VertexX(StartX) + HalfWallM, VertexX(X) - HalfWallM, PY - HalfWallM, PY + HalfWallM, Z0, Z1);
			}
		}

		// Merged contiguous vertical walls (along Y at each column border EdgeX).
		for (int32 EdgeX = 0; EdgeX <= GridX; ++EdgeX)
		{
			const float PX = VertexX(EdgeX);
			int32 Y = 0;
			while (Y < GridY)
			{
				if (!Maze.HasWallX(F, EdgeX, Y))
				{
					++Y;
					continue;
				}
				const int32 StartY = Y;
				++Y;
				while (Y < GridY && Maze.HasWallX(F, EdgeX, Y) && !IsJunctionPost(EdgeX, Y))
				{
					++Y;
				}
				BoxM(WMat, PX - HalfWallM, PX + HalfWallM, VertexY(StartY) + HalfWallM, VertexY(Y) - HalfWallM, Z0, Z1);
			}
		}
	}

	// ------------------------------------------------------------------ 3. Enclosed 16-Step Stone Staircases
	// Invisible smooth 31-deg sloped ramps sit flush across the 16 visual stone step noses so walking and sprinting
	// up/down stairs feels butter-smooth with zero camera jitter on touch controls (and zero AI riser snags later).
	UInstancedStaticMeshComponent* StairRamps = nullptr;
	if (CubeMesh)
	{
		StairRamps = NewObject<UInstancedStaticMeshComponent>(this, TEXT("LabyrinthStairRamps"), RF_Transient);
		StairRamps->SetupAttachment(Root);
		StairRamps->SetStaticMesh(CubeMesh);
		StairRamps->SetMobility(EComponentMobility::Static);
		StairRamps->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		StairRamps->SetVisibility(false);
		StairRamps->SetHiddenInGame(true);
		StairRamps->SetCastShadow(false);
		StairRamps->RegisterComponent();
		Generated.Add(StairRamps);
	}

	for (const FStaircase& S : Maze.Stairs)
	{
		const FVector2D AC = FMaze::CellCenterXY(S.AX, S.AY);
		const FVector2D DirVec{ float(DirDX[S.Dir]), float(DirDY[S.Dir]) };
		const FVector2D Perp(-DirVec.Y, DirVec.X);
		const FVector2D EntryEdge = AC - DirVec * (CellSizeM * 0.5f);
		const float ZLow = FMaze::FloorZ(S.LowerFloor);
		const float ZHigh = FMaze::FloorZ(S.LowerFloor + 1);
		const float StepTread = StairRunM / float(StairSteps);
		const float StepRise = FloorHeightM / float(StairSteps);
		const float HalfW = ClearWidthM * 0.5f;
		// Lower staircases (F0->F1) stay indoors (channel 1); upper staircases (F1->F2) catch sunlight pouring down from Floor 2!
		UMaterialInterface* const StepMat = (S.LowerFloor == 0) ? FloorIn : FloorSun;

		auto StairSpanBox = [&](UMaterialInterface* Mat, float S0, float S1, float P0, float P1, float Z0, float Z1, bool bCollide)
		{
			const FVector2D C0 = EntryEdge + DirVec * S0 + Perp * P0;
			const FVector2D C1 = EntryEdge + DirVec * S1 + Perp * P1;
			BoxM(Mat, FMath::Min(C0.X, C1.X), FMath::Max(C0.X, C1.X),
				FMath::Min(C0.Y, C1.Y), FMath::Max(C0.Y, C1.Y), Z0, Z1, bCollide);
		};

		for (int32 i = 0; i < StairSteps; ++i)
		{
			const float S0 = StairLandingM + float(i) * StepTread;
			const float S1 = S0 + StepTread;
			const float TopZ = ZLow + float(i + 1) * StepRise;
			// Visual crisp stone steps (smooth ramp below handles collision cleanly).
			StairSpanBox(StepMat, S0, S1, -HalfW, HalfW, ZLow, TopZ, false);
		}
		if (StairRamps)
		{
			const float SlopeLen = FMath::Sqrt(StairRunM * StairRunM + FloorHeightM * FloorHeightM);
			const FVector Tangent = FVector(DirVec.X * StairRunM, DirVec.Y * StairRunM, FloorHeightM) / SlopeLen;
			const FVector UpNorm = FVector(-DirVec.X * FloorHeightM, -DirVec.Y * FloorHeightM, StairRunM) / SlopeLen;
			const FVector RightVec = FVector::CrossProduct(UpNorm, Tangent).GetSafeNormal();
			const FQuat RampRot = FMatrix(Tangent, RightVec, UpNorm, FVector::ZeroVector).ToQuat();
			const float RampThick = 0.42f;
			const FVector2D MidXY = EntryEdge + DirVec * (StairLandingM + StairRunM * 0.5f);
			const FVector MidTopM(MidXY.X, MidXY.Y, (ZLow + ZHigh) * 0.5f);
			const FVector RampCenterM = MidTopM - UpNorm * (RampThick * 0.5f);
			StairRamps->AddInstance(FTransform(RampRot, O + RampCenterM * CM, FVector(SlopeLen + 0.16f, ClearWidthM, RampThick)), true);
		}
		// Solid stone masonry under the top landing (between step 16 at s=9.0 and the cell border wall at s=9.6).
		StairSpanBox(S.LowerFloor == 0 ? WallIn : WallSun, StairLandingM + StairRunM, 2.f * CellSizeM - HalfWallM,
			-HalfW, HalfW, ZLow, ZHigh - SlabThickM, true);
	}

	// ------------------------------------------------------------------ 4. Drop Shaft Rim Curbs & Wall Torches
	auto AddTorch = [&](const FVector& WallPosM, const FVector2D& OutNormal, bool bWithLight)
	{
		const FVector P = WallPosM + FVector(OutNormal.X * 0.24f, OutNormal.Y * 0.24f, 0.f);
		// Iron bracket + sconce cup (non-colliding visual detail).
		BoxM(IronIn, P.X - 0.08f, P.X + 0.08f, P.Y - 0.08f, P.Y + 0.08f, P.Z - 0.42f, P.Z, false);
		if (ConeMesh && FlameMat)
		{
			AddMeshInstance(ConeMesh, FlameMat,
				FTransform(FQuat::Identity, O + FVector(P.X, P.Y, P.Z + 0.22f) * CM, FVector(0.18f, 0.18f, 0.44f)), false);
		}
		if (bWithLight)
		{
			UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
			Lamp->SetupAttachment(Root);
			Lamp->SetMobility(EComponentMobility::Movable);
			Lamp->SetRelativeLocation(FVector(P.X + OutNormal.X * 0.55f, P.Y + OutNormal.Y * 0.55f, P.Z + 0.45f) * CM);
			Lamp->SetIntensityUnits(ELightUnits::Candelas);
			Lamp->SetIntensity(26.f);
			Lamp->SetLightColor(FLinearColor(1.f, 0.70f, 0.36f));
			Lamp->SetAttenuationRadius(1150.f);
			Lamp->SetCastShadows(false);
			Lamp->SetLightingChannels(false, true, false);
			Lamp->RegisterComponent();
			Generated.Add(Lamp);
		}
	};

	// Low stone curb warning edges on drop-shaft openings + a torch on the back wall of each shaft alcove.
	for (const FDropShaft& D : Maze.Drops)
	{
		const FVector2D C = FMaze::CellCenterXY(D.X, D.Y);
		const float FZ = FMaze::FloorZ(D.TopFloor);
		UMaterialInterface* const CurbMat = (D.TopFloor < NumFloors - 1) ? IronIn : IronMat;
		// Curb along the 3 closed walls framing the drop well (purely visual, no snagging collision).
		const float Inner = DropHoleHalfM;
		const float Outer = DropHoleHalfM + 0.18f;
		const float H = 0.12f;
		const int32 OpenSide = DirOpp[D.EntryDir];
		if (OpenSide != DirE) { BoxM(CurbMat, C.X + Inner, C.X + Outer, C.Y - Outer, C.Y + Outer, FZ, FZ + H, false); }
		if (OpenSide != DirW) { BoxM(CurbMat, C.X - Outer, C.X - Inner, C.Y - Outer, C.Y + Outer, FZ, FZ + H, false); }
		if (OpenSide != DirN) { BoxM(CurbMat, C.X - Inner, C.X + Inner, C.Y + Inner, C.Y + Outer, FZ, FZ + H, false); }
		if (OpenSide != DirS) { BoxM(CurbMat, C.X - Inner, C.X + Inner, C.Y - Outer, C.Y - Inner, FZ, FZ + H, false); }

		// Back-wall torch illuminating the open shaft.
		const FVector2D BackDir{ float(DirDX[D.EntryDir]), float(DirDY[D.EntryDir]) };
		const FVector2D BackWall = C + BackDir * (ClearWidthM * 0.5f);
		AddTorch(FVector(BackWall.X, BackWall.Y, FZ + 2.45f), -BackDir, D.TopFloor < NumFloors - 1);
	}

	// Torches at every stairwell bottom doorway and spaced evenly across Floors 0 & 1 so underground stone masonry glows richly.
	for (const FStaircase& S : Maze.Stairs)
	{
		const FVector2D AC = FMaze::CellCenterXY(S.AX, S.AY);
		const FVector2D DirVec{ float(DirDX[S.Dir]), float(DirDY[S.Dir]) };
		const FVector2D Perp(-DirVec.Y, DirVec.X);
		const FVector2D SideWall = AC + Perp * (ClearWidthM * 0.5f);
		AddTorch(FVector(SideWall.X, SideWall.Y, FMaze::FloorZ(S.LowerFloor) + 2.4f), -Perp, S.LowerFloor < NumFloors - 1);
	}
	int32 ExtraLights = 0;
	for (int32 F = 0; F < NumFloors - 1; ++F)
	{
		for (int32 Y = 2; Y < GridY - 2; Y += 4)
		{
			for (int32 X = 2; X < GridX - 2; X += 4)
			{
				const FCell& C = Maze.At(X, Y, F);
				if (C.Role != ECellRole::Normal && C.Role != ECellRole::Start && C.Role != ECellRole::DropLanding)
				{
					continue;
				}
				// Mount on the first closed wall of this cell.
				for (int32 D = 0; D < 4; ++D)
				{
					if (!C.IsOpen(D))
					{
						const FVector2D Center = FMaze::CellCenterXY(X, Y);
						const FVector2D WallDir{ float(DirDX[D]), float(DirDY[D]) };
						const FVector2D WallPt = Center + WallDir * (ClearWidthM * 0.5f);
						const bool bLamp = (ExtraLights < 12) && ((X + Y + F * 3) % 8 == 0);
						if (bLamp) { ++ExtraLights; }
						AddTorch(FVector(WallPt.X, WallPt.Y, FMaze::FloorZ(F) + 2.45f), -WallDir, bLamp);
						break;
					}
				}
			}
		}
	}

	// ------------------------------------------------------------------ 5. Golden Stone Exit Portal Archway (Floor 2)
	{
		const FVector2D EC = FMaze::CellCenterXY(Maze.ExitCell.X, Maze.ExitCell.Y);
		const float EZ = FMaze::FloorZ(Maze.ExitCell.Floor);
		// Orient the portal facing the open entry corridor of the Exit cell.
		int32 FaceDir = DirS;
		const FCell& ExitC = Maze.At(Maze.ExitCell.X, Maze.ExitCell.Y, Maze.ExitCell.Floor);
		for (int32 D = 0; D < 4; ++D)
		{
			if (ExitC.IsOpen(D))
			{
				FaceDir = D;
				break;
			}
		}
		const bool bFaceAlongX = (FaceDir == DirE || FaceDir == DirW);
		// Archway stands 4.45 m tall (strictly below the 5.60 m Floor 2 walls so it cannot be spotted over walls!).
		const float SpanHalf = 1.45f;
		const float PillarHalf = 0.34f;
		const float ArchH = 3.95f;
		const float LintelTop = 4.45f;

		// Golden stepped threshold plinth under the portal (non-blocking low trim).
		BoxM(GoldTrimMat ? static_cast<UMaterialInterface*>(GoldTrimMat) : FloorSun,
			EC.X - 1.65f, EC.X + 1.65f, EC.Y - 1.65f, EC.Y + 1.65f, EZ, EZ + 0.08f, false);

		if (bFaceAlongX)
		{
			// Arch faces +-X, spans along Y.
			BoxM(FloorSun, EC.X - PillarHalf, EC.X + PillarHalf, EC.Y - SpanHalf - PillarHalf, EC.Y - SpanHalf + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(FloorSun, EC.X - PillarHalf, EC.X + PillarHalf, EC.Y + SpanHalf - PillarHalf, EC.Y + SpanHalf + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(FloorSun, EC.X - PillarHalf - 0.08f, EC.X + PillarHalf + 0.08f, EC.Y - SpanHalf - PillarHalf - 0.12f, EC.Y + SpanHalf + PillarHalf + 0.12f, EZ + ArchH, EZ + LintelTop, false);
			if (PortalMat)
			{
				BoxM(PortalMat, EC.X - 0.12f, EC.X + 0.12f, EC.Y - SpanHalf + PillarHalf, EC.Y + SpanHalf - PillarHalf, EZ + 0.08f, EZ + ArchH, false);
			}
		}
		else
		{
			// Arch faces +-Y, spans along X.
			BoxM(FloorSun, EC.X - SpanHalf - PillarHalf, EC.X - SpanHalf + PillarHalf, EC.Y - PillarHalf, EC.Y + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(FloorSun, EC.X + SpanHalf - PillarHalf, EC.X + SpanHalf + PillarHalf, EC.Y - PillarHalf, EC.Y + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(FloorSun, EC.X - SpanHalf - PillarHalf - 0.12f, EC.X + SpanHalf + PillarHalf + 0.12f, EC.Y - PillarHalf - 0.08f, EC.Y + PillarHalf + 0.08f, EZ + ArchH, EZ + LintelTop, false);
			if (PortalMat)
			{
				BoxM(PortalMat, EC.X - SpanHalf + PillarHalf, EC.X + SpanHalf - PillarHalf, EC.Y - 0.12f, EC.Y + 0.12f, EZ + 0.08f, EZ + ArchH, false);
			}
		}

		// Warm golden beacon light glowing inside the Exit chamber (Channel 0).
		UPointLightComponent* ExitLight = NewObject<UPointLightComponent>(this, TEXT("LabyrinthExitLight"), RF_Transient);
		ExitLight->SetupAttachment(Root);
		ExitLight->SetMobility(EComponentMobility::Movable);
		ExitLight->SetRelativeLocation(FVector(EC.X, EC.Y, EZ + 2.6f) * CM);
		ExitLight->SetIntensityUnits(ELightUnits::Candelas);
		ExitLight->SetIntensity(80.f);
		ExitLight->SetLightColor(FLinearColor(1.f, 0.86f, 0.35f));
		ExitLight->SetAttenuationRadius(1200.f);
		ExitLight->SetCastShadows(false);
		ExitLight->RegisterComponent();
		Generated.Add(ExitLight);
	}

	// ------------------------------------------------------------------ 6. Channel-1 Indoor Fill Light & Atmospheric Fog
	// Straight-down channel-1 fill light illuminates underground stone Floors 0 & 1 cleanly on mobile forward
	// rendering (no directional shadows or compass clues, crisp readable stone textures everywhere!).
	{
		UDirectionalLightComponent* IndoorFill = NewObject<UDirectionalLightComponent>(this, TEXT("LabyrinthIndoorFill"), RF_Transient);
		IndoorFill->SetupAttachment(Root);
		IndoorFill->SetMobility(EComponentMobility::Movable);
		IndoorFill->SetWorldRotation(FRotator(-84.f, 0.f, 0.f));
		IndoorFill->SetIntensity(0.45f);
		IndoorFill->SetLightColor(FLinearColor(1.0f, 0.88f, 0.74f));
		IndoorFill->SetAtmosphereSunLight(false);
		IndoorFill->SetCastShadows(false);
		IndoorFill->SetLightingChannels(false, true, false);
		IndoorFill->ForwardShadingPriority = -1; // never displaces the outdoor sun on channel 0
		IndoorFill->RegisterComponent();
		Generated.Add(IndoorFill);
	}

	if (PostProcess)
	{
		// Hold a crisp, rich stone exposure so bright sandstone floors and sunlit walls never wash out.
		PostProcess->Settings.bOverride_AutoExposureBias = true;
		PostProcess->Settings.AutoExposureBias = -0.85f;
	}

	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetVisibility(true);
		Fog->SetRelativeLocation(FVector(0.f, 0.f, 500.f));
		Fog->SetFogDensity(0.0024f);
		Fog->SetFogHeightFalloff(0.12f);
		Fog->SetFogMaxOpacity(0.55f);
		Fog->SetStartDistance(1100.f);
		Fog->SetFogInscatteringColor(FLinearColor(0.52f, 0.56f, 0.62f));
		Fog->MarkRenderStateDirty();
	}
}
