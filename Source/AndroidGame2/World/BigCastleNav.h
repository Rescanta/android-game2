#pragma once

#include "CoreMinimal.h"
#include "World/GrandCastleNav.h"

/**
 * Finding the way through the BIG CASTLE (BigCastleLayout) without a navmesh, as FGrandCastleNav does in the Grand Castle: 1 m cells, but a
 * place can have several floors over each other at any height (sunken halls, balconies, stairs, floor 2), and which cell leads to which is
 * found out once by asking the physics. Metres, castle-local. Plain C++; ALakeWorld asks the physics.
 */
class ANDROIDGAME2_API FBigCastleNav
{
public:
	static constexpr float BodyRadius = 0.4f;
	using FStep = FGrandCastleNav::FStep;
	using FWall = FGrandCastleNav::FWall;

	/** IsFree(Feet): can somebody stand there? CanWalk(From, To): from one cell's middle to the next one's (feet)? */
	void Build(TFunctionRef<bool(const FVector&)> IsFree, TFunctionRef<bool(const FVector&, const FVector&)> CanWalk);
	bool IsBuilt() const { return Cells.Num() > 0; }
	/** The wall-gun walls standing now: the way goes round them while there is a way round. */
	void SetWalls(const TArray<FWall>& Walls);

	/** Where to go next on the way from From to To (both feet). */
	FStep Next(const FVector& From, const FVector& To);
	/** Length of the way on foot; < 0 = none. */
	float WalkMetres(const FVector& From, const FVector& To);

	/** Count places (feet) MinWalk..MaxWalk on foot from the nearest player and at least MinStraight from every one, where IsHidden says yes
	 *  while there are such; further away when there are too few. */
	TArray<FVector> SpawnPoints(const TArray<FVector>& Players, int32 Count, FRandomStream& Rng, float MinStraight, float MinWalk, float MaxWalk,
		TFunctionRef<bool(const FVector&)> IsHidden);

	/** The free place nearest to Feet (false = none near). */
	bool NearestFree(const FVector& Feet, FVector& OutFeet) const;
	int32 CountOpen() const;

private:
	struct FCell
	{
		float Z = 0.f;
		bool bOpen = false;
		bool bWall = false;
		int32 To[8] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	};
	struct FField
	{
		int32 Goal = INDEX_NONE;
		bool bWalls = false;
		uint32 Used = 0;
		TArray<int32> Distance; // 10 per metre; those below Reached are final
		TArray<int32> Buckets[15];
		int32 Reached = 0;
		int32 Waiting = 0;
	};
	static int32 ColumnAt(float X, float Y);
	FVector PointOf(int32 Cell) const;
	bool IsOpen(int32 Cell, bool bWalls) const { return Cell != INDEX_NONE && Cells[Cell].bOpen && !(bWalls && Cells[Cell].bWall); }
	int32 NearestOpen(const FVector& Feet, bool bWalls) const;
	/** The cell in the column of (X, Y), next to From; From itself in its own column. */
	int32 StepTo(int32 From, float X, float Y, bool bWalls) const;
	bool IsClearLine(int32 From, const FVector2D& A, const FVector2D& B, int32 To, bool bWalls) const;
	const TArray<int32>& Field(int32 Goal, bool bWalls, int32 Cell, int32 Limit = MAX_int32 - 1);
	void DropPockets();

	TArray<FCell> Cells;
	TArray<FField> Fields;
	TArray<FWall> CurrentWalls;
	uint32 Clock = 0;
};
