#include "World/LabyrinthNav.h"

#include "World/LabyrinthLayout.h"

namespace LabyrinthNavLocal
{
	using namespace LabyrinthLayout;
	constexpr int32 MaxFields = 8;

	bool IsWalkable(ECellRole R)
	{
		return R != ECellRole::StairLowerB && R != ECellRole::StairUpperA && R != ECellRole::DropPassThrough && R != ECellRole::Void;
	}
	bool IsStairs(ECellRole R) { return R == ECellRole::StairLowerA || R == ECellRole::StairUpperB; }
}

void FLabyrinthNav::Build(const LabyrinthLayout::FMaze& InMaze, bool bInOpenTop)
{
	Maze = &InMaze;
	bOpenTop = bInOpenTop;
	OpenDoors.Init(false, InMaze.Gates.Num());
	Link();
}

void FLabyrinthNav::SetOpenDoors(const TArray<bool>& Open)
{
	if (!Maze || Open.Num() != Maze->Gates.Num())
	{
		return;
	}
	bool bChanged = false;
	for (int32 i = 0; i < Open.Num(); ++i)
	{
		if (Maze->Gates[i].IsDoor() && Open[i] != OpenDoors[i])
		{
			OpenDoors[i] = Open[i];
			bChanged = true;
		}
	}
	if (bChanged)
	{
		Link();
	}
}

void FLabyrinthNav::Link()
{
	using namespace LabyrinthNavLocal;
	Fields.Reset();
	Fields.Reserve(LabyrinthNavLocal::MaxFields); // (Field hands out references into it)
	const int32 N = Maze->Cells.Num();
	for (int32 k = 0; k < 2; ++k)
	{
		Out[k].Reset();
		Out[k].SetNum(N);
		In[k].Reset();
		In[k].SetNum(N);
	}
	// Shut: between these two cells there is no way for them.
	TSet<TPair<int32, int32>> Shut;
	for (int32 i = 0; i < Maze->Gates.Num(); ++i)
	{
		const FGate& G = Maze->Gates[i];
		if (!OpenDoors[i])
		{
			const int32 A = Maze->Index(G.X, G.Y, G.Floor), B = Maze->Index(G.X + DirDX[G.Dir], G.Y + DirDY[G.Dir], G.Floor);
			Shut.Add({ A, B });
			Shut.Add({ B, A });
		}
	}
	TArray<int32> Next;
	for (int32 i = 0; i < N; ++i)
	{
		Maze->GetNeighbors(i, Next);
		for (const int32 To : Next)
		{
			if (Shut.Contains({ i, To }))
			{
				continue;
			}
			Out[0][i].AddUnique(To);
			In[0][To].AddUnique(i);
			// Flyers: every way in both directions.
			Out[1][i].AddUnique(To);
			In[1][To].AddUnique(i);
			Out[1][To].AddUnique(i);
			In[1][i].AddUnique(To);
		}
	}
}

int32 FLabyrinthNav::CellOf(const FVector& Feet) const
{
	using namespace LabyrinthNavLocal;
	const FIntPoint C = Maze->WorldToCell(Feet.X, Feet.Y);
	int32 F = Maze->FloorAt(Feet.Z);
	switch (Maze->At(C.X, C.Y, F).Role)
	{
	case ECellRole::StairUpperA: --F; break;     // high up in the stairwell
	case ECellRole::StairLowerB: ++F; break;     // on the upper half of the flight, still below that storey's floor
	case ECellRole::DropPassThrough:             // falling
		while (F > 0 && Maze->At(C.X, C.Y, F).Role == ECellRole::DropPassThrough)
		{
			--F;
		}
		break;
	default: break;
	}
	return Maze->Index(C.X, C.Y, FMath::Clamp(F, 0, Maze->Floors - 1));
}

const TArray<int32>& FLabyrinthNav::Field(int32 Goal, bool bFly) const
{
	using namespace LabyrinthNavLocal;
	++Clock;
	FField* Oldest = nullptr;
	for (FField& F : Fields)
	{
		if (F.Goal == Goal && F.bFly == bFly)
		{
			F.Used = Clock;
			return F.Steps;
		}
		if (!Oldest || F.Used < Oldest->Used)
		{
			Oldest = &F;
		}
	}
	FField& F = Fields.Num() < MaxFields ? Fields.AddDefaulted_GetRef() : *Oldest;
	F.Goal = Goal;
	F.bFly = bFly;
	F.Used = Clock;
	F.Steps.Init(-1, Maze->Cells.Num());
	F.Steps[Goal] = 0;
	TArray<int32> Queue;
	Queue.Reserve(Maze->Cells.Num());
	Queue.Add(Goal);
	for (int32 i = 0; i < Queue.Num(); ++i)
	{
		for (const int32 From : In[bFly][Queue[i]])
		{
			if (F.Steps[From] < 0)
			{
				F.Steps[From] = F.Steps[Queue[i]] + 1;
				Queue.Add(From);
			}
		}
	}
	return F.Steps;
}

int32 FLabyrinthNav::StepsBetween(int32 From, int32 To, bool bFly) const
{
	return Field(To, bFly)[From];
}

int32 FLabyrinthNav::NextCell(int32 From, int32 To, bool bFly) const
{
	const TArray<int32>& Steps = Field(To, bFly);
	int32 Best = INDEX_NONE;
	for (const int32 N : Out[bFly][From])
	{
		if (Steps[N] >= 0 && (Best == INDEX_NONE || Steps[N] < Steps[Best]))
		{
			Best = N;
		}
	}
	return From == To ? INDEX_NONE : Best;
}

bool FLabyrinthNav::IsStraightTo(int32 From, int32 To) const
{
	using namespace LabyrinthNavLocal;
	const FCellCoord A = Maze->FromIndex(From), B = Maze->FromIndex(To);
	if (A.Floor != B.Floor || (A.X != B.X && A.Y != B.Y))
	{
		return false;
	}
	const int32 DX = FMath::Sign(B.X - A.X), DY = FMath::Sign(B.Y - A.Y);
	for (int32 C = From; C != To;)
	{
		const FCellCoord P = Maze->FromIndex(C);
		const int32 Next = Maze->Index(P.X + DX, P.Y + DY, P.Floor);
		if (!Out[0][C].Contains(Next) || (Next != To && Maze->At(P.X + DX, P.Y + DY, P.Floor).Role == ECellRole::DropTop))
		{
			return false;
		}
		C = Next;
	}
	return true;
}

FVector2D FLabyrinthNav::NextPoint(const FVector& From, const FVector& To, float BodyRadius, int32* OutSteps) const
{
	using namespace LabyrinthNavLocal;
	const int32 Me = CellOf(From), Goal = CellOf(To);
	const int32 Way = StepsBetween(Me, Goal, false);
	if (OutSteps)
	{
		*OutSteps = Way;
	}
	const FVector2D At(From);
	if (Me == Goal)
	{
		return FVector2D(To);
	}
	const int32 Next = NextCell(Me, Goal, false);
	if (Next == INDEX_NONE)
	{
		return At;
	}
	const FCellCoord A = Maze->FromIndex(Me), B = Maze->FromIndex(Next);
	const FVector2D Mid = Maze->CellCenterXY(A.X, A.Y);
	if (A.X == B.X && A.Y == B.Y)
	{
		return Mid; // over the hole
	}
	// How far off the middle of the way he may be without grazing the corners of its walls.
	const float Room = FMath::Max(0.12f, ClearWidthM * 0.5f - BodyRadius - 0.12f);
	const bool bAlongX = A.X != B.X;
	const float Off = bAlongX ? At.Y - Mid.Y : At.X - Mid.X;
	if (FMath::Abs(Off) > Room)
	{
		return Mid; // round the corner first
	}
	if (IsStraightTo(Me, Goal))
	{
		FVector2D P(To);
		(bAlongX ? P.Y : P.X) = FMath::Clamp(bAlongX ? P.Y : P.X, (bAlongX ? Mid.Y : Mid.X) - Room, (bAlongX ? Mid.Y : Mid.X) + Room);
		return P;
	}
	const FVector2D There = Maze->CellCenterXY(B.X, B.Y);
	return bAlongX ? FVector2D(There.X, At.Y) : FVector2D(At.X, There.Y);
}

bool FLabyrinthNav::HasShaftAbove(int32 Cell) const
{
	using namespace LabyrinthNavLocal;
	const FCellCoord C = Maze->FromIndex(Cell);
	if (C.Floor + 1 >= Maze->Floors)
	{
		return false;
	}
	const ECellRole R = Maze->At(C.X, C.Y, C.Floor + 1).Role;
	return R == ECellRole::DropTop || R == ECellRole::DropPassThrough;
}

bool FLabyrinthNav::IsOpenAbove(const FVector& Feet) const
{
	return bOpenTop && (Feet.Z > LabyrinthLayout::FMaze::FloorZ(Maze->Floors - 1) + LabyrinthLayout::TopWallHeightM - 1.f || Maze->FromIndex(CellOf(Feet)).Floor == Maze->Floors - 1);
}

bool FLabyrinthNav::NextFlyPoint(const FVector& From, const FVector& To, FVector& OutPoint, int32* OutSteps) const
{
	using namespace LabyrinthNavLocal;
	const int32 Me = CellOf(From), Goal = CellOf(To);
	const int32 Way = StepsBetween(Me, Goal, true);
	if (OutSteps)
	{
		*OutSteps = Way;
	}
	const FCellCoord A = Maze->FromIndex(Me), G = Maze->FromIndex(Goal);
	const int32 Top = Maze->Floors - 1;
	const float WallTop = FMaze::FloorZ(Top) + TopWallHeightM, Over = WallTop + OverWallsM;
	const bool bAboveWalls = bOpenTop && From.Z > WallTop - 0.9f;
	if (bOpenTop && (A.Floor == Top || bAboveWalls) && G.Floor == Top && (bAboveWalls || Way < 0 || Way > FlyRoundCells))
	{
		// Over the walls, to above an open cell next to them: from there the way down to them is free.
		FVector2D Above = Maze->CellCenterXY(G.X, G.Y);
		float Best = MAX_flt;
		for (const int32 N : Out[1][Goal])
		{
			const FCellCoord C = Maze->FromIndex(N);
			const FVector2D P = Maze->CellCenterXY(C.X, C.Y);
			if (C.Floor == Top && Maze->At(C.X, C.Y, C.Floor).Role != ECellRole::DropTop && FVector2D::DistSquared(P, FVector2D(From)) < Best)
			{
				Best = FVector2D::DistSquared(P, FVector2D(From));
				Above = P;
			}
		}
		if (From.Z < WallTop + 1.f)
		{
			// Straight up first, clear of the walls.
			const FVector2D Mid = Maze->CellCenterXY(A.X, A.Y);
			OutPoint = FVector(FMath::Clamp(From.X, Mid.X - 1.2f, Mid.X + 1.2f), FMath::Clamp(From.Y, Mid.Y - 1.2f, Mid.Y + 1.2f), Over);
		}
		else
		{
			OutPoint = FVector(Above, Over);
		}
		return true;
	}
	const FVector2D Mid = Maze->CellCenterXY(A.X, A.Y);
	const float FloorZ = FMaze::FloorZ(A.Floor), OffMid = FVector2D::Distance(FVector2D(From), Mid);
	const int32 Next = NextCell(Me, Goal, true);
	const FCellCoord B = Next == INDEX_NONE ? A : Maze->FromIndex(Next);
	const bool bShaft = Next != INDEX_NONE && A.X == B.X && A.Y == B.Y && A.Floor != B.Floor;
	if (bShaft)
	{
		// To its middle, then straight up / down.
		const float High = FMath::Clamp(float(From.Z), FloorZ + 1.4f, FloorZ + FlyHeightM + 0.3f);
		OutPoint = OffMid > 0.55f ? FVector(Mid, From.Z < FloorZ + 1.f && A.Floor > B.Floor ? float(From.Z) : High) : FVector(Mid, FMaze::FloorZ(B.Floor) + FlyHeightM);
		return true;
	}
	// Still in the shaft it came through: out of it first.
	if ((Maze->At(A.X, A.Y, A.Floor).Role == ECellRole::DropTop && From.Z < FloorZ + 1.2f && OffMid < DropHoleHalfM)
		|| (HasShaftAbove(Me) && From.Z > FloorZ + 3.3f))
	{
		OutPoint = FVector(Mid, FloorZ + FlyHeightM);
		return true;
	}
	if (Next == INDEX_NONE || IsStraightTo(Me, Goal))
	{
		return false;
	}
	// From cell to cell like the walkers; over a flight of stairs along its slope.
	const bool bAlongX = A.X != B.X;
	const float Off = bAlongX ? From.Y - Mid.Y : From.X - Mid.X;
	const FVector2D There = FMath::Abs(Off) > 1.2f ? Mid : Maze->CellCenterXY(B.X, B.Y);
	const FCellCoord& Aim = FMath::Abs(Off) > 1.2f ? A : B;
	const ECellRole AimRole = Maze->At(Aim.X, Aim.Y, Aim.Floor).Role;
	const float Ground = IsStairs(AimRole) ? Maze->FloorBelow(There.X, There.Y, FMaze::FloorZ(Aim.Floor) + (AimRole == ECellRole::StairUpperB ? 0.f : 1.f)) : FMaze::FloorZ(Aim.Floor);
	OutPoint = FVector(There, Ground + FlyHeightM);
	return true;
}

TArray<int32> FLabyrinthNav::CellsAround(const FVector& Feet, int32 MinSteps, int32 MaxSteps, bool bFly) const
{
	using namespace LabyrinthNavLocal;
	const TArray<int32> Steps = Field(CellOf(Feet), bFly);
	TArray<int32> Cells;
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		const FCellCoord C = Maze->FromIndex(i);
		const ECellRole R = Maze->Cells[i].Role;
		if (Steps[i] >= MinSteps && Steps[i] <= MaxSteps && IsWalkable(R) && !IsStairs(R) && R != ECellRole::DropTop && R != ECellRole::Exit)
		{
			Cells.Add(i);
		}
	}
	Cells.StableSort([&](int32 A, int32 B) { return Steps[A] < Steps[B]; });
	return Cells;
}

int32 FLabyrinthNav::PatrolCell(const FVector& Feet, float Random01) const
{
	const int32 Home = CellOf(Feet);
	const TArray<int32> Near = Home != INDEX_NONE ? CellsAround(Feet, 1, PatrolCells, false) : TArray<int32>();
	// The far ends of the corridors that lead away from here (and back: a one-way gate may not).
	TArray<int32> Ends;
	for (int32 Steps = PatrolCells; Steps > 0 && Ends.Num() == 0; --Steps)
	{
		Ends = Near.FilterByPredicate([&](int32 C) { return StepsBetween(Home, C, false) == Steps && IsStraightTo(Home, C) && IsStraightTo(C, Home); });
	}
	return Ends.Num() > 0 ? Ends[FMath::Clamp(int32(Random01 * Ends.Num()), 0, Ends.Num() - 1)] : INDEX_NONE;
}

FVector FLabyrinthNav::CellFloor(int32 Cell) const
{
	return Maze->CellFloorPos(Maze->FromIndex(Cell));
}
