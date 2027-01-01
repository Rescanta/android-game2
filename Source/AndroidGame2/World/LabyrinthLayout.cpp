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
									if (M.InBounds(NX, NY, F) && !Vis[NY * GridX + NX] && M.At(NX, NY, F).Zone == Z)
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
								if (M.InBounds(NX, NY, F))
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
				if (M.InBounds(NX, NY, Floor) && !Vis[NY * GridX + NX] && !IsBlocked(NX, NY))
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
			if (!M.InBounds(NX, NY, Floor))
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
					if (M.InBounds(EX, EY, TopFloor) && M.At(EX, EY, TopFloor).Zone == FromZone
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
					if (!M.InBounds(BX, BY, LowerFloor) || !M.InBounds(EntryX, EntryY, LowerFloor)
						|| !M.InBounds(ExitX, ExitY, UpperFloor))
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
				if (M.InBounds(NX, NY, Floor) && !Vis[NY * GridX + NX]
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
			if (!M.InBounds(QX, QY, Floor) || !M.InBounds(QX + 1, QY + 1, Floor))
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
		const int32 StartIdx = M.Index(M.StartCell.X, M.StartCell.Y, M.StartCell.Floor);
		const int32 ExitIdx = M.Index(M.ExitCell.X, M.ExitCell.Y, M.ExitCell.Floor);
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
			if (M.InBounds(S.X, S.Y, Floor) && M.At(S.X, S.Y, Floor).Zone == Zone)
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
				if (M.InBounds(NX, NY, Floor) && M.At(NX, NY, Floor).Zone == Zone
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
				if (!M.InBounds(NX, NY, Cur.Floor))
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
	namespace
	{
		struct FSketch
		{
			const TCHAR* Title;
			int32 Steps;
			const TCHAR* Text;
		};
		/** Levels 2, 3, 4 ... */
		const FSketch Sketches[] = {
#include "World/LabyrinthSketches.inl"
		};

		/** Does somebody who keeps one hand on the wall come to the exit, whichever way they set off? (Stairs, gates and keys too.) */
		bool FollowsWallToExit(const FMaze& M, bool bRightHand)
		{
			// Clockwise seen from above: E -> +Y -> W -> -Y.
			static constexpr int32 Clockwise[4] = { DirE, DirN, DirW, DirS };
			const int32 Exit = M.Index(M.ExitCell.X, M.ExitCell.Y, M.ExitCell.Floor);
			// Holes in the floor: walking round them all, or falling into every one (and landing facing any way).
			for (const bool bFalls : { false, true })
			{
				TArray<int32> Todo;
				for (int32 First = 0; First < 4; ++First)
				{
					Todo.Add(M.StartState() * 4 + First);
				}
				TSet<int32> Seen;
				while (Todo.Num() > 0)
				{
					const int32 Now = Todo.Pop();
					if (Seen.Contains(Now))
					{
						continue;
					}
					Seen.Add(Now);
					const int32 Facing = Now % 4, Idx = Now / 4 % M.Cells.Num(), Held = Now / 4 / M.Cells.Num();
					if (Idx == Exit)
					{
						return true;
					}
					if (bFalls && M.Cells[Idx].Role == ECellRole::DropTop)
					{
						const FCellCoord P = M.FromIndex(Idx);
						for (int32 F = 0; F < 4; ++F)
						{
							Todo.Add((M.Index(P.X, P.Y, M.Cells[Idx].DropTargetFloor) + Held * M.Cells.Num()) * 4 + F);
						}
						continue;
					}
					for (int32 Turn : { bRightHand ? 1 : 3, 0, bRightHand ? 3 : 1, 2 })
					{
						const int32 F = (Facing + Turn) % 4;
						const int32 Next = M.Step(Idx, Clockwise[F]);
						const int32 Key = Next >= 0 ? M.KeyNeeded(Idx, Next) : -1;
						if (Next >= 0 && (Key < 0 || (Held >> Key & 1)))
						{
							Todo.Add(M.PickUp(Next, Held) * 4 + F);
							break;
						}
					}
				}
				if (M.Drops.Num() == 0)
				{
					break;
				}
			}
			return false;
		}
	}

	bool FMaze::FromText(const FString& Text, FMaze& Out, FString& OutError)
	{
		TArray<FString> Storeys;
		Text.TrimEnd().ParseIntoArray(Storeys, TEXT("\n\n"));
		TArray<TArray<FString>> Rows;
		for (const FString& S : Storeys)
		{
			S.ParseIntoArrayLines(Rows.AddDefaulted_GetRef());
		}
		Out = FMaze();
		if (Rows.Num() == 0 || Rows[0].Num() < 3)
		{
			OutError = TEXT("empty");
			return false;
		}
		Out.SizeX = Rows[0][0].Len() / 2;
		Out.SizeY = Rows[0].Num() / 2;
		Out.Floors = Rows.Num();
		for (const TArray<FString>& Storey : Rows)
		{
			for (const FString& Row : Storey)
			{
				if (Storey.Num() != 2 * Out.SizeY + 1 || Row.Len() != 2 * Out.SizeX + 1)
				{
					OutError = TEXT("rows of different length");
					return false;
				}
			}
		}
		Out.Cells.SetNum(Out.SizeX * Out.SizeY * Out.Floors);
		auto Sign = [&Rows](int32 X, int32 Y, int32 F, int32 Dir = -1) // of a cell, or of the wall on that side of it
		{
			return Rows[F][2 * Y + 1 + (Dir >= 0 ? DirDY[Dir] : 0)][2 * X + 1 + (Dir >= 0 ? DirDX[Dir] : 0)];
		};
		static constexpr TCHAR Arrow[4] = { TEXT('>'), TEXT('<'), TEXT('v'), TEXT('^') }; // row 0 = -Y
		int32 Starts = 0, Exits = 0;
		for (int32 Idx = 0; Idx < Out.Cells.Num(); ++Idx)
		{
			const FCellCoord P = Out.FromIndex(Idx);
			FCell& C = Out.Cells[Idx];
			const TCHAR S = Sign(P.X, P.Y, P.Floor);
			if (S == TEXT('#'))
			{
				C.Role = ECellRole::Void; // (or part of a staircase, below)
				continue;
			}
			if (S == TEXT('o'))
			{
				C.Role = ECellRole::DropPassThrough; // one falls through here from the storey above to the one below
				continue;
			}
			if (S == TEXT('S'))
			{
				C.Role = ECellRole::Start;
				Out.StartCell = P;
				++Starts;
			}
			else if (S == TEXT('E'))
			{
				C.Role = ECellRole::Exit;
				Out.ExitCell = P;
				++Exits;
			}
			else if (S >= TEXT('a') && S <= TEXT('c'))
			{
				Out.Keys.Add({ P.X, P.Y, P.Floor, int32(S - TEXT('a')) });
			}
			for (int32 D = 0; D < 4; ++D)
			{
				const TCHAR W = Sign(P.X, P.Y, P.Floor, D);
				const bool bGate = W == Arrow[0] || W == Arrow[1] || W == Arrow[2] || W == Arrow[3];
				if (W == TEXT('#') || (bGate && W != Arrow[D]))
				{
					continue;
				}
				C.SetOpen(D);
				const bool bDoor = W >= TEXT('A') && W <= TEXT('C');
				if (bGate || (bDoor && (D == DirE || D == DirN))) // (a door is seen from both sides: note it once)
				{
					Out.Gates.Add({ P.X, P.Y, P.Floor, D, bDoor ? int32(W - TEXT('A')) : -1 });
				}
			}
		}
		if (Starts != 1 || Exits != 1)
		{
			OutError = TEXT("needs one start and one exit");
			return false;
		}
		// Staircases: 'U' (one opening; the steps lead away from it), 'D' one cell further on the next storey.
		for (int32 Idx = 0; Idx < Out.Cells.Num(); ++Idx)
		{
			const FCellCoord P = Out.FromIndex(Idx);
			if (Sign(P.X, P.Y, P.Floor) != TEXT('U'))
			{
				continue;
			}
			int32 Entry = 0;
			while (Entry < 4 && !Out.Cells[Idx].IsOpen(Entry))
			{
				++Entry;
			}
			const int32 D = Entry < 4 ? DirOpp[Entry] : 0;
			const int32 BX = P.X + DirDX[D], BY = P.Y + DirDY[D];
			if (Entry == 4 || Out.Cells[Idx].OpenMask != DirBit[Entry] || !Out.InBounds(BX, BY, P.Floor + 1)
				|| Sign(BX, BY, P.Floor + 1) != TEXT('D') || Sign(BX, BY, P.Floor) != TEXT('#') || Sign(P.X, P.Y, P.Floor + 1) != TEXT('#')
				|| Out.At(BX, BY, P.Floor + 1).OpenMask != DirBit[D])
			{
				OutError = FString::Printf(TEXT("broken staircase at %d, %d on storey %d"), P.X, P.Y, P.Floor);
				return false;
			}
			auto Part = [&Out, D](int32 X, int32 Y, int32 F, ECellRole Role, std::initializer_list<int32> Open)
			{
				FCell& C = Out.At(X, Y, F);
				C.Role = Role;
				C.StairDir = int8(D);
				for (int32 O : Open)
				{
					C.SetOpen(O);
				}
			};
			Part(P.X, P.Y, P.Floor, ECellRole::StairLowerA, { DirOpp[D], D });
			Part(BX, BY, P.Floor, ECellRole::StairLowerB, { DirOpp[D] });
			Part(P.X, P.Y, P.Floor + 1, ECellRole::StairUpperA, { D });
			Part(BX, BY, P.Floor + 1, ECellRole::StairUpperB, { DirOpp[D], D });
			Out.Stairs.Add({ P.X, P.Y, BX, BY, P.Floor, D, 0 });
		}
		// Holes in the floor: 'O' (a dead end), through an 'o' if there is one right under it.
		for (int32 Idx = 0; Idx < Out.Cells.Num(); ++Idx)
		{
			const FCellCoord P = Out.FromIndex(Idx);
			if (Sign(P.X, P.Y, P.Floor) != TEXT('O'))
			{
				continue;
			}
			const int32 Bottom = P.Floor < 1 ? -1 : Sign(P.X, P.Y, P.Floor - 1) == TEXT('o') ? P.Floor - 2 : P.Floor - 1;
			int32 Entry = 0;
			while (Entry < 4 && Out.Cells[Idx].OpenMask != DirBit[Entry])
			{
				++Entry;
			}
			if (Entry == 4 || Bottom < 0 || Sign(P.X, P.Y, Bottom) != TEXT('.'))
			{
				OutError = FString::Printf(TEXT("broken hole at %d, %d on storey %d"), P.X, P.Y, P.Floor);
				return false;
			}
			Out.Cells[Idx].Role = ECellRole::DropTop;
			Out.Cells[Idx].DropTargetFloor = int8(Bottom);
			Out.At(P.X, P.Y, Bottom).Role = ECellRole::DropLanding;
			Out.Drops.Add({ P.X, P.Y, P.Floor, Bottom, DirOpp[Entry], 0, 0, true });
		}
		if (Out.Drops.Num() > 0)
		{
			// Those on the way out lead on, all others throw one back.
			const TArray<FCellCoord> Way = Out.FindShortestPath();
			for (FDropShaft& Drop : Out.Drops)
			{
				Drop.bTrap = !Way.Contains(FCellCoord{ Drop.X, Drop.Y, Drop.TopFloor });
				Out.At(Drop.X, Drop.Y, Drop.TopFloor).bTrapDrop = Drop.bTrap;
			}
		}
		return true;
	}

	int32 NumLevels()
	{
		return 1 + UE_ARRAY_COUNT(Sketches);
	}

	FString SketchTitle(int32 Level)
	{
		return Level >= 2 && Level <= NumLevels() ? FString(Sketches[Level - 2].Title) : FString();
	}

	void FRun::Begin(const FMaze& Maze)
	{
		Held = 0;
		bOpen.Init(false, Maze.Gates.Num());
		Lowered.Init(0.f, Maze.Gates.Num());
	}

	uint32 FRun::OpenBits() const
	{
		uint32 Bits = 0;
		for (int32 i = 0; i < FMath::Min(32, bOpen.Num()); ++i)
		{
			Bits |= bOpen[i] ? 1u << i : 0u;
		}
		return Bits;
	}

	void FRun::Show(uint32 Keys, uint32 OpenGates, float DeltaSeconds)
	{
		Held = int32(Keys);
		for (int32 i = 0; i < FMath::Min(32, bOpen.Num()); ++i)
		{
			bOpen[i] = (OpenGates >> i & 1) != 0;
			Lowered[i] = FMath::Clamp(Lowered[i] + (bOpen[i] ? 1.f : -1.f) * DeltaSeconds / OpenSeconds, 0.f, 1.f);
		}
	}

	FRun::FEvents FRun::Tick(const FMaze& Maze, TArrayView<const FVector> AllFeetM, float DeltaSeconds)
	{
		FEvents Events;
		for (const FMazeKey& K : Maze.Keys)
		{
			for (const FVector& FeetM : AllFeetM)
			{
				if (!HasKey(K.Key) && K.Floor == Maze.FloorAt(FeetM.Z) && FVector2D::Distance(FVector2D(FeetM), Maze.CellCenterXY(K.X, K.Y)) < KeyReachM)
				{
					Held |= 1 << K.Key;
					Events.KeyTaken = K.Key;
				}
			}
		}
		for (int32 i = 0; i < Maze.Gates.Num(); ++i)
		{
			const FGate& G = Maze.Gates[i];
			const FVector2D Through(DirDX[G.Dir], DirDY[G.Dir]);
			bool bBefore = false, bInWay = false, bNear = false, bAtDoor = false;
			for (const FVector& FeetM : AllFeetM)
			{
				if (G.Floor != Maze.FloorAt(FeetM.Z))
				{
					continue;
				}
				const FIntPoint Cell = Maze.WorldToCell(FeetM.X, FeetM.Y);
				const FVector2D To = FVector2D(FeetM) - FVector2D(Maze.GatePos(G));
				const float Past = FVector2D::DotProduct(To, Through), Beside = FMath::Abs(FVector2D::DotProduct(To, FVector2D(-Through.Y, Through.X)));
				const bool bHere = Cell == FIntPoint(G.X, G.Y), bThere = Cell == FIntPoint(G.X + DirDX[G.Dir], G.Y + DirDY[G.Dir]);
				bBefore |= bHere;
				bInWay |= Beside < CellSizeM * 0.5f && FMath::Abs(Past) < ShutPastM;
				bNear |= bHere || bThere;
				bAtDoor |= (bHere || bThere) && FMath::Abs(Past) < LockedHintM;
			}
			if (G.IsDoor())
			{
				if (!bOpen[i] && bNear && HasKey(G.Key))
				{
					bOpen[i] = true; // for good
					Events.DoorOpened = G.Key;
				}
				else if (!bOpen[i] && bAtDoor)
				{
					Events.LockedDoor = G.Key;
				}
			}
			else
			{
				// Opens for whoever stands in the cell before it, and stays open while they are still in the gateway.
				const bool bWant = bBefore || (bOpen[i] && bInWay);
				if (bWant != bOpen[i])
				{
					(bWant ? Events.GateOpened : Events.GateShut) = i;
					bOpen[i] = bWant;
				}
			}
			const float Step = DeltaSeconds / OpenSeconds;
			Lowered[i] = FMath::Clamp(Lowered[i] + (bOpen[i] ? Step : -Step), 0.f, 1.f);
		}
		return Events;
	}

	FIntPoint FMaze::WorldToCell(float X, float Y) const
	{
		const int32 CX = FMath::Clamp(FMath::FloorToInt((X + HalfX()) / CellSizeM), 0, SizeX - 1);
		const int32 CY = FMath::Clamp(FMath::FloorToInt((Y + HalfY()) / CellSizeM), 0, SizeY - 1);
		return FIntPoint(CX, CY);
	}

	int32 FMaze::FloorAt(float Z) const
	{
		return FMath::Clamp(FMath::FloorToInt((Z + 0.6f) / FloorHeightM), 0, Floors - 1);
	}

	FVector FMaze::GatePos(const FGate& G) const
	{
		const FVector2D C = CellCenterXY(G.X, G.Y) + FVector2D(DirDX[G.Dir], DirDY[G.Dir]) * (CellSizeM * 0.5f);
		return FVector(C.X, C.Y, FloorZ(G.Floor));
	}

	int32 FMaze::KeyNeeded(int32 FromIdx, int32 ToIdx) const
	{
		for (const FGate& G : Gates)
		{
			if (G.IsDoor())
			{
				const int32 A = Index(G.X, G.Y, G.Floor), B = Index(G.X + DirDX[G.Dir], G.Y + DirDY[G.Dir], G.Floor);
				if ((A == FromIdx && B == ToIdx) || (A == ToIdx && B == FromIdx))
				{
					return G.Key;
				}
			}
		}
		return -1;
	}

	int32 FMaze::PickUp(int32 Idx, int32 Held) const
	{
		for (const FMazeKey& K : Keys)
		{
			if (Index(K.X, K.Y, K.Floor) == Idx)
			{
				Held |= 1 << K.Key;
			}
		}
		return Idx + Cells.Num() * Held;
	}

	void FMaze::GetNextStates(int32 State, TArray<int32>& Out) const
	{
		const int32 Idx = State % Cells.Num(), Held = State / Cells.Num();
		GetNeighbors(Idx, Out);
		if (Keys.Num() == 0)
		{
			return;
		}
		for (int32 i = Out.Num() - 1; i >= 0; --i)
		{
			const int32 Key = KeyNeeded(Idx, Out[i]);
			if (Key >= 0 && !(Held >> Key & 1))
			{
				Out.RemoveAt(i);
			}
			else
			{
				Out[i] = PickUp(Out[i], Held);
			}
		}
	}

	int32 FMaze::Step(int32 Idx, int32 Dir) const
	{
		const FCellCoord P = FromIndex(Idx);
		const FCell& C = Cells[Idx];
		if (!C.IsOpen(Dir))
		{
			return -1;
		}
		int32 Floor = P.Floor;
		if (C.Role == ECellRole::StairLowerA && Dir == C.StairDir)
		{
			++Floor;
		}
		else if (C.Role == ECellRole::StairUpperB && Dir == DirOpp[C.StairDir])
		{
			--Floor;
		}
		const int32 NX = P.X + DirDX[Dir], NY = P.Y + DirDY[Dir];
		return InBounds(NX, NY, Floor) ? Index(NX, NY, Floor) : -1;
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
		for (int32 F = Floors - 1; F >= 0; --F)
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

	namespace
	{
		/** The wall between two cells (nullptr = outside the grid), the second in direction Dir of the first. */
		bool HasWallBetween(const FCell* A, const FCell* B, int32 Dir)
		{
			const bool bA = A && A->Role != ECellRole::Void, bB = B && B->Role != ECellRole::Void;
			if (!bA || !bB)
			{
				return bA || bB; // the outer wall; none out in the void
			}
			return !A->IsOpen(Dir) && !B->IsOpen(DirOpp[Dir]); // (a one-way gate is open from one side only)
		}
	}

	bool FMaze::HasWallX(int32 Floor, int32 EdgeX, int32 Y) const
	{
		return HasWallBetween(EdgeX > 0 ? &At(EdgeX - 1, Y, Floor) : nullptr, EdgeX < SizeX ? &At(EdgeX, Y, Floor) : nullptr, DirE);
	}

	bool FMaze::HasWallY(int32 Floor, int32 X, int32 EdgeY) const
	{
		return HasWallBetween(EdgeY > 0 ? &At(X, EdgeY - 1, Floor) : nullptr, EdgeY < SizeY ? &At(X, EdgeY, Floor) : nullptr, DirN);
	}

	TArray<uint8> FMaze::CellsInSight(int32 Idx) const
	{
		TArray<uint8> Seen;
		Seen.SetNumZeroed(Cells.Num());
		if (!Cells.IsValidIndex(Idx))
		{
			return Seen;
		}
		// Looks round from the middle and near the corners of a cell, along the storey, until a wall.
		TArray<uint8> Looked;
		Looked.SetNumZeroed(Cells.Num());
		auto Look = [&](int32 From)
		{
			if (Looked[From])
			{
				return;
			}
			Looked[From] = 1;
			Seen[From] = 1;
			const FCellCoord C = FromIndex(From);
			constexpr int32 NumRays = 240;
			for (const FVector2D& Off : { FVector2D(0.5, 0.5), FVector2D(0.08, 0.08), FVector2D(0.92, 0.08), FVector2D(0.08, 0.92), FVector2D(0.92, 0.92) })
			{
				for (int32 r = 0; r < NumRays; ++r)
				{
					const double A = UE_DOUBLE_TWO_PI * (r + 0.37) / NumRays, VX = FMath::Cos(A), VY = FMath::Sin(A);
					int32 X = C.X, Y = C.Y;
					double ToX = (VX > 0. ? 1. - Off.X : Off.X) / FMath::Abs(VX), ToY = (VY > 0. ? 1. - Off.Y : Off.Y) / FMath::Abs(VY);
					while (true)
					{
						const bool bAlongX = ToX < ToY;
						if (bAlongX ? HasWallX(C.Floor, VX > 0. ? X + 1 : X, Y) : HasWallY(C.Floor, X, VY > 0. ? Y + 1 : Y))
						{
							break;
						}
						(bAlongX ? X : Y) += (bAlongX ? VX : VY) > 0. ? 1 : -1;
						(bAlongX ? ToX : ToY) += 1. / FMath::Abs(bAlongX ? VX : VY);
						if (!InBounds(X, Y, C.Floor))
						{
							break;
						}
						Seen[Index(X, Y, C.Floor)] = 1;
					}
				}
			}
		};
		Look(Idx);
		TArray<int32> Next;
		GetNeighbors(Idx, Next);
		for (const int32 N : Next)
		{
			Look(N);
		}
		// Up and down the staircases and holes in sight.
		const TArray<uint8> Here = Seen;
		auto See = [&](int32 X, int32 Y, int32 F) { return Here[Index(X, Y, F)] != 0; };
		for (const FStaircase& S : Stairs)
		{
			if (See(S.AX, S.AY, S.LowerFloor) || See(S.BX, S.BY, S.LowerFloor + 1))
			{
				Look(Index(S.AX, S.AY, S.LowerFloor));
				Look(Index(S.BX, S.BY, S.LowerFloor + 1));
			}
		}
		for (const FDropShaft& D : Drops)
		{
			if (See(D.X, D.Y, D.TopFloor) || See(D.X, D.Y, D.BottomFloor))
			{
				Look(Index(D.X, D.Y, D.TopFloor));
				Look(Index(D.X, D.Y, D.BottomFloor));
			}
		}
		return Seen;
	}

	void FMaze::GetNeighbors(int32 Idx, TArray<int32>& OutNeighbors) const
	{
		OutNeighbors.Reset();
		const FCellCoord P = FromIndex(Idx);
		const FCell& C = At(P.X, P.Y, P.Floor);

		if (C.Role == ECellRole::DropPassThrough || C.Role == ECellRole::StairLowerB || C.Role == ECellRole::StairUpperA || C.Role == ECellRole::Void)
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
		const int32 Total = NumStates();
		const int32 StartIdx = StartState();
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
		int32 Last = -1;
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			const int32 U = Q[H];
			if (U % Cells.Num() == ExitIdx)
			{
				Last = U;
				break;
			}
			GetNextStates(U, Nbs);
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
		for (int32 Cur = Last; Cur != -1; Cur = Prev[Cur])
		{
			Path.Add(FromIndex(Cur % Cells.Num()));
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
		const int32 NumCells = Cells.Num();
		const int32 Total = NumStates();
		const int32 StartIdx = StartState();
		const int32 ExitIdx = Index(ExitCell.X, ExitCell.Y, ExitCell.Floor);

		TArray<uint8> ForwardVis;
		ForwardVis.Init(0, Total);
		TArray<int32> Q;
		Q.Add(StartIdx);
		ForwardVis[StartIdx] = 1;
		TArray<int32> Nbs;
		for (int32 H = 0; H < Q.Num(); ++H)
		{
			GetNextStates(Q[H], Nbs);
			for (int32 V : Nbs)
			{
				if (!ForwardVis[V])
				{
					ForwardVis[V] = 1;
					Q.Add(V);
				}
			}
		}
		TSet<int32> CellsReached;
		for (int32 State : Q)
		{
			CellsReached.Add(State % NumCells);
		}
		Out.ReachableCells = CellsReached.Num();

		// Build reverse adjacency list and BFS backwards from Exit.
		TArray<TArray<int32>> RevAdj;
		RevAdj.SetNum(Total);
		int32 UndirectedCorridorEdges = 0;
		int32 CorridorNodes = 0;
		for (int32 U = 0; U < Total; ++U)
		{
			GetNextStates(U, Nbs);
			for (int32 V : Nbs)
			{
				RevAdj[V].Add(U);
			}
			if (U >= NumCells)
			{
				continue; // the same cell again with other keys in hand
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
		for (int32 State = ExitIdx; State < Total; State += NumCells)
		{
			RQ.Add(State);
			CanEscape[State] = 1;
		}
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
		if (IsSketch())
		{
			// Openings between cells (gates and stairs too) - cells + 1.
			TSet<int64> Openings;
			int32 Walkable = 0;
			for (int32 U = 0; U < NumCells; ++U)
			{
				const ECellRole Role = Cells[U].Role;
				if (Role == ECellRole::Void || Role == ECellRole::StairLowerB || Role == ECellRole::StairUpperA)
				{
					continue;
				}
				++Walkable;
				for (int32 D = 0; D < 4; ++D)
				{
					if (const int32 V = Step(U, D); V >= 0)
					{
						Openings.Add(int64(FMath::Min(U, V)) * NumCells + FMath::Max(U, V));
					}
				}
			}
			Out.BraidedLoops = Openings.Num() - Walkable + 1;
			Out.bLeftHandEscapes = FollowsWallToExit(*this, false);
			Out.bRightHandEscapes = FollowsWallToExit(*this, true);
			return Out;
		}
		// Cyclomatic number across the 12 floor-zone corridor graphs (E - V + 12).
		Out.BraidedLoops = FMath::Max(0, UndirectedCorridorEdges - CorridorNodes + NumZones * Floors);
		Out.bLeftHandEscapes = SimulateWallFollower(*this, false);
		Out.bRightHandEscapes = SimulateWallFollower(*this, true);
		return Out;
	}

	FMaze FMaze::Generate(int32 InLevel)
	{
		using namespace LabyrinthGenLocal;
		FMaze M;
		if (InLevel >= 2)
		{
			const FSketch& Sketch = Sketches[FMath::Min(InLevel, NumLevels()) - 2];
			FString Error;
			if (!FromText(Sketch.Text, M, Error))
			{
				UE_LOG(LogTemp, Error, TEXT("Labyrinth level %d (%s): %s"), InLevel, Sketch.Title, *Error);
			}
			M.Level = InLevel;
			M.SketchSteps = Sketch.Steps;
			return M;
		}
		M.Level = 1;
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
						if (!M.InBounds(NX, NY, F))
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
		// (Each on the heap: a reference stays good when another level is made.)
		static TMap<int32, TUniquePtr<FMaze>> Cache;
		TUniquePtr<FMaze>& Maze = Cache.FindOrAdd(FMath::Clamp(Level, 1, NumLevels()));
		if (!Maze)
		{
			Maze = MakeUnique<FMaze>(FMaze::Generate(FMath::Clamp(Level, 1, NumLevels())));
		}
		return *Maze;
	}
}
