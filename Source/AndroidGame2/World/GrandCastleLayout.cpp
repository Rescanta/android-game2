#include "World/GrandCastleLayout.h"

namespace GrandCastleLayout
{
	namespace Internal
	{
		struct FCellMeta
		{
			int32 GX, GY, Quarter;
			ERoomKind Kind;
			const TCHAR* Name;
		};

		// All 36 rooms spanning the COMPLETE First Floor (4/4 quarters = 128 x 128 m = 16,384 m²!).
		static const FCellMeta CellTable[] = {
			// --- Part 1: Southwest Quarter (gx 0..2, gy 0..2) ---
			{ 0, 0, 1, ERoomKind::Bastion,        TEXT("SW BASTION")           }, // 0
			{ 0, 1, 1, ERoomKind::Gatehouse,      TEXT("SOUTH ENTRY VESTIBULE")}, // 1  (PLAYER SPAWN)
			{ 0, 2, 1, ERoomKind::GrandStairwell, TEXT("SW GRAND STAIRWELL")   }, // 2
			{ 1, 0, 1, ERoomKind::Cloister,       TEXT("WEST CLOISTER")        }, // 3
			{ 1, 1, 1, ERoomKind::GreatHall,      TEXT("THE GREAT HALL")       }, // 4
			{ 1, 2, 1, ERoomKind::BanquetHall,    TEXT("SOUTH BANQUET HALL")   }, // 5
			{ 2, 0, 1, ERoomKind::Armory,         TEXT("NW ARMORY")            }, // 6
			{ 2, 1, 1, ERoomKind::Colonnade,      TEXT("WEST GRAND COLONNADE") }, // 7
			{ 2, 2, 1, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA SW")   }, // 8

			// --- Part 2: Northwest Quarter (gx 3..5, gy 0..2) ---
			{ 3, 0, 2, ERoomKind::ForgeVault,     TEXT("WEST FORGE & VAULT")   }, // 9
			{ 3, 1, 2, ERoomKind::GreatHall,      TEXT("ROYAL CATHEDRAL NAVE") }, // 10
			{ 3, 2, 2, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA NW")   }, // 11
			{ 4, 0, 2, ERoomKind::RoyalLibrary,   TEXT("GRAND ROYAL LIBRARY")  }, // 12
			{ 4, 1, 2, ERoomKind::ThroneHall,     TEXT("GRAND THRONE HALL")    }, // 13
			{ 4, 2, 2, ERoomKind::Chapel,         TEXT("VAULTED CHAPEL")       }, // 14
			{ 5, 0, 2, ERoomKind::Bastion,        TEXT("NW BASTION")           }, // 15
			{ 5, 1, 2, ERoomKind::Gatehouse,      TEXT("NORTH GATEHOUSE")      }, // 16
			{ 5, 2, 2, ERoomKind::GrandStairwell, TEXT("NW GRAND STAIRWELL")   }, // 17

			// --- Part 3: Southeast Quarter (gx 0..2, gy 3..5) ---
			{ 0, 3, 3, ERoomKind::GrandStairwell, TEXT("SE GRAND STAIRWELL")   }, // 18
			{ 0, 4, 3, ERoomKind::Gatehouse,      TEXT("SE GATEHOUSE")         }, // 19
			{ 0, 5, 3, ERoomKind::Bastion,        TEXT("SE BASTION")           }, // 20
			{ 1, 3, 3, ERoomKind::GrandKitchen,   TEXT("GRAND KITCHEN HALL")   }, // 21
			{ 1, 4, 3, ERoomKind::GreatHall,      TEXT("KNIGHTS TOURNEY HALL") }, // 22
			{ 1, 5, 3, ERoomKind::Cloister,       TEXT("EAST CLOISTER")        }, // 23
			{ 2, 3, 3, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA SE")   }, // 24
			{ 2, 4, 3, ERoomKind::Colonnade,      TEXT("EAST GRAND COLONNADE") }, // 25
			{ 2, 5, 3, ERoomKind::TreasuryVault,  TEXT("ROYAL TREASURY VAULT") }, // 26

			// --- Part 4: Northeast Quarter (gx 3..5, gy 3..5) ---
			{ 3, 3, 4, ERoomKind::Rotunda,        TEXT("CENTRAL ROTUNDA NE")   }, // 27
			{ 3, 4, 4, ERoomKind::GreatHall,      TEXT("WAR COUNCIL NAVE")     }, // 28
			{ 3, 5, 4, ERoomKind::ForgeVault,     TEXT("EAST ALCHEMY FORGE")   }, // 29
			{ 4, 3, 4, ERoomKind::BanquetHall,    TEXT("ROYAL TAPESTRY HALL")  }, // 30
			{ 4, 4, 4, ERoomKind::ImperialHall,   TEXT("IMPERIAL BALLROOM")    }, // 31
			{ 4, 5, 4, ERoomKind::RoyalLibrary,   TEXT("EAST ROYAL ARCHIVES")  }, // 32
			{ 5, 3, 4, ERoomKind::GrandStairwell, TEXT("NE GRAND STAIRWELL")   }, // 33
			{ 5, 4, 4, ERoomKind::Gatehouse,      TEXT("NE GATEHOUSE")         }, // 34
			{ 5, 5, 4, ERoomKind::Bastion,        TEXT("NE BASTION")           }, // 35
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

	int32 RoomIdAtCell(int32 GX, int32 GY)
	{
		if (!HasCell(GX, GY))
		{
			return INDEX_NONE;
		}
		static const TArray<int32> Lookup = []()
		{
			TArray<int32> Grid;
			Grid.Init(INDEX_NONE, GridN * GridN);
			for (const FRoomSpec& R : Rooms())
			{
				Grid[R.GX * GridN + R.GY] = R.Id;
			}
			return Grid;
		}();
		return Lookup[GX * GridN + GY];
	}

	const TArray<FDoorway>& Doorways()
	{
		static const TArray<FDoorway> List = []()
		{
			TArray<FDoorway> Out;
			// 1. North-South passages piercing East-West partition walls (between GX and GX+1)
			for (int32 GX = 0; GX < GridN - 1; ++GX)
			{
				for (int32 GY = 0; GY < GridN; ++GY)
				{
					const int32 A = RoomIdAtCell(GX, GY);
					const int32 B = RoomIdAtCell(GX + 1, GY);
					if (A == INDEX_NONE || B == INDEX_NONE) { continue; }
					const FRoomSpec& RA = Room(A);
					const FRoomSpec& RB = Room(B);
					const float W0 = WallMinBetween(GX), W1 = WallMaxBetween(GX);
					const float MidY = (RA.Y0 + RA.Y1) * 0.5f;
					const bool bGrand = (GY == 1 || GY == 4 || (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Rotunda));
					const float HalfW = bGrand ? 3.0f : 2.3f;
					const float H = bGrand ? 5.2f : 4.6f;
					Out.Add({ false, W0, W1, MidY - HalfW, MidY + HalfW, H, A, B, bGrand });
				}
			}
			// 2. East-West passages piercing North-South partition walls (between GY and GY+1)
			for (int32 GX = 0; GX < GridN; ++GX)
			{
				for (int32 GY = 0; GY < GridN - 1; ++GY)
				{
					const int32 A = RoomIdAtCell(GX, GY);
					const int32 B = RoomIdAtCell(GX, GY + 1);
					if (A == INDEX_NONE || B == INDEX_NONE) { continue; }
					const FRoomSpec& RA = Room(A);
					const FRoomSpec& RB = Room(B);
					const float W0 = WallMinBetween(GY), W1 = WallMaxBetween(GY);
					const float MidX = (RA.X0 + RA.X1) * 0.5f;
					const bool bTwinPortals = Internal::IsTwinPortalHall(RA.Kind) || Internal::IsTwinPortalHall(RB.Kind);
					if (bTwinPortals)
					{
						Out.Add({ true, W0, W1, MidX - 6.5f, MidX - 2.5f, 4.6f, A, B, false });
						Out.Add({ true, W0, W1, MidX + 2.5f, MidX + 6.5f, 4.6f, A, B, false });
					}
					else
					{
						const bool bGrand = (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Rotunda)
							|| (RA.Kind == ERoomKind::Colonnade && RB.Kind == ERoomKind::Rotunda)
							|| (RA.Kind == ERoomKind::Rotunda && RB.Kind == ERoomKind::Colonnade);
						float CenterX = MidX;
						if (RA.Kind == ERoomKind::GrandStairwell || RB.Kind == ERoomKind::GrandStairwell)
						{
							CenterX = (GX == 0) ? -48.6f : 48.6f; // clear of the mezzanine landing at |X| in [58.2..62.6]!
						}
						const float HalfW = bGrand ? 3.0f : 2.3f;
						const float H = bGrand ? 5.2f : 4.6f;
						Out.Add({ true, W0, W1, CenterX - HalfW, CenterX + HalfW, H, A, B, bGrand });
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
			// Four symmetrical monumental stone staircases (one per quarter: SW, NW, SE, NE) rising toward Floor 2!
			auto AddStair = [&](int32 GX, int32 GY, bool bClimbNorth, bool bGateAtHighY)
			{
				const FRoomSpec& R = Room(RoomIdAtCell(GX, GY));
				const float MY = float(R.Center().Y);
				const float Sgn = bClimbNorth ? 1.f : -1.f;
				const float LandX0 = bClimbNorth ? 58.2f : R.X0;
				const float LandX1 = bClimbNorth ? R.X1 : -58.2f;
				const float GateY = bGateAtHighY ? (MY + 3.7f) : (MY - 3.7f);
				Out.Add({ R.Id, bClimbNorth, Sgn * 51.6f, Sgn * 58.2f, MY - 2.0f, MY + 2.0f, BaseZ, BaseZ + 3.30f, 18,
					LandX0, LandX1, MY - 4.0f, MY + 4.0f, GateY, bGateAtHighY });
			};
			AddStair(0, 2, false, false); // Part 1 SW Grand Stairwell
			AddStair(5, 2, true,  false); // Part 2 NW Grand Stairwell
			AddStair(0, 3, false, true);  // Part 3 SE Grand Stairwell
			AddStair(5, 3, true,  true);  // Part 4 NE Grand Stairwell
			return Out;
		}();
		return List;
	}

	const TArray<FSealedGate>& SealedGates()
	{
		static const TArray<FSealedGate> List = []()
		{
			TArray<FSealedGate> Out;
			// Four monumental fortified outer fortress gatehouses (SW, NW, SE, NE)!
			Out.Add({ EWallSide::SouthOuter, float(Room(RoomIdAtCell(0, 1)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(0, 1) });
			Out.Add({ EWallSide::NorthOuter, float(Room(RoomIdAtCell(5, 1)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(5, 1) });
			Out.Add({ EWallSide::SouthOuter, float(Room(RoomIdAtCell(0, 4)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(0, 4) });
			Out.Add({ EWallSide::NorthOuter, float(Room(RoomIdAtCell(5, 4)).Center().Y), 5.6f, 5.0f, true, RoomIdAtCell(5, 4) });
			return Out;
		}();
		return List;
	}

	const TArray<FOuterWindow>& OuterWindows()
	{
		static const TArray<FOuterWindow> List = []()
		{
			TArray<FOuterWindow> Out;
			auto AddAlong = [&](EWallSide Side, int32 RoomId, const TArray<float>& Centers, float HW = 0.90f)
			{
				for (const float C : Centers)
				{
					Out.Add({ Side, C, HW, BaseZ + 1.55f, BaseZ + 4.45f, RoomId });
				}
			};
			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				if (R.GX == 0)
				{
					if (R.Kind == ERoomKind::Gatehouse)           { AddAlong(EWallSide::SouthOuter, R.Id, { MY - 6.6f, MY + 6.6f }); }
					else if (R.Kind == ERoomKind::GrandStairwell) { AddAlong(EWallSide::SouthOuter, R.Id, { MY - 6.4f, MY + 6.4f }, 0.85f); }
					else                                          { AddAlong(EWallSide::SouthOuter, R.Id, { MY - 5.2f, MY, MY + 5.2f }); }
				}
				if (R.GX == GridN - 1)
				{
					if (R.Kind == ERoomKind::Gatehouse)           { AddAlong(EWallSide::NorthOuter, R.Id, { MY - 6.6f, MY + 6.6f }); }
					else if (R.Kind == ERoomKind::GrandStairwell) { AddAlong(EWallSide::NorthOuter, R.Id, { MY - 6.4f, MY + 6.4f }, 0.85f); }
					else                                          { AddAlong(EWallSide::NorthOuter, R.Id, { MY - 5.2f, MY, MY + 5.2f }); }
				}
				if (R.GY == 0)
				{
					if (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary) { AddAlong(EWallSide::WestOuter, R.Id, { MX - 7.0f, MX - 2.4f, MX + 2.4f, MX + 7.0f }, 0.95f); }
					else if (R.Kind == ERoomKind::Bastion)                                  { AddAlong(EWallSide::WestOuter, R.Id, { MX - 4.4f, MX, MX + 4.4f }, 0.85f); }
					else                                                                    { AddAlong(EWallSide::WestOuter, R.Id, { MX - 6.2f, MX, MX + 6.2f }, 0.90f); }
				}
				if (R.GY == GridN - 1)
				{
					if (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary) { AddAlong(EWallSide::EastOuter, R.Id, { MX - 7.0f, MX - 2.4f, MX + 2.4f, MX + 7.0f }, 0.95f); }
					else if (R.Kind == ERoomKind::Bastion)                                  { AddAlong(EWallSide::EastOuter, R.Id, { MX - 4.4f, MX, MX + 4.4f }, 0.85f); }
					else                                                                    { AddAlong(EWallSide::EastOuter, R.Id, { MX - 6.2f, MX, MX + 6.2f }, 0.90f); }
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
					const float ApproachX = (R.GX == 0) ? -48.6f : 48.6f;
					for (const float DY : { -5.4f, 5.4f }) { P.Add({ FVector2D(ApproachX, MY + DY), 0.62f, false, R.Id }); }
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
			const float TZ = BaseZ + 2.65f;

			// Exact safety guard: NEVER mount a wall torch inside any doorway, outer window, or sealed gate opening!
			auto IsClearOfOpenings = [](float X, float Y) -> bool
			{
				constexpr float Margin = 0.55f;
				for (const FDoorway& D : Doorways())
				{
					if (D.ContainsXY(X, Y, Margin)) { return false; }
				}
				for (const FOuterWindow& W : OuterWindows())
				{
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
					const bool bAlongY = (G.Side == EWallSide::SouthOuter || G.Side == EWallSide::NorthOuter);
					const float WallCoord = (G.Side == EWallSide::SouthOuter) ? BandMin[0] : BandMax[GridN - 1];
					const float Fixed = bAlongY ? X : Y;
					const float Along = bAlongY ? Y : X;
					if (FMath::Abs(Fixed - WallCoord) < 0.8f && FMath::Abs(Along - G.CenterAlong) < G.Width * 0.5f + Margin)
					{
						return false;
					}
				}
				return true;
			};

			auto Add = [&](float X, float Y, float NX, float NY, int32 RoomId, float Z = -1.f)
			{
				if (Z < 0.f && !IsClearOfOpenings(X, Y))
				{
					return;
				}
				T.Add({ FVector(X, Y, Z > 0.f ? Z : TZ), FVector2D(NX, NY).GetSafeNormal(), RoomId });
			};

			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
				if (R.Kind == ERoomKind::Bastion)
				{
					// 4 torches mounted around the massive central stone pier + 4 between outer windows
					Add(MX + 2.38f, MY,  1.f,  0.f, R.Id);
					Add(MX - 2.38f, MY, -1.f,  0.f, R.Id);
					Add(MX, MY + 2.38f,  0.f,  1.f, R.Id);
					Add(MX, MY - 2.38f,  0.f, -1.f, R.Id);
					const float Sx = (R.GX == 0) ? R.X0 : R.X1;
					const float SxN = (R.GX == 0) ? 1.f : -1.f;
					Add(Sx, MY - 2.6f, SxN, 0.f, R.Id);
					Add(Sx, MY + 2.6f, SxN, 0.f, R.Id);
					const float Sy = (R.GY == 0) ? R.Y0 : R.Y1;
					const float SyN = (R.GY == 0) ? 1.f : -1.f;
					Add(MX - 2.2f, Sy, 0.f, SyN, R.Id);
					Add(MX + 2.2f, Sy, 0.f, SyN, R.Id);
				}
				else if (R.Kind == ERoomKind::GrandStairwell)
				{
					const float OuterX = (R.GX == 0) ? R.X0 : R.X1;
					const float OuterN = (R.GX == 0) ? 1.f : -1.f;
					const float InnerX = (R.GX == 0) ? R.X1 : R.X0;
					const float InnerN = -OuterN;
					const float MZ = BaseZ + 3.30f + 2.05f;
					Add(OuterX, MY - 2.6f, OuterN, 0.f, R.Id, MZ);
					Add(OuterX, MY + 2.6f, OuterN, 0.f, R.Id, MZ);
					Add(InnerX, MY - 4.4f, InnerN, 0.f, R.Id);
					Add(InnerX, MY + 4.4f, InnerN, 0.f, R.Id);
					Add(MX, R.Y0, 0.f,  1.f, R.Id);
					Add(MX, R.Y1, 0.f, -1.f, R.Id);
				}
				else
				{
					// South & North walls: flank the central arch cleanly
					Add(R.X0, MY - 4.4f,  1.f, 0.f, R.Id);
					Add(R.X0, MY + 4.4f,  1.f, 0.f, R.Id);
					Add(R.X1, MY - 4.4f, -1.f, 0.f, R.Id);
					Add(R.X1, MY + 4.4f, -1.f, 0.f, R.Id);

					// West & East walls: check if adjacent cell shares twin portals -> place on solid center/outer piers!
					const int32 WestNb = RoomIdAtCell(R.GX, R.GY - 1);
					const int32 EastNb = RoomIdAtCell(R.GX, R.GY + 1);
					const bool bWestTwin = WestNb != INDEX_NONE && (Internal::IsTwinPortalHall(R.Kind) || Internal::IsTwinPortalHall(Room(WestNb).Kind));
					const bool bEastTwin = EastNb != INDEX_NONE && (Internal::IsTwinPortalHall(R.Kind) || Internal::IsTwinPortalHall(Room(EastNb).Kind));

					if (bWestTwin)
					{
						Add(MX - 8.0f, R.Y0, 0.f, 1.f, R.Id);
						Add(MX,        R.Y0, 0.f, 1.f, R.Id);
						Add(MX + 8.0f, R.Y0, 0.f, 1.f, R.Id);
					}
					else if (R.GY == 0 && (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary))
					{
						Add(MX - 4.7f, R.Y0, 0.f, 1.f, R.Id);
						Add(MX,        R.Y0, 0.f, 1.f, R.Id);
						Add(MX + 4.7f, R.Y0, 0.f, 1.f, R.Id);
					}
					else
					{
						Add(MX - 4.4f, R.Y0, 0.f, 1.f, R.Id);
						Add(MX + 4.4f, R.Y0, 0.f, 1.f, R.Id);
					}

					if (bEastTwin)
					{
						Add(MX - 8.0f, R.Y1, 0.f, -1.f, R.Id);
						Add(MX,        R.Y1, 0.f, -1.f, R.Id);
						Add(MX + 8.0f, R.Y1, 0.f, -1.f, R.Id);
					}
					else if (R.GY == GridN - 1 && (R.Kind == ERoomKind::Cloister || R.Kind == ERoomKind::RoyalLibrary))
					{
						Add(MX - 4.7f, R.Y1, 0.f, -1.f, R.Id);
						Add(MX,        R.Y1, 0.f, -1.f, R.Id);
						Add(MX + 4.7f, R.Y1, 0.f, -1.f, R.Id);
					}
					else
					{
						Add(MX - 4.4f, R.Y1, 0.f, -1.f, R.Id);
						Add(MX + 4.4f, R.Y1, 0.f, -1.f, R.Id);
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
				switch (R.Kind)
				{
				case ERoomKind::Gatehouse:
				{
					const float GX = (R.GX == 0) ? (R.X0 + 2.8f) : (R.X1 - 2.8f);
					B.Add({ FVector(GX, MY - 4.2f, BaseZ), R.Id });
					B.Add({ FVector(GX, MY + 4.2f, BaseZ), R.Id });
					break;
				}
				case ERoomKind::GrandStairwell:
				{
					const float FootX = (R.GX == 0) ? -50.6f : 50.6f;
					B.Add({ FVector(FootX, MY - 3.2f, BaseZ), R.Id });
					B.Add({ FVector(FootX, MY + 3.2f, BaseZ), R.Id });
					break;
				}
				case ERoomKind::GreatHall:
					for (const float DX : { -6.0f, 6.0f })
					{
						for (const float DY : { -3.3f, 3.3f }) { B.Add({ FVector(MX + DX, MY + DY, BaseZ), R.Id }); }
					}
					break;
				case ERoomKind::Colonnade:
					B.Add({ FVector(MX, MY - 3.5f, BaseZ), R.Id });
					B.Add({ FVector(MX, MY + 3.5f, BaseZ), R.Id });
					break;
				case ERoomKind::Rotunda:
					for (const float DX : { -3.2f, 3.2f })
					{
						for (const float DY : { -3.2f, 3.2f }) { B.Add({ FVector(MX + DX, MY + DY, BaseZ), R.Id }); }
					}
					break;
				case ERoomKind::ThroneHall:
				case ERoomKind::ImperialHall:
					B.Add({ FVector(MX - 6.0f, MY - 3.4f, BaseZ), R.Id });
					B.Add({ FVector(MX - 6.0f, MY + 3.4f, BaseZ), R.Id });
					B.Add({ FVector(MX + 4.6f, MY - 4.6f, BaseZ), R.Id });
					B.Add({ FVector(MX + 4.6f, MY + 4.6f, BaseZ), R.Id });
					break;
				case ERoomKind::Chapel:
					B.Add({ FVector(MX + 4.8f, MY - 3.2f, BaseZ), R.Id });
					B.Add({ FVector(MX + 4.8f, MY + 3.2f, BaseZ), R.Id });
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
			const float Z = BaseZ + 3.70f;
			const FLinearColor WarmGold(1.f, 0.70f, 0.36f);
			const FLinearColor DeepAmber(1.f, 0.62f, 0.28f);
			const FLinearColor HearthGlow(1.f, 0.56f, 0.22f);

			for (const FRoomSpec& R : Rooms())
			{
				const float MX = float(R.Center().X), MY = float(R.Center().Y);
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
					L.Add({ FVector(LandX, MY, BaseZ + 3.30f + 2.0f), 95.f, 16.f, DeepAmber, R.Id });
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

	float InteriorWalkableAreaM2()
	{
		float Sum = 0.f;
		for (const FRoomSpec& R : Rooms()) { Sum += R.AreaM2(); }
		for (const FDoorway& D : Doorways()) { Sum += D.Width() * (D.WallMax - D.WallMin); }
		return Sum;
	}

	int32 RoomAt(float X, float Y)
	{
		for (const FRoomSpec& R : Rooms())
		{
			if (R.Contains(X, Y)) { return R.Id; }
		}
		return INDEX_NONE;
	}

	float DistanceInsideCastle(float X, float Y)
	{
		return FMath::Min(FMath::Min(X - BandMin[0], BandMax[GridN - 1] - X), FMath::Min(Y - BandMin[0], BandMax[GridN - 1] - Y));
	}

	bool IsWalkableXY(float X, float Y)
	{
		if (RoomAt(X, Y) != INDEX_NONE) { return true; }
		for (const FDoorway& D : Doorways())
		{
			if (D.ContainsXY(X, Y)) { return true; }
		}
		return false;
	}

	float FloorHeightAt(float X, float Y, float FeetZ)
	{
		for (const FGrandStairSpec& S : GrandStairs())
		{
			if (X >= S.LandX0 - 0.1f && X <= S.LandX1 + 0.1f && Y >= S.LandY0 - 0.1f && Y <= S.LandY1 + 0.1f)
			{
				if (FeetZ >= S.StartZ + 1.5f) { return S.LandingZ; }
			}
			const float LoX = FMath::Min(S.StartX, S.EndX);
			const float HiX = FMath::Max(S.StartX, S.EndX);
			if (X >= LoX && X <= HiX && Y >= S.Y0 - 0.1f && Y <= S.Y1 + 0.1f)
			{
				const float T = FMath::Clamp((X - S.StartX) / (S.EndX - S.StartX), 0.f, 1.f);
				return FMath::Lerp(S.StartZ, S.LandingZ, T);
			}
		}
		// Grand Throne Hall (Room 13) & Imperial Ballroom (Room 31) elevated central ceremonial daises
		for (const int32 DaisRoom : { RoomIdAtCell(4, 1), RoomIdAtCell(4, 4) })
		{
			const FVector2D C = Room(DaisRoom).Center();
			if (X >= C.X - 3.0f && X <= C.X + 3.0f && Y >= C.Y - 3.0f && Y <= C.Y + 3.0f)
			{
				return BaseZ + 0.48f;
			}
		}
		return BaseZ;
	}
}
