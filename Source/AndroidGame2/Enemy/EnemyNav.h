#pragma once

#include "CoreMinimal.h"
#include "World/LakeTerrain.h"

/**
 * Navigation for the creatures without a navmesh: they can't swim, so when the straight line to the player
 * crosses the lake they follow the footpath around it (the shorter way round). Metres, lake-local.
 */
namespace EnemyNav
{
	/** True if the straight segment A->B stays on land (samples every ~3 m). */
	ANDROIDGAME2_API bool IsDryLine(const FLakeTerrain& Terrain, const FVector2D& A, const FVector2D& B);

	/** Lake-relative angle of a point (same parameterisation as FLakeTerrain::ShorePoint). */
	ANDROIDGAME2_API float AngleOf(const FLakeTerrain& Terrain, const FVector2D& P);

	/** Next point to walk towards on the way from From to To. */
	ANDROIDGAME2_API FVector2D NextWaypoint(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To);
}
