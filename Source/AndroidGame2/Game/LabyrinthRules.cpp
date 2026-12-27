#include "Game/LabyrinthRules.h"

#include "World/LabyrinthLayout.h"

FString LabyrinthRules::LevelTitle(int32 Level)
{
	switch (Level)
	{
	case 1:
		return TEXT("THREE-TIER STONE LABYRINTH");
	default:
	{
		const FString Title = LabyrinthLayout::SketchTitle(Level);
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
	TArray<double>& InOutBestTimes, int32 Level, double Seconds)
{
	if (Level < 1 || Level > TotalLevels)
	{
		return false;
	}
	InOutHighestBeaten = FMath::Max(InOutHighestBeaten, Level);
	InOutHighestReached = FMath::Clamp(FMath::Max(NormalizeReached(InOutHighestReached), Level + 1), 1, TotalLevels);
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
