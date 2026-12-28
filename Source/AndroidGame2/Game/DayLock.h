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
 * The Google Play version's lock: every Lake mission is free; EXTRAS (all other modes) is paid content, opened for good with one
 * payment. The user's own phone build has no lock. Plain C++, unit tested (Tests/DayLockTests.cpp).
 */
namespace DayLock
{
	/** Older versions opened everything after a 41-day wait too: ULakeSaveGame::LastOpenDay is this once it was over. */
	inline constexpr int32 WaitedOut = 1000000;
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
		/** Waited for in an older version: stays open. */
		bool bWaited = false;

		static FState FromSave(bool bOwned, bool bReviewer, int32 LastOpenDay)
		{
			FState S;
			S.bOwned = bOwned;
			S.bReviewer = bReviewer;
			S.bWaited = LastOpenDay >= WaitedOut;
			return S;
		}

		bool IsOpen() const { return bOwned || bReviewer || bWaited; }
	};
}
