#pragma once

#include "CoreMinimal.h"

/**
 * Pure-C++ master architecture for SURVIVAL -> BIG CASTLE (Complete Floor 1: all 4 quarters = 14,400 m^2).
 *
 * Built on a clean 120 x 120 m Floor 1 grid ([-60..+60] x [-60..+60] m, 6.0 m storey height) with four
 * 3,600 m^2 quarters seamlessly interconnected and 4 grand corner Bastion Towers + 4 Floor-2 switchback
 * stairwells ready for Floor 2+ (Z >= 6.0 m) in future prompts.
 *
 * All coordinates are in METRES relative to ALakeWorld's actor origin.
 */
namespace BigCastleLayout
{
	/** Full 4-quarter Floor 1 half-extents (120 x 120 m = 14,400 m^2). */
	constexpr float FullHalfX = 60.f;
	constexpr float FullHalfY = 60.f;

	/** Outer curtain-wall bounds across all 4 quarters (Q1 SW, Q2 SE, Q3 NW, Q4 NE). */
	constexpr float MinX = -60.f;
	constexpr float MaxX = 60.f;
	constexpr float MinY = -60.f;
	constexpr float MaxY = 0.f;        // Mid E-W gallery seam (between South Q1/Q2 and North Q3/Q4)
	constexpr float Q3MaxY = 60.f;     // Full North outer curtain wall (+60 m)
	constexpr float Q3InMaxY = Q3MaxY - 1.5f; // +58.5
	constexpr float Q3InMaxX = -1.5f;  // Q3/Q4 divider wall west face

	/** Footprint area of one quarter (3,600 m^2), complete Floor 1 (14,400 m^2), and complete Floor 2 (4/4 = 14,400 m^2, total 28,800 m^2!). */
	constexpr float QuarterAreaSqM = 60.f * 60.f;
	constexpr int32 BuiltQuarters = 4;
	constexpr float BuiltAreaSqM = QuarterAreaSqM * float(BuiltQuarters);
	constexpr int32 Floor2BuiltQuarters = 4;
	constexpr float Floor2BuiltAreaSqM = QuarterAreaSqM * float(Floor2BuiltQuarters);

	/** Master vertical dimensions (metres). Floor 2 starts cleanly at Z = StoreyHeight (6.0 m). */
	constexpr float FloorZ = 0.f;
	constexpr float SunkenFloorZ = -0.6f;
	constexpr float CisternWaterZ = -1.15f;
	constexpr float CisternBedZ = -1.65f;
	constexpr float CouncilDaisZ = 0.6f;
	constexpr float ThroneDaisZ = 0.6f;
	constexpr float GuardBalconyZ = 3.0f;
	constexpr float StoreyHeight = 6.0f;
	constexpr float SlabThick = 0.4f;
	constexpr float GrandCeilingZ = StoreyHeight - SlabThick;          // 5.6 m clear in Floor 1 grand halls
	constexpr float VaultCeilingZ = 4.35f;                             // lower stone vault in Floor 1 side chambers
	constexpr float Floor2Z = StoreyHeight;                            // 6.0 m walkable Floor 2 deck
	constexpr float Floor2CrownDaisZ = Floor2Z + 0.6f;                 // 6.6 m raised dais in F2 Q3 Upper Crown Hall
	constexpr float Floor2TopZ = StoreyHeight * 2.f;                   // 12.0 m roof / future Floor 3 base
	constexpr float Floor2GrandCeilingZ = Floor2TopZ - SlabThick;      // 11.6 m clear in Floor 2 grand halls
	constexpr float Floor2VaultCeilingZ = Floor2Z + VaultCeilingZ;     // 10.35 m vaulted ceiling in Floor 2 side chambers

	/** Wall thicknesses (metres). */
	constexpr float OuterWallT = 1.5f;
	constexpr float InnerWallT = 1.0f;

	/** Interior wall boundaries. */
	constexpr float InMinX = MinX + OuterWallT; // -58.5
	constexpr float InMaxX = MaxX - OuterWallT; // +58.5
	constexpr float InMinY = MinY + OuterWallT; // -58.5
	constexpr float InMaxY = MaxY - OuterWallT; // -1.5

	/** Four corner Bastion towers attached cleanly outside the West and East curtain walls (axis-aligned entry arches). */
	constexpr float TowerRadiusOut = 6.4f;
	constexpr float TowerRadiusIn = 5.2f;
	inline FVector2D SWBastionCenter() { return FVector2D(-66.0f, -50.5f); }
	inline FVector2D SEBastionCenter() { return FVector2D(66.0f, -50.5f); }
	inline FVector2D NWBastionCenter() { return FVector2D(-66.0f, 50.5f); }
	inline FVector2D NEBastionCenter() { return FVector2D(66.0f, 50.5f); }

	/** True when XY lies inside Quarter 1's open Floor 1 -> Floor 2 switchback stairwell well. */
	inline bool IsInQ1StairWell(float X, float Y)
	{
		return X >= -16.0f && X <= -9.8f && Y >= -35.5f && Y <= -33.3f;
	}

	/** True when XY lies inside Quarter 2's open Floor 1 -> Floor 2 switchback stairwell well. */
	inline bool IsInQ2StairWell(float X, float Y)
	{
		return X >= 6.0f && X <= 12.2f && Y >= -35.5f && Y <= -33.3f;
	}

	/** True when XY lies inside Quarter 3's open Floor 1 -> Floor 2 switchback stairwell well. */
	inline bool IsInQ3StairWell(float X, float Y)
	{
		return X >= -28.0f && X <= -21.8f && Y >= 40.5f && Y <= 42.7f;
	}

	/** True when XY lies inside Quarter 4's open Floor 1 -> Floor 2 switchback stairwell well. */
	inline bool IsInQ4StairWell(float X, float Y)
	{
		return X >= 6.0f && X <= 12.2f && Y >= 40.5f && Y <= 42.7f;
	}

	/** True when XY lies inside Quarter 3's open-to-the-midnight-sky Inner Cloister Courtyard lightwell. */
	inline bool IsInCloisterSkyWell(float X, float Y)
	{
		return X >= -50.5f && X <= -32.5f && Y >= 25.0f && Y <= 35.0f;
	}

	/** World half-extent for terrain bounds / shadow / minimap framing. */
	constexpr float WorldHalfM = 85.f;

	/** Player spawns in Quarter 1's Dungeon Cell Block facing North-East down the flickering vaulted corridor. */
	inline FVector2D PlayerSpawnXY() { return FVector2D(-44.5f, -47.0f); }
	constexpr float PlayerSpawnYawDeg = 18.f;

	enum class EQuarter : uint8
	{
		Q1_SouthWest = 1,
		Q2_SouthEast = 2,
		Q3_NorthWest = 3,
		Q4_NorthEast = 4,
	};

	enum class ETorchKind : uint8
	{
		WallSconce,   // iron wall bracket + flickering flame
		Brazier,      // standing iron bowl + tall flames
		HearthFire,   // blazing fireplace log fire
		HangingCage,  // hanging iron fire basket in bastion towers
	};

	struct ANDROIDGAME2_API FRoom
	{
		FString Name;
		EQuarter Quarter = EQuarter::Q1_SouthWest;
		float X0 = 0.f, X1 = 0.f;
		float Y0 = 0.f, Y1 = 0.f;
		float FloorLevel = FloorZ;
		float CeilingLevel = GrandCeilingZ;
		bool bCircle = false; // bastion towers
		float Radius = 0.f;
		int32 Floor = 1;      // 1 = Floor 1 (Z ~ 0 m), 2 = Floor 2 (Z ~ 6 m)

		FVector2D Center() const { return FVector2D((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f); }
		bool Contains(const FVector2D& XY, float Margin = 0.f) const
		{
			if (bCircle)
			{
				return FVector2D::DistSquared(XY, Center()) <= FMath::Square(FMath::Max(0.f, Radius - Margin));
			}
			return XY.X >= X0 + Margin && XY.X <= X1 - Margin && XY.Y >= Y0 + Margin && XY.Y <= Y1 - Margin;
		}
	};

	/** Axis-aligned wall segment with zero-overlap openings cut into it. */
	struct ANDROIDGAME2_API FOpening
	{
		float Center = 0.f;     // coordinate along the wall's running axis
		float HalfWidth = 2.f;
		float BottomZ = 0.f;    // sill (0 for doors, > 0 for arrow slits/windows)
		float TopZ = 4.2f;      // arch apex height
		bool bPointedArch = true;
		bool bPortcullis = false; // sealed with iron portcullis bars (North seam to future Q3/Q4)
		bool bArrowSlit = false;  // narrow barred outer fortress window
	};

	struct ANDROIDGAME2_API FWallSpec
	{
		bool bAlongX = true;    // true: runs along X at fixed Y; false: runs along Y at fixed X
		float Fixed = 0.f;      // centerline on the perpendicular axis
		float HalfThick = 0.5f;
		float A0 = 0.f, A1 = 0.f; // span along the running axis (exclusive of intersecting perpendicular walls)
		float Z0 = -0.8f, Z1 = StoreyHeight;
		bool bMossy = true;     // true: M_LakeCastleStone, false: MI_CastleStone / Dark
		bool bDarkStone = false;
		TArray<FOpening> Openings;
	};

	/** Climbable stone staircase flight (either room level transition or Floor 2 stairwell). */
	struct ANDROIDGAME2_API FStairFlight
	{
		FVector2D StartXY = FVector2D::ZeroVector; // bottom center of first step
		FVector2D EndXY = FVector2D::ZeroVector;   // top center of last step
		float StartZ = 0.f;
		float EndZ = 0.f;
		float HalfWidth = 1.4f;
		int32 Steps = 8;
		bool bHandrails = true;
		bool bToFloor2 = false; // ends at locked Floor 2 threshold door
	};

	/** A fire light source (wall sconce, standing iron brazier, fireplace hearth, or hanging fire cage). */
	struct ANDROIDGAME2_API FTorchSpec
	{
		FVector PosM = FVector::ZeroVector;      // flame base in castle metres
		FVector2D WallOut = FVector2D::ZeroVector; // outward normal from wall (Zero for freestanding braziers)
		ETorchKind Kind = ETorchKind::WallSconce;
		float LightIntensity = 62.f;             // candelas
		float LightRadiusM = 15.f;
		float FlameScale = 1.f;
		uint32 Seed = 1;
	};

	/** Walkable rectangular slab (floors, balconies, bridges, raised daises, tower decks). */
	struct ANDROIDGAME2_API FFloorZone
	{
		float X0 = 0.f, X1 = 0.f, Y0 = 0.f, Y1 = 0.f;
		float Z = 0.f;
	};

	/** All named rooms across Quarter 1 (SW) and Quarter 2 (SE), including the two Bastion Towers. */
	ANDROIDGAME2_API const TArray<FRoom>& Rooms();

	/** All main outer and interior walls with clean non-overlapping spans and Gothic arch openings. */
	ANDROIDGAME2_API const TArray<FWallSpec>& Walls();

	/** All climbable stone stairs (sunken hall steps, council dais steps, Guard Balcony stairs, Floor 2 stairwells). */
	ANDROIDGAME2_API const TArray<FStairFlight>& Stairs();

	/** All wall torches, standing iron braziers, fireplace hearths, and tower fire cages across all 4 quarters. */
	ANDROIDGAME2_API const TArray<FTorchSpec>& Torches();

	/** Named room containing PosM (metres, floor-aware by Z) or XY (Floor 1), or nullptr if outside/inside solid masonry. */
	ANDROIDGAME2_API const FRoom* RoomAt(const FVector& PosM);
	ANDROIDGAME2_API const FRoom* RoomAt(const FVector2D& XY);

	/** Human-readable HUD location label ("Q1 - DUNGEON CELL BLOCK", "F2 Q1 - KNIGHTS' BANQUET HALL", etc.). */
	ANDROIDGAME2_API FString RoomLabelAt(const FVector& PosM);
	ANDROIDGAME2_API FString RoomLabelAt(const FVector2D& XY);

	/** True when XY (metres) lies inside the built playable castle interior (Floor 1 Q1-Q4 or bastion towers). */
	ANDROIDGAME2_API bool IsInsideCastle(float X, float Y);

	/** True when XY (metres) lies inside the built Floor 2 interior (currently Floor 2 Quarter 1 + SW Bastion Upper Tower). */
	ANDROIDGAME2_API bool IsInsideFloor2(float X, float Y);

	/** Floor elevation (metres) beneath a world-local point (feet/XY in metres), respecting Floor 2 deck, sunken stone halls,
	 *  raised council/throne daises, Guard Balconies, Cistern walkways, and stone staircases. */
	ANDROIDGAME2_API float FloorZAt(const FVector& PosM);
	ANDROIDGAME2_API float GroundZAt(float X, float Y);

	/** True if a point in Q2's Sunken Cistern lies over the dark water basin (between walkways and central bridge). */
	ANDROIDGAME2_API bool IsOverCisternWater(float X, float Y);

	/** Minimap solid wall rectangles (2D footprint in castle metres) for Floor 1 or Floor 2. */
	ANDROIDGAME2_API TArray<FBox2D> WallFootprints2D(int32 Floor = 1);
}
