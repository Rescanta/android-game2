#pragma once

#include "CoreMinimal.h"

/**
 * Finding the way through the Grand Castle's halls (GrandCastleLayout) without a navmesh: a grid of 1 m cells over the
 * whole floor, each free or blocked (walls, pillars, furniture), with the four staircases and their landings. From
 * every cell the way to a player is known (one distance field per player's cell, shared by all creatures), and the next
 * point to walk to is the furthest one on that way that can be reached in a straight line. Metres, castle-local. Plain
 * C++ (tests); ALakeWorld asks the physics which cells are free and says where wall-gun walls stand.
 */
class ANDROIDGAME2_API FGrandCastleNav
{
public:
	/** Room a creature needs around it (metres). */
	static constexpr float BodyRadius = 0.4f;

	/** IsFree(Feet): can a body stand there? Asked once for every cell. */
	void Build(TFunctionRef<bool(const FVector&)> IsFree);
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

	/**
	 * Where to walk next from From to To (both feet). bOutWalledOff: walls close every way there; the point is on the
	 * way as if they weren't there (so whoever walks it ends up at the wall in the way).
	 */
	FVector2D NextPoint(const FVector& From, const FVector& To, bool* bOutWalledOff = nullptr);
	/** Length of the way on foot (metres); < 0 = none. Walls from the wall gun don't count. */
	float WalkMetres(const FVector& From, const FVector& To);

	/**
	 * Count places on the floor for a wave: at least MinMetres from every player, MinWalk..MaxWalk on foot from the nearest
	 * one, not on top of each other.
	 */
	TArray<FVector2D> SpawnPoints(const TArray<FVector>& Players, int32 Count, FRandomStream& Rng, float MinMetres = 20.f, float MinWalk = 24.f, float MaxWalk = 45.f);

	bool IsFreeAt(const FVector& Feet) const;

private:
	enum class EZone : uint8 { Blocked, Floor, Stairs, Landing };
	struct FCell
	{
		EZone Zone = EZone::Blocked;
		bool bWall = false;  // under a wall-gun wall now
		float Z = 0.f;
	};
	struct FField
	{
		int32 Goal = INDEX_NONE;
		bool bWalls = false;
		uint32 Used = 0;
		TArray<int32> Distance; // 10 per metre
	};

	int32 CellAt(float X, float Y) const;
	FVector2D Centre(int32 Cell) const;
	bool IsOpen(int32 Cell, bool bWalls) const { return Cell != INDEX_NONE && Cells[Cell].Zone != EZone::Blocked && !(bWalls && Cells[Cell].bWall); }
	/** Neighbouring cells (or the same): can one walk from one to the other? */
	bool CanStep(int32 A, int32 B, bool bWalls) const;
	bool IsClearLine(const FVector2D& A, const FVector2D& B, bool bWalls) const;
	/** The free cell somebody at Feet stands in or next to. */
	int32 NearestOpen(const FVector& Feet, bool bWalls) const;
	const TArray<int32>& Field(int32 Goal, bool bWalls);

	TArray<FCell> Cells;
	TArray<FField> Fields;
	TArray<FWall> CurrentWalls;
	uint32 Clock = 0;
};
