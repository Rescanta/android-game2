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
 * The Google Play version's lock: every Lake mission is free; EXTRAS (all other modes) isn't even in the main menu until Lake
 * mission 4 is beaten. Then it appears, locked, and opens by itself 21 days later, or at once with one payment. The user's own phone build has no lock. Plain C++, unit tested (Tests/DayLockTests.cpp).
 */
namespace DayLock
{
	/** ULakeSaveGame::LastOpenDay is this once the wait is over (also the 41-day one of older versions). */
	inline constexpr int32 WaitedOut = 1000000;
	/** Beating this Lake mission starts the wait; when it is over EXTRAS is open without paying. */
	inline constexpr int32 WaitMission = 4;
	inline constexpr int32 WaitDays = 21;
	/** The one-time product in Play Console (must have exactly this id). */
	inline constexpr const TCHAR* ProductId = TEXT("full_game");
	/** The buy button. Price = what Google Play told, in the player's own currency; not known (yet) = no price at all: it differs
	 *  by country, so a made-up one could be wrong. */
	inline FString BuyLabel(const FString& Price)
	{
		return Price.IsEmpty() ? FString(TEXT("UNLOCK EXTRAS")) : FString::Printf(TEXT("UNLOCK EXTRAS  -  %s"), *Price);
	}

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
		/** Paid: open for good. */
		bool bOwned = false;
		/** The wait is over: open for good. */
		bool bWaited = false;
		/** When the wait began (UTC, the phone's clock); 0 = it isn't running. */
		FDateTime WaitStart = FDateTime(0);

		static FState FromSave(bool bOwned, bool bReviewer, int32 LastOpenDay, FDateTime WaitStart = FDateTime(0))
		{
			FState S;
			S.bOwned = bOwned;
			S.bReviewer = bReviewer;
			S.bWaited = LastOpenDay >= WaitedOut;
			S.WaitStart = S.bWaited ? FDateTime(0) : WaitStart;
			return S;
		}

		bool IsOpen() const { return bOwned || bReviewer || bWaited; }
		bool IsWaiting() const { return !bWaited && WaitStart.GetTicks() > 0; }
		/** EXTRAS is in the main menu: open, or the wait has begun (so payment is offered only from then on). */
		bool IsShown() const { return IsOpen() || IsWaiting(); }

		/** Starts the wait once mission WaitMission has been beaten (never again after that). True = it began now. */
		bool BeginWait(int32 MissionsBeaten, FDateTime Now)
		{
			if (MissionsBeaten < WaitMission || bWaited || IsWaiting())
			{
				return false;
			}
			WaitStart = Now;
			return true;
		}

		/** True = something changed that must be saved: the wait is over, or the clock was turned back (it starts again from now,
		 *  or it could last for years). */
		bool Update(FDateTime Now)
		{
			if (!IsWaiting())
			{
				return false;
			}
			if (Now < WaitStart)
			{
				WaitStart = Now;
				return true;
			}
			if (Now - WaitStart < FTimespan::FromDays(WaitDays))
			{
				return false;
			}
			bWaited = true;
			WaitStart = FDateTime(0);
			return true;
		}

		FTimespan TimeLeft(FDateTime Now) const
		{
			return IsWaiting() ? FMath::Max(FTimespan::Zero(), WaitStart + FTimespan::FromDays(WaitDays) - Now) : FTimespan::Zero();
		}
	};

	/** "13 days 05:12:33", "1 day 00:00:01", "05:12:33": whole seconds, rounded up. */
	inline FString FormatLeft(FTimespan Left)
	{
		const int64 Seconds = FMath::Max<int64>(0, (Left.GetTicks() + ETimespan::TicksPerSecond - 1) / ETimespan::TicksPerSecond);
		const int32 Days = int32(Seconds / 86400), Rest = int32(Seconds % 86400);
		const FString Clock = FString::Printf(TEXT("%02d:%02d:%02d"), Rest / 3600, Rest / 60 % 60, Rest % 60);
		return Days == 0 ? Clock : FString::Printf(TEXT("%d %s %s"), Days, Days == 1 ? TEXT("day") : TEXT("days"), *Clock);
	}
}
