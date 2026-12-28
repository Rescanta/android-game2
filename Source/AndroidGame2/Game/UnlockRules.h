#pragma once

#include "CoreMinimal.h"

/**
 * Mode unlock chain: beat 3 Castle Defence days -> SURVIVAL's maps (FOG / RUINS) unlock. Progress is kept in "LakeSaves"
 * (BestCastleDayBeaten). EXTRAS itself needs nothing beaten (in the store version it is paid content: DayLock). Plain C++, unit tested (Tests/UnlockTests.cpp).
 */
namespace UnlockRules
{
	inline constexpr int32 CastleDaysForSurvival = 3;

	inline bool IsSurvivalUnlocked(int32 BestCastleDayBeaten) { return BestCastleDayBeaten >= CastleDaysForSurvival; }

	/** Hint for the locked maps: "beat castle day 3 (1/3)". */
	inline FString SurvivalHint(int32 BestCastleDayBeaten)
	{
		return FString::Printf(TEXT("beat castle day %d (%d/%d)"), CastleDaysForSurvival,
			FMath::Clamp(BestCastleDayBeaten, 0, CastleDaysForSurvival), CastleDaysForSurvival);
	}

	/** Saves made before the unlock chain: credit what the old records prove was beaten (the highscore's level
	 *  and the best castle day were only REACHED, so one less was surely beaten). */
	inline int32 LakeLevelsFromOldRecord(int32 BestScoreLevel) { return FMath::Max(0, BestScoreLevel - 1); }
	inline int32 CastleDaysFromOldRecord(int32 BestCastleDayReached) { return FMath::Max(0, BestCastleDayReached - 1); }
}
