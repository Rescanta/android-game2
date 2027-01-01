#pragma once

#include "CoreMinimal.h"

/**
 * Money the player earns, in euros (plain C++, unit tested). The same in every mode (user, Dec 2026):
 *  - a kill pays 100 x the enemy's max health / ReferenceHealth (the health of Castle Defence's wave-1 small-winged
 *    flyer, 200), so a 200-health enemy pays 100, a 40-health one 20, a 2000-health giant 1000;
 *  - an ASSIST (the player hurt it, however little, but an ally or something else finished it) pays the same minus
 *    AssistPenalty (50);
 *  - an enemy the player never touched pays nothing.
 */
namespace Rewards
{
	/** Euros for a kill of an enemy with ReferenceHealth max health. */
	constexpr int32 EurosPerKill = 100;
	/** CastleSurvivalRules::SmallBaseHealth: the wave-1 small-winged flyer. */
	constexpr float ReferenceHealth = 200.f;
	constexpr int32 AssistPenalty = 50;
	/** A hit on a head hitbox does this many times the damage. */
	constexpr float HeadshotMultiplier = 2.5f;

	inline int32 EurosForKill(float MaxHealth)
	{
		return FMath::Max(0, FMath::RoundToInt(float(EurosPerKill) * FMath::Max(MaxHealth, 0.f) / ReferenceHealth));
	}
	inline int32 EurosForAssist(float MaxHealth) { return FMath::Max(0, EurosForKill(MaxHealth) - AssistPenalty); }
	/** What a dead enemy pays: bKilledByPlayer = the player's blow finished it; bHurtByPlayer = the player hit it. */
	inline int32 Payout(float MaxHealth, bool bKilledByPlayer, bool bHurtByPlayer)
	{
		return bKilledByPlayer ? EurosForKill(MaxHealth) : bHurtByPlayer ? EurosForAssist(MaxHealth) : 0;
	}

	/** "+100 €" floating up from a creature that was just killed. */
	/** Payout with the MONEY GAINED the player chose (FGameSettings::MoneyScale). */
	inline int32 Scaled(int32 Pay, float MoneyScale) { return FMath::RoundToInt(Pay * MoneyScale); }

	struct FKillPopup
	{
		static constexpr float Life = 1.6f;
		FVector Where = FVector::ZeroVector; // above the creature's head (cm)
		int32 Euros = 0;
		bool bHeadshot = false; // "HEADSHOT!" over the euros
		bool bPoints = false;   // points instead of euros (GRAND CASTLE's survival)
		int32 Health = 0;       // "+6 HEALTH" under them (there too)
		float Age = 0.f;
		/** It rises (cm) and fades out over its life. */
		float Rise() const { return 140.f * FMath::Min(Age / Life, 1.f); }
		float Alpha() const { return Age < Life * 0.6f ? 1.f : FMath::Clamp((Life - Age) / (Life * 0.4f), 0.f, 1.f); }
		bool IsDone() const { return Age >= Life; }
		FString Label() const { return FString::Printf(TEXT("+%d"), Euros) + (bPoints ? TEXT("") : TEXT(" \u20AC")); }
		static const TCHAR* HeadshotLabel() { return TEXT("HEADSHOT!"); }
	};
}
