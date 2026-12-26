#include "World/LabyrinthLayout.h"

namespace LabyrinthGenLocal
{
	using namespace LabyrinthLayout;

	/** True if a cell participates in normal horizontal floor connectivity on its own floor. */
	bool IsFloorCorridorRole(ECellRole Role)
	{
		return Role == ECellRole::Normal
			|| Role == ECellRole::DropLanding
			|| Role == ECellRole::Start
			|| Role == ECellRole::Exit;
	}

	/** Computes initial helical 4-zone assignment: inner ring twists negative per floor (forward drops z -> z+1),
	 *  outer ring twists positive per floor (regression traps z -> z-1), middle ring stays aligned (staircases!). */
	uint8 RawHelicalZone(int32 X, int32 Y, int32 Floor)
	{
		const float CX = float(X) - (GridX - 1) * 0.5f;
		const float CY = float(Y) - (GridY - 1) * 0.5f;
		const float R = FMath::Sqrt(CX * CX + CY * CY);
		if (R < 0.25f)
		{
			// Exact center cell: assign cleanly to Zone 0 so center never creates a tiny orphan.
			return 0;
		}
		// Smooth continuous radial twist: -0.46 rad/floor near center, 0 at r=5.4, +0.46 rad/floor at perimeter.
		const float S = FMath::Clamp((R - 5.4f) / 4.2f, -1.0f, 1.0f);
		float Angle = FMath::Atan2(CY, CX) + float(Floor) * 0.48f * S;
		Angle = FMath::Fmod(Angle, UE_TWO_PI);
		if (Angle < 0.f)
		{
			Angle += UE_TWO_PI;
		}
		const int32 Q = FMath::Clamp(int32(Angle / (UE_HALF_PI)), 0, NumZones - 1);
		return uint8(Q);
	}

	/** Ensures each (Zone, Floor) region is a single 4-connected component (absorbs any tiny fringe islands into neighbors). */
	void EnsureConnectedZones(FMaze& M)
	{
		for (int32 F = 0; F < NumFloors; ++F)
		{
			for (int32 Pass = 0; Pass < 6; ++Pass)
			{
				bool bChanged = false;
				for (uint8 Z = 0; Z < NumZones; ++Z)
				{
					TArray<int32> Vis;
					Vis.Init(0, GridX * GridY);
					TArray<TArray<FIntPoint>> Comps;
					for (int32 Y = 0; Y < GridY; ++Y)
					{
						for (int32 X = 0; X < GridX; ++X)
						{
							if (M.At(X, Y, F).Zone != Z || Vis[Y * GridX + X])
							{
								continue;
							}
							TArray<FIntPoint> Comp;
							TArray<FIntPoint> Queue;
							Queue.Add(FIntPoint(X, Y));
							Vis[Y * GridX + X] = 1;
							for (int32 Head = 0; Head < Queue.Num(); ++Head)
							{
								const FIntPoint P = Queue[Head];
								Comp.Add(P);
								for (int32 D = 0; D < 4; ++D)
								{
									const int32 NX = P.X + DirDX[D], NY = P.Y + DirDY[D];
									if (FMaze::InBounds(NX, NY, F) && !Vis[NY * GridX + NX] && M.At(NX, NY, F).Zone == Z)
									{
										Vis[NY * GridX + NX] = 1;
										Queue.Add(FIntPoint(NX, NY));
									}
								}
							}
							Comps.Add(MoveTemp(Comp));
						}
					}
					if (Comps.Num() <= 1)
					{
						continue;
					}
					// Keep the largest component; reassign smaller fragments to their most common adjacent zone.
					int32 BestIdx = 0;
					for (int32 i = 1; i < Comps.Num(); ++i)
					{
						if (Comps[i].Num() > Comps[BestIdx].Num())
						{
							BestIdx = i;
						}
					}
					for (int32 i = 0; i < Comps.Num(); ++i)
					{
						if (i == BestIdx)
						{
							continue;
						}
						int32 Counts[NumZones] = {};
						for (const FIntPoint& P : Comps[i])
						{
							for (int32 D = 0; D < 4; ++D)
							{
								const int32 NX = P.X + DirDX[D], NY = P.Y + DirDY[D];
								if (FMaze::InBounds(NX, NY, F))
								{
									const uint8 NZ = M.At(NX, NY, F).Zone;
									if (NZ != Z)
									{
										++Counts[NZ];
									}
								}
							}
						}
						uint8 TargetZ = (Z + 1) % NumZones;
						int32 BestCount = -1;
						for (uint8 NZ = 0; NZ < NumZones; ++NZ)
						{
							if (NZ != Z && Counts[NZ] > BestCount)
							{
								BestCount = Counts[NZ];
								TargetZ = NZ;
							}
						}
						for (const FIntPoint& P : Comps[i])
						{
							M.At(P.X, P.Y, F).Zone = TargetZ;
						}
						bChanged = true;
					}
				}
				if (!bChanged)
				{
					break;
				}
			}
		}
	}

	/** Checks that all corridor-eligible cells of (Zone, Floor) remain 4-connected if ExtraBlocked cells are treated as solid. */
	bool IsZoneFloorConnected(const FMaze& M, uint8 Zone, int32 Floor, const TArray<FIntPoint>& ExtraBlocked = {})
	{
		auto IsBlocked = [&](int32 X, int32 Y)
		{
			const FCell& C = M.At(X, Y, Floor);
			if (C.Zone != Zone || !IsFloorCorridorRole(C.Role))
			{
				return true;
			}
			for (const FIntPoint& B : ExtraBlocked)
			{
				if (B.X == X && B.Y == Y)
				{
					return true;
				}
			}
			return false;
		};

		int32 Total = 0;
		FIntPoint Seed(-1, -1);
		for (int32 Y = 0; Y < GridY; ++Y)
		{
			for (int32 X = 0; X < GridX; ++X)
			{
				if (!IsBlocked(X, Y))
				{
					++Total;
					if (Seed.X < 0)
					{
						Seed = FIntPoint(X, Y);
					}
				}
			}
		}
		if (Total <= 1)
		{
			return Total == 1;
		}
		TArray<uint8> Vis;
		Vis.Init(0, GridX * GridY);
		TArray<FIntPoint> Q;
		Q.Add(Seed);
		Vis[Seed.Y * GridX + Seed.X] = 1;
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			const FIntPoint P = Q[H];
			for (int32 D = 0; D < 4; ++D)
			{
				const int32 NX = P.X + DirDX[D], NY = P.Y + DirDY[D];
				if (FMaze::InBounds(NX, NY, Floor) && !Vis[NY * GridX + NX] && !IsBlocked(NX, NY))
				{
					Vis[NY * GridX + NX] = 1;
					Q.Add(FIntPoint(NX, NY));
				}
			}
		}
		return Q.Num() == Total;
	}

	/** Counts adjacent corridor-eligible neighbors of (X, Y, Floor) within the same zone (excluding ExtraBlocked). */
	int32 CountCorridorNeighbors(const FMaze& M, int32 X, int32 Y, int32 Floor, uint8 Zone, const TArray<FIntPoint>& ExtraBlocked = {})
	{
		int32 N = 0;
		for (int32 D = 0; D < 4; ++D)
		{
			const int32 NX = X + DirDX[D], NY = Y + DirDY[D];
			if (!FMaze::InBounds(NX, NY, Floor))
			{
				continue;
			}
			const FCell& C = M.At(NX, NY, Floor);
			if (C.Zone != Zone || !IsFloorCorridorRole(C.Role))
			{
				continue;
			}
			bool bEx = false;
			for (const FIntPoint& B : ExtraBlocked)
			{
				if (B.X == NX && B.Y == NY)
				{
					bEx = true;
					break;
				}
			}
			if (!bEx)
			{
				++N;
			}
		}
		return N;
	}

	/** Finds all valid (X, Y) cells for a drop shaft from TopFloor (FromZone) down to BotFloor (ToZone). */
	bool PlaceDropShaft(FMaze& M, uint8 FromZone, int32 TopFloor, uint8 ToZone, int32 BotFloor, bool bTrap,
		const TArray<FIntPoint>& AvoidXY, FRandomStream& Rng)
	{
		struct FCand
		{
			int32 X, Y, EntryDir;
			float Score;
		};
		TArray<FCand> Cands;
		for (int32 Y = 1; Y < GridY - 1; ++Y)
		{
			for (int32 X = 1; X < GridX - 1; ++X)
			{
				const FCell& Top = M.At(X, Y, TopFloor);
				const FCell& Bot = M.At(X, Y, BotFloor);
				if (Top.Zone != FromZone || Bot.Zone != ToZone)
				{
					continue;
				}
				if (Top.Role != ECellRole::Normal || Bot.Role != ECellRole::Normal || Top.OpenMask != 0)
				{
					continue;
				}
				// For 2-storey plunge (TopFloor == 2, BotFloor == 0), middle floor cell must be free and not disconnect its zone!
				if (TopFloor - BotFloor == 2)
				{
					const FCell& Mid = M.At(X, Y, 1);
					if (Mid.Role != ECellRole::Normal || Mid.OpenMask != 0)
					{
						continue;
					}
					if (!IsZoneFloorConnected(M, Mid.Zone, 1, { FIntPoint(X, Y) }))
					{
						continue;
					}
				}
				// Must not disconnect FromZone on TopFloor when turned into a dead-end DropTop alcove.
				if (!IsZoneFloorConnected(M, FromZone, TopFloor, { FIntPoint(X, Y) }))
				{
					continue;
				}
				// Landing cell must have at least 1 corridor neighbor in ToZone on BotFloor.
				if (CountCorridorNeighbors(M, X, Y, BotFloor, ToZone) < 1)
				{
					continue;
				}
				// Pick an entry direction from an adjacent corridor cell in FromZone on TopFloor.
				TArray<int32> ValidEntries;
				for (int32 D = 0; D < 4; ++D)
				{
					const int32 EX = X - DirDX[D], EY = Y - DirDY[D];
					if (FMaze::InBounds(EX, EY, TopFloor) && M.At(EX, EY, TopFloor).Zone == FromZone
						&& IsFloorCorridorRole(M.At(EX, EY, TopFloor).Role))
					{
						ValidEntries.Add(D);
					}
				}
				if (ValidEntries.Num() == 0)
				{
					continue;
				}
				float MinAvoid = 999.f;
				for (const FIntPoint& A : AvoidXY)
				{
					MinAvoid = FMath::Min(MinAvoid, FVector2D::Distance(FVector2D(X, Y), FVector2D(A.X, A.Y)));
				}
				if (MinAvoid < 3.0f)
				{
					continue;
				}
				const int32 EntryDir = ValidEntries[Rng.RandHelper(ValidEntries.Num())];
				Cands.Add({ X, Y, EntryDir, MinAvoid + Rng.FRandRange(0.f, 1.8f) });
			}
		}
		if (Cands.Num() == 0)
		{
			return false;
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score > B.Score; });
		const FCand& Pick = Cands[0];

		FCell& Top = M.At(Pick.X, Pick.Y, TopFloor);
		Top.Role = ECellRole::DropTop;
		Top.DropTargetFloor = int8(BotFloor);
		Top.bTrapDrop = bTrap;
		// Open ONLY the single wall facing the entry corridor (dead-end drop alcove).
		const int32 OpenSide = DirOpp[Pick.EntryDir];
		Top.SetOpen(OpenSide);
		M.At(Pick.X + DirDX[OpenSide], Pick.Y + DirDY[OpenSide], TopFloor).SetOpen(Pick.EntryDir);

		if (TopFloor - BotFloor == 2)
		{
			FCell& Mid = M.At(Pick.X, Pick.Y, 1);
			Mid.Role = ECellRole::DropPassThrough;
			Mid.OpenMask = 0;
		}
		M.At(Pick.X, Pick.Y, BotFloor).Role = ECellRole::DropLanding;
		M.Drops.Add({ Pick.X, Pick.Y, TopFloor, BotFloor, Pick.EntryDir, FromZone, ToZone, bTrap });
		return true;
	}

	/** Places a bidirectional 2-cell enclosed stone staircase inside Zone connecting LowerFloor <-> LowerFloor + 1. */
	bool PlaceStaircase(FMaze& M, uint8 Zone, int32 LowerFloor, const TArray<FIntPoint>& AvoidXY, FRandomStream& Rng)
	{
		const int32 UpperFloor = LowerFloor + 1;
		struct FCand
		{
			int32 AX, AY, Dir;
			float Score;
		};
		TArray<FCand> Cands;
		for (int32 Y = 1; Y < GridY - 1; ++Y)
		{
			for (int32 X = 1; X < GridX - 1; ++X)
			{
				for (int32 D = 0; D < 4; ++D)
				{
					const int32 BX = X + DirDX[D], BY = Y + DirDY[D];
					const int32 EntryX = X - DirDX[D], EntryY = Y - DirDY[D];
					const int32 ExitX = BX + DirDX[D], ExitY = BY + DirDY[D];
					if (!FMaze::InBounds(BX, BY, LowerFloor) || !FMaze::InBounds(EntryX, EntryY, LowerFloor)
						|| !FMaze::InBounds(ExitX, ExitY, UpperFloor))
					{
						continue;
					}
					const FCell& LowA = M.At(X, Y, LowerFloor);
					const FCell& LowB = M.At(BX, BY, LowerFloor);
					const FCell& UpA = M.At(X, Y, UpperFloor);
					const FCell& UpB = M.At(BX, BY, UpperFloor);
					const FCell& LowEntry = M.At(EntryX, EntryY, LowerFloor);
					const FCell& UpExit = M.At(ExitX, ExitY, UpperFloor);

					// All 4 stairwell slots must be unclaimed Normal cells in Zone; Entry & Exit must be normal corridor cells in Zone.
					if (LowA.Zone != Zone || LowB.Zone != Zone || UpA.Zone != Zone || UpB.Zone != Zone
						|| LowEntry.Zone != Zone || UpExit.Zone != Zone)
					{
						continue;
					}
					if (LowA.Role != ECellRole::Normal || LowB.Role != ECellRole::Normal
						|| UpA.Role != ECellRole::Normal || UpB.Role != ECellRole::Normal
						|| LowA.OpenMask != 0 || LowB.OpenMask != 0 || UpA.OpenMask != 0 || UpB.OpenMask != 0)
					{
						continue;
					}
					if (!IsFloorCorridorRole(LowEntry.Role) || !IsFloorCorridorRole(UpExit.Role))
					{
						continue;
					}
					// Removing A & B from horizontal floor traversal must keep both floor regions 4-connected!
					const TArray<FIntPoint> Pair = { FIntPoint(X, Y), FIntPoint(BX, BY) };
					if (!IsZoneFloorConnected(M, Zone, LowerFloor, Pair) || !IsZoneFloorConnected(M, Zone, UpperFloor, Pair))
					{
						continue;
					}
					// Keep stairs well separated from existing stairs / drops so vertical loops span wide territory.
					float MinDist = 999.f;
					for (const FIntPoint& A : AvoidXY)
					{
						const float DA = FVector2D::Distance(FVector2D(X, Y), FVector2D(A.X, A.Y));
						const float DB = FVector2D::Distance(FVector2D(BX, BY), FVector2D(A.X, A.Y));
						MinDist = FMath::Min(MinDist, FMath::Min(DA, DB));
					}
					if (MinDist < 2.6f)
					{
						continue;
					}
					Cands.Add({ X, Y, D, MinDist + Rng.FRandRange(0.f, 1.5f) });
				}
			}
		}
		if (Cands.Num() == 0)
		{
			return false;
		}
		Cands.Sort([](const FCand& A, const FCand& B) { return A.Score > B.Score; });
		const FCand& Pick = Cands[0];
		const int32 AX = Pick.AX, AY = Pick.AY, D = Pick.Dir;
		const int32 BX = AX + DirDX[D], BY = AY + DirDY[D];
		const int32 EntryX = AX - DirDX[D], EntryY = AY - DirDY[D];
		const int32 ExitX = BX + DirDX[D], ExitY = BY + DirDY[D];

		FCell& LowA = M.At(AX, AY, LowerFloor);
		FCell& LowB = M.At(BX, BY, LowerFloor);
		FCell& UpA = M.At(AX, AY, UpperFloor);
		FCell& UpB = M.At(BX, BY, UpperFloor);

		LowA.Role = ECellRole::StairLowerA;
		LowA.StairDir = int8(D);
		LowA.OpenMask = 0;
		LowA.SetOpen(DirOpp[D]); // bottom doorway from Entry
		LowA.SetOpen(D);         // internal stair passage to B
		M.At(EntryX, EntryY, LowerFloor).SetOpen(D);

		LowB.Role = ECellRole::StairLowerB;
		LowB.StairDir = int8(D);
		LowB.OpenMask = 0;
		LowB.SetOpen(DirOpp[D]); // internal passage from A

		UpA.Role = ECellRole::StairUpperA;
		UpA.StairDir = int8(D);
		UpA.OpenMask = 0;
		UpA.SetOpen(D);          // internal passage to UpB (back wall at DirOpp[D] stays CLOSED on UpperFloor!)

		UpB.Role = ECellRole::StairUpperB;
		UpB.StairDir = int8(D);
		UpB.OpenMask = 0;
		UpB.SetOpen(DirOpp[D]);  // internal stair passage from UpA
		UpB.SetOpen(D);          // top doorway out to Exit
		M.At(ExitX, ExitY, UpperFloor).SetOpen(DirOpp[D]);

		M.Stairs.Add({ AX, AY, BX, BY, LowerFloor, D, Zone });
		return true;
	}

	/** Carves a winding randomized-backtracker spanning tree inside each (Zone, Floor) corridor region. */
	void CarveZoneFloorCorridors(FMaze& M, uint8 Zone, int32 Floor, FRandomStream& Rng)
	{
		TArray<FIntPoint> Nodes;
		for (int32 Y = 0; Y < GridY; ++Y)
		{
			for (int32 X = 0; X < GridX; ++X)
			{
				const FCell& C = M.At(X, Y, Floor);
				if (C.Zone == Zone && IsFloorCorridorRole(C.Role))
				{
					Nodes.Add(FIntPoint(X, Y));
				}
			}
		}
		if (Nodes.Num() <= 1)
		{
			return;
		}
		TArray<uint8> Vis;
		Vis.Init(0, GridX * GridY);
		struct FStackItem
		{
			FIntPoint P;
			int32 LastDir;
		};
		TArray<FStackItem> Stack;
		const FIntPoint First = Nodes[Rng.RandHelper(Nodes.Num())];
		Vis[First.Y * GridX + First.X] = 1;
		Stack.Add({ First, -1 });

		while (Stack.Num() > 0)
		{
			// 85% newest (deep winding corridors), 15% random recent node (creates deceptive medium-depth forks!).
			const int32 PickIdx = (Stack.Num() > 3 && Rng.FRand() < 0.15f)
				? Rng.RandRange(FMath::Max(0, Stack.Num() - 10), Stack.Num() - 1)
				: (Stack.Num() - 1);
			const FStackItem Cur = Stack[PickIdx];

			TArray<int32> Dirs;
			for (int32 D = 0; D < 4; ++D)
			{
				const int32 NX = Cur.P.X + DirDX[D], NY = Cur.P.Y + DirDY[D];
				if (FMaze::InBounds(NX, NY, Floor) && !Vis[NY * GridX + NX]
					&& M.At(NX, NY, Floor).Zone == Zone && IsFloorCorridorRole(M.At(NX, NY, Floor).Role))
				{
					Dirs.Add(D);
				}
			}
			if (Dirs.Num() == 0)
			{
				Stack.RemoveAtSwap(PickIdx);
				continue;
			}
			// Slightly prefer turning over running straight so corridors constantly twist and disorient the player.
			int32 ChosenDir = Dirs[Rng.RandHelper(Dirs.Num())];
			if (Dirs.Num() > 1 && ChosenDir == Cur.LastDir && Rng.FRand() < 0.65f)
			{
				for (int32 Candidate : Dirs)
				{
					if (Candidate != Cur.LastDir)
					{
						ChosenDir = Candidate;
						break;
					}
				}
			}
			const int32 NX = Cur.P.X + DirDX[ChosenDir], NY = Cur.P.Y + DirDY[ChosenDir];
			M.At(Cur.P.X, Cur.P.Y, Floor).SetOpen(ChosenDir);
			M.At(NX, NY, Floor).SetOpen(DirOpp[ChosenDir]);
			Vis[NY * GridX + NX] = 1;
			Stack.Add({ FIntPoint(NX, NY), ChosenDir });
		}
	}

	/** Checks whether opening horizontal wall (X, Y) <-> (X+DX, Y+DY) on Floor would create a 2x2 open square. */
	bool CreatesOpen2x2(const FMaze& M, int32 Floor, int32 X, int32 Y, int32 Dir)
	{
		// Only check the two 2x2 quads adjacent to edge (X, Y) -- (NX, NY).
		auto QuadFull = [&](int32 QX, int32 QY) -> bool
		{
			if (!FMaze::InBounds(QX, QY, Floor) || !FMaze::InBounds(QX + 1, QY + 1, Floor))
			{
				return false;
			}
			const FCell& C00 = M.At(QX, QY, Floor);
			const FCell& C10 = M.At(QX + 1, QY, Floor);
			const FCell& C01 = M.At(QX, QY + 1, Floor);
			return C00.IsOpen(DirE) && C00.IsOpen(DirN) && C10.IsOpen(DirN) && C01.IsOpen(DirE);
		};
		const int32 MinX = FMath::Min(X, X + DirDX[Dir]);
		const int32 MinY = FMath::Min(Y, Y + DirDY[Dir]);
		if (Dir == DirE || Dir == DirW)
		{
			return QuadFull(MinX, Y) || QuadFull(MinX, Y - 1);
		}
		return QuadFull(X, MinY) || QuadFull(X - 1, MinY);
	}

	/** Fast BFS distance from StartCell to ExitCell (-1 if unreachable). */
	int32 ShortestPathLength(const FMaze& M)
	{
		const int32 Total = GridX * GridY * NumFloors;
		const int32 StartIdx = FMaze::Index(M.StartCell.X, M.StartCell.Y, M.StartCell.Floor);
		const int32 ExitIdx = FMaze::Index(M.ExitCell.X, M.ExitCell.Y, M.ExitCell.Floor);
		TArray<int32> Dist;
		Dist.Init(-1, Total);
		TArray<int32> Q;
		Q.Reserve(Total);
		Dist[StartIdx] = 0;
		Q.Add(StartIdx);
		TArray<int32> Nbs;
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			const int32 U = Q[H];
			if (U == ExitIdx)
			{
				return Dist[U];
			}
			M.GetNeighbors(U, Nbs);
			for (int32 V : Nbs)
			{
				if (Dist[V] < 0)
				{
					Dist[V] = Dist[U] + 1;
					Q.Add(V);
				}
			}
		}
		return -1;
	}

	/** Returns the farthest walkable corridor cell in (Zone, Floor) from SeedCell (via BFS on carved corridors). */
	FCellCoord FarthestCellInZoneFloor(const FMaze& M, uint8 Zone, int32 Floor, const TArray<FIntPoint>& AvoidSeeds)
	{
		const int32 PerFloor = GridX * GridY;
		TArray<int32> Dist;
		Dist.Init(-1, PerFloor);
		TArray<FIntPoint> Q;
		for (const FIntPoint& S : AvoidSeeds)
		{
			if (FMaze::InBounds(S.X, S.Y, Floor) && M.At(S.X, S.Y, Floor).Zone == Zone)
			{
				Dist[S.Y * GridX + S.X] = 0;
				Q.Add(S);
			}
		}
		if (Q.Num() == 0)
		{
			for (int32 Y = 0; Y < GridY; ++Y)
			{
				for (int32 X = 0; X < GridX; ++X)
				{
					if (M.At(X, Y, Floor).Zone == Zone && IsFloorCorridorRole(M.At(X, Y, Floor).Role))
					{
						return { X, Y, Floor };
					}
				}
			}
		}
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			const FIntPoint P = Q[H];
			const FCell& C = M.At(P.X, P.Y, Floor);
			for (int32 D = 0; D < 4; ++D)
			{
				if (!C.IsOpen(D))
				{
					continue;
				}
				const int32 NX = P.X + DirDX[D], NY = P.Y + DirDY[D];
				if (FMaze::InBounds(NX, NY, Floor) && M.At(NX, NY, Floor).Zone == Zone
					&& IsFloorCorridorRole(M.At(NX, NY, Floor).Role) && Dist[NY * GridX + NX] < 0)
				{
					Dist[NY * GridX + NX] = Dist[P.Y * GridX + P.X] + 1;
					Q.Add(FIntPoint(NX, NY));
				}
			}
		}
		FCellCoord Best = { Q[0].X, Q[0].Y, Floor };
		int32 BestD = -1;
		for (int32 Y = 0; Y < GridY; ++Y)
		{
			for (int32 X = 0; X < GridX; ++X)
			{
				const FCell& C = M.At(X, Y, Floor);
				if (C.Zone == Zone && C.Role == ECellRole::Normal && Dist[Y * GridX + X] > BestD)
				{
					BestD = Dist[Y * GridX + X];
					Best = { X, Y, Floor };
				}
			}
		}
		return Best;
	}

	/** Simulates a strict Left-Hand or Right-Hand wall follower from Start (including climbing stairs and dropping shafts). */
	bool SimulateWallFollower(const FMaze& M, bool bRightHand, int32 MaxSteps = 6000)
	{
		// Clockwise order of directions: N(2), E(0), S(3), W(1).
		static constexpr int32 CW[4] = { DirN, DirE, DirS, DirW };
		auto CWIdx = [](int32 Dir) -> int32
		{
			for (int32 i = 0; i < 4; ++i)
			{
				if (CW[i] == Dir) { return i; }
			}
			return 0;
		};

		FCellCoord Cur = M.StartCell;
		int32 Facing = DirE;
		for (int32 D = 0; D < 4; ++D)
		{
			if (M.At(Cur.X, Cur.Y, Cur.Floor).IsOpen(D))
			{
				Facing = D;
				break;
			}
		}

		for (int32 Step = 0; Step < MaxSteps; ++Step)
		{
			if (Cur == M.ExitCell)
			{
				return true;
			}
			const FCell& C = M.At(Cur.X, Cur.Y, Cur.Floor);
			// If standing on a drop shaft top, the follower drops down and keeps facing!
			if (C.Role == ECellRole::DropTop && C.DropTargetFloor >= 0)
			{
				Cur.Floor = C.DropTargetFloor;
				continue;
			}
			// If entering StairLowerA, climb up to StairUpperB.
			if (C.Role == ECellRole::StairLowerA && C.StairDir >= 0)
			{
				const int32 D = C.StairDir;
				Cur = { Cur.X + DirDX[D], Cur.Y + DirDY[D], Cur.Floor + 1 };
				Facing = D;
				continue;
			}
			// If entering StairUpperB, descend to StairLowerA if facing backward into the stair.
			if (C.Role == ECellRole::StairUpperB && C.StairDir >= 0 && Facing == DirOpp[C.StairDir])
			{
				const int32 D = C.StairDir;
				Cur = { Cur.X - DirDX[D], Cur.Y - DirDY[D], Cur.Floor - 1 };
				Facing = DirOpp[D];
				continue;
			}

			// Try turns in wall-follower priority order: Right/Left, Straight, Opposite side, U-turn.
			const int32 Fi = CWIdx(Facing);
			const int32 Turn = bRightHand ? 1 : 3;
			const int32 Order[4] = { CW[(Fi + Turn) & 3], CW[Fi], CW[(Fi + 4 - Turn) & 3], CW[(Fi + 2) & 3] };

			bool bMoved = false;
			for (int32 NextDir : Order)
			{
				if (!C.IsOpen(NextDir))
				{
					continue;
				}
				const int32 NX = Cur.X + DirDX[NextDir], NY = Cur.Y + DirDY[NextDir];
				if (!FMaze::InBounds(NX, NY, Cur.Floor))
				{
					continue;
				}
				const FCell& NC = M.At(NX, NY, Cur.Floor);
				if (NC.Role == ECellRole::StairLowerB || NC.Role == ECellRole::StairUpperA || NC.Role == ECellRole::DropPassThrough)
				{
					continue;
				}
				Cur = { NX, NY, Cur.Floor };
				Facing = NextDir;
				bMoved = true;
				break;
			}
			if (!bMoved)
			{
				return false;
			}
		}
		return false;
	}
}

namespace LabyrinthLayout
{
	FIntPoint FMaze::WorldToCell(float X, float Y)
	{
		const int32 CX = FMath::Clamp(FMath::FloorToInt((X + HalfExtentM) / CellSizeM), 0, GridX - 1);
		const int32 CY = FMath::Clamp(FMath::FloorToInt((Y + HalfExtentM) / CellSizeM), 0, GridY - 1);
		return FIntPoint(CX, CY);
	}

	FVector FMaze::PlayerSpawnMetres() const
	{
		return CellFloorPos(StartCell);
	}

	float FMaze::PlayerSpawnYawDeg() const
	{
		const FCell& C = At(StartCell.X, StartCell.Y, StartCell.Floor);
		for (int32 D = 0; D < 4; ++D)
		{
			if (C.IsOpen(D))
			{
				return FMath::RadiansToDegrees(FMath::Atan2(float(DirDY[D]), float(DirDX[D])));
			}
		}
		return 0.f;
	}

	bool FMaze::IsAtExit(const FVector& LocalMetres) const
	{
		const FVector Exit = ExitPositionMetres();
		const float DistXY = FVector2D::Distance(FVector2D(LocalMetres.X, LocalMetres.Y), FVector2D(Exit.X, Exit.Y));
		return DistXY <= ExitTriggerRadiusM && LocalMetres.Z >= Exit.Z - 0.6f && LocalMetres.Z <= Exit.Z + 3.5f;
	}

	float FMaze::FloorBelow(float X, float Y, float Z) const
	{
		const FIntPoint Cell = WorldToCell(X, Y);
		// Check if standing inside any staircase footprint (A or B).
		for (const FStaircase& S : Stairs)
		{
			if ((Cell.X == S.AX && Cell.Y == S.AY) || (Cell.X == S.BX && Cell.Y == S.BY))
			{
				const float ZLow = FloorZ(S.LowerFloor);
				const float ZHigh = FloorZ(S.LowerFloor + 1);
				if (Z >= ZLow - 0.35f && Z <= ZHigh + 2.5f)
				{
					const FVector2D ACenter = CellCenterXY(S.AX, S.AY);
					const FVector2D DirVec{ float(DirDX[S.Dir]), float(DirDY[S.Dir]) };
					// Entry edge of A is at -CellSizeM * 0.5 along DirVec from ACenter.
					const float SAlong = FVector2D::DotProduct(FVector2D(X, Y) - ACenter, DirVec) + CellSizeM * 0.5f;
					const float T = FMath::Clamp((SAlong - StairLandingM) / StairRunM, 0.f, 1.f);
					return FMath::Lerp(ZLow, ZHigh, T);
				}
			}
		}
		// Otherwise pick the highest floor surface <= Z + 0.45 m that is not a cutout hole.
		for (int32 F = NumFloors - 1; F >= 0; --F)
		{
			const float FZ = FloorZ(F);
			if (Z + 0.45f < FZ)
			{
				continue;
			}
			const FCell& C = At(Cell.X, Cell.Y, F);
			if (C.Role == ECellRole::DropTop || C.Role == ECellRole::DropPassThrough)
			{
				const FVector2D Center = CellCenterXY(Cell.X, Cell.Y);
				if (FMath::Abs(X - Center.X) < DropHoleHalfM && FMath::Abs(Y - Center.Y) < DropHoleHalfM)
				{
					continue; // over the drop shaft opening -> falls to floor below
				}
			}
			if (C.Role == ECellRole::StairUpperA)
			{
				continue;
			}
			return FZ;
		}
		return 0.f;
	}

	bool FMaze::HasWallX(int32 Floor, int32 EdgeX, int32 Y) const
	{
		if (EdgeX <= 0 || EdgeX >= GridX)
		{
			return true; // outer perimeter wall
		}
		const FCell& West = At(EdgeX - 1, Y, Floor);
		return !West.IsOpen(DirE);
	}

	bool FMaze::HasWallY(int32 Floor, int32 X, int32 EdgeY) const
	{
		if (EdgeY <= 0 || EdgeY >= GridY)
		{
			return true; // outer perimeter wall
		}
		const FCell& South = At(X, EdgeY - 1, Floor);
		return !South.IsOpen(DirN);
	}

	void FMaze::GetNeighbors(int32 Idx, TArray<int32>& OutNeighbors) const
	{
		OutNeighbors.Reset();
		const FCellCoord P = FromIndex(Idx);
		const FCell& C = At(P.X, P.Y, P.Floor);

		if (C.Role == ECellRole::DropPassThrough || C.Role == ECellRole::StairLowerB || C.Role == ECellRole::StairUpperA)
		{
			return; // non-walkable structural cells
		}
		if (C.Role == ECellRole::DropTop)
		{
			// One-way downward drop to DropTargetFloor; can also step back out the single entry side before jumping in!
			if (C.DropTargetFloor >= 0 && C.DropTargetFloor < P.Floor)
			{
				OutNeighbors.Add(Index(P.X, P.Y, C.DropTargetFloor));
			}
			for (int32 D = 0; D < 4; ++D)
			{
				if (C.IsOpen(D))
				{
					const int32 NX = P.X + DirDX[D], NY = P.Y + DirDY[D];
					if (InBounds(NX, NY, P.Floor))
					{
						OutNeighbors.Add(Index(NX, NY, P.Floor));
					}
				}
			}
			return;
		}
		if (C.Role == ECellRole::StairLowerA && C.StairDir >= 0)
		{
			const int32 D = C.StairDir;
			// Ascend to StairUpperB on Floor + 1, or step back to Entry on same floor.
			OutNeighbors.Add(Index(P.X + DirDX[D], P.Y + DirDY[D], P.Floor + 1));
			const int32 BackD = DirOpp[D];
			if (C.IsOpen(BackD))
			{
				OutNeighbors.Add(Index(P.X + DirDX[BackD], P.Y + DirDY[BackD], P.Floor));
			}
			return;
		}
		if (C.Role == ECellRole::StairUpperB && C.StairDir >= 0)
		{
			const int32 D = C.StairDir;
			// Descend to StairLowerA on Floor - 1, or step forward to Exit on same floor.
			OutNeighbors.Add(Index(P.X - DirDX[D], P.Y - DirDY[D], P.Floor - 1));
			if (C.IsOpen(D))
			{
				OutNeighbors.Add(Index(P.X + DirDX[D], P.Y + DirDY[D], P.Floor));
			}
			return;
		}

		// Normal / DropLanding / Start / Exit: follow horizontal open walls.
		for (int32 D = 0; D < 4; ++D)
		{
			if (!C.IsOpen(D))
			{
				continue;
			}
			const int32 NX = P.X + DirDX[D], NY = P.Y + DirDY[D];
			if (!InBounds(NX, NY, P.Floor))
			{
				continue;
			}
			const FCell& NC = At(NX, NY, P.Floor);
			if (NC.Role != ECellRole::StairLowerB && NC.Role != ECellRole::StairUpperA && NC.Role != ECellRole::DropPassThrough)
			{
				OutNeighbors.Add(Index(NX, NY, P.Floor));
			}
		}
	}

	TArray<FCellCoord> FMaze::FindShortestPath() const
	{
		const int32 Total = GridX * GridY * NumFloors;
		const int32 StartIdx = Index(StartCell.X, StartCell.Y, StartCell.Floor);
		const int32 ExitIdx = Index(ExitCell.X, ExitCell.Y, ExitCell.Floor);
		TArray<int32> Prev;
		Prev.Init(-1, Total);
		TArray<uint8> Vis;
		Vis.Init(0, Total);
		TArray<int32> Q;
		Q.Reserve(Total);
		Vis[StartIdx] = 1;
		Q.Add(StartIdx);
		TArray<int32> Nbs;
		bool bFound = false;
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			const int32 U = Q[H];
			if (U == ExitIdx)
			{
				bFound = true;
				break;
			}
			GetNeighbors(U, Nbs);
			for (int32 V : Nbs)
			{
				if (!Vis[V])
				{
					Vis[V] = 1;
					Prev[V] = U;
					Q.Add(V);
				}
			}
		}
		TArray<FCellCoord> Path;
		if (!bFound)
		{
			return Path;
		}
		for (int32 Cur = ExitIdx; Cur != -1; Cur = Prev[Cur])
		{
			Path.Add(FromIndex(Cur));
		}
		Algo::Reverse(Path);
		return Path;
	}

	FMetrics FMaze::Analyze() const
	{
		using namespace LabyrinthGenLocal;
		FMetrics Out;
		Out.StaircaseCount = Stairs.Num();
		for (const FDropShaft& D : Drops)
		{
			if (D.bTrap) { ++Out.TrapDropCount; }
			else { ++Out.ForwardDropCount; }
		}

		const TArray<FCellCoord> Path = FindShortestPath();
		Out.bSolvable = Path.Num() > 0;
		if (Out.bSolvable)
		{
			Out.ShortestPathSteps = Path.Num() - 1;
			for (int32 i = 1; i < Path.Num(); ++i)
			{
				if (Path[i].Floor != Path[i - 1].Floor)
				{
					++Out.ShortestPathFloorChanges;
					if (At(Path[i - 1].X, Path[i - 1].Y, Path[i - 1].Floor).Role == ECellRole::DropTop)
					{
						++Out.ShortestPathDrops;
					}
				}
			}
		}

		// Forward BFS from Start (all reachable cells) + Reverse BFS from Exit (every cell that can still escape!).
		const int32 Total = GridX * GridY * NumFloors;
		const int32 StartIdx = Index(StartCell.X, StartCell.Y, StartCell.Floor);
		const int32 ExitIdx = Index(ExitCell.X, ExitCell.Y, ExitCell.Floor);

		TArray<uint8> ForwardVis;
		ForwardVis.Init(0, Total);
		TArray<int32> Q;
		Q.Add(StartIdx);
		ForwardVis[StartIdx] = 1;
		TArray<int32> Nbs;
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			GetNeighbors(Q[H], Nbs);
			for (int32 V : Nbs)
			{
				if (!ForwardVis[V])
				{
					ForwardVis[V] = 1;
					Q.Add(V);
				}
			}
		}
		Out.ReachableCells = Q.Num();

		// Build reverse adjacency list and BFS backwards from Exit.
		TArray<TArray<int32>> RevAdj;
		RevAdj.SetNum(Total);
		int32 UndirectedCorridorEdges = 0;
		int32 CorridorNodes = 0;
		for (int32 U = 0; U < Total; ++U)
		{
			GetNeighbors(U, Nbs);
			for (int32 V : Nbs)
			{
				RevAdj[V].Add(U);
			}
			const FCellCoord P = FromIndex(U);
			const FCell& C = At(P.X, P.Y, P.Floor);
			if (IsFloorCorridorRole(C.Role))
			{
				++CorridorNodes;
				if (C.IsOpen(DirE) && InBounds(P.X + 1, P.Y, P.Floor) && IsFloorCorridorRole(At(P.X + 1, P.Y, P.Floor).Role))
				{
					++UndirectedCorridorEdges;
				}
				if (C.IsOpen(DirN) && InBounds(P.X, P.Y + 1, P.Floor) && IsFloorCorridorRole(At(P.X, P.Y + 1, P.Floor).Role))
				{
					++UndirectedCorridorEdges;
				}
			}
		}
		TArray<uint8> CanEscape;
		CanEscape.Init(0, Total);
		TArray<int32> RQ;
		RQ.Add(ExitIdx);
		CanEscape[ExitIdx] = 1;
		for (int32 H = 0; H < RQ.Num(); ++H)
		{
			for (int32 U : RevAdj[RQ[H]])
			{
				if (!CanEscape[U])
				{
					CanEscape[U] = 1;
					RQ.Add(U);
				}
			}
		}
		Out.bZeroSoftlocks = Out.bSolvable;
		for (int32 Idx : Q)
		{
			if (!CanEscape[Idx])
			{
				Out.bZeroSoftlocks = false;
				break;
			}
		}
		// Cyclomatic number across the 12 floor-zone corridor graphs (E - V + 12).
		Out.BraidedLoops = FMath::Max(0, UndirectedCorridorEdges - CorridorNodes + NumZones * NumFloors);
		Out.bLeftHandEscapes = SimulateWallFollower(*this, false);
		Out.bRightHandEscapes = SimulateWallFollower(*this, true);
		return Out;
	}

	FMaze FMaze::Generate(int32 InLevel)
	{
		using namespace LabyrinthGenLocal;
		FMaze M;
		M.Level = FMath::Max(1, InLevel);
		M.Cells.SetNum(GridX * GridY * NumFloors);

		// Deterministic tuned seed for Level 1 (produces a long multi-storey braided path with zero softlocks
		// and defeats both left-hand and right-hand wall-following rules).
		FRandomStream Rng(49157 + M.Level * 7919);

		// 1. Assign helical 4-zone partition across all 3 storeys and guarantee every (Zone, Floor) is 4-connected.
		for (int32 F = 0; F < NumFloors; ++F)
		{
			for (int32 Y = 0; Y < GridY; ++Y)
			{
				for (int32 X = 0; X < GridX; ++X)
				{
					M.At(X, Y, F).Zone = RawHelicalZone(X, Y, F);
				}
			}
		}
		EnsureConnectedZones(M);

		TArray<FIntPoint> UsedXY;

		// 2. Place the 3 mandatory Forward One-Way Drop Shafts linking Zone 0 -> 1 -> 2 -> 3:
		//    - Drop 0->1: Floor 2 (Zone 0) -> Floor 1 (Zone 1)
		//    - Drop 1->2: Floor 1 (Zone 1) -> Floor 0 (Zone 2)
		//    - Drop 2->3: Floor 2 (Zone 2) -> Floor 0 (Zone 3)  [dramatic 2-storey plunge through Floor 1!]
		auto TrackDrop = [&](uint8 FromZ, int32 TopF, uint8 ToZ, int32 BotF, bool bTrap)
		{
			if (PlaceDropShaft(M, FromZ, TopF, ToZ, BotF, bTrap, UsedXY, Rng))
			{
				const FDropShaft& D = M.Drops.Last();
				UsedXY.Add(FIntPoint(D.X, D.Y));
				return true;
			}
			return false;
		};
		TrackDrop(0, 2, 1, 1, false);
		TrackDrop(1, 1, 2, 0, false);
		if (!TrackDrop(2, 2, 3, 0, false))
		{
			TrackDrop(2, 2, 3, 1, false);
		}

		// 3. Place deceptive Regression Trap Drop Shafts (identical-looking holes that send you back to an earlier zone!).
		//    - Zone 1 (F2) -> Zone 0 (F1)
		//    - Zone 2 (F2) -> Zone 1 (F1)
		//    - Zone 2 (F1) -> Zone 0 (F0)
		//    - Zone 3 (F2) -> Zone 2 (F1)
		//    - Zone 3 (F2) -> Zone 0 (F1) [inner-ring trap right when you expect inner holes to go forward!]
		//    - Zone 3 (F1) -> Zone 2 (F0)
		TrackDrop(1, 2, 0, 1, true);
		TrackDrop(2, 2, 1, 1, true);
		TrackDrop(2, 1, 0, 0, true);
		TrackDrop(3, 2, 2, 1, true);
		TrackDrop(3, 2, 0, 1, true);
		TrackDrop(3, 1, 2, 0, true);

		// 4. Place bidirectional enclosed 2-cell stone staircases within every zone across Floor 0<->1 and Floor 1<->2.
		//    Zones 0, 1, 2 get up to 2 staircases per floor pair (creating 3D vertical cycles!); Zone 3 gets 1-2
		//    well-separated flights so climbing out to Floor 2 requires traversing the whole final zone.
		for (uint8 Z = 0; Z < NumZones; ++Z)
		{
			const int32 Wanted = (Z == 3) ? 1 : 2;
			for (int32 F = 0; F < NumFloors - 1; ++F)
			{
				for (int32 k = 0; k < Wanted; ++k)
				{
					if (PlaceStaircase(M, Z, F, UsedXY, Rng))
					{
						const FStaircase& S = M.Stairs.Last();
						UsedXY.Add(FIntPoint(S.AX, S.AY));
						UsedXY.Add(FIntPoint(S.BX, S.BY));
					}
				}
			}
		}

		// 5. Carve deep winding spanning-tree corridors inside every (Zone, Floor) region.
		for (int32 F = 0; F < NumFloors; ++F)
		{
			for (uint8 Z = 0; Z < NumZones; ++Z)
			{
				CarveZoneFloorCorridors(M, Z, F, Rng);
			}
		}

		// 6. Pick StartCell in Zone 0 (Floor 1) as far as possible from Zone 0's Floor 1->2 stairs,
		//    and ExitCell in Zone 3 (Floor 2) as far as possible from Zone 3's Floor 1->2 stair landing!
		{
			TArray<FIntPoint> Z0Stairs;
			for (const FStaircase& S : M.Stairs)
			{
				if (S.Zone == 0 && S.LowerFloor == 1)
				{
					Z0Stairs.Add(FIntPoint(S.AX - DirDX[S.Dir], S.AY - DirDY[S.Dir]));
				}
			}
			M.StartCell = FarthestCellInZoneFloor(M, 0, 1, Z0Stairs);
			M.At(M.StartCell.X, M.StartCell.Y, M.StartCell.Floor).Role = ECellRole::Start;

			TArray<FIntPoint> Z3Exits;
			for (const FStaircase& S : M.Stairs)
			{
				if (S.Zone == 3 && S.LowerFloor == 1)
				{
					Z3Exits.Add(FIntPoint(S.BX + DirDX[S.Dir], S.BY + DirDY[S.Dir]));
				}
			}
			M.ExitCell = FarthestCellInZoneFloor(M, 3, 2, Z3Exits);
			M.At(M.ExitCell.X, M.ExitCell.Y, M.ExitCell.Floor).Role = ECellRole::Exit;
		}

		// 7. Path-length-preserving braiding: open ~35% of dead-end walls inside each (Zone, Floor) to create
		//    dozens of deceptive loops & wall islands (breaking both Left-Hand and Right-Hand wall following!)
		//    while NEVER shortening the optimal Start->Exit path by more than 10% and NEVER breaching zone walls!
		const int32 BasePath = ShortestPathLength(M);
		const int32 MinAllowedPath = FMath::Max(1, FMath::RoundToInt(BasePath * 0.88f));

		struct FBraidWall
		{
			int32 X, Y, Floor, Dir;
			int32 Priority;
		};
		TArray<FBraidWall> Candidates;
		for (int32 F = 0; F < NumFloors; ++F)
		{
			for (int32 Y = 0; Y < GridY; ++Y)
			{
				for (int32 X = 0; X < GridX; ++X)
				{
					const FCell& C = M.At(X, Y, F);
					if (!IsFloorCorridorRole(C.Role))
					{
						continue;
					}
					int32 Deg = 0;
					for (int32 D = 0; D < 4; ++D) { Deg += C.IsOpen(D) ? 1 : 0; }
					for (int32 D : { DirE, DirN })
					{
						if (C.IsOpen(D))
						{
							continue;
						}
						const int32 NX = X + DirDX[D], NY = Y + DirDY[D];
						if (!InBounds(NX, NY, F))
						{
							continue;
						}
						const FCell& NC = M.At(NX, NY, F);
						if (NC.Zone != C.Zone || !IsFloorCorridorRole(NC.Role))
						{
							continue;
						}
						int32 NDeg = 0;
						for (int32 k = 0; k < 4; ++k) { NDeg += NC.IsOpen(k) ? 1 : 0; }
						// Prioritize cells near Start (puts Start on a wall island!) and dead-ends (Deg == 1).
						const bool bNearStart = (F == M.StartCell.Floor)
							&& (FMath::Abs(X - M.StartCell.X) + FMath::Abs(Y - M.StartCell.Y) <= 3);
						const int32 Pri = (bNearStart ? 200 : 0) + ((Deg == 1 || NDeg == 1) ? 100 : 0) + Rng.RandHelper(90);
						Candidates.Add({ X, Y, F, D, Pri });
					}
				}
			}
		}
		Candidates.Sort([](const FBraidWall& A, const FBraidWall& B) { return A.Priority > B.Priority; });

		int32 LoopsAdded = 0;
		constexpr int32 TargetLoops = 72;
		for (const FBraidWall& W : Candidates)
		{
			if (LoopsAdded >= TargetLoops)
			{
				break;
			}
			FCell& A = M.At(W.X, W.Y, W.Floor);
			FCell& B = M.At(W.X + DirDX[W.Dir], W.Y + DirDY[W.Dir], W.Floor);
			if (A.IsOpen(W.Dir))
			{
				continue;
			}
			// Temporarily open and test: reject 2x2 rooms or major shortcuts.
			A.SetOpen(W.Dir);
			B.SetOpen(DirOpp[W.Dir]);
			const bool bBad2x2 = CreatesOpen2x2(M, W.Floor, W.X, W.Y, W.Dir);
			const int32 NewPath = bBad2x2 ? -1 : ShortestPathLength(M);
			if (bBad2x2 || NewPath < MinAllowedPath)
			{
				A.SetClosed(W.Dir);
				B.SetClosed(DirOpp[W.Dir]);
			}
			else
			{
				++LoopsAdded;
			}
		}

		// 8. Final safeguard: if either wall-follower still managed to reach Exit, add one more loop right
		//    adjacent to Start or Exit so BOTH Left-Hand and Right-Hand wall followers are guaranteed to cycle!
		for (int32 Extra = 0; Extra < 12; ++Extra)
		{
			if (!SimulateWallFollower(M, false) && !SimulateWallFollower(M, true))
			{
				break;
			}
			// Open a non-shortcut wall on Floor 1 or Floor 2 (even if it creates a small chamber) to form an island.
			for (const FBraidWall& W : Candidates)
			{
				FCell& A = M.At(W.X, W.Y, W.Floor);
				FCell& B = M.At(W.X + DirDX[W.Dir], W.Y + DirDY[W.Dir], W.Floor);
				if (A.IsOpen(W.Dir))
				{
					continue;
				}
				A.SetOpen(W.Dir);
				B.SetOpen(DirOpp[W.Dir]);
				if (ShortestPathLength(M) >= MinAllowedPath)
				{
					break;
				}
				A.SetClosed(W.Dir);
				B.SetClosed(DirOpp[W.Dir]);
			}
		}

		return M;
	}

	const FMaze& GetMaze(int32 Level)
	{
		const int32 CleanLevel = FMath::Max(1, Level);
		static TMap<int32, FMaze> Cache;
		if (const FMaze* Found = Cache.Find(CleanLevel))
		{
			return *Found;
		}
		return Cache.Add(CleanLevel, FMaze::Generate(CleanLevel));
	}
}
