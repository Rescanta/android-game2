// Labyrinth game mode: builds the level's maze (World/LabyrinthLayout.h: any size, 1-3 storeys) in the level's own materials
// (World/LabyrinthThemes.h), and shows what moves in it (LabyrinthLayout::FRun: keys, locked doors, one-way gates).
// Storeys with a ceiling are on lighting channel 1 (uniform downward fill + warm wall torches, so there is no sun compass
// underground); the top storey is open to the sky (unless the theme has a roof) with towering 5.6 m walls that hide the
// golden exit archway until one stands before it.

#include "World/LakeWorld.h"
#include "World/CastleTorches.h"
#include "World/LabyrinthLayout.h"
#include "World/LabyrinthThemes.h"

#include "Components/BoxComponent.h"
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

	/** World-local 2D bounding box of a stairwell cutout in the upper floor slab (s in [0.40, 9.00], perp in [-2.10, +2.10]). */
	FBox2D StairCutoutRect(const FMaze& Maze, const FStaircase& S)
	{
		const FVector2D AC = Maze.CellCenterXY(S.AX, S.AY);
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

	FBox2D DropCutoutRect(const FMaze& Maze, int32 X, int32 Y)
	{
		const FVector2D C = Maze.CellCenterXY(X, Y);
		return FBox2D(C - FVector2D(DropHoleHalfM, DropHoleHalfM), C + FVector2D(DropHoleHalfM, DropHoleHalfM));
	}
}

void ALakeWorld::BuildLabyrinth()
{
	using namespace LabyrinthLayout;
	using namespace LabyrinthBuildLocal;

	const FMaze& Maze = GetMaze(Terrain.LabyrinthLevel);
	const FVector O = GetActorLocation();

	const LabyrinthThemes::FTheme& Theme = LabyrinthThemes::Get(Terrain.LabyrinthLevel);
	// Is there a ceiling over this storey?
	auto IsIndoors = [&](int32 F) { return F < Maze.Floors - 1 || Theme.bRoof; };
	// Grid lines (the walls' middles), Edge 0 .. Size.
	auto VertexX = [&](int32 EdgeX) { return -Maze.HalfX() + float(EdgeX) * CellSizeM; };
	auto VertexY = [&](int32 EdgeY) { return -Maze.HalfY() + float(EdgeY) * CellSizeM; };

	// The torches' light, worked out beforehand (tools/bake-light.sh): every storey that daylight doesn't reach.
	const int32 TorchStoreys = Theme.bRoof || Theme.bNight ? Maze.Floors : Maze.Floors - 1;
	const bool bLamps = LabyrinthThemes::HasLamps(Terrain.LabyrinthLevel);
	if (TorchStoreys > 0 && !bLamps)
	{
		const float TopM = FMaze::FloorZ(TorchStoreys - 1) + (IsIndoors(TorchStoreys - 1) ? FloorHeightM : TopWallHeightM);
		UseBakedLight(FString::Printf(TEXT("Labyrinth%d"), Terrain.LabyrinthLevel), FVector(-Maze.HalfX() - 0.5f, -Maze.HalfY() - 0.5f, -0.4f),
			FVector(2.f * Maze.HalfX() + 1.f, 2.f * Maze.HalfY() + 1.f, TopM + 0.8f), FVector(0.5f, 0.5f, 0.4f), 0.3f);
	}

	// (At night the open storey has torches too; its moonlight stays.)
	auto Open = [&](UMaterialInterface* Mat) -> UMaterialInterface* { return Theme.bNight && Mat ? Torchlit(Mat, Mat->GetName() + TEXT("_Torchlit")) : Mat; };
	UMaterialInterface* const WallSun = Open(MatLabyrinthWall);
	UMaterialInterface* const FloorSun = MatLabyrinthFloor ? Open(MatLabyrinthFloor) : WallSun;
	UMaterialInterface* const WallIn = Shade(WallSun);
	UMaterialInterface* const FloorIn = Shade(FloorSun);
	UMaterialInterface* const IronMat = MatMetal ? MatMetal.Get() : WallIn;
	UMaterialInterface* const IronIn = Shade(IronMat);

	UMaterialInterface* EmissiveBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"), nullptr, LOAD_NoWarn | LOAD_Quiet);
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
	const FBox2D FullSlab(FVector2D(-Maze.HalfX() - HalfWallM, -Maze.HalfY() - HalfWallM),
		FVector2D(Maze.HalfX() + HalfWallM, Maze.HalfY() + HalfWallM));

	// Floor 0: single solid foundation slab underneath everything.
	BoxM(IsIndoors(0) ? FloorIn : FloorSun, FullSlab.Min.X, FullSlab.Max.X, FullSlab.Min.Y, FullSlab.Max.Y, -SlabThickM, 0.f);
	if (Theme.bRoof)
	{
		const float RoofZ = FMaze::FloorZ(Maze.Floors);
		// (Without clues: like the ceilings below, which are the next storey's floor. Else one could tell the top storey.)
		BoxM(Theme.bNoClues ? FloorIn : WallIn, FullSlab.Min.X, FullSlab.Max.X, FullSlab.Min.Y, FullSlab.Max.Y, RoofZ - SlabThickM, RoofZ);
	}

	// Floors 1 and 2: subtract stairwell voids & drop-shaft holes, then emit merged non-overlapping rectangles.
	for (int32 F = 1; F < Maze.Floors; ++F)
	{
		TArray<FBox2D> Holes;
		for (const FStaircase& S : Maze.Stairs)
		{
			if (S.LowerFloor == F - 1)
			{
				Holes.Add(StairCutoutRect(Maze, S));
			}
		}
		for (const FDropShaft& D : Maze.Drops)
		{
			// Cut out Floor F whenever the drop starts at F OR plunges straight through F (2-storey drop 2 -> 0).
			if (D.TopFloor == F || (D.TopFloor > F && D.BottomFloor < F))
			{
				Holes.Add(DropCutoutRect(Maze, D.X, D.Y));
			}
		}
		const TArray<FBox2D> Pieces = SubtractHoles(FullSlab, Holes);
		const float ZTop = FMaze::FloorZ(F);
		const float ZBot = ZTop - SlabThickM;
		if (IsIndoors(F))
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
	// Walls along X go on through the corners they cross instead of ending at a post there: about a fifth fewer pieces. Only the newer
	// levels: the older ones' torch light was worked out for the pieces they have (tools/bake-light.sh).
	const bool bLongWalls = Terrain.LabyrinthLevel >= 13;
	for (int32 F = 0; F < Maze.Floors; ++F)
	{
		const float Z0 = FMaze::FloorZ(F);
		const float Z1 = IsIndoors(F) ? (FMaze::FloorZ(F + 1) - SlabThickM) : (FMaze::FloorZ(F) + TopWallHeightM);
		UMaterialInterface* const WMat = IsIndoors(F) ? WallIn : WallSun;

		auto IsJunctionPost = [&](int32 VX, int32 VY) -> bool
		{
			const bool bW = (VX > 0) && Maze.HasWallY(F, VX - 1, VY);
			const bool bE = (VX < Maze.SizeX) && Maze.HasWallY(F, VX, VY);
			const bool bS = (VY > 0) && Maze.HasWallX(F, VX, VY - 1);
			const bool bN = (VY < Maze.SizeY) && Maze.HasWallX(F, VX, VY);
			if (!bW && !bE && !bS && !bN)
			{
				return false;
			}
			// Straight-through interior vertices merge directly into their horizontal or vertical wall run!
			if (bW && bE && (bLongWalls || (!bN && !bS))) { return false; }
			if (bN && bS && !bW && !bE) { return false; }
			return true;
		};

		// Junction / corner / endpoint posts (0.80 x 0.80 m).
		for (int32 VY = 0; VY <= Maze.SizeY; ++VY)
		{
			for (int32 VX = 0; VX <= Maze.SizeX; ++VX)
			{
				if (IsJunctionPost(VX, VY))
				{
					const float PX = VertexX(VX), PY = VertexY(VY);
					BoxM(WMat, PX - HalfWallM, PX + HalfWallM, PY - HalfWallM, PY + HalfWallM, Z0, Z1);
				}
			}
		}

		// Merged contiguous horizontal walls (along X at each row border EdgeY).
		for (int32 EdgeY = 0; EdgeY <= Maze.SizeY; ++EdgeY)
		{
			const float PY = VertexY(EdgeY);
			int32 X = 0;
			while (X < Maze.SizeX)
			{
				if (!Maze.HasWallY(F, X, EdgeY))
				{
					++X;
					continue;
				}
				const int32 StartX = X;
				++X;
				while (X < Maze.SizeX && Maze.HasWallY(F, X, EdgeY) && !IsJunctionPost(X, EdgeY))
				{
					++X;
				}
				BoxM(WMat, VertexX(StartX) + HalfWallM, VertexX(X) - HalfWallM, PY - HalfWallM, PY + HalfWallM, Z0, Z1);
			}
		}

		// Merged contiguous vertical walls (along Y at each column border EdgeX).
		for (int32 EdgeX = 0; EdgeX <= Maze.SizeX; ++EdgeX)
		{
			const float PX = VertexX(EdgeX);
			int32 Y = 0;
			while (Y < Maze.SizeY)
			{
				if (!Maze.HasWallX(F, EdgeX, Y))
				{
					++Y;
					continue;
				}
				const int32 StartY = Y;
				++Y;
				// (A wall along X that goes on through here ends this one too.)
				auto IsCrossed = [&](int32 VY) { return (EdgeX > 0 && Maze.HasWallY(F, EdgeX - 1, VY)) || (EdgeX < Maze.SizeX && Maze.HasWallY(F, EdgeX, VY)); };
				while (Y < Maze.SizeY && Maze.HasWallX(F, EdgeX, Y) && !IsJunctionPost(EdgeX, Y) && !IsCrossed(Y))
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
		const FVector2D AC = Maze.CellCenterXY(S.AX, S.AY);
		const FVector2D DirVec{ float(DirDX[S.Dir]), float(DirDY[S.Dir]) };
		const FVector2D Perp(-DirVec.Y, DirVec.X);
		const FVector2D EntryEdge = AC - DirVec * (CellSizeM * 0.5f);
		const float ZLow = FMaze::FloorZ(S.LowerFloor);
		const float ZHigh = FMaze::FloorZ(S.LowerFloor + 1);
		const float StepTread = StairRunM / float(StairSteps);
		const float StepRise = FloorHeightM / float(StairSteps);
		const float HalfW = ClearWidthM * 0.5f;
		// Flights that come out on the open top storey catch the sunlight pouring down; the others stay indoors (channel 1).
		UMaterialInterface* const StepMat = IsIndoors(S.LowerFloor + 1) ? FloorIn : FloorSun;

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
		StairSpanBox(IsIndoors(S.LowerFloor + 1) ? WallIn : WallSun, StairLandingM + StairRunM, 2.f * CellSizeM - HalfWallM,
			-HalfW, HalfW, ZLow, ZHigh - SlabThickM, true);
	}

	// ------------------------------------------------------------------ 4. Drop Shaft Rim Curbs & Wall Torches
	auto AddTorch = [&](const FVector& WallPosM, const FVector2D& OutNormal)
	{
		const int32 Storey = Maze.FloorAt(WallPosM.Z);
		const FVector P = WallPosM + FVector(OutNormal.X * 0.24f, OutNormal.Y * 0.24f, 0.f);
		// Iron bracket + sconce cup (non-colliding visual detail).
		BoxM(IsIndoors(Storey) ? IronIn : IronMat, P.X - 0.08f, P.X + 0.08f, P.Y - 0.08f, P.Y + 0.08f, P.Z - 0.42f, P.Z, false);
		BoxM(FlameMat, P.X - 0.07f, P.X + 0.07f, P.Y - 0.07f, P.Y + 0.07f, P.Z, P.Z + 0.06f, false); // embers
		AddTorchFire(FVector(P.X, P.Y, P.Z + 0.03f), FVector(P.X + OutNormal.X * 0.8f, P.Y + OutNormal.Y * 0.8f, P.Z + 0.4f), Storey < TorchStoreys && !bLamps ? 6.f : 0.f);
		if (bLamps && Storey < TorchStoreys)
		{
			AddLabyrinthTorchLamp(FVector(P.X + OutNormal.X * 0.7f, P.Y + OutNormal.Y * 0.7f, P.Z + 0.4f), 26.f);
		}
	};

	// Low stone curb warning edges on drop-shaft openings + a torch on the back wall of each shaft alcove.
	for (const FDropShaft& D : Maze.Drops)
	{
		const FVector2D C = Maze.CellCenterXY(D.X, D.Y);
		const float FZ = FMaze::FloorZ(D.TopFloor);
		UMaterialInterface* const CurbMat = IsIndoors(D.TopFloor) ? IronIn : IronMat;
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
		AddTorch(FVector(BackWall.X, BackWall.Y, FZ + 2.45f), -BackDir);
	}

	// Torches at every stairwell bottom doorway and spaced evenly across Floors 0 & 1 so underground stone masonry glows richly.
	for (const FStaircase& S : Maze.Stairs)
	{
		const FVector2D AC = Maze.CellCenterXY(S.AX, S.AY);
		const FVector2D DirVec{ float(DirDX[S.Dir]), float(DirDY[S.Dir]) };
		const FVector2D Perp(-DirVec.Y, DirVec.X);
		const FVector2D SideWall = AC + Perp * (ClearWidthM * 0.5f);
		AddTorch(FVector(SideWall.X, SideWall.Y, FMaze::FloorZ(S.LowerFloor) + 2.4f), -Perp);
	}
	const int32 TorchStep = Maze.IsSketch() ? 3 : 4, TorchFrom = Maze.IsSketch() ? 1 : 2;
	for (int32 F = 0; F < Maze.Floors; ++F)
	{
		if (!IsIndoors(F) && !Theme.bNight)
		{
			continue; // daylight
		}
		for (int32 Y = TorchFrom; Y < Maze.SizeY - TorchFrom; Y += TorchStep)
		{
			for (int32 X = TorchFrom; X < Maze.SizeX - TorchFrom; X += TorchStep)
			{
				const FCell& C = Maze.At(X, Y, F);
				if (C.Role != ECellRole::Normal && C.Role != ECellRole::Start && C.Role != ECellRole::DropLanding)
				{
					continue;
				}
				// Mount on the first closed wall of this cell.
				const int32 First = Theme.bNoClues ? int32(GetTypeHash(FIntVector(X, Y, F)) % 4) : 0;
				for (int32 Try = 0; Try < 4; ++Try)
				{
					const int32 D = (First + Try) % 4;
					if (!C.IsOpen(D))
					{
						const FVector2D Center = Maze.CellCenterXY(X, Y);
						const FVector2D WallDir{ float(DirDX[D]), float(DirDY[D]) };
						const FVector2D WallPt = Center + WallDir * (ClearWidthM * 0.5f);
						AddTorch(FVector(WallPt.X, WallPt.Y, FMaze::FloorZ(F) + 2.45f), -WallDir);
						break;
					}
				}
			}
		}
	}

	// ------------------------------------------------------------------ 5. Golden Stone Exit Portal Archway
	{
		const FVector2D EC = Maze.CellCenterXY(Maze.ExitCell.X, Maze.ExitCell.Y);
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
		UMaterialInterface* const ArchMat = IsIndoors(Maze.ExitCell.Floor) ? FloorIn : FloorSun;
		const bool bFaceAlongX = (FaceDir == DirE || FaceDir == DirW);
		// Archway stands 4.45 m tall (strictly below the 5.60 m Floor 2 walls so it cannot be spotted over walls!).
		const float SpanHalf = 1.45f;
		const float PillarHalf = 0.34f;
		const float ArchH = IsIndoors(Maze.ExitCell.Floor) ? 3.55f : 3.95f;
		const float LintelTop = ArchH + 0.5f;

		// Golden stepped threshold plinth under the portal (non-blocking low trim).
		BoxM(GoldTrimMat ? static_cast<UMaterialInterface*>(GoldTrimMat) : ArchMat,
			EC.X - 1.65f, EC.X + 1.65f, EC.Y - 1.65f, EC.Y + 1.65f, EZ, EZ + 0.08f, false);

		if (bFaceAlongX)
		{
			// Arch faces +-X, spans along Y.
			BoxM(ArchMat, EC.X - PillarHalf, EC.X + PillarHalf, EC.Y - SpanHalf - PillarHalf, EC.Y - SpanHalf + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(ArchMat, EC.X - PillarHalf, EC.X + PillarHalf, EC.Y + SpanHalf - PillarHalf, EC.Y + SpanHalf + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(ArchMat, EC.X - PillarHalf - 0.08f, EC.X + PillarHalf + 0.08f, EC.Y - SpanHalf - PillarHalf - 0.12f, EC.Y + SpanHalf + PillarHalf + 0.12f, EZ + ArchH, EZ + LintelTop, false);
			if (PortalMat)
			{
				BoxM(PortalMat, EC.X - 0.12f, EC.X + 0.12f, EC.Y - SpanHalf + PillarHalf, EC.Y + SpanHalf - PillarHalf, EZ + 0.08f, EZ + ArchH, false);
			}
		}
		else
		{
			// Arch faces +-Y, spans along X.
			BoxM(ArchMat, EC.X - SpanHalf - PillarHalf, EC.X - SpanHalf + PillarHalf, EC.Y - PillarHalf, EC.Y + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(ArchMat, EC.X + SpanHalf - PillarHalf, EC.X + SpanHalf + PillarHalf, EC.Y - PillarHalf, EC.Y + PillarHalf, EZ, EZ + ArchH, false);
			BoxM(ArchMat, EC.X - SpanHalf - PillarHalf - 0.12f, EC.X + SpanHalf + PillarHalf + 0.12f, EC.Y - PillarHalf - 0.08f, EC.Y + PillarHalf + 0.08f, EZ + ArchH, EZ + LintelTop, false);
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
		ExitLight->SetLightingChannels(!IsIndoors(Maze.ExitCell.Floor), IsIndoors(Maze.ExitCell.Floor), false);
		ExitLight->RegisterComponent();
		Generated.Add(ExitLight);
	}

	BuildLabyrinthGates();
	BuildLabyrinthProps(TorchStoreys);
	GetFlames()->BuildMesh();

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
		PostProcess->Settings.AutoExposureBias = Theme.ExposureBias;
	}

	if (UExponentialHeightFogComponent* Fog = FindComponentByClass<UExponentialHeightFogComponent>())
	{
		Fog->SetVisibility(true);
		Fog->SetRelativeLocation(FVector(0.f, 0.f, 500.f));
		Fog->SetFogDensity(0.0024f);
		Fog->SetFogHeightFalloff(0.12f);
		Fog->SetFogMaxOpacity(0.55f);
		Fog->SetStartDistance(1100.f);
		Fog->SetFogInscatteringColor(Theme.bNight ? FLinearColor(0.02f, 0.03f, 0.05f) : FLinearColor(0.52f, 0.56f, 0.62f));
		Fog->MarkRenderStateDirty();
	}
}

void ALakeWorld::LoadLabyrinthAssets()
{
	const LabyrinthThemes::FTheme& Theme = LabyrinthThemes::Get(Terrain.LabyrinthLevel);
	auto Material = [](const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	auto Surface = [&](const LabyrinthThemes::FSurface& S, const TCHAR* Name) -> UMaterialInterface*
	{
		UMaterialInterface* const Base = Material(S.Material);
		if (!Base || (!S.Texture && S.TileCm <= 0.f && S.Tint.A <= 0.f))
		{
			return Base;
		}
		UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Base, this, Name);
		if (S.Texture)
		{
			if (UTexture* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Lake/Textures/%s.%s"), S.Texture, S.Texture), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Made->SetTextureParameterValue(TEXT("Tex"), Tex);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("Labyrinth level %d: no texture %s"), Terrain.LabyrinthLevel, S.Texture);
			}
		}
		if (S.TileCm > 0.f)
		{
			Made->SetScalarParameterValue(TEXT("TileSize"), S.TileCm);
		}
		if (S.Tint.A > 0.f)
		{
			Made->SetVectorParameterValue(TEXT("TintA"), S.Tint);
			Made->SetVectorParameterValue(TEXT("TintB"), S.Tint * FLinearColor(0.93f, 0.93f, 0.93f, 1.f));
		}
		return Made;
	};
	MatLabyrinthWall = Surface(Theme.Wall, TEXT("LabyrinthWall"));
	MatLabyrinthFloor = Surface(Theme.Floor, TEXT("LabyrinthFloor"));
	LabyrinthPropMeshes.Reset();
	LabyrinthPropMaterials.Reset();
	LabyrinthPropLeaves.Reset();
	for (const LabyrinthThemes::FProp& P : Theme.Props)
	{
		LabyrinthPropMeshes.Add(LoadObject<UStaticMesh>(nullptr, P.Mesh, nullptr, LOAD_NoWarn | LOAD_Quiet));
		LabyrinthPropMaterials.Add(P.Material ? Material(P.Material) : nullptr);
		LabyrinthPropLeaves.Add(P.Leaves ? Material(P.Leaves) : nullptr);
		if (!LabyrinthPropMeshes.Last() || (P.Material && !LabyrinthPropMaterials.Last()) || (P.Leaves && !LabyrinthPropLeaves.Last()))
		{
			UE_LOG(LogTemp, Warning, TEXT("Labyrinth level %d: prop %s / %s is missing"), Terrain.LabyrinthLevel, P.Mesh, P.Material ? P.Material : TEXT("-"));
		}
	}
}

UPointLightComponent* ALakeWorld::AddLabyrinthLamp(const FVector& AtM, bool bIndoors, float Candelas, const FLinearColor& Color, float RadiusCm)
{
	UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	Lamp->SetupAttachment(Root);
	Lamp->SetMobility(EComponentMobility::Movable);
	Lamp->SetRelativeLocation(AtM * 100.f);
	Lamp->SetIntensityUnits(ELightUnits::Candelas);
	Lamp->SetIntensity(Candelas);
	Lamp->SetLightColor(Color);
	Lamp->SetAttenuationRadius(RadiusCm);
	Lamp->SetCastShadows(false);
	Lamp->SetLightingChannels(!bIndoors, bIndoors, false);
	Lamp->RegisterComponent();
	Generated.Add(Lamp);
	return Lamp;
}

void ALakeWorld::AddLabyrinthTorchLamp(const FVector& AtM, float Candelas)
{
	const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(Terrain.LabyrinthLevel);
	const bool bIndoors = Maze.FloorAt(AtM.Z) < Maze.Floors - 1 || LabyrinthThemes::Get(Terrain.LabyrinthLevel).bRoof;
	UPointLightComponent* const Lamp = AddLabyrinthLamp(AtM, bIndoors, Candelas, BakedTorchColor, LabyrinthLampRadiusM * 100.f);
	Lamp->SetVisibility(false);
	LabyrinthLamps.Add(Lamp);
}

void ALakeWorld::UpdateLabyrinthLamps(const FVector& Eye)
{
	using namespace LabyrinthLayout;
	if (LabyrinthLamps.Num() == 0)
	{
		return;
	}
	const FMaze& Maze = GetMaze(Terrain.LabyrinthLevel);
	const FVector At = ToMetres(Eye);
	const FIntPoint XY = Maze.WorldToCell(At.X, At.Y);
	const int32 Cell = Maze.Index(XY.X, XY.Y, Maze.FloorAt(At.Z - 1.6f));
	if (Cell == LabyrinthLampsCell)
	{
		return;
	}
	LabyrinthLampsCell = Cell;
	const TArray<uint8> Seen = Maze.CellsInSight(Cell);
	constexpr int32 Reach = 3; // cells
	static_assert(LabyrinthLampRadiusM < (Reach - 0.5f) * CellSizeM);
	for (UPointLightComponent* Lamp : LabyrinthLamps)
	{
		// Its light goes through walls and floors (no shadows): on if any cell within its reach is in sight.
		const FVector L = Lamp->GetRelativeLocation() / 100.;
		const FIntPoint C = Maze.WorldToCell(L.X, L.Y);
		bool bOn = false;
		for (int32 F = 0; F < Maze.Floors && !bOn; ++F)
		{
			const double DZ = FMath::Max3(0., FMaze::FloorZ(F) - L.Z, L.Z - FMaze::FloorZ(F) - TopWallHeightM);
			for (int32 Y = FMath::Max(0, C.Y - Reach); Y <= FMath::Min(Maze.SizeY - 1, C.Y + Reach) && !bOn; ++Y)
			{
				for (int32 X = FMath::Max(0, C.X - Reach); X <= FMath::Min(Maze.SizeX - 1, C.X + Reach) && !bOn; ++X)
				{
					if (Seen[Maze.Index(X, Y, F)])
					{
						const FVector2D Mid = Maze.CellCenterXY(X, Y);
						const double DX = FMath::Max(0., FMath::Abs(L.X - Mid.X) - CellSizeM * 0.5), DY = FMath::Max(0., FMath::Abs(L.Y - Mid.Y) - CellSizeM * 0.5);
						bOn = DX * DX + DY * DY + DZ * DZ < FMath::Square(LabyrinthLampRadiusM);
					}
				}
			}
		}
		if (Lamp->IsVisible() != bOn)
		{
			Lamp->SetVisibility(bOn);
		}
	}
}

const FLabyrinthNav& ALakeWorld::GetLabyrinthNav() const
{
	if (!LabyrinthNav.IsBuilt())
	{
		LabyrinthNav.Build(LabyrinthLayout::GetMaze(Terrain.LabyrinthLevel), !LabyrinthThemes::Get(Terrain.LabyrinthLevel).bRoof);
	}
	LabyrinthNav.SetOpenDoors(LabyrinthRun.bOpen);
	return LabyrinthNav;
}

void ALakeWorld::BuildLabyrinthGates()
{
	using namespace LabyrinthLayout;
	const FMaze& Maze = GetMaze(Terrain.LabyrinthLevel);
	const LabyrinthThemes::FTheme& Theme = LabyrinthThemes::Get(Terrain.LabyrinthLevel);
	LabyrinthRun.Begin(Maze);
	LabyrinthClock = 0.f;
	if (Maze.Gates.Num() == 0 && Maze.Keys.Num() == 0)
	{
		return;
	}
	auto Material = [](const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	UMaterialInterface* const Emissive = Material(TEXT("M_Emissive"));
	UMaterialInterface* const Wood = Material(TEXT("MI_CastleWood"));
	UStaticMesh* const Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	// Where the picture is brightened for the dark, full strength turns every colour white.
	const float GlowStrength = Theme.bNight ? 0.4f : Theme.bRoof ? 0.16f : 1.f;
	auto Glow = [&](const FLinearColor& Color) -> UMaterialInterface*
	{
		if (!Emissive)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Emissive, this);
		D->SetVectorParameterValue(TEXT("Color"), Color * GlowStrength);
		return D;
	};
	UMaterialInterface* const Go = Glow(FLinearColor(0.12f, 0.95f, 0.22f));
	UMaterialInterface* const Stop = Glow(FLinearColor(0.95f, 0.07f, 0.05f));
	const FVector Origin = GetActorLocation();

	auto Mover = [&](const FVector& AtM, const FRotator& Turn)
	{
		USceneComponent* C = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->SetWorldLocationAndRotation(Origin + AtM * 100.f, Turn);
		C->RegisterComponent();
		Generated.Add(C);
		return C;
	};
	// One batch of the same mesh + material on a parent; Size / At in metres, in the parent's own directions.
	struct FPart
	{
		FVector At, Size;
		FRotator Turn = FRotator::ZeroRotator;
	};
	auto Add = [&](USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, bool bIndoors, const TArray<FPart>& Parts)
	{
		if (!Mesh)
		{
			return;
		}
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetLightingChannels(!bIndoors, bIndoors, false);
		C->RegisterComponent();
		Generated.Add(C);
		for (const FPart& P : Parts)
		{
			C->AddInstance(FTransform(P.Turn, P.At * 100.f, P.Size)); // (engine shapes are 1 m)
		}
	};

	constexpr float BeamZ = 3.45f, BeamH = 0.55f;
	for (const FGate& G : Maze.Gates)
	{
		const bool bIndoors = G.Floor < Maze.Floors - 1 || Theme.bRoof;
		const FVector At = Maze.GatePos(G);
		// The gate's own directions: +X = the way through, Y = across the passage.
		const FRotator Turn(0.f, FMath::RadiansToDegrees(FMath::Atan2(float(DirDY[G.Dir]), float(DirDX[G.Dir]))), 0.f);
		USceneComponent* const Frame = Mover(At, Turn);
		USceneComponent* const Panel = Mover(At, Turn);
		LabyrinthGateMovers.Add(Panel);
		const float W = ClearWidthM;
		UMaterialInterface* const Beam = Theme.Pictures > 0 ? MatLabyrinthWall.Get() : Wood; // (no other picture in there)
		UMaterialInterface* const BeamMat = bIndoors ? Shade(Beam) : Beam;
		UMaterialInterface* const Iron = bIndoors ? Shade(MatMetal) : MatMetal.Get();
		Add(Frame, CubeMesh, BeamMat, bIndoors, { { FVector(0.f, 0.f, BeamZ + BeamH * 0.5f), FVector(0.5f, W, BeamH) },
			{ FVector(0.f, W * 0.5f - 0.14f, BeamZ * 0.5f), FVector(0.42f, 0.28f, BeamZ) }, { FVector(0.f, -W * 0.5f + 0.14f, BeamZ * 0.5f), FVector(0.42f, 0.28f, BeamZ) } });
		if (G.IsDoor())
		{
			UMaterialInterface* const Color = Glow(LabyrinthThemes::KeyColor(G.Key) * 0.9f);
			const float DW = W - 0.56f;
			Add(Panel, CubeMesh, BeamMat, bIndoors, { { FVector(0.f, 0.f, BeamZ * 0.5f), FVector(0.18f, DW, BeamZ - 0.02f) } });
			Add(Panel, CubeMesh, Iron, bIndoors, { { FVector(0.f, 0.f, 0.75f), FVector(0.24f, DW - 0.02f, 0.16f) }, { FVector(0.f, 0.f, 2.75f), FVector(0.24f, DW - 0.02f, 0.16f) } });
			// The lock in the key's colour, a dark keyhole in it, on both sides; and a bar of the same colour over the door.
			Add(Panel, CubeMesh, Color, bIndoors, { { FVector(0.f, 0.f, 1.55f), FVector(0.30f, 0.95f, 0.95f) } });
			Add(Panel, CylinderMesh, Iron, bIndoors, { { FVector(0.f, 0.f, 1.68f), FVector(0.26f, 0.26f, 0.36f), FRotator(90.f, 0.f, 0.f) } });
			Add(Panel, CubeMesh, Iron, bIndoors, { { FVector(0.f, 0.f, 1.43f), FVector(0.35f, 0.11f, 0.4f) } });
			Add(Frame, CubeMesh, Color, bIndoors, { { FVector(0.f, 0.f, BeamZ + BeamH * 0.5f), FVector(0.56f, W * 0.55f, 0.16f) } });
		}
		else
		{
			TArray<FPart> Bars;
			constexpr int32 NumBars = 8;
			for (int32 i = 0; i < NumBars; ++i)
			{
				Bars.Add({ FVector(0.f, (float(i) / (NumBars - 1) - 0.5f) * (W - 0.75f), BeamZ * 0.5f), FVector(0.1f, 0.1f, BeamZ - 0.02f) });
			}
			for (float Z : { 0.5f, 1.5f, 2.5f })
			{
				Bars.Add({ FVector(0.f, 0.f, Z), FVector(0.07f, W - 0.6f, 0.09f) });
			}
			Add(Panel, CubeMesh, Iron, bIndoors, Bars);
			// Over the way in a green arrow (straight on), over the way back a red bar.
			Add(Frame, Cone, Go, bIndoors, { { FVector(-0.26f, 0.f, BeamZ + BeamH * 0.5f), FVector(0.05f, 0.6f, 0.42f) } });
			Add(Frame, CubeMesh, Stop, bIndoors, { { FVector(0.26f, 0.f, BeamZ + BeamH * 0.5f), FVector(0.05f, 1.3f, 0.15f) } });
		}
		UBoxComponent* Block = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
		Block->SetupAttachment(Frame);
		Block->SetMobility(EComponentMobility::Movable);
		Block->SetBoxExtent(FVector(10.f, W * 50.f, TopWallHeightM * 50.f));
		Block->SetRelativeLocation(FVector(0.f, 0.f, TopWallHeightM * 50.f));
		Block->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Block->SetCanEverAffectNavigation(false);
		Block->RegisterComponent();
		Generated.Add(Block);
		LabyrinthGateBlocks.Add(Block);
	}
	for (const FMazeKey& K : Maze.Keys)
	{
		const bool bIndoors = K.Floor < Maze.Floors - 1 || Theme.bRoof;
		const FLinearColor Color = LabyrinthThemes::KeyColor(K.Key);
		const FVector2D XY = Maze.CellCenterXY(K.X, K.Y);
		const FVector At(XY.X, XY.Y, FMaze::FloorZ(K.Floor) + 1.25f);
		USceneComponent* const Key = Mover(At, FRotator::ZeroRotator);
		LabyrinthKeyMovers.Add(Key);
		// Bow (a disc with a hole), shaft, two teeth; upright, turning.
		UMaterialInterface* const Gold = Glow(Color * 1.1f);
		Add(Key, CylinderMesh, Gold, bIndoors, { { FVector(0.f, 0.f, 0.42f), FVector(0.44f, 0.44f, 0.09f), FRotator(90.f, 0.f, 0.f) } });
		Add(Key, CylinderMesh, bIndoors ? Shade(MatMetal) : MatMetal.Get(), bIndoors, { { FVector(0.f, 0.f, 0.44f), FVector(0.2f, 0.2f, 0.11f), FRotator(90.f, 0.f, 0.f) } });
		Add(Key, CubeMesh, Gold, bIndoors, { { FVector(0.f, 0.f, -0.12f), FVector(0.09f, 0.11f, 0.72f) }, { FVector(0.f, 0.13f, -0.42f), FVector(0.08f, 0.2f, 0.1f) }, { FVector(0.f, 0.11f, -0.24f), FVector(0.08f, 0.16f, 0.09f) } });
		UPointLightComponent* Lamp = AddLabyrinthLamp(At, bIndoors, 8.f, FMath::Lerp(Color, FLinearColor::White, 0.3f), 650.f); // (paler than the key: a red key was not to be seen before a wall glowing just as red)
		Lamp->AttachToComponent(Key, FAttachmentTransformRules::KeepWorldTransform);
	}
}

LabyrinthLayout::FRun::FEvents ALakeWorld::TickLabyrinth(TArrayView<const FVector> PlayersFeet, float DeltaSeconds)
{
	using namespace LabyrinthLayout;
	LabyrinthClock += DeltaSeconds;
	TArray<FVector, TInlineAllocator<2>> Feet;
	for (const FVector& F : PlayersFeet)
	{
		Feet.Add(ToMetres(F));
	}
	const FRun::FEvents Events = LabyrinthRun.Tick(GetMaze(Terrain.LabyrinthLevel), Feet, DeltaSeconds);
	MoveLabyrinthGates();
	return Events;
}

void ALakeWorld::ShowLabyrinth(uint32 Keys, uint32 OpenGates, float DeltaSeconds)
{
	LabyrinthClock += DeltaSeconds;
	LabyrinthRun.Show(Keys, OpenGates, DeltaSeconds);
	MoveLabyrinthGates();
}

void ALakeWorld::MoveLabyrinthGates()
{
	using namespace LabyrinthLayout;
	const FMaze& Maze = GetMaze(Terrain.LabyrinthLevel);
	for (int32 i = 0; i < LabyrinthGateMovers.Num() && i < Maze.Gates.Num(); ++i)
	{
		const ECollisionEnabled::Type Solid = LabyrinthRun.bOpen[i] ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics;
		if (LabyrinthGateBlocks[i]->GetCollisionEnabled() != Solid)
		{
			LabyrinthGateBlocks[i]->SetCollisionEnabled(Solid);
		}
		// Sinks into the ground.
		const FVector At = Maze.GatePos(Maze.Gates[i]) - FVector(0.f, 0.f, LabyrinthRun.Lowered[i] * 3.7f);
		const FVector World = GetActorLocation() + At * 100.f;
		if (!LabyrinthGateMovers[i]->GetComponentLocation().Equals(World, 0.1f))
		{
			LabyrinthGateMovers[i]->SetWorldLocation(World);
		}
	}
	for (int32 i = 0; i < LabyrinthKeyMovers.Num() && i < Maze.Keys.Num(); ++i)
	{
		const FMazeKey& K = Maze.Keys[i];
		if (LabyrinthRun.HasKey(K.Key))
		{
			if (LabyrinthKeyMovers[i]->IsVisible())
			{
				LabyrinthKeyMovers[i]->SetVisibility(false, true);
			}
			continue;
		}
		const FVector2D XY = Maze.CellCenterXY(K.X, K.Y);
		LabyrinthKeyMovers[i]->SetWorldLocationAndRotation(
			GetActorLocation() + FVector(XY.X, XY.Y, FMaze::FloorZ(K.Floor) + 1.25f + 0.08f * FMath::Sin(LabyrinthClock * 2.2f)) * 100.f, FRotator(0.f, LabyrinthClock * 80.f, 0.f));
	}
}

void ALakeWorld::BuildLabyrinthProps(int32 TorchStoreys)
{
	using namespace LabyrinthLayout;
	const FMaze& Maze = GetMaze(Terrain.LabyrinthLevel);
	const LabyrinthThemes::FTheme& Theme = LabyrinthThemes::Get(Terrain.LabyrinthLevel);
	if (Theme.Props.Num() == 0)
	{
		return;
	}
	const FVector Origin = GetActorLocation();
	FRandomStream Rng(7001 + Terrain.LabyrinthLevel);
	int32 Next = 0;
	for (int32 Idx = 0; Idx < Maze.Cells.Num(); ++Idx)
	{
		const FCell& C = Maze.Cells[Idx];
		const FCellCoord P = Maze.FromIndex(Idx);
		const bool bDeadEnd = C.OpenMask == 1 || C.OpenMask == 2 || C.OpenMask == 4 || C.OpenMask == 8;
		if (C.Role != ECellRole::Normal || !bDeadEnd || Maze.Keys.ContainsByPredicate([&P](const FMazeKey& K) { return K.X == P.X && K.Y == P.Y && K.Floor == P.Floor; }))
		{
			continue;
		}
		// Not at a gate either, and not in every dead end: an empty one looks like a way on until one is in it.
		const bool bGate = Maze.Gates.ContainsByPredicate([&P](const FGate& G)
		{
			return G.Floor == P.Floor && ((G.X == P.X && G.Y == P.Y) || (G.X + DirDX[G.Dir] == P.X && G.Y + DirDY[G.Dir] == P.Y));
		});
		if (bGate || Rng.FRand() < Theme.EmptyDeadEnds)
		{
			continue;
		}
		const int32 Kind = Next++ % Theme.Props.Num();
		const LabyrinthThemes::FProp& Prop = Theme.Props[Kind];
		UStaticMesh* const Mesh = LabyrinthPropMeshes.IsValidIndex(Kind) ? LabyrinthPropMeshes[Kind].Get() : nullptr;
		if (!Mesh)
		{
			continue;
		}
		const bool bIndoors = P.Floor < Maze.Floors - 1 || Theme.bRoof;
		// Trees need the open sky.
		const FBox Box = Mesh->GetBoundingBox();
		const float Scale = Prop.HeightM * 100.f / FMath::Max(1.f, float(Box.GetSize().Z));
		if (bIndoors && (LabyrinthPropLeaves[Kind] || Prop.HeightM > FloorHeightM - SlabThickM - 0.1f))
		{
			continue;
		}
		const FVector2D XY = Maze.CellCenterXY(P.X, P.Y);
		const FVector At = Origin + FVector(XY.X, XY.Y, FMaze::FloorZ(P.Floor)) * 100.f;
		const FRotator Turn(0.f, Rng.FRandRange(0.f, 360.f), 0.f);
		const FVector Middle = Turn.RotateVector(FVector(Box.GetCenter().X, Box.GetCenter().Y, 0.f)) * Scale;
		const FTransform T(Turn, At - FVector(Middle.X, Middle.Y, Box.Min.Z * Scale), FVector(Scale));
		// (Mesh's own materials: all its slots stay.)
		UMaterialInterface* Mat = LabyrinthPropMaterials[Kind];
		if (!Mat && bIndoors && Mesh->GetStaticMaterials().Num() == 1)
		{
			Mat = Mesh->GetMaterial(0);
		}
		if (LabyrinthPropLeaves[Kind])
		{
			// A tree: bark and leaves are two slots, which its mesh leaves to us.
			UInstancedStaticMeshComponent* const Trees = GetBatch(Mesh, Mat, true);
			Trees->SetMaterial(1, LabyrinthPropLeaves[Kind]);
			Trees->AddInstance(T, true);
			continue;
		}
		AddMeshInstance(Mesh, bIndoors ? Shade(Mat) : Mat, T, true);
		if (Prop.bFire)
		{
			const FVector Bowl(XY.X, XY.Y, FMaze::FloorZ(P.Floor) + Prop.HeightM * 0.96f);
			const bool bLamp = LabyrinthThemes::HasLamps(Terrain.LabyrinthLevel);
			AddTorchFire(Bowl, Bowl + FVector(0.f, 0.f, 0.5f), P.Floor < TorchStoreys && !bLamp ? 9.f : 0.f, 74.f, 120.f);
			if (bLamp && P.Floor < TorchStoreys)
			{
				AddLabyrinthTorchLamp(Bowl + FVector(0.f, 0.f, 0.8f), 30.f);
			}
		}
	}
}
