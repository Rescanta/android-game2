#pragma once

#include "CoreMinimal.h"

/**
 * Hidden landmines on the Lake map: walking onto the wooden pier (bridge) or standing on top of the brick house
 * triggers an immediate landmine explosion (instant kill unless invincible). Plain C++ rules, unit tested.
 */
namespace LandmineRules
{
	/** Explosion fireball, shrapnel and sound radius (cm). */
	constexpr float BlastRadiusCm = 650.f;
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
