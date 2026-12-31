#include "World/GrandCastleNav.h"

#include "World/GrandCastleLayout.h"

namespace GrandCastleNavLocal
{
	constexpr int32 Side = 128;                 // 1 m cells over the 128 x 128 m of a storey
	constexpr int32 Layer = Side * Side;        // cells of a storey
	constexpr float Min = -64.f;
	constexpr int32 Far = MAX_int32;            // no way there
	constexpr float MaxStepUp = 0.75f;          // from one cell to the next (the stairs rise 0.5 m a metre)
	constexpr int32 MaxFields = 6;
	const FIntPoint Steps[8] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };

	int32 XOf(int32 Cell) { return (Cell % Layer) / Side; }
	int32 YOf(int32 Cell) { return Cell % Side; }
	int32 FloorOf(int32 Cell) { return Cell / Layer; }
}

int32 FGrandCastleNav::CellAt(float X, float Y, int32 Floor) const
{
	using namespace GrandCastleNavLocal;
	const int32 IX = FMath::FloorToInt(X - Min), IY = FMath::FloorToInt(Y - Min);
	return IX >= 0 && IX < Side && IY >= 0 && IY < Side && Floor >= 0 && Floor < GrandCastleLayout::NumStoreys ? Floor * Layer + IX * Side + IY : INDEX_NONE;
}

int32 FGrandCastleNav::CellAtFeet(const FVector& Feet) const
{
	return CellAt(Feet.X, Feet.Y, GrandCastleLayout::FloorIndexAtZ(Feet.Z));
}

FVector2D FGrandCastleNav::Centre(int32 Cell) const
{
	using namespace GrandCastleNavLocal;
	return FVector2D(Min + XOf(Cell) + 0.5f, Min + YOf(Cell) + 0.5f);
}

void FGrandCastleNav::Build(TFunctionRef<bool(const FVector&, float)> IsFree)
{
	using namespace GrandCastleNavLocal;
	Cells.Reset();
	Cells.SetNum(Layer * GrandCastleLayout::NumStoreys);
	Fields.Reset();
	CurrentWalls.Reset();
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		const FVector2D P = Centre(i);
		const int32 Floor = FloorOf(i);
		if (!GrandCastleLayout::IsWalkableXY(P.X, P.Y, Floor))
		{
			continue;
		}
		FCell& C = Cells[i];
		EZone Zone = EZone::Floor;
		for (const GrandCastleLayout::FGrandStairSpec& S : GrandCastleLayout::GrandStairs())
		{
			if (S.bOpenToNextFloor && S.Floor == Floor - 1 && P.X >= S.HoleX0 && P.X <= S.HoleX1 && P.Y >= S.HoleY0 && P.Y <= S.HoleY1)
			{
				Zone = EZone::Blocked; // the opening over the stairs of the storey below
			}
			if (S.Floor != Floor)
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
		C.Z = GrandCastleLayout::FloorHeightAt(P.X, P.Y, GrandCastleLayout::FloorZ(Floor) + 4.f);
		if (Zone == EZone::Floor && Floor != GrandCastleLayout::RoofFloorIndex && C.Z > GrandCastleLayout::FloorZ(Floor) + 1.f)
		{
			C.Z = GrandCastleLayout::FloorZ(Floor); // (right beside a staircase, whose height reaches 10 cm past it)
		}
		C.Zone = Zone != EZone::Blocked && IsFree(FVector(P, C.Z), BodyRadius) ? Zone : EZone::Blocked;
	}
	// The wide ones: only cells next to something can be too narrow.
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (Cells[i].Zone == EZone::Blocked)
		{
			continue;
		}
		bool bNear = Cells[i].Zone != EZone::Floor;
		for (const FIntPoint& S : Steps)
		{
			const FVector2D P = Centre(i) + FVector2D(S.X, S.Y);
			const int32 Next = CellAt(P.X, P.Y, FloorOf(i));
			bNear |= Next == INDEX_NONE || Cells[Next].Zone == EZone::Blocked;
		}
		Cells[i].bNarrow = bNear && !IsFree(PointOf(i), WideRadius);
	}
	// The top of every open staircase leads onto the storey above.
	for (const GrandCastleLayout::FGrandStairSpec& S : GrandCastleLayout::GrandStairs())
	{
		if (!S.bOpenToNextFloor || S.Floor + 1 >= GrandCastleLayout::NumStoreys)
		{
			continue;
		}
		const float Out = S.StartX > S.EndX ? 1.f : -1.f; // off the last step this way
		for (float Y = S.UpperY0 + 0.01f; Y < S.UpperY1; Y += 0.5f)
		{
			const int32 Top = CellAt(S.StartX - Out * 0.6f, Y, S.Floor);
			const int32 Above = Top != INDEX_NONE ? CellAt(Centre(Top).X + Out, Centre(Top).Y, S.Floor + 1) : INDEX_NONE;
			if (IsOpen(Top, false, false) && IsOpen(Above, false, false) && FMath::Abs(Cells[Top].Z - Cells[Above].Z) <= MaxStepUp)
			{
				Cells[Top].Link = Above;
				Cells[Above].Link = Top;
			}
		}
	}
	DropPockets(false);
	DropPockets(true);
}

void FGrandCastleNav::DropPockets(bool bWide)
{
	TArray<int32> Part; // which connected part a cell belongs to
	Part.Init(INDEX_NONE, Cells.Num());
	TArray<int32> Sizes, Open;
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (Part[i] != INDEX_NONE || !IsOpen(i, false, bWide))
		{
			continue;
		}
		const int32 Id = Sizes.Add(0);
		Part[i] = Id;
		Open.Add(i);
		while (Open.Num() > 0)
		{
			const int32 At = Open.Pop(EAllowShrinking::No);
			++Sizes[Id];
			ForNeighbours(At, [&](int32 Next, int32)
			{
				if (Part[Next] == INDEX_NONE && CanStep(At, Next, false, bWide))
				{
					Part[Next] = Id;
					Open.Add(Next);
				}
			});
		}
	}
	int32 Biggest = 0;
	for (int32 k = 1; k < Sizes.Num(); ++k)
	{
		Biggest = Sizes[k] > Sizes[Biggest] ? k : Biggest;
	}
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (Part[i] != INDEX_NONE && Part[i] != Biggest)
		{
			if (bWide)
			{
				Cells[i].bNarrow = true;
			}
			else
			{
				Cells[i].Zone = EZone::Blocked;
			}
		}
	}
}

void FGrandCastleNav::SetWalls(const TArray<FWall>& Walls)
{
	bool bSame = Walls.Num() == CurrentWalls.Num();
	for (int32 i = 0; bSame && i < Walls.Num(); ++i)
	{
		bSame = Walls[i].Centre.Equals(CurrentWalls[i].Centre, 0.01f) && Walls[i].Along.Equals(CurrentWalls[i].Along, 0.01f)
			&& FMath::IsNearlyEqual(Walls[i].FloorZ, CurrentWalls[i].FloorZ, 0.01f);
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

bool FGrandCastleNav::CanStep(int32 A, int32 B, bool bWalls, bool bWide) const
{
	using namespace GrandCastleNavLocal;
	if (!IsOpen(A, bWalls, bWide) || !IsOpen(B, bWalls, bWide))
	{
		return false;
	}
	if (A == B || Cells[A].Link == B)
	{
		return true;
	}
	const int32 DX = XOf(B) - XOf(A), DY = YOf(B) - YOf(A);
	if (FloorOf(A) != FloorOf(B) || FMath::Abs(DX) > 1 || FMath::Abs(DY) > 1 || FMath::Abs(Cells[A].Z - Cells[B].Z) > MaxStepUp)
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
		return IsOpen(C1, bWalls, bWide) && IsOpen(C2, bWalls, bWide) && Cells[C1].Zone == Cells[A].Zone && Cells[C2].Zone == Cells[A].Zone;
	}
	return true;
}

template <typename FVisit>
void FGrandCastleNav::ForNeighbours(int32 Cell, FVisit Visit) const
{
	using namespace GrandCastleNavLocal;
	const int32 X = XOf(Cell), Y = YOf(Cell), Base = FloorOf(Cell) * Layer;
	for (const FIntPoint& S : Steps)
	{
		const int32 NX = X + S.X, NY = Y + S.Y;
		if (NX >= 0 && NX < Side && NY >= 0 && NY < Side)
		{
			Visit(Base + NX * Side + NY, S.X && S.Y ? 14 : 10);
		}
	}
	if (Cells[Cell].Link != INDEX_NONE)
	{
		Visit(Cells[Cell].Link, 10);
	}
}

int32 FGrandCastleNav::CellFrom(int32 Before, float X, float Y) const
{
	using namespace GrandCastleNavLocal;
	const int32 Same = CellAt(X, Y, FloorOf(Before));
	const int32 Link = Cells[Before].Link;
	return Same != Before && Link != INDEX_NONE && Same != INDEX_NONE && Same % Layer == Link % Layer ? Link : Same;
}

bool FGrandCastleNav::IsClearLine(int32 From, const FVector2D& A, const FVector2D& B, int32 To, bool bWalls, bool bWide) const
{
	using namespace GrandCastleNavLocal;
	const float Length = FVector2D::Distance(A, B);
	if (Length < 0.01f)
	{
		return true;
	}
	const FVector2D Aside = FVector2D(-(B - A).Y, (B - A).X) / Length * 0.3f;
	const int32 Count = FMath::CeilToInt(Length / 0.25f);
	for (const float Track : { 0.f, 1.f, -1.f })
	{
		// (Somebody pushed aside may stand in the cell next to the one its way begins in.)
		int32 Before = CellAt((A + Aside * Track).X, (A + Aside * Track).Y, FloorOf(From));
		bool bOn = IsOpen(Before, bWalls, bWide);
		if (Track == 0.f && !bOn)
		{
			return false;
		}
		for (int32 i = 1; i <= Count; ++i)
		{
			const FVector2D P = FMath::Lerp(A, B, float(i) / Count) + Aside * Track;
			const int32 Cell = bOn ? CellFrom(Before, P.X, P.Y) : CellAt(P.X, P.Y, FloorOf(From));
			if (!bOn && i == 1 && !IsOpen(Cell, bWalls, bWide))
			{
				continue; // it stands right by something: only what lies ahead matters
			}
			if (!IsOpen(Cell, bWalls, bWide) || (bOn && !CanStep(Before, Cell, bWalls, bWide)))
			{
				return false;
			}
			Before = Cell;
			bOn = true;
		}
		if (Track == 0.f && Before != To)
		{
			return false; // (straight on would lead to another storey)
		}
	}
	return true;
}

int32 FGrandCastleNav::NearestOpen(const FVector& Feet, bool bWalls, bool bWide) const
{
	using namespace GrandCastleNavLocal;
	int32 Best = INDEX_NONE;
	float BestCost = TNumericLimits<float>::Max();
	const int32 X0 = FMath::FloorToInt(Feet.X - Min), Y0 = FMath::FloorToInt(Feet.Y - Min);
	const int32 Top = GrandCastleLayout::FloorIndexAtZ(Feet.Z);
	// (Its storey, or the stairs coming up from the one below.)
	for (int32 Floor = FMath::Max(0, Top - 1); Floor <= Top; ++Floor)
	{
		for (int32 X = FMath::Max(0, X0 - 4); X <= FMath::Min(Side - 1, X0 + 4); ++X)
		{
			for (int32 Y = FMath::Max(0, Y0 - 4); Y <= FMath::Min(Side - 1, Y0 + 4); ++Y)
			{
				const int32 Cell = Floor * Layer + X * Side + Y;
				if (!IsOpen(Cell, bWalls, bWide))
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
	}
	return Best;
}

void FGrandCastleNav::Expand(FField& F, int32 Cell, int32 Limit)
{
	// Dijkstra with a ring of buckets (a step costs 10 or 14), stopped as soon as Cell is reached and gone on with when more is needed.
	while (F.Waiting > 0 && F.Reached <= Limit && !(Cell != INDEX_NONE && F.Distance[Cell] <= F.Reached))
	{
		TArray<int32>& Now = F.Buckets[F.Reached % 15];
		for (int32 n = 0; n < Now.Num(); ++n)
		{
			const int32 At = Now[n];
			if (F.Distance[At] != F.Reached)
			{
				continue; // reached a shorter way since
			}
			ForNeighbours(At, [&](int32 Next, int32 Cost)
			{
				Cost += F.Reached;
				if (Cost < F.Distance[Next] && CanStep(At, Next, F.bWalls, F.bWide))
				{
					F.Distance[Next] = Cost;
					F.Buckets[Cost % 15].Add(Next);
					++F.Waiting;
				}
			});
		}
		F.Waiting -= Now.Num();
		Now.Reset();
		++F.Reached;
	}
}

const TArray<int32>& FGrandCastleNav::Field(int32 Goal, bool bWalls, bool bWide, int32 Cell, int32 Limit)
{
	using namespace GrandCastleNavLocal;
	++Clock;
	int32 Pick = INDEX_NONE, Oldest = 0;
	for (int32 i = 0; i < Fields.Num() && Pick == INDEX_NONE; ++i)
	{
		Pick = Fields[i].Goal == Goal && Fields[i].bWalls == bWalls && Fields[i].bWide == bWide ? i : INDEX_NONE;
		Oldest = Fields[i].Used < Fields[Oldest].Used ? i : Oldest;
	}
	if (Pick == INDEX_NONE)
	{
		Pick = Fields.Num() < MaxFields ? Fields.AddDefaulted() : Oldest;
		FField& New = Fields[Pick];
		New.Goal = Goal;
		New.bWalls = bWalls;
		New.bWide = bWide;
		New.Distance.Init(Far, Cells.Num());
		New.Distance[Goal] = 0;
		for (TArray<int32>& B : New.Buckets)
		{
			B.Reset();
		}
		New.Buckets[0].Add(Goal);
		New.Reached = 0;
		New.Waiting = 1;
	}
	FField& F = Fields[Pick];
	F.Used = Clock;
	Expand(F, Cell, Limit);
	return F.Distance;
}

FGrandCastleNav::FStep FGrandCastleNav::Next(const FVector& From, const FVector& To, bool bWide)
{
	using namespace GrandCastleNavLocal;
	FStep Out;
	Out.Point = To;
	const FVector2D Me(From);
	bool bWalls = CurrentWalls.Num() > 0;
	int32 Start = NearestOpen(From, bWalls, bWide), Goal = NearestOpen(To, bWalls, bWide);
	if (bWalls && (Start == INDEX_NONE || Goal == INDEX_NONE || Field(Goal, true, bWide, Start)[Start] == Far))
	{
		bWalls = false;
		Start = NearestOpen(From, false, bWide);
		Goal = NearestOpen(To, false, bWide);
		Out.bWalledOff = true;
	}
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return Out;
	}
	const TArray<int32>& Distance = Field(Goal, bWalls, bWide, Start);
	if (Distance[Start] == Far)
	{
		return Out;
	}
	Out.Way = Distance[Start] / 10.f;
	// Down the field cell by cell; the last one in a straight line from here is where to go.
	int32 Best = Start, Cell = Start;
	bool bAny = false;
	for (int32 n = 0; n < 40 && Cell != Goal; ++n)
	{
		int32 Ahead = INDEX_NONE;
		ForNeighbours(Cell, [&](int32 C, int32)
		{
			if (Distance[C] < Distance[Ahead == INDEX_NONE ? Cell : Ahead] && CanStep(Cell, C, bWalls, bWide))
			{
				Ahead = C;
			}
		});
		if (Ahead == INDEX_NONE)
		{
			break;
		}
		Cell = Ahead;
		if (IsClearLine(Start, Me, Centre(Cell), Cell, bWalls, bWide))
		{
			Best = Cell;
			bAny = true;
		}
		else if (bAny)
		{
			Out.Point = PointOf(Best);
			return Out;
		}
		else if (n == 1)
		{
			// Standing against something: over the middle of its own cell, or on to the next one from there.
			Out.Point = PointOf(FVector2D::Distance(Me, Centre(Start)) > 0.35f ? Start : Cell);
			return Out;
		}
	}
	if (Cell != Goal)
	{
		Out.Point = PointOf(Best);
	}
	return Out; // (all clear to the end: straight at them)
}

FVector2D FGrandCastleNav::NextPoint(const FVector& From, const FVector& To, bool* bOutWalledOff)
{
	const FStep Step = Next(From, To);
	if (bOutWalledOff)
	{
		*bOutWalledOff = Step.bWalledOff;
	}
	return FVector2D(Step.Point);
}

float FGrandCastleNav::WalkMetres(const FVector& From, const FVector& To, float Most)
{
	const int32 Start = NearestOpen(From, false, false), Goal = NearestOpen(To, false, false);
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return -1.f;
	}
	const int32 Limit = Most > 0.f ? FMath::CeilToInt(Most * 10.f) : MAX_int32 - 1;
	const int32 D = Field(Goal, false, false, Start, Limit)[Start];
	return D > Limit ? -1.f : D / 10.f; // (none is as far as can be)
}

TArray<FVector> FGrandCastleNav::SpawnPoints(const TArray<FVector>& Players, int32 Count, FRandomStream& Rng, float MinMetres, float MinWalk, float MaxWalk)
{
	using namespace GrandCastleNavLocal;
	TArray<FVector> Out;
	TArray<int32> Walk;
	Walk.Init(Far, Cells.Num());
	TArray<bool> Storeys;
	Storeys.Init(false, GrandCastleLayout::NumStoreys);
	for (const FVector& P : Players)
	{
		const int32 Goal = NearestOpen(P, false, false);
		if (Goal == INDEX_NONE)
		{
			continue;
		}
		// (On the open roof they would appear in plain sight: they come up the stairs from the storey below.)
		Storeys[FMath::Min(FloorOf(Goal), GrandCastleLayout::NumFloors - 1)] = true;
		const TArray<int32>& D = Field(Goal, false, false, INDEX_NONE, FMath::CeilToInt(MaxWalk * 10.f * 2.5f));
		for (int32 i = 0; i < Walk.Num(); ++i)
		{
			Walk[i] = FMath::Min(Walk[i], D[i]);
		}
	}
	TArray<int32> Good, Further;
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		// (On the storeys where somebody is: nobody comes from above or below.)
		if (Cells[i].Zone != EZone::Floor || !Storeys[FloorOf(i)] || Walk[i] == Far || Walk[i] < MinWalk * 10.f || Cells[i].bWall)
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
			const FVector P = PointOf((*From)[Rng.RandHelper(From->Num())]);
			const float Apart = Try < Count * 20 ? 2.5f : 1.2f;
			if (!Out.ContainsByPredicate([&](const FVector& O) { return FVector::Distance(O, P) < Apart; }))
			{
				Out.Add(P);
			}
		}
	}
	return Out;
}

bool FGrandCastleNav::RandomSpot(const FVector& From, int32 Floor, float MinWalk, float MaxWalk, bool bWide, FRandomStream& Rng, FVector& OutFeet)
{
	using namespace GrandCastleNavLocal;
	const int32 Goal = NearestOpen(From, false, bWide);
	if (Goal == INDEX_NONE || Floor < 0 || Floor >= GrandCastleLayout::NumStoreys)
	{
		return false;
	}
	const TArray<int32>& D = Field(Goal, false, bWide, INDEX_NONE, FMath::CeilToInt(MaxWalk * 10.f));
	const FIntPoint Me(XOf(Goal), YOf(Goal));
	const int32 R = FMath::CeilToInt(MaxWalk); // (nothing further away in a straight line is nearer on foot)
	const int32 X0 = FMath::Max(0, Me.X - R), X1 = FMath::Min(Side - 1, Me.X + R), Y0 = FMath::Max(0, Me.Y - R), Y1 = FMath::Min(Side - 1, Me.Y + R);
	for (int32 Try = 0; Try < 60; ++Try)
	{
		const int32 Cell = Floor * Layer + Rng.RandRange(X0, X1) * Side + Rng.RandRange(Y0, Y1);
		if (Cells[Cell].Zone == EZone::Floor && IsOpen(Cell, true, bWide) && D[Cell] != Far && D[Cell] >= MinWalk * 10.f && D[Cell] <= MaxWalk * 10.f)
		{
			OutFeet = PointOf(Cell);
			return true;
		}
	}
	return false;
}

bool FGrandCastleNav::NearestFree(const FVector2D& XY, int32 Floor, bool bWide, FVector& OutFeet, float MaxMetres) const
{
	using namespace GrandCastleNavLocal;
	const int32 X0 = FMath::FloorToInt(XY.X - Min), Y0 = FMath::FloorToInt(XY.Y - Min), R = FMath::CeilToInt(MaxMetres);
	float Best = MaxMetres;
	bool bFound = false;
	if (Floor < 0 || Floor >= GrandCastleLayout::NumStoreys)
	{
		return false;
	}
	for (int32 X = FMath::Max(0, X0 - R); X <= FMath::Min(Side - 1, X0 + R); ++X)
	{
		for (int32 Y = FMath::Max(0, Y0 - R); Y <= FMath::Min(Side - 1, Y0 + R); ++Y)
		{
			const int32 Cell = Floor * Layer + X * Side + Y;
			const float D = FVector2D::Distance(Centre(Cell), XY);
			if (D < Best && Cells[Cell].Zone == EZone::Floor && IsOpen(Cell, false, bWide))
			{
				Best = D;
				OutFeet = PointOf(Cell);
				bFound = true;
			}
		}
	}
	return bFound;
}

bool FGrandCastleNav::IsFreeAt(const FVector& Feet, bool bWide) const
{
	const int32 Cell = CellAtFeet(Feet);
	return IsOpen(Cell, false, bWide) && FMath::Abs(Cells[Cell].Z - Feet.Z) < 1.f;
}
