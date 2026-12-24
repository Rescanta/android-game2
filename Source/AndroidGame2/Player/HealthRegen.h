#pragma once

#include "CoreMinimal.h"

/**
 * Low health comes back slowly (plain C++, unit tested): 1 point every second while the player is below the intense
 * music's limit (MusicRules::IsLowHealth: Lake and Castle Defence, 30% of max health), until it is no longer.
 */
struct FLowHealthRegen
{
	static constexpr float PointsPerSecond = 1.f;

	/** Health to give back now: whole points, one at a time. */
	float Tick(float DeltaSeconds, bool bLowHealth)
	{
		if (!bLowHealth)
		{
			Points = 0.f;
			return 0.f;
		}
		Points += DeltaSeconds * PointsPerSecond;
		if (Points < 1.f)
		{
			return 0.f;
		}
		Points -= 1.f;
		return 1.f;
	}

private:
	float Points = 0.f;
};
