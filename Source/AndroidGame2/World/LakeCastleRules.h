#pragma once

#include "CoreMinimal.h"

/**
 * Pure math layout of the big old mossy-stone castle across the lake on the Lake map (built in
 * World/LakeWorldLakeCastle.cpp, walls textured from SourceArt/Reference/lake_castle_wall.jpg -> T_LakeCastleStone).
 *
 * All coordinates are in METRES in the castle's local frame (FLakeTerrain::LakeCastleFrame):
 *   Origin = ground centre of the castle on the flattened meadow across the lake
 *   +Y     = front (grand gatehouse archway, facing the lake & player spawn across the water)
 *   +X     = along the shore (right-handed frame with +Z up, matching HutFrame)
 *   Z      = height above the flattened ground (BaseZ)
 *
 * Structure: 3 full walkable enclosed interior storeys (4.5 m each -> roof deck at 13.95 m) + walkable
 * crenellated 4th-level roof battlements (parapet 15.05 m, merlons 16.05 m) + walkable gatehouse deck (15.45 m)
 * + 2 accessible front corner watchtower sniper platforms (18.45 m, merlons 20.55 m) + central upper keep
 * donjon (20.4 m) + 2 taller rear corner towers with steep weathered conical roofs (~26.5 m).
 */
namespace LakeCastleRules
{
	/** Placement around the lake: across the lake straight in front of the yard, clear of the chicken hut, big stones and night fire. */
	constexpr float AngleFromYard = 2.76f;       // radians from YardAngle (-PI/2) -> theta ~ +68.1 deg
	constexpr float CastleShoreMetres = 36.0f;   // centre distance inland from the shoreline
	/** Extra meadow width pushed back behind the castle so enemies spawn in the forest clear behind its walls. */
	constexpr float ShoreBumpMetres = 28.0f;
	constexpr float ShoreBumpSigma = 0.25f;

	/** Main 3-storey rectangular fortress footprint (metres from local origin). */
	constexpr float HalfW = 16.0f;               // X in [-16, +16] -> 32 m wide
	constexpr float HalfD = 12.0f;               // Y in [-12, +12] -> 24 m deep
	constexpr float WallThick = 1.2f;            // thick ancient stone walls
	constexpr float InnerHalfW = HalfW - WallThick; // 14.8 m
	constexpr float InnerHalfD = HalfD - WallThick; // 10.8 m

	/** Four projecting corner bastion towers centred at (+-TowerOffsetX, +-TowerOffsetY), fully clear of interior corners. */
	constexpr float TowerOffsetX = HalfW + 1.35f; // 17.35 m
	constexpr float TowerOffsetY = HalfD + 1.35f; // 13.35 m
	constexpr float TowerRadius = 3.5f;
	constexpr int32 TowerSides = 12;

	/** Projecting front gatehouse barbican (+Y, facing the lake). */
	constexpr float GateHalfW = 5.0f;
	constexpr float GateFrontY = HalfD + 3.2f;   // +15.2 m
	constexpr float GateOpenHalfW = 2.2f;        // 4.4 m wide open arched gateway
	constexpr float GateOpenHeight = 3.9f;
	/** Rear sally-port archway (-Y, facing the back meadow). */
	constexpr float BackOpenHalfW = 1.8f;
	constexpr float BackOpenHeight = 3.6f;

	/** Vertical storey dimensions (metres above BaseZ). */
	constexpr int32 NumInteriorStoreys = 3;
	constexpr float GroundFloorZ = 0.45f;
	constexpr float StoreyHeight = 4.50f;
	constexpr float FloorSlab = 0.35f;
	constexpr float FloorZ(int32 Storey) { return GroundFloorZ + Storey * StoreyHeight; }
	constexpr float RoofZ = FloorZ(NumInteriorStoreys);        // 13.95 m (4th walkable level: open battlements)
	constexpr float ParapetH = 1.10f;                          // waist-high stone wall -> 15.05 m
	constexpr float MerlonH = 0.95f;                           // crenellation teeth -> 16.00 m
	constexpr float GatehouseDeckZ = RoofZ + 1.50f;            // 15.45 m (walkable gatehouse overlook)
	constexpr float FrontTowerDeckZ = RoofZ + StoreyHeight;    // 18.45 m (5th walkable level: front sniper watchtowers)
	constexpr float RearTowerWallZ = 20.60f;                   // stone drum top of the 2 taller rear towers
	constexpr float RearTowerSpireH = 5.90f;                   // steep dark slate spire -> ~26.5 m peak
	/** Upper central keep (donjon) rising on the rear centre of the roof deck for an iconic stepped silhouette. */
	constexpr float DonjonHalfW = 6.5f;
	constexpr float DonjonY0 = -HalfD + 0.2f;                  // -11.8 m
	constexpr float DonjonY1 = -4.2f;                          // leaves a wide 16 m roof courtyard in front
	constexpr float DonjonTopZ = RoofZ + StoreyHeight;         // 18.45 m (crenellations to ~20.4 m)

	/** World-scale UV tile size (metres) matching the 2:1 T_LakeCastleStone texture (1680x925 crop -> 1.82:1). */
	constexpr float WallTileW = 7.2f;
	constexpr float WallTileH = 3.95f;

	/** Flat ground clearing (metres, castle-local) and smooth terrain blend margin. */
	constexpr float ClearX0 = -23.0f;
	constexpr float ClearX1 = 23.0f;
	constexpr float ClearY0 = -19.0f;
	constexpr float ClearY1 = 19.0f;
	constexpr float FlattenMargin = 7.0f;

	/** Walkable stair flight in castle-local metres. */
	struct FStairFlight
	{
		FVector2D StartXY;
		FVector2D EndXY;
		float StartZ;
		float EndZ;
		float Width;
		int32 Steps;
		bool bIndoors = true;
		float RiserHeight() const { return Steps > 0 ? FMath::Abs(EndZ - StartZ) / Steps : 0.f; }
		float TreadDepth() const { return Steps > 0 ? FVector2D::Distance(StartXY, EndXY) / Steps : 0.f; }
		float SlopeDegrees() const
		{
			const float Run = FVector2D::Distance(StartXY, EndXY);
			return Run > 1e-3f ? FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(EndZ - StartZ), Run)) : 90.f;
		}
	};

	/** All climbable flights: 3 interior storey stairs + roof->gatehouse + roof->2 front corner watchtowers. */
	inline TArray<FStairFlight> Stairs()
	{
		return {
			// Storey 0 -> Storey 1 (West interior wall, rising South -> North)
			{ FVector2D(-13.2f, -5.0f), FVector2D(-13.2f, 5.0f), FloorZ(0), FloorZ(1), 2.8f, 20, true },
			// Storey 1 -> Storey 2 (East interior wall, rising South -> North)
			{ FVector2D( 13.2f, -5.0f), FVector2D( 13.2f, 5.0f), FloorZ(1), FloorZ(2), 2.8f, 20, true },
			// Storey 2 -> Level 4 Roof Battlements (West interior wall, rising South -> North)
			{ FVector2D(-13.2f, -5.0f), FVector2D(-13.2f, 5.0f), FloorZ(2), RoofZ,     2.8f, 20, true },
			// Roof -> Front Gatehouse Overlook (centre front, rising South -> North)
			{ FVector2D(  0.0f,  7.6f), FVector2D(  0.0f, 11.1f), RoofZ, GatehouseDeckZ, 3.0f, 7, false },
			// Roof -> Front-West Watchtower Deck (along inner front wall, rising East -> West, stops clear of tower drum)
			{ FVector2D( -3.3f,  9.8f), FVector2D(-12.3f,  9.8f), RoofZ, FrontTowerDeckZ, 2.0f, 20, false },
			// Roof -> Front-East Watchtower Deck (along inner front wall, rising West -> East, stops clear of tower drum)
			{ FVector2D(  3.3f,  9.8f), FVector2D( 12.3f,  9.8f), RoofZ, FrontTowerDeckZ, 2.0f, 20, false },
		};
	}

	/** Rectangular stairwell cutout in floor slab of Storey (1, 2 or 3=Roof). */
	struct FStairHole
	{
		float X0, X1, Y0, Y1;
		int32 Storey; // 1, 2, or 3 (Roof)
	};
	inline TArray<FStairHole> StairHoles()
	{
		return {
			{ -InnerHalfW, -11.7f, -5.2f, 5.0f, 1 },
			{  11.7f,  InnerHalfW, -5.2f, 5.0f, 2 },
			{ -InnerHalfW, -11.7f, -5.2f, 5.0f, 3 },
		};
	}

	/** Four corner towers: centre XY, outer radius, bFront (accessible watchtower deck vs taller spired rear tower). */
	struct FTowerSpec
	{
		FVector2D Center;
		float Radius;
		bool bFront;
	};
	inline TArray<FTowerSpec> Towers()
	{
		return {
			{ FVector2D(-TowerOffsetX,  TowerOffsetY), TowerRadius, true  }, // Front-West watchtower (lake-facing)
			{ FVector2D( TowerOffsetX,  TowerOffsetY), TowerRadius, true  }, // Front-East watchtower (lake-facing)
			{ FVector2D(-TowerOffsetX, -TowerOffsetY), TowerRadius, false }, // Rear-West tall spired tower
			{ FVector2D( TowerOffsetX, -TowerOffsetY), TowerRadius, false }, // Rear-East tall spired tower
		};
	}

	/** Signed distance outside the flat clearing rectangle (0 inside). */
	inline float OutsideClear(const FVector2D& Local)
	{
		const float DX = FMath::Max3(ClearX0 - float(Local.X), float(Local.X) - ClearX1, 0.f);
		const float DY = FMath::Max3(ClearY0 - float(Local.Y), float(Local.Y) - ClearY1, 0.f);
		return FMath::Sqrt(DX * DX + DY * DY);
	}

	/** True when Local XY is inside the stone masonry / floor footprint (grass tufts stay outside). */
	inline bool IsInFootprint(const FVector2D& Local, float Margin = 0.f)
	{
		if (FMath::Abs(Local.X) <= HalfW + Margin && FMath::Abs(Local.Y) <= HalfD + Margin)
		{
			return true;
		}
		if (FMath::Abs(Local.X) <= GateHalfW + Margin && Local.Y >= HalfD - Margin && Local.Y <= GateFrontY + 1.8f + Margin)
		{
			return true;
		}
		if (FMath::Abs(Local.X) <= BackOpenHalfW + 1.2f + Margin && Local.Y >= -HalfD - 1.8f - Margin && Local.Y <= -HalfD + Margin)
		{
			return true;
		}
		for (const FTowerSpec& T : Towers())
		{
			if (FVector2D::DistSquared(Local, T.Center) <= FMath::Square(T.Radius + Margin))
			{
				return true;
			}
		}
		return false;
	}

	/** Highest castle floor Z (relative to BaseZ) at or below LocalZ at LocalXY, or -1 if outside the castle. */
	inline float FloorBelow(const FVector2D& LocalXY, float LocalZ)
	{
		if (!IsInFootprint(LocalXY, 0.2f))
		{
			return -1.f;
		}
		// Front watchtower decks (18.45 m).
		for (const FTowerSpec& T : Towers())
		{
			if (T.bFront && FVector2D::DistSquared(LocalXY, T.Center) <= FMath::Square(T.Radius) && LocalZ >= FrontTowerDeckZ - 0.5f)
			{
				return FrontTowerDeckZ;
			}
		}
		// Gatehouse deck (15.45 m).
		if (FMath::Abs(LocalXY.X) <= GateHalfW && LocalXY.Y >= HalfD - 0.6f && LocalXY.Y <= GateFrontY && LocalZ >= GatehouseDeckZ - 0.5f)
		{
			return GatehouseDeckZ;
		}
		// Roof & interior storeys.
		if (FMath::Abs(LocalXY.X) <= HalfW && FMath::Abs(LocalXY.Y) <= HalfD)
		{
			for (int32 S = NumInteriorStoreys; S >= 0; --S)
			{
				const float FZ = FloorZ(S);
				if (LocalZ >= FZ - 0.5f)
				{
					return FZ;
				}
			}
		}
		return GroundFloorZ;
	}
}
