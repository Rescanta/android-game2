#include "World/CastleNav.h"
#include "World/CastleLayout.h"

namespace CastleNavLocal
{
	using CastleNav::EZone;
	using namespace CastleLayout;

	/** Where walkers stand in a zone (see ClampToZone) and its floor. */
	struct FZoneBox { float X0, X1, Y0, Y1, Floor; };

	FZoneBox BoxOf(EZone Z)
	{
		constexpr float WingIn = YardHalfY + 1.2f;  // 22.2: past the arcade's columns
		constexpr float WingOut = 25.f;             // clear of the stair flights along the outer wall
		constexpr float N0 = YardX1 + 1.f, N1 = PartX0 - 1.1f; // the north wing / roof
		constexpr float S0 = WardInX + 1.1f, S1 = YardX0 - 1.f;
		constexpr float W0 = YardX0 + 1.f, W1 = YardX1 - 1.f;
		switch (Z)
		{
		case EZone::Hall:   return { -39.5f, -29.f, -13.f, 13.f, GroundZ };
		case EZone::RampW:  return { -22.f, 28.f, -30.f, -25.8f, RampartZ };
		case EZone::RampE:  return { -22.f, 28.f, 25.8f, 30.f, RampartZ };
		case EZone::RampSW: return { -30.4f, -28.1f, -23.f, -17.4f, RampartZ };
		case EZone::RampSE: return { -30.4f, -28.1f, 17.4f, 23.f, RampartZ };
		case EZone::RoofN:  return { N0, N1, -28.f, 28.f, GroundZ };
		case EZone::RoofW:  return { W0, W1, -WingOut, -WingIn, GroundZ };
		case EZone::RoofE:  return { W0, W1, WingIn, WingOut, GroundZ };
		case EZone::RoofS:  return { S0, S1, -25.f, 25.f, GroundZ };
		case EZone::Mid:    return { PartX1 + 1.1f, MidCoreX - 1.1f, -23.f, 23.f, MidZ };
		case EZone::MidN:   return { N0, N1, -27.5f, 27.5f, MidZ };
		case EZone::MidGW:  return { MidCoreX + 1.f, MidNorthX - 1.2f, -25.2f, -MidCoreHalfY - 1.2f, MidZ };
		case EZone::MidGE:  return { MidCoreX + 1.f, MidNorthX - 1.2f, MidCoreHalfY + 1.2f, 25.2f, MidZ };
		case EZone::MidW:   return { W0, W1, -WingOut, -WingIn, MidZ };
		case EZone::MidE:   return { W0, W1, WingIn, WingOut, MidZ };
		case EZone::MidS:   return { S0, S1, -25.f, 25.f, MidZ };
		case EZone::Low:    return { PartX1 + 1.1f, LowCoreX - 1.2f, -23.f, 23.f, LowZ };
		case EZone::LowN:   return { N0, N1, -27.5f, 27.5f, LowZ };
		case EZone::LowW:   return { W0, W1, -WingOut, -WingIn, LowZ };
		case EZone::LowE:   return { W0, W1, WingIn, WingOut, LowZ };
		case EZone::LowS:   return { S0, S1, -25.f, 25.f, LowZ };
		case EZone::Yard:   return { W0, W1, -YardHalfY + 1.f, YardHalfY - 1.f, LowZ };
		default:            return { -25.f, 30.5f, -26.f, 26.f, GroundZ }; // the courtyard
		}
	}

	struct FNode
	{
		FVector P;
		EZone Zone = EZone::None; // the link's end lies in this zone; None = a point on the way
		int32 Next = INDEX_NONE;  // the link's following point
	};
	struct FEdge { int32 To; float Length; };

	struct FGraph
	{
		TArray<FNode> Nodes;
		TArray<TArray<FEdge>> Edges;

		void Link(EZone A, EZone B, std::initializer_list<FVector> Points)
		{
			const int32 First = Nodes.Num();
			for (const FVector& P : Points)
			{
				const int32 i = Nodes.Add({ P, EZone::None, INDEX_NONE });
				if (i > First)
				{
					Nodes[i - 1].Next = i;
				}
			}
			Nodes[First].Zone = A;
			Nodes.Last().Zone = B;
		}
		void Finish()
		{
			Edges.SetNum(Nodes.Num());
			auto Join = [&](int32 A, int32 B)
			{
				const float D = FVector::Dist(Nodes[A].P, Nodes[B].P);
				Edges[A].Add({ B, D });
				Edges[B].Add({ A, D });
			};
			for (int32 i = 0; i < Nodes.Num(); ++i)
			{
				if (Nodes[i].Next != INDEX_NONE)
				{
					Join(i, Nodes[i].Next);
				}
				for (int32 k = i + 1; Nodes[i].Zone != EZone::None && k < Nodes.Num(); ++k)
				{
					if (Nodes[k].Zone == Nodes[i].Zone)
					{
						Join(i, k);
					}
				}
			}
		}
	};

	/** The doorways both walkers and flyers use (all on one floor), Up metres above it. */
	void AddDoors(FGraph& G, float Up)
	{
		const float M = MidZ + Up, L = LowZ + Up;
		for (const FOpening& O : PartOpenings())
		{
			G.Link(EZone::Mid, EZone::MidN, { FVector(PartX1 + 1.2f, O.Y, M), FVector(PartX0 - 1.2f, O.Y, M) });
			G.Link(EZone::Low, EZone::LowN, { FVector(PartX1 + 1.2f, O.Y, L), FVector(PartX0 - 1.2f, O.Y, L) });
		}
		for (const float S : { -1.f, 1.f })
		{
			const bool bW = S < 0.f;
			const float Y = S * 23.4f; // between the arcade's columns and the stairs along the outer wall
			G.Link(bW ? EZone::MidGW : EZone::MidGE, EZone::Mid, { FVector(MidCoreX + 1.5f, S * 21.5f, M), FVector(MidCoreX - 1.5f, S * 21.5f, M) });
			G.Link(EZone::MidN, bW ? EZone::MidW : EZone::MidE, { FVector(YardX1 + 1.5f, Y, M), FVector(YardX1 - 1.5f, Y, M) });
			G.Link(bW ? EZone::MidW : EZone::MidE, EZone::MidS, { FVector(YardX0 + 1.5f, Y, M), FVector(YardX0 - 1.5f, Y, M) });
			G.Link(EZone::LowN, bW ? EZone::LowW : EZone::LowE, { FVector(YardX1 + 1.5f, Y, L), FVector(YardX1 - 1.5f, Y, L) });
			G.Link(bW ? EZone::LowW : EZone::LowE, EZone::LowS, { FVector(YardX0 + 1.5f, Y, L), FVector(YardX0 - 1.5f, Y, L) });
		}
	}

	/** The arcade bays between the yard and one storey's wings at height Z. */
	void AddBays(FGraph& G, bool bMid, float Z)
	{
		constexpr float Out = YardHalfY - 2.f, In = YardHalfY + 2.f;
		for (int32 i = 0; i < YardBaysX; ++i)
		{
			const float X = YardBayX(i);
			G.Link(EZone::Yard, bMid ? EZone::MidW : EZone::LowW, { FVector(X, -Out, Z), FVector(X, -In, Z) });
			G.Link(EZone::Yard, bMid ? EZone::MidE : EZone::LowE, { FVector(X, Out, Z), FVector(X, In, Z) });
		}
		for (int32 i = 0; i < YardBaysY; ++i)
		{
			const float Y = YardBayY(i);
			G.Link(EZone::Yard, bMid ? EZone::MidN : EZone::LowN, { FVector(YardX1 - 2.f, Y, Z), FVector(YardX1 + 2.f, Y, Z) });
			G.Link(EZone::Yard, bMid ? EZone::MidS : EZone::LowS, { FVector(YardX0 + 2.f, Y, Z), FVector(YardX0 - 2.f, Y, Z) });
		}
	}

	FGraph MakeWalk(bool bGateOpen)
	{
		FGraph G;
		const float T = GroundZ, R = RampartZ, M = MidZ, L = LowZ;
		AddDoors(G, 0.f);
		AddBays(G, false, L);
		if (bGateOpen)
		{
			G.Link(EZone::Hall, EZone::RoofN, { FVector(-39.3f, 0.f, T), FVector(-44.8f, 0.f, T) });
		}
		for (const float S : { -1.f, 1.f })
		{
			const bool bW = S < 0.f;
			const EZone Ramp = bW ? EZone::RampW : EZone::RampE, RampS = bW ? EZone::RampSW : EZone::RampSE;
			const EZone MidWing = bW ? EZone::MidW : EZone::MidE, Roof = bW ? EZone::RoofW : EZone::RoofE;
			// Side portals of the Great Hall (round its pillars).
			G.Link(EZone::Court, EZone::Hall, { FVector(-24.f, S * 7.1f, T), FVector(-30.2f, S * 7.1f, T), FVector(-30.2f, 0.f, T) });
			// Grand stairs up to the ramparts, along them, round the corner tower, down the stairs beside the keep.
			G.Link(EZone::Court, Ramp, { FVector(-11.f, S * 19.5f, T), FVector(-11.f, S * 23.2f, T), FVector(-9.5f, S * 23.2f, T), FVector(4.f, S * 23.2f, R), FVector(5.7f, S * 23.4f, R), FVector(5.7f, S * 27.6f, R) });
			G.Link(Ramp, RampS, { FVector(-20.5f, S * 27.4f, R), FVector(-24.f, S * 24.2f, R), FVector(-28.7f, S * 23.2f, R) });
			G.Link(RampS, EZone::RoofN, { FVector(-31.f, S * 20.5f, R), FVector(-32.2f, S * 20.5f, R), FVector(-45.4f, S * 20.5f, T), FVector(-47.f, S * 20.5f, T) });
			// Cloister -> mid gallery.
			G.Link(EZone::Court, bW ? EZone::MidGW : EZone::MidGE, { FVector(20.7f, S * 23.2f, T), FVector(20.7f, S * 27.25f, T), FVector(18.5f, S * 27.25f, T),
				FVector(5.5f, S * 27.25f, M), FVector(3.6f, S * 27.25f, M), FVector(3.6f, S * 24.f, M) });
			// Mid storey -> roof terrace, yard storey -> mid storey (along the outer wall).
			G.Link(MidWing, EZone::RoofN, { FVector(-66.9f, S * 24.2f, M), FVector(-66.9f, S * 27.1f, M), FVector(-65.5f, S * 27.1f, M), FVector(-52.5f, S * 27.1f, T), FVector(-50.8f, S * 27.1f, T) });
			G.Link(bW ? EZone::LowW : EZone::LowE, MidWing, { FVector(-82.6f, S * 24.2f, L), FVector(-82.6f, S * 27.1f, L), FVector(-81.f, S * 27.1f, L), FVector(-68.f, S * 27.1f, M),
				FVector(-66.8f, S * 27.1f, M), FVector(-66.8f, S * 24.2f, M) });
			// The roof terrace round the yard.
			G.Link(EZone::RoofN, Roof, { FVector(YardX1 + 1.5f, S * 23.4f, T), FVector(YardX1 - 1.5f, S * 23.4f, T) });
			G.Link(Roof, EZone::RoofS, { FVector(YardX0 + 1.5f, S * 23.4f, T), FVector(YardX0 - 1.5f, S * 23.4f, T) });
		}
		G.Finish();
		return G;
	}

	FGraph MakeFly()
	{
		FGraph G;
		AddDoors(G, 2.4f);
		AddBays(G, false, LowZ + 2.4f);
		AddBays(G, true, MidZ + 2.8f); // over the parapet
		for (const float S : { -1.f, 1.f })
		{
			// Past the keep: between it and the corner tower, or wide round the walls.
			G.Link(EZone::SkyN, EZone::SkyS, { FVector(-24.f, S * 19.5f, 11.f), FVector(-47.f, S * 19.5f, 9.f) });
			G.Link(EZone::SkyN, EZone::SkyS, { FVector(-8.f, S * 42.f, 12.f), FVector(-58.f, S * 38.f, 9.f) });
			for (const float X : { -77.f, -60.f })
			{
				G.Link(EZone::SkyS, EZone::Yard, { FVector(X, S * 13.f, 4.5f), FVector(X, S * 13.f, -3.f) });
			}
		}
		// Into the Great Hall by its three portals, under the balcony (nobody is safe in there).
		for (const float Y : { -7.1f, 0.f, 7.1f })
		{
			G.Link(EZone::SkyN, EZone::Hall, { FVector(-22.5f, Y, GroundZ + 2.6f), FVector(-30.f, Y, GroundZ + 2.3f) });
		}
		G.Link(EZone::SkyS, EZone::Yard, { FVector(-68.5f, 0.f, 4.5f), FVector(-68.5f, 0.f, -3.f) });
		G.Finish();
		return G;
	}

	const FGraph& Walk(bool bGateOpen)
	{
		static const FGraph Shut = MakeWalk(false), Open = MakeWalk(true);
		return bGateOpen ? Open : Shut;
	}
	const FGraph& Fly()
	{
		static const FGraph G = MakeFly();
		return G;
	}

	/** A walker is at a point of its way once this near to it (metres, level). */
	constexpr float WalkReached = 0.8f;

	/** Is P (feet for walkers, the body for flyers) between A and B on a link? */
	bool OnStretch(const FVector& P, const FVector& A, const FVector& B, bool bFly)
	{
		const FVector AB = B - A;
		if (bFly)
		{
			const float T = FVector::DotProduct(P - A, AB) / FMath::Max(AB.SizeSquared(), 1e-4);
			return T > 0.f && T < 1.f && FVector::Dist(P, A + AB * T) < 2.f;
		}
		const FVector2D AB2(AB);
		const float T = FVector2D::DotProduct(FVector2D(P - A), AB2) / FMath::Max(AB2.SizeSquared(), 1e-4);
		if (T <= 0.f || T >= 1.f)
		{
			return false;
		}
		const FVector On = A + AB * T;
		return FVector2D::Distance(FVector2D(P), FVector2D(On)) < (FMath::Abs(AB.Z) > 0.5f ? 1.9f : 0.9f) && FMath::Abs(P.Z - On.Z) < 1.1f;
	}

	/** A walker right at the end of a link: in the room (or on the roof) it leads to, free to go anywhere. */
	bool AtEnd(const FVector& P, const FNode& N)
	{
		return N.Zone != EZone::None && FVector2D::Distance(FVector2D(P), FVector2D(N.P)) < WalkReached + 0.25f;
	}

	/** The nodes a point is directly connected to. A walker on a link (stairs and their landings, a doorway) goes on to one
	 *  of its ends (bOnLink): turning off at the foot of the stairs he would walk back onto them, for ever. */
	TArray<FEdge> Reach(const FGraph& G, const FVector& P, EZone Zone, bool bFly, bool& bOnLink, int32& OutStretch)
	{
		TArray<FEdge> Out;
		OutStretch = INDEX_NONE;
		for (int32 i = 0; i < G.Nodes.Num(); ++i)
		{
			const int32 N = G.Nodes[i].Next;
			if (N != INDEX_NONE && OnStretch(P, G.Nodes[i].P, G.Nodes[N].P, bFly))
			{
				bOnLink |= !bFly && !AtEnd(P, G.Nodes[i]) && !AtEnd(P, G.Nodes[N]);
				OutStretch = i;
				Out.Add({ i, float(FVector::Dist(P, G.Nodes[i].P)) });
				Out.Add({ N, float(FVector::Dist(P, G.Nodes[N].P)) });
			}
		}
		for (int32 i = 0; !bOnLink && i < G.Nodes.Num(); ++i)
		{
			if (G.Nodes[i].Zone == Zone)
			{
				Out.Add({ i, float(FVector::Dist(P, G.Nodes[i].P)) });
			}
		}
		return Out;
	}

	/** Shortest way From -> To; the first point of it that isn't reached yet (To when there is none in between). */
	FVector NextPoint(const FGraph& G, const FVector& From, EZone ZoneFrom, const FVector& To, EZone ZoneTo, bool bFly, float* OutLengthM)
	{
		bool bFromLink = false, bToLink = false;
		int32 StretchFrom, StretchTo;
		const TArray<FEdge> Starts = Reach(G, From, ZoneFrom, bFly, bFromLink, StretchFrom);
		const TArray<FEdge> Ends = Reach(G, To, ZoneTo, bFly, bToLink, StretchTo);
		if (OutLengthM)
		{
			*OutLengthM = FVector::Dist(From, To);
		}
		if ((ZoneFrom == ZoneTo && !bFromLink && !bToLink) || (StretchFrom != INDEX_NONE && StretchFrom == StretchTo) || !Starts.Num() || !Ends.Num())
		{
			return To;
		}
		// Dijkstra backwards from the goal, so Next[] leads from any node towards it.
		constexpr float Far = 1.e6f;
		const int32 N = G.Nodes.Num();
		TArray<float> Cost;
		TArray<int32> Next;
		TArray<bool> bDone;
		Cost.Init(Far, N);
		Next.Init(INDEX_NONE, N);
		bDone.Init(false, N);
		for (const FEdge& E : Ends)
		{
			Cost[E.To] = FMath::Min(Cost[E.To], E.Length);
		}
		for (;;)
		{
			int32 Best = INDEX_NONE;
			for (int32 i = 0; i < N; ++i)
			{
				if (!bDone[i] && Cost[i] < Far && (Best == INDEX_NONE || Cost[i] < Cost[Best]))
				{
					Best = i;
				}
			}
			if (Best == INDEX_NONE)
			{
				break;
			}
			bDone[Best] = true;
			for (const FEdge& E : G.Edges[Best])
			{
				if (Cost[Best] + E.Length < Cost[E.To])
				{
					Cost[E.To] = Cost[Best] + E.Length;
					Next[E.To] = Best;
				}
			}
		}
		int32 At = INDEX_NONE;
		float Length = Far;
		for (const FEdge& E : Starts)
		{
			if (E.Length + Cost[E.To] < Length)
			{
				Length = E.Length + Cost[E.To];
				At = E.To;
			}
		}
		if (At == INDEX_NONE)
		{
			return To;
		}
		if (OutLengthM)
		{
			*OutLengthM = Length;
		}
		auto Reached = [&](const FVector& P)
		{
			return bFly ? FVector::Dist(From, P) < 1.6f : FVector2D::Distance(FVector2D(From), FVector2D(P)) < WalkReached && FMath::Abs(From.Z - P.Z) < 1.6f;
		};
		while (At != INDEX_NONE && Reached(G.Nodes[At].P))
		{
			At = Next[At];
		}
		return At == INDEX_NONE ? To : G.Nodes[At].P;
	}
}

CastleNav::EZone CastleNav::ZoneAt(const FVector& P)
{
	using namespace CastleLayout;
	const bool bW = P.Y < 0.f;
	constexpr float Under = 0.9f;
	if (InYard(P.X, P.Y))
	{
		return EZone::Yard; // (also while jumping down into it)
	}
	auto Wing = [&](EZone North, EZone West, EZone East, EZone South)
	{
		return P.X <= YardX0 ? South : P.X >= YardX1 ? North : bW ? West : East;
	};
	constexpr float PartX = (PartX0 + PartX1) * 0.5f;
	if (P.Z >= GroundZ - Under)
	{
		const bool bUp = P.Z > RampartZ - 1.7f;
		if (P.X > KeepFrontX + 0.9f)
		{
			return bUp && FMath::Abs(P.Y) > 21.f ? (bW ? EZone::RampW : EZone::RampE) : EZone::Court;
		}
		if (P.X > KeepBackX && (bUp || FMath::Abs(P.Y) < KeepHalfY + 0.4f))
		{
			return bUp ? (bW ? EZone::RampSW : EZone::RampSE) : EZone::Hall;
		}
		return Wing(EZone::RoofN, EZone::RoofW, EZone::RoofE, EZone::RoofS);
	}
	if (P.Z >= MidZ - Under)
	{
		return P.X > MidCoreX ? (bW ? EZone::MidGW : EZone::MidGE) : P.X > PartX ? EZone::Mid : Wing(EZone::MidN, EZone::MidW, EZone::MidE, EZone::MidS);
	}
	return P.X > PartX ? EZone::Low : Wing(EZone::LowN, EZone::LowW, EZone::LowE, EZone::LowS);
}

CastleNav::EZone CastleNav::FlyZoneAt(const FVector& P)
{
	using namespace CastleLayout;
	// (The player's feet or the middle of a flyer, so higher up than for walkers still counts as in the hall.)
	if (P.X > KeepBackX && P.X < KeepFrontX - 0.7f && FMath::Abs(P.Y) < KeepHalfY && P.Z >= GroundZ - 0.9f && P.Z < RampartZ - 0.5f)
	{
		return EZone::Hall;
	}
	const EZone Sky = P.X > -36.f ? EZone::SkyN : EZone::SkyS;
	if (P.Z >= GroundZ - 0.9f || DistanceInsideCastle(P.X, P.Y) < -0.5f)
	{
		return Sky;
	}
	return ZoneAt(P);
}

CastleNav::EStorey CastleNav::StoreyOf(EZone Zone)
{
	return Zone >= EZone::Low && Zone <= EZone::Yard ? EStorey::Low : Zone >= EZone::Mid && Zone <= EZone::MidS ? EStorey::Mid : EStorey::Top;
}

float CastleNav::FloorOf(EZone Zone)
{
	return CastleNavLocal::BoxOf(Zone).Floor;
}

FVector2D CastleNav::ClampToZone(EZone Zone, const FVector2D& XY)
{
	const CastleNavLocal::FZoneBox B = CastleNavLocal::BoxOf(Zone);
	return FVector2D(FMath::Clamp(XY.X, B.X0, B.X1), FMath::Clamp(XY.Y, B.Y0, B.Y1));
}

FVector CastleNav::NextWalkPoint(const FVector& From, const FVector& To, bool bGateOpen, float* OutLengthM)
{
	return CastleNavLocal::NextPoint(CastleNavLocal::Walk(bGateOpen), From, ZoneAt(From), To, ZoneAt(To), false, OutLengthM);
}

bool CastleNav::NextFlyPoint(const FVector& From, const FVector& To, FVector& OutPoint)
{
	const EZone A = FlyZoneAt(From), B = FlyZoneAt(To);
	OutPoint = To;
	if (A == B)
	{
		return false;
	}
	OutPoint = CastleNavLocal::NextPoint(CastleNavLocal::Fly(), From, A, To, B, true, nullptr);
	return !OutPoint.Equals(To, 0.01f);
}
