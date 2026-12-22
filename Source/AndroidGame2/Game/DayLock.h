#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

/** 1 only in the Google Play build (AndroidGame2Store.Target.cs, tools/build-aab.sh). */
#ifndef GUNS_STORE_BUILD
#define GUNS_STORE_BUILD 0
#endif

/**
 * The Google Play version's day lock: Lake days 1-3 are free, every later one opens after a long wait (one wait per
 * day, counted from beating the day before it) or for good, all of them at once, with one payment. The user's own
 * phone build has no lock. Plain C++, unit tested (Tests/DayLockTests.cpp).
 */
namespace DayLock
{
	inline constexpr int32 FreeDays = 3;
	/** The one-time product in Play Console (must have exactly this id). */
	inline constexpr const TCHAR* ProductId = TEXT("full_game");
	/** Shown until Google Play tells the real price in the player's own currency. */
	inline constexpr const TCHAR* FallbackPrice = TEXT("0.99 \u20AC");

	inline FTimespan WaitTime() { return FTimespan(40, 23, 59, 59); }

	/** The store version (locks on, cheat codes off). Development builds can try it with -storebuild. */
	inline bool IsStoreBuild()
	{
#if GUNS_STORE_BUILD
		return true;
#elif !UE_BUILD_SHIPPING
		static const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("storebuild"));
		return bAsked;
#else
		return false;
#endif
	}

	struct FState
	{
		/** Paid: everything is open for good. */
		bool bOwned = false;
		/** The last day open without paying. */
		int32 LastOpenDay = FreeDays;
		/** When the wait for day LastOpenDay + 1 began (UTC; 0 ticks = not begun). */
		FDateTime WaitStart = FDateTime(0);

		bool IsOpen(int32 Day) const { return bOwned || Day <= LastOpenDay; }
		int32 NextLockedDay() const { return LastOpenDay + 1; }
		bool IsWaiting() const { return !bOwned && WaitStart.GetTicks() > 0; }

		/** Day was beaten (or a locked day was opened): starts the wait for the next one, unless it runs already. */
		bool BeginWait(int32 BeatenDay, const FDateTime& Now)
		{
			if (bOwned || IsWaiting() || BeatenDay < LastOpenDay)
			{
				return false;
			}
			WaitStart = Now;
			return true;
		}

		/** Opens the next day once the wait is over. True if something changed (save it). */
		bool Update(const FDateTime& Now)
		{
			if (!IsWaiting())
			{
				return false;
			}
			if (Now < WaitStart)
			{
				WaitStart = Now; // the phone's clock was turned back: never wait longer than the full time
				return true;
			}
			if (Now - WaitStart < WaitTime())
			{
				return false;
			}
			++LastOpenDay;
			WaitStart = FDateTime(0);
			return true;
		}

		FTimespan TimeLeft(const FDateTime& Now) const
		{
			if (!IsWaiting())
			{
				return WaitTime();
			}
			return FMath::Clamp(WaitTime() - (Now - WaitStart), FTimespan::Zero(), WaitTime());
		}
	};

	/** "40 days 23:59:59". */
	inline FString FormatLeft(const FTimespan& Left)
	{
		const int32 Days = Left.GetDays();
		return FString::Printf(TEXT("%d %s %02d:%02d:%02d"), Days, Days == 1 ? TEXT("day") : TEXT("days"), Left.GetHours(), Left.GetMinutes(), Left.GetSeconds());
	}
}
