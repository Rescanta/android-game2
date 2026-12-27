#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/LabyrinthRules.h"
#include "Game/LakeSave.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

namespace LabyrinthTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthRulesTest, "AndroidGame2.Labyrinth.Rules", LabyrinthTestsLocal::Flags)
bool FLabyrinthRulesTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthRules;
	TestEqual(TEXT("4x3 level grid = 12 slots"), TotalLevels, 12);
	TestEqual(TEXT("old save 0 normalizes to level 1"), NormalizeReached(0), 1);
	TestTrue(TEXT("level 1 unlocked from the start"), IsUnlocked(1, 1));
	TestTrue(TEXT("level 1 playable"), CanPlay(1, 1));
	TestFalse(TEXT("level 2 locked before beating level 1"), IsUnlocked(2, 1));
	TestFalse(TEXT("level 1 has no enemies for now"), HasEnemies(1));

	int32 Reached = 1, Beaten = 0;
	TArray<double> BestTimes;
	TestTrue(TEXT("first escape sets a best time"), RecordEscape(Reached, Beaten, BestTimes, 1, 245.5));
	TestEqual(TEXT("highest beaten is now 1"), Beaten, 1);
	TestEqual(TEXT("highest reached advances to 2"), Reached, 2);
	TestNearlyEqual(TEXT("best time recorded"), float(BestTimeFor(BestTimes, 1)), 245.5f, 0.01f);
	TestTrue(TEXT("level 1 remains replayable"), CanPlay(1, Reached));
	TestTrue(TEXT("level 2 is now unlocked as reached"), IsUnlocked(2, Reached));

	TestFalse(TEXT("slower escape is not a new best"), RecordEscape(Reached, Beaten, BestTimes, 1, 310.0));
	TestNearlyEqual(TEXT("best time kept"), float(BestTimeFor(BestTimes, 1)), 245.5f, 0.01f);
	TestTrue(TEXT("faster escape sets a new best"), RecordEscape(Reached, Beaten, BestTimes, 1, 198.25));
	TestNearlyEqual(TEXT("best time updated"), float(BestTimeFor(BestTimes, 1)), 198.25f, 0.01f);

	// Independent per-level finish-time records (e.g. Level 2 record does not overwrite Level 1 record).
	TestTrue(TEXT("level 2 records its own finish time"), RecordEscape(Reached, Beaten, BestTimes, 2, 412.75));
	TestEqual(TEXT("highest reached advances to 3"), Reached, 3);
	TestNearlyEqual(TEXT("level 1 record untouched"), float(BestTimeFor(BestTimes, 1)), 198.25f, 0.01f);
	TestNearlyEqual(TEXT("level 2 record stored"), float(BestTimeFor(BestTimes, 2)), 412.75f, 0.01f);
	TestEqual(TEXT("unbeaten level 3 has 0 record"), BestTimeFor(BestTimes, 3), 0.0);

	// Save object defaults support Labyrinth progress cleanly.
	ULakeSaveGame* Save = NewObject<ULakeSaveGame>();
	TestEqual(TEXT("save defaults to reaching level 1"), Save->LabyrinthHighestReached, 1);
	TestEqual(TEXT("save defaults to 0 beaten"), Save->LabyrinthHighestBeaten, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthMazeGraphTest, "AndroidGame2.Labyrinth.MazeGraph", LabyrinthTestsLocal::Flags)
bool FLabyrinthMazeGraphTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	const FMaze M = FMaze::Generate(1);
	const FMaze M2 = FMaze::Generate(1);
	TestTrue(TEXT("deterministic start cell"), M.StartCell == M2.StartCell);
	TestTrue(TEXT("deterministic exit cell"), M.ExitCell == M2.ExitCell);
	TestEqual(TEXT("deterministic stair count"), M.Stairs.Num(), M2.Stairs.Num());
	TestEqual(TEXT("deterministic drop count"), M.Drops.Num(), M2.Drops.Num());

	const FMetrics Stats = M.Analyze();
	AddInfo(FString::Printf(
		TEXT("Labyrinth L1 metrics: shortest=%d steps, floorChanges=%d, dropsInPath=%d, reachable=%d, loops=%d, stairs=%d, fwdDrops=%d, trapDrops=%d, LH=%d, RH=%d"),
		Stats.ShortestPathSteps, Stats.ShortestPathFloorChanges, Stats.ShortestPathDrops, Stats.ReachableCells,
		Stats.BraidedLoops, Stats.StaircaseCount, Stats.ForwardDropCount, Stats.TrapDropCount,
		Stats.bLeftHandEscapes ? 1 : 0, Stats.bRightHandEscapes ? 1 : 0));

	TestTrue(TEXT("labyrinth is solvable"), Stats.bSolvable);
	TestTrue(TEXT("zero softlocks: every reachable cell (including trap drop landings) can escape"), Stats.bZeroSoftlocks);
	TestTrue(TEXT("brutally long shortest path (>= 80 cells)"), Stats.ShortestPathSteps >= 80);
	TestTrue(TEXT("shortest path weaves across multiple floors (>= 4 vertical transitions)"), Stats.ShortestPathFloorChanges >= 4);
	TestTrue(TEXT("shortest path requires mandatory one-way drop shafts (>= 2)"), Stats.ShortestPathDrops >= 2);
	TestTrue(TEXT("at least 3 forward zone-to-zone drops"), Stats.ForwardDropCount >= 3);
	TestTrue(TEXT("deceptive regression trap drops present (>= 3)"), Stats.TrapDropCount >= 3);
	TestTrue(TEXT("bidirectional staircases span all zones (>= 6)"), Stats.StaircaseCount >= 6);
	TestTrue(TEXT("heavily braided loops (>= 20 cycles)"), Stats.BraidedLoops >= 20);
	TestFalse(TEXT("left-hand wall-following rule fails"), Stats.bLeftHandEscapes);
	TestFalse(TEXT("right-hand wall-following rule fails"), Stats.bRightHandEscapes);

	// Shortest path must visit all 3 floors and all 4 zones.
	const TArray<FCellCoord> Path = M.FindShortestPath();
	TSet<int32> FloorsVisited;
	TSet<uint8> ZonesVisited;
	for (const FCellCoord& P : Path)
	{
		FloorsVisited.Add(P.Floor);
		ZonesVisited.Add(M.At(P.X, P.Y, P.Floor).Zone);
	}
	TestEqual(TEXT("all 3 storeys traversed on optimal path"), FloorsVisited.Num(), NumFloors);
	TestEqual(TEXT("all 4 wall-sealed zones traversed on optimal path"), ZonesVisited.Num(), NumZones);

	// Every DropTop cell must be a dead-end alcove (exact 1 horizontal opening) dropping down at least 1 storey.
	for (const FDropShaft& D : M.Drops)
	{
		const FCell& Top = M.At(D.X, D.Y, D.TopFloor);
		int32 OpenCount = 0;
		for (int32 Dir = 0; Dir < 4; ++Dir) { OpenCount += Top.IsOpen(Dir) ? 1 : 0; }
		TestEqual(TEXT("drop shaft top has exactly 1 open entry wall"), OpenCount, 1);
		TestTrue(TEXT("drop goes strictly downward"), D.BottomFloor < D.TopFloor);
	}

	// Physical cheat-proofing: drop height & top wall height exceed max player high-jump (2.26 m).
	TestTrue(TEXT("drop height (4.8 m) cannot be jumped back up"), FloorHeightM > 3.5f);
	TestTrue(TEXT("top floor wall height (5.6 m) cannot be jumped or peeked over"), TopWallHeightM > 4.5f);
	TestFalse(TEXT("start is not at exit"), M.IsAtExit(M.PlayerSpawnMetres()));
	TestTrue(TEXT("exit center triggers escape"), M.IsAtExit(M.ExitPositionMetres()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthWorldWalkthroughTest, "AndroidGame2.Labyrinth.WorldCollisionAndWalkthrough", LabyrinthTestsLocal::Flags)
bool FLabyrinthWorldWalkthroughTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LabyrinthTestWorld"));
	FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
	Ctx.SetCurrentWorld(World);
	FURL URL;
	URL.AddOption(TEXT("Labyrinth"));
	URL.AddOption(TEXT("LabyrinthLevel=1"));
	World->InitializeActorsForPlay(URL);

	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("labyrinth world spawned"), Lake))
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}

	TestTrue(TEXT("world built in Labyrinth mode"), Lake->IsLabyrinth());
	TestEqual(TEXT("labyrinth level 1"), Lake->GetLabyrinthLevel(), 1);
	TestFalse(TEXT("no water in labyrinth"), Lake->IsOverWater(FVector2D::ZeroVector));
	TestFalse(TEXT("no pier in labyrinth"), Lake->IsOnPier(FVector2D::ZeroVector));
	TestFalse(TEXT("no house roof in labyrinth"), Lake->IsOnHouseRoof(FVector::ZeroVector));

	// Check mobile-friendly instance budget.
	int32 TotalInstances = 0;
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Lake->GetComponents<UInstancedStaticMeshComponent>(ISMs);
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		TotalInstances += ISM->GetInstanceCount();
	}
	AddInfo(FString::Printf(TEXT("Labyrinth L1 geometry: %d ISM batches, %d total instances"), ISMs.Num(), TotalInstances));
	TestTrue(TEXT("geometry built (> 200 instances)"), TotalInstances > 200);
	TestTrue(TEXT("mobile-friendly instance budget (< 4000)"), TotalInstances < 4000);

	const FMaze& M = GetMaze(1);
	const FVector O = Lake->GetActorLocation();
	auto ToWorld = [&](float X, float Y, float Z) { return O + FVector(X, Y, Z) * 100.f; };

	// Spawn must sit cleanly above solid Floor 1 stone slab.
	const FTransform SpawnT = Lake->GetPlayerSpawnTransform();
	{
		FHitResult FloorHit;
		const FVector SpawnLoc = SpawnT.GetLocation();
		const bool bHasFloor = World->LineTraceSingleByChannel(FloorHit, SpawnLoc, SpawnLoc - FVector(0, 0, 220.f), ECC_Visibility);
		TestTrue(TEXT("solid floor directly under player spawn"), bHasFloor);
		if (bHasFloor)
		{
			const float FloorM = (FloorHit.ImpactPoint.Z - O.Z) / 100.f;
			TestNearlyEqual(TEXT("spawn floor matches start storey Z"), FloorM, FMaze::FloorZ(M.StartCell.Floor), 0.15f);
		}
	}

	// Real AFPSCharacter capsule sweep across the ENTIRE optimal escape path (all corridors, staircases & drop shafts!).
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(34.f, 90.f);
	const TArray<FCellCoord> Path = M.FindShortestPath();
	TestTrue(TEXT("non-empty solution path"), Path.Num() > 50);

	int32 BlockedCorridorSteps = 0;
	int32 BlockedStairFlights = 0;
	int32 SteepStairRisers = 0;
	int32 BlockedDropShafts = 0;
	int32 MissingFloors = 0;

	// Helper: probe real physics floor Z + full capsule headroom at (X, Y) near ExpectedZ.
	auto ProbeWalkable = [&](float X, float Y, float ExpectedZ, float& OutFloorM) -> bool
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, ToWorld(X, Y, ExpectedZ + 1.8f), ToWorld(X, Y, ExpectedZ - 1.2f), ECC_Visibility))
		{
			return false;
		}
		OutFloorM = (Hit.ImpactPoint.Z - O.Z) / 100.f;
		// Verify full player capsule (radius 34 cm, height 180 cm) fits above the floor/31-deg ramp surface with zero obstruction.
		return !World->OverlapAnyTestByChannel(ToWorld(X, Y, OutFloorM + 0.99f), FQuat::Identity, ECC_Pawn, Capsule);
	};

	for (int32 i = 0; i < Path.Num(); ++i)
	{
		const FCellCoord& P = Path[i];
		const FCell& C = M.At(P.X, P.Y, P.Floor);
		const FVector2D XY = FMaze::CellCenterXY(P.X, P.Y);
		const float FZ = FMaze::FloorZ(P.Floor);

		// Verify solid walkable floor under normal / landing / start / exit cells.
		if (C.Role != ECellRole::DropTop && C.Role != ECellRole::StairLowerA && C.Role != ECellRole::StairUpperB)
		{
			float DummyZ = 0.f;
			if (!ProbeWalkable(XY.X, XY.Y, FZ, DummyZ))
			{
				++MissingFloors;
			}
		}

		if (i + 1 >= Path.Num())
		{
			break;
		}
		const FCellCoord& Next = Path[i + 1];
		const FCell& NC = M.At(Next.X, Next.Y, Next.Floor);
		const FVector2D NXY = FMaze::CellCenterXY(Next.X, Next.Y);
		const float NFZ = FMaze::FloorZ(Next.Floor);

		if (P.Floor == Next.Floor)
		{
			// Horizontal move: if either end is a staircase cell, walk up/down the steps via ProbeWalkable every 0.25 m;
			// otherwise sweep the capsule straight across the flat corridor!
			if (C.Role == ECellRole::StairLowerA || C.Role == ECellRole::StairUpperB
				|| NC.Role == ECellRole::StairLowerA || NC.Role == ECellRole::StairUpperB)
			{
				const int32 Sub = 20;
				float PrevFloor = 0.f;
				bool bPrevValid = false;
				for (int32 s = 0; s <= Sub; ++s)
				{
					const float Alpha = float(s) / float(Sub);
					const float SX = FMath::Lerp(XY.X, NXY.X, Alpha);
					const float SY = FMath::Lerp(XY.Y, NXY.Y, Alpha);
					const float ExpZ = M.FloorBelow(SX, SY, FZ + 1.2f);
					float HitFloor = 0.f;
					if (!ProbeWalkable(SX, SY, ExpZ, HitFloor))
					{
						++BlockedStairFlights;
						break;
					}
					if (bPrevValid && FMath::Abs(HitFloor - PrevFloor) > 0.36f) // < 0.45 m AFPSCharacter::MaxStepHeight
					{
						++SteepStairRisers;
					}
					PrevFloor = HitFloor;
					bPrevValid = true;
				}
			}
			else
			{
				FHitResult Hit;
				if (World->SweepSingleByChannel(Hit, ToWorld(XY.X, XY.Y, FZ + 1.05f), ToWorld(NXY.X, NXY.Y, FZ + 1.05f), FQuat::Identity, ECC_Pawn, Capsule))
				{
					++BlockedCorridorSteps;
				}
			}
		}
		else if (C.Role == ECellRole::DropTop)
		{
			// Vertical plunge down the drop shaft from TopFloor to BottomFloor!
			FHitResult Hit;
			if (World->SweepSingleByChannel(Hit, ToWorld(XY.X, XY.Y, FZ + 1.05f), ToWorld(XY.X, XY.Y, NFZ + 1.05f), FQuat::Identity, ECC_Pawn, Capsule))
			{
				++BlockedDropShafts;
			}
		}
		else
		{
			// Full staircase climb/descent between StairLowerA (center s=2.5m) and StairUpperB (center s=7.5m):
			// verify every 0.25 m step has solid footing, <= 0.35 m riser (< 0.45 m MaxStepHeight), and full 1.8 m headroom!
			const int32 Sub = 20;
			float PrevFloor = 0.f;
			bool bPrevValid = false;
			for (int32 s = 0; s <= Sub; ++s)
			{
				const float Alpha = float(s) / float(Sub);
				const float SX = FMath::Lerp(XY.X, NXY.X, Alpha);
				const float SY = FMath::Lerp(XY.Y, NXY.Y, Alpha);
				const float ExpZ = M.FloorBelow(SX, SY, FMath::Max(FZ, NFZ) + 0.5f);
				float HitFloor = 0.f;
				if (!ProbeWalkable(SX, SY, ExpZ, HitFloor))
				{
					++BlockedStairFlights;
					break;
				}
				if (bPrevValid && FMath::Abs(HitFloor - PrevFloor) > 0.36f)
				{
					++SteepStairRisers;
				}
				PrevFloor = HitFloor;
				bPrevValid = true;
			}
		}
	}

	TestEqual(TEXT("all solution path cells have solid floor collision"), MissingFloors, 0);
	TestEqual(TEXT("all horizontal corridor steps clear for player capsule"), BlockedCorridorSteps, 0);
	TestEqual(TEXT("all staircase flights walkable with full player capsule headroom"), BlockedStairFlights, 0);
	TestEqual(TEXT("all stair risers within player MaxStepHeight (<= 36 cm)"), SteepStairRisers, 0);
	TestEqual(TEXT("all drop shafts clear for vertical fall"), BlockedDropShafts, 0);

	// Verify solid stone walls actually block player capsule sweeps across closed walls on all 3 floors.
	int32 WallsChecked = 0;
	int32 WallsBlocked = 0;
	for (int32 F = 0; F < NumFloors; ++F)
	{
		const float FZ = FMaze::FloorZ(F);
		for (int32 Y = 1; Y < GridY - 1 && WallsChecked < 30; Y += 3)
		{
			for (int32 X = 1; X < GridX - 2 && WallsChecked < 30; X += 3)
			{
				if (M.HasWallX(F, X + 1, Y))
				{
					const FVector2D A = FMaze::CellCenterXY(X, Y);
					const FVector2D B = FMaze::CellCenterXY(X + 1, Y);
					FHitResult Hit;
					++WallsChecked;
					if (World->SweepSingleByChannel(Hit, ToWorld(A.X, A.Y, FZ + 1.1f), ToWorld(B.X, B.Y, FZ + 1.1f), FQuat::Identity, ECC_Pawn, Capsule))
					{
						++WallsBlocked;
					}
				}
			}
		}
	}
	TestTrue(TEXT("sampled closed walls (> 15)"), WallsChecked > 15);
	TestEqual(TEXT("every closed stone wall blocks player capsule"), WallsBlocked, WallsChecked);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
