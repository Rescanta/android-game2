#pragma once

#include "CoreMinimal.h"

/**
 * Low health comes back slowly (plain C++, unit tested): 1 point every second while the player is below the intense
 * music's limit (MusicRules::IsLowHealth: Lake and Castle Defence, 30% of max health), until it is no longer.
 * With the special item instinct it comes back all the time, faster while it isn't low (InstinctRules).
 */
struct FLowHealthRegen
{
	static constexpr float PointsPerSecond = 1.f;

	/** Health to give back now, in whole points. */
	float Tick(float DeltaSeconds, bool bActive, float PerSecond = PointsPerSecond)
	{
		if (!bActive)
		{
			Points = 0.f;
			return 0.f;
		}
		Points += DeltaSeconds * PerSecond;
		const float Whole = FMath::FloorToFloat(Points);
		Points -= Whole;
		return Whole;
	}

private:
	float Points = 0.f;
};
