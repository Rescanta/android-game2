#pragma once

#include "CoreMinimal.h"

/**
 * Pure C++ deterministic 3-storey, 4-zone helical braided directed stone labyrinth generator and geometry math
 * (no engine objects, fully unit-tested in Tests/LabyrinthTests.cpp). All coordinates are in METRES.
 *
 * Why Level 1 is hard even with a minimap (and brutal without one):
 *  - 3 stacked overlapping storeys (19 x 19 x 3 = 1,083 cells, 95 x 95 m footprint, 15.2 m tall).
 *  - 4 interleaved helical wall-sealed zones (Zone 0 -> 1 -> 2 -> 3), each spanning ALL 3 storeys: adjacent
 *    corridors separated by one 0.8 m stone wall can be 100+ cells apart in the true directed escape path.
 *  - Bidirectional 16-step enclosed stone staircases form 3D vertical loops across floors within each zone.
 *  - Mandatory one-way drop shafts (including a 2-storey plunge from Floor 2 straight down to Floor 0) are the
 *    ONLY links between consecutive zones; players cannot jump back up (4.8 m drop vs 2.26 m max jump).
 *  - Identical-looking regression trap drop shafts drop careless players back into an earlier zone (zero
 *    softlocks: every reachable cell still has a guaranteed path to the Exit!).
 *  - Path-preserving braiding creates dozens of interlocking loops & wall islands so both Left-Hand and
 *    Right-Hand wall-following rules fail permanently.
 *  - Floors 0 & 1 have full stone ceilings with uniform non-directional lighting (no sun/sky compass); Floor 2
 *    has towering 5.6 m open-sky stone walls that cannot be jumped or peeked over, hiding the Golden Exit Archway
 *    until you turn into the final chamber.
 */
namespace LabyrinthLayout
{
	inline constexpr int32 GridX = 19;
	inline constexpr int32 GridY = 19;
	inline constexpr int32 NumFloors = 3;
	inline constexpr int32 NumZones = 4;

	inline constexpr float CellSizeM = 5.0f;
	inline constexpr float WallThickM = 0.80f;
	inline constexpr float HalfWallM = WallThickM * 0.5f;
	inline constexpr float ClearWidthM = CellSizeM - WallThickM; // 4.20 m
	inline constexpr float FloorHeightM = 4.80f;                 // 0.0 / 4.8 / 9.6 m
	inline constexpr float SlabThickM = 0.50f;                   // headroom 4.30 m on Floors 0 & 1
	inline constexpr float TopWallHeightM = 5.60f;               // open-sky walls on Floor 2: 9.6 .. 15.2 m
	inline constexpr float HalfExtentM = GridX * CellSizeM * 0.5f; // 47.5 m
	inline constexpr float WorldHalfM = HalfExtentM + 12.f;

	inline constexpr int32 StairSteps = 16;                      // 16 steps x 0.30 m rise x 0.50 m tread (~31 deg)
	inline constexpr float StairLandingM = 1.00f;                // 1.0 m flat entry + 1.0 m flat top landing
	inline constexpr float StairRunM = 2.f * CellSizeM - 2.f * StairLandingM; // 8.0 m
	inline constexpr float DropHoleHalfM = 1.60f;                // 3.20 x 3.20 m drop shaft opening
	inline constexpr float ExitTriggerRadiusM = 2.10f;

	/** Cardinal directions in grid XY: 0=+X (East), 1=-X (West), 2=+Y (North), 3=-Y (South). */
	inline constexpr uint8 DirE = 0;
	inline constexpr uint8 DirW = 1;
	inline constexpr uint8 DirN = 2;
	inline constexpr uint8 DirS = 3;

	inline constexpr int32 DirDX[4] = { 1, -1, 0, 0 };
	inline constexpr int32 DirDY[4] = { 0, 0, 1, -1 };
	inline constexpr uint8 DirOpp[4] = { 1, 0, 3, 2 };
	inline constexpr uint8 DirBit[4] = { 1, 2, 4, 8 };

	enum class ECellRole : uint8
	{
		Normal,
		StairLowerA,     // bottom entry half of a 2-cell stairwell on Floor f (ascends in StairDir)
		StairLowerB,     // solid masonry underneath upper half of stairwell on Floor f (not walkable)
		StairUpperA,     // open vertical stairwell void above StairLowerA on Floor f+1 (not entered on f+1)
		StairUpperB,     // top landing half of stairwell on Floor f+1 (exits in StairDir)
		DropTop,         // dead-end alcove with a floor hole dropping down to DropTargetFloor
		DropPassThrough, // enclosed vertical shaft on Floor 1 for a 2-storey plunge (all 4 walls closed)
		DropLanding,     // normal walkable floor at bottom of a drop shaft (open ceiling hole above)
		Start,
		Exit
	};

	struct FCell
	{
		uint8 Zone = 0;
		uint8 OpenMask = 0;
		ECellRole Role = ECellRole::Normal;
		int8 StairDir = -1;
		int8 DropTargetFloor = -1;
		bool bTrapDrop = false;

		bool IsOpen(int32 Dir) const { return (OpenMask & DirBit[Dir]) != 0; }
		void SetOpen(int32 Dir) { OpenMask |= DirBit[Dir]; }
		void SetClosed(int32 Dir) { OpenMask &= ~DirBit[Dir]; }
	};

	struct FCellCoord
	{
		int32 X = 0, Y = 0, Floor = 0;
		bool operator==(const FCellCoord& O) const { return X == O.X && Y == O.Y && Floor == O.Floor; }
		bool operator!=(const FCellCoord& O) const { return !(*this == O); }
	};

	struct FStaircase
	{
		int32 AX = 0, AY = 0; // lower entry cell
		int32 BX = 0, BY = 0; // upper landing cell (= A + Dir)
		int32 LowerFloor = 0; // connects LowerFloor <-> LowerFloor + 1
		int32 Dir = 0;        // direction of ascent (0..3)
		uint8 Zone = 0;
	};

	struct FDropShaft
	{
		int32 X = 0, Y = 0;
		int32 TopFloor = 1;
		int32 BottomFloor = 0;
		int32 EntryDir = 0;   // direction FROM TopFloor entry corridor INTO (X, Y) (so open side is Opp(EntryDir))
		uint8 FromZone = 0;
		uint8 ToZone = 0;
		bool bTrap = false;   // true = regression trap to an earlier zone
	};

	/** Summary of graph difficulty metrics (computed by Analyze and verified by automation tests). */
	struct FMetrics
	{
		bool bSolvable = false;
		bool bZeroSoftlocks = false;
		int32 ShortestPathSteps = 0;
		int32 ShortestPathFloorChanges = 0;
		int32 ShortestPathDrops = 0;
		int32 ReachableCells = 0;
		int32 BraidedLoops = 0;
		int32 StaircaseCount = 0;
		int32 ForwardDropCount = 0;
		int32 TrapDropCount = 0;
		bool bLeftHandEscapes = false;
		bool bRightHandEscapes = false;
	};

	/** Complete deterministic 3D labyrinth description for one level. */
	struct ANDROIDGAME2_API FMaze
	{
		int32 Level = 1;
		TArray<FCell> Cells; // size = GridX * GridY * NumFloors
		FCellCoord StartCell;
		FCellCoord ExitCell;
		TArray<FStaircase> Stairs;
		TArray<FDropShaft> Drops;

		static bool InBounds(int32 X, int32 Y, int32 Floor = 0)
		{
			return X >= 0 && X < GridX && Y >= 0 && Y < GridY && Floor >= 0 && Floor < NumFloors;
		}
		static int32 Index(int32 X, int32 Y, int32 Floor)
		{
			return (Floor * GridY + Y) * GridX + X;
		}
		static FCellCoord FromIndex(int32 Idx)
		{
			const int32 PerFloor = GridX * GridY;
			const int32 F = Idx / PerFloor;
			const int32 Rem = Idx % PerFloor;
			return { Rem % GridX, Rem / GridX, F };
		}

		const FCell& At(int32 X, int32 Y, int32 Floor) const { return Cells[Index(X, Y, Floor)]; }
		FCell& At(int32 X, int32 Y, int32 Floor) { return Cells[Index(X, Y, Floor)]; }

		/** World-local metres: cell centre XY and floor surface Z. */
		static FVector2D CellCenterXY(int32 X, int32 Y)
		{
			return FVector2D((X - (GridX - 1) * 0.5f) * CellSizeM, (Y - (GridY - 1) * 0.5f) * CellSizeM);
		}
		static float FloorZ(int32 Floor) { return Floor * FloorHeightM; }
		static FVector CellFloorPos(const FCellCoord& C)
		{
			const FVector2D XY = CellCenterXY(C.X, C.Y);
			return FVector(XY.X, XY.Y, FloorZ(C.Floor));
		}
		/** Converts world-local XY metres into grid cell coordinates (clamped to [0..Grid-1]). */
		static FIntPoint WorldToCell(float X, float Y);

		/** Player spawn position (metres, feet on floor) and initial yaw looking down an open passage. */
		FVector PlayerSpawnMetres() const;
		float PlayerSpawnYawDeg() const;
		FVector ExitPositionMetres() const { return CellFloorPos(ExitCell); }
		bool IsAtExit(const FVector& LocalMetres) const;

		/** Walkable floor/stair Z underneath (X, Y, Z) in labyrinth-local metres. */
		float FloorBelow(float X, float Y, float Z) const;

		/** True when a closed solid stone wall stands on the grid border between two cells (or outer perimeter). */
		bool HasWallX(int32 Floor, int32 EdgeX, int32 Y) const; // vertical wall at X = EdgeX (0..GridX), spanning cell Y
		bool HasWallY(int32 Floor, int32 X, int32 EdgeY) const; // horizontal wall at Y = EdgeY (0..GridY), spanning cell X

		/** Directed outgoing navigation edges from cell Idx (corridors, bidirectional stairs, one-way drop shafts). */
		void GetNeighbors(int32 Idx, TArray<int32>& OutNeighbors) const;

		/** Computes the exact shortest directed path from Start to Exit (empty if unsolvable). */
		TArray<FCellCoord> FindShortestPath() const;

		/** Runs full mathematical verification: solvability, zero-softlocks, path length, loops & wall-follower tests. */
		FMetrics Analyze() const;

		/** Builds a deterministic Labyrinth level (Level 1 = the brutal 3-storey 4-zone helical labyrinth). */
		static FMaze Generate(int32 InLevel = 1);
	};

	/** Cached Level 1 maze (fast singleton access for LakeTerrain / LakeWorld / tests without rebuilding each query). */
	ANDROIDGAME2_API const FMaze& GetMaze(int32 Level = 1);
}
