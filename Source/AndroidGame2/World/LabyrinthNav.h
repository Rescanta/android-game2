#pragma once

#include "CoreMinimal.h"

namespace LabyrinthLayout { struct FMaze; }

/**
 * The enemies' way through a labyrinth (LabyrinthLayout::FMaze), known from the plan itself: from cell to cell through its
 * openings, up and down its stairs and down its drop shafts (flyers: up them too, and over the walls where a storey has no
 * roof). One-way gates and doors that are still locked are walls for them. Metres, labyrinth-local. Plain C++ (tests:
 * Labyrinth.Nav); ALakeWorld::GetLabyrinthNav keeps one.
 */
class ANDROIDGAME2_API FLabyrinthNav
{
public:
	/** Flyers keep their middle this high above the floor in the corridors, and this far above the walls of an open storey. */
	static constexpr float FlyHeightM = 2.2f;
	static constexpr float OverWallsM = 1.5f;
	/** So close on foot a flyer comes round the corner instead of over the walls (cells). */
	static constexpr int32 FlyRoundCells = 3;

	/** bOpenTop: the top storey has no roof. */
	void Build(const LabyrinthLayout::FMaze& InMaze, bool bInOpenTop);
	bool IsBuilt() const { return Maze != nullptr; }
	/** FRun::bOpen (per gate): the doors opened so far. */
	void SetOpenDoors(const TArray<bool>& Open);

	/** The cell somebody with these feet is in (on a flight of stairs: its lower or upper half). */
	int32 CellOf(const FVector& Feet) const;
	/** Cells to go from one cell / place to the other, -1 = no way. */
	int32 StepsBetween(int32 From, int32 To, bool bFly) const;
	int32 Steps(const FVector& From, const FVector& To, bool bFly) const { return StepsBetween(CellOf(From), CellOf(To), bFly); }

	/** Where to walk next. OutSteps = cells to go (-1: no way there, it stays where it is). */
	FVector2D NextPoint(const FVector& From, const FVector& To, float BodyRadius, int32* OutSteps = nullptr) const;
	/** Where to fly next (the middles of both bodies): false = straight at them. */
	bool NextFlyPoint(const FVector& From, const FVector& To, FVector& OutPoint, int32* OutSteps = nullptr) const;

	/** Cells one can stand in whose way to there is MinSteps..MaxSteps cells long, nearest first. */
	TArray<int32> CellsAround(const FVector& Feet, int32 MinSteps, int32 MaxSteps, bool bFly) const;
	/** Somebody waiting there paces to and fro between his cell and this one: at most PatrolCells down one of its corridors,
	 *  Random01 picks which. INDEX_NONE = nowhere to go. */
	static constexpr int32 PatrolCells = 2;
	int32 PatrolCell(const FVector& Feet, float Random01) const;
	/** The middle of a cell, on its floor. */
	FVector CellFloor(int32 Cell) const;
	/** Has this storey the sky over it? */
	bool IsOpenAbove(const FVector& Feet) const;

private:
	struct FField
	{
		int32 Goal = INDEX_NONE;
		bool bFly = false;
		uint32 Used = 0;
		TArray<int32> Steps; // to the goal, -1 = no way
	};
	void Link();
	const TArray<int32>& Field(int32 Goal, bool bFly) const;
	/** The next cell on the way, INDEX_NONE = none / already there. */
	int32 NextCell(int32 From, int32 To, bool bFly) const;
	/** Between the walls of one straight corridor (or in one cell): a straight line goes there. */
	bool IsStraightTo(int32 From, int32 To) const;
	bool HasShaftAbove(int32 Cell) const;

	const LabyrinthLayout::FMaze* Maze = nullptr;
	bool bOpenTop = true;
	TArray<bool> OpenDoors;
	/** Per cell: where one can go from it (walkers / flyers), and from where one can come into it. */
	TArray<TArray<int32>> Out[2], In[2];
	mutable TArray<FField> Fields;
	mutable uint32 Clock = 0;
};
