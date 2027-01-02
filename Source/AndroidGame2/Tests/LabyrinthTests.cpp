#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "Game/LabyrinthRules.h"
#include "Game/LakeSave.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UI/FPSHUD.h"
#include "World/LabyrinthLayout.h"
#include "World/LabyrinthThemes.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace LabyrinthTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Maze 1 in the text format of SourceArt/Mazes/README.md, so that tools/art/mazes.py --rank can measure it like the others. */
	FString MazeText(const LabyrinthLayout::FMaze& M)
	{
		using namespace LabyrinthLayout;
		auto Solid = [](const FCell& C)
		{
			return C.Role == ECellRole::Void || C.Role == ECellRole::StairLowerB || C.Role == ECellRole::StairUpperA || C.Role == ECellRole::DropPassThrough;
		};
		FString Out;
		for (int32 F = 0; F < M.Floors; ++F)
		{
			TArray<FString> Rows;
			Rows.Init(FString::ChrN(2 * M.SizeX + 1, TEXT('#')), 2 * M.SizeY + 1);
			for (int32 Y = 0; Y < M.SizeY; ++Y)
			{
				for (int32 X = 0; X < M.SizeX; ++X)
				{
					const FCell& C = M.At(X, Y, F);
					TCHAR& Sign = Rows[2 * Y + 1][2 * X + 1];
					if (Solid(C))
					{
						Sign = C.Role == ECellRole::DropPassThrough ? TEXT('o') : TEXT('#');
						continue;
					}
					Sign = C.Role == ECellRole::Start ? TEXT('S') : C.Role == ECellRole::Exit ? TEXT('E') : C.Role == ECellRole::DropTop ? TEXT('O')
						: C.Role == ECellRole::StairLowerA ? TEXT('U') : C.Role == ECellRole::StairUpperB ? TEXT('D') : TEXT('.');
					for (int32 D = 0; D < 4; ++D)
					{
						const int32 NX = X + DirDX[D], NY = Y + DirDY[D];
						if (C.IsOpen(D) && M.InBounds(NX, NY, F) && !Solid(M.At(NX, NY, F)))
						{
							Rows[2 * Y + 1 + DirDY[D]][2 * X + 1 + DirDX[D]] = TEXT('.');
						}
					}
				}
			}
			Out += (F > 0 ? TEXT("\n") : TEXT("")) + FString::Join(Rows, TEXT("\n")) + TEXT("\n");
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthRulesTest, "AndroidGame2.Labyrinth.Rules", LabyrinthTestsLocal::Flags)
bool FLabyrinthRulesTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthRules;
	TestTrue(TEXT("48 levels, all on some page"), TotalLevels == 48 && NumPages * PageSize >= TotalLevels && (NumPages - 1) * PageSize < TotalLevels);
	TestTrue(TEXT("pages"), PageOf(1) == 0 && PageOf(15) == 0 && PageOf(16) == 1 && PageOf(38) == 2 && PageOf(48) == 3);
	{
		TArray<double> Best;
		TestEqual(TEXT("new player: first page"), PageToShow(0, 1, {}, Best), 0);
		Best.Init(100.0, 15);
		TestEqual(TEXT("15 beaten: the page of level 16"), PageToShow(0, 16, {}, Best), 1);
		TestEqual(TEXT("playing level 33: its page"), PageToShow(33, 16, {}, Best), 2);
		Best.Init(100.0, TotalLevels);
		TestEqual(TEXT("all beaten: the first page"), PageToShow(0, TotalLevels, {}, Best), 0);
	}
	TestEqual(TEXT("old save 0 normalizes to level 1"), NormalizeReached(0), 1);
	for (const int32 Then : { 12, 13 })
	{
		TestEqual(TEXT("a save from when this level was the last, all beaten: the next one is open"), ReachedAfterUpdate(Then, Then, 0), Then + 1);
		TestEqual(TEXT("... all opened by the code: still all open"), ReachedAfterUpdate(Then, 3, 0), TotalLevels);
		TestEqual(TEXT("... the last only reached: beat it first"), ReachedAfterUpdate(Then, Then - 1, 0), Then);
	}
	TestEqual(TEXT("... in the middle: as it was"), ReachedAfterUpdate(5, 4, 0), 5);
	TestEqual(TEXT("a save of today, level 13 reached by jumping ahead: nothing opens by itself"), ReachedAfterUpdate(13, 3, TotalLevels), 13);
	TestEqual(TEXT("a save of today, all beaten"), ReachedAfterUpdate(TotalLevels, TotalLevels, TotalLevels), TotalLevels);
	TestTrue(TEXT("level 1 unlocked from the start"), IsUnlocked(1, 1));
	TestTrue(TEXT("level 1 playable"), CanPlay(1, 1));
	TestFalse(TEXT("level 2 locked before beating level 1"), IsUnlocked(2, 1));
	TestEqual(TEXT("every slot has its maze"), LabyrinthLayout::NumLevels(), TotalLevels);
	TestEqual(TEXT("... and is built"), ImplementedLevels, TotalLevels);
	TSet<FString> Titles;
	for (int32 Level = 1; Level <= TotalLevels; ++Level)
	{
		Titles.Add(LevelTitle(Level));
	}
	TestEqual(TEXT("every level has a name of its own"), Titles.Num(), TotalLevels);
	TestEqual(TEXT("maze 4's name"), LevelTitle(LevelOf(4)), FString(TEXT("THE LONG WAY")));

	// Easiest first: every maze once. Records and open levels from before go with their maze.
	{
		TSet<int32> Mazes;
		for (int32 Level = 1; Level <= TotalLevels; ++Level)
		{
			Mazes.Add(MazeOf(Level));
			TestEqual(TEXT("there and back"), LevelOf(MazeOf(Level)), Level);
		}
		for (int32 Level = 2; Level <= TotalLevels; ++Level)
		{
			TestTrue(TEXT("each scores more than the one before"), LevelScores[Level - 1] > LevelScores[Level - 2]);
		}
		TestEqual(TEXT("nothing beaten: no score"), TotalScore({}), 0);
		TestEqual(TEXT("levels 1 and 3 beaten"), TotalScore({ 50.0, 0.0, 70.0 }), LevelScores[0] + LevelScores[2]);
		TArray<double> AllTimes;
		AllTimes.Init(10.0, TotalLevels);
		TestEqual(TEXT("all beaten"), TotalScore(AllTimes), MaxScore());
		TestTrue(TEXT("every maze once"), Mazes.Num() == TotalLevels && !Mazes.Contains(0) && !Mazes.Contains(TotalLevels + 1));
		TestTrue(TEXT("the garden first, the one nobody finds out of last"), MazeOf(1) == 2 && MazeOf(TotalLevels) == 13);

		int32 WasReached = 1, WasBeaten = 0;
		TArray<double> Times;
		TArray<int32> Open;
		SortProgress(WasReached, WasBeaten, Times, Open);
		TestTrue(TEXT("nothing played: level 1 open"), WasReached == 1 && WasBeaten == 0 && Open.Num() == 0 && NumBeaten(Times) == 0);

		WasReached = 5, WasBeaten = 20; // mazes 1-5 open, 1-4 beaten; 20 beaten as the day's locked one, so 21 is open too
		Times.SetNumZeroed(20);
		for (const int32 Maze : { 1, 2, 3, 4, 20 })
		{
			Times[Maze - 1] = 100.0 + Maze;
		}
		Open = { 20, 21 };
		SortProgress(WasReached, WasBeaten, Times, Open);
		for (const int32 Maze : { 1, 2, 3, 4, 5, 20, 21 })
		{
			TestTrue(TEXT("still open"), IsUnlocked(LevelOf(Maze), WasReached, Open));
			TestEqual(TEXT("its own record"), BestTimeFor(Times, LevelOf(Maze)), Maze == 5 || Maze == 21 ? 0.0 : 100.0 + Maze);
		}
		TestEqual(TEXT("5 beaten"), NumBeaten(Times), 5);
		TestTrue(TEXT("after a beaten one the next is open"), IsUnlocked(LevelOf(1) + 1, WasReached, Open));
		TestFalse(TEXT("the last one isn't"), IsUnlocked(TotalLevels, WasReached, Open));

		WasReached = TotalLevels;
		SortProgress(WasReached, WasBeaten, Times, Open);
		TestTrue(TEXT("all open: all still open"), AreAllUnlocked(WasReached, Open));

		// A save from when there were 38 sorted levels: the order then, and everything stays with its maze.
		{
			const int32 Then38[] = { 2, 3, 24, 25, 26, 27, 19, 28, 20, 31, 30, 33, 29, 32, 23, 21, 22, 38, 4, 5, 7, 6, 37, 9, 34, 11, 35, 8, 10, 36, 15, 12, 1, 14, 16, 17, 18, 13 };
			for (int32 Level = 1; Level <= 38; ++Level)
			{
				TestEqual(TEXT("the maze it was then"), MazeThen(Level, 38), Then38[Level - 1]);
			}
			TestEqual(TEXT("no more then"), MazeThen(39, 38), 0);
			ULakeSaveGame* Sorted = NewObject<ULakeSaveGame>();
			Sorted->bLabyrinthSorted = true;
			Sorted->LabyrinthLevelsThen = 38;
			Sorted->LabyrinthHighestReached = 30; // 1-29 beaten, 33 as the day's locked one
			Sorted->LabyrinthHighestBeaten = 33;
			Sorted->LabyrinthOpened = { 33, 34 };
			Sorted->LabyrinthBestTimes.SetNumZeroed(33);
			for (int32 Level = 1; Level <= 33; ++Level)
			{
				Sorted->LabyrinthBestTimes[Level - 1] = Level <= 29 || Level == 33 ? 100.0 + Level : 0.0;
			}
			for (int32 Twice = 0; Twice < 2; ++Twice)
			{
				Sorted->SortLabyrinth();
				TestEqual(TEXT("30 beaten, as before"), NumBeaten(Sorted->LabyrinthBestTimes), 30);
				TestEqual(TEXT("converted"), Sorted->LabyrinthLevelsThen, TotalLevels);
				for (int32 Level = 1; Level <= 38; ++Level)
				{
					const int32 Now = LevelOf(Then38[Level - 1]);
					TestEqual(TEXT("its own record"), BestTimeFor(Sorted->LabyrinthBestTimes, Now), Level <= 29 || Level == 33 ? 100.0 + Level : 0.0);
					if (Level <= 30 || Level == 33 || Level == 34)
					{
						TestTrue(TEXT("still open"), IsUnlocked(Now, Sorted->LabyrinthHighestReached, Sorted->LabyrinthOpened));
					}
				}
				TestFalse(TEXT("the last one still locked"), IsUnlocked(TotalLevels, Sorted->LabyrinthHighestReached, Sorted->LabyrinthOpened));
			}
			ULakeSaveGame* Everything = NewObject<ULakeSaveGame>();
			Everything->bLabyrinthSorted = true;
			Everything->LabyrinthLevelsThen = 38;
			Everything->LabyrinthHighestReached = 38;
			Everything->SortLabyrinth();
			TestTrue(TEXT("all 38 were open: the new ones too"), AreAllUnlocked(Everything->LabyrinthHighestReached, Everything->LabyrinthOpened));
		}

		// Once only.
		ULakeSaveGame* Old = NewObject<ULakeSaveGame>();
		Old->LabyrinthHighestReached = 2;
		Old->LabyrinthHighestBeaten = 1;
		Old->LabyrinthBestTimes = { 77.0 };
		Old->LabyrinthLevelsThen = TotalLevels;
		Old->SortLabyrinth();
		Old->SortLabyrinth();
		TestEqual(TEXT("an old save's record of maze 1"), BestTimeFor(Old->LabyrinthBestTimes, LevelOf(1)), 77.0);
		TestEqual(TEXT("... and only that"), NumBeaten(Old->LabyrinthBestTimes), 1);
	}

	int32 Reached = 1, Beaten = 0;
	TArray<double> BestTimes;
	TArray<int32> Opened;
	TestTrue(TEXT("first escape sets a best time"), RecordEscape(Reached, Beaten, BestTimes, Opened, 1, 245.5));
	TestEqual(TEXT("highest beaten is now 1"), Beaten, 1);
	TestEqual(TEXT("highest reached advances to 2"), Reached, 2);
	TestNearlyEqual(TEXT("best time recorded"), float(BestTimeFor(BestTimes, 1)), 245.5f, 0.01f);
	TestTrue(TEXT("level 1 remains replayable"), CanPlay(1, Reached));
	TestTrue(TEXT("level 2 is now unlocked as reached"), IsUnlocked(2, Reached));

	TestFalse(TEXT("slower escape is not a new best"), RecordEscape(Reached, Beaten, BestTimes, Opened, 1, 310.0));
	TestNearlyEqual(TEXT("best time kept"), float(BestTimeFor(BestTimes, 1)), 245.5f, 0.01f);
	TestTrue(TEXT("faster escape sets a new best"), RecordEscape(Reached, Beaten, BestTimes, Opened, 1, 198.25));
	TestNearlyEqual(TEXT("best time updated"), float(BestTimeFor(BestTimes, 1)), 198.25f, 0.01f);

	// Independent per-level finish-time records (e.g. Level 2 record does not overwrite Level 1 record).
	TestTrue(TEXT("level 2 records its own finish time"), RecordEscape(Reached, Beaten, BestTimes, Opened, 2, 412.75));
	TestEqual(TEXT("highest reached advances to 3"), Reached, 3);
	TestNearlyEqual(TEXT("level 1 record untouched"), float(BestTimeFor(BestTimes, 1)), 198.25f, 0.01f);
	TestNearlyEqual(TEXT("level 2 record stored"), float(BestTimeFor(BestTimes, 2)), 412.75f, 0.01f);
	TestEqual(TEXT("unbeaten level 3 has 0 record"), BestTimeFor(BestTimes, 3), 0.0);

	// Save object defaults support Labyrinth progress cleanly.
	ULakeSaveGame* Save = NewObject<ULakeSaveGame>();
	TestEqual(TEXT("save defaults to reaching level 1"), Save->LabyrinthHighestReached, 1);
	TestEqual(TEXT("save defaults to 0 beaten"), Save->LabyrinthHighestBeaten, 0);
	TestEqual(TEXT("levels played up to need no list"), Opened.Num(), 0);
	return true;
}

// Once a day a locked level may be played; beaten in that play, it and the next one are unlocked (user's wish).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthLockedADayTest, "AndroidGame2.Labyrinth.LockedLevelOnceADay", LabyrinthTestsLocal::Flags)
bool FLabyrinthLockedADayTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthRules;
	const int32 Today = DayNumber(FDateTime(2026, 12, 27, 0, 0, 0));
	TestTrue(TEXT("never played one: allowed"), CanPlayLocked(ULakeSaveGame::StaticClass()->GetDefaultObject<ULakeSaveGame>()->LabyrinthLockedPlayDay, Today));
	TestFalse(TEXT("not twice a day, up to midnight"), CanPlayLocked(Today, DayNumber(FDateTime(2026, 12, 27, 23, 59, 59))));
	TestTrue(TEXT("again after midnight"), CanPlayLocked(Today, DayNumber(FDateTime(2026, 12, 28, 0, 0, 1))));
	TestTrue(TEXT("and in the new year"), CanPlayLocked(DayNumber(FDateTime(2026, 12, 31, 12)), DayNumber(FDateTime(2027, 1, 1, 1))));
	TestEqual(TEXT("the user's words"), FString(LockedPlayedToday), FString(TEXT("You can only play locked levels once a day.")));

	int32 Reached = 2, Beaten = 1;
	TArray<double> Best = { 100.0 };
	TArray<int32> Opened;
	TestFalse(TEXT("level 8 is locked"), CanPlay(8, Reached, Opened));
	TestTrue(TEXT("beaten: a record of its own"), RecordEscape(Reached, Beaten, Best, Opened, 8, 300.0));
	TestTrue(TEXT("it is open now"), CanPlay(8, Reached, Opened));
	TestTrue(TEXT("and the next one"), CanPlay(9, Reached, Opened));
	TestFalse(TEXT("not the one after"), CanPlay(10, Reached, Opened));
	TestFalse(TEXT("nor those it jumped over"), CanPlay(3, Reached, Opened) || CanPlay(7, Reached, Opened));
	TestEqual(TEXT("played up to level 2 as before"), Reached, 2);
	TestEqual(TEXT("two levels beaten"), NumBeaten(Best), 2);
	RecordEscape(Reached, Beaten, Best, Opened, 9, 200.0);
	TestTrue(TEXT("level 9 beaten opens level 10"), CanPlay(10, Reached, Opened));
	RecordEscape(Reached, Beaten, Best, Opened, 2, 50.0);
	TestTrue(TEXT("the normal way goes on"), CanPlay(3, Reached, Opened) && !CanPlay(4, Reached, Opened));
	RecordEscape(Reached, Beaten, Best, Opened, TotalLevels, 500.0);
	TestTrue(TEXT("the last level opens only itself"), CanPlay(TotalLevels, Reached, Opened) && !CanPlay(TotalLevels - 1, Reached, Opened) && !Opened.Contains(TotalLevels + 1));

	// The secret code after 7 refused taps in a row: everything open, no records.
	FSecretTapCounter Taps;
	for (int32 i = 1; i < SecretTaps; ++i)
	{
		TestFalse(TEXT("not yet"), Taps.Tap());
	}
	TestTrue(TEXT("the 7th tap asks for the code"), SecretTaps == 7 && Taps.Tap());
	TestFalse(TEXT("then it starts over"), Taps.Tap());
	TestTrue(TEXT("the code"), IsUnlockAllCode(TEXT("unlockAllLabyrinthLevels")) && IsUnlockAllCode(TEXT("unlockalllabyrinthlevels")));
	TestFalse(TEXT("other codes"), IsUnlockAllCode(TEXT("")) || IsUnlockAllCode(TEXT("unlockAllLabyrinthLevel")) || IsUnlockAllCode(TEXT("skipLevel3")));
	TestTrue(TEXT("it can be typed whole"), FCString::Strlen(UnlockAllCode) <= AFPSHUD::MaxTyped);
	TestFalse(TEXT("some are still locked"), AreAllUnlocked(Reached, Opened));
	TestTrue(TEXT("all open"), AreAllUnlocked(TotalLevels, {}));
	{
		int32 AllReached = TotalLevels, AllBeaten = 0;
		TArray<double> AllBest;
		TArray<int32> AllOpened;
		RecordEscape(AllReached, AllBeaten, AllBest, AllOpened, 5, 90.0);
		TestTrue(TEXT("they stay open after a level is beaten, and only that one has a record"), AreAllUnlocked(AllReached, AllOpened) && NumBeaten(AllBest) == 1);
	}

	// All of it is in the save file.
	ULakeSaveGame* Save = NewObject<ULakeSaveGame>();
	Save->LabyrinthOpened = Opened;
	Save->LabyrinthLockedPlayDay = Today;
	TArray<uint8> Bytes;
	TestTrue(TEXT("saved"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
	const ULakeSaveGame* Loaded = Cast<ULakeSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (TestNotNull(TEXT("loaded"), Loaded))
	{
		TestTrue(TEXT("the opened levels"), Loaded->LabyrinthOpened == Opened);
		TestEqual(TEXT("the day"), Loaded->LabyrinthLockedPlayDay, Today);
	}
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

	// SourceArt/Mazes has it as text too (-writemaze1 writes it), for tools/art/mazes.py --rank.
	{
		const FString File = FPaths::ProjectDir() / TEXT("SourceArt/Mazes/maze_1_three_tier.txt"), Text = LabyrinthTestsLocal::MazeText(M);
		if (FParse::Param(FCommandLine::Get(), TEXT("writemaze1")))
		{
			FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		FString Known;
		TestTrue(TEXT("the text of maze 1 is there"), FFileHelper::LoadFileToString(Known, *File));
		TestTrue(TEXT("... and is this maze"), Known == Text);
	}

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

// Mazes 2-48: the sketches in SourceArt/Mazes. This code must read them like tools/art/mazes.py does: the same shortest way out,
// nobody can get stuck, and a hand on the wall never leads out of the hard ones.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthSketchesTest, "AndroidGame2.Labyrinth.Sketches", LabyrinthTestsLocal::Flags)
bool FLabyrinthSketchesTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	const FMaze* const First = &GetMaze(1);
	for (int32 Level = 2; Level <= NumLevels(); ++Level)
	{
		const FMaze& M = GetMaze(Level);
		const FString Name = FString::Printf(TEXT("level %d (%s): "), Level, *SketchTitle(Level));
		const FMetrics Stats = M.Analyze();
		AddInfo(FString::Printf(TEXT("%s%d x %d x %d, way out %d, reachable %d, loops %d, stairs %d, gates %d, keys %d"), *Name, M.SizeX, M.SizeY, M.Floors,
			Stats.ShortestPathSteps, Stats.ReachableCells, Stats.BraidedLoops, Stats.StaircaseCount, M.Gates.Num(), M.Keys.Num()));
		TestTrue(Name + TEXT("can be solved"), Stats.bSolvable);
		TestTrue(Name + TEXT("nobody can get stuck"), Stats.bZeroSoftlocks);
		TestEqual(Name + TEXT("the way out the sketch promises"), Stats.ShortestPathSteps, M.SketchSteps);
		int32 Walkable = 0;
		for (const FCell& C : M.Cells)
		{
			Walkable += C.Role != ECellRole::Void && C.Role != ECellRole::StairLowerB && C.Role != ECellRole::StairUpperA && C.Role != ECellRole::DropPassThrough;
		}
		TestEqual(Name + TEXT("no closed-off corners"), Stats.ReachableCells, Walkable);
		TestEqual(Name + TEXT("a door for every key"), M.Gates.FilterByPredicate([](const FGate& G) { return G.IsDoor(); }).Num(), M.Keys.Num());
		TestFalse(Name + TEXT("start is not at the exit"), M.IsAtExit(M.PlayerSpawnMetres()));
		const bool bEasy = Level >= 19 && Level <= 28, bMedium = Level >= 29 && Level <= 33;
		if (bEasy)
		{
			TestTrue(Name + TEXT("easy: a hand on the wall leads out"), Stats.bLeftHandEscapes || Stats.bRightHandEscapes);
			TestTrue(Name + TEXT("easy: no holes, gates, doors or stairs"), M.Drops.Num() + M.Gates.Num() + M.Keys.Num() + M.Stairs.Num() == 0);
			TestTrue(Name + TEXT("19-23 are big"), Level > 23 || (Stats.ReachableCells > 430 && Stats.ShortestPathSteps > 170));
		}
		else if (Level >= 4)
		{
			TestFalse(Name + TEXT("left hand on the wall fails"), Stats.bLeftHandEscapes);
			TestFalse(Name + TEXT("right hand on the wall fails"), Stats.bRightHandEscapes);
			TestTrue(Name + TEXT("a long way out"), Stats.ShortestPathSteps > (bMedium || Level >= 39 ? 100 : Level >= 14 && Level <= 18 ? 500 : 200));
		}
	}
	// The user's limits: 14-18 and 24-28 from 1 or 2 pictures, 29-38 walls and floor from one and the same; nothing else stands about.
	// (39-48: 39-43 have landmarks, 44-48 are like 14-18.)
	auto PictureOf = [](const LabyrinthThemes::FSurface& S) -> FString
	{
		if (S.Texture)
		{
			return S.Texture;
		}
		const UMaterialInterface* const Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), S.Material, S.Material));
		UTexture* Tex = nullptr;
		return Mat && Mat->GetTextureParameterValue(TEXT("Tex"), Tex) && Tex ? Tex->GetName() : FString();
	};
	TestTrue(TEXT("the ten new ones score from about 400 to about 4000"), LabyrinthRules::LevelScores[LabyrinthRules::LevelOf(39) - 1] > 380 && LabyrinthRules::LevelScores[LabyrinthRules::LevelOf(48) - 1] < 4400);
	for (int32 Maze = 40; Maze <= 48; ++Maze)
	{
		TestTrue(TEXT("... each harder than the one before"), LabyrinthRules::LevelOf(Maze) > LabyrinthRules::LevelOf(Maze - 1));
	}
	TSet<FString> OnePictures;
	for (int32 Level = 14; Level <= NumLevels(); ++Level)
	{
		const LabyrinthThemes::FTheme& Theme = LabyrinthThemes::Get(Level);
		const FString Wall = PictureOf(Theme.Wall), Floor = PictureOf(Theme.Floor), Name = FString::Printf(TEXT("level %d (%s, %s): "), Level, *Wall, *Floor);
		TestTrue(Name + TEXT("its pictures are there"), !Wall.IsEmpty() && !Floor.IsEmpty());
		if (Level >= 19 && Level <= 23)
		{
			TestTrue(Name + TEXT("something in every dead end"), Theme.Props.Num() >= 3 && Theme.EmptyDeadEnds == 0.f);
			continue;
		}
		if (Level >= 39 && Level <= 43)
		{
			TestTrue(Name + TEXT("landmarks"), Theme.Props.Num() >= 3 && !Theme.bNoClues);
			continue;
		}
		TestEqual(Name + TEXT("so many pictures"), Wall == Floor ? 1 : 2, Theme.Pictures);
		TestTrue(Name + TEXT("nothing else"), Theme.bNoClues && Theme.Props.Num() == 0);
		if (Level >= 29 && Level <= 38)
		{
			TestEqual(Name + TEXT("one picture"), Theme.Pictures, 1);
			TestFalse(Name + TEXT("none twice"), OnePictures.Contains(Wall));
			OnePictures.Add(Wall);
		}
	}
	// Level 13, the one that must be too hard without pen and paper (user's wish): far harder than level 1 in everything.
	{
		const FMaze& M = GetMaze(13);
		const FMetrics Stats = M.Analyze(), Old = GetMaze(1).Analyze();
		AddInfo(FString::Printf(TEXT("level 13: %d steps, %d changes of storey, %d falls on the way out, %d holes that throw one back"), Stats.ShortestPathSteps, Stats.ShortestPathFloorChanges, Stats.ShortestPathDrops, Stats.TrapDropCount));
		TestEqual(TEXT("level 13: three storeys"), M.Floors, 3);
		TestTrue(TEXT("level 13: the way out is 4 times as long as level 1's"), Stats.ShortestPathSteps >= 4 * Old.ShortestPathSteps);
		TestTrue(TEXT("level 13: more ups and downs"), Stats.ShortestPathFloorChanges >= 2 * Old.ShortestPathFloorChanges - 2);
		TestTrue(TEXT("level 13: some holes must be taken"), Stats.ShortestPathDrops >= 4 && Stats.ForwardDropCount == Stats.ShortestPathDrops);
		TestTrue(TEXT("level 13: many more throw one back"), Stats.TrapDropCount >= 5 * Stats.ForwardDropCount);
		TestTrue(TEXT("level 13: nothing to find the way by"), LabyrinthThemes::Get(13).bNoClues && LabyrinthThemes::Get(13).Props.Num() == 0 && LabyrinthThemes::Get(13).bRoof);
		// Every wrong hole really costs: from where one lands it is further to the exit than from where one jumped.
		TArray<int32> Out;
		Out.Init(MAX_int32, M.Cells.Num());
		TArray<int32> Next;
		Out[M.Index(M.ExitCell.X, M.ExitCell.Y, M.ExitCell.Floor)] = 0;
		for (bool bChanged = true; bChanged;)
		{
			bChanged = false;
			for (int32 i = 0; i < M.Cells.Num(); ++i)
			{
				M.GetNeighbors(i, Next);
				for (const int32 N : Next)
				{
					if (Out[N] != MAX_int32 && Out[N] + 1 < Out[i])
					{
						Out[i] = Out[N] + 1;
						bChanged = true;
					}
				}
			}
		}
		for (const FDropShaft& D : M.Drops)
		{
			const int32 Top = Out[M.Index(D.X, D.Y, D.TopFloor)], Bottom = Out[M.Index(D.X, D.Y, D.BottomFloor)];
			TestTrue(FString::Printf(TEXT("level 13: hole at %d, %d on storey %d (%d steps to go, then %d)"), D.X, D.Y, D.TopFloor, Top, Bottom), D.bTrap ? Bottom > Top : Bottom == Top - 1);
		}
	}
	TestTrue(TEXT("a level's maze stays where it is when others are made"), First == &GetMaze(1));
	TestTrue(TEXT("past the last level: the last one"), &GetMaze(NumLevels() + 5) == &GetMaze(NumLevels()));

	FMaze Bad;
	FString Error;
	TestFalse(TEXT("no exit"), FMaze::FromText(TEXT("#####\n#S..#\n#####\n"), Bad, Error));
	TestTrue(TEXT("a hole in the floor"), FMaze::FromText(TEXT("#######\n#.....#\n###.###\n###E###\n#######\n\n#######\n#O...S#\n#######\n#######\n#######\n"), Bad, Error) && Bad.Drops.Num() == 1 && Bad.FindShortestPath().Num() == 6);
	TestFalse(TEXT("a hole over nothing"), FMaze::FromText(TEXT("#######\n###..E#\n#######\n\n#######\n#O.S.##\n#######\n"), Bad, Error));
	TestFalse(TEXT("uneven rows"), FMaze::FromText(TEXT("#####\n#S.E#\n####\n"), Bad, Error));
	return true;
}

// Keys, doors and one-way gates by themselves: S -> gate -> key a -> back is shut; door A only with the key.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthRunTest, "AndroidGame2.Labyrinth.GatesAndKeys", LabyrinthTestsLocal::Flags)
bool FLabyrinthRunTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	FMaze M;
	FString Error;
	if (!TestTrue(TEXT("read"), FMaze::FromText(TEXT("###########\n#S>.....AE#\n###.#######\n###a#######\n###########\n"), M, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("a gate and a door"), M.Gates.Num(), 2);
	TestEqual(TEXT("one key"), M.Keys.Num(), 1);
	TestEqual(TEXT("the key has to be fetched first"), M.FindShortestPath().Num() - 1, 6);
	const int32 Gate = M.Gates[0].IsDoor() ? 1 : 0, Door = 1 - Gate;

	FRun Run;
	Run.Begin(M);
	auto At = [&M](float X, float Y) { const FVector2D P = M.CellCenterXY(0, 0) + FVector2D(X, Y) * CellSizeM; return FVector(P.X, P.Y, 0.f); };
	TestEqual(TEXT("the gate opens for whoever stands before it"), Run.Tick(M, At(0.f, 0.f), 0.1f).GateOpened, Gate);
	TestTrue(TEXT("open"), Run.bOpen[Gate]);
	Run.Tick(M, At(0.f, 0.f), 1.f);
	TestEqual(TEXT("sunk into the ground"), Run.Lowered[Gate], 1.f);
	Run.Tick(M, At(0.6f, 0.f), 0.1f);
	TestTrue(TEXT("still open while one is in the gateway"), Run.bOpen[Gate]);
	TestEqual(TEXT("shuts behind"), Run.Tick(M, At(0.75f, 0.f), 0.1f).GateShut, Gate);
	Run.Tick(M, At(0.6f, 0.f), 0.1f);
	TestFalse(TEXT("doesn't open for the way back"), Run.bOpen[Gate]);

	TestEqual(TEXT("the door is locked"), Run.Tick(M, At(3.1f, 0.f), 0.1f).LockedDoor, 0);
	TestFalse(TEXT("and stays shut"), Run.bOpen[Door]);
	TestEqual(TEXT("the key"), Run.Tick(M, At(1.f, 0.9f), 0.1f).KeyTaken, 0);
	TestEqual(TEXT("only once"), Run.Tick(M, At(1.f, 0.9f), 0.1f).KeyTaken, -1);
	TestEqual(TEXT("the door opens"), Run.Tick(M, At(3.f, 0.f), 0.1f).DoorOpened, 0);
	Run.Tick(M, At(1.f, 0.f), 0.1f);
	TestTrue(TEXT("for good"), Run.bOpen[Door]);

	// For two: one of them opens the gate and goes through, the other one still stands in the gateway: it stays open.
	FRun Two;
	Two.Begin(M);
	auto Both = [&](const FVector& A, const FVector& B) { const FVector Feet[] = { A, B }; return Two.Tick(M, MakeArrayView(Feet), 0.1f); };
	TestEqual(TEXT("two: the second one opens it too"), Both(At(2.f, 0.f), At(0.f, 0.f)).GateOpened, Gate);
	Both(At(1.f, 0.f), At(0.6f, 0.f));
	TestTrue(TEXT("two: open while the other one is in the gateway"), Two.bOpen[Gate]);
	TestEqual(TEXT("two: shuts behind both"), Both(At(1.5f, 0.f), At(0.9f, 0.f)).GateShut, Gate);
	TestEqual(TEXT("two: one takes the key"), Both(At(3.f, 0.f), At(1.f, 0.9f)).KeyTaken, 0);
	Both(At(3.f, 0.f), At(1.f, 0.9f));
	TestTrue(TEXT("two: it opens the door for the other one"), Two.bOpen[Door]);
	// What the host tells the joined phone in two numbers shows the same there.
	FRun There;
	There.Begin(M);
	There.Show(uint32(Two.Held), Two.OpenBits(), 1.f);
	TestTrue(TEXT("two: shown alike"), There.HasKey(0) && There.bOpen[Door] && !There.bOpen[Gate]);
	for (int32 i = 1; i <= NumLevels(); ++i)
	{
		TestTrue(TEXT("two: every maze's gates fit into one number"), GetMaze(i).Gates.Num() <= 32);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthWorldWalkthroughTest, "AndroidGame2.Labyrinth.WorldCollisionAndWalkthrough", LabyrinthTestsLocal::Flags)
bool FLabyrinthWorldWalkthroughTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	for (int32 Level = 1; Level <= NumLevels(); ++Level)
	{
	const FString Name = FString::Printf(TEXT("level %d: "), Level);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LabyrinthTestWorld"));
	FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
	Ctx.SetCurrentWorld(World);
	FURL URL;
	URL.AddOption(TEXT("Labyrinth"));
	URL.AddOption(*FString::Printf(TEXT("LabyrinthLevel=%d"), Level));
	World->InitializeActorsForPlay(URL);

	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("labyrinth world spawned"), Lake))
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}

	TestTrue(TEXT("world built in Labyrinth mode"), Lake->IsLabyrinth());
	TestEqual(Name + TEXT("its number"), Lake->GetLabyrinthLevel(), Level);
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
		const UMaterialInstance* const Mat = Cast<UMaterialInstance>(ISM->GetMaterial(0));
		TestTrue(Name + TEXT("no material without a parent (it would be plain grey)"), !Mat || Mat->Parent != nullptr);
	}
	AddInfo(FString::Printf(TEXT("Labyrinth L%d geometry: %d ISM batches, %d total instances"), Level, ISMs.Num(), TotalInstances));
	TestTrue(Name + TEXT("geometry built"), TotalInstances > 100);
	TestTrue(TEXT("mobile-friendly instance budget (< 5000)"), TotalInstances < 5000);

	const FMaze& M = GetMaze(Level);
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
	TestTrue(TEXT("non-empty solution path"), Path.Num() > (Level == 2 ? 20 : 30));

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

	int32 OpenBehind = 0;
	for (int32 i = 0; i < Path.Num(); ++i)
	{
		// The player gets here: keys are taken, gates and doors open.
		Lake->TickLabyrinth(ToWorld(M.CellFloorPos(Path[i]).X, M.CellFloorPos(Path[i]).Y, M.CellFloorPos(Path[i]).Z), 1.f);
		for (const FGate& G : M.Gates)
		{
			const FCellCoord Before{ G.X, G.Y, G.Floor }, After{ G.X + DirDX[G.Dir], G.Y + DirDY[G.Dir], G.Floor };
			if (i > 0 && !G.IsDoor() && Path[i - 1] == Before && Path[i] == After)
			{
				const FVector A = M.CellFloorPos(After), B = M.CellFloorPos(Before);
				FHitResult Hit;
				OpenBehind += !World->SweepSingleByChannel(Hit, ToWorld(A.X, A.Y, A.Z + 1.05f), ToWorld(B.X, B.Y, B.Z + 1.05f), FQuat::Identity, ECC_Pawn, Capsule);
			}
		}
		const FCellCoord& P = Path[i];
		const FCell& C = M.At(P.X, P.Y, P.Floor);
		const FVector2D XY = M.CellCenterXY(P.X, P.Y);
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
		const FVector2D NXY = M.CellCenterXY(Next.X, Next.Y);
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

	TestEqual(Name + TEXT("one-way gates shut behind the player"), OpenBehind, 0);
	TestEqual(Name + TEXT("all solution path cells have solid floor collision"), MissingFloors, 0);
	TestEqual(Name + TEXT("all horizontal corridor steps clear for player capsule"), BlockedCorridorSteps, 0);
	TestEqual(Name + TEXT("all staircase flights walkable with full player capsule headroom"), BlockedStairFlights, 0);
	TestEqual(Name + TEXT("all stair risers within player MaxStepHeight (<= 36 cm)"), SteepStairRisers, 0);
	TestEqual(Name + TEXT("all drop shafts clear for vertical fall"), BlockedDropShafts, 0);

	// Verify solid stone walls actually block player capsule sweeps across closed walls on all 3 floors.
	int32 WallsChecked = 0;
	int32 WallsBlocked = 0;
	const int32 Stride = M.SizeX < 19 || (Level >= 19 && Level <= 28) ? 1 : 3; // the small and the wide open mazes: every wall
	for (int32 F = 0; F < M.Floors; ++F)
	{
		const float FZ = FMaze::FloorZ(F);
		for (int32 Y = 1; Y < M.SizeY - 1 && WallsChecked < 30; Y += Stride)
		{
			for (int32 X = 1; X < M.SizeX - 2 && WallsChecked < 30; X += Stride)
			{
				if (M.HasWallX(F, X + 1, Y) && M.At(X, Y, F).Role == ECellRole::Normal && M.At(X + 1, Y, F).Role == ECellRole::Normal)
				{
					const FVector2D A = M.CellCenterXY(X, Y);
					const FVector2D B = M.CellCenterXY(X + 1, Y);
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
	TestTrue(Name + TEXT("sampled closed walls"), WallsChecked >= 8);
	TestEqual(Name + TEXT("every closed stone wall blocks player capsule"), WallsBlocked, WallsChecked);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	}
	return true;
}


// Levels after 13: real lamps. One that is off may light nothing the player can see (it would pop when it comes on), and the phone's limit holds.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthLampsTest, "AndroidGame2.Labyrinth.Lamps", LabyrinthTestsLocal::Flags)
bool FLabyrinthLampsTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	for (int32 Level = 13; Level <= NumLevels(); ++Level)
	{
		const FMaze& M = GetMaze(Level);
		const LabyrinthThemes::FTheme& Theme = LabyrinthThemes::Get(Level);
		const bool bDark = M.Floors > 1 || Theme.bRoof || Theme.bNight;
		if (Level > 13 && !bDark)
		{
			continue;
		}
		const FString Name = FString::Printf(TEXT("level %d: "), Level);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LabyrinthLampsWorld"));
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		FURL URL;
		URL.AddOption(TEXT("Labyrinth"));
		URL.AddOption(*FString::Printf(TEXT("LabyrinthLevel=%d"), Level));
		World->InitializeActorsForPlay(URL);
		ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
		const auto& Lamps = Lake->GetLabyrinthLamps();
		if (Level == 13)
		{
			TestEqual(Name + TEXT("baked light, no lamps"), Lamps.Num(), 0);
		}
		else if (TestTrue(Name + TEXT("has lamps"), Lamps.Num() >= 10))
		{
			FRandomStream Rng(Level);
			int32 MostOn = 0, Popping = 0, Together = 0, Rays = 0;
			const double Reach = ALakeWorld::LabyrinthLampRadiusM * 100.;
			for (const UPointLightComponent* A : Lamps)
			{
				int32 Near = 0;
				for (const UPointLightComponent* B : Lamps)
				{
					Near += FVector::DistSquared(A->GetComponentLocation(), B->GetComponentLocation()) < Reach * Reach;
				}
				Together = FMath::Max(Together, Near);
			}
			const TArray<FCellCoord> Path = M.FindShortestPath();
			for (int32 i = 0; i < Path.Num(); i += 3)
			{
				const FVector Feet = M.CellFloorPos(Path[i]);
				const FVector Eye = Lake->GetActorLocation() + FVector(Feet.X + Rng.FRandRange(-2.f, 2.f), Feet.Y + Rng.FRandRange(-2.f, 2.f), Feet.Z + 1.7f) * 100.;
				Lake->UpdateLabyrinthLamps(Eye);
				int32 On = 0;
				for (const UPointLightComponent* L : Lamps)
				{
					On += L->IsVisible();
				}
				MostOn = FMath::Max(MostOn, On);
				for (int32 r = 0; r < 60; ++r)
				{
					FHitResult Hit;
					if (World->LineTraceSingleByChannel(Hit, Eye, Eye + Rng.GetUnitVector() * 30000., ECC_Visibility))
					{
						++Rays;
						for (const UPointLightComponent* L : Lamps)
						{
							Popping += !L->IsVisible() && FVector::DistSquared(L->GetComponentLocation(), Hit.ImpactPoint) < Reach * Reach;
						}
					}
				}
			}
			AddInfo(FString::Printf(TEXT("%s%d lamps, at most %d on, at most %d reach one spot; %d looks"), *Name, Lamps.Num(), MostOn, Together, Rays));
			TestTrue(Name + TEXT("really looked"), Rays > 1000);
			TestEqual(Name + TEXT("nothing in sight is missing its light"), Popping, 0);
			TestTrue(Name + TEXT("not more than the phone can do"), Together <= ALakeWorld::MaxLightsPerTile);
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	return true;
}

#endif
