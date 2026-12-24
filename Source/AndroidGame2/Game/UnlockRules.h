#pragma once

#include "CoreMinimal.h"

/**
 * Mode unlock chain (main menu): beat 4 Lake days -> EXTRAS with CASTLE DEFENCE and MULTIPLAYER appears (in the store version
 * it is paid content too: DayLock, pay or wait); beat 3 Castle Defence days -> SURVIVAL's maps (FOG / RUINS) unlock. Progress is kept in "LakeSaves" (BestLakeLevelBeaten /
 * BestCastleDayBeaten). TEST stays open. Plain C++, unit tested (Tests/UnlockTests.cpp).
 */
namespace UnlockRules
{
	inline constexpr int32 LakeDaysForExtras = 4;
	inline constexpr int32 CastleDaysForSurvival = 3;

	/** The main menu has no EXTRAS button at all before that. */
	inline bool AreExtrasShown(int32 BestLakeLevelBeaten) { return BestLakeLevelBeaten >= LakeDaysForExtras; }
	/** bPaidFor: paid or waited for (DayLock); always true outside the store version. */
	inline bool AreExtrasUnlocked(bool bPaidFor, int32 BestLakeLevelBeaten) { return bPaidFor && AreExtrasShown(BestLakeLevelBeaten); }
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
