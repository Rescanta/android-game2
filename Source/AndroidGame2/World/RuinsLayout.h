#pragma once

#include "CoreMinimal.h"

/**
 * Pure-C++ layout of the SURVIVAL 2 map (built from the user's reference video 1000018201.mp4):
 * a shattered circular concrete colosseum / ruined stadium combat pit under a brooding stormy overcast sky.
 * All coordinates are in METRES, arena-centred at (0, 0), combat pit floor at GroundZ (0.5 m).
 */
namespace RuinsLayout
{
	/** Combat pit floor elevation (metres). */
	constexpr float GroundZ = 0.5f;
	/** Walkable circular arena radius (metres); invisible boundary stands at this radius. */
	constexpr float ArenaRadius = 35.f;
	/** Total terrain half-extent including rising rubble slopes and outer ruined perimeter (metres). */
	constexpr float WorldHalfM = 90.f;
	/** Drawn-shadow map half-extent (metres -> ~17 px/m at 2048). */
	constexpr float ShadowHalfM = 58.f;

	/** Player spawns at the centre of the dusty concrete pit facing +X (toward the dramatic cloud break). */
	inline FVector2D PlayerSpawnXY() { return FVector2D(0.f, 0.f); }
	constexpr float PlayerSpawnYawDeg = 0.f;

	/** True when (X, Y) metres lies inside the playable circular combat pit. */
	inline bool IsInsideArena(float X, float Y) { return X * X + Y * Y <= ArenaRadius * ArenaRadius; }

	/** Terrain elevation (metres): gently battle-scarred pit floor inside ArenaRadius, rising sharply into
	 *  jagged collapsed concrete rubble banks around the perimeter (R = 35..58 m). */
	ANDROIDGAME2_API float TerrainHeight(float X, float Y);

	/** Vertex blend weight (0 = cracked dusty concrete floor, 1 = steep high-contrast concrete rubble bank). */
	ANDROIDGAME2_API float TerrainRubbleWeight(float X, float Y);

	/** Medium tilted broken concrete cover slab inside the arena mid-ring (tactical cover vs thrown spears). */
	struct ANDROIDGAME2_API FCoverSlab
	{
		FVector2D XY = FVector2D::ZeroVector;
		float YawDeg = 0.f;
		float TiltDeg = 0.f;
		float LengthM = 3.2f;
		float WidthM = 1.6f;
		float HeightM = 1.8f;
	};
	ANDROIDGAME2_API TArray<FCoverSlab> CoverSlabs();
	ANDROIDGAME2_API bool IsClearOfCover(const FVector2D& XY, float ClearanceM = 2.8f);

	/** Towering broken vertical stadium pillar encircling the ruined pit. */
	struct ANDROIDGAME2_API FPillar
	{
		FVector2D XY = FVector2D::ZeroVector;
		float BaseZ = 0.f;
		float HeightM = 14.f;
		float WidthM = 1.4f;
		float YawDeg = 0.f;
		float LeanPitchDeg = 0.f;
		float LeanRollDeg = 0.f;
		int32 Variant = 0;
	};
	/** Inner broken colonnade ring (26 jagged pillars at R ~ 43 m). */
	ANDROIDGAME2_API TArray<FPillar> InnerRingPillars();
	/** Outer ruined monolith silhouette ring (18 taller shattered piers at R ~ 54 m). */
	ANDROIDGAME2_API TArray<FPillar> OuterRingPillars();

	/** Fractured horizontal concrete ring-beam spanning between inner pillars (with collapsed gaps & tilted drops). */
	struct ANDROIDGAME2_API FRingBeam
	{
		FVector StartM = FVector::ZeroVector;
		FVector EndM = FVector::ZeroVector;
		float ThicknessM = 1.1f;
		float HeightM = 1.25f;
	};
	ANDROIDGAME2_API TArray<FRingBeam> RingBeams();
}
