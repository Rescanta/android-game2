#pragma once

#include "CoreMinimal.h"

/**
 * Mode unlock chain (main menu): beat 4 Lake days -> EXTRAS with CASTLE DEFENCE and MULTIPLAYER unlocks; beat 3 Castle Defence days ->
 * SURVIVAL's maps (FOG / RUINS) unlock. Progress is kept in "LakeSaves" (BestLakeLevelBeaten /
 * BestCastleDayBeaten). TEST stays open. Plain C++, unit tested (Tests/UnlockTests.cpp).
 */
namespace UnlockRules
{
	inline constexpr int32 LakeLevelsForCastle = 4;
	inline constexpr int32 CastleDaysForSurvival = 3;

	inline bool IsCastleUnlocked(int32 BestLakeLevelBeaten) { return BestLakeLevelBeaten >= LakeLevelsForCastle; }
	/** The main menu's EXTRAS (all modes besides the Lake): together with the first mode in it. */
	inline bool AreExtrasUnlocked(int32 BestLakeLevelBeaten) { return IsCastleUnlocked(BestLakeLevelBeaten); }
	inline bool IsSurvivalUnlocked(int32 BestCastleDayBeaten) { return BestCastleDayBeaten >= CastleDaysForSurvival; }

	/** Hint under a locked button, e.g. "beat Lake day 4 (1/4)". */
	inline FString CastleHint(int32 BestLakeLevelBeaten)
	{
		return FString::Printf(TEXT("beat Lake day %d (%d/%d)"), LakeLevelsForCastle,
			FMath::Clamp(BestLakeLevelBeaten, 0, LakeLevelsForCastle), LakeLevelsForCastle);
	}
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
