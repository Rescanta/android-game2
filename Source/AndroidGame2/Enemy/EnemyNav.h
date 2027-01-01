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

	/** To stands on the pier's deck: to its end on the shore first, then along it (swimming, one ended up under the deck and stayed there). bOnDeck: already up there. */
	ANDROIDGAME2_API FVector2D PierWaypoint(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To, bool bOnDeck);
	/**
	 * Next point to walk towards on the way from From to To: always on land, round the lake. bMayWade (the enemies): when To itself is
	 * in the lake there is no dry way to it, so from the shore nearest to it (and from in the water) straight there, through the water. Body: how far its middle has to stay from walls (metres; 0 = an ordinary one).
	 */
	ANDROIDGAME2_API FVector2D NextWaypoint(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To, bool bMayWade = false, float Body = 0.f);
	/** The big castle across the lake stands in the straight ways there: round its walls to Next, or to a gate if To is inside. Body: as above. */
	ANDROIDGAME2_API FVector2D RoundLakeCastle(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To, const FVector2D& Next, float Body = 0.f);
	/** This close (radians round the lake) to a target in the water a walker leaves the path and goes in. */
	constexpr float WadeWithinRad = 0.12f;
}
