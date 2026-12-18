#pragma once

#include "CoreMinimal.h"
#include "World/LakeTerrain.h"

/** Where and when enemies appear (pure logic, unit tested). Distances in metres, lake-local coordinates. */
namespace SpawnRules
{
	/** Never more than this many enemies alive at the same time. */
	constexpr int32 MaxAlive = 16;
	/** Enemies placed when a new game starts. */
	constexpr int32 InitialCount = 3;
	/** Seconds between reinforcements while below MaxAlive. */
	constexpr float Interval = 7.f;
	/** Minimum distance from the player for a spawn point. */
	constexpr float MinDistance = 110.f;

	/** How many enemies to spawn now (0 or 1), given how many are alive and the countdown state. */
	inline int32 HowManyToSpawn(int32 Alive, float TimeSinceLastSpawn)
	{
		return (Alive < MaxAlive && TimeSinceLastSpawn >= Interval) ? 1 : 0;
	}

	/**
	 * A spawn point inside the dense forest edge on the far side of the lake from the player, out of the
	 * player's view (not within ~55 degrees of where they look). Returns false if nothing suitable was found.
	 */
	ANDROIDGAME2_API bool ChooseSpawn(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, const FVector2D& PlayerForward, FRandomStream& Rng, FVector2D& OutXY);

	/** True if P is a valid spawn: inside the boundary but in the forest band, far enough and not in view. */
	ANDROIDGAME2_API bool IsValidSpawn(const FLakeTerrain& Terrain, const FVector2D& P, const FVector2D& PlayerXY, const FVector2D& PlayerForward);
}
