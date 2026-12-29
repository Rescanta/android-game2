#include "Game/LabyrinthRules.h"

#include "World/LabyrinthLayout.h"

const int32 LabyrinthRules::MazeOrder[TotalLevels] = {
	2, 3, 24, 25, 26, 27, 19, 28, 20, 31, 30, 33, 29, 32, 23, 21, 22, 38,
	4, 5, 7, 6, 37, 9, 34, 11, 35, 8, 10, 36, 15, 12, 1, 14, 16, 17, 18, 13
};

const int32 LabyrinthRules::LevelScores[TotalLevels] = {
	59, 129, 147, 173, 184, 190, 225, 228, 229, 233, 243, 285, 314, 332, 343, 349, 374, 520,
	547, 557, 621, 677, 678, 719, 815, 915, 936, 1165, 1410, 1855, 2198, 3506, 4020, 5752, 7448, 40837, 92716, 106452
};

int32 LabyrinthRules::TotalScore(const TArray<double>& BestTimes)
{
	int32 Sum = 0;
	for (int32 Level = 1; Level <= TotalLevels; ++Level)
	{
		Sum += BestTimeFor(BestTimes, Level) > 0.0 ? LevelScores[Level - 1] : 0;
	}
	return Sum;
}

int32 LabyrinthRules::MaxScore()
{
	int32 Sum = 0;
	for (const int32 Score : LevelScores)
	{
		Sum += Score;
	}
	return Sum;
}

int32 LabyrinthRules::MazeOf(int32 Level)
{
	return MazeOrder[FMath::Clamp(Level, 1, TotalLevels) - 1];
}

int32 LabyrinthRules::LevelOf(int32 Maze)
{
	for (int32 Level = 1; Level <= TotalLevels; ++Level)
	{
		if (MazeOf(Level) == Maze)
		{
			return Level;
		}
	}
	return 1;
}

void LabyrinthRules::SortProgress(int32& InOutHighestReached, int32& InOutHighestBeaten, TArray<double>& InOutBestTimes, TArray<int32>& InOutOpened)
{
	const int32 WasReached = NormalizeReached(InOutHighestReached);
	const TArray<double> WasBest = InOutBestTimes;
	TSet<int32> Open = { 1 };
	for (int32 Maze = 1; Maze <= TotalLevels; ++Maze)
	{
		// (Maze 1 was open for everybody: that alone opens nothing now.)
		if (IsUnlocked(Maze, WasReached, InOutOpened) && (Maze > 1 || WasReached > 1 || BestTimeFor(WasBest, 1) > 0.0))
		{
			Open.Add(LevelOf(Maze));
		}
	}
	InOutBestTimes.Reset();
	InOutHighestBeaten = 0;
	for (int32 Level = 1; Level <= TotalLevels; ++Level)
	{
		if (const double Best = BestTimeFor(WasBest, MazeOf(Level)); Best > 0.0)
		{
			InOutBestTimes.SetNumZeroed(Level);
			InOutBestTimes[Level - 1] = Best;
			InOutHighestBeaten = Level;
			Open.Add(FMath::Min(Level + 1, TotalLevels)); // beaten: the next one is open, as always
		}
	}
	InOutHighestReached = 1;
	while (Open.Contains(InOutHighestReached + 1))
	{
		++InOutHighestReached;
	}
	InOutOpened.Reset();
	for (int32 Level = InOutHighestReached + 1; Level <= TotalLevels; ++Level)
	{
		if (Open.Contains(Level))
		{
			InOutOpened.Add(Level);
		}
	}
}

FString LabyrinthRules::LevelTitle(int32 Level)
{
	const int32 Maze = MazeOf(Level);
	switch (Maze)
	{
	case 1:
		return TEXT("THREE-TIER STONE LABYRINTH");
	default:
	{
		const FString Title = LabyrinthLayout::SketchTitle(Maze);
		return Title.IsEmpty() ? FString::Printf(TEXT("LABYRINTH %d"), Level) : Title.ToUpper();
	}
	}
}

double LabyrinthRules::BestTimeFor(const TArray<double>& BestTimes, int32 Level)
{
	const int32 Idx = Level - 1;
	if (!BestTimes.IsValidIndex(Idx) || BestTimes[Idx] <= 0.0)
	{
		return 0.0;
	}
	return BestTimes[Idx];
}

bool LabyrinthRules::RecordEscape(int32& InOutHighestReached, int32& InOutHighestBeaten,
	TArray<double>& InOutBestTimes, TArray<int32>& InOutOpened, int32 Level, double Seconds)
{
	if (Level < 1 || Level > TotalLevels)
	{
		return false;
	}
	InOutHighestBeaten = FMath::Max(InOutHighestBeaten, Level);
	InOutHighestReached = NormalizeReached(InOutHighestReached);
	if (Level <= InOutHighestReached)
	{
		InOutHighestReached = NormalizeReached(FMath::Max(InOutHighestReached, Level + 1));
	}
	else
	{
		// The day's locked level, or one opened that way: the locked ones before it stay locked.
		InOutOpened.AddUnique(Level);
		if (Level < TotalLevels)
		{
			InOutOpened.AddUnique(Level + 1);
		}
	}
	const int32 Idx = Level - 1;
	if (InOutBestTimes.Num() <= Idx)
	{
		InOutBestTimes.SetNumZeroed(Idx + 1);
	}
	const double CleanSeconds = FMath::Max(0.01, Seconds);
	const bool bNewBest = InOutBestTimes[Idx] <= 0.0 || CleanSeconds < InOutBestTimes[Idx];
	if (bNewBest)
	{
		InOutBestTimes[Idx] = CleanSeconds;
	}
	return bNewBest;
}

int32 LabyrinthRules::NumBeaten(const TArray<double>& BestTimes)
{
	int32 Beaten = 0;
	for (const double Best : BestTimes)
	{
		Beaten += Best > 0.0 ? 1 : 0;
	}
	return Beaten;
}
