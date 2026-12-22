#pragma once

#include "CoreMinimal.h"

/**
 * Pure math layout of the Castle Defence map (no engine objects, unit tested).
 * All coordinates are in METRES, castle-centred at (0, 0), courtyard ground at GroundZ (0.5 m).
 *
 * Orientation:
 *  +X = North: THE OPEN SKY-VALLEY DEFENSE FRONT. Lowered crenellated Sky-Terrace overlooking a deep rocky cliff,
 *              forested alpine valley, mountain lake, and distant peaks — flying enemies approach from outside here
 *              with clear, unobstructed sightlines from the courtyard, terrace, ramparts and flanking watchtowers.
 *  -X = South: THE GRAND ROYAL KEEP & CITADEL (enterable vaulted Great Hall, portcullis gate, upper Keep Balcony,
 *              soaring central donjon with flanking royal-blue spired turrets).
 *  -Y = West, +Y = East: HIGH FORTIFIED CURTAIN WALLS with arcaded cloister galleries underneath, wide walkable
 *              rampart walkways above, mid-wall turrets, and sweeping stone staircases linking courtyard <-> ramparts.
 */
namespace CastleLayout
{
	/** Courtyard ground level (metres, matches FLakeTerrain::ArenaGround). */
	constexpr float GroundZ = 0.5f;
	/** Valley lake water surface far below the castle crag (metres). */
	constexpr float ValleyWaterZ = -17.5f;
	/** Total outside terrain half-extent (metres). */
	constexpr float WorldHalfM = 250.f;
	/** Half-extent of the crisp drawn-shadow map around the castle (metres -> ~15 px/m at 2048). */
	constexpr float ShadowHalfM = 66.f;

	/** Courtyard / fortress perimeter dimensions (metres from origin). */
	constexpr float WallWestY = -30.f;
	constexpr float WallEastY = 30.f;
	constexpr float WallSouthX = -30.f;
	constexpr float WallNorthX = 33.f;
	/** Curtain wall thickness and rampart deck height above GroundZ. */
	constexpr float WallThick = 3.2f;
	constexpr float RampartHeight = 5.4f;
	constexpr float RampartZ = GroundZ + RampartHeight; // 5.9 m
	/** North Open Sky-Terrace elevation above GroundZ (gentle rise for commanding valley sightlines). */
	constexpr float TerraceHeight = 1.5f;
	constexpr float TerraceZ = GroundZ + TerraceHeight; // 2.0 m
	constexpr float TerraceInnerX = 24.f;
	constexpr float TerraceOuterX = WallNorthX;         // 33.f
	constexpr float TerraceHalfY = 23.5f;

	/** Cloister arcade depth inside the East/West curtain walls (walkable sheltered arches). */
	constexpr float CloisterDepth = 4.6f;

	/** Four monumental corner bastion towers (centre XY, outer radius, total stone shaft height). */
	struct FTower
	{
		FVector2D Center;
		float Radius;
		float Height;     // stone drum height above GroundZ (spire rises higher still)
		bool bLookout;    // North bastion towers have an open upper sniper lookout deck above the rampart
	};
	constexpr float TowerRadius = 5.4f;
	constexpr float LookoutHeight = 9.6f; // upper sniper lookout deck above GroundZ (reached by stairs from rampart)
	inline TArray<FTower> CornerTowers()
	{
		return {
			{ FVector2D(WallNorthX, WallWestY), TowerRadius, 12.2f, true  }, // NW Bastion Lookout
			{ FVector2D(WallNorthX, WallEastY), TowerRadius, 12.2f, true  }, // NE Bastion Lookout
			{ FVector2D(WallSouthX, WallWestY), TowerRadius, 13.8f, false }, // SW Citadel Tower
			{ FVector2D(WallSouthX, WallEastY), TowerRadius, 13.8f, false }, // SE Citadel Tower
		};
	}

	/** Mid-wall projecting turrets on East and West curtain walls (add silhouette rhythm). */
	inline TArray<FVector2D> SideTurrets()
	{
		return {
			FVector2D(0.f, WallWestY - 2.6f),
			FVector2D(0.f, WallEastY + 2.6f),
		};
	}

	/** Central courtyard octagonal fountain plaza. */
	inline FVector2D FountainCenter() { return FVector2D(4.f, 0.f); }
	constexpr float FountainDaisRadius = 7.4f;
	constexpr float FountainBasinRadius = 4.3f;

	/** Royal Keep (South side: vaulted enterable Great Hall on ground, balcony at RampartZ, soaring Donjon above). */
	constexpr float KeepFrontX = -27.5f;
	constexpr float KeepBackX = -41.5f;
	constexpr float KeepHalfY = 15.5f;

	/** Four symmetrical lush garden beds in the courtyard (with grass, blossom trees & hydrangeas). */
	struct FGardenBed
	{
		float X0, X1, Y0, Y1;
		bool Contains(float X, float Y, float Margin = 0.f) const
		{
			return X >= X0 + Margin && X <= X1 - Margin && Y >= Y0 + Margin && Y <= Y1 - Margin;
		}
	};
	inline TArray<FGardenBed> GardenBeds()
	{
		return {
			{ -14.f, -4.f, -18.5f, -9.5f }, // SW garden
			{ -14.f, -4.f,   9.5f, 18.5f }, // SE garden
			{  11.f, 20.f, -18.5f, -9.5f }, // NW garden
			{  11.f, 20.f,   9.5f, 18.5f }, // NE garden
		};
	}
	bool IsGardenBed(float X, float Y, float Margin = 0.f);

	/** Walkable stair flight spec (every flight obeys MaxRiserM <= 0.30 m so players & future enemies climb smoothly). */
	struct FStairFlight
	{
		FVector2D StartXY; // bottom centre (metres)
		FVector2D EndXY;   // top centre (metres)
		float StartZ;      // metres
		float EndZ;        // metres
		float Width;       // metres
		int32 Steps;
		float RiserHeight() const { return Steps > 0 ? FMath::Abs(EndZ - StartZ) / Steps : 0.f; }
		float TreadDepth() const { return Steps > 0 ? FVector2D::Distance(StartXY, EndXY) / Steps : 0.f; }
		float SlopeDegrees() const
		{
			const float Run = FVector2D::Distance(StartXY, EndXY);
			return Run > 1e-3f ? FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(EndZ - StartZ), Run)) : 90.f;
		}
	};
	/** All climbable staircases in the castle (courtyard <-> ramparts, courtyard <-> North Sky-Terrace, ramparts <-> North Lookouts). */
	TArray<FStairFlight> Stairs();

	/** Four ornamental fire braziers around the central fountain plaza (plus 2 primary night-light fires). */
	inline TArray<FVector2D> BrazierSpots()
	{
		const FVector2D C = FountainCenter();
		return {
			C + FVector2D(-8.2f, -8.2f),
			C + FVector2D(-8.2f,  8.2f),
			C + FVector2D( 8.2f, -8.2f),
			C + FVector2D( 8.2f,  8.2f),
			FVector2D(TerraceOuterX - 2.2f, -11.f), // North Sky-Terrace left signal brazier
			FVector2D(TerraceOuterX - 2.2f,  11.f), // North Sky-Terrace right signal brazier
		};
	}
	inline TArray<FVector2D> PrimaryFirePlaces()
	{
		const FVector2D C = FountainCenter();
		return {
			C + FVector2D(-8.2f, -8.2f),
			C + FVector2D( 8.2f,  8.2f),
		};
	}

	/** Flat ground outside the Great Hall's back gate (the day-4 giant of CASTLE DEFENCE beats on the gate there). */
	inline bool InGateApron(float X, float Y) { return X >= KeepBackX - 7.5f && X <= KeepBackX && FMath::Abs(Y) <= 6.f; }

	/** Player spawn: south-central courtyard looking North across the fountain toward the open Sky-Terrace & alpine valley. */
	inline FVector2D PlayerSpawnXY() { return FVector2D(-16.f, 0.f); }
	constexpr float PlayerSpawnYawDeg = 0.f; // +X (North)

	/** Future flyer approach zone outside the open North valley front (metres). */
	constexpr float FlyerApproachMinX = 75.f;
	constexpr float FlyerApproachMaxX = 165.f;
	constexpr float FlyerApproachHalfY = 75.f;

	/** True if (X, Y) is inside the playable castle footprint (courtyard + keep hall + sky-terrace + ramparts). */
	bool IsInsideCastle(float X, float Y);
	/** Signed distance (metres) inside the playable outer castle perimeter; > 0 inside, < 0 outside. */
	float DistanceInsideCastle(float X, float Y);

	/**
	 * Outside crag & alpine valley terrain height (metres).
	 * Flat GroundZ on the castle plateau, plunging down a dramatic rocky crag directly outside the walls into
	 * rolling sunlit meadows, a mountain lake in the North valley, and rising foothills near the edges.
	 */
	float TerrainHeight(float X, float Y);
	/** Outside terrain vertex weights: R = cliff/shore gravel-rock, G = unused, B = dirt road / valley floor; 0 = emerald grass. */
	FLinearColor TerrainSurfaceWeights(float X, float Y);
	/** True when (X, Y) lies over the deep North valley mountain lake (outside the castle). */
	bool IsOverValleyLake(float X, float Y);
}
