#pragma once

#include "CoreMinimal.h"

/**
 * One LEVEL (called "day" in the code). No countdown: a level lasts until every enemy of its waves is killed
 * (FWaveRun). The sun stands still for the whole level (DayRules::StageForLevel); Time only counts the seconds played.
 * Plain C++, unit tested.
 */
struct ANDROIDGAME2_API FDayClock
{
	int32 Day = 1;
	/** Seconds since the level started. */
	float Time = 0.f;

	void Tick(float DeltaSeconds) { Time += FMath::Max(0.f, DeltaSeconds); }
	/** Jump ahead (codes skipTime5 / skipTime8). */
	void Skip(float Seconds) { Time += FMath::Max(0.f, Seconds); }
	void StartDay(int32 InDay);
	float Elapsed() const { return Time; }
	/** "9:59". */
	static FString Format(float Seconds);
};

/**
 * What the Lake's VICTORY screen tells about the play from day 1 to the end: the exact time played (menus, shop and
 * pause don't count) and the kills by headshot. Kept in the saves; one from before they were counted is Unknown
 * (never shown as if it were the whole time; the days counted since are still known). Plain C++, unit tested.
 */
struct ANDROIDGAME2_API FRunStats
{
	static constexpr int32 Unknown = -1;
	double Seconds = 0.0;
	int32 Headshots = 0;
	/** Seconds played in each day (index = day - 1); 0 = not played, or before days were counted. */
	TArray<double> DaySeconds;

	bool IsKnown() const { return Seconds >= 0.0 && Headshots >= 0; }
	void Tick(float DeltaSeconds, int32 Day);
	/** Every one of the first Days days was played and counted, none skipped: the time is the whole one. */
	bool IsWhole(int32 Days) const;
	double SecondsOfDay(int32 Day) const { return DaySeconds.IsValidIndex(Day - 1) ? DaySeconds[Day - 1] : 0.0; }
	/** The whole time, or with an older save the days counted since. */
	double CountedSeconds() const;
	void OnKill(bool bByPlayer, bool bHeadshot) { Headshots += IsKnown() && bByPlayer && bHeadshot ? 1 : 0; }
	/** "9:05.37", from an hour on "1:09:05.37" (cut, not rounded, like a stopwatch). */
	static FString FormatExact(double InSeconds);
};

namespace DayRules
{
	/**
	 * The sun never moves during a level: each level shows one of NumStages fixed times of day, in this order, then
	 * round again: overhead, 3 h later, 3 h later, 3 h later, about to set, NIGHT (moonlight, the fires and the
	 * player's torch), just above the ground in the morning, halfway up. Tree / house / rock shadows for each stage
	 * are drawn onto the ground once (World/ShadowPainter); the real sun shadows come only from creatures and allies.
	 */
	constexpr int32 NumStages = 8;
	struct FSunStage
	{
		const TCHAR* Name = TEXT("");
		float Elevation = 45.f; // degrees above the horizon (the moon's at night)
		float Azimuth = 0.f;    // compass degrees relative to the noon direction (+ = afternoon side)
		bool bNight = false;
	};
	inline constexpr int32 NightStage = 5;
	ANDROIDGAME2_API const FSunStage& Stage(int32 Index);
	/** The Lake's last level and its sun: the afternoon it had as level 12, not the night whose turn it would be. */
	inline constexpr int32 LastLevel = 14;
	inline constexpr int32 LastLevelStage = 3;
	inline int32 StageForLevel(int32 Level) { return Level == LastLevel ? LastLevelStage : (FMath::Max(Level, 1) - 1) % NumStages; }
	/** How bright the sun is (x the noon brightness): dimmer and warmer when low. */
	ANDROIDGAME2_API float SunBrightness(float Elevation);
	/** Brightness of everything that ignores lighting (grass, fog, tree pictures): 1 by day, dark at night. */
	ANDROIDGAME2_API float UnlitBrightness(const FSunStage& Stage);
	/** The Lake's photo sky (M_LakeSky): how much of the photo's blue there is (the rest = the engine's sunset / night
	 *  sky) and the light on its clouds. */
	struct FPhotoSky
	{
		float Day = 1.f;
		FLinearColor CloudTint = FLinearColor::White;
	};
	ANDROIDGAME2_API FPhotoSky PhotoSky(const FSunStage& Stage);
}

/**
 * The highscore: the SCORE = euros earned by killing (spending never lowers it; starting money and codes don't count).
 * Recorded whenever a game ends or a level is beaten, dying included; shown big in the main menu with the level it
 * reached. Plain C++, unit tested.
 */
struct ANDROIDGAME2_API FHighscore
{
	int32 Score = 0;
	int32 Level = 0; // the level being played when it was set
	bool IsSet() const { return Score > 0; }
	/** A game reached InScore at InLevel: true if that is a new highscore (then it is kept). */
	bool Offer(int32 InScore, int32 InLevel)
	{
		if (InScore > Score)
		{
			Score = InScore;
			Level = InLevel;
			return true;
		}
		return false;
	}
};

/** Cheat codes typed in the CODES menu (plain C++, unit tested). Case and spaces don't matter. */
namespace Codes
{
	enum class EKind : uint8
	{
		Unknown,
		Invincibility, // invincibility10: on/off; on lasts 10 minutes
		SkipTime,      // skipTime5 / skipTime8: the sun jumps ahead (Value = seconds)
		AddHealth,     // addHealth10<N>: N more health (and max health) for 10 minutes (Value = N)
		AddMoney,      // moneyadd10000: 10000 more euros (Value = euros)
		SkipDays,      // skipLevel<N> / skipDay<N>: N (whole number > 0) levels later, that level starts at once (Value = N)
	};
	struct FCode
	{
		EKind Kind = EKind::Unknown;
		float Value = 0.f;
	};
	/** How long timed codes last (seconds). */
	constexpr float Duration = 600.f;
	ANDROIDGAME2_API FCode Parse(const FString& Typed);
	/** skipDay never goes past this day. */
	constexpr int32 MaxDay = 99999;
	inline int32 DayAfterSkip(int32 Day, int32 Skip) { return int32(FMath::Clamp(int64(Day) + int64(Skip), int64(1), int64(MaxDay))); }
}
