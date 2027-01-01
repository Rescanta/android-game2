#pragma once

#include "CoreMinimal.h"

/**
 * The Labyrinth levels' mazes: level 1 is generated here (below), levels 2-38 are the sketches in SourceArt/Mazes
 * (LabyrinthSketches.inl, made by tools/art/mazes.py --game), of any size, with 1-3 storeys, locked doors + keys, one-way gates and
 * holes in the floor.
 *
 * Level 1: pure C++ deterministic 3-storey, 4-zone helical braided directed stone labyrinth generator and geometry math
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
	/** Level 1's size (other levels: FMaze::SizeX / SizeY / Floors). */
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
	inline constexpr float WorldMarginM = 12.f;                  // the world goes on this far past the outer walls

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
		Exit,
		Void             // not part of the maze (outside the round tower's walls)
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

	/** A locked door or a one-way gate in the opening between cell (X, Y) and its neighbour in direction Dir. */
	struct FGate
	{
		int32 X = 0, Y = 0, Floor = 0;
		int32 Dir = 0;   // one-way gate: the only way through, (X, Y) -> neighbour
		int32 Key = -1;  // door: the key it needs (0, 1, 2); -1 = one-way gate
		bool IsDoor() const { return Key >= 0; }
	};

	struct FMazeKey
	{
		int32 X = 0, Y = 0, Floor = 0;
		int32 Key = 0;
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
		int32 SizeX = GridX, SizeY = GridY, Floors = NumFloors;
		/** Levels 2+: the shortest way out tools/art/mazes.py found (tests: this code must find the same). */
		int32 SketchSteps = 0;
		TArray<FCell> Cells; // size = SizeX * SizeY * Floors
		FCellCoord StartCell;
		FCellCoord ExitCell;
		TArray<FStaircase> Stairs;
		TArray<FDropShaft> Drops;
		TArray<FGate> Gates;
		TArray<FMazeKey> Keys;

		float HalfX() const { return SizeX * CellSizeM * 0.5f; }
		float HalfY() const { return SizeY * CellSizeM * 0.5f; }
		bool IsSketch() const { return SketchSteps > 0; }

		bool InBounds(int32 X, int32 Y, int32 Floor = 0) const
		{
			return X >= 0 && X < SizeX && Y >= 0 && Y < SizeY && Floor >= 0 && Floor < Floors;
		}
		int32 Index(int32 X, int32 Y, int32 Floor) const
		{
			return (Floor * SizeY + Y) * SizeX + X;
		}
		FCellCoord FromIndex(int32 Idx) const
		{
			const int32 PerFloor = SizeX * SizeY;
			const int32 F = Idx / PerFloor;
			const int32 Rem = Idx % PerFloor;
			return { Rem % SizeX, Rem / SizeX, F };
		}

		const FCell& At(int32 X, int32 Y, int32 Floor) const { return Cells[Index(X, Y, Floor)]; }
		FCell& At(int32 X, int32 Y, int32 Floor) { return Cells[Index(X, Y, Floor)]; }

		/** World-local metres: cell centre XY and floor surface Z. */
		FVector2D CellCenterXY(int32 X, int32 Y) const
		{
			return FVector2D((X - (SizeX - 1) * 0.5f) * CellSizeM, (Y - (SizeY - 1) * 0.5f) * CellSizeM);
		}
		static float FloorZ(int32 Floor) { return Floor * FloorHeightM; }
		FVector CellFloorPos(const FCellCoord& C) const
		{
			const FVector2D XY = CellCenterXY(C.X, C.Y);
			return FVector(XY.X, XY.Y, FloorZ(C.Floor));
		}
		/** Converts world-local XY metres into grid cell coordinates (clamped to [0..Grid-1]). */
		FIntPoint WorldToCell(float X, float Y) const;
		/** The storey somebody whose feet are this high walks on. */
		int32 FloorAt(float Z) const;
		/** The middle of a gate (metres, on the floor) and the direction through it. */
		FVector GatePos(const FGate& G) const;

		/** Player spawn position (metres, feet on floor) and initial yaw looking down an open passage. */
		FVector PlayerSpawnMetres() const;
		float PlayerSpawnYawDeg() const;
		FVector ExitPositionMetres() const { return CellFloorPos(ExitCell); }
		bool IsAtExit(const FVector& LocalMetres) const;

		/** Walkable floor/stair Z underneath (X, Y, Z) in labyrinth-local metres. */
		float FloorBelow(float X, float Y, float Z) const;

		/** True when a closed solid stone wall stands on the grid border between two cells (or outer perimeter). */
		bool HasWallX(int32 Floor, int32 EdgeX, int32 Y) const; // vertical wall at X = EdgeX (0..SizeX), spanning cell Y
		bool HasWallY(int32 Floor, int32 X, int32 EdgeY) const; // horizontal wall at Y = EdgeY (0..SizeY), spanning cell X

		/** Directed outgoing navigation edges from cell Idx (corridors, bidirectional stairs, one-way drop shafts). */
		void GetNeighbors(int32 Idx, TArray<int32>& OutNeighbors) const;

		/** The key (0, 1, 2) needed to go from one cell to the next, -1 = none. */
		int32 KeyNeeded(int32 FromIdx, int32 ToIdx) const;
		/** Where one step in this direction leads (stairs too), -1 = nowhere (wall, or a gate against its direction). */
		int32 Step(int32 Idx, int32 Dir) const;
		/** A state = cell + Num() x the keys held (bits): what can be reached from it in one step. */
		int32 NumStates() const { return Cells.Num() << Keys.Num(); }
		int32 StartState() const { return PickUp(Index(StartCell.X, StartCell.Y, StartCell.Floor), 0); }
		int32 PickUp(int32 Idx, int32 Held) const;
		void GetNextStates(int32 State, TArray<int32>& Out) const;

		/**
		 * Every cell of which something could be seen from somewhere in this cell or one step further (all storeys: through staircases
		 * and holes too). Rather too many than too few: walls count as thin. Per cell 1 = yes.
		 */
		TArray<uint8> CellsInSight(int32 Idx) const;

		/** Computes the exact shortest directed path from Start to Exit (empty if unsolvable). */
		TArray<FCellCoord> FindShortestPath() const;

		/** Runs full mathematical verification: solvability, zero-softlocks, path length, loops & wall-follower tests. */
		FMetrics Analyze() const;

		/** The maze of this level: 1 = the brutal 3-storey 4-zone helical labyrinth, 2+ = the sketches. */
		static FMaze Generate(int32 InLevel = 1);
		/** Reads the text format of SourceArt/Mazes/README.md. False (+ OutError) if it isn't a proper maze. */
		static bool FromText(const FString& Text, FMaze& Out, FString& OutError);
	};

	/** The level's maze, made once (levels past the last one: the last one). */
	ANDROIDGAME2_API const FMaze& GetMaze(int32 Level = 1);
	/** Levels there are (1 + the sketches), and a sketch's title ("The long way"). */
	ANDROIDGAME2_API int32 NumLevels();
	ANDROIDGAME2_API FString SketchTitle(int32 Level);

	/**
	 * What moves in a labyrinth while it is played: keys taken, doors opened, one-way gates opening for whoever stands in front of
	 * them and shutting behind them. Plain C++; ALakeWorld shows it.
	 */
	struct ANDROIDGAME2_API FRun
	{
		/** A gate shuts once the player is this far past it (clear of the bars: half a wall + the player's own width). */
		static constexpr float ShutPastM = 0.95f;
		static constexpr float KeyReachM = 1.5f;
		/** How far from a locked door one is told which key it needs. */
		static constexpr float LockedHintM = 2.6f;
		static constexpr float OpenSeconds = 0.3f;

		struct FEvents
		{
			int32 KeyTaken = -1;     // this key was just picked up
			int32 DoorOpened = -1;   // the door with this key just opened
			int32 LockedDoor = -1;   // standing at this door without its key
			int32 GateOpened = -1;   // one-way gate (index) starts to open / has just shut
			int32 GateShut = -1;
		};

		int32 Held = 0;              // keys, bits
		TArray<bool> bOpen;          // per gate: nothing in the way
		TArray<float> Lowered;       // per gate: 0 = shut .. 1 = sunk into the ground (what is seen)

		void Begin(const FMaze& Maze);
		FEvents Tick(const FMaze& Maze, const FVector& FeetM, float DeltaSeconds) { return Tick(Maze, MakeArrayView(&FeetM, 1), DeltaSeconds); }
		/** Two players: keys belong to both, whoever stands at a gate opens it. */
		FEvents Tick(const FMaze& Maze, TArrayView<const FVector> FeetM, float DeltaSeconds);
		/** The joined phone, which only shows what the host says: the keys held and the gates open, as bits. */
		void Show(uint32 Keys, uint32 OpenGates, float DeltaSeconds);
		uint32 OpenBits() const;
		bool HasKey(int32 Key) const { return (Held >> Key & 1) != 0; }
	};
}
