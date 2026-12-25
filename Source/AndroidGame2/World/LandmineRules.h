#pragma once

#include "CoreMinimal.h"

/**
 * Hidden landmines on the Lake map: walking onto the wooden pier (bridge) or standing on top of the brick house
 * triggers an immediate landmine explosion (instant kill unless invincible). Plain C++ rules, unit tested.
 */
namespace LandmineRules
{
	/** Explosion fireball, shrapnel and sound radius (cm). */
	constexpr float BlastRadiusCm = 1100.f;
	/**
	 * The mine goes off right under the player, whose eyes are then INSIDE the fireball (its far side isn't drawn, so it was
	 * hardly seen): so balls of fire also burst in rings all round, clear of the eyes, whichever way the player looks.
	 */
	struct FFireRing
	{
		int32 Count;
		float DistanceCm, RadiusCm, DelaySeconds;
	};
	constexpr FFireRing FireRings[] = { { 7, 420.f, 170.f, 0.f }, { 9, 800.f, 290.f, 0.12f } };
	/** Each fire of a ring is a clump of this many smaller balls. */
	constexpr int32 BallsPerFire = 7;
	constexpr int32 TotalBalls()
	{
		int32 N = 0;
		for (const FFireRing& Ring : FireRings)
		{
			N += Ring.Count * BallsPerFire;
		}
		return N;
	}
	/** A ball's colour over its life (T 0..1): yellow-hot, orange, deep red, black smoke. */
	inline FLinearColor FireColor(float T)
	{
		const FLinearColor Hot(4.f, 2.f, 0.3f), Orange(2.2f, 0.55f, 0.06f), Red(0.6f, 0.06f, 0.01f), Smoke(0.02f, 0.017f, 0.015f);
		return T < 0.25f ? FMath::Lerp(Hot, Orange, FMath::Max(0.f, T) / 0.25f)
			: T < 0.5f ? FMath::Lerp(Orange, Red, (T - 0.25f) / 0.25f)
			: FMath::Lerp(Red, Smoke, FMath::Min(1.f, (T - 0.5f) / 0.15f));
	}
	/** Its size over its life (share of full): bursts out at once, stays, then shrinks away (opaque, it can't fade). */
	inline float FireSize(float T)
	{
		return T <= 0.f || T >= 1.f ? 0.f : (1.f - FMath::Exp(-T * 18.f)) * (T < 0.6f ? 1.f : (1.f - T) / 0.4f);
	}
	/** A sheet of fire over the whole screen as it goes off, fading this fast (seconds). */
	constexpr float FlashSeconds = 0.45f;
	/** How hard the view shakes (FViewShake, 0..1). */
	constexpr float Shake = 1.f;
	/** After a blast (only survivable with invincibility) wait this long before detonating again. */
	constexpr float RearmSeconds = 2.f;

	inline bool ShouldDetonate(bool bOnPier, bool bOnHouseRoof)
	{
		return bOnPier || bOnHouseRoof;
	}

	/** Watches whether the player is on a mined zone: Tick returns true on the frame the mine explodes. */
	struct FWatch
	{
		float Cooldown = 0.f;
		bool Tick(float DeltaSeconds, bool bTriggered)
		{
			Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
			if (!bTriggered || Cooldown > 0.f)
			{
				return false;
			}
			Cooldown = RearmSeconds;
			return true;
		}
	};
}
