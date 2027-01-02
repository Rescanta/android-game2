#include "World/BigCastleNav.h"

#include "World/BigCastleLayout.h"

namespace BigCastleNavLocal
{
	constexpr int32 NX = 144, NY = 120; // 1 m cells: the castle and its four corner towers
	constexpr float X0 = -72.f, Y0 = -60.f;
	constexpr int32 Layer = NX * NY;
	// The floors over each other: the highest one under each of these heights (sunken / ground, balconies and lower stairs, upper stairs, floor 2).
	constexpr float Heights[] = { -0.3f, 2.9f, 4.9f, 6.5f };
	constexpr int32 Layers = UE_ARRAY_COUNT(Heights);
	constexpr int32 Far = MAX_int32;
	constexpr float MaxStepUp = 0.75f; // from one cell to the next (the stairs rise 0.54 m a metre)
	constexpr int32 MaxFields = 6;
	const FIntPoint Dirs[8] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };

	int32 DirOf(int32 DX, int32 DY)
	{
		for (int32 d = 0; d < 8; ++d)
		{
			if (Dirs[d].X == DX && Dirs[d].Y == DY)
			{
				return d;
			}
		}
		return INDEX_NONE;
	}
	int32 Opposite(int32 Dir) { return DirOf(-Dirs[Dir].X, -Dirs[Dir].Y); }
	int32 XOf(int32 Cell) { return (Cell % Layer) / NY; }
	int32 YOf(int32 Cell) { return Cell % NY; }
}

int32 FBigCastleNav::ColumnAt(float X, float Y)
{
	using namespace BigCastleNavLocal;
	const int32 IX = FMath::FloorToInt(X - X0), IY = FMath::FloorToInt(Y - Y0);
	return IX >= 0 && IX < NX && IY >= 0 && IY < NY ? IX * NY + IY : INDEX_NONE;
}

FVector FBigCastleNav::PointOf(int32 Cell) const
{
	using namespace BigCastleNavLocal;
	return FVector(X0 + XOf(Cell) + 0.5f, Y0 + YOf(Cell) + 0.5f, Cells[Cell].Z);
}

void FBigCastleNav::Build(TFunctionRef<bool(const FVector&)> IsFree, TFunctionRef<bool(const FVector&, const FVector&)> CanWalk)
{
	using namespace BigCastleNavLocal;
	Cells.Reset();
	Cells.SetNum(Layer * Layers);
	Fields.Reset();
	CurrentWalls.Reset();
	for (int32 Column = 0; Column < Layer; ++Column)
	{
		const FVector P = PointOf(Column);
		if (!BigCastleLayout::IsInsideCastle(P.X, P.Y))
		{
			continue;
		}
		float Below = -100.f;
		for (int32 L = 0; L < Layers; ++L)
		{
			const float Z = BigCastleLayout::FloorZAt(FVector(P.X, P.Y, Heights[L]));
			if (Z < Below + 0.3f)
			{
				continue; // the same floor as the last one
			}
			Below = Z;
			FCell& C = Cells[L * Layer + Column];
			C.Z = Z;
			C.bOpen = IsFree(FVector(P.X, P.Y, Z));
		}
	}
	// Who leads where: straight steps by walking there, slanting ones only where one can also go round the corner both ways.
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		for (const int32 d : { 0, 2 })
		{
			const int32 X = XOf(i) + Dirs[d].X, Y = YOf(i) + Dirs[d].Y;
			if (!Cells[i].bOpen || X >= NX || Y >= NY)
			{
				continue;
			}
			int32 Best = INDEX_NONE;
			for (int32 L = 0; L < Layers; ++L)
			{
				const int32 J = L * Layer + X * NY + Y;
				const float Up = FMath::Abs(Cells[J].Z - Cells[i].Z);
				if (Cells[J].bOpen && Up <= MaxStepUp && (Best == INDEX_NONE || Up < FMath::Abs(Cells[Best].Z - Cells[i].Z)))
				{
					Best = J;
				}
			}
			if (Best != INDEX_NONE && Cells[Best].To[Opposite(d)] == INDEX_NONE && CanWalk(PointOf(i), PointOf(Best)))
			{
				Cells[i].To[d] = Best;
				Cells[Best].To[Opposite(d)] = i;
			}
		}
	}
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		for (int32 d = 4; d < 8; ++d)
		{
			const int32 DX = DirOf(Dirs[d].X, 0), DY = DirOf(0, Dirs[d].Y);
			const int32 A = Cells[i].To[DX], B = Cells[i].To[DY];
			const int32 Over = A != INDEX_NONE ? Cells[A].To[DY] : INDEX_NONE;
			if (Over != INDEX_NONE && B != INDEX_NONE && Cells[B].To[DX] == Over)
			{
				Cells[i].To[d] = Over;
			}
		}
	}
	DropPockets();
}

void FBigCastleNav::DropPockets()
{
	// Only what hangs together is somewhere to go (see FGrandCastleNav::DropPockets).
	TArray<int32> Part, Sizes, Open;
	Part.Init(INDEX_NONE, Cells.Num());
	int32 Biggest = 0;
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (Part[i] != INDEX_NONE || !Cells[i].bOpen)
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
			for (const int32 To : Cells[At].To)
			{
				if (To != INDEX_NONE && Part[To] == INDEX_NONE)
				{
					Part[To] = Id;
					Open.Add(To);
				}
			}
		}
		Biggest = Sizes[Id] > Sizes[Biggest] ? Id : Biggest;
	}
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		Cells[i].bOpen &= Part[i] == Biggest;
	}
}

int32 FBigCastleNav::CountOpen() const
{
	int32 N = 0;
	for (const FCell& C : Cells)
	{
		N += C.bOpen ? 1 : 0;
	}
	return N;
}

void FBigCastleNav::SetWalls(const TArray<FWall>& Walls)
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
			const FVector2D D = FVector2D(PointOf(i)) - W.Centre;
			const float A = FMath::Abs(D | W.Along), B = FMath::Abs(D | FVector2D(-W.Along.Y, W.Along.X));
			// (Thick enough that no line of cells slips through a wall standing at an angle.)
			Cells[i].bWall |= A <= W.HalfLength + BodyRadius && B <= FMath::Max(W.HalfThickness + BodyRadius, 0.71f) && FMath::Abs(Cells[i].Z - W.FloorZ) < 2.f;
		}
	}
}

int32 FBigCastleNav::NearestOpen(const FVector& Feet, bool bWalls) const
{
	using namespace BigCastleNavLocal;
	const int32 CX = FMath::FloorToInt(Feet.X - X0), CY = FMath::FloorToInt(Feet.Y - Y0);
	int32 Best = INDEX_NONE;
	float BestCost = TNumericLimits<float>::Max();
	for (int32 X = FMath::Max(0, CX - 4); X <= FMath::Min(NX - 1, CX + 4); ++X)
	{
		for (int32 Y = FMath::Max(0, CY - 4); Y <= FMath::Min(NY - 1, CY + 4); ++Y)
		{
			for (int32 L = 0; L < Layers; ++L)
			{
				const int32 Cell = L * Layer + X * NY + Y;
				if (!IsOpen(Cell, bWalls))
				{
					continue;
				}
				// (Somebody up on a table belongs to the floor beside it, somebody in the air to the floor under them.)
				const float Up = float(Feet.Z) - Cells[Cell].Z;
				const float Cost = FVector2D::Distance(FVector2D(PointOf(Cell)), FVector2D(Feet)) + (Up > 0.f ? 1.5f : 3.f) * FMath::Max(0.f, FMath::Abs(Up) - 0.4f);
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

bool FBigCastleNav::NearestFree(const FVector& Feet, FVector& OutFeet) const
{
	const int32 Cell = NearestOpen(Feet, false);
	if (Cell != INDEX_NONE)
	{
		OutFeet = PointOf(Cell);
	}
	return Cell != INDEX_NONE;
}

int32 FBigCastleNav::StepTo(int32 From, float X, float Y, bool bWalls) const
{
	using namespace BigCastleNavLocal;
	const int32 DX = FMath::FloorToInt(X - X0) - XOf(From), DY = FMath::FloorToInt(Y - Y0) - YOf(From);
	if (DX == 0 && DY == 0)
	{
		return From;
	}
	const int32 Dir = DirOf(DX, DY);
	const int32 To = Dir != INDEX_NONE ? Cells[From].To[Dir] : INDEX_NONE;
	return IsOpen(To, bWalls) ? To : INDEX_NONE;
}

bool FBigCastleNav::IsClearLine(int32 From, const FVector2D& A, const FVector2D& B, int32 To, bool bWalls) const
{
	const float Length = FVector2D::Distance(A, B);
	if (Length < 0.01f)
	{
		return true;
	}
	const FVector2D Aside = FVector2D(-(B - A).Y, (B - A).X) / Length * 0.3f;
	const int32 Count = FMath::CeilToInt(Length / 0.25f);
	for (const float Track : { 0.f, 1.f, -1.f })
	{
		// (Somebody pushed aside may stand in a cell next to the one its way begins in.)
		int32 Before = From;
		bool bOn = false;
		for (int32 i = 0; i <= Count; ++i)
		{
			const FVector2D P = FMath::Lerp(A, B, float(i) / Count) + Aside * Track;
			const int32 Cell = StepTo(Before, P.X, P.Y, bWalls);
			if (Cell == INDEX_NONE)
			{
				if (!bOn && i <= 1)
				{
					continue; // it stands right by something: only what lies ahead matters
				}
				return false;
			}
			Before = Cell;
			bOn = true;
		}
		if (Track == 0.f && Before != To)
		{
			return false; // (straight on would lead to another floor)
		}
	}
	return true;
}

const TArray<int32>& FBigCastleNav::Field(int32 Goal, bool bWalls, int32 Cell, int32 Limit)
{
	using namespace BigCastleNavLocal;
	++Clock;
	int32 Pick = INDEX_NONE, Oldest = 0;
	for (int32 i = 0; i < Fields.Num() && Pick == INDEX_NONE; ++i)
	{
		Pick = Fields[i].Goal == Goal && Fields[i].bWalls == bWalls ? i : INDEX_NONE;
		Oldest = Fields[i].Used < Fields[Oldest].Used ? i : Oldest;
	}
	if (Pick == INDEX_NONE)
	{
		Pick = Fields.Num() < MaxFields ? Fields.AddDefaulted() : Oldest;
		FField& New = Fields[Pick];
		New.Goal = Goal;
		New.bWalls = bWalls;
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
	// Dijkstra with a ring of buckets (a step costs 10 or 14), only as far as somebody needs it.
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
			for (int32 d = 0; d < 8; ++d)
			{
				const int32 To = Cells[At].To[d], Cost = F.Reached + (d < 4 ? 10 : 14);
				if (IsOpen(To, bWalls) && Cost < F.Distance[To])
				{
					F.Distance[To] = Cost;
					F.Buckets[Cost % 15].Add(To);
					++F.Waiting;
				}
			}
		}
		F.Waiting -= Now.Num();
		Now.Reset();
		++F.Reached;
	}
	return F.Distance;
}

FBigCastleNav::FStep FBigCastleNav::Next(const FVector& From, const FVector& To)
{
	using namespace BigCastleNavLocal;
	FStep Out;
	Out.Point = To;
	bool bWalls = CurrentWalls.Num() > 0;
	int32 Start = NearestOpen(From, bWalls), Goal = NearestOpen(To, bWalls);
	if (bWalls && (Start == INDEX_NONE || Goal == INDEX_NONE || Field(Goal, true, Start)[Start] == Far))
	{
		bWalls = false;
		Start = NearestOpen(From, false);
		Goal = NearestOpen(To, false);
		Out.bWalledOff = true;
	}
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return Out;
	}
	const TArray<int32>& Distance = Field(Goal, bWalls, Start);
	if (Distance[Start] == Far)
	{
		return Out;
	}
	Out.Way = Distance[Start] / 10.f;
	// Down the field cell by cell; the last one in a straight line from here is where to go.
	const FVector2D Me(From);
	int32 Best = Start, Cell = Start;
	bool bAny = false;
	for (int32 n = 0; n < 40 && Cell != Goal; ++n)
	{
		int32 Ahead = Cell;
		for (const int32 C : Cells[Cell].To)
		{
			Ahead = IsOpen(C, bWalls) && Distance[C] < Distance[Ahead] ? C : Ahead;
		}
		if (Ahead == Cell)
		{
			break;
		}
		Cell = Ahead;
		if (IsClearLine(Start, Me, FVector2D(PointOf(Cell)), Cell, bWalls))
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
			Out.Point = PointOf(FVector2D::Distance(Me, FVector2D(PointOf(Start))) > 0.35f ? Start : Cell);
			return Out;
		}
	}
	if (Cell != Goal)
	{
		Out.Point = PointOf(Best);
	}
	return Out; // (all clear to the end: straight at them)
}

float FBigCastleNav::WalkMetres(const FVector& From, const FVector& To)
{
	using namespace BigCastleNavLocal;
	const int32 Start = NearestOpen(From, false), Goal = NearestOpen(To, false);
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return -1.f;
	}
	const int32 D = Field(Goal, false, Start)[Start];
	return D == Far ? -1.f : D / 10.f;
}

TArray<FVector> FBigCastleNav::SpawnPoints(const TArray<FVector>& Players, int32 Count, FRandomStream& Rng, float MinStraight, float MinWalk, float MaxWalk,
	TFunctionRef<bool(const FVector&)> IsHidden)
{
	using namespace BigCastleNavLocal;
	TArray<int32> Walk;
	Walk.Init(Far, Cells.Num());
	for (const FVector& P : Players)
	{
		if (const int32 Goal = NearestOpen(P, false); Goal != INDEX_NONE)
		{
			const TArray<int32>& D = Field(Goal, false, INDEX_NONE, FMath::CeilToInt(MaxWalk * 25.f));
			for (int32 i = 0; i < Walk.Num(); ++i)
			{
				Walk[i] = FMath::Min(Walk[i], D[i]);
			}
		}
	}
	TArray<int32> Good, Further;
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		if (!Cells[i].bOpen || Cells[i].bWall || Walk[i] == Far || Walk[i] < MinWalk * 10.f)
		{
			continue;
		}
		// Room all round it, and level: not on the stairs or squeezed in beside something.
		bool bRoom = true;
		for (const int32 To : Cells[i].To)
		{
			bRoom &= To != INDEX_NONE && FMath::Abs(Cells[To].Z - Cells[i].Z) < 0.1f;
		}
		const FVector At = PointOf(i);
		if (bRoom && !Players.ContainsByPredicate([&](const FVector& P) { return FVector::Dist(At, P) < MinStraight; }))
		{
			(Walk[i] <= MaxWalk * 10.f ? Good : Further).Add(i);
		}
	}
	TArray<FVector> Out;
	for (const bool bHidden : { true, false })
	{
		for (const TArray<int32>* From : { &Good, &Further })
		{
			for (int32 Try = 0; Try < Count * 40 && Out.Num() < Count && From->Num() > 0; ++Try)
			{
				const FVector P = PointOf((*From)[Rng.RandHelper(From->Num())]);
				if (!Out.ContainsByPredicate([&](const FVector& O) { return FVector::Dist(O, P) < 2.5f; }) && (!bHidden || IsHidden(P)))
				{
					Out.Add(P);
				}
			}
		}
	}
	return Out;
}
