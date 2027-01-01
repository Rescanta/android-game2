#include "World/LakeCastleNav.h"

#include "World/LakeCastleRules.h"

namespace LakeCastleNavLocal
{
	using namespace LakeCastleRules;

	constexpr float LandingY = 6.3f; // the middle of a flight's ends, clear of its rails
	constexpr float StairX(int32 Flight) { return Flight == 1 ? 13.2f : -13.2f; }

	/** The flight (0..2) these feet stand on, or -1. */
	int32 FlightAt(const FVector& P)
	{
		for (int32 F = 0; F < NumInteriorStoreys; ++F)
		{
			if (FMath::Abs(P.X - StairX(F)) < 1.7f && FMath::Abs(P.Y) < 5.1f && P.Z > FloorZ(F) - 0.6f && P.Z < FloorZ(F + 1) - 0.05f)
			{
				return F;
			}
		}
		return INDEX_NONE;
	}

	bool Crosses(const FVector2D& A, const FVector2D& B, const FBox2D& R)
	{
		float T0 = 0.f, T1 = 1.f;
		for (int32 i = 0; i < 2; ++i)
		{
			const float D = B[i] - A[i];
			if (FMath::Abs(D) < 1e-5f)
			{
				if (A[i] <= R.Min[i] || A[i] >= R.Max[i])
				{
					return false;
				}
				continue;
			}
			float N = (R.Min[i] - A[i]) / D, F = (R.Max[i] - A[i]) / D;
			if (N > F)
			{
				Swap(N, F);
			}
			T0 = FMath::Max(T0, N);
			T1 = FMath::Min(T1, F);
		}
		return T0 < T1 - 1e-4f;
	}

	/** The next corner on the shortest way from From to To round the rectangles. */
	FVector2D Around(const FVector2D& From, const FVector2D& To, const TArray<FBox2D>& Solid, float Room = LakeCastleNav::BodyMetres)
	{
		TArray<FBox2D> Fat;
		TArray<bool> Within[2]; // (standing on one's edge: it doesn't count for the way out of it)
		TArray<FVector2D> Nodes = { From, To };
		for (const FBox2D& S : Solid)
		{
			// Somebody already closer than a body's width (pushed against it, or the player leaning there) isn't stuck.
			FBox2D R = S.ExpandBy(Room);
			if (R.IsInside(From) || R.IsInside(To))
			{
				R = S.ExpandBy(-0.05f);
			}
			Fat.Add(R);
			Within[0].Add(R.IsInside(From));
			Within[1].Add(R.IsInside(To));
			const FBox2D C = S.ExpandBy(Room + 0.2f);
			Nodes.Append({ C.Min, FVector2D(C.Max.X, C.Min.Y), C.Max, FVector2D(C.Min.X, C.Max.Y) });
		}
		auto Free = [&](int32 A, int32 B)
		{
			for (int32 r = 0; r < Fat.Num(); ++r)
			{
				const bool bSkip = (FMath::Min(A, B) < 2 && Within[FMath::Min(A, B)][r]) || (FMath::Max(A, B) < 2 && Within[FMath::Max(A, B)][r]);
				if (!bSkip && Crosses(Nodes[A], Nodes[B], Fat[r]))
				{
					return false;
				}
			}
			return true;
		};
		// Dijkstra from the goal back to the walker.
		TArray<float> Far;
		TArray<int32> Next;
		TArray<bool> Done;
		Far.Init(1e9f, Nodes.Num());
		Next.Init(INDEX_NONE, Nodes.Num());
		Done.Init(false, Nodes.Num());
		Far[1] = 0.f;
		for (;;)
		{
			int32 At = INDEX_NONE;
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				At = !Done[i] && Far[i] < 1e8f && (At == INDEX_NONE || Far[i] < Far[At]) ? i : At;
			}
			if (At == INDEX_NONE || At == 0)
			{
				break;
			}
			Done[At] = true;
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				const float D = Far[At] + FVector2D::Distance(Nodes[At], Nodes[i]);
				if (!Done[i] && D < Far[i] && Free(At, i))
				{
					Far[i] = D;
					Next[i] = At;
				}
			}
		}
		return Next[0] == INDEX_NONE ? To : Nodes[Next[0]];
	}

	TArray<FBox2D> SolidOn(int32 Storey)
	{
		TArray<FBox2D> Out;
		if (Storey < NumInteriorStoreys)
		{
			for (const float X : { -5.5f, 5.5f })
			{
				for (const float Y : { -4.2f, 4.2f })
				{
					Out.Add(FBox2D(FVector2D(X - 0.5f, Y - 0.5f), FVector2D(X + 0.5f, Y + 0.5f)));
				}
			}
		}
		// The flight up from here (with its rail) and the well of the one that comes up (with its parapet), against the side walls.
		const float In = 11.3f, Out0 = HalfW + 1.f;
		for (int32 F = Storey - 1; F <= Storey; ++F)
		{
			if (F >= 0 && F < NumInteriorStoreys)
			{
				const float South = F == Storey ? -4.9f : -5.45f;
				Out.Add(StairX(F) < 0.f ? FBox2D(FVector2D(-Out0, South), FVector2D(-In, 5.3f)) : FBox2D(FVector2D(In, South), FVector2D(Out0, 5.3f)));
			}
		}
		return Out;
	}

	const FBox2D Walls(FVector2D(-20.9f, -16.9f), FVector2D(20.9f, 16.9f)); // with the towers
	constexpr float OutsideGateY = 18.2f;
	constexpr float InsideGateY = 9.4f;

	/** Outside, past the walls: round them. Between the towers (the walls stand back there) out to the open first. */
	FVector2D RoundWalls(const FVector2D& Me, const FVector2D& Goal, float Body)
	{
		if (!Walls.ExpandBy(-0.1f).IsInside(Me))
		{
			return Around(Me, Goal, { Walls }, Body);
		}
		const float Off = Body + 0.3f;
		return FMath::Abs(Me.Y) > HalfD - 1.f ? FVector2D(Me.X, FMath::Sign(Me.Y) * (Walls.Max.Y + Off)) : FVector2D(FMath::Sign(Me.X) * (Walls.Max.X + Off), Me.Y);
	}

	/** In the passage of one of the gates, or on the steps before it. */
	bool InGateway(const FVector2D& P)
	{
		return FMath::Abs(P.X) < 2.6f && FMath::Abs(P.Y) > InsideGateY && FMath::Abs(P.Y) < OutsideGateY + 0.2f;
	}
}

float LakeCastleNav::LevelAt(const FVector& Feet)
{
	const int32 Flight = LakeCastleNavLocal::FlightAt(Feet);
	return Flight != INDEX_NONE ? Flight + 0.5f
		: float(FMath::Clamp(FMath::FloorToInt32((Feet.Z - LakeCastleRules::GroundFloorZ + 0.8f) / LakeCastleRules::StoreyHeight), 0, LakeCastleRules::NumInteriorStoreys));
}

bool LakeCastleNav::IsIndoors(const FVector2D& P)
{
	using namespace LakeCastleRules;
	return (FMath::Abs(P.X) <= InnerHalfW + 0.3f && FMath::Abs(P.Y) <= InnerHalfD + 0.3f)
		|| (FMath::Abs(P.X) <= GateHalfW - WallThick && P.Y > 0.f && P.Y <= GateFrontY - 0.5f);
}

bool LakeCastleNav::CallsSpiders(const FVector& Feet)
{
	return IsIndoors(FVector2D(Feet)) && LevelAt(Feet) < 1.f && Feet.Z > -0.5f;
}

bool LakeCastleNav::Applies(const FVector& From, const FVector& To)
{
	auto Near = [](const FVector& P) { return FMath::Abs(P.X) < 24.f && FMath::Abs(P.Y) < 20.f; };
	return Near(From) && (Near(To) || IsIndoors(FVector2D(From)));
}

FVector2D LakeCastleNav::FlyPoint(const FVector2D& From, const FVector2D& To)
{
	return LakeCastleNavLocal::RoundWalls(From, To, 1.5f);
}

FVector2D LakeCastleNav::WalkPoint(const FVector& From, const FVector& To, float Body)
{
	using namespace LakeCastleNavLocal;
	const FVector2D Me(From), Goal(To);
	const bool bIn = IsIndoors(Me), bGoalIn = IsIndoors(Goal);
	const float Level = LevelAt(From), Want = bGoalIn ? LevelAt(To) : 0.f;
	if (!bIn && Level < 1.f)
	{
		if (!bGoalIn)
		{
			return InGateway(Me) ? FVector2D(0.f, FMath::Sign(Me.Y) * (OutsideGateY + 0.5f)) : RoundWalls(Me, Goal, Body);
		}
		// In through the gate that is nearer.
		const float Gate = InGateway(Me) || Me.Y > 0.f ? FMath::Sign(Me.Y) : -1.f;
		return InGateway(Me) ? FVector2D(0.f, Gate * (InsideGateY - 1.f)) : RoundWalls(Me, FVector2D(0.f, Gate * OutsideGateY), Body);
	}
	const int32 Flight = FlightAt(From);
	if (Flight != INDEX_NONE)
	{
		return FlightAt(To) == Flight ? Goal : FVector2D(StairX(Flight), Want > Level ? LandingY : -LandingY);
	}
	const int32 Storey = FMath::RoundToInt32(Level);
	const TArray<FBox2D> Solid = SolidOn(Storey);
	if (Want >= Level && Storey > 0 && FMath::Abs(Me.X - StairX(Storey - 1)) < 1.7f && Me.Y > 0.f && Me.Y < 5.4f)
	{
		return FVector2D(StairX(Storey - 1), LandingY); // on the last step of the flight up here
	}
	if (FMath::Abs(Want - Level) > 0.25f)
	{
		// To the foot of the stairs up, or the head of the stairs down, and then onto them.
		const bool bUp = Want > Level;
		const int32 F = bUp ? Storey : Storey - 1;
		const FVector2D End(StairX(F), bUp ? -LandingY : LandingY);
		const bool bThere = FMath::Abs(Me.X - End.X) < 0.9f && Me.Y * FMath::Sign(End.Y) > 0.f && FMath::Abs(Me.Y) < 7.6f;
		return bThere ? FVector2D(End.X, -End.Y) : Around(Me, End, Solid);
	}
	if (!bGoalIn)
	{
		const float Gate = FVector2D::Distance(Me, FVector2D(0.f, OutsideGateY)) + FVector2D::Distance(Goal, FVector2D(0.f, OutsideGateY))
			<= FVector2D::Distance(Me, FVector2D(0.f, -OutsideGateY)) + FVector2D::Distance(Goal, FVector2D(0.f, -OutsideGateY)) ? 1.f : -1.f;
		return FMath::Abs(Me.X) < 1.f && Me.Y * Gate > InsideGateY - 1.2f ? FVector2D(0.f, Gate * (OutsideGateY + 0.5f)) : Around(Me, FVector2D(0.f, Gate * (InsideGateY - 0.4f)), Solid);
	}
	return Around(Me, Goal, Solid);
}

TArray<FVector> LakeCastleNav::NestSpots()
{
	const float Z = LakeCastleRules::FloorZ(1);
	return { FVector(-2.f, -7.f, Z), FVector(2.2f, -7.f, Z), FVector(-2.f, 0.f, Z), FVector(2.2f, 0.f, Z), FVector(8.5f, -7.5f, Z), FVector(8.5f, 1.f, Z) };
}

int32 LakeCastleNav::FNest::Tick(float DeltaSeconds, bool bCalled, int32 Alive)
{
	Wait = FMath::Max(0.f, Wait - DeltaSeconds);
	if (!bCalled || Wait > 0.f || Alive >= MaxAlive)
	{
		return 0;
	}
	Wait = EverySeconds;
	return FMath::Min(AtOnce, MaxAlive - Alive);
}
