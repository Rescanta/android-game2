#pragma once

#include "CoreMinimal.h"

/**
 * Finding the way through the Grand Castle's halls (GrandCastleLayout) without a navmesh: a grid of 1 m cells over every
 * storey, each free or blocked (walls, pillars, furniture), with the staircases and their landings, which join the storeys.
 * From every cell the way to a player is known (one distance field per player's cell, shared by all creatures, worked out
 * only as far as somebody needs it), and the next point to walk to is the furthest one on that way that can be reached in a
 * straight line. The open roof is the last storey; one added to GrandCastleLayout is in it by itself. Metres, castle-local. Plain C++ (tests); ALakeWorld
 * asks the physics which cells are free and says where wall-gun walls stand.
 */
class ANDROIDGAME2_API FGrandCastleNav
{
public:
	/** Room a creature needs around it (metres); the wide ones (giants, brutes) need more. */
	static constexpr float BodyRadius = 0.4f;
	static constexpr float WideRadius = 0.85f;

	/** IsFree(Feet, Radius): can a body that wide stand there? Asked once for every cell (twice near something). */
	void Build(TFunctionRef<bool(const FVector&, float)> IsFree);
	bool IsBuilt() const { return Cells.Num() > 0; }

	/** A wall-gun wall: its middle, the direction it runs along, half its length and thickness. */
	struct FWall
	{
		FVector2D Centre = FVector2D::ZeroVector;
		FVector2D Along = FVector2D(1.f, 0.f);
		float HalfLength = 2.75f;
		float HalfThickness = 0.2f;
		float FloorZ = 0.f;
	};
	/** The walls standing now: the way goes round them while there is a way round. */
	void SetWalls(const TArray<FWall>& Walls);

	struct FStep
	{
		/** Where to go next (feet; on the stairs its height is theirs). */
		FVector Point = FVector::ZeroVector;
		/** Length of the whole way on foot (metres), < 0 = there is none. */
		float Way = -1.f;
		/** Walls close every way there; Point is on the way as if they weren't there (so whoever walks it ends up at the wall in the way). */
		bool bWalledOff = false;
	};
	/** From From to To (both feet), over the stairs when they are on different storeys. */
	FStep Next(const FVector& From, const FVector& To, bool bWide = false);
	FVector2D NextPoint(const FVector& From, const FVector& To, bool* bOutWalledOff = nullptr);
	/** Length of the way on foot (metres); < 0 = none, or longer than Most (which saves looking through the whole castle). Walls from the wall gun don't count. */
	float WalkMetres(const FVector& From, const FVector& To, float Most = 0.f);

	/**
	 * Count places (feet) for a wave: at least MinMetres from every player, MinWalk..MaxWalk on foot from the nearest one, not on
	 * top of each other.
	 */
	TArray<FVector> SpawnPoints(const TArray<FVector>& Players, int32 Count, FRandomStream& Rng, float MinMetres = 20.f, float MinWalk = 24.f, float MaxWalk = 45.f);

	/** A free place on Floor (0-based; not on stairs) that is MinWalk..MaxWalk on foot from From, at random. False = none was found. */
	bool RandomSpot(const FVector& From, int32 Floor, float MinWalk, float MaxWalk, bool bWide, FRandomStream& Rng, FVector& OutFeet);
	/** The free place on Floor (not on stairs) nearest to XY; with room all round it if bWide. False = none within MaxMetres. */
	bool NearestFree(const FVector2D& XY, int32 Floor, bool bWide, FVector& OutFeet, float MaxMetres = 12.f) const;

	bool IsFreeAt(const FVector& Feet, bool bWide = false) const;

private:
	enum class EZone : uint8 { Blocked, Floor, Stairs, Landing };
	struct FCell
	{
		EZone Zone = EZone::Blocked;
		bool bWall = false;   // under a wall-gun wall now
		bool bNarrow = false; // too narrow for the wide ones
		float Z = 0.f;
		int32 Link = INDEX_NONE; // the top of a staircase <-> the storey above
	};
	struct FField
	{
		int32 Goal = INDEX_NONE;
		bool bWalls = false, bWide = false;
		uint32 Used = 0;
		TArray<int32> Distance; // 10 per metre; those up to Reached are final
		TArray<int32> Buckets[15];
		int32 Reached = 0;
		int32 Waiting = 0;
	};

	int32 CellAt(float X, float Y, int32 Floor) const;
	int32 CellAtFeet(const FVector& Feet) const;
	FVector2D Centre(int32 Cell) const;
	FVector PointOf(int32 Cell) const { return FVector(Centre(Cell), Cells[Cell].Z); }
	bool IsOpen(int32 Cell, bool bWalls, bool bWide) const { return Cell != INDEX_NONE && Cells[Cell].Zone != EZone::Blocked && !(bWalls && Cells[Cell].bWall) && !(bWide && Cells[Cell].bNarrow); }
	/** Neighbouring cells (or the same): can one walk from one to the other? */
	bool CanStep(int32 A, int32 B, bool bWalls, bool bWide) const;
	/** The cell over (X, Y) for somebody coming from Before: on its storey, or past the end of the stairs. */
	int32 CellFrom(int32 Before, float X, float Y) const;
	bool IsClearLine(int32 From, const FVector2D& A, const FVector2D& B, int32 To, bool bWalls, bool bWide) const;
	/** The free cell somebody at Feet stands in or next to. */
	int32 NearestOpen(const FVector& Feet, bool bWalls, bool bWide) const;
	/** The ways to Goal, worked out at least as far as Cell (or, without one, as far as Limit, 10 per metre). */
	const TArray<int32>& Field(int32 Goal, bool bWalls, bool bWide, int32 Cell, int32 Limit = MAX_int32);
	void Expand(FField& F, int32 Cell, int32 Limit);
	/** Only what hangs together is somewhere to go: a nook whose only way in is too narrow for the grid would be a place nobody
	 *  finds the way to (a player standing in it was safe, and no enemy could come any more). Whoever stands there counts as standing
	 *  in the nearest cell outside. */
	void DropPockets(bool bWide);
	template <typename FVisit> void ForNeighbours(int32 Cell, FVisit Visit) const;

	TArray<FCell> Cells;
	TArray<FField> Fields;
	TArray<FWall> CurrentWalls;
	uint32 Clock = 0;
};
