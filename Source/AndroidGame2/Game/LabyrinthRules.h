#pragma once

#include "CoreMinimal.h"

/**
 * Pure C++ rules for the Labyrinth game mode and its level-select grid (unit tested in Tests/LabyrinthTests.cpp).
 *
 * The grid exposes TotalLevels slots (4 x 3 = 12) so the user can plug in and reorder more levels later.
 * Any level ever reached before (1 .. HighestReached) is unlocked; currently Level 1 is implemented
 * (ImplementedLevels = 1, zero enemies for now, engineered as a brutally hard 3-storey braided stone labyrinth).
 */
namespace LabyrinthRules
{
	inline constexpr int32 GridCols = 4;
	inline constexpr int32 GridRows = 3;
	inline constexpr int32 TotalLevels = GridCols * GridRows;
	inline constexpr int32 ImplementedLevels = 1;

	/** Brief "ESCAPED!" celebration before opening the Victory screen (seconds). */
	inline constexpr float EscapeBannerSeconds = 1.6f;

	/** Clamps a stored highest-reached level (0 in older saves -> 1, always at least Level 1). */
	inline int32 NormalizeReached(int32 StoredHighestReached)
	{
		return FMath::Clamp(FMath::Max(1, StoredHighestReached), 1, TotalLevels);
	}

	/** Valid playable level number clamped to implemented levels. */
	inline int32 ClampPlayableLevel(int32 Level)
	{
		return FMath::Clamp(Level, 1, ImplementedLevels);
	}

	/** Level has ever been reached (Level 1 is always unlocked). */
	inline bool IsUnlocked(int32 Level, int32 HighestReached)
	{
		return Level >= 1 && Level <= TotalLevels && Level <= NormalizeReached(HighestReached);
	}

	/** Level has geometry / rules built in this version. */
	inline bool IsImplemented(int32 Level)
	{
		return Level >= 1 && Level <= ImplementedLevels;
	}

	/** True when tapping this cell in the level grid launches into the labyrinth. */
	inline bool CanPlay(int32 Level, int32 HighestReached)
	{
		return IsUnlocked(Level, HighestReached) && IsImplemented(Level);
	}

	/** True when this level spawns enemies (Level 1 has none for now). */
	inline bool HasEnemies(int32 Level)
	{
		return false;
	}

	/** Short level title shown on HUD / victory screen. */
	ANDROIDGAME2_API FString LevelTitle(int32 Level);

	/** Best recorded escape time for Level (seconds, 0 if never beaten). */
	ANDROIDGAME2_API double BestTimeFor(const TArray<double>& BestTimes, int32 Level);

	/**
	 * Records beating Level in Seconds: updates HighestBeaten, advances HighestReached so the next level is
	 * permanently unlocked, and stores BestTimes[Level - 1] when faster (or first completion).
	 * Returns true if this escape set a new personal best time for Level.
	 */
	ANDROIDGAME2_API bool RecordEscape(int32& InOutHighestReached, int32& InOutHighestBeaten,
		TArray<double>& InOutBestTimes, int32 Level, double Seconds);
}
