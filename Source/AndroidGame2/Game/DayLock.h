#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/SecureHash.h"

/** 1 only in the Google Play build (AndroidGame2Store.Target.cs, tools/build-aab.sh). */
#ifndef GUNS_STORE_BUILD
#define GUNS_STORE_BUILD 0
#endif

/**
 * The Google Play version's lock: Lake days 1-10 are free; the last two days AND the main menu's EXTRAS open together,
 * for good, after ONE long wait (counted from beating day 10) or at once with one payment (possible any time). The user's own
 * phone build has no lock. Plain C++, unit tested (Tests/DayLockTests.cpp).
 */
namespace DayLock
{
	inline constexpr int32 FreeDays = 10;
	/** FState::LastOpenDay once the wait is over: every day and EXTRAS are open. */
	inline constexpr int32 AllDays = 1000000;
	/** The one-time product in Play Console (must have exactly this id). */
	inline constexpr const TCHAR* ProductId = TEXT("full_game");
	/** The buy button. Price = what Google Play told, in the player's own currency; not known (yet) = no price at all: it differs
	 *  by country, so a made-up one could be wrong. */
	inline FString BuyLabel(const FString& Price)
	{
		return Price.IsEmpty() ? FString(TEXT("UNLOCK EVERYTHING")) : FString::Printf(TEXT("UNLOCK EVERYTHING  -  %s"), *Price);
	}

	inline FTimespan WaitTime() { return FTimespan(41, 0, 0, 0); }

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

	/** The fingerprint of the code for Google's app reviewers, who must reach everything without paying (PRIVACY > REVIEW CODE).
	 *  The code itself is only in ~/.android-keys/guns-and-monsters/review-code.txt and in Play Console, never in git. */
	inline constexpr const TCHAR* ReviewCodeHash = TEXT("334ED2028439D386ACA03CCF16CF76AB73526516");

	/** Case and spaces don't matter. */
	inline FString HashReviewCode(const FString& Typed)
	{
		const FTCHARToUTF8 Bytes(*(TEXT("guns-review:") + Typed.Replace(TEXT(" "), TEXT("")).ToLower()));
		return FSHA1::HashBuffer(Bytes.Get(), Bytes.Length()).ToString();
	}
	inline bool IsReviewCode(const FString& Typed) { return HashReviewCode(Typed) == ReviewCodeHash; }

	struct FState
	{
		/** The reviewers' code was typed: everything is open. Apart from bOwned, which Google Play's answer overwrites. */
		bool bReviewer = false;
		/** Paid: everything is open for good. */
		bool bOwned = false;
		/** The last day open without paying. */
		int32 LastOpenDay = FreeDays;
		/** When the wait for day LastOpenDay + 1 began (UTC; 0 ticks = not begun). */
		FDateTime WaitStart = FDateTime(0);

		/** What the save file holds. A wait begun by a version with fewer free days doesn't count: it starts with beating day 10. */
		static FState FromSave(bool bOwned, int32 LastOpenDay, const FDateTime& WaitStart)
		{
			FState S;
			S.bOwned = bOwned;
			S.LastOpenDay = FMath::Max(LastOpenDay, FreeDays);
			S.WaitStart = LastOpenDay < FreeDays ? FDateTime(0) : WaitStart;
			return S;
		}

		/** The paid part of EXTRAS: paid for, or the wait is over (they need beaten days too, UnlockRules). */
		bool IsPaidFor() const { return bOwned || bReviewer; }
		bool AreExtrasPaidFor() const { return IsPaidFor() || LastOpenDay >= AllDays; }
		bool IsOpen(int32 Day) const { return IsPaidFor() || Day <= LastOpenDay; }
		int32 NextLockedDay() const { return LastOpenDay + 1; }
		bool IsWaiting() const { return !IsPaidFor() && WaitStart.GetTicks() > 0; }

		/** Day was beaten: starts the wait if the next one is locked, unless it runs already. */
		bool BeginWait(int32 BeatenDay, const FDateTime& Now)
		{
			if (IsPaidFor() || IsWaiting() || BeatenDay < LastOpenDay)
			{
				return false;
			}
			WaitStart = Now;
			return true;
		}

		/** Opens all days once the wait is over. True if something changed (save it). */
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
			LastOpenDay = AllDays;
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

	/** "41 days 00:00:00". */
	inline FString FormatLeft(const FTimespan& Left)
	{
		const int32 Days = Left.GetDays();
		return FString::Printf(TEXT("%d %s %02d:%02d:%02d"), Days, Days == 1 ? TEXT("day") : TEXT("days"), Left.GetHours(), Left.GetMinutes(), Left.GetSeconds());
	}
}
