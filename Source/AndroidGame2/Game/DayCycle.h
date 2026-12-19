#pragma once

#include "CoreMinimal.h"

/**
 * One LEVEL (called "day" in the code) counts down: levels 1-3 last 7 minutes, level 4 and every one after it 10
 * minutes. The sun makes a full circle in that time and ends where it started. With 2
 * minutes left no more creatures come: every one left must be killed before the clock runs out, or it is a defeat.
 * Plain C++, unit tested.
 */
struct ANDROIDGAME2_API FDayClock
{
	/** Levels before LongFrom last FirstLength seconds, from LongFrom on LongLength (never more). */
	static constexpr float FirstLength = 420.f;
	static constexpr float LongLength = 600.f;
	static constexpr int32 LongFrom = 4;
	static float LengthOf(int32 InDay) { return InDay >= LongFrom ? LongLength : FirstLength; }
	/** Seconds left when the spawning stops (the "kill them all" part). */
	static constexpr float FinalPhase = 120.f;

	int32 Day = 1;
	float TimeLeft = FirstLength;
	/** This level's whole length (LengthOf(Day)). */
	float Length = FirstLength;

	/** Count down; true once when the day runs out. */
	bool Tick(float DeltaSeconds);
	/** Jump ahead (codes skipTime5 / skipTime8). Never past the end. */
	void Skip(float Seconds);
	void StartDay(int32 InDay);
	bool IsOver() const { return TimeLeft <= 0.f; }
	bool IsFinalPhase() const { return TimeLeft <= FinalPhase; }
	/** 0 at the start of the day .. 1 at its end. */
	float Progress() const { return FMath::Clamp(1.f - TimeLeft / Length, 0.f, 1.f); }
	float Elapsed() const { return Length - TimeLeft; }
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
 * The highscore: the highest level beaten (more kills win a tie). Only recorded when a level is beaten; shown big in the
 * main menu. Plain C++, unit tested.
 */
struct ANDROIDGAME2_API FHighscore
{
	int32 Level = 0; // 0 = none yet
	int32 Kills = 0;
	bool IsSet() const { return Level > 0; }
	/** Level LevelBeaten was just beaten with Kills kills so far: true if that is a new highscore (then it is kept). */
	bool Offer(int32 LevelBeaten, int32 InKills)
	{
		if (LevelBeaten > Level || (LevelBeaten == Level && InKills > Kills))
		{
			Level = LevelBeaten;
			Kills = InKills;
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
		SkipTime,      // skipTime5 / skipTime8: the clock and the sun jump ahead (Value = seconds)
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
