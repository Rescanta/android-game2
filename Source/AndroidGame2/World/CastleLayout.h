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
 *
 * THREE STOREYS: all of the above is the TOP storey (GroundZ), where the fight is. Below it (LakeWorldCastleLower.cpp):
 *  MidZ (6.5 m down): the knights' hall under the keep and the courtyard's south half, a gallery along each long wall.
 *  LowZ (13 m down): the vaulted cellar under the keep and, south of it (the side away from the flyers), the CLOSED
 *  YARD, open to the sky, with a wing of rooms and arcades round it on every storey; the wings' roofs are a terrace on
 *  the top storey's level (outside the Great Hall's back gate). The main gate at the very south is shut.
 */
namespace CastleLayout
{
	/** Courtyard ground level (metres, matches FLakeTerrain::ArenaGround). */
	constexpr float GroundZ = 0.5f;
	/** The two storeys under the courtyard: their floors (metres). LowZ is also the closed yard's ground. */
	constexpr float StoreyHeight = 6.5f;
	constexpr float MidZ = GroundZ - StoreyHeight;      // -6.0 m
	constexpr float LowZ = GroundZ - 2.f * StoreyHeight; // -12.5 m
	/** Top of the crag at the foot of the outer walls, and the valley floor's lake far below it (metres): thrown off the
	 *  top storey one falls some 60 m. */
	constexpr float CragTopZ = LowZ - 0.6f;
	constexpr float ValleyWaterZ = -46.f;
	/** How deep the foundations reach into the crag. */
	constexpr float FoundationZ = -54.f;
	/** Total outside terrain half-extent (metres). */
	constexpr float WorldHalfM = 250.f;
	/** Middle (X; Y = 0) and half-extent of the crisp drawn-shadow map around the castle (metres -> ~15 px/m at 2048). */
	constexpr float ShadowCenterX = -29.f;
	constexpr float ShadowHalfM = 70.f;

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

	// ----- the lower storeys and the ward round the closed yard (south of the keep) -----
	/** Long outer walls (both storeys, all the way from the ward to the north block): inner and outer face |Y|. */
	constexpr float OuterInY = 28.6f;
	constexpr float OuterOutY = 31.6f;
	/** The ward's south wall: outer and inner face X. */
	constexpr float WardSouthX = -95.f;
	constexpr float WardInX = -92.6f;
	/** The closed yard, open to the sky. */
	constexpr float YardX0 = -84.f;
	constexpr float YardX1 = -53.f;
	constexpr float YardHalfY = 21.f;
	inline bool InYard(float X, float Y, float Margin = 0.f) { return X > YardX0 + Margin && X < YardX1 - Margin && FMath::Abs(Y) < YardHalfY - Margin; }
	/** Wall between the rooms under the keep and the ward's north wing (openings at Y = 0, +-10.5, +-21). */
	constexpr float PartX0 = -43.3f;
	constexpr float PartX1 = -41.7f;
	struct FOpening { float Y; float Width; };
	inline TArray<FOpening> PartOpenings() { return { { -21.f, 5.f }, { -10.5f, 4.4f }, { 0.f, 6.f }, { 10.5f, 4.4f }, { 21.f, 5.f } }; }
	/** Solid rock under the middle of the courtyard: the knights' hall (mid storey) ends at MidCoreX, with a gallery on
	 *  each side of the rock (|Y| > MidCoreHalfY) up to MidNorthX; the cellar (low storey) ends at LowCoreX. */
	constexpr float MidCoreX = -8.f;
	constexpr float MidCoreHalfY = 17.f;
	constexpr float MidNorthX = 22.f;
	constexpr float LowCoreX = -20.f;
	/** Yard arcades: bays along the W / E sides (X) and the N / S sides (Y). */
	constexpr int32 YardBaysX = 6;
	constexpr int32 YardBaysY = 8;
	inline float YardBayX(int32 i) { return FMath::Lerp(YardX0, YardX1, (i + 0.5f) / YardBaysX); }
	inline float YardBayY(int32 i) { return FMath::Lerp(-YardHalfY, YardHalfY, (i + 0.5f) / YardBaysY); }
	/** Round towers at the ward's south corners (stone up to Height above GroundZ, then a spire). */
	inline TArray<FTower> WardTowers()
	{
		return { { FVector2D(-94.f, -31.f), 4.8f, 8.2f, false }, { FVector2D(-94.f, 31.f), 4.8f, 8.2f, false } };
	}
	/** Stairwells: holes in the courtyard / roof floor (bTop) or in the mid storey's floor. */
	struct FStairHole { float X0, X1, Y0, Y1; bool bTop; };
	inline TArray<FStairHole> StairHoles()
	{
		TArray<FStairHole> Out;
		for (const float S : { -1.f, 1.f })
		{
			auto Add = [&](float X0, float X1, float A, bool bTop) { Out.Add({ X0, X1, S < 0.f ? -OuterInY : A, S < 0.f ? -A : OuterInY, bTop }); };
			Add(8.3f, 18.5f, 25.9f, true);     // cloister -> mid gallery
			Add(-62.7f, -52.5f, 25.6f, true);  // mid -> roof terrace
			Add(-78.2f, -68.f, 25.6f, false);  // yard storey -> mid
		}
		return Out;
	}
	/** The castle's floor right under a point (metres; Z = feet, or anything above that floor): the courtyard / roof
	 *  level, the mid storey, the yard storey; the crag outside. */
	float FloorBelow(float X, float Y, float Z);

	/** Two lawns with a tree in the closed yard, and the well between them. */
	inline FVector2D YardWell() { return FVector2D(-68.5f, 0.f); }

	/** Four symmetrical lush garden beds in the courtyard (with grass, blossom trees & mossy boulders). */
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
	inline TArray<FGardenBed> YardBeds() { return { { -76.f, -61.f, -15.5f, -8.f }, { -76.f, -61.f, 8.f, 15.5f } }; }
	/** On a lawn: the courtyard's garden beds or the closed yard's. */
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
		bool bLower = false; // one of the lower storeys' flights
		float RiserHeight() const { return Steps > 0 ? FMath::Abs(EndZ - StartZ) / Steps : 0.f; }
		float TreadDepth() const { return Steps > 0 ? FVector2D::Distance(StartXY, EndXY) / Steps : 0.f; }
		float SlopeDegrees() const
		{
			const float Run = FVector2D::Distance(StartXY, EndXY);
			return Run > 1e-3f ? FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(EndZ - StartZ), Run)) : 90.f;
		}
	};
	/** All climbable staircases in the castle (courtyard <-> ramparts, courtyard <-> North Sky-Terrace, ramparts <-> North
	 *  Lookouts; then the lower storeys' (bLower): cloister <-> mid gallery, south rampart <-> roof terrace, yard storey <->
	 *  mid storey <-> roof terrace). */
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
	 * Inside: the castle's top floor (GroundZ), in the closed yard its ground (LowZ). Outside the crag starts at the foot
	 * of the 3-storey walls and plunges into a valley ~46 m below the courtyard, with a mountain lake in the North
	 * and rising foothills near the edges; a road leads up to the main gate in the South.
	 */
	float TerrainHeight(float X, float Y);
	/** Outside terrain vertex weights: R = cliff/shore gravel-rock, G = unused, B = dirt road / valley floor; 0 = emerald grass. */
	FLinearColor TerrainSurfaceWeights(float X, float Y);
	/** True when (X, Y) lies over the deep North valley mountain lake (outside the castle). */
	bool IsOverValleyLake(float X, float Y);
}
