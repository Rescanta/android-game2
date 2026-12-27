#pragma once

#include "CoreMinimal.h"

/**
 * Pure-C++ architectural layout for the GRAND CASTLE Survival map: the COMPLETE First Floor (all 4 parts = 4/4:
 * 128 x 128 m = 16,384 m², 36 interconnected grand halls) of a colossal medieval castle, with multi-storey vertical
 * pitch and 4 grand stone staircases ready for Floor 2, 3, ... above.
 *
 * Symmetric 6 x 6 hall grid spanning X in [-64, +64] m (South -> North) and Y in [-64, +64] m (West -> East):
 *   - Part 1 (SW Quarter): gx in 0..2, gy in 0..2  (X in [-64,   0], Y in [-64,   0], 4,096 m², 9 halls)
 *   - Part 2 (NW Quarter): gx in 3..5, gy in 0..2  (X in [  0, +64], Y in [-64,   0], 4,096 m², 9 halls)
 *   - Part 3 (SE Quarter): gx in 0..2, gy in 3..5  (X in [-64,   0], Y in [  0, +64], 4,096 m², 9 halls)
 *   - Part 4 (NE Quarter): gx in 3..5, gy in 3..5  (X in [  0, +64], Y in [  0, +64], 4,096 m², 9 halls)
 *
 * Multi-floor constants:
 *   - FloorZ(FloorIndex) = BaseZ + FloorIndex * StoreyHeight (Floor 1 = 0.5 m, Floor 2 = 7.1 m, Floor 3 = 13.7 m...)
 *   - Four grand stone staircases (SW, NW, SE, NE) climb to Floor-2 mezzanine landings sealed by wrought-iron gates.
 */
namespace GrandCastleLayout
{
	// ----- Macro Dimensions (metres) -----
	inline constexpr float QuadSize = 64.f;                    // each 1/4 quarter = 64 x 64 m = 4,096 m²
	inline constexpr int32 BuiltQuarters = 4;                  // All 4 quarters (SW, NW, SE, NE) = full Floor 1
	inline constexpr float HalfCastle = QuadSize;              // full castle spans [-64, +64] x [-64, +64]
	inline constexpr float MinX = -HalfCastle, MaxX = HalfCastle;
	inline constexpr float MinY = -HalfCastle, MaxY = HalfCastle;
	inline constexpr float FootprintAreaM2 = float(BuiltQuarters) * QuadSize * QuadSize; // 16,384 m² (~16,000 m²)

	inline constexpr float BaseZ = 0.5f;                       // Floor 1 walkable flagstone height
	inline constexpr float StoreyHeight = 6.6f;                // Floor-to-floor vertical pitch (Floor 2 at 7.1 m)
	inline constexpr float FloorSlab = 0.5f;                   // Structural stone slab thickness between storeys
	inline constexpr float CeilingZ = BaseZ + StoreyHeight - FloorSlab; // 6.6 m ceiling underside (6.1 m tall halls!)

	inline constexpr float FloorZ(int32 FloorIndex) { return BaseZ + FloorIndex * StoreyHeight; }

	// Wall thicknesses (metres)
	inline constexpr float OuterWallT = 1.4f;                  // Outer fortress curtain walls ([-64..-62.6], [+62.6..+64])
	inline constexpr float InnerWallT = 1.0f;                  // Interior load-bearing masonry partitions (incl. center seams [-0.5..+0.5])

	// Symmetric 6-band interior spans (identical along X and Y!)
	inline constexpr int32 GridN = 6;
	inline constexpr float BandMin[GridN] = { -62.6f, -44.0f, -22.0f,   0.5f,  23.0f,  45.0f };
	inline constexpr float BandMax[GridN] = { -45.0f, -23.0f,  -0.5f,  22.0f,  44.0f,  62.6f };
	inline constexpr float WallMinBetween(int32 BandLow) { return BandMax[BandLow]; }
	inline constexpr float WallMaxBetween(int32 BandLow) { return BandMin[BandLow + 1]; }

	/** All 36 cells (4/4 quarters) of Floor 1 are built! */
	inline constexpr bool HasCell(int32 GX, int32 GY)
	{
		return GX >= 0 && GX < GridN && GY >= 0 && GY < GridN;
	}

	/** Player spawn: South Entry Vestibule (Part 1), looking straight North (+X) down the 125 m torchlit Grand Axis! */
	inline FVector2D PlayerSpawnXY() { return FVector2D(-57.0f, -33.5f); }
	inline constexpr float PlayerSpawnYawDeg = 0.f;

	inline constexpr float WorldHalfM = 72.f;

	enum class ERoomKind : uint8
	{
		Bastion,         // Corner fortress bastion with massive 12-sided mossy-stone pier & supply stores
		Gatehouse,       // Fortified outer gatehouse vestibule with sealed portcullis gate & twin braziers
		GrandStairwell,  // Monumental walkable stone staircase climbing to gated Floor-2 mezzanine landing
		Cloister,        // Long outer gallery with 4 barred lancet windows, stone benches & column arcade
		GreatHall,       // Cathedral-scale ceremonial nave with twin column arcades & 4 braziers
		BanquetHall,     // Long oak feasting tables, benches & blazing stone fireplace hearth
		Armory,          // Heavy-timbered guardroom with worktables, barrels & crates
		Colonnade,       // Processional twin-arcade torchlit gallery
		Rotunda,         // Lobe of the monumental 4-quarter Central Rotunda around (0, 0) with lantern arches & dais
		ForgeVault,      // Blazing stone castle forge/alchemy furnace, oak workbenches & guard barrels
		RoyalLibrary,    // Floor-to-ceiling medieval oak bookshelves, reading tables & outer lancet windows
		ThroneHall,      // Grand Royal Throne & Council Hall with raised 3-step stone dais & crimson-gold throne
		ImperialHall,    // Imperial Ballroom & Gallery with central octagonal gilded dais & twin Gothic arcades
		Chapel,          // Vaulted Gothic chapel with oak pews & raised altar dais with golden finial
		GrandKitchen,    // Vast castle kitchen hall with twin blazing cooking hearths, prep tables & wine casks
		TreasuryVault    // Royal treasury chamber with iron-bound oak chests, stone plinths & gilded accents
	};

	struct FRoomSpec
	{
		int32 Id = 0;            // 0..35
		int32 GX = 0, GY = 0;    // grid cell in 0..5
		int32 Quarter = 1;       // 1 = SW, 2 = NW, 3 = SE, 4 = NE
		ERoomKind Kind = ERoomKind::GreatHall;
		const TCHAR* Name = TEXT("");
		float X0 = 0.f, X1 = 0.f;
		float Y0 = 0.f, Y1 = 0.f;

		FVector2D Center() const { return FVector2D((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f); }
		float AreaM2() const { return FMath::Max(0.f, X1 - X0) * FMath::Max(0.f, Y1 - Y0); }
		bool Contains(float X, float Y, float Margin = 0.f) const
		{
			return X >= X0 - Margin && X <= X1 + Margin && Y >= Y0 - Margin && Y <= Y1 + Margin;
		}
	};

	/** Open pointed-Gothic arched doorway piercing an interior partition wall between two adjacent rooms. */
	struct FDoorway
	{
		bool bAlongX = true;     // true = wall runs along X (separates Y bands); false = wall runs along Y (separates X bands)
		float WallMin = 0.f;
		float WallMax = 0.f;
		float SpanMin = 0.f;
		float SpanMax = 0.f;
		float Height = 4.6f;
		int32 RoomA = 0;         // lower-coordinate room
		int32 RoomB = 0;         // higher-coordinate room
		bool bGrand = false;     // monumental 6.0 m grand archway

		float MidAlong() const { return (SpanMin + SpanMax) * 0.5f; }
		float Width() const { return SpanMax - SpanMin; }
		bool ContainsXY(float X, float Y, float Margin = 0.f) const
		{
			if (bAlongX)
			{
				return X >= SpanMin - Margin && X <= SpanMax + Margin && Y >= WallMin - Margin && Y <= WallMax + Margin;
			}
			return Y >= SpanMin - Margin && Y <= SpanMax + Margin && X >= WallMin - Margin && X <= WallMax + Margin;
		}
	};

	/** Perimeter side tag for the 4 outer fortress curtain walls. */
	enum class EWallSide : uint8 { SouthOuter, NorthOuter, WestOuter, EastOuter };

	/** Sealed monumental fortified portal on an outer fortress wall. */
	struct FSealedGate
	{
		EWallSide Side = EWallSide::SouthOuter;
		float CenterAlong = 0.f; // Y for South/North walls; X for West/East walls
		float Width = 5.6f;
		float Height = 5.0f;
		bool bPortcullis = true;
		int32 RoomId = 0;
	};

	/** Deep recessed wrought-iron-barred Gothic lancet window in an outer curtain wall. */
	struct FOuterWindow
	{
		EWallSide Side = EWallSide::WestOuter;
		float CenterAlong = 0.f;
		float HalfWidth = 0.90f;
		float SillZ = BaseZ + 1.55f;
		float ApexZ = BaseZ + 4.45f;
		int32 RoomId = 0;
	};

	/** Walkable grand stone staircase climbing toward an elevated Floor-2 mezzanine landing sealed by an iron gate. */
	struct FGrandStairSpec
	{
		int32 RoomId = 0;
		bool bClimbNorth = false; // false = climbs South (-X) toward South outer wall; true = climbs North (+X) toward North outer wall
		float StartX = 0.f;       // foot of stairs (X)
		float EndX = 0.f;         // top of stairs where mezzanine landing starts (X)
		float Y0 = 0.f, Y1 = 0.f; // stair width (4.0 m)
		float StartZ = BaseZ;
		float LandingZ = BaseZ + 3.30f; // 3.80 m
		int32 Steps = 18;
		float LandX0 = 0.f, LandX1 = 0.f;
		float LandY0 = 0.f, LandY1 = 0.f;
		float GateY = 0.f;        // Y plane of wrought-iron Floor-2 gate sealing upper continuation on one side of landing
		bool bGateAtHighY = true;

		float TreadDepth() const { return FMath::Abs(EndX - StartX) / float(Steps); }
		float RiserHeight() const { return (LandingZ - StartZ) / float(Steps); }
	};

	struct FTorchSpec
	{
		FVector PosM = FVector::ZeroVector;
		FVector2D Normal = FVector2D(1, 0);
		int32 RoomId = 0;
	};

	struct FBrazierSpec
	{
		FVector PosM = FVector::ZeroVector;
		int32 RoomId = 0;
	};

	struct FRoomLightSpec
	{
		FVector PosM = FVector::ZeroVector;
		float IntensityCd = 105.f;
		float RadiusM = 18.5f;
		FLinearColor Color = FLinearColor(1.f, 0.68f, 0.34f);
		int32 RoomId = 0;
	};

	struct FPillarSpec
	{
		FVector2D XY = FVector2D::ZeroVector;
		float RadiusM = 0.65f;
		bool bOctagonalDrum = false;
		int32 RoomId = 0;
	};

	ANDROIDGAME2_API const TArray<FRoomSpec>& Rooms();
	ANDROIDGAME2_API const FRoomSpec& Room(int32 RoomId);
	ANDROIDGAME2_API int32 RoomIdAtCell(int32 GX, int32 GY);
	ANDROIDGAME2_API const TArray<FDoorway>& Doorways();
	ANDROIDGAME2_API const TArray<FSealedGate>& SealedGates();
	ANDROIDGAME2_API const TArray<FOuterWindow>& OuterWindows();
	ANDROIDGAME2_API const TArray<FGrandStairSpec>& GrandStairs();
	ANDROIDGAME2_API const TArray<FTorchSpec>& Torches();
	ANDROIDGAME2_API const TArray<FBrazierSpec>& Braziers();
	ANDROIDGAME2_API const TArray<FRoomLightSpec>& RoomLights();
	ANDROIDGAME2_API const TArray<FPillarSpec>& Pillars();

	/** Total interior walkable floor area across all 36 rooms + doorways (metres squared). */
	ANDROIDGAME2_API float InteriorWalkableAreaM2();

	/** Room index containing (X, Y), or INDEX_NONE if inside a wall or outside the 128 x 128 m castle. */
	ANDROIDGAME2_API int32 RoomAt(float X, float Y);

	/** Signed distance (metres) inside the 128 x 128 m interior (> 0 inside, <= 0 outside). */
	ANDROIDGAME2_API float DistanceInsideCastle(float X, float Y);

	/** True when (X, Y) lies inside any room or arched doorway passage. */
	ANDROIDGAME2_API bool IsWalkableXY(float X, float Y);

	/** Walkable floor elevation (metres) at (X, Y, FeetZ), accounting for all 4 grand staircases and ceremonial daises. */
	ANDROIDGAME2_API float FloorHeightAt(float X, float Y, float FeetZ = BaseZ + 1.f);
}
