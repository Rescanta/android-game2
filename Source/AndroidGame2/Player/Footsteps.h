#pragma once

#include "CoreMinimal.h"

/** Footstep sounds, synthesised in code (the project has no sound assets): one kind per surface. Plain C++, tested. */
namespace Footsteps
{
	enum class ESurface : uint8
	{
		Grass, // soft swish of blades
		Floor, // hard knock: house floors, the pier, planks, stones, walls
		Dirt,  // gritty crunch: footpath, shore gravel, forest floor
		Ruins, // Survival 2 dusty stone pit: warm soft cushioned boot step + gentle sandy brush
		Count
	};

	constexpr int32 SampleRate = 22050;
	constexpr int32 Variants = 4; // each kind has a few takes, so steps don't sound like a loop

	/** One step on Surface (16-bit mono PCM at SampleRate). Same Variant -> same sound. */
	ANDROIDGAME2_API TArray<int16> Synthesize(ESurface Surface, int32 Variant);

	/** Surface under the feet. bTerrain: standing on the ground mesh, with its SurfaceWeights there (R: shore sand and
	 *  gravel, B: paths and forest floor; neither = grass). Anything else (house, pier, walls...) is a hard floor. */
	ANDROIDGAME2_API ESurface SurfaceFor(bool bTerrain, const FLinearColor& TerrainWeights);

	/** Walking distance (cm) between two steps at a run. */
	constexpr float StrideCm = 190.f;
}
