#include "World/GrandCastleNav.h"

#include "World/GrandCastleLayout.h"

namespace GrandCastleNavLocal
{
	constexpr int32 Side = 128;                 // 1 m cells over the 128 x 128 m floor
	constexpr float Min = -64.f;
	constexpr int32 Far = MAX_int32;            // no way there
	constexpr float MaxStepUp = 0.75f;          // from one cell to the next (the stairs rise 0.5 m a metre)
	constexpr int32 MaxFields = 6;
	const FIntPoint Steps[8] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
}

int32 FGrandCastleNav::CellAt(float X, float Y) const
{
	using namespace GrandCastleNavLocal;
	const int32 IX = FMath::FloorToInt(X - Min), IY = FMath::FloorToInt(Y - Min);
	return IX >= 0 && IX < Side && IY >= 0 && IY < Side ? IX * Side + IY : INDEX_NONE;
}

FVector2D FGrandCastleNav::Centre(int32 Cell) const
{
	using namespace GrandCastleNavLocal;
	return FVector2D(Min + Cell / Side + 0.5f, Min + Cell % Side + 0.5f);
}

void FGrandCastleNav::Build(TFunctionRef<bool(const FVector&)> IsFree)
{
	using namespace GrandCastleNavLocal;
	Cells.Reset();
	Cells.SetNum(Side * Side);
	Fields.Reset();
	CurrentWalls.Reset();
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		const FVector2D P = Centre(i);
		if (!GrandCastleLayout::IsWalkableXY(P.X, P.Y))
		{
			continue;
		}
		FCell& C = Cells[i];
		EZone Zone = EZone::Floor;
		for (const GrandCastleLayout::FGrandStairSpec& S : GrandCastleLayout::GrandStairs())
		{
			if (S.Floor != 0)
			{
				continue;
			}
			const float LoX = FMath::Min(S.StartX, S.EndX), HiX = FMath::Max(S.StartX, S.EndX);
			if (P.X >= S.LandX0 && P.X <= S.LandX1 && P.Y >= S.LandY0 && P.Y <= S.LandY1)
			{
				Zone = EZone::Landing;
			}
			else if (P.X >= LoX && P.X <= HiX
				&& ((P.Y >= S.Y0 && P.Y <= S.Y1) || (S.bOpenToNextFloor && P.Y >= S.UpperY0 && P.Y <= S.UpperY1)))
			{
				Zone = EZone::Stairs;
			}
		}
		C.Z = GrandCastleLayout::FloorHeightAt(P.X, P.Y, GrandCastleLayout::BaseZ + 4.f);
		C.Zone = IsFree(FVector(P, C.Z)) ? Zone : EZone::Blocked;
	}
}

void FGrandCastleNav::SetWalls(const TArray<FWall>& Walls)
{
	bool bSame = Walls.Num() == CurrentWalls.Num();
	for (int32 i = 0; bSame && i < Walls.Num(); ++i)
	{
		bSame = Walls[i].Centre.Equals(CurrentWalls[i].Centre, 0.01f) && Walls[i].Along.Equals(CurrentWalls[i].Along, 0.01f);
	}
	if (bSame)
	{
		return;
	}
	CurrentWalls = Walls;
	Fields.RemoveAll([](const FField& F) { return F.bWalls; });
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		Cells[i].bWall = false;
		for (const FWall& W : Walls)
		{
			const FVector2D D = Centre(i) - W.Centre;
			const float A = FMath::Abs(D | W.Along), B = FMath::Abs(D | FVector2D(-W.Along.Y, W.Along.X));
			// (Thick enough that no line of cells slips through a wall standing at an angle.)
			Cells[i].bWall |= A <= W.HalfLength + BodyRadius && B <= FMath::Max(W.HalfThickness + BodyRadius, 0.71f) && FMath::Abs(Cells[i].Z - W.FloorZ) < 2.f;
		}
	}
}

bool FGrandCastleNav::CanStep(int32 A, int32 B, bool bWalls) const
{
	using namespace GrandCastleNavLocal;
	if (!IsOpen(A, bWalls) || !IsOpen(B, bWalls))
	{
		return false;
	}
	if (A == B)
	{
		return true;
	}
	const int32 DX = B / Side - A / Side, DY = B % Side - A % Side;
	if (FMath::Abs(DX) > 1 || FMath::Abs(DY) > 1 || FMath::Abs(Cells[A].Z - Cells[B].Z) > MaxStepUp)
	{
		return false;
	}
	if (Cells[A].Zone != Cells[B].Zone && DY != 0)
	{
		return false; // on and off the stairs only at their ends (they climb along X; handrails at the sides)
	}
	if (DX != 0 && DY != 0)
	{
		// Not across a corner.
		const int32 C1 = A + DX * Side, C2 = A + DY;
		return IsOpen(C1, bWalls) && IsOpen(C2, bWalls) && Cells[C1].Zone == Cells[A].Zone && Cells[C2].Zone == Cells[A].Zone;
	}
	return true;
}

bool FGrandCastleNav::IsClearLine(const FVector2D& A, const FVector2D& B, bool bWalls) const
{
	const float Length = FVector2D::Distance(A, B);
	if (Length < 0.01f)
	{
		return true;
	}
	const FVector2D Side = FVector2D(-(B - A).Y, (B - A).X) / Length * 0.3f;
	const int32 Count = FMath::CeilToInt(Length / 0.25f);
	for (const float Track : { 0.f, 1.f, -1.f })
	{
		int32 Before = INDEX_NONE;
		for (int32 i = 0; i <= Count; ++i)
		{
			const FVector2D P = FMath::Lerp(A, B, float(i) / Count) + Side * Track;
			const int32 Cell = CellAt(P.X, P.Y);
			if (Track != 0.f && i == 0 && !IsOpen(Cell, bWalls))
			{
				continue; // it stands right by something: only what lies ahead matters
			}
			if (!IsOpen(Cell, bWalls) || (Before != INDEX_NONE && !CanStep(Before, Cell, bWalls)))
			{
				return false;
			}
			Before = Cell;
		}
	}
	return true;
}

int32 FGrandCastleNav::NearestOpen(const FVector& Feet, bool bWalls) const
{
	using namespace GrandCastleNavLocal;
	int32 Best = INDEX_NONE;
	float BestCost = TNumericLimits<float>::Max();
	const int32 X0 = FMath::FloorToInt(Feet.X - Min), Y0 = FMath::FloorToInt(Feet.Y - Min);
	for (int32 X = FMath::Max(0, X0 - 4); X <= FMath::Min(Side - 1, X0 + 4); ++X)
	{
		for (int32 Y = FMath::Max(0, Y0 - 4); Y <= FMath::Min(Side - 1, Y0 + 4); ++Y)
		{
			const int32 Cell = X * Side + Y;
			if (!IsOpen(Cell, bWalls))
			{
				continue;
			}
			// (Somebody up on a table belongs to the floor beside it, somebody in the air over the stairs to the stairs.)
			const float Cost = FVector2D::Distance(Centre(Cell), FVector2D(Feet)) + 1.5f * FMath::Max(0.f, FMath::Abs(Cells[Cell].Z - float(Feet.Z)) - 0.4f);
			if (Cost < BestCost)
			{
				BestCost = Cost;
				Best = Cell;
			}
		}
	}
	return Best;
}

const TArray<int32>& FGrandCastleNav::Field(int32 Goal, bool bWalls)
{
	using namespace GrandCastleNavLocal;
	++Clock;
	int32 Oldest = 0;
	for (int32 i = 0; i < Fields.Num(); ++i)
	{
		if (Fields[i].Goal == Goal && Fields[i].bWalls == bWalls)
		{
			Fields[i].Used = Clock;
			return Fields[i].Distance;
		}
		Oldest = Fields[i].Used < Fields[Oldest].Used ? i : Oldest;
	}
	if (Fields.Num() < MaxFields)
	{
		Oldest = Fields.AddDefaulted();
	}
	FField& F = Fields[Oldest];
	F.Goal = Goal;
	F.bWalls = bWalls;
	F.Used = Clock;
	F.Distance.Init(Far, Cells.Num());
	F.Distance[Goal] = 0;
	// Dijkstra with a ring of buckets: a step costs 10 or 14.
	TArray<int32> Buckets[15];
	Buckets[0].Add(Goal);
	int32 Waiting = 1;
	for (int32 D = 0; Waiting > 0; ++D)
	{
		TArray<int32>& Now = Buckets[D % 15];
		for (int32 n = 0; n < Now.Num(); ++n)
		{
			const int32 Cell = Now[n];
			if (F.Distance[Cell] != D)
			{
				continue; // reached a shorter way since
			}
			for (const FIntPoint& S : Steps)
			{
				const int32 X = Cell / Side + S.X, Y = Cell % Side + S.Y;
				if (X < 0 || X >= Side || Y < 0 || Y >= Side)
				{
					continue;
				}
				const int32 Next = X * Side + Y, Cost = D + (S.X && S.Y ? 14 : 10);
				if (Cost < F.Distance[Next] && CanStep(Cell, Next, bWalls))
				{
					F.Distance[Next] = Cost;
					Buckets[Cost % 15].Add(Next);
					++Waiting;
				}
			}
		}
		Waiting -= Now.Num();
		Now.Reset();
	}
	return F.Distance;
}

FVector2D FGrandCastleNav::NextPoint(const FVector& From, const FVector& To, bool* bOutWalledOff)
{
	using namespace GrandCastleNavLocal;
	const FVector2D Me(From), Goal2D(To);
	if (bOutWalledOff)
	{
		*bOutWalledOff = false;
	}
	bool bWalls = CurrentWalls.Num() > 0;
	int32 Start = NearestOpen(From, bWalls), Goal = NearestOpen(To, bWalls);
	if (bWalls && (Start == INDEX_NONE || Goal == INDEX_NONE || Field(Goal, true)[Start] == Far))
	{
		bWalls = false;
		Start = NearestOpen(From, false);
		Goal = NearestOpen(To, false);
		if (bOutWalledOff)
		{
			*bOutWalledOff = true;
		}
	}
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return Goal2D;
	}
	const TArray<int32>& Distance = Field(Goal, bWalls);
	if (Distance[Start] == Far)
	{
		return Goal2D;
	}
	// Down the field cell by cell; the last one in a straight line from here is where to go.
	FVector2D Best = Centre(Start);
	bool bAny = false;
	int32 Cell = Start;
	for (int32 n = 0; n < 40 && Cell != Goal; ++n)
	{
		int32 Next = INDEX_NONE;
		for (const FIntPoint& S : Steps)
		{
			const int32 X = Cell / Side + S.X, Y = Cell % Side + S.Y;
			const int32 C = X >= 0 && X < Side && Y >= 0 && Y < Side ? X * Side + Y : INDEX_NONE;
			if (C != INDEX_NONE && Distance[C] < Distance[Next == INDEX_NONE ? Cell : Next] && CanStep(Cell, C, bWalls))
			{
				Next = C;
			}
		}
		if (Next == INDEX_NONE)
		{
			break;
		}
		Cell = Next;
		if (IsClearLine(Me, Centre(Cell), bWalls))
		{
			Best = Centre(Cell);
			bAny = true;
		}
		else if (bAny)
		{
			return Best;
		}
		else if (n == 1)
		{
			// Standing against something: over the middle of its own cell, or on to the next one from there.
			return FVector2D::Distance(Me, Centre(Start)) > 0.35f ? Centre(Start) : Centre(Cell);
		}
	}
	return Cell == Goal ? Goal2D : Best; // all clear to the end: straight at them
}

float FGrandCastleNav::WalkMetres(const FVector& From, const FVector& To)
{
	const int32 Start = NearestOpen(From, false), Goal = NearestOpen(To, false);
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return -1.f;
	}
	const int32 D = Field(Goal, false)[Start];
	return D == GrandCastleNavLocal::Far ? -1.f : D / 10.f;
}

TArray<FVector2D> FGrandCastleNav::SpawnPoints(const TArray<FVector>& Players, int32 Count, FRandomStream& Rng, float MinMetres, float MinWalk, float MaxWalk)
{
	using namespace GrandCastleNavLocal;
	TArray<FVector2D> Out;
	TArray<int32> Walk;
	Walk.Init(Far, Cells.Num());
	for (const FVector& P : Players)
	{
		const int32 Goal = NearestOpen(P, false);
		if (Goal == INDEX_NONE)
		{
			continue;
		}
		const TArray<int32>& D = Field(Goal, false);
		for (int32 i = 0; i < Walk.Num(); ++i)
		{
			Walk[i] = FMath::Min(Walk[i], D[i]);
		}
	}
	TArray<int32> Good, Further;
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (Cells[i].Zone != EZone::Floor || Walk[i] == Far || Walk[i] < MinWalk * 10.f || Cells[i].bWall)
		{
			continue;
		}
		const FVector2D C = Centre(i);
		if (!Players.ContainsByPredicate([&](const FVector& P) { return FVector2D::Distance(C, FVector2D(P)) < MinMetres; }))
		{
			(Walk[i] <= MaxWalk * 10.f ? Good : Further).Add(i);
		}
	}
	// (More than fit between: further away. A big wave: closer to each other.)
	for (const TArray<int32>* From : { &Good, &Further })
	{
		for (int32 Try = 0; Try < Count * 40 && Out.Num() < Count && From->Num() > 0; ++Try)
		{
			const FVector2D P = Centre((*From)[Rng.RandHelper(From->Num())]);
			const float Apart = Try < Count * 20 ? 2.5f : 1.2f;
			if (!Out.ContainsByPredicate([&](const FVector2D& O) { return FVector2D::Distance(O, P) < Apart; }))
			{
				Out.Add(P);
			}
		}
	}
	return Out;
}

bool FGrandCastleNav::IsFreeAt(const FVector& Feet) const
{
	const int32 Cell = CellAt(Feet.X, Feet.Y);
	return IsOpen(Cell, false) && FMath::Abs(Cells[Cell].Z - Feet.Z) < 1.f;
}
