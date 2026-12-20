#pragma once

#include "CoreMinimal.h"

/** Money the player earns, in euros (plain C++, unit tested). */
namespace Rewards
{
	constexpr int32 EurosPerKill = 100;
	/** A hit on a head hitbox does this many times the damage. */
	constexpr float HeadshotMultiplier = 2.5f;

	inline int32 EurosForKills(int32 Kills) { return FMath::Max(0, Kills) * EurosPerKill; }

	/** "+100 €" floating up from a creature that was just killed. */
	struct FKillPopup
	{
		static constexpr float Life = 1.6f;
		FVector Where = FVector::ZeroVector; // above the creature's head (cm)
		int32 Euros = 0;
		bool bHeadshot = false; // "HEADSHOT!" over the euros
		float Age = 0.f;
		/** It rises (cm) and fades out over its life. */
		float Rise() const { return 140.f * FMath::Min(Age / Life, 1.f); }
		float Alpha() const { return Age < Life * 0.6f ? 1.f : FMath::Clamp((Life - Age) / (Life * 0.4f), 0.f, 1.f); }
		bool IsDone() const { return Age >= Life; }
		FString Label() const { return FString::Printf(TEXT("+%d \u20AC"), Euros); }
		static const TCHAR* HeadshotLabel() { return TEXT("HEADSHOT!"); }
	};
}
