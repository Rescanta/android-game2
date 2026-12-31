#pragma once

#include "CoreMinimal.h"

struct FLakeTerrain;

/** The Lake map from straight above, painted from the map's own numbers (no picture asset): lake, grass, footpaths, the fog round it.
 *  North (+X) is up, east (+Y) to the right. The buildings and trees are drawn over it (AFPSHUD::DrawMines). */
namespace LakePlan
{
	/** What it shows: X, Y in metres (the walkable map and a strip of the fog round it). */
	ANDROIDGAME2_API FBox2D Extent(const FLakeTerrain& Terrain);
	constexpr float PixelsPerMetre = 2.f;
	/** Row by row from the north-west corner. */
	ANDROIDGAME2_API TArray<FColor> Paint(const FLakeTerrain& Terrain, FIntPoint& OutSize);
}
