#pragma once

#include "CoreMinimal.h"

/**
 * One LEVEL (called "day" in the code). No countdown any more: a level lasts until every enemy of its waves is killed
 * (FWaveRun). The sun makes a full circle every SunPeriod seconds and ends where it started. Plain C++, unit tested.
 */
struct ANDROIDGAME2_API FDayClock
{
	/** The sun goes round once in this many seconds (the old 7-minute level). */
	static constexpr float SunPeriod = 420.f;

	int32 Day = 1;
	/** Seconds since the level started. */
	float Time = 0.f;

	void Tick(float DeltaSeconds) { Time += FMath::Max(0.f, DeltaSeconds); }
	/** Jump ahead (codes skipTime5 / skipTime8: the sun moves on). */
	void Skip(float Seconds) { Time += FMath::Max(0.f, Seconds); }
	void StartDay(int32 InDay);
	/** 0 at the start of the sun's circle .. 1 at its end (then round again). */
	float Progress() const { return FMath::Fmod(Time / SunPeriod, 1.f); }
	float Elapsed() const { return Time; }
	/** "9:59". */
	static FString Format(float Seconds);
};

namespace DayRules
{
	/** Sun height above the horizon (degrees) through the day: starts at 48 going up to 70, down to a low 4-degree
	 *  evening sun, and back to 48. Never under the horizon (the grass and fog are unlit and would glow at night). */
	ANDROIDGAME2_API float SunElevation(float Progress);
	/** Sun compass direction (degrees) relative to where it starts: one full turn per day. */
	ANDROIDGAME2_API float SunAzimuth(float Progress);
	/** How bright the sun is (x the noon brightness): dimmer and warmer when low. */
	ANDROIDGAME2_API float SunBrightness(float Elevation);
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
