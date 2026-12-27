#pragma once

#include "CoreMinimal.h"

/**
 * Pure C++ rules for the Labyrinth game mode and its level-select grid (unit tested in Tests/LabyrinthTests.cpp).
 *
 * The grid has TotalLevels slots (4 x 3 = 12), all built (mazes: World/LabyrinthLayout; looks: World/LabyrinthThemes).
 * Any level ever reached before (1 .. HighestReached) is unlocked. No enemies in any of them for now.
 * Once a day (the phone's own date) one locked level may be played too (user's wish). Starting it is the day's go; beaten in
 * that play, it and the next one are unlocked for good (Opened), the locked ones before it stay locked.
 */
namespace LabyrinthRules
{
	inline constexpr int32 GridCols = 4;
	inline constexpr int32 GridRows = 3;
	inline constexpr int32 TotalLevels = GridCols * GridRows;
	inline constexpr int32 ImplementedLevels = 12;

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

	/** Level has ever been reached (Level 1 is always unlocked) or was opened by beating a locked one (Opened). */
	inline bool IsUnlocked(int32 Level, int32 HighestReached, const TArray<int32>& Opened = {})
	{
		return Level >= 1 && Level <= TotalLevels && (Level <= NormalizeReached(HighestReached) || Opened.Contains(Level));
	}

	/** Level has geometry / rules built in this version. */
	inline bool IsImplemented(int32 Level)
	{
		return Level >= 1 && Level <= ImplementedLevels;
	}

	/** True when tapping this cell in the level grid launches into the labyrinth. */
	inline bool CanPlay(int32 Level, int32 HighestReached, const TArray<int32>& Opened = {})
	{
		return IsUnlocked(Level, HighestReached, Opened) && IsImplemented(Level);
	}

	/** Shown when a second locked level is tapped on one day (the user's words). */
	inline constexpr const TCHAR* LockedPlayedToday = TEXT("You can only play locked levels once a day.");

	/** The calendar day of a (local) time, as a number for the save: a new day begins at midnight. */
	inline int32 DayNumber(const FDateTime& LocalTime)
	{
		return int32(LocalTime.GetTicks() / ETimespan::TicksPerDay);
	}

	/** Is today's go at a locked level still there? LastDay = the day it was last taken (0 = never). */
	inline bool CanPlayLocked(int32 LastDay, int32 Today)
	{
		return LastDay != Today;
	}

	/** Every level of the grid is open. */
	inline bool AreAllUnlocked(int32 HighestReached, const TArray<int32>& Opened)
	{
		for (int32 Level = 1; Level <= TotalLevels; ++Level)
		{
			if (!IsUnlocked(Level, HighestReached, Opened))
			{
				return false;
			}
		}
		return true;
	}

	/** Secret (user's wish): the day's go taken, this many taps in a row on locked levels ask for a code... */
	inline constexpr int32 SecretTaps = 7;
	/** ...and this one opens every level for good, without any records. */
	inline constexpr const TCHAR* UnlockAllCode = TEXT("unlockAllLabyrinthLevels");

	/** Case and spaces don't matter, as with the other codes. */
	inline bool IsUnlockAllCode(const FString& Typed)
	{
		return Typed.Replace(TEXT(" "), TEXT("")).Equals(UnlockAllCode, ESearchCase::IgnoreCase);
	}

	/** Counts the refused taps on locked levels. */
	struct FSecretTapCounter
	{
		int32 Taps = 0;
		/** True on the last of SecretTaps taps (then it starts over). */
		bool Tap()
		{
			if (++Taps < SecretTaps)
			{
				return false;
			}
			Taps = 0;
			return true;
		}
	};

	/** True when this level spawns enemies (none has for now). */
	inline bool HasEnemies(int32 Level)
	{
		return false;
	}

	/** Short level title shown on HUD / victory screen. */
	ANDROIDGAME2_API FString LevelTitle(int32 Level);

	/** Best recorded escape time for Level (seconds, 0 if never beaten). */
	ANDROIDGAME2_API double BestTimeFor(const TArray<double>& BestTimes, int32 Level);

	/**
	 * Records beating Level in Seconds: updates HighestBeaten, unlocks the next level for good (HighestReached; for a
	 * level past it, itself and the next one in Opened), and stores BestTimes[Level - 1] when faster (or first completion).
	 * Returns true if this escape set a new personal best time for Level.
	 */
	ANDROIDGAME2_API bool RecordEscape(int32& InOutHighestReached, int32& InOutHighestBeaten,
		TArray<double>& InOutBestTimes, TArray<int32>& InOutOpened, int32 Level, double Seconds);

	/** How many different levels have been beaten. */
	ANDROIDGAME2_API int32 NumBeaten(const TArray<double>& BestTimes);
}
