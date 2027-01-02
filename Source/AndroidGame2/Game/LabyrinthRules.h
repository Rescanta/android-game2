#pragma once

#include "CoreMinimal.h"

/**
 * Pure C++ rules for the Labyrinth game mode and its level-select grid (unit tested in Tests/LabyrinthTests.cpp).
 *
 * The grid has TotalLevels slots in rows of GridCols, all built (mazes: World/LabyrinthLayout; looks: World/LabyrinthThemes).
 * Any level ever reached before (1 .. HighestReached) is unlocked. The same enemies come in all of them (LabyrinthFoes).
 * Once a day (the phone's own date) one locked level may be played too (user's wish). Starting it is the day's go; beaten in
 * that play, it and the next one are unlocked for good (Opened), the locked ones before it stay locked.
 */
namespace LabyrinthRules
{
	inline constexpr int32 TotalLevels = 48;
	inline constexpr int32 GridCols = 5;
	inline constexpr int32 GridRows = 3;
	/** The grid is shown a page at a time. */
	inline constexpr int32 PageSize = GridCols * GridRows;
	inline constexpr int32 NumPages = (TotalLevels + PageSize - 1) / PageSize;
	inline int32 PageOf(int32 Level) { return FMath::Clamp((Level - 1) / PageSize, 0, NumPages - 1); }
	inline constexpr int32 ImplementedLevels = TotalLevels;

	/**
	 * The levels go from the easiest maze to the hardest (user's wish). MazeOrder[Level - 1] = which maze that level is, found with
	 * `tools/art/mazes.py --rank`. A maze keeps its number for good, whatever level it is: layout, look (LabyrinthThemes), baked light,
	 * "?LabyrinthLevel=" in the map's options and everything in World/ go by the MAZE; menus, records and unlocking by the LEVEL.
	 */
	ANDROIDGAME2_API extern const int32 MazeOrder[TotalLevels];
	ANDROIDGAME2_API int32 MazeOf(int32 Level);
	/** How hard each level is, as `--rank` measured it (same order as MazeOrder): shown in the grid (user's wish), earned by beating it. */
	ANDROIDGAME2_API extern const int32 LevelScores[TotalLevels];
	/** The scores of all levels beaten so far, and of all there are. */
	ANDROIDGAME2_API int32 TotalScore(const TArray<double>& BestTimes);
	ANDROIDGAME2_API int32 MaxScore();
	ANDROIDGAME2_API int32 LevelOf(int32 Maze);
	/** Which maze a level was when there were only so many of them: new mazes only come in between, the older ones keep their order (0 = nothing there). */
	ANDROIDGAME2_API int32 MazeThen(int32 Level, int32 LevelsThen);
	/**
	 * Progress from before the levels were sorted (SortedThen = 0: level = maze then), or from when only SortedThen levels were sorted:
	 * records go with their maze, whatever was open stays open. Who had every level open has the new ones too.
	 */
	ANDROIDGAME2_API void SortProgress(int32& InOutHighestReached, int32& InOutHighestBeaten, TArray<double>& InOutBestTimes, TArray<int32>& InOutOpened, int32 SortedThen = 0);

	/** Brief "ESCAPED!" celebration before opening the Victory screen (seconds). */
	inline constexpr float EscapeBannerSeconds = 1.6f;

	/** Clamps a stored highest-reached level (0 in older saves -> 1, always at least Level 1). */
	inline int32 NormalizeReached(int32 StoredHighestReached)
	{
		return FMath::Clamp(FMath::Max(1, StoredHighestReached), 1, TotalLevels);
	}

	/**
	 * Saves from when there were fewer levels: the last one beaten back then opens the one after it now, and whoever had opened every
	 * level (with the code, without beating the last but one) still has them all. LevelsThen = how many there were when the save was
	 * written (0 = it doesn't say: 12 or 13).
	 */
	inline int32 ReachedAfterUpdate(int32 StoredHighestReached, int32 HighestBeaten, int32 LevelsThen)
	{
		const bool bAtLast = LevelsThen > 0 ? LevelsThen < TotalLevels && StoredHighestReached == LevelsThen : StoredHighestReached == 12 || StoredHighestReached == 13;
		if (bAtLast && HighestBeaten < StoredHighestReached - 1)
		{
			return TotalLevels;
		}
		return NormalizeReached(bAtLast && HighestBeaten == StoredHighestReached ? StoredHighestReached + 1 : StoredHighestReached);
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

	/** The page to show first: the level being played (0 = none), else the first open one not beaten yet. */
	inline int32 PageToShow(int32 Playing, int32 HighestReached, const TArray<int32>& Opened, const TArray<double>& BestTimes)
	{
		for (int32 Level = 1; Playing <= 0 && Level <= TotalLevels; ++Level)
		{
			if (IsUnlocked(Level, HighestReached, Opened) && !(BestTimes.IsValidIndex(Level - 1) && BestTimes[Level - 1] > 0.0))
			{
				Playing = Level;
			}
		}
		return PageOf(Playing > 0 ? Playing : 1);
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

	/** Times of escapes by two, by MAZE (a maze keeps its number, so these never need sorting): keeps the faster one. True = a new record. */
	ANDROIDGAME2_API bool OfferTimeForTwo(TMap<int32, double>& InOutTimes, int32 Level, double Seconds);
	/** BestTimes with the levels only beaten by two filled in: what counts as beaten (score, page, colour of the box). */
	ANDROIDGAME2_API TArray<double> BeatenBy1Or2(const TArray<double>& BestTimes, const TMap<int32, double>& TimesForTwo);

	/** How many different levels have been beaten. */
	ANDROIDGAME2_API int32 NumBeaten(const TArray<double>& BestTimes);
}
