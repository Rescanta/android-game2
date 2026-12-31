#pragma once

#include "CoreMinimal.h"

/**
 * Pure-C++ architectural layout for the GRAND CASTLE Survival map:
 *   - Floor 1 (COMPLETE 4/4): 128 x 128 m = 16,384 m², 36 interconnected torchlit grand halls
 *   - Floor 2 (COMPLETE 4/4): 128 x 128 m = 16,384 m², 36 upper-storey grand halls directly above Floor 1
 *   - Floor 3 (COMPLETE 4/4): 128 x 128 m = 16,384 m², 36 crown-tier grand halls directly above Floor 2
 *   - Floor 4 (COMPLETE 4/4): 128 x 128 m = 16,384 m², 36 zenith-tier grand halls directly above Floor 3
 *   - Floor 5 (COMPLETE 4/4 — FINAL INTERIOR FLOOR): 128 x 128 m = 16,384 m², 36 apex-tier grand halls directly above Floor 4
 *   - GRAND ROOFTOP (OPEN SKY): 128 x 128 m = 16,384 m² walkable crenellated battlement deck atop Floor 5!
 *     Connected by 20 open double-height switchback staircases (4 F1->F2 + 4 F2->F3 + 4 F3->F4 + 4 F4->F5 + 4 F5->Rooftop)
 *     — 81,920 m² enclosed across 180 halls + 16,384 m² open-air rooftop = 98,304 m² total walkable fortress!
 *
 * Symmetric 6 x 6 hall grid spanning X in [-64, +64] m (South -> North) and Y in [-64, +64] m (West -> East):
 *   - Part 1 (SW Quarter): gx in 0..2, gy in 0..2  (X in [-64,   0], Y in [-64,   0], 4,096 m², 9 halls) — COMPLETE Floors 1-5 + Roof!
 *   - Part 2 (NW Quarter): gx in 3..5, gy in 0..2  (X in [  0, +64], Y in [-64,   0], 4,096 m², 9 halls) — COMPLETE Floors 1-5 + Roof!
 *   - Part 3 (SE Quarter): gx in 0..2, gy in 3..5  (X in [-64,   0], Y in [  0, +64], 4,096 m², 9 halls) — COMPLETE Floors 1-5 + Roof!
 *   - Part 4 (NE Quarter): gx in 3..5, gy in 3..5  (X in [  0, +64], Y in [  0, +64], 4,096 m², 9 halls) — COMPLETE Floors 1-5 + Roof!
 *
 * Multi-floor vertical pitch:
 *   - FloorZ(0) =  0.50 m (Floor 1), CeilingZOf(0) =  6.60 m (6.1 m tall halls; slab [ 6.60,  7.10])
 *   - FloorZ(1) =  7.10 m (Floor 2), CeilingZOf(1) = 13.20 m (6.1 m tall halls; slab [13.20, 13.70])
 *   - FloorZ(2) = 13.70 m (Floor 3), CeilingZOf(2) = 19.80 m (6.1 m tall halls; slab [19.80, 20.30])
 *   - FloorZ(3) = 20.30 m (Floor 4), CeilingZOf(3) = 26.40 m (6.1 m tall halls; slab [26.40, 26.90])
 *   - FloorZ(4) = 26.90 m (Floor 5), CeilingZOf(4) = 33.00 m (6.1 m tall halls; roof slab [33.00, 33.50])
 *   - RoofZ     = 33.50 m (Open-air Grand Castle Rooftop & Crenellated Battlements — reached via all 4 Floor 5 staircases!)
 */
namespace GrandCastleLayout
{
	// ----- Macro Dimensions (metres) -----
	inline constexpr float QuadSize = 64.f;                    // each 1/4 quarter = 64 x 64 m = 4,096 m²
	inline constexpr int32 NumFloors = 5;                      // Floors 1-5 (0..4) — Floor 5 is the final enclosed interior storey!
	inline constexpr int32 RoofFloorIndex = NumFloors;         // 5 = Open-air Grand Castle Rooftop atop Floor 5
	inline constexpr int32 NumStoreys = NumFloors + 1;         // with the Rooftop: everything one can walk on
	inline constexpr int32 BuiltQuarters = 4;                  // Floor 1: all 4 quarters (SW, NW, SE, NE)
	inline constexpr int32 Floor2BuiltQuarters = 4;            // Floor 2: all 4 quarters (SW, NW, SE, NE)
	inline constexpr int32 Floor3BuiltQuarters = 4;            // Floor 3: all 4 quarters (SW, NW, SE, NE)
	inline constexpr int32 Floor4BuiltQuarters = 4;            // Floor 4: all 4 quarters (SW, NW, SE, NE)
	inline constexpr int32 Floor5BuiltQuarters = 4;            // Floor 5: all 4 quarters (SW, NW, SE, NE)
	inline constexpr float HalfCastle = QuadSize;              // full castle spans [-64, +64] x [-64, +64]
	inline constexpr float MinX = -HalfCastle, MaxX = HalfCastle;
	inline constexpr float MinY = -HalfCastle, MaxY = HalfCastle;
	inline constexpr float FootprintAreaM2 = float(BuiltQuarters) * QuadSize * QuadSize;             // Floor 1: 16,384 m²
	inline constexpr float Floor2FootprintAreaM2 = float(Floor2BuiltQuarters) * QuadSize * QuadSize; // Floor 2: 16,384 m²
	inline constexpr float Floor3FootprintAreaM2 = float(Floor3BuiltQuarters) * QuadSize * QuadSize; // Floor 3: 16,384 m²
	inline constexpr float Floor4FootprintAreaM2 = float(Floor4BuiltQuarters) * QuadSize * QuadSize; // Floor 4: 16,384 m²
	inline constexpr float Floor5FootprintAreaM2 = float(Floor5BuiltQuarters) * QuadSize * QuadSize; // Floor 5: 16,384 m²
	inline constexpr float RoofFootprintAreaM2 = 4.f * QuadSize * QuadSize;                          // Rooftop: 16,384 m²
	inline constexpr float TotalFootprintAreaM2 = FootprintAreaM2 + Floor2FootprintAreaM2 + Floor3FootprintAreaM2 + Floor4FootprintAreaM2 + Floor5FootprintAreaM2; // Enclosed: 81,920 m²
	inline constexpr float TotalWithRoofAreaM2 = TotalFootprintAreaM2 + RoofFootprintAreaM2;         // With Rooftop: 98,304 m²

	inline constexpr float BaseZ = 0.5f;                       // Floor 1 walkable flagstone height
	inline constexpr float StoreyHeight = 6.6f;                // Floor-to-floor vertical pitch (Floor 2 at 7.1 m)
	inline constexpr float FloorSlab = 0.5f;                   // Structural stone slab thickness between storeys

	inline constexpr float FloorZ(int32 FloorIndex) { return BaseZ + float(FloorIndex) * StoreyHeight; }
	inline constexpr float CeilingZOf(int32 FloorIndex) { return FloorZ(FloorIndex) + StoreyHeight - FloorSlab; }
	inline constexpr float CeilingZ = CeilingZOf(0);           // 6.6 m Floor-1 ceiling underside (6.1 m tall halls)
	inline constexpr float RoofZ = FloorZ(NumFloors);          // 33.50 m open-air walkable rooftop deck

	/** True when local Z is up on the open-air Grand Castle Rooftop deck (Z >= 32.3 m). */
	inline constexpr bool IsOnRoof(float Z) { return Z >= RoofZ - 1.2f; }

	/** Which 0-based floor index corresponds to local Z in metres (0..4 = Floors 1-5; 5 = RoofFloorIndex). */
	inline constexpr int32 FloorIndexAtZ(float Z)
	{
		if (IsOnRoof(Z)) { return RoofFloorIndex; }
		const int32 Idx = int32((Z - BaseZ + 1.2f) / StoreyHeight);
		return (Idx < 0) ? 0 : (Idx >= NumFloors ? NumFloors - 1 : Idx);
	}

	// Wall thicknesses (metres)
	inline constexpr float OuterWallT = 1.4f;                  // Outer fortress curtain walls ([-64..-62.6], [+62.6..+64])
	inline constexpr float InnerWallT = 1.0f;                  // Interior load-bearing masonry partitions (incl. center seams [-0.5..+0.5])

	// Symmetric 6-band interior spans (identical along X and Y across every storey!)
	inline constexpr int32 GridN = 6;
	inline constexpr float BandMin[GridN] = { -62.6f, -44.0f, -22.0f,   0.5f,  23.0f,  45.0f };
	inline constexpr float BandMax[GridN] = { -45.0f, -23.0f,  -0.5f,  22.0f,  44.0f,  62.6f };
	inline constexpr float WallMinBetween(int32 BandLow) { return BandMax[BandLow]; }
	inline constexpr float WallMaxBetween(int32 BandLow) { return BandMin[BandLow + 1]; }

	/** True when cell (GX, GY) is built on the given floor (Floors 1-5: all 36 cells on every storey!). */
	inline constexpr bool HasCell(int32 GX, int32 GY, int32 Floor = 0)
	{
		return Floor >= 0 && Floor < NumFloors && GX >= 0 && GX < GridN && GY >= 0 && GY < GridN;
	}

	/** Player spawn: South Entry Vestibule (Floor 1 Part 1), looking straight North (+X) down the 125 m Grand Axis! */
	inline FVector2D PlayerSpawnXY() { return FVector2D(-57.0f, -33.5f); }
	inline constexpr float PlayerSpawnYawDeg = 0.f;

	inline constexpr float WorldHalfM = 72.f;

	enum class ERoomKind : uint8
	{
		Bastion,         // Corner fortress bastion with massive 12-sided mossy-stone pier & supply stores
		Gatehouse,       // Fortified outer gatehouse vestibule with sealed portcullis gate & twin braziers
		GrandStairwell,  // Monumental walkable stone staircase connecting storeys (or rising to gated next-floor landing)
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
		int32 Id = 0;            // 0..35 (F1), 36..71 (F2), 72..107 (F3), 108..143 (F4), 144..179 (F5)
		int32 Floor = 0;         // 0 = Floor 1 .. 4 = Floor 5
		int32 GX = 0, GY = 0;    // grid cell in 0..5
		int32 Quarter = 1;       // 1 = SW, 2 = NW, 3 = SE, 4 = NE
		ERoomKind Kind = ERoomKind::GreatHall;
		const TCHAR* Name = TEXT("");
		float X0 = 0.f, X1 = 0.f;
		float Y0 = 0.f, Y1 = 0.f;

		float BaseFloorZ() const { return FloorZ(Floor); }
		float TopCeilingZ() const { return CeilingZOf(Floor); }
		FVector2D Center() const { return FVector2D((X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f); }
		float AreaM2() const { return FMath::Max(0.f, X1 - X0) * FMath::Max(0.f, Y1 - Y0); }
		bool Contains(float X, float Y, float Margin = 0.f) const
		{
			return X >= X0 - Margin && X <= X1 + Margin && Y >= Y0 - Margin && Y <= Y1 + Margin;
		}
	};

	/** Open pointed-Gothic arched doorway piercing an interior partition wall between two adjacent rooms on one floor. */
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
		int32 Floor = 0;         // 0 = Floor 1, 1 = Floor 2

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

	/** Perimeter side tag for outer fortress curtain walls and partial-floor expansion seam walls. */
	enum class EWallSide : uint8 { SouthOuter, NorthOuter, WestOuter, EastOuter, NorthSeam, EastSeam };

	/** Sealed monumental fortified portal on an outer fortress wall or future-part expansion seam. */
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

	/**
	 * Walkable grand stone staircase.
	 *   - When bOpenToNextFloor == false: single 18-step flight climbs StartZ -> LandingZ to a mezzanine landing sealed by
	 *     a wrought-iron gate along GateY (ready for future expansion).
	 *   - When bOpenToNextFloor == true: double-height switchback staircase — lower 18-step flight climbs StartZ -> LandingZ,
	 *     turns across the wide mezzanine landing, and the upper 18-step flight climbs back alongside it (Y in [UpperY0, UpperY1])
	 *     from LandingZ -> UpperEndZ right onto the next floor's flagstone promenade through an open stairwell well!
	 */
	struct FGrandStairSpec
	{
		int32 RoomId = 0;
		int32 Floor = 0;          // 0 = Floor 1 -> 2, 1 = Floor 2 -> 3
		bool bClimbNorth = false; // false = lower flight climbs South (-X); true = lower flight climbs North (+X)
		float StartX = 0.f;       // foot of lower flight (X)
		float EndX = 0.f;         // top of lower flight where mezzanine landing begins (X)
		float Y0 = 0.f, Y1 = 0.f; // lower flight width
		float StartZ = BaseZ;
		float LandingZ = BaseZ + 3.30f;
		int32 Steps = 18;
		float LandX0 = 0.f, LandX1 = 0.f;
		float LandY0 = 0.f, LandY1 = 0.f;
		float GateY = 0.f;        // Y plane of wrought-iron gate (used only when !bOpenToNextFloor)
		bool bGateAtHighY = true;

		bool bOpenToNextFloor = false;
		bool bOpensToRoof = false;      // true on Floor 5 staircases ascending directly onto the open-air Rooftop!
		int32 UpperRoomId = INDEX_NONE; // room directly above on Floor + 1 (INDEX_NONE when bOpensToRoof)
		float UpperY0 = 0.f, UpperY1 = 0.f;
		float UpperEndZ = FloorZ(1);
		float HoleX0 = 0.f, HoleX1 = 0.f; // stairwell well opening cut into Floor ceiling / Floor+1 floor
		float HoleY0 = 0.f, HoleY1 = 0.f;

		float TreadDepth() const { return FMath::Abs(EndX - StartX) / float(Steps); }
		float RiserHeight() const { return (LandingZ - StartZ) / float(Steps); }
		float UpperRiserHeight() const { return (UpperEndZ - LandingZ) / float(Steps); }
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

	struct FPillarSpec
	{
		FVector2D XY = FVector2D::ZeroVector;
		float RadiusM = 0.65f;
		bool bOctagonalDrum = false;
		int32 RoomId = 0;
	};

	ANDROIDGAME2_API const TArray<FRoomSpec>& Rooms();
	ANDROIDGAME2_API const FRoomSpec& Room(int32 RoomId);
	ANDROIDGAME2_API int32 RoomIdAtCell(int32 GX, int32 GY, int32 Floor = 0);
	ANDROIDGAME2_API const TArray<FDoorway>& Doorways();
	ANDROIDGAME2_API const TArray<FSealedGate>& SealedGates();
	ANDROIDGAME2_API const TArray<FOuterWindow>& OuterWindows();
	ANDROIDGAME2_API const TArray<FGrandStairSpec>& GrandStairs();
	ANDROIDGAME2_API const TArray<FTorchSpec>& Torches();
	ANDROIDGAME2_API const TArray<FBrazierSpec>& Braziers();
	ANDROIDGAME2_API const TArray<FVector2D>& RoofBraziers();
	ANDROIDGAME2_API const TArray<FPillarSpec>& Pillars();

	/** Returns the stairwell well opening cut into RoomId's ceiling (if lower room) or floor (if upper room), if any. */
	ANDROIDGAME2_API bool GetStairHoleForRoom(int32 RoomId, bool bForFloorSlab, FBox2D& OutHole);

	/** True when (X, Y) lies inside one of the 4 open Floor 5 -> Rooftop stairwell deck openings. */
	ANDROIDGAME2_API bool IsInRoofStairHole(float X, float Y, float Margin = 0.f);

	/** Descriptive zone name for a position on the open-air Grand Castle Rooftop (for live HUD). */
	ANDROIDGAME2_API const TCHAR* RoofZoneName(float X, float Y);

	/** Interior walkable floor area across Floors 1-5 (FloorFilter 0..4), Rooftop (RoofFloorIndex), or all (-1). */
	ANDROIDGAME2_API float InteriorWalkableAreaM2(int32 FloorFilter = 0);

	/** Room index containing (X, Y) on the floor matching FeetZ, or INDEX_NONE if inside a wall or outside. */
	ANDROIDGAME2_API int32 RoomAt(float X, float Y, float FeetZ = BaseZ + 1.f);

	/** Signed distance (metres) inside the 128 x 128 m castle interior (> 0 inside, <= 0 outside). */
	ANDROIDGAME2_API float DistanceInsideCastle(float X, float Y);

	/** True when (X, Y) lies inside any room or arched doorway passage on the given floor. */
	ANDROIDGAME2_API bool IsWalkableXY(float X, float Y, int32 Floor = 0);

	/** Walkable floor elevation (metres) at (X, Y, FeetZ), accounting for multi-floor slabs, switchback stairs & daises. */
	ANDROIDGAME2_API float FloorHeightAt(float X, float Y, float FeetZ = BaseZ + 1.f);
}
