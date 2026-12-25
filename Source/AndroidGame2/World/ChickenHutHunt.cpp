#include "World/ChickenHutHunt.h"

#include "World/LakeTerrain.h"

namespace ChickenHutWalk
{
	bool FHutHunt::IsBlocked(const FLakeTerrain& Terrain, const TArray<FVector2D>& Stones, const TArray<FVector2D>& Fires, const FVector2D& P)
	{
		// (The cabin is ~4 m from its middle to its corners; the forest starts right behind the boundary.)
		if (Terrain.ShoreDistance(P.X, P.Y) < 11.f || Terrain.DistanceInsideBoundary(P.X, P.Y) < 8.f
			|| Terrain.IsNearLakeCastle(P.X, P.Y, 6.f))
		{
			return true;
		}
		const FVector2D L = Terrain.YardFrame().ToLocal(P);
		const FVector2D H = L - FLakeTerrain::HouseLocal();
		if (FMath::Abs(H.X) < FLakeTerrain::HouseWidth * 0.5f + 8.f && H.Y > -10.f && H.Y < FLakeTerrain::HouseDepth + 8.f)
		{
			return true; // the brick house
		}
		if (FMath::Abs(L.X) < 18.f && L.Y < 26.f)
		{
			return true; // the yard: tank, tripod, boards... and where the player starts
		}
		for (const FVector2D& S : Stones)
		{
			if (FVector2D::DistSquared(S, P) < FMath::Square(3.5f))
			{
				return true;
			}
		}
		for (const FVector2D& F : Fires)
		{
			if (FVector2D::DistSquared(F, P) < FMath::Square(5.f))
			{
				return true;
			}
		}
		return false;
	}

	void FHutHunt::Start(const FLakeTerrain& Terrain, const TArray<FVector2D>& Trees, const FVector2D& InPos, float InYaw)
	{
		*this = FHutHunt();
		Pos = InPos;
		Yaw = InYaw;
		// Places ~5 m apart on the whole meadow ring: columns round the lake, rows away from the water.
		constexpr int32 Columns = 160;
		constexpr int32 Rows = 26;
		constexpr float FirstRow = 14.f;
		constexpr float RowStep = 5.f;
		constexpr float TreeCost = 12.f; // a detour of so many metres is better than a tree
		const TArray<FVector2D> Stones = Terrain.BigStones(), Fires = Terrain.FirePlaces();
		TArray<int32> Index;
		Index.Init(INDEX_NONE, Columns * Rows);
		TArray<int32> TreesAt;
		for (int32 C = 0; C < Columns; ++C)
		{
			const float Theta = -UE_PI + UE_TWO_PI * C / Columns;
			for (int32 R = 0; R < Rows; ++R)
			{
				const float S = FirstRow + RowStep * R;
				if (S > Terrain.BoundaryDistance(Theta))
				{
					break;
				}
				const FVector2D P = Terrain.PointAt(Theta, S);
				if (IsBlocked(Terrain, Stones, Fires, P))
				{
					continue;
				}
				Index[C * Rows + R] = Nodes.Num();
				Nodes.AddDefaulted_GetRef().P = P;
				int32 N = 0;
				for (const FVector2D& T : Trees)
				{
					N += FVector2D::DistSquared(T, P) < FMath::Square(TreeReach) ? 1 : 0;
				}
				TreesAt.Add(N);
			}
		}
		for (int32 C = 0; C < Columns; ++C)
		{
			for (int32 R = 0; R < Rows; ++R)
			{
				const int32 From = Index[C * Rows + R];
				for (int32 DC = -1; From != INDEX_NONE && DC <= 1; ++DC)
				{
					for (int32 DR = -1; DR <= 1; ++DR)
					{
						const int32 R2 = R + DR;
						const int32 To = (DC == 0 && DR == 0) || R2 < 0 || R2 >= Rows ? INDEX_NONE : Index[(C + DC + Columns) % Columns * Rows + R2];
						if (To != INDEX_NONE && !IsBlocked(Terrain, Stones, Fires, (Nodes[From].P + Nodes[To].P) * 0.5f))
						{
							Nodes[From].Links.Add({ To, float(FVector2D::Distance(Nodes[From].P, Nodes[To].P)) + TreeCost * TreesAt[To] });
						}
					}
				}
			}
		}
	}

	void FHutHunt::BeginSearch(int32 PostsNow)
	{
		SinceSearch = 0.f;
		if (Nodes.Num() == 0)
		{
			return;
		}
		// Walking: on from two places ahead (the search takes a moment and it must never have to turn back to a place it has
		// passed meanwhile); else from the nearest one.
		Path.SetNum(FMath::Min(Path.Num(), 2));
		int32 First = Path.Num() > 0 ? Path.Last() : 0;
		for (int32 I = 0; Path.Num() == 0 && I < Nodes.Num(); ++I)
		{
			First = FVector2D::DistSquared(Nodes[I].P, Pos) < FVector2D::DistSquared(Nodes[First].P, Pos) ? I : First;
		}
		Previous.Init(INDEX_NONE, Nodes.Num());
		Cost.Init(TNumericLimits<float>::Max(), Nodes.Num());
		Order.Reset();
		TArray<bool> Done;
		Done.Init(false, Nodes.Num());
		struct FOpen { float Cost; int32 Node; bool operator<(const FOpen& O) const { return Cost < O.Cost; } };
		TArray<FOpen> Open;
		Cost[First] = 0.f;
		Open.HeapPush({ 0.f, First });
		while (Open.Num() > 0)
		{
			FOpen Best;
			Open.HeapPop(Best);
			if (Done[Best.Node])
			{
				continue;
			}
			Done[Best.Node] = true;
			Order.Add(Best.Node);
			for (const FLink& L : Nodes[Best.Node].Links)
			{
				if (!Done[L.To] && Best.Cost + L.Cost < Cost[L.To])
				{
					Cost[L.To] = Best.Cost + L.Cost;
					Previous[L.To] = Best.Node;
					Open.HeapPush({ Cost[L.To], L.To });
				}
			}
		}
		Tested = 0;
		HalfGood = INDEX_NONE;
		PostsAtStart = PostsNow;
		bSearching = true;
	}

	void FHutHunt::GoTo(int32 Node, int32 See)
	{
		bSearching = false;
		bTurning = false;
		Bad = 0.f;
		GoalPosts = See;
		TArray<int32> Way;
		for (int32 N = Node; N != INDEX_NONE; N = Previous[N])
		{
			Way.Insert(N, 0);
		}
		if (Path.Num() > 0 && Path.Last() == Way[0])
		{
			Way.RemoveAt(0);
		}
		Path.Append(Way);
	}

	void FHutHunt::Search(const FVector2D& Player, FSight Sight)
	{
		// A few places a frame, the nearest first (each costs two line traces).
		constexpr int32 PerFrame = 12;
		for (int32 Tries = 0; Tries < PerFrame && Tested < Order.Num(); ++Tested)
		{
			const int32 N = Order[Tested];
			const FVector2D To = Player - Nodes[N].P;
			const float D = To.Size();
			if (D < NearComfortMetres || D > ComfortMetres)
			{
				continue;
			}
			++Tries;
			const int32 See = Sight(Nodes[N].P, YawFacing(To), false);
			if (See >= Posts)
			{
				GoTo(N, See);
				return;
			}
			HalfGood = See > 0 && HalfGood == INDEX_NONE ? N : HalfGood;
		}
		if (Tested < Order.Num())
		{
			return;
		}
		bSearching = false;
		if (PostsAtStart > 0)
		{
			return; // one of them can shoot from here: better than walking off
		}
		if (HalfGood != INDEX_NONE)
		{
			GoTo(HalfGood, 1);
			return;
		}
		// Nobody can see the player from anywhere: round them, always on to another place near them.
		int32 Best = INDEX_NONE;
		float BestScore = TNumericLimits<float>::Max();
		for (const int32 N : Order)
		{
			const float Score = FMath::Abs(FVector2D::Distance(Nodes[N].P, Player) - 45.f) + 0.2f * Cost[N];
			if (Score < BestScore && FVector2D::Distance(Nodes[N].P, Pos) > 15.f)
			{
				BestScore = Score;
				Best = N;
			}
		}
		if (Best != INDEX_NONE)
		{
			GoTo(Best, 0);
		}
	}

	void FHutHunt::Advance(float Dt, const FVector2D& Player, bool bPlayerAlive, FSight Sight)
	{
		if (Dt <= 0.f || !bPlayerAlive)
		{
			return;
		}
		const float Facing = YawFacing(Player - Pos);
		SinceSearch += Dt;
		Think -= Dt;
		if (Think <= 0.f)
		{
			constexpr float ThinkSeconds = 0.25f;
			Think = ThinkSeconds;
			const float D = FVector2D::Distance(Pos, Player);
			const bool bWalks = IsWalking();
			const bool bRange = D >= (bWalks ? NearComfortMetres : NearMetres) && D <= (bWalks ? ComfortMetres : LeaveMetres);
			const int32 Now = Sight(Pos, Yaw, true);
			const bool bWouldTurning = bRange && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, Facing)) > 10.f && Now < Posts;
			if (bRange && Now >= Posts)
			{
				// Good here: stands still.
				Path.Reset();
				bSearching = false;
				bTurning = false;
				Bad = 0.f;
			}
			else if (bWalks)
			{
				if (bWouldTurning && Sight(Pos, Facing, false) >= Posts)
				{
					Stop();
				}
				else if (!bSearching && SinceSearch > 1.5f)
				{
					SinceSearch = 0.f;
					const FVector2D Goal = Nodes[Path.Last()].P;
					const float GoalD = FVector2D::Distance(Goal, Player);
					if (GoalPosts < Posts || GoalD < NearComfortMetres || GoalD > ComfortMetres || Sight(Goal, YawFacing(Player - Goal), false) < Posts)
					{
						BeginSearch(0); // the player has moved on: where it is going is no good any more
					}
				}
			}
			else if (!bTurning && !bSearching)
			{
				Bad += ThinkSeconds;
				if (Bad >= PatienceSeconds)
				{
					Bad = 0.f;
					if (bWouldTurning && Sight(Pos, Facing, false) >= Posts)
					{
						Stop();
					}
					else
					{
						BeginSearch(D <= LeaveMetres ? Now : 0);
					}
				}
			}
		}
		if (bSearching)
		{
			Search(Player, Sight);
		}

		// Its legs.
		float Left = Dt * WalkSpeed * Pace;
		const float Turn = Dt * TurnSpeed * Pace;
		while (Path.Num() > 0 && FVector2D::Distance(Nodes[Path[0]].P, Pos) < 0.05f)
		{
			Path.RemoveAt(0);
			bTurning = Path.Num() == 0; // there: face the player
		}
		if (Path.Num() > 0)
		{
			const FVector2D To = Nodes[Path[0]].P - Pos;
			const float Diff = FMath::FindDeltaAngleDegrees(Yaw, YawFacing(To));
			Yaw = FRotator::NormalizeAxis(Yaw + FMath::Clamp(Diff, -Turn, Turn));
			if (FMath::Abs(Diff) < 35.f) // (a sharper corner is turned on the spot)
			{
				Pos += To.GetSafeNormal() * FMath::Min(Left, float(To.Size()));
			}
		}
		else if (bTurning)
		{
			const float Diff = FMath::FindDeltaAngleDegrees(Yaw, Facing);
			Yaw = FRotator::NormalizeAxis(Yaw + FMath::Clamp(Diff, -Turn, Turn));
			bTurning = FMath::Abs(Diff) > Turn;
		}
	}
}
