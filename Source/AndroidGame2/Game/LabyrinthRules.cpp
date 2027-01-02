#include "Game/LabyrinthRules.h"

#include "World/LabyrinthLayout.h"

const int32 LabyrinthRules::MazeOrder[TotalLevels] = {
	2, 3, 24, 25, 26, 27, 19, 28, 20, 31, 30, 33, 29, 32, 23, 21,
	22, 39, 40, 38, 4, 5, 7, 41, 6, 37, 9, 34, 42, 11, 35, 8,
	43, 10, 44, 36, 45, 15, 46, 47, 12, 48, 1, 14, 16, 17, 18, 13
};

const int32 LabyrinthRules::LevelScores[TotalLevels] = {
	59, 129, 147, 173, 184, 190, 225, 228, 229, 233, 243, 285, 314, 332, 343, 349,
	374, 408, 495, 520, 547, 557, 621, 671, 677, 678, 719, 815, 894, 915, 936, 1165,
	1215, 1410, 1530, 1855, 1927, 2198, 2503, 3015, 3506, 3996, 4020, 5752, 7448, 40837, 92716, 106452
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

int32 LabyrinthRules::MazeThen(int32 Level, int32 LevelsThen)
{
	for (const int32 Maze : MazeOrder)
	{
		if (Maze <= LevelsThen && --Level == 0)
		{
			return Maze;
		}
	}
	return 0;
}

void LabyrinthRules::SortProgress(int32& InOutHighestReached, int32& InOutHighestBeaten, TArray<double>& InOutBestTimes, TArray<int32>& InOutOpened, int32 SortedThen)
{
	const int32 WasReached = NormalizeReached(InOutHighestReached);
	const TArray<double> WasBest = InOutBestTimes;
	const int32 NumThen = SortedThen > 0 ? FMath::Min(SortedThen, TotalLevels) : TotalLevels;
	TSet<int32> Open = { 1 };
	bool bAllOpen = true;
	InOutBestTimes.Reset();
	InOutHighestBeaten = 0;
	for (int32 Then = 1; Then <= NumThen; ++Then)
	{
		const int32 Level = LevelOf(SortedThen > 0 ? MazeThen(Then, NumThen) : Then);
		const double Best = BestTimeFor(WasBest, Then);
		// (Level 1 was open for everybody: that alone opens nothing now.)
		if (!IsUnlocked(Then, WasReached, InOutOpened))
		{
			bAllOpen = false;
		}
		else if (Then > 1 || WasReached > 1 || Best > 0.0)
		{
			Open.Add(Level);
		}
		if (Best > 0.0)
		{
			InOutBestTimes.SetNumZeroed(FMath::Max(InOutBestTimes.Num(), Level));
			InOutBestTimes[Level - 1] = Best;
			InOutHighestBeaten = FMath::Max(InOutHighestBeaten, Level);
			Open.Add(FMath::Min(Level + 1, TotalLevels)); // beaten: the next one is open, as always
		}
	}
	for (int32 Level = 1; bAllOpen && Level <= TotalLevels; ++Level)
	{
		Open.Add(Level);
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

bool LabyrinthRules::OfferTimeForTwo(TMap<int32, double>& InOutTimes, int32 Level, double Seconds)
{
	if (Level < 1 || Level > TotalLevels || Seconds <= 0.0)
	{
		return false;
	}
	double& Best = InOutTimes.FindOrAdd(MazeOf(Level));
	if (Best > 0.0 && Seconds >= Best)
	{
		return false;
	}
	Best = Seconds;
	return true;
}

TArray<double> LabyrinthRules::BeatenBy1Or2(const TArray<double>& BestTimes, const TMap<int32, double>& TimesForTwo)
{
	TArray<double> Out = BestTimes;
	Out.SetNumZeroed(FMath::Max(Out.Num(), TotalLevels));
	for (int32 Level = 1; Level <= TotalLevels; ++Level)
	{
		if (Out[Level - 1] <= 0.0)
		{
			Out[Level - 1] = TimesForTwo.FindRef(MazeOf(Level));
		}
	}
	return Out;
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
