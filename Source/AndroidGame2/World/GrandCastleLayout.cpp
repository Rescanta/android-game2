#include "World/GrandCastleLayout.h"

namespace GrandCastleLayout
{
	namespace Internal
	{
		struct FCellMeta
		{
			int32 Floor, GX, GY, Quarter;
			ERoomKind Kind;
			const TCHAR* Name;
		};

		// Floor 1 (36 rooms = full 4/4, 16,384 m²) + Floor 2 Part 1 (9 rooms = SW Quarter 1/4, 4,096 m²).
		static const FCellMeta CellTable[] = {
			// ==================== FLOOR 1 (0..35) ====================
			// --- Floor 1 Part 1: Southwest Quarter (gx 0..2, gy 0..2) ---
			{ 0, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW BASTION")           }, // 0
			{ 0, 0, 1, 1, ERoomKind::Gatehouse,      TEXT("SOUTH ENTRY VESTIBULE")}, // 1  (PLAYER SPAWN)
			{ 0, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW GRAND STAIRWELL")   }, // 2  (OPEN TO FLOOR 2!)
			{ 0, 1, 0, 1, ERoomKind::Cloister,       TEXT("WEST CLOISTER")        }, // 3
			{ 0, 1, 1, 1, ERoomKind::GreatHall,      TEXT("THE GREAT HALL")       }, // 4
			{ 0, 1, 2, 1, ERoomKind::BanquetHall,    TEXT("SOUTH BANQUET HALL")   }, // 5
			{ 0, 2, 0, 1, ERoomKind::Armory,         TEXT("NW ARMORY")            }, // 6
			{ 0, 2, 1, 1, ERoomKind::Colonnade,      TEXT("WEST GRAND COLONNADE") }, // 7
			{ 0, 2, 2, 1, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA SW")   }, // 8

			// --- Floor 1 Part 2: Northwest Quarter (gx 3..5, gy 0..2) ---
			{ 0, 3, 0, 2, ERoomKind::ForgeVault,     TEXT("WEST FORGE & VAULT")   }, // 9
			{ 0, 3, 1, 2, ERoomKind::GreatHall,      TEXT("ROYAL CATHEDRAL NAVE") }, // 10
			{ 0, 3, 2, 2, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA NW")   }, // 11
			{ 0, 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("GRAND ROYAL LIBRARY")  }, // 12
			{ 0, 4, 1, 2, ERoomKind::ThroneHall,     TEXT("GRAND THRONE HALL")    }, // 13
			{ 0, 4, 2, 2, ERoomKind::Chapel,         TEXT("VAULTED CHAPEL")       }, // 14
			{ 0, 5, 0, 2, ERoomKind::Bastion,        TEXT("NW BASTION")           }, // 15
			{ 0, 5, 1, 2, ERoomKind::Gatehouse,      TEXT("NORTH GATEHOUSE")      }, // 16
			{ 0, 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW GRAND STAIRWELL")   }, // 17

			// --- Floor 1 Part 3: Southeast Quarter (gx 0..2, gy 3..5) ---
			{ 0, 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE GRAND STAIRWELL")   }, // 18
			{ 0, 0, 4, 3, ERoomKind::Gatehouse,      TEXT("SE GATEHOUSE")         }, // 19
			{ 0, 0, 5, 3, ERoomKind::Bastion,        TEXT("SE BASTION")           }, // 20
			{ 0, 1, 3, 3, ERoomKind::GrandKitchen,   TEXT("GRAND KITCHEN HALL")   }, // 21
			{ 0, 1, 4, 3, ERoomKind::GreatHall,      TEXT("KNIGHTS TOURNEY HALL") }, // 22
			{ 0, 1, 5, 3, ERoomKind::Cloister,       TEXT("EAST CLOISTER")        }, // 23
			{ 0, 2, 3, 3, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA SE")   }, // 24
			{ 0, 2, 4, 3, ERoomKind::Colonnade,      TEXT("EAST GRAND COLONNADE") }, // 25
			{ 0, 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("ROYAL TREASURY VAULT") }, // 26

			// --- Floor 1 Part 4: Northeast Quarter (gx 3..5, gy 3..5) ---
			{ 0, 3, 3, 4, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA NE")   }, // 27
			{ 0, 3, 4, 4, ERoomKind::GreatHall,      TEXT("WAR COUNCIL NAVE")     }, // 28
			{ 0, 3, 5, 4, ERoomKind::ForgeVault,     TEXT("EAST ALCHEMY FORGE")   }, // 29
			{ 0, 4, 3, 4, ERoomKind::BanquetHall,    TEXT("ROYAL TAPESTRY HALL")  }, // 30
			{ 0, 4, 4, 4, ERoomKind::ImperialHall,   TEXT("IMPERIAL BALLROOM")    }, // 31
			{ 0, 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("EAST ROYAL ARCHIVES")  }, // 32
			{ 0, 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE GRAND STAIRWELL")   }, // 33
			{ 0, 5, 4, 4, ERoomKind::Gatehouse,      TEXT("NE GATEHOUSE")         }, // 34
			{ 0, 5, 5, 4, ERoomKind::Bastion,        TEXT("NE BASTION")           }, // 35

			// ==================== FLOOR 2 — PART 1: SW QUARTER (36..44) ====================
			{ 1, 0, 0, 1, ERoomKind::Bastion,        TEXT("SW UPPER BASTION")      }, // 36
			{ 1, 0, 1, 1, ERoomKind::Colonnade,      TEXT("SOUTH BARBICAN GALLERY")}, // 37
			{ 1, 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW UPPER STAIRWELL")    }, // 38 (OPEN WELL + FLOOR 3 GATE)
			{ 1, 1, 0, 1, ERoomKind::Cloister,       TEXT("WEST UPPER CLOISTER")   }, // 39
			{ 1, 1, 1, 1, ERoomKind::GreatHall,      TEXT("ROYAL AUDIENCE HALL")   }, // 40
			{ 1, 1, 2, 1, ERoomKind::BanquetHall,    TEXT("LORDS DINING GALLERY")  }, // 41
			{ 1, 2, 0, 1, ERoomKind::RoyalLibrary,   TEXT("SCHOLARS SCRIPTORIUM")  }, // 42
			{ 1, 2, 1, 1, ERoomKind::Colonnade,      TEXT("UPPER GRAND COLONNADE") }, // 43
			{ 1, 2, 2, 1, ERoomKind::Rotunda,        TEXT("UPPER ROTUNDA SW")      }, // 44
		};

		bool IsTwinPortalHall(ERoomKind K)
		{
			return K == ERoomKind::GreatHall || K == ERoomKind::ThroneHall || K == ERoomKind::ImperialHall;
		}
	}

	const TArray<FRoomSpec>& Rooms()
	{
		static const TArray<FRoomSpec> List = []()
		{
			TArray<FRoomSpec> Out;
			int32 Id = 0;
			for (const Internal::FCellMeta& M : Internal::CellTable)
			{
				FRoomSpec R;
				R.Id = Id++;
				R.Floor = M.Floor;
				R.GX = M.GX;
				R.GY = M.GY;
				R.Quarter = M.Quarter;
				R.Kind = M.Kind;
				R.Name = M.Name;
				R.X0 = BandMin[M.GX];
				R.X1 = BandMax[M.GX];
				R.Y0 = BandMin[M.GY];
				R.Y1 = BandMax[M.GY];
				Out.Add(R);
			}
			return Out;
		}();
		return List;
	}

	const FRoomSpec& Room(int32 RoomId)
	{
		const TArray<FRoomSpec>& All = Rooms();
		return All[FMath::Clamp(RoomId, 0, All.Num() - 1)];
	}

	int32 RoomIdAtCell(int32 GX, int32 GY, int32 Floor)
	{
		if (!HasCell(GX, GY, Floor))
		{
			return INDEX_NONE;
		}
		static const TArray<int32> Lookup = []()
		{
			TArray<int32> Grid;
			Grid.Init(INDEX_NONE, NumFloors * GridN * GridN);
			for (const FRoomSpec& R : Rooms())
			{
				Grid[(R.Floor * GridN + R.GX) * GridN + R.GY] = R.Id;
			}
			return Grid;
		}();
		return Lookup[(Floor * GridN + GX) * GridN + GY];
	}

	const TArray<FDoorway>& Doorways()
	{
		static const TArray<FDoorway> List = []()
		{
			TArray<FDoorway> Out;
			for (int32 F = 0; F < NumFloors; ++F)
			{
				// 1. North-South passages piercing East-West partition walls (between GX and GX+1)
				for (int32 GX = 0; GX < GridN - 1; ++GX)
				{
					for (int32 GY = 0; GY < GridN; ++GY)
					{
						const int32 A = RoomIdAtCell(GX, GY, F);
						const int32 B = RoomIdAtCell(GX + 1, GY, F);
						if (A == INDEX_NONE || B == INDEX_NONE) { continue; }
						const FRoomSpec& RA = Room(A);
						const FRoomSpec& RB = Room(B);
						const float W0 = WallMinBetween(GX), W1 = WallMaxBetween(GX);
						const float MidY = (RA.Y0 + RA.Y1) * 0.5f;
						const bool bGrand = (GY == 1 || GY == 4 || (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Rotunda));
						const float HalfW = bGrand ? 3.0f : 2.3f;
						const float H = bGrand ? 5.2f : 4.6f;
						Out.Add({ false, W0, W1, MidY - HalfW, MidY + HalfW, H, A, B, bGrand, F });
					}
				}
				// 2. East-West passages piercing North-South partition walls (between GY and GY+1)
				for (int32 GX = 0; GX < GridN; ++GX)
				{
					for (int32 GY = 0; GY < GridN - 1; ++GY)
					{
						const int32 A = RoomIdAtCell(GX, GY, F);
						const int32 B = RoomIdAtCell(GX, GY + 1, F);
						if (A == INDEX_NONE || B == INDEX_NONE) { continue; }
						const FRoomSpec& RA = Room(A);
						const FRoomSpec& RB = Room(B);
						const float W0 = WallMinBetween(GY), W1 = WallMaxBetween(GY);
						const float MidX = (RA.X0 + RA.X1) * 0.5f;
						const bool bTwinPortals = Internal::IsTwinPortalHall(RA.Kind) || Internal::IsTwinPortalHall(RB.Kind);
						if (bTwinPortals)
						{
							Out.Add({ true, W0, W1, MidX - 6.5f, MidX - 2.5f, 4.6f, A, B, false, F });
							Out.Add({ true, W0, W1, MidX + 2.5f, MidX + 6.5f, 4.6f, A, B, false, F });
						}
						else
						{
							const bool bGrand = (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Rotunda)
								|| (RA.Kind == ERoomKind::Colonnade && RB.Kind == ERoomKind::Rotunda)
								|| (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Colonnade);
							float CenterX = MidX;
							if (RA.Kind == ERoomKind::GrandStairwell || RB.Kind == ERoomKind::GrandStairwell)
							{
								CenterX = (GX == 0) ? -48.6f : 48.6f; // clear of the stairwell well / mezzanine landing at |X| in [51.6..62.6]!
							}
							const float HalfW = bGrand ? 3.0f : 2.3f;
							const float H = bGrand ? 5.2f : 4.6f;
							Out.Add({ true, W0, W1, CenterX - HalfW, CenterX + HalfW, H, A, B, bGrand, F });
						}
					}
				}
			}
			return Out;
		}();
		return List;
	}

	const TArray<FGrandStairSpec>& GrandStairs()
	{
		static const TArray<FGrandStairSpec> List = []()
		{
			TArray<FGrandStairSpec> Out;

			// 1. Floor 1 Part 1 SW Grand Stairwell (Room 2 -> Room 38): OPEN double-height switchback staircase to Floor 2!
			{
				const FRoomSpec& R = Room(RoomIdAtCell(0, 2, 0));
				const float MY = float(R.Center().Y); // -11.25
				FGrandStairSpec S;
				S.RoomId = R.Id;
				S.Floor = 0;
				S.bClimbNorth = false;
				S.StartX = -51.6f;
				S.EndX = -58.2f;
				S.Y0 = MY - 2.0f;           // -13.25
				S.Y1 = MY + 2.0f;           //  -9.25 (4.0 m wide lower flight)
				S.StartZ = FloorZ(0);       //  0.50 m
				S.LandingZ = FloorZ(0) + 3.30f; // 3.80 m
				S.Steps = 18;
				S.LandX0 = R.X0;            // -62.6
				S.LandX1 = -58.2f;          //  4.4 m deep mezzanine turning deck!
				S.LandY0 = -18.0f;          // spans cleanly under both upper (-17.6..-13.8) & lower (-13.25..-9.25) flights
				S.LandY1 = -8.6f;
				S.bOpenToNextFloor = true;
				S.UpperRoomId = RoomIdAtCell(0, 2, 1); // Room 38 (SW UPPER STAIRWELL)
				S.UpperY0 = -17.6f;
				S.UpperY1 = -13.8f;         //  3.8 m wide upper switchback flight climbing North (+X) to X = -51.6!
				S.UpperEndZ = FloorZ(1);    //  7.10 m
				S.HoleX0 = R.X0;            // -62.6
				S.HoleX1 = -51.6f;          // opens flush with top step of upper flight!
				S.HoleY0 = -18.0f;
				S.HoleY1 = -8.6f;
				Out.Add(S);
			}

			// 2..4. Floor 1 NW, SE, NE Grand Stairwells: rise to mezzanine landings sealed by wrought-iron gates until Floor 2 Parts 2-4!
			auto AddGatedFloor1Stair = [&](int32 GX, int32 GY, bool bClimbNorth, bool bGateAtHighY)
			{
				const FRoomSpec& R = Room(RoomIdAtCell(GX, GY, 0));
				const float MY = float(R.Center().Y);
				const float Sgn = bClimbNorth ? 1.f : -1.f;
				FGrandStairSpec S;
				S.RoomId = R.Id;
				S.Floor = 0;
				S.bClimbNorth = bClimbNorth;
				S.StartX = Sgn * 51.6f;
				S.EndX = Sgn * 58.2f;
				S.Y0 = MY - 2.0f;
				S.Y1 = MY + 2.0f;
				S.StartZ = FloorZ(0);
				S.LandingZ = FloorZ(0) + 3.30f;
				S.Steps = 18;
				S.LandX0 = bClimbNorth ? 58.2f : R.X0;
				S.LandX1 = bClimbNorth ? R.X1 : -58.2f;
				S.LandY0 = MY - 4.0f;
				S.LandY1 = MY + 4.0f;
				S.GateY = bGateAtHighY ? (MY + 3.7f) : (MY - 3.7f);
				S.bGateAtHighY = bGateAtHighY;
				S.bOpenToNextFloor = false;
				Out.Add(S);
			};
			AddGatedFloor1Stair(5, 2, true,  false); // Part 2 NW Grand Stairwell (gated)
			AddGatedFloor1Stair(0, 3, false, true);  // Part 3 SE Grand Stairwell (gated)
			AddGatedFloor1Stair(5, 3, true,  true);  // Part 4 NE Grand Stairwell (gated)

			// 5. Floor 2 Part 1 SW Upper Stairwell (Room 38): starter staircase on East gallery rising toward future Floor 3 (gated)!
			{
				const FRoomSpec& R = Room(RoomIdAtCell(0, 2, 1));
				FGrandStairSpec S;
				S.RoomId = R.Id;
				S.Floor = 1;
				S.bClimbNorth = false;
				S.StartX = -51.6f;
				S.EndX = -58.2f;
				S.Y0 = -6.8f;               // sits cleanly on the East solid deck (Y in [-8.6, -0.5]), 1.8 m clear of Floor-2 well railing!
				S.Y1 = -3.2f;               // 3.6 m wide flight
				S.StartZ = FloorZ(1);       // 7.10 m
				S.LandingZ = FloorZ(1) + 3.30f; // 10.40 m Floor-3 mezzanine
				S.Steps = 18;
				S.LandX0 = R.X0;            // -62.6
				S.LandX1 = -58.2f;
				S.LandY0 = -7.4f;
				S.LandY1 = -1.4f;
				S.GateY = -1.7f;            // wrought-iron Floor-3 gate on East side of mezzanine
				S.bGateAtHighY = true;
				S.bOpenToNextFloor = false;
				Out.Add(S);
			}
			return Out;
		}();
		return List;
	}

	bool GetStairHoleForRoom(int32 RoomId, bool bForFloorSlab, FBox2D& OutHole)
	{
		for (const FGrandStairSpec& S : GrandStairs())
		{
			if (!S.bOpenToNextFloor) { continue; }
			if ((bForFloorSlab && S.UpperRoomId == RoomId) || (!bForFloorSlab && S.RoomId == RoomId))
			{
				OutHole = FBox2D(FVector2D(S.HoleX0, S.HoleY0), FVector2D(S.HoleX1, S.HoleY1));
				return true;
			}
		}
		return false;
	}

	const TArray<FSealedGate>& SealedGates()
	{
		static const TArray<FSealedGate> List = []()
		{
			TArray<FSealedGate> Out;
			// Floor 1: 4 monumental fortified outer fortress gatehouses (SW, NW, SE, NE)
			Out.Add({ EWallSide::SouthOuter, float(Room(RoomIdAtCell(0, 1, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(0, 1, 0) });
			Out.Add({ EWallSide::NorthOuter, float(Room(RoomIdAtCell(5, 1, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(5, 1, 0) });
			Out.Add({ EWallSide::SouthOuter, float(Room(RoomIdAtCell(0, 4, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(0, 4, 0) });
			Out.Add({ EWallSide::NorthOuter, float(Room(RoomIdAtCell(5, 4, 0)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(5, 4, 0) });

			// Floor 2 Part 1: 6 monumental sealed expansion portals along North seam (for Part 2) & East seam (for Part 3)
			Out.Add({ EWallSide::NorthSeam, float(Room(RoomIdAtCell(2, 0, 1)).Center().Y), 4.6f, 4.6f, true, RoomIdAtCell(2, 0, 1) });
			Out.Add({ EWallSide::NorthSeam, float(Room(RoomIdAtCell(2, 1, 1)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(2, 1, 1) });
			Out.Add({ EWallSide::NorthSeam, float(Room(RoomIdAtCell(2, 2, 1)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(2, 2, 1) });
			Out.Add({ EWallSide::EastSeam,  -48.2f,                                        4.6f, 4.6f, true, RoomIdAtCell(0, 2, 1) });
			Out.Add({ EWallSide::EastSeam,  float(Room(RoomIdAtCell(1, 2, 1)).Center().X), 4.6f, 4.6f, true, RoomIdAtCell(1, 2, 1) });
			Out.Add({ EWallSide::EastSeam,  float(Room(RoomIdAtCell(2, 2, 1)).Center().X), 5.6f, 5.0f, true, RoomIdAtCell(2, 2, 1) });
			return Out;
		}();
		return List;
	}

	const TArray<FOuterWindow>& OuterWindows()
	{
		static const TArray<FOuterWindow> List = []()
		{
			TArray<FOuterWindow> Out;
			auto AddAlong = [&](EWallSide Side, const FRoomSpec& R, const TArray<float>& Centers, float HW = 0.90f)
			{
				const float FZ = R.BaseFloorZ();
				for (const float C : Centers)
				{
					Out.Add({ Side, C, HW, FZ + 1.55f, FZ + 4.45f, R.Id });
				}
			};
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				if (R.GX == 0)
				{
					if (R.Kind == ERoomKind::Gatehouse)
					{
						AddAlong(EWallSide::SouthOuter, R, { MY - 6.6f, MY + 6.6f });
					}
					else if (R.Kind == ERoomKind::GrandStairwell)
					{
						if (R.Floor == 0 && R.GY == 2)
						{
							// Clear of the wider open switchback mezzanine landing (Y in [-18.0, -8.6])!
							AddAlong(EWallSide::SouthOuter, R, { -20.1f, -4.5f }, 0.85f);
						}
						else if (R.Floor == 1 && R.GY == 2)
						{
							// Twin dramatic upper lancet windows illuminating the double-height open stairwell well!
							AddAlong(EWallSide::SouthOuter, R, { -15.6f, -11.0f }, 0.90f);
						}
						else
						{
							AddAlong(EWallSide::SouthOuter, R, { MY - 6.4f, MY + 6.4f }, 0.85f);
						}
					}
					else
					{
						AddAlong(EWallSide::SouthOuter, R, { MY - 5.2f, MY, MY + 5.2f });
					}
				}
				if (R.GX == GridN - 1)
				{
					if (R.Kind == ERoomKind::Gatehouse)           { AddAlong(EWallSide::NorthOuter, R, { MY - 6.6f, MY + 6.6f }); }
					else if (R.Kind == ERoomKind::GrandStairwell) { AddAlong(EWallSide::NorthOuter, R, { MY - 6.4f, MY + 6.4f }, 0.85f); }
					else                                          { AddAlong(EWallSide::NorthOuter, R, { MY - 5.2f, MY, MY + 5.2f }); }
				}
				if (R.GY == 0)
				{
					if (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary) { AddAlong(EWallSide::WestOuter, R, { MX - 7.0f, MX - 2.4f, MX + 2.4f, MX + 7.0f }, 0.95f); }
					else if (R.Kind == ERoomKind::Bastion)                                  { AddAlong(EWallSide::WestOuter, R, { MX - 4.4f, MX, MX + 4.4f }, 0.85f); }
					else                                                                    { AddAlong(EWallSide::WestOuter, R, { MX - 6.2f, MX, MX + 6.2f }, 0.90f); }
				}
				if (R.GY == GridN - 1)
				{
					if (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary) { AddAlong(EWallSide::EastOuter, R, { MX - 7.0f, MX - 2.4f, MX + 2.4f, MX + 7.0f }, 0.95f); }
					else if (R.Kind == ERoomKind::Bastion)                                  { AddAlong(EWallSide::EastOuter, R, { MX - 4.4f, MX, MX + 4.4f }, 0.85f); }
					else                                                                    { AddAlong(EWallSide::EastOuter, R, { MX - 6.2f, MX, MX + 6.2f }, 0.90f); }
				}
			}
			return Out;
		}();
		return List;
	}

	const TArray<FPillarSpec>& Pillars()
	{
		static const TArray<FPillarSpec> List = []()
		{
			TArray<FPillarSpec> P;
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				switch (R.Kind)
				{
				case ERoomKind::Bastion:
					P.Add({ FVector2D(MX, MY), 2.35f, true, R.Id });
					break;
				case ERoomKind::Gatehouse:
					for (const float DY : { -5.2f, 5.2f }) { P.Add({ FVector2D(MX, MY + DY), 0.66f, false, R.Id }); }
					break;
				case ERoomKind::GrandStairwell:
				{
					if (R.Floor == 1 && R.GY == 2)
					{
						// Floor 2 SW Upper Stairwell: columns frame the open stairwell well & Floor-3 stair approach cleanly!
						P.Add({ FVector2D(-48.2f, -19.2f), 0.62f, false, R.Id });
						P.Add({ FVector2D(-48.2f,  -8.4f), 0.62f, false, R.Id });
					}
					else
					{
						const float ApproachX = (R.GX == 0) ? -48.6f : 48.6f;
						for (const float DY : { -5.4f, 5.4f }) { P.Add({ FVector2D(ApproachX, MY + DY), 0.62f, false, R.Id }); }
					}
					break;
				}
				case ERoomKind::Cloister:
					for (const float DX : { -5.5f, 0.f, 5.5f }) { P.Add({ FVector2D(MX + DX, MY), 0.62f, false, R.Id }); }
					break;
				case ERoomKind::GreatHall:
				case ERoomKind::Colonnade:
				case ERoomKind::ThroneHall:
				case ERoomKind::ImperialHall:
					for (const float DX : { -6.0f, 0.f, 6.0f })
					{
						for (const float DY : { -5.2f, 5.2f }) { P.Add({ FVector2D(MX + DX, MY + DY), 0.68f, false, R.Id }); }
					}
					break;
				case ERoomKind::Rotunda:
					for (const float DX : { -5.0f, 5.0f })
					{
						for (const float DY : { -5.0f, 5.0f }) { P.Add({ FVector2D(MX + DX, MY + DY), 0.78f, false, R.Id }); }
					}
					break;
				default:
					for (const float DX : { -5.6f, 5.6f })
					{
						for (const float DY : { -5.2f, 5.2f }) { P.Add({ FVector2D(MX + DX, MY + DY), 0.62f, false, R.Id }); }
					}
					break;
				}
			}
			return P;
		}();
		return List;
	}

	const TArray<FTorchSpec>& Torches()
	{
		static const TArray<FTorchSpec> List = []()
		{
			TArray<FTorchSpec> T;

			// Exact per-floor safety guard: NEVER mount a wall torch inside any doorway, outer window, or sealed gate opening!
			auto IsClearOfOpenings = [](float X, float Y, int32 Floor) -> bool
			{
				constexpr float Margin = 0.55f;
				for (const FDoorway& D : Doorways())
				{
					if (D.Floor == Floor && D.ContainsXY(X, Y, Margin)) { return false; }
				}
				for (const FOuterWindow& W : OuterWindows())
				{
					if (Room(W.RoomId).Floor != Floor) { continue; }
					const bool bAlongY = (W.Side == EWallSide::SouthOuter || W.Side == EWallSide::NorthOuter);
					const float WallCoord = (W.Side == EWallSide::SouthOuter) ? BandMin[0]
						: (W.Side == EWallSide::NorthOuter) ? BandMax[GridN - 1]
						: (W.Side == EWallSide::WestOuter) ? BandMin[0] : BandMax[GridN - 1];
					const float Fixed = bAlongY ? X : Y;
					const float Along = bAlongY ? Y : X;
					if (FMath::Abs(Fixed - WallCoord) < 0.8f && FMath::Abs(Along - W.CenterAlong) < W.HalfWidth + Margin)
					{
						return false;
					}
				}
				for (const FSealedGate& G : SealedGates())
				{
					if (Room(G.RoomId).Floor != Floor) { continue; }
					const bool bAlongY = (G.Side == EWallSide::SouthOuter || G.Side == EWallSide::NorthOuter || G.Side == EWallSide::NorthSeam);
					const float WallCoord = (G.Side == EWallSide::SouthOuter) ? BandMin[0]
						: (G.Side == EWallSide::NorthOuter) ? BandMax[GridN - 1]
						: (G.Side == EWallSide::NorthSeam)  ? BandMax[2]
						: BandMax[2]; // EastSeam at Y = -0.5
					const float Fixed = bAlongY ? X : Y;
					const float Along = bAlongY ? Y : X;
					if (FMath::Abs(Fixed - WallCoord) < 0.8f && FMath::Abs(Along - G.CenterAlong) < G.Width * 0.5f + Margin)
					{
						return false;
					}
				}
				return true;
			};

			auto Add = [&](float X, float Y, float NX, float NY, const FRoomSpec& R, float ZOverride = -1.f)
			{
				if (ZOverride < 0.f && !IsClearOfOpenings(X, Y, R.Floor))
				{
					return;
				}
				const float Z = (ZOverride > 0.f) ? ZOverride : (R.BaseFloorZ() + 2.65f);
				T.Add({ FVector(X, Y, Z), FVector2D(NX, NY).GetSafeNormal(), R.Id });
			};

			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				const float FZ = R.BaseFloorZ();
				if (R.Kind == ERoomKind::Bastion)
				{
					Add(MX + 2.38f, MY,  1.f,  0.f, R);
					Add(MX - 2.38f, MY, -1.f,  0.f, R);
					Add(MX, MY + 2.38f,  0.f,  1.f, R);
					Add(MX, MY - 2.38f,  0.f, -1.f, R);
					const float Sx = (R.GX == 0) ? R.X0 : R.X1;
					const float SxN = (R.GX == 0) ? 1.f : -1.f;
					Add(Sx, MY - 2.6f, SxN, 0.f, R);
					Add(Sx, MY + 2.6f, SxN, 0.f, R);
					const float Sy = (R.GY == 0) ? R.Y0 : R.Y1;
					const float SyN = (R.GY == 0) ? 1.f : -1.f;
					Add(MX - 2.2f, Sy, 0.f, SyN, R);
					Add(MX + 2.2f, Sy, 0.f, SyN, R);
				}
				else if (R.Kind == ERoomKind::GrandStairwell)
				{
					const float OuterX = (R.GX == 0) ? R.X0 : R.X1;
					const float OuterN = (R.GX == 0) ? 1.f : -1.f;
					const float InnerX = (R.GX == 0) ? R.X1 : R.X0;
					const float InnerN = -OuterN;
					if (R.Floor == 1 && R.GY == 2)
					{
						// Floor 2 SW Upper Stairwell: flank the twin upper windows + illuminate the Floor-3 landing!
						Add(OuterX, -13.3f, OuterN, 0.f, R);
						Add(OuterX,  -4.4f, OuterN, 0.f, R, FZ + 3.30f + 2.05f);
						Add(InnerX, MY - 4.4f, InnerN, 0.f, R);
						Add(InnerX, MY + 4.4f, InnerN, 0.f, R);
						Add(MX, R.Y0, 0.f,  1.f, R);
						Add(-55.0f, R.Y1, 0.f, -1.f, R);
					}
					else
					{
						const float MZ = FZ + 3.30f + 2.05f;
						Add(OuterX, MY - 2.6f, OuterN, 0.f, R, MZ);
						Add(OuterX, MY + 2.6f, OuterN, 0.f, R, MZ);
						Add(InnerX, MY - 4.4f, InnerN, 0.f, R);
						Add(InnerX, MY + 4.4f, InnerN, 0.f, R);
						Add(MX, R.Y0, 0.f,  1.f, R);
						Add(MX, R.Y1, 0.f, -1.f, R);
					}
				}
				else
				{
					// South & North walls: flank the central arch / expansion gate cleanly
					Add(R.X0, MY - 4.4f,  1.f, 0.f, R);
					Add(R.X0, MY + 4.4f,  1.f, 0.f, R);
					Add(R.X1, MY - 4.4f, -1.f, 0.f, R);
					Add(R.X1, MY + 4.4f, -1.f, 0.f, R);

					const int32 WestNb = RoomIdAtCell(R.GX, R.GY - 1, R.Floor);
					const int32 EastNb = RoomIdAtCell(R.GX, R.GY + 1, R.Floor);
					const bool bWestTwin = WestNb != INDEX_NONE && (Internal::IsTwinPortalHall(R.Kind) || Internal::IsTwinPortalHall(Room(WestNb).Kind));
					const bool bEastTwin = EastNb != INDEX_NONE && (Internal::IsTwinPortalHall(R.Kind) || Internal::IsTwinPortalHall(Room(EastNb).Kind));

					if (bWestTwin)
					{
						Add(MX - 8.0f, R.Y0, 0.f, 1.f, R);
						Add(MX,        R.Y0, 0.f, 1.f, R);
						Add(MX + 8.0f, R.Y0, 0.f, 1.f, R);
					}
					else if (R.GY == 0 && (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary))
					{
						Add(MX - 4.7f, R.Y0, 0.f, 1.f, R);
						Add(MX,        R.Y0, 0.f, 1.f, R);
						Add(MX + 4.7f, R.Y0, 0.f, 1.f, R);
					}
					else
					{
						Add(MX - 4.4f, R.Y0, 0.f, 1.f, R);
						Add(MX + 4.4f, R.Y0, 0.f, 1.f, R);
					}

					if (bEastTwin)
					{
						Add(MX - 8.0f, R.Y1, 0.f, -1.f, R);
						Add(MX,        R.Y1, 0.f, -1.f, R);
						Add(MX + 8.0f, R.Y1, 0.f, -1.f, R);
					}
					else if (R.GY == GridN - 1 && (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary))
					{
						Add(MX - 4.7f, R.Y1, 0.f, -1.f, R);
						Add(MX,        R.Y1, 0.f, -1.f, R);
						Add(MX + 4.7f, R.Y1, 0.f, -1.f, R);
					}
					else
					{
						Add(MX - 4.4f, R.Y1, 0.f, -1.f, R);
						Add(MX + 4.4f, R.Y1, 0.f, -1.f, R);
					}
				}
			}
			return T;
		}();
		return List;
	}

	const TArray<FBrazierSpec>& Braziers()
	{
		static const TArray<FBrazierSpec> List = []()
		{
			TArray<FBrazierSpec> B;
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				const float FZ = R.BaseFloorZ();
				switch (R.Kind)
				{
				case ERoomKind::Gatehouse:
				{
					const float GX = (R.GX == 0) ? (R.X0 + 2.8f) : (R.X1 - 2.8f);
					B.Add({ FVector(GX, MY - 4.2f, FZ), R.Id });
					B.Add({ FVector(GX, MY + 4.2f, FZ), R.Id });
					break;
				}
				case ERoomKind::GrandStairwell:
				{
					if (R.Floor == 0 && R.GY == 2)
					{
						// Clear of BOTH the lower flight (-13.25..-9.25) and upper flight masonry (-17.6..-13.8)!
						B.Add({ FVector(-50.4f, -18.8f, FZ), R.Id });
						B.Add({ FVector(-50.4f,  -7.8f, FZ), R.Id });
					}
					else if (R.Floor == 1 && R.GY == 2)
					{
						// Floor 2 SW Upper Stairwell: welcome arriving climbers & flank the Floor-3 staircase!
						B.Add({ FVector(-50.4f, -19.2f, FZ), R.Id });
						B.Add({ FVector(-50.4f,  -7.8f, FZ), R.Id });
					}
					else
					{
						const float FootX = (R.GX == 0) ? -50.6f : 50.6f;
						B.Add({ FVector(FootX, MY - 3.2f, FZ), R.Id });
						B.Add({ FVector(FootX, MY + 3.2f, FZ), R.Id });
					}
					break;
				}
				case ERoomKind::GreatHall:
					for (const float DX : { -6.0f, 6.0f })
					{
						for (const float DY : { -3.3f, 3.3f }) { B.Add({ FVector(MX + DX, MY + DY, FZ), R.Id }); }
					}
					break;
				case ERoomKind::Colonnade:
					B.Add({ FVector(MX, MY - 3.5f, FZ), R.Id });
					B.Add({ FVector(MX, MY + 3.5f, FZ), R.Id });
					break;
				case ERoomKind::Rotunda:
					for (const float DX : { -3.2f, 3.2f })
					{
						for (const float DY : { -3.2f, 3.2f }) { B.Add({ FVector(MX + DX, MY + DY, FZ), R.Id }); }
					}
					break;
				case ERoomKind::ThroneHall:
				case ERoomKind::ImperialHall:
					B.Add({ FVector(MX - 6.0f, MY - 3.4f, FZ), R.Id });
					B.Add({ FVector(MX - 6.0f, MY + 3.4f, FZ), R.Id });
					B.Add({ FVector(MX + 4.6f, MY - 4.6f, FZ), R.Id });
					B.Add({ FVector(MX + 4.6f, MY + 4.6f, FZ), R.Id });
					break;
				case ERoomKind::Chapel:
					B.Add({ FVector(MX + 4.8f, MY - 3.2f, FZ), R.Id });
					B.Add({ FVector(MX + 4.8f, MY + 3.2f, FZ), R.Id });
					break;
				default:
					break;
				}
			}
			return B;
		}();
		return List;
	}

	const TArray<FRoomLightSpec>& RoomLights()
	{
		static const TArray<FRoomLightSpec> List = []()
		{
			TArray<FRoomLightSpec> L;
			const FLinearColor WarmGold(1.f, 0.70f, 0.36f);
			const FLinearColor DeepAmber(1.f, 0.62f, 0.28f);
			const FLinearColor HearthGlow(1.f, 0.56f, 0.22f);

			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				const float FZ = R.BaseFloorZ();
				const float Z = FZ + 3.70f;
				switch (R.Kind)
				{
				case ERoomKind::GreatHall:
				case ERoomKind::ThroneHall:
				case ERoomKind::ImperialHall:
					L.Add({ FVector(MX - 5.5f, MY, Z + 0.35f), 135.f, 20.f, WarmGold,  R.Id });
					L.Add({ FVector(MX,        MY, Z + 0.45f), 130.f, 20.f, DeepAmber, R.Id });
					L.Add({ FVector(MX + 5.5f, MY, Z + 0.35f), 135.f, 20.f, WarmGold,  R.Id });
					break;
				case ERoomKind::GrandStairwell:
				{
					const float ApproachX = (R.GX == 0) ? -49.5f : 49.5f;
					const float LandX = (R.GX == 0) ? -60.2f : 60.2f;
					L.Add({ FVector(ApproachX, MY, Z), 120.f, 19.f, WarmGold, R.Id });
					L.Add({ FVector(LandX, (R.Floor == 1 && R.GY == 2) ? -4.5f : MY, FZ + 3.30f + 2.0f), 95.f, 16.f, DeepAmber, R.Id });
					break;
				}
				case ERoomKind::Rotunda:
					L.Add({ FVector(MX, MY, Z + 0.4f), 145.f, 22.f, WarmGold, R.Id });
					L.Add({ FVector(MX + (R.GX == 2 ? 4.5f : -4.5f), MY + (R.GY == 2 ? 4.5f : -4.5f), Z), 105.f, 18.f, DeepAmber, R.Id });
					break;
				case ERoomKind::BanquetHall:
				case ERoomKind::GrandKitchen:
				case ERoomKind::ForgeVault:
					L.Add({ FVector(MX - 4.5f, MY, Z), 115.f, 19.f, WarmGold,   R.Id });
					L.Add({ FVector(MX + 4.5f, MY, Z), 125.f, 19.f, HearthGlow, R.Id });
					break;
				default:
					L.Add({ FVector(MX - 4.5f, MY, Z), 110.f, 18.5f, WarmGold,  R.Id });
					L.Add({ FVector(MX + 4.5f, MY, Z), 110.f, 18.5f, DeepAmber, R.Id });
					break;
				}
			}
			return L;
		}();
		return List;
	}

	float InteriorWalkableAreaM2(int32 FloorFilter)
	{
		float Sum = 0.f;
		for (const FRoomSpec& R : Rooms())
		{
			if (FloorFilter >= 0 && R.Floor != FloorFilter) { continue; }
			float Area = R.AreaM2();
			FBox2D Hole(ForceInit);
			if (GetStairHoleForRoom(R.Id, true, Hole))
			{
				Area -= float(Hole.GetSize().X * Hole.GetSize().Y);
			}
			Sum += FMath::Max(0.f, Area);
		}
		for (const FDoorway& D : Doorways())
		{
			if (FloorFilter >= 0 && D.Floor != FloorFilter) { continue; }
			Sum += D.Width() * (D.WallMax - D.WallMin);
		}
		return Sum;
	}

	int32 RoomAt(float X, float Y, float FeetZ)
	{
		const int32 TargetFloor = FloorIndexAtZ(FeetZ);
		for (const FRoomSpec& R : Rooms())
		{
			if (R.Floor == TargetFloor && R.Contains(X, Y))
			{
				return R.Id;
			}
		}
		// Fallback to Floor 1 if player somehow queries outside Floor 2's built Part 1 footprint.
		if (TargetFloor != 0)
		{
			for (const FRoomSpec& R : Rooms())
			{
				if (R.Floor == 0 && R.Contains(X, Y)) { return R.Id; }
			}
		}
		return INDEX_NONE;
	}

	float DistanceInsideCastle(float X, float Y)
	{
		return FMath::Min(FMath::Min(X - BandMin[0], BandMax[GridN - 1] - X), FMath::Min(Y - BandMin[0], BandMax[GridN - 1] - Y));
	}

	bool IsWalkableXY(float X, float Y, int32 Floor)
	{
		const float QueryZ = FloorZ(Floor) + 1.f;
		const int32 RId = RoomAt(X, Y, QueryZ);
		if (RId != INDEX_NONE && Room(RId).Floor == Floor) { return true; }
		for (const FDoorway& D : Doorways())
		{
			if (D.Floor == Floor && D.ContainsXY(X, Y)) { return true; }
		}
		return false;
	}

	float FloorHeightAt(float X, float Y, float FeetZ)
	{
		// Check stairs from top floor down so upper flights & Floor-2 stairs take priority when the player is elevated.
		for (int32 i = GrandStairs().Num() - 1; i >= 0; --i)
		{
			const FGrandStairSpec& S = GrandStairs()[i];
			const float LoX = FMath::Min(S.StartX, S.EndX);
			const float HiX = FMath::Max(S.StartX, S.EndX);

			// Upper switchback flight (climbs back from EndX -> StartX along UpperY0..UpperY1, LandingZ -> UpperEndZ)
			if (S.bOpenToNextFloor && FeetZ >= S.LandingZ - 0.8f && FeetZ <= S.UpperEndZ + 2.0f)
			{
				if (X >= LoX - 0.1f && X <= HiX + 0.1f && Y >= S.UpperY0 - 0.1f && Y <= S.UpperY1 + 0.1f)
				{
					const float T = FMath::Clamp((X - S.EndX) / (S.StartX - S.EndX), 0.f, 1.f);
					return FMath::Lerp(S.LandingZ, S.UpperEndZ, T);
				}
			}

			// Mezzanine landing
			if (FeetZ >= S.StartZ + 1.5f && FeetZ <= S.LandingZ + 2.5f)
			{
				if (X >= S.LandX0 - 0.1f && X <= S.LandX1 + 0.1f && Y >= S.LandY0 - 0.1f && Y <= S.LandY1 + 0.1f)
				{
					return S.LandingZ;
				}
			}

			// Lower flight (StartX -> EndX along Y0..Y1, StartZ -> LandingZ)
			if (FeetZ >= S.StartZ - 0.5f && FeetZ <= S.LandingZ + 1.5f)
			{
				if (X >= LoX - 0.1f && X <= HiX + 0.1f && Y >= S.Y0 - 0.1f && Y <= S.Y1 + 0.1f)
				{
					const float T = FMath::Clamp((X - S.StartX) / (S.EndX - S.StartX), 0.f, 1.f);
					return FMath::Lerp(S.StartZ, S.LandingZ, T);
				}
			}
		}

		// Floor 2 rooms (when player is at Floor 2 height and inside a built Floor 2 cell or doorway)
		if (FeetZ >= FloorZ(1) - 1.2f && IsWalkableXY(X, Y, 1))
		{
			return FloorZ(1);
		}

		// Floor 1 Grand Throne Hall (Room 13) & Imperial Ballroom (Room 31) elevated central ceremonial daises
		for (const int32 DaisRoom : { RoomIdAtCell(4, 1, 0), RoomIdAtCell(4, 4, 0) })
		{
			const FVector2D C = Room(DaisRoom).Center();
			if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
			{
				return BaseZ + 0.48f;
			}
		}
		return FloorZ(0);
	}
}
