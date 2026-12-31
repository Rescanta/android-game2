#include "World/BigCastleLayout.h"

namespace BigCastleLayout
{
	namespace
	{
		FOpening Door(float Center, float HalfWidth, float TopZ, float BottomZ = 0.f)
		{
			FOpening O;
			O.Center = Center;
			O.HalfWidth = HalfWidth;
			O.BottomZ = BottomZ;
			O.TopZ = TopZ;
			O.bPointedArch = true;
			return O;
		}

		FOpening Portcullis(float Center, float HalfWidth = 2.3f, float TopZ = 4.6f, float BottomZ = 0.f)
		{
			FOpening O = Door(Center, HalfWidth, TopZ, BottomZ);
			O.bPortcullis = true;
			return O;
		}

		FOpening Slit(float Center, float BottomZ = 2.0f, float TopZ = 3.9f, float HalfWidth = 0.30f)
		{
			FOpening O;
			O.Center = Center;
			O.HalfWidth = HalfWidth;
			O.BottomZ = BottomZ;
			O.TopZ = TopZ;
			O.bPointedArch = true;
			O.bArrowSlit = true;
			return O;
		}

		TArray<FRoom> BuildRooms()
		{
			TArray<FRoom> R;
			// North Grand Gothic Spine spanning the full 120 m East-West axis (split logically by Q1 / Q2).
			R.Add({ TEXT("Q1 - GRAND GOTHIC GALLERY (WEST)"), EQuarter::Q1_SouthWest, InMinX, 0.f, -14.5f, InMaxY, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q2 - GRAND GOTHIC GALLERY (EAST)"), EQuarter::Q2_SouthEast, 0.f, InMaxX, -14.5f, InMaxY, FloorZ, GrandCeilingZ });

			// Quarter 1 (Southwest: X in [-60, 0], Y in [-60, 0], 3,600 m^2).
			R.Add({ TEXT("Q1 - LOWER GRANARY VAULT"), EQuarter::Q1_SouthWest, InMinX, -30.5f, -35.5f, -15.5f, SunkenFloorZ, VaultCeilingZ + 0.55f });
			R.Add({ TEXT("Q1 - WATCHMAN'S GUARDHOUSE"), EQuarter::Q1_SouthWest, -29.5f, -0.5f, -35.5f, -15.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q1 - DUNGEON CELL BLOCK"), EQuarter::Q1_SouthWest, InMinX, -32.5f, InMinY, -36.5f, FloorZ, VaultCeilingZ });
			R.Add({ TEXT("Q1 - GARRISON GUARDROOM"), EQuarter::Q1_SouthWest, -31.5f, -16.5f, InMinY, -36.5f, FloorZ, VaultCeilingZ });
			R.Add({ TEXT("Q1 - VAULTED CELLAR"), EQuarter::Q1_SouthWest, -15.5f, -0.5f, InMinY, -36.5f, FloorZ, VaultCeilingZ });
			{
				const FVector2D C = SWBastionCenter();
				R.Add({ TEXT("Q1 - SW BASTION TOWER"), EQuarter::Q1_SouthWest, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, FloorZ, GrandCeilingZ, true, TowerRadiusIn });
			}

			// Quarter 2 (Southeast: X in [0, +60], Y in [-60, 0], 3,600 m^2).
			R.Add({ TEXT("Q2 - GREAT WAR HALL"), EQuarter::Q2_SouthEast, 0.5f, 29.5f, -35.5f, -15.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q2 - ROYAL COUNCIL CHAMBER"), EQuarter::Q2_SouthEast, 30.5f, InMaxX, -35.5f, -15.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q2 - SUNKEN CISTERN"), EQuarter::Q2_SouthEast, 0.5f, 29.5f, InMinY, -36.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q2 - LIBRARY ARCHIVE"), EQuarter::Q2_SouthEast, 30.5f, 45.5f, InMinY, -36.5f, FloorZ, VaultCeilingZ + 0.45f });
			R.Add({ TEXT("Q2 - EAST ARMORY"), EQuarter::Q2_SouthEast, 46.5f, InMaxX, InMinY, -36.5f, FloorZ, VaultCeilingZ });
			{
				const FVector2D C = SEBastionCenter();
				R.Add({ TEXT("Q2 - SE BASTION TOWER"), EQuarter::Q2_SouthEast, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, FloorZ, GrandCeilingZ, true, TowerRadiusIn });
			}

			// Quarter 3 (Northwest: X in [-60, 0], Y in [0, +60], 3,600 m^2).
			R.Add({ TEXT("Q3 - MASTER CARPENTER'S WORKSHOP"), EQuarter::Q3_NorthWest, InMinX, -30.5f, 0.f, 19.5f, FloorZ, VaultCeilingZ + 0.35f });
			R.Add({ TEXT("Q3 - KNIGHT'S ROTUNDA"), EQuarter::Q3_NorthWest, -29.5f, Q3InMaxX, 0.f, 19.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q3 - MIDNIGHT CLOISTER COURTYARD"), EQuarter::Q3_NorthWest, InMinX, -24.5f, 20.5f, 39.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q3 - INNER GARRISON HALL"), EQuarter::Q3_NorthWest, -23.5f, Q3InMaxX, 20.5f, 39.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q3 - NORTH BARRACKS QUARTERS"), EQuarter::Q3_NorthWest, InMinX, -34.5f, 40.5f, Q3InMaxY, FloorZ, VaultCeilingZ });
			R.Add({ TEXT("Q3 - SOVEREIGN'S THRONE HALL"), EQuarter::Q3_NorthWest, -33.5f, Q3InMaxX, 40.5f, Q3InMaxY, FloorZ, GrandCeilingZ });
			{
				const FVector2D C = NWBastionCenter();
				R.Add({ TEXT("Q3 - NW BASTION TOWER"), EQuarter::Q3_NorthWest, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, FloorZ, GrandCeilingZ, true, TowerRadiusIn });
			}

			// Quarter 4 (Northeast: X in [0, +60], Y in [0, +60], 3,600 m^2 -> completes the full 14,400 m^2 Floor 1!).
			R.Add({ TEXT("Q4 - GRAND FORGE & FOUNDRY"), EQuarter::Q4_NorthEast, 0.f, 30.0f, 0.f, 19.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q4 - ROYAL WINE CELLAR"), EQuarter::Q4_NorthEast, 31.0f, InMaxX, 0.f, 19.5f, FloorZ, VaultCeilingZ });
			R.Add({ TEXT("Q4 - SUNKEN GRAND UNDERCROFT"), EQuarter::Q4_NorthEast, 0.f, 32.0f, 20.5f, 39.5f, SunkenFloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q4 - ROYAL TREASURY GALLERY"), EQuarter::Q4_NorthEast, 33.0f, InMaxX, 20.5f, 39.5f, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q4 - ROYAL WAR ROOM"), EQuarter::Q4_NorthEast, 0.f, 33.0f, 40.5f, Q3InMaxY, FloorZ, GrandCeilingZ });
			R.Add({ TEXT("Q4 - NE KEEP GUARDROOM"), EQuarter::Q4_NorthEast, 34.0f, InMaxX, 40.5f, Q3InMaxY, FloorZ, VaultCeilingZ });
			{
				const FVector2D C = NEBastionCenter();
				R.Add({ TEXT("Q4 - NE BASTION TOWER"), EQuarter::Q4_NorthEast, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, FloorZ, GrandCeilingZ, true, TowerRadiusIn });
			}

			// =========================================================================
			// FLOOR 2 - QUARTER 1 & QUARTER 2 (South Half: X in [-60, +60], Y in [-60, 0], Z = 6.0..12.0 m = 7,200 m^2!)
			// =========================================================================
			R.Add({ TEXT("F2 Q1 - UPPER GOTHIC GALLERY (WEST)"), EQuarter::Q1_SouthWest, InMinX, 0.f, -14.5f, InMaxY, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q2 - UPPER GOTHIC GALLERY (EAST)"), EQuarter::Q2_SouthEast, 0.f, InMaxX, -14.5f, InMaxY, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q1 - KNIGHTS' BANQUET HALL"), EQuarter::Q1_SouthWest, InMinX, -30.5f, -35.5f, -15.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q1 - GRAND STAIR HALL"), EQuarter::Q1_SouthWest, -29.5f, -0.5f, -35.5f, -15.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q1 - CASTELLAN'S SOLAR"), EQuarter::Q1_SouthWest, InMinX, -32.5f, InMinY, -36.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q1 - ROYAL CARTOGRAPHY ROOM"), EQuarter::Q1_SouthWest, -31.5f, -16.5f, InMinY, -36.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q1 - UPPER ARMORY GALLERY"), EQuarter::Q1_SouthWest, -15.5f, -0.5f, InMinY, -36.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			{
				const FVector2D C = SWBastionCenter();
				R.Add({ TEXT("F2 Q1 - SW BASTION UPPER TOWER"), EQuarter::Q1_SouthWest, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, Floor2Z, Floor2GrandCeilingZ, true, TowerRadiusIn, 2 });
			}
			// Floor 2 - Quarter 2 (Southeast: X in [0, +60], Y in [-60, 0], +3,600 m^2 -> 7,200 m^2 on Floor 2!).
			R.Add({ TEXT("F2 Q2 - ROYAL BALLROOM"), EQuarter::Q2_SouthEast, 0.5f, 29.5f, -35.5f, -15.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q2 - HIGH ROYAL LIBRARY"), EQuarter::Q2_SouthEast, 30.5f, InMaxX, -35.5f, -15.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q2 - ARCHERY & GUARD GALLERY"), EQuarter::Q2_SouthEast, 0.5f, 29.5f, InMinY, -36.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q2 - CHANCELLOR'S TREASURY"), EQuarter::Q2_SouthEast, 30.5f, 45.5f, InMinY, -36.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q2 - EAST CAPTAIN'S QUARTERS"), EQuarter::Q2_SouthEast, 46.5f, InMaxX, InMinY, -36.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			{
				const FVector2D C = SEBastionCenter();
				R.Add({ TEXT("F2 Q2 - SE BASTION UPPER TOWER"), EQuarter::Q2_SouthEast, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, Floor2Z, Floor2GrandCeilingZ, true, TowerRadiusIn, 2 });
			}
			// Floor 2 - Quarter 3 (Northwest: X in [-60, 0], Y in [0, +60], +3,600 m^2).
			R.Add({ TEXT("F2 Q3 - ROYAL TAPESTRY HALL"), EQuarter::Q3_NorthWest, InMinX, -30.5f, 0.f, 19.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q3 - UPPER KNIGHTS' ROTUNDA"), EQuarter::Q3_NorthWest, -29.5f, Q3InMaxX, 0.f, 19.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q3 - UPPER CLOISTER SKYWALK"), EQuarter::Q3_NorthWest, InMinX, -24.5f, 20.5f, 39.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q3 - HERALDS' HALL & HEARTH"), EQuarter::Q3_NorthWest, -23.5f, Q3InMaxX, 20.5f, 39.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q3 - ROYAL GUEST CHAMBERS"), EQuarter::Q3_NorthWest, InMinX, -34.5f, 40.5f, Q3InMaxY, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q3 - UPPER CROWN HALL"), EQuarter::Q3_NorthWest, -33.5f, Q3InMaxX, 40.5f, Q3InMaxY, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			{
				const FVector2D C = NWBastionCenter();
				R.Add({ TEXT("F2 Q3 - NW BASTION UPPER TOWER"), EQuarter::Q3_NorthWest, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, Floor2Z, Floor2GrandCeilingZ, true, TowerRadiusIn, 2 });
			}
			// Floor 2 - Quarter 4 (Northeast: X in [0, +60], Y in [0, +60], +3,600 m^2 -> COMPLETE 14,400 m^2 Floor 2!).
			R.Add({ TEXT("F2 Q4 - UPPER ARMORSMITH'S GALLERY"), EQuarter::Q4_NorthEast, 0.f, 30.0f, 0.f, 19.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q4 - UPPER STEWARD'S PANTRY"), EQuarter::Q4_NorthEast, 31.0f, InMaxX, 0.f, 19.5f, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q4 - GRAND UPPER COLONNADE"), EQuarter::Q4_NorthEast, 0.f, 32.0f, 20.5f, 39.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q4 - ROYAL PORTRAIT GALLERY"), EQuarter::Q4_NorthEast, 33.0f, InMaxX, 20.5f, 39.5f, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q4 - HIGH COMMAND COUNCIL HALL"), EQuarter::Q4_NorthEast, 0.f, 33.0f, 40.5f, Q3InMaxY, Floor2Z, Floor2GrandCeilingZ, false, 0.f, 2 });
			R.Add({ TEXT("F2 Q4 - NE WATCH COMMAND"), EQuarter::Q4_NorthEast, 34.0f, InMaxX, 40.5f, Q3InMaxY, Floor2Z, Floor2VaultCeilingZ + 0.45f, false, 0.f, 2 });
			{
				const FVector2D C = NEBastionCenter();
				R.Add({ TEXT("F2 Q4 - NE BASTION UPPER TOWER"), EQuarter::Q4_NorthEast, C.X - TowerRadiusIn, C.X + TowerRadiusIn, C.Y - TowerRadiusIn, C.Y + TowerRadiusIn, Floor2Z, Floor2GrandCeilingZ, true, TowerRadiusIn, 2 });
			}
			return R;
		}

		TArray<FWallSpec> BuildWalls()
		{
			TArray<FWallSpec> W;

			// 0. West outer curtain wall spanning full 120 m of Q1 + Q3 (X in [-60.0, -58.5], Y in [-60.0, +60.0]).
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = MinX + OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = MinY;
				S.A1 = Q3MaxY;
				S.bMossy = true;
				S.Openings = {
					Door(-50.5f, 2.0f, 4.15f),              // SW Bastion Tower arch (Q1)
					Slit(-41.0f, 2.0f, 3.85f),              // Dungeon Cell Block
					Slit(-30.5f, 1.8f, 3.9f),               // Lower Granary Vault
					Slit(-25.5f, 1.8f, 3.9f),               // Lower Granary Vault
					Slit(-20.5f, 1.8f, 3.9f),               // Lower Granary Vault
					Slit(-8.0f, 1.6f, 4.85f, 0.42f),        // Grand Gothic Gallery West lancet
					Slit(6.5f, 2.0f, 3.9f),                 // Q3 Master Carpenter's Workshop
					Slit(13.5f, 2.0f, 3.9f),                // Q3 Master Carpenter's Workshop
					Slit(26.5f, 1.8f, 4.3f),                // Q3 Midnight Cloister West gallery
					Slit(33.5f, 1.8f, 4.3f),                // Q3 Midnight Cloister West gallery
					Slit(43.5f, 2.0f, 3.85f),               // Q3 North Barracks Quarters
					Door(50.5f, 2.0f, 4.15f),               // NW Bastion Tower arch (Q3)
				};
				W.Add(MoveTemp(S));
			}

			// 1. East outer curtain wall spanning full 120 m of Q2 + Q4 (X in [+58.5, +60.0], Y in [-60.0, +60.0]).
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = MaxX - OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = MinY;
				S.A1 = Q3MaxY;
				S.bMossy = true;
				S.Openings = {
					Door(-50.5f, 2.0f, 4.15f),              // SE Bastion Tower arch (Q2)
					Slit(-41.0f, 2.0f, 3.85f),              // East Armory
					Slit(-27.5f, 1.75f, 4.85f, 0.42f),      // Royal Council Chamber triple Gothic lancet (south)
					Slit(-25.5f, 1.75f, 5.15f, 0.48f),      // Royal Council Chamber triple Gothic lancet (center)
					Slit(-23.5f, 1.75f, 4.85f, 0.42f),      // Royal Council Chamber triple Gothic lancet (north)
					Slit(-8.0f, 1.6f, 4.85f, 0.42f),        // Grand Gothic Gallery East lancet
					Slit(6.5f, 2.0f, 3.9f),                 // Q4 Royal Wine Cellar
					Slit(13.5f, 2.0f, 3.9f),                // Q4 Royal Wine Cellar
					Slit(26.5f, 1.8f, 4.4f),                // Q4 Royal Treasury Gallery
					Slit(33.5f, 1.8f, 4.4f),                // Q4 Royal Treasury Gallery
					Slit(43.5f, 2.0f, 3.85f),               // Q4 NE Keep Guardroom
					Door(50.5f, 2.0f, 4.15f),               // NE Bastion Tower arch (Q4)
				};
				W.Add(MoveTemp(S));
			}

			// 2. South outer curtain wall (Y in [-60.0, -58.5], X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = MinY + OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Slit(-53.0f), Slit(-47.0f), Slit(-41.0f), Slit(-35.5f),
					Slit(-27.0f), Slit(-21.0f),
					Slit(-11.0f), Slit(-5.0f),
					Slit(7.0f), Slit(15.0f), Slit(23.0f),
					Slit(35.0f), Slit(41.5f),
					Slit(52.5f),
				};
				W.Add(MoveTemp(S));
			}

			// 3. Mid E-W seam wall at Y = -0.75 (Y in [-1.5, 0.0], X in [-58.5, +58.5]).
			//    ALL FOUR monumental Gothic portcullis gates are LIFTED OPEN linking South (Q1/Q2) to North (Q3/Q4)!
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = MaxY - OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(-45.0f, 2.4f, 4.6f),  // Q1 Spine <-> Q3 Occult Alchemy Lab
					Door(-15.0f, 2.5f, 4.7f),  // Q1 Spine <-> Q3 Knight's Rotunda
					Door(15.0f, 2.5f, 4.7f),   // Q2 Spine <-> Q4 Grand Forge & Foundry
					Door(45.0f, 2.4f, 4.6f),   // Q2 Spine <-> Q4 Haunted Wine Cellar
				};
				W.Add(MoveTemp(S));
			}

			// 4. Grand Spine South Partition (Y = -15.0, X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = -15.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(-44.0f, 2.4f, 4.5f),   // -> Q1 Ancient Crypt
					Door(-18.0f, 2.6f, 4.7f),   // -> Q1 Guardhouse
					Door(-5.5f, 2.2f, 4.5f),    // -> Q1 Guardhouse East
					Door(5.5f, 2.2f, 4.5f),     // -> Q2 Great War Hall West
					Door(18.0f, 2.6f, 4.7f),    // -> Q2 Great War Hall
					Door(44.0f, 2.4f, 4.5f),    // -> Q2 Shadow Chapel
				};
				W.Add(MoveTemp(S));
			}

			// 5. Middle/South Partition (Y = -36.0, X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = -36.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(-45.0f, 2.2f, 4.05f),  // Dungeon Cell Block <-> Ancient Crypt
					Door(-24.0f, 2.1f, 4.05f),  // Warden's Vault <-> Guardhouse
					Door(-8.0f, 2.0f, 3.95f),   // Vaulted Cellar <-> Guardhouse
					Door(15.0f, 2.6f, 4.55f),   // Sunken Cistern <-> Great War Hall
					Door(38.0f, 2.0f, 4.10f),   // Library Archive <-> Shadow Chapel
					Door(52.5f, 1.9f, 4.05f),   // East Armory <-> Shadow Chapel
				};
				W.Add(MoveTemp(S));
			}

			// ---- Secondary N-S Partitions: Middle Wing (Y in [-35.5, -15.5], zero overlap with E-W walls) ----

			// 6. X = -30.0: Ancient Crypt <-> Guardhouse.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = -35.5f;
				S.A1 = -15.5f;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-25.5f, 2.4f, 4.4f) };
				W.Add(MoveTemp(S));
			}

			// 7. X = 0.0: Quarter 1 <-> Quarter 2 Grand Triple Gothic Archway!
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 0.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = -35.5f;
				S.A1 = -15.5f;
				S.bMossy = true;
				S.Openings = {
					Door(-29.5f, 1.7f, 4.6f),
					Door(-25.5f, 1.7f, 4.8f),
					Door(-21.5f, 1.7f, 4.6f),
				};
				W.Add(MoveTemp(S));
			}

			// 8. X = +30.0: Great War Hall <-> Shadow Chapel.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = -35.5f;
				S.A1 = -15.5f;
				S.bMossy = false;
				S.bDarkStone = false;
				S.Openings = { Door(-25.5f, 2.6f, 4.7f) };
				W.Add(MoveTemp(S));
			}

			// ---- Secondary N-S Partitions: South Wing (Y in [-58.5, -36.5], zero overlap with E-W walls) ----

			// 9. X = -32.0: Dungeon Cell Block <-> Warden's Torture Vault.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -32.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.bMossy = true;
				S.Openings = { Door(-47.0f, 2.1f, 3.95f) };
				W.Add(MoveTemp(S));
			}

			// 10. X = -16.0: Warden's Torture Vault <-> Vaulted Cellar.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -16.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.0f, 2.0f, 3.95f) };
				W.Add(MoveTemp(S));
			}

			// 11. X = 0.0: Quarter 1 Vaulted Cellar <-> Quarter 2 Sunken Cistern (South Seam Crossing).
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 0.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.bMossy = true;
				S.Openings = { Door(-47.5f, 2.4f, 4.15f) };
				W.Add(MoveTemp(S));
			}

			// 12. X = +30.0: Sunken Cistern <-> Library Archive.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.bMossy = true;
				S.Openings = { Door(-47.5f, 2.2f, 4.15f) };
				W.Add(MoveTemp(S));
			}

			// 13. X = +46.0: Library Archive <-> East Armory.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 46.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.5f, 2.0f, 3.95f) };
				W.Add(MoveTemp(S));
			}

			// =========================================================================
			// QUARTER 3 (NORTHWEST: X in [-60, 0], Y in [0, +60]) WALLS — ZERO OVERLAP!
			// =========================================================================

			// 14. Full North Outer Curtain Wall spanning Q3 + Q4 (Y in [+58.5, +60.0], X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = Q3MaxY - OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Slit(-51.5f, 2.0f, 3.9f),               // Q3 Catacomb Ossuary
					Slit(-42.5f, 2.0f, 3.9f),               // Q3 Catacomb Ossuary
					Slit(-19.5f, 1.75f, 4.85f, 0.42f),      // Q3 Sovereign's Throne triple Gothic lancet (west)
					Slit(-17.5f, 1.75f, 5.15f, 0.48f),      // Q3 Sovereign's Throne triple Gothic lancet (center)
					Slit(-15.5f, 1.75f, 4.85f, 0.42f),      // Q3 Sovereign's Throne triple Gothic lancet (east)
					Slit(-7.5f, 1.85f, 4.35f),              // Q3 Throne Hall east bay
					Slit(8.5f, 1.9f, 4.35f),                // Q4 Royal War Room
					Slit(17.5f, 1.85f, 4.6f, 0.40f),        // Q4 Royal War Room tall command lancet
					Slit(40.5f, 2.0f, 3.9f),                // Q4 NE Keep Guardroom
					Slit(50.5f, 2.0f, 3.9f),                // Q4 NE Keep Guardroom
				};
				W.Add(MoveTemp(S));
			}

			// 15. Q3 <-> Q4 Central N-S Seam Wall (X in [-1.5, 0.0], Y in [0.0, +58.5]).
			//     ALL THREE monumental Gothic portcullises are LIFTED OPEN linking Quarter 3 and Quarter 4!
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = Q3InMaxY;
				S.bMossy = true;
				S.Openings = {
					Door(10.0f, 2.4f, 4.6f),  // Q3 Knight's Rotunda <-> Q4 Grand Forge & Foundry
					Door(30.0f, 2.5f, 4.6f),  // Q3 Executioner's Gauntlet <-> Q4 Abyssal Pillar Hall
					Door(49.5f, 2.4f, 4.6f),  // Q3 Sovereign's Throne Hall <-> Q4 Royal War Room
				};
				W.Add(MoveTemp(S));
			}

			// 16. Q3 E-W Partition at Y = +20.0 (X in [-58.5, -1.5]): Alchemy/Rotunda <-> Cloister/Gauntlet.
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 20.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = Q3InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(-44.5f, 2.4f, 4.5f),   // Alchemy Lab <-> Midnight Cloister
					Door(-15.5f, 2.6f, 4.7f),   // Knight's Rotunda <-> Executioner's Gauntlet
					Door(-6.5f, 1.9f, 4.3f),    // Rotunda East <-> Gauntlet East
				};
				W.Add(MoveTemp(S));
			}

			// 17. Q3 E-W Partition at Y = +40.0 (X in [-58.5, -1.5]): Cloister/Gauntlet <-> Ossuary/Throne Hall.
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 40.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = Q3InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(-46.5f, 2.3f, 4.2f),   // Midnight Cloister <-> Catacomb Ossuary
					Door(-17.5f, 2.8f, 4.8f),   // Executioner's Gauntlet <-> Sovereign's Throne Hall (axial!)
					Door(-6.5f, 1.9f, 4.3f),    // Gauntlet East <-> Throne Hall East
				};
				W.Add(MoveTemp(S));
			}

			// 18. Q3 N-S Partition at X = -30.0 (Y in [0.0, +19.5]): Alchemy Lab <-> Knight's Rotunda.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = 19.5f;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(10.0f, 2.5f, 4.5f) };
				W.Add(MoveTemp(S));
			}

			// 19. Q3 N-S Partition at X = -24.0 (Y in [+20.5, +39.5]): Midnight Cloister <-> Executioner's Gauntlet.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -24.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 20.5f;
				S.A1 = 39.5f;
				S.bMossy = true;
				S.Openings = { Door(30.0f, 2.5f, 4.6f) };
				W.Add(MoveTemp(S));
			}

			// 20. Q3 N-S Partition at X = -34.0 (Y in [+40.5, +58.5]): Catacomb Ossuary <-> Sovereign's Throne Hall.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -34.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 40.5f;
				S.A1 = Q3InMaxY;
				S.bMossy = false;
				S.bDarkStone = false;
				S.Openings = { Door(49.5f, 2.3f, 4.4f) };
				W.Add(MoveTemp(S));
			}

			// =========================================================================
			// QUARTER 4 (NORTHEAST: X in [0, +60], Y in [0, +60]) WALLS — ZERO OVERLAP!
			// =========================================================================

			// 21. Q4 E-W Partition at Y = +20.0 (X in [0.0, +58.5]): Foundry/Wine Cellar <-> Abyssal Hall/Reliquary.
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 20.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(15.0f, 2.5f, 4.6f),   // Grand Foundry <-> Sunken Abyssal Pillar Hall
					Door(45.0f, 2.3f, 4.2f),   // Haunted Wine Cellar <-> Inquisitor's Reliquary
				};
				W.Add(MoveTemp(S));
			}

			// 22. Q4 E-W Partition at Y = +40.0 (X in [0.0, +58.5]): Abyssal Hall/Reliquary <-> War Room/NE Keep.
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 40.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = InMaxX;
				S.bMossy = true;
				S.Openings = {
					Door(17.5f, 2.6f, 4.7f),   // Sunken Abyssal Pillar Hall <-> Royal War Room
					Door(45.0f, 2.3f, 4.3f),   // Inquisitor's Reliquary <-> NE Keep Guardroom
				};
				W.Add(MoveTemp(S));
			}

			// 23. Q4 N-S Partition at X = +30.5 (Y in [0.0, +19.5]): Grand Foundry <-> Haunted Wine Cellar.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 30.5f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = 19.5f;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(10.0f, 2.4f, 4.3f) };
				W.Add(MoveTemp(S));
			}

			// 24. Q4 N-S Partition at X = +32.5 (Y in [+20.5, +39.5]): Sunken Abyssal Pillar Hall <-> Inquisitor's Reliquary.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 32.5f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 20.5f;
				S.A1 = 39.5f;
				S.bMossy = true;
				S.Openings = { Door(30.0f, 2.5f, 4.5f) };
				W.Add(MoveTemp(S));
			}

			// 25. Q4 N-S Partition at X = +33.5 (Y in [+40.5, +58.5]): Royal War Room <-> NE Keep Guardroom.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 33.5f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 40.5f;
				S.A1 = Q3InMaxY;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(49.5f, 2.3f, 4.4f) };
				W.Add(MoveTemp(S));
			}

			// =========================================================================
			// FLOOR 2 - COMPLETE 4-QUARTER WALLS (X in [-60, +60], Y in [-60, +60], Z = 6.0..12.0 m)
			// =========================================================================
			// F2-0. West outer curtain wall spanning full 120 m of Floor 2 Q1 + Q3 (X in [-60.0, -58.5], Y in [-60.0, +60.0]).
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = MinX + OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = MinY;
				S.A1 = Q3MaxY;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-50.5f, 2.0f, Floor2Z + 4.15f, Floor2Z),           // Upper SW Bastion Watchtower arch
					Slit(-41.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),           // Castellan's Solar window
					Slit(-30.5f, Floor2Z + 1.6f, Floor2Z + 4.6f, 0.40f),    // Knights' Banquet Hall south lancet
					Slit(-20.5f, Floor2Z + 1.6f, Floor2Z + 4.6f, 0.40f),    // Knights' Banquet Hall north lancet
					Slit(-8.0f, Floor2Z + 1.6f, Floor2Z + 4.85f, 0.44f),    // Upper Gothic Gallery west lancet
					Slit(6.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),             // F2 Q3 Royal Tapestry Hall
					Slit(13.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),            // F2 Q3 Royal Tapestry Hall
					Slit(26.5f, Floor2Z + 1.8f, Floor2Z + 4.4f),            // F2 Q3 Upper Cloister West
					Slit(33.5f, Floor2Z + 1.8f, Floor2Z + 4.4f),            // F2 Q3 Upper Cloister West
					Slit(43.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),            // F2 Q3 Royal Guest Chambers
					Door(50.5f, 2.0f, Floor2Z + 4.15f, Floor2Z),            // Upper NW Bastion Watchtower arch
				};
				W.Add(MoveTemp(S));
			}

			// F2-0B. East outer curtain wall spanning full 120 m of Floor 2 Q2 + Q4 (X in [+58.5, +60.0], Y in [-60.0, +60.0]).
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = MaxX - OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = MinY;
				S.A1 = Q3MaxY;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-50.5f, 2.0f, Floor2Z + 4.15f, Floor2Z),           // Upper SE Bastion Watchtower arch
					Slit(-41.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),           // East Captain's Quarters window
					Slit(-27.5f, Floor2Z + 1.75f, Floor2Z + 4.85f, 0.42f),  // High Royal Library triple Gothic lancet (south)
					Slit(-25.5f, Floor2Z + 1.75f, Floor2Z + 5.15f, 0.48f),  // High Royal Library triple Gothic lancet (center)
					Slit(-23.5f, Floor2Z + 1.75f, Floor2Z + 4.85f, 0.42f),  // High Royal Library triple Gothic lancet (north)
					Slit(-8.0f, Floor2Z + 1.6f, Floor2Z + 4.85f, 0.44f),    // Upper Gothic Gallery east lancet
					Slit(6.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),             // F2 Q4 Upper Steward's Pantry
					Slit(13.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),            // F2 Q4 Upper Steward's Pantry
					Slit(26.5f, Floor2Z + 1.8f, Floor2Z + 4.4f),            // F2 Q4 Royal Portrait Gallery
					Slit(33.5f, Floor2Z + 1.8f, Floor2Z + 4.4f),            // F2 Q4 Royal Portrait Gallery
					Slit(43.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),            // F2 Q4 NE Watch Command
					Door(50.5f, 2.0f, Floor2Z + 4.15f, Floor2Z),            // Upper NE Bastion Watchtower arch
				};
				W.Add(MoveTemp(S));
			}

			// F2-1. South outer curtain wall spanning full 120 m of Floor 2 Q1 + Q2 (Y in [-60.0, -58.5], X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = MinY + OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Slit(-52.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(-44.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(-36.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(-27.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(-21.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(-11.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(-5.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(6.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(12.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(18.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(24.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(35.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(41.0f, Floor2Z + 1.8f, Floor2Z + 4.1f),
					Slit(52.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),
				};
				W.Add(MoveTemp(S));
			}

			// F2-2. Mid E-W Spine North Wall at Y = -0.75 (ALL 4 portcullises LIFTED into wide open Gothic archways to F2 Q3 & Q4!).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = MaxY - OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-45.0f, 2.4f, Floor2Z + 4.6f, Floor2Z), // F2 Q1 Spine <-> F2 Q3 Royal Tapestry Hall
					Door(-15.0f, 2.4f, Floor2Z + 4.6f, Floor2Z), // F2 Q1 Spine <-> F2 Q3 Upper Knights' Rotunda
					Door(15.0f, 2.4f, Floor2Z + 4.6f, Floor2Z),  // F2 Q2 Spine <-> F2 Q4 Upper Armorsmith's Gallery
					Door(45.0f, 2.4f, Floor2Z + 4.6f, Floor2Z),  // F2 Q2 Spine <-> F2 Q4 Upper Steward's Pantry
				};
				W.Add(MoveTemp(S));
			}

			// F2-3A. Floor 2 Q1 <-> Q2 Middle Partition at X = 0.0 (Y in [-35.5, -15.5]):
			//        Monumental Triple Gothic Archway connecting Grand Stair Hall <-> Royal Ballroom!
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 0.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = -35.5f;
				S.A1 = -15.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-29.8f, 1.75f, Floor2Z + 4.25f, Floor2Z),
					Door(-25.5f, 2.35f, Floor2Z + 4.75f, Floor2Z),
					Door(-21.2f, 1.75f, Floor2Z + 4.25f, Floor2Z),
				};
				W.Add(MoveTemp(S));
			}

			// F2-3B. Floor 2 Q1 <-> Q2 South Partition at X = 0.0 (Y in [-58.5, -36.5]):
			//        Open Gothic archway connecting Upper Armory Gallery <-> Archery & Guard Gallery!
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 0.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.5f, 2.2f, Floor2Z + 4.2f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-4. Upper Gothic Gallery South Wall at Y = -15.0 (spanning full 117 m X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = -15.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-44.0f, 2.5f, Floor2Z + 4.6f, Floor2Z), // -> F2 Q1 Knights' Banquet Hall
					Door(-15.0f, 2.7f, Floor2Z + 4.7f, Floor2Z), // -> F2 Q1 Grand Stair Hall
					Door(15.0f, 2.7f, Floor2Z + 4.7f, Floor2Z),  // -> F2 Q2 Royal Ballroom
					Door(44.0f, 2.5f, Floor2Z + 4.6f, Floor2Z),  // -> F2 Q2 High Royal Library
				};
				W.Add(MoveTemp(S));
			}

			// F2-5. Floor 2 Q1 + Q2 Middle/South Divider Wall at Y = -36.0 (X in [-58.5, +58.5]):
			//       Clear of BOTH open stairwell wells (Q1: [-16.0..-9.8], Q2: [6.0..12.2])!
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = -36.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = {
					Door(-45.0f, 2.2f, Floor2Z + 4.2f, Floor2Z), // Castellan's Solar <-> Banquet Hall
					Door(-24.0f, 2.2f, Floor2Z + 4.2f, Floor2Z), // Cartography Room <-> Grand Stair Hall
					Door(-5.0f, 2.2f, Floor2Z + 4.2f, Floor2Z),  // Upper Armory <-> Grand Stair Hall (east of Q1 stairwell!)
					Door(16.0f, 2.3f, Floor2Z + 4.3f, Floor2Z),  // Archery Gallery <-> Royal Ballroom (east of Q2 stairwell!)
					Door(38.0f, 2.1f, Floor2Z + 4.2f, Floor2Z),  // Chancellor's Treasury <-> High Royal Library
					Door(52.5f, 2.0f, Floor2Z + 4.1f, Floor2Z),  // East Captain's Quarters <-> High Royal Library
				};
				W.Add(MoveTemp(S));
			}

			// F2-6. Floor 2 Q1 N-S Partition at X = -30.0 (Y in [-35.5, -15.5]): Banquet Hall <-> Grand Stair Hall.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = -35.5f;
				S.A1 = -15.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = { Door(-25.5f, 2.6f, Floor2Z + 4.7f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-7. Floor 2 Q1 N-S Partition at X = -32.0 (Y in [-58.5, -36.5]): Castellan's Solar <-> Royal Cartography Room.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -32.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.5f, 2.1f, Floor2Z + 4.1f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-8. Floor 2 Q1 N-S Partition at X = -16.0 (Y in [-58.5, -36.5]): Royal Cartography Room <-> Upper Armory Gallery.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -16.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.5f, 2.1f, Floor2Z + 4.1f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-9. Floor 2 Q2 N-S Partition at X = +30.0 (Y in [-35.5, -15.5]): Royal Ballroom <-> High Royal Library.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = -35.5f;
				S.A1 = -15.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = { Door(-25.5f, 2.6f, Floor2Z + 4.7f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-10. Floor 2 Q2 N-S Partition at X = +30.0 (Y in [-58.5, -36.5]): Archery Gallery <-> Chancellor's Treasury.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.5f, 2.1f, Floor2Z + 4.1f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-11. Floor 2 Q2 N-S Partition at X = +46.0 (Y in [-58.5, -36.5]): Chancellor's Treasury <-> East Captain's Quarters.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 46.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinY;
				S.A1 = -36.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(-47.5f, 2.1f, Floor2Z + 4.1f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-12. Floor 2 North Outer Curtain Wall spanning full 120 m of F2 Q3 + Q4 (Y in [+58.5, +60.0], X in [-58.5, +58.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = Q3MaxY - OuterWallT * 0.5f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Slit(-51.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),            // F2 Q3 Royal Guest Chambers
					Slit(-42.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),            // F2 Q3 Royal Guest Chambers
					Slit(-19.5f, Floor2Z + 1.75f, Floor2Z + 4.85f, 0.42f),   // F2 Q3 Upper Crown Hall triple Gothic lancet (west)
					Slit(-17.5f, Floor2Z + 1.75f, Floor2Z + 5.15f, 0.48f),   // F2 Q3 Upper Crown Hall triple Gothic lancet (center)
					Slit(-15.5f, Floor2Z + 1.75f, Floor2Z + 4.85f, 0.42f),   // F2 Q3 Upper Crown Hall triple Gothic lancet (east)
					Slit(8.5f, Floor2Z + 1.8f, Floor2Z + 4.4f, 0.40f),       // F2 Q4 High Command Council Hall
					Slit(16.5f, Floor2Z + 1.8f, Floor2Z + 4.4f, 0.40f),      // F2 Q4 High Command Council Hall
					Slit(40.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),             // F2 Q4 NE Watch Command
					Slit(50.5f, Floor2Z + 1.8f, Floor2Z + 4.1f),             // F2 Q4 NE Watch Command
				};
				W.Add(MoveTemp(S));
			}

			// F2-13. Floor 2 Q3 <-> Q4 Central N-S Divider Wall (X in [-1.5, 0.0], Y in [0.0, +58.5]): 3 open Gothic archways!
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -0.75f;
				S.HalfThick = OuterWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = Q3InMaxY;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(10.0f, 2.5f, Floor2Z + 4.6f, Floor2Z), // Upper Knights' Rotunda <-> Upper Armorsmith's Gallery
					Door(30.0f, 2.5f, Floor2Z + 4.6f, Floor2Z), // Heralds' Hall <-> Grand Upper Colonnade
					Door(49.5f, 2.5f, Floor2Z + 4.6f, Floor2Z), // Upper Crown Hall <-> High Command Council Hall
				};
				W.Add(MoveTemp(S));
			}

			// F2-14. Floor 2 Q3 E-W Partition at Y = +20.0 (X in [-58.5, -1.5]).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 20.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = Q3InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-44.5f, 2.4f, Floor2Z + 4.5f, Floor2Z), // Tapestry Hall <-> Upper Cloister Skywalk
					Door(-15.5f, 2.6f, Floor2Z + 4.7f, Floor2Z), // Upper Rotunda <-> Heralds' Hall
				};
				W.Add(MoveTemp(S));
			}

			// F2-15. Floor 2 Q3 E-W Partition at Y = +40.0 (X in [-58.5, -1.5], clear of Q3 stairwell [-28.0..-21.8]!).
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 40.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = InMinX;
				S.A1 = Q3InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(-46.5f, 2.3f, Floor2Z + 4.2f, Floor2Z), // Upper Cloister <-> Royal Guest Chambers
					Door(-17.5f, 2.8f, Floor2Z + 4.8f, Floor2Z), // Heralds' Hall <-> Upper Crown Hall (axial!)
				};
				W.Add(MoveTemp(S));
			}

			// F2-16..18. Floor 2 Q3 N-S Partitions.
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -30.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = 19.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(10.0f, 2.3f, Floor2Z + 4.2f, Floor2Z) };
				W.Add(MoveTemp(S));
			}
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -24.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 20.5f;
				S.A1 = 39.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = { Door(30.0f, 2.4f, Floor2Z + 4.5f, Floor2Z) };
				W.Add(MoveTemp(S));
			}
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = -34.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 40.5f;
				S.A1 = Q3InMaxY;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(49.5f, 2.2f, Floor2Z + 4.3f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			// F2-19..23. Floor 2 Q4 E-W & N-S Partitions.
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 20.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(15.0f, 2.5f, Floor2Z + 4.6f, Floor2Z), // Upper Armorsmith's Gallery <-> Grand Upper Colonnade
					Door(45.0f, 2.3f, Floor2Z + 4.2f, Floor2Z), // Upper Steward's Pantry <-> Royal Portrait Gallery
				};
				W.Add(MoveTemp(S));
			}
			{
				FWallSpec S;
				S.bAlongX = true;
				S.Fixed = 40.0f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = InMaxX;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = {
					Door(17.5f, 2.6f, Floor2Z + 4.7f, Floor2Z), // Grand Upper Colonnade <-> High Command Council Hall (east of Q4 stairwell!)
					Door(45.0f, 2.3f, Floor2Z + 4.3f, Floor2Z), // Royal Portrait Gallery <-> NE Watch Command
				};
				W.Add(MoveTemp(S));
			}
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 30.5f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 0.0f;
				S.A1 = 19.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(10.0f, 2.4f, Floor2Z + 4.3f, Floor2Z) };
				W.Add(MoveTemp(S));
			}
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 32.5f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 20.5f;
				S.A1 = 39.5f;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = true;
				S.Openings = { Door(30.0f, 2.5f, Floor2Z + 4.5f, Floor2Z) };
				W.Add(MoveTemp(S));
			}
			{
				FWallSpec S;
				S.bAlongX = false;
				S.Fixed = 33.5f;
				S.HalfThick = InnerWallT * 0.5f;
				S.A0 = 40.5f;
				S.A1 = Q3InMaxY;
				S.Z0 = Floor2Z;
				S.Z1 = Floor2TopZ;
				S.bMossy = false;
				S.bDarkStone = true;
				S.Openings = { Door(49.5f, 2.3f, Floor2Z + 4.4f, Floor2Z) };
				W.Add(MoveTemp(S));
			}

			return W;
		}

		TArray<FStairFlight> BuildStairs()
		{
			TArray<FStairFlight> S;

			// 1-3. Broad stone steps descending into Quarter 1's sunken Lower Granary Vault (-0.6 m).
			S.Add({ FVector2D(-44.0f, -17.3f), FVector2D(-44.0f, -15.5f), SunkenFloorZ, FloorZ, 2.4f, 3, false, false });
			S.Add({ FVector2D(-45.0f, -33.7f), FVector2D(-45.0f, -35.5f), SunkenFloorZ, FloorZ, 2.2f, 3, false, false });
			S.Add({ FVector2D(-32.3f, -25.5f), FVector2D(-30.5f, -25.5f), SunkenFloorZ, FloorZ, 2.4f, 3, false, false });

			// 4. Broad ceremonial steps ascending to Quarter 2's Royal Council Chamber Dais (+0.6 m).
			S.Add({ FVector2D(51.2f, -25.5f), FVector2D(53.0f, -25.5f), FloorZ, CouncilDaisZ, 4.4f, 3, false, false });

			// 5-6. Quarter 1 Guardhouse Grand Dog-Leg Switchback Staircase -> Guard Overlook Balcony (+2.8 m) -> OPEN Floor 2 Q1 (+6.0 m)!
			//      Lands flush at X = -9.8, Y = -34.45, Z = 6.0 m inside F2 Q1 Grand Stair Hall!
			S.Add({ FVector2D(-10.5f, -32.3f), FVector2D(-15.7f, -32.3f), FloorZ, 2.8f, 1.0f, 12, true, false });
			S.Add({ FVector2D(-15.7f, -34.45f), FVector2D(-9.8f, -34.45f), 2.8f, Floor2Z, 0.95f, 14, true, true });

			// 7-8. Quarter 2 Great War Hall Grand Dog-Leg Switchback Staircase -> War Hall Balcony (+2.8 m) -> OPEN Floor 2 Q2 (+6.0 m)!
			//      Lands flush at X = +12.2, Y = -34.45, Z = 6.0 m inside F2 Q2 Royal Ballroom!
			S.Add({ FVector2D(11.5f, -32.3f), FVector2D(6.3f, -32.3f), FloorZ, 2.8f, 1.0f, 12, true, false });
			S.Add({ FVector2D(6.3f, -34.45f), FVector2D(12.2f, -34.45f), 2.8f, Floor2Z, 0.95f, 14, true, true });

			// 9. Quarter 3 Sovereign's Throne Hall Ceremonial Dais Steps (Z = 0.0 -> +0.6 m, facing South at Y = 51.7..53.5).
			S.Add({ FVector2D(-17.5f, 51.7f), FVector2D(-17.5f, 53.5f), FloorZ, ThroneDaisZ, 4.8f, 3, false, false });

			// 10-11. Quarter 3 Sovereign's Throne Hall Grand Dog-Leg Switchback Staircase -> Royal Balcony (+2.8 m) -> OPEN Floor 2 Q3 (+6.0 m)!
			//        Lands flush at X = -21.8, Y = +41.55, Z = 6.0 m inside F2 Q3 Upper Crown Hall!
			S.Add({ FVector2D(-22.5f, 43.7f), FVector2D(-27.7f, 43.7f), FloorZ, 2.8f, 1.0f, 12, true, false });
			S.Add({ FVector2D(-27.7f, 41.55f), FVector2D(-21.8f, 41.55f), 2.8f, Floor2Z, 0.95f, 14, true, true });

			// 12-15. Quarter 4 Sunken Grand Undercroft (-0.6 m) 4 broad cardinal entrance stairs!
			S.Add({ FVector2D(1.8f, 30.0f), FVector2D(0.0f, 30.0f), SunkenFloorZ, FloorZ, 2.5f, 3, false, false });
			S.Add({ FVector2D(15.0f, 22.3f), FVector2D(15.0f, 20.5f), SunkenFloorZ, FloorZ, 2.5f, 3, false, false });
			S.Add({ FVector2D(17.5f, 37.7f), FVector2D(17.5f, 39.5f), SunkenFloorZ, FloorZ, 2.6f, 3, false, false });
			S.Add({ FVector2D(30.2f, 30.0f), FVector2D(32.0f, 30.0f), SunkenFloorZ, FloorZ, 2.5f, 3, false, false });

			// 16-17. Quarter 4 Royal War Room Grand Dog-Leg Switchback Staircase -> Command Balcony (+2.8 m) -> OPEN Floor 2 Q4 (+6.0 m)!
			//        Lands flush at X = +12.2, Y = +41.55, Z = 6.0 m inside F2 Q4 High Command Council Hall!
			S.Add({ FVector2D(11.5f, 43.7f), FVector2D(6.3f, 43.7f), FloorZ, 2.8f, 1.0f, 12, true, false });
			S.Add({ FVector2D(6.3f, 41.55f), FVector2D(12.2f, 41.55f), 2.8f, Floor2Z, 0.95f, 14, true, true });

			// 18. Floor 2 Quarter 3 Upper Crown Hall Dais Steps (Z = 6.0 -> 6.6 m, facing South at Y = 51.7..53.5).
			S.Add({ FVector2D(-17.5f, 51.7f), FVector2D(-17.5f, 53.5f), Floor2Z, Floor2CrownDaisZ, 4.8f, 3, false, false });

			return S;
		}

		TArray<FTorchSpec> BuildTorches()
		{
			TArray<FTorchSpec> T;
			uint32 NextSeed = 101;
			auto Sconce = [&](float X, float Y, float Z, float NX, float NY, float Intensity = 66.f, float Radius = 15.f)
			{
				FTorchSpec Spec;
				Spec.PosM = FVector(X + NX * 0.34f, Y + NY * 0.34f, Z);
				Spec.WallOut = FVector2D(NX, NY).GetSafeNormal();
				Spec.Kind = ETorchKind::WallSconce;
				Spec.LightIntensity = Intensity;
				Spec.LightRadiusM = Radius;
				Spec.FlameScale = 1.0f;
				Spec.Seed = NextSeed++;
				T.Add(Spec);
			};
			auto Brazier = [&](float X, float Y, float Z, float Intensity = 92.f, float Radius = 17.5f, float Scale = 1.45f)
			{
				FTorchSpec Spec;
				Spec.PosM = FVector(X, Y, Z + 1.25f);
				Spec.WallOut = FVector2D::ZeroVector;
				Spec.Kind = ETorchKind::Brazier;
				Spec.LightIntensity = Intensity;
				Spec.LightRadiusM = Radius;
				Spec.FlameScale = Scale;
				Spec.Seed = NextSeed++;
				T.Add(Spec);
			};
			auto Hearth = [&](float X, float Y, float Z, float Intensity = 115.f, float Radius = 19.f)
			{
				FTorchSpec Spec;
				Spec.PosM = FVector(X, Y, Z + 0.65f);
				Spec.WallOut = FVector2D::ZeroVector;
				Spec.Kind = ETorchKind::HearthFire;
				Spec.LightIntensity = Intensity;
				Spec.LightRadiusM = Radius;
				Spec.FlameScale = 1.85f;
				Spec.Seed = NextSeed++;
				T.Add(Spec);
			};
			auto Cage = [&](float X, float Y, float Z)
			{
				FTorchSpec Spec;
				Spec.PosM = FVector(X, Y, Z);
				Spec.WallOut = FVector2D::ZeroVector;
				Spec.Kind = ETorchKind::HangingCage;
				Spec.LightIntensity = 96.f;
				Spec.LightRadiusM = 17.f;
				Spec.FlameScale = 1.45f;
				Spec.Seed = NextSeed++;
				T.Add(Spec);
			};

			// ---- Grand Gothic Gallery (120 m East-West Spine, Y in [-14.5, -1.5]) ----
			// Flanking the 4 sealed North portcullis gates (Y = -1.5, facing South -Y).
			for (float PX : { -45.f, -15.f, 15.f, 45.f })
			{
				Sconce(PX - 3.1f, -1.5f, 2.65f, 0.f, -1.f, 74.f, 16.f);
				Sconce(PX + 3.1f, -1.5f, 2.65f, 0.f, -1.f, 74.f, 16.f);
			}
			// Along the South Spine wall (Y = -14.5, facing North +Y) between portals.
			for (float SX : { -52.f, -32.f, -12.8f, 12.8f, 32.f, 52.f }) // (beside the wall piers, every 10 m)
			{
				Sconce(SX, -14.5f, 2.65f, 0.f, 1.f, 70.f, 16.f);
			}
			// Central monumental iron brazier at the Q1/Q2 spine crossing (0, -8) + flanking west/east braziers.
			Brazier(0.f, -8.0f, FloorZ, 110.f, 19.f, 1.75f);
			Brazier(-30.f, -8.0f, FloorZ, 88.f, 17.f, 1.4f);
			Brazier(30.f, -8.0f, FloorZ, 88.f, 17.f, 1.4f);

			// ---- Q1: Dungeon Cell Block (Spawn area! Moody RTCW Escape lighting) ----
			Sconce(-49.5f, -43.0f, 2.45f, 0.f, -1.f, 76.f, 15.f); // north cell-row stone pier facing corridor
			Sconce(-39.5f, -43.0f, 2.45f, 0.f, -1.f, 76.f, 15.f);
			Sconce(-49.5f, -51.0f, 2.45f, 0.f, 1.f, 72.f, 14.5f); // south cell-row stone pier facing corridor
			Sconce(-39.5f, -51.0f, 2.45f, 0.f, 1.f, 72.f, 14.5f);
			Sconce(-58.5f, -46.8f, 2.45f, 1.f, 0.f, 64.f, 14.f);  // west bastion arch flank
			Sconce(-32.5f, -43.5f, 2.45f, -1.f, 0.f, 68.f, 14.5f); // east dungeon arch flank
			Sconce(-48.0f, -36.5f, 2.45f, 0.f, -1.f, 68.f, 14.5f); // flanking north doorway to Crypt
			Sconce(-42.0f, -36.5f, 2.45f, 0.f, -1.f, 68.f, 14.5f);
			Brazier(-53.5f, -47.0f, FloorZ, 78.f, 15.f, 1.25f);    // brazier near SW bastion archway

			// ---- Q1: SW Bastion Tower ----
			{
				const FVector2D C = SWBastionCenter();
				Cage(C.X, C.Y, 2.35f);
				Sconce(C.X + 4.34f, C.Y - 2.51f, 2.45f, -0.866f, 0.5f, 64.f, 14.f);
				Sconce(C.X + 4.34f, C.Y + 2.51f, 2.45f, -0.866f, -0.5f, 64.f, 14.f);
			}

			// ---- Q1: Garrison Guardroom ----
			Brazier(-24.0f, -47.5f, FloorZ, 95.f, 17.f, 1.55f);    // central guardroom brazier
			Sconce(-31.5f, -41.5f, 2.45f, 1.f, 0.f, 64.f, 14.5f);
			Sconce(-16.5f, -41.5f, 2.45f, -1.f, 0.f, 64.f, 14.5f);
			Sconce(-24.0f, -58.5f, 2.45f, 0.f, 1.f, 66.f, 14.5f);

			// ---- Q1: Vaulted Cellar & Storage ----
			Sconce(-15.5f, -43.0f, 2.45f, 1.f, 0.f, 62.f, 14.f);
			Sconce(-0.5f, -43.5f, 2.45f, -1.f, 0.f, 66.f, 15.f);   // flanking Q1/Q2 Cistern tunnel
			Sconce(-0.5f, -51.5f, 2.45f, -1.f, 0.f, 66.f, 15.f);
			Brazier(-8.0f, -54.5f, FloorZ, 78.f, 15.f, 1.25f);     // mysterious dark cellar alcove brazier

			// ---- Q1: Lower Granary Vault (sunken -0.6 m) ----
			Brazier(-51.5f, -20.5f, SunkenFloorZ, 86.f, 16.5f, 1.35f);
			Brazier(-36.5f, -20.5f, SunkenFloorZ, 86.f, 16.5f, 1.35f);
			Brazier(-51.5f, -30.5f, SunkenFloorZ, 86.f, 16.5f, 1.35f);
			Brazier(-36.5f, -30.5f, SunkenFloorZ, 86.f, 16.5f, 1.35f);
			Sconce(-58.5f, -28.0f, SunkenFloorZ + 2.5f, 1.f, 0.f, 66.f, 15.f);
			Sconce(-58.5f, -23.0f, SunkenFloorZ + 2.5f, 1.f, 0.f, 66.f, 15.f);
			Sconce(-30.5f, -21.5f, SunkenFloorZ + 2.5f, -1.f, 0.f, 64.f, 14.5f);
			Sconce(-30.5f, -29.5f, SunkenFloorZ + 2.5f, -1.f, 0.f, 64.f, 14.5f);

			// ---- Q1: Watchman's Guardhouse, Hearth & Grand Stairwell ----
			Hearth(-28.4f, -19.2f, FloorZ, 120.f, 19.f);           // blazing red-stone hearth on NW guard wall
			Brazier(-14.5f, -25.5f, FloorZ, 94.f, 17.5f, 1.45f);
			Sconce(-29.5f, -31.5f, 2.65f, 1.f, 0.f, 66.f, 15.f);
			Sconce(-0.5f, -17.5f, 2.65f, -1.f, 0.f, 70.f, 15.5f);  // flanking Triple Gothic Archway
			Sconce(-0.5f, -33.5f, 2.65f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-18.0f, -35.5f, 4.85f, 0.f, 1.f, 68.f, 15.f);   // Guard Overlook Balcony torch!
			Sconce(-12.0f, -15.5f, 2.65f, 0.f, -1.f, 68.f, 15.f);

			// ---- Q2: Great War Hall & Banquet Chamber ----
			Hearth(15.0f, -16.6f, FloorZ, 125.f, 20.f);            // colossal twin-mantle banquet hearth (north wall between +5.5 & +18? Wait: +18 is a doorway! Put hearth at X=+11.5 or +26.5!)
			// Wait: check wall 4 doorways: +5.5 (+3.3..+7.7) and +18.0 (+15.4..+20.6)!
			// Solid wall along Y=-15.5 is X in [+7.7..+15.4] (7.7 m!) and [+20.6..+29.5] (8.9 m!).
			// Let's fix the War Hall hearth to X = +25.0, Y = -16.6 (clean 8.9 m solid wall!).
			T.Last().PosM = FVector(25.0f, -16.5f, FloorZ + 0.65f);
			Brazier(8.0f, -25.5f, FloorZ, 96.f, 18.f, 1.5f);
			Brazier(22.0f, -25.5f, FloorZ, 96.f, 18.f, 1.5f);
			Sconce(0.5f, -17.5f, 2.65f, 1.f, 0.f, 70.f, 15.5f);    // East side of Triple Gothic Archway
			Sconce(0.5f, -33.5f, 2.65f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(29.5f, -21.5f, 2.65f, -1.f, 0.f, 72.f, 15.5f);  // flanking Shadow Chapel portal
			Sconce(29.5f, -29.5f, 2.65f, -1.f, 0.f, 72.f, 15.5f);
			Sconce(4.0f, -35.5f, 4.85f, 0.f, 1.f, 68.f, 15.f);     // War Hall Balcony torch!

			// ---- Q2: Sunken Cistern & Flooded Aqueduct Vault ----
			// Four dramatic braziers on mossy piers rising around the dark water & stone bridge!
			Brazier(9.0f, -43.0f, FloorZ, 92.f, 17.5f, 1.45f);
			Brazier(21.0f, -43.0f, FloorZ, 92.f, 17.5f, 1.45f);
			Brazier(9.0f, -52.0f, FloorZ, 92.f, 17.5f, 1.45f);
			Brazier(21.0f, -52.0f, FloorZ, 92.f, 17.5f, 1.45f);
			Sconce(0.5f, -43.5f, 2.55f, 1.f, 0.f, 66.f, 15.f);
			Sconce(29.5f, -43.5f, 2.55f, -1.f, 0.f, 66.f, 15.f);
			Sconce(11.0f, -58.5f, 2.55f, 0.f, 1.f, 68.f, 15.5f);
			Sconce(19.0f, -58.5f, 2.55f, 0.f, 1.f, 68.f, 15.5f);

			// ---- Q2: Royal Council Chamber ----
			Brazier(53.8f, -21.8f, CouncilDaisZ, 105.f, 18.f, 1.6f); // flanking council dais
			Brazier(53.8f, -29.2f, CouncilDaisZ, 105.f, 18.f, 1.6f);
			Brazier(42.0f, -25.5f, FloorZ, 92.f, 17.f, 1.45f);       // central chamber hearth brazier
			Sconce(30.5f, -21.5f, 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(30.5f, -29.5f, 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(38.0f, -15.5f, 2.75f, 0.f, -1.f, 66.f, 15.f);
			Sconce(50.5f, -15.5f, 2.75f, 0.f, -1.f, 66.f, 15.f);
			Sconce(45.5f, -35.5f, 2.75f, 0.f, 1.f, 66.f, 15.f);

			// ---- Q2: Library Archive ----
			Sconce(30.5f, -42.5f, 2.5f, 1.f, 0.f, 64.f, 14.5f);
			Sconce(45.5f, -42.5f, 2.5f, -1.f, 0.f, 64.f, 14.5f);
			Sconce(38.0f, -58.5f, 2.5f, 0.f, 1.f, 66.f, 14.5f);
			Brazier(38.0f, -47.5f, FloorZ, 84.f, 16.f, 1.3f);

			// ---- Q2: East Armory & SE Bastion Tower ----
			Sconce(46.5f, -43.0f, 2.45f, 1.f, 0.f, 66.f, 14.5f);
			Sconce(58.5f, -46.8f, 2.45f, -1.f, 0.f, 66.f, 14.5f);
			Brazier(52.5f, -47.5f, FloorZ, 84.f, 16.f, 1.35f);
			{
				const FVector2D C = SEBastionCenter();
				Cage(C.X, C.Y, 2.35f);
				Sconce(C.X - 4.34f, C.Y - 2.51f, 2.45f, 0.866f, 0.5f, 64.f, 14.f);
				Sconce(C.X - 4.34f, C.Y + 2.51f, 2.45f, 0.866f, -0.5f, 64.f, 14.f);
			}

			// =========================================================================
			// QUARTER 3 (NORTHWEST: X in [-60, 0], Y in [0, +60]) TORCHES & BRAZIERS
			// =========================================================================

			// ---- Q3: Master Carpenter's Workshop ----
			Brazier(-44.5f, 10.0f, FloorZ, 96.f, 17.5f, 1.5f);      // central workshop hearth brazier
			Brazier(-53.5f, 10.0f, FloorZ, 84.f, 16.f, 1.3f);
			Sconce(-49.0f, 0.0f, 2.55f, 0.f, 1.f, 68.f, 15.f);      // north side of lifted West portcullis
			Sconce(-41.0f, 0.0f, 2.55f, 0.f, 1.f, 68.f, 15.f);
			Sconce(-30.5f, 5.5f, 2.55f, -1.f, 0.f, 66.f, 14.5f);    // flanking Rotunda arch
			Sconce(-30.5f, 14.5f, 2.55f, -1.f, 0.f, 66.f, 14.5f);
			Sconce(-58.5f, 10.0f, 2.55f, 1.f, 0.f, 66.f, 14.5f);    // between west slits (6.5, 13.5)

			// ---- Q3: Knight's Rotunda ----
			Brazier(-15.5f, 10.0f, FloorZ, 118.f, 19.5f, 1.8f);     // monumental central Rotunda brazier!
			Sconce(-19.5f, 0.0f, 2.65f, 0.f, 1.f, 70.f, 15.5f);     // flanking lifted Center-West portcullis
			Sconce(-10.5f, 0.0f, 2.65f, 0.f, 1.f, 70.f, 15.5f);
			Sconce(-1.5f, 6.2f, 2.65f, -1.f, 0.f, 72.f, 16.f);      // flanking East Q4 portcullis #1 (Y=10)
			Sconce(-1.5f, 13.8f, 2.65f, -1.f, 0.f, 72.f, 16.f);
			Sconce(-29.5f, 5.5f, 2.65f, 1.f, 0.f, 66.f, 15.f);
			Sconce(-29.5f, 14.5f, 2.65f, 1.f, 0.f, 66.f, 15.f);

			// ---- Q3: Midnight Cloister Courtyard (Open-Sky Central Garden + 4-Sided Gothic Arcade!) ----
			Brazier(-41.5f, 30.0f, FloorZ, 112.f, 19.f, 1.75f);     // central midnight courtyard cauldron monument
			Brazier(-51.5f, 24.0f, FloorZ, 88.f, 16.5f, 1.35f);     // 4 cloister corner braziers
			Brazier(-31.5f, 24.0f, FloorZ, 88.f, 16.5f, 1.35f);
			Brazier(-51.5f, 36.0f, FloorZ, 88.f, 16.5f, 1.35f);
			Brazier(-31.5f, 36.0f, FloorZ, 88.f, 16.5f, 1.35f);
			Sconce(-58.5f, 30.0f, 2.65f, 1.f, 0.f, 68.f, 15.f);     // between west cloister slits (26.5, 33.5)
			Sconce(-24.5f, 25.5f, 2.65f, -1.f, 0.f, 68.f, 15.f);    // flanking Gauntlet arch
			Sconce(-24.5f, 34.5f, 2.65f, -1.f, 0.f, 68.f, 15.f);

			// ---- Q3: Inner Garrison Hall & Hearth ----
			Hearth(-22.4f, 24.5f, FloorZ, 120.f, 19.f);             // blazing red-stone hearth along West Gauntlet wall!
			Brazier(-12.5f, 30.0f, FloorZ, 94.f, 17.5f, 1.45f);
			Sconce(-1.5f, 26.2f, 2.65f, -1.f, 0.f, 72.f, 16.f);     // flanking East Q4 portcullis #2 (Y=30)
			Sconce(-1.5f, 33.8f, 2.65f, -1.f, 0.f, 72.f, 16.f);
			Sconce(-11.5f, 20.5f, 2.65f, 0.f, 1.f, 66.f, 15.f);
			Sconce(-11.5f, 39.5f, 2.65f, 0.f, -1.f, 66.f, 15.f);

			// ---- Q3: North Barracks Quarters & NW Bastion Tower ----
			Brazier(-46.5f, 49.5f, FloorZ, 88.f, 16.5f, 1.35f);
			Sconce(-58.5f, 46.8f, 2.45f, 1.f, 0.f, 66.f, 14.5f);    // flanking NW Bastion arch (Y=50.5)
			Sconce(-58.5f, 54.2f, 2.45f, 1.f, 0.f, 66.f, 14.5f);
			Sconce(-34.5f, 45.5f, 2.45f, -1.f, 0.f, 66.f, 14.5f);   // flanking Throne Hall doorway
			Sconce(-34.5f, 53.5f, 2.45f, -1.f, 0.f, 66.f, 14.5f);
			Sconce(-46.5f, 58.5f, 2.45f, 0.f, -1.f, 66.f, 14.5f);   // between North Ossuary slits (-51.5, -42.5)
			{
				const FVector2D C = NWBastionCenter();
				Cage(C.X, C.Y, 2.35f);
				Sconce(C.X + 4.34f, C.Y - 2.51f, 2.45f, -0.866f, 0.5f, 64.f, 14.f);
				Sconce(C.X + 4.34f, C.Y + 2.51f, 2.45f, -0.866f, -0.5f, 64.f, 14.f);
			}

			// ---- Q3: Sovereign's Throne Hall & Royal Balcony ----
			Brazier(-21.8f, 54.5f, ThroneDaisZ, 108.f, 18.5f, 1.6f); // flanking High Throne dais!
			Brazier(-13.2f, 54.5f, ThroneDaisZ, 108.f, 18.5f, 1.6f);
			Brazier(-17.5f, 47.0f, FloorZ, 94.f, 17.5f, 1.45f);      // central nave brazier
			Sconce(-1.5f, 45.7f, 2.75f, -1.f, 0.f, 72.f, 16.f);      // flanking East Q4 portcullis #3 (Y=49.5)
			Sconce(-1.5f, 53.3f, 2.75f, -1.f, 0.f, 72.f, 16.f);
			Sconce(-33.5f, 53.5f, 2.75f, 1.f, 0.f, 68.f, 15.f);
			Sconce(-30.0f, 40.5f, 4.85f, 0.f, 1.f, 68.f, 15.f);      // Royal Overlook Balcony torch!
			Sconce(-26.5f, 58.5f, 2.75f, 0.f, -1.f, 68.f, 15.f);

			// =========================================================================
			// QUARTER 4 (NORTHEAST: X in [0, +60], Y in [0, +60]) TORCHES, FORGE & BRAZIERS
			// =========================================================================

			// ---- Q4: Grand Forge & Foundry ----
			Hearth(15.0f, 8.6f, FloorZ, 128.f, 20.f);                // south face of central medieval forge furnace!
			Hearth(15.0f, 11.4f, FloorZ, 128.f, 20.f);               // north face of central medieval forge furnace!
			Brazier(6.5f, 10.0f, FloorZ, 90.f, 17.f, 1.4f);
			Brazier(23.5f, 10.0f, FloorZ, 90.f, 17.f, 1.4f);
			Sconce(10.5f, 0.0f, 2.65f, 0.f, 1.f, 70.f, 15.5f);       // north side of lifted East-Center portcullis
			Sconce(19.5f, 0.0f, 2.65f, 0.f, 1.f, 70.f, 15.5f);
			Sconce(0.0f, 6.2f, 2.65f, 1.f, 0.f, 68.f, 15.f);         // east side of lifted Rotunda portcullis
			Sconce(0.0f, 13.8f, 2.65f, 1.f, 0.f, 68.f, 15.f);

			// ---- Q4: Royal Wine Cellar ----
			Brazier(45.0f, 10.0f, FloorZ, 88.f, 16.5f, 1.35f);
			Sconce(41.0f, 0.0f, 2.45f, 0.f, 1.f, 66.f, 14.5f);       // flanking lifted Far-East portcullis
			Sconce(49.0f, 0.0f, 2.45f, 0.f, 1.f, 66.f, 14.5f);
			Sconce(31.0f, 5.5f, 2.45f, 1.f, 0.f, 64.f, 14.5f);
			Sconce(58.5f, 10.0f, 2.45f, -1.f, 0.f, 66.f, 14.5f);     // between east cellar slits (6.5, 13.5)

			// ---- Q4: Sunken Grand Undercroft (sunken -0.6 m) ----
			Brazier(8.0f, 25.0f, SunkenFloorZ, 92.f, 17.5f, 1.45f);
			Brazier(24.0f, 25.0f, SunkenFloorZ, 92.f, 17.5f, 1.45f);
			Brazier(8.0f, 35.0f, SunkenFloorZ, 92.f, 17.5f, 1.45f);
			Brazier(24.0f, 35.0f, SunkenFloorZ, 92.f, 17.5f, 1.45f);
			Sconce(0.0f, 25.5f, SunkenFloorZ + 2.6f, 1.f, 0.f, 68.f, 15.5f);
			Sconce(0.0f, 34.5f, SunkenFloorZ + 2.6f, 1.f, 0.f, 68.f, 15.5f);
			Sconce(32.0f, 25.5f, SunkenFloorZ + 2.6f, -1.f, 0.f, 68.f, 15.5f);

			// ---- Q4: Royal Treasury & Banner Gallery ----
			Brazier(45.5f, 30.0f, FloorZ, 94.f, 17.5f, 1.45f);
			Sconce(33.0f, 25.5f, 2.65f, 1.f, 0.f, 68.f, 15.f);
			Sconce(33.0f, 34.5f, 2.65f, 1.f, 0.f, 68.f, 15.f);
			Sconce(58.5f, 30.0f, 2.65f, -1.f, 0.f, 68.f, 15.f);      // between east reliquary slits (26.5, 33.5)
			Sconce(41.0f, 20.5f, 2.65f, 0.f, 1.f, 66.f, 15.f);
			Sconce(41.0f, 39.5f, 2.65f, 0.f, -1.f, 66.f, 15.f);

			// ---- Q4: Royal War Room & Command Strategy Hall ----
			Hearth(27.0f, 57.4f, FloorZ, 122.f, 19.5f);              // roaring Officer's Fireplace on north solid wall!
			Brazier(10.0f, 50.0f, FloorZ, 92.f, 17.5f, 1.4f);
			Brazier(24.0f, 50.0f, FloorZ, 92.f, 17.5f, 1.4f);
			Sconce(0.0f, 45.7f, 2.75f, 1.f, 0.f, 70.f, 15.5f);       // east side of lifted Throne/War Room portcullis
			Sconce(0.0f, 53.3f, 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(33.0f, 45.5f, 2.75f, -1.f, 0.f, 68.f, 15.f);
			Sconce(4.0f, 40.5f, 4.85f, 0.f, 1.f, 68.f, 15.f);        // Q4 Command Overlook Balcony torch!

			// ---- Q4: NE Keep Guardroom & NE Bastion Tower ----
			Brazier(46.0f, 49.5f, FloorZ, 88.f, 16.5f, 1.35f);
			Sconce(34.0f, 45.5f, 2.45f, 1.f, 0.f, 66.f, 14.5f);
			Sconce(58.5f, 46.8f, 2.45f, -1.f, 0.f, 66.f, 14.5f);     // flanking NE Bastion arch (Y=50.5)
			Sconce(58.5f, 54.2f, 2.45f, -1.f, 0.f, 66.f, 14.5f);
			Sconce(45.5f, 58.5f, 2.45f, 0.f, -1.f, 66.f, 14.5f);     // between North Keep slits (40.5, 50.5)
			{
				const FVector2D C = NEBastionCenter();
				Cage(C.X, C.Y, 2.35f);
				Sconce(C.X - 4.34f, C.Y - 2.51f, 2.45f, 0.866f, 0.5f, 64.f, 14.f);
				Sconce(C.X - 4.34f, C.Y + 2.51f, 2.45f, 0.866f, -0.5f, 64.f, 14.f);
			}

			// =========================================================================
			// FLOOR 2 - QUARTER 1 TORCHES, BRAZIERS, FIREPLACES & UPPER BASTION CAGE
			// =========================================================================
			// ---- F2 Q1: Upper Gothic Gallery (West) ----
			Brazier(-48.0f, -8.0f, Floor2Z, 96.f, 18.f, 1.5f);
			Brazier(-30.0f, -8.0f, Floor2Z, 96.f, 18.f, 1.5f);
			Brazier(-12.0f, -8.0f, Floor2Z, 96.f, 18.f, 1.5f);
			Sconce(-58.5f, -11.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(-58.5f, -4.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(-38.0f, -14.5f, Floor2Z + 2.75f, 0.f, 1.f, 70.f, 15.5f);
			Sconce(-21.0f, -14.5f, Floor2Z + 2.75f, 0.f, 1.f, 70.f, 15.5f);

			// ---- F2 Q1: Knights' Banquet Hall ----
			Hearth(-57.5f, -25.5f, Floor2Z, 128.f, 20.f);                   // roaring West Banquet Fireplace!
			Brazier(-51.5f, -19.5f, Floor2Z, 92.f, 17.5f, 1.4f);
			Brazier(-36.5f, -19.5f, Floor2Z, 92.f, 17.5f, 1.4f);
			Brazier(-51.5f, -31.5f, Floor2Z, 92.f, 17.5f, 1.4f);
			Brazier(-36.5f, -31.5f, Floor2Z, 92.f, 17.5f, 1.4f);
			Sconce(-30.5f, -21.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-30.5f, -29.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);

			// ---- F2 Q1: Grand Stair Hall & Portrait Gallery ----
			Brazier(-15.0f, -24.5f, Floor2Z, 102.f, 18.5f, 1.55f);          // central hall brazier
			Brazier(-9.0f, -31.5f, Floor2Z, 94.f, 17.5f, 1.40f);            // welcoming Floor 2 Q1 stair arrival brazier!
			Brazier(-5.0f, -21.5f, Floor2Z, 90.f, 17.f, 1.35f);
			Sconce(-29.5f, -21.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(-29.5f, -29.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(-0.5f, -17.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f); // flanking Q1<->Q2 Triple Arch
			Sconce(-0.5f, -33.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-12.5f, -35.5f, Floor2Z + 2.65f, 0.f, 1.f, 72.f, 16.f);  // right over Q1 stair arrival landing!

			// ---- F2 Q1: Castellan's Solar & Bedchamber ----
			Hearth(-33.5f, -43.0f, Floor2Z, 118.f, 19.f);                   // warm East chamber fireplace
			Brazier(-45.5f, -47.5f, Floor2Z, 90.f, 17.f, 1.38f);
			Sconce(-58.5f, -46.8f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);  // flanking Upper SW Bastion arch
			Sconce(-58.5f, -54.2f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(-48.5f, -36.5f, Floor2Z + 2.55f, 0.f, -1.f, 68.f, 15.f);

			// ---- F2 Q1: Royal Cartography & Map Room ----
			Brazier(-24.0f, -47.5f, Floor2Z, 96.f, 17.5f, 1.45f);
			Sconce(-31.5f, -44.2f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);  // (between door and bookcase)
			Sconce(-16.5f, -50.8f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			Sconce(-24.0f, -58.5f, Floor2Z + 2.55f, 0.f, 1.f, 68.f, 15.f);

			// ---- F2 Q1: Upper Armory & Shield Gallery ----
			Brazier(-8.0f, -52.0f, Floor2Z, 92.f, 17.f, 1.40f);
			Sconce(-15.5f, -43.0f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(-0.5f, -43.5f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			Sconce(-8.0f, -58.5f, Floor2Z + 2.55f, 0.f, 1.f, 68.f, 15.f);

			// ---- F2 Q1: SW Bastion Upper Watchtower ----
			{
				const FVector2D C = SWBastionCenter();
				Cage(C.X, C.Y, Floor2Z + 2.35f);
				Sconce(C.X + 4.34f, C.Y - 2.51f, Floor2Z + 2.45f, -0.866f, 0.5f, 66.f, 14.5f);
				Sconce(C.X + 4.34f, C.Y + 2.51f, Floor2Z + 2.45f, -0.866f, -0.5f, 66.f, 14.5f);
			}

			// =========================================================================
			// FLOOR 2 - QUARTER 2 TORCHES, BRAZIERS, FIREPLACE & UPPER SE BASTION CAGE
			// =========================================================================
			// ---- F2 Q2: Upper Gothic Gallery (East) ----
			Brazier(12.0f, -8.0f, Floor2Z, 96.f, 18.f, 1.5f);
			Brazier(30.0f, -8.0f, Floor2Z, 96.f, 18.f, 1.5f);
			Brazier(48.0f, -8.0f, Floor2Z, 96.f, 18.f, 1.5f);
			Sconce(21.0f, -14.5f, Floor2Z + 2.75f, 0.f, 1.f, 70.f, 15.5f);
			Sconce(38.0f, -14.5f, Floor2Z + 2.75f, 0.f, 1.f, 70.f, 15.5f);
			Sconce(58.5f, -11.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(58.5f, -4.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);

			// ---- F2 Q2: Royal Ballroom & Music Gallery ----
			Brazier(15.0f, -24.5f, Floor2Z, 106.f, 19.f, 1.58f);            // grand central ballroom brazier
			Brazier(13.0f, -31.5f, Floor2Z, 94.f, 17.5f, 1.40f);            // welcoming Floor 2 Q2 stair arrival brazier!
			Brazier(24.0f, -24.5f, Floor2Z, 96.f, 18.f, 1.45f);
			Sconce(0.5f, -17.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);   // east face of Q1<->Q2 Triple Arch
			Sconce(0.5f, -33.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(29.5f, -21.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f); // flanking High Royal Library arch
			Sconce(29.5f, -29.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(9.2f, -35.5f, Floor2Z + 2.65f, 0.f, 1.f, 72.f, 16.f);    // right over Q2 stair arrival landing!

			// ---- F2 Q2: High Royal Library & Scriptorium ----
			Brazier(36.5f, -19.5f, Floor2Z, 94.f, 17.5f, 1.42f);
			Brazier(51.5f, -19.5f, Floor2Z, 94.f, 17.5f, 1.42f);
			Brazier(36.5f, -31.5f, Floor2Z, 94.f, 17.5f, 1.42f);
			Brazier(51.5f, -31.5f, Floor2Z, 94.f, 17.5f, 1.42f);
			Sconce(30.5f, -21.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(30.5f, -29.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(58.5f, -20.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f); // flanking Triple Gothic Lancet
			Sconce(58.5f, -30.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);

			// ---- F2 Q2: Archery & Guard Training Gallery ----
			Hearth(7.0f, -37.5f, Floor2Z, 124.f, 19.5f);                    // roaring North-West gallery fireplace!
			Brazier(15.0f, -47.5f, Floor2Z, 98.f, 18.f, 1.48f);
			Brazier(24.0f, -47.5f, Floor2Z, 92.f, 17.5f, 1.38f);
			Sconce(0.5f, -43.5f, Floor2Z + 2.65f, 1.f, 0.f, 68.f, 15.f);
			Sconce(29.5f, -43.5f, Floor2Z + 2.65f, -1.f, 0.f, 68.f, 15.f);
			Sconce(15.0f, -58.5f, Floor2Z + 2.65f, 0.f, 1.f, 68.f, 15.f);

			// ---- F2 Q2: Chancellor's Treasury & Counting House ----
			Brazier(38.0f, -47.5f, Floor2Z, 94.f, 17.5f, 1.42f);
			Sconce(30.5f, -52.5f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(45.5f, -43.0f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			Sconce(38.0f, -58.5f, Floor2Z + 2.55f, 0.f, 1.f, 68.f, 15.f);

			// ---- F2 Q2: East Captain's Quarters & SE Bastion Upper Watchtower ----
			Brazier(52.5f, -47.5f, Floor2Z, 92.f, 17.f, 1.38f);
			Sconce(46.5f, -43.0f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(58.5f, -46.8f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);  // flanking Upper SE Bastion arch
			Sconce(58.5f, -54.2f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			{
				const FVector2D C = SEBastionCenter();
				Cage(C.X, C.Y, Floor2Z + 2.35f);
				Sconce(C.X - 4.34f, C.Y - 2.51f, Floor2Z + 2.45f, 0.866f, 0.5f, 66.f, 14.5f);
				Sconce(C.X - 4.34f, C.Y + 2.51f, Floor2Z + 2.45f, 0.866f, -0.5f, 66.f, 14.5f);
			}

			// =========================================================================
			// FLOOR 2 - QUARTER 3 TORCHES, BRAZIERS, FIREPLACE & UPPER NW BASTION CAGE
			// =========================================================================
			// ---- F2 Q3: Royal Tapestry Hall ----
			Brazier(-44.5f, 10.0f, Floor2Z, 94.f, 17.5f, 1.45f);
			Sconce(-58.5f, 10.0f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(-41.0f, 0.0f, Floor2Z + 2.55f, 0.f, 1.f, 68.f, 15.f);
			Sconce(-48.5f, 19.5f, Floor2Z + 2.55f, 0.f, -1.f, 68.f, 15.f);
			Sconce(-30.5f, 6.0f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);

			// ---- F2 Q3: Upper Knights' Rotunda ----
			Brazier(-15.5f, 10.0f, Floor2Z, 108.f, 19.f, 1.6f);
			Sconce(-29.5f, 14.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(-1.5f, 5.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-1.5f, 14.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-11.0f, 0.0f, Floor2Z + 2.75f, 0.f, 1.f, 70.f, 15.5f);

			// ---- F2 Q3: Upper Cloister Skywalk (4-sided open-sky gallery!) ----
			Brazier(-54.5f, 30.0f, Floor2Z, 90.f, 17.f, 1.38f);
			Brazier(-28.5f, 30.0f, Floor2Z, 90.f, 17.f, 1.38f);
			Sconce(-58.5f, 30.0f, Floor2Z + 2.75f, 1.f, 0.f, 68.f, 15.5f);
			Sconce(-41.5f, 20.5f, Floor2Z + 2.75f, 0.f, 1.f, 68.f, 15.5f);
			Sconce(-41.5f, 39.5f, Floor2Z + 2.75f, 0.f, -1.f, 68.f, 15.5f);
			Sconce(-24.5f, 25.5f, Floor2Z + 2.75f, -1.f, 0.f, 68.f, 15.5f);

			// ---- F2 Q3: Heralds' Hall & Hearth ----
			Hearth(-22.5f, 24.5f, Floor2Z, 122.f, 19.5f);                   // roaring West Heralds' Fireplace!
			Brazier(-12.5f, 30.0f, Floor2Z, 94.f, 17.5f, 1.42f);
			Sconce(-1.5f, 25.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-1.5f, 34.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-11.5f, 39.5f, Floor2Z + 2.75f, 0.f, -1.f, 68.f, 15.f);

			// ---- F2 Q3: Royal Guest Chambers & NW Bastion Upper Watchtower ----
			Brazier(-46.5f, 49.5f, Floor2Z, 90.f, 17.f, 1.38f);
			Sconce(-58.5f, 46.8f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(-58.5f, 54.2f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(-46.5f, 58.5f, Floor2Z + 2.55f, 0.f, -1.f, 68.f, 15.f);
			Sconce(-34.5f, 45.5f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			{
				const FVector2D C = NWBastionCenter();
				Cage(C.X, C.Y, Floor2Z + 2.35f);
				Sconce(C.X + 4.34f, C.Y - 2.51f, Floor2Z + 2.45f, -0.866f, 0.5f, 66.f, 14.5f);
				Sconce(C.X + 4.34f, C.Y + 2.51f, Floor2Z + 2.45f, -0.866f, -0.5f, 66.f, 14.5f);
			}

			// ---- F2 Q3: Upper Crown Hall ----
			Brazier(-23.0f, 54.5f, Floor2CrownDaisZ, 104.f, 18.5f, 1.55f);
			Brazier(-12.0f, 54.5f, Floor2CrownDaisZ, 104.f, 18.5f, 1.55f);
			Brazier(-20.8f, 44.5f, Floor2Z, 94.f, 17.5f, 1.40f);            // welcoming Q3 stair arrival brazier!
			Brazier(-8.5f, 48.0f, Floor2Z, 92.f, 17.5f, 1.38f);
			Sconce(-24.8f, 40.5f, Floor2Z + 2.65f, 0.f, 1.f, 72.f, 16.f);   // over Q3 stair arrival landing!
			Sconce(-1.5f, 45.7f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);
			Sconce(-1.5f, 53.3f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);

			// =========================================================================
			// FLOOR 2 - QUARTER 4 TORCHES, BRAZIERS, FIREPLACE & UPPER NE BASTION CAGE
			// =========================================================================
			// ---- F2 Q4: Upper Armorsmith's Gallery ----
			Hearth(15.0f, 8.2f, Floor2Z, 118.f, 19.f);                      // warm foundry flue hearth (south face)
			Brazier(7.5f, 14.5f, Floor2Z, 92.f, 17.5f, 1.40f);
			Brazier(22.5f, 14.5f, Floor2Z, 92.f, 17.5f, 1.40f);
			Sconce(0.0f, 5.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(0.0f, 14.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(30.0f, 5.5f, Floor2Z + 2.75f, -1.f, 0.f, 68.f, 15.f);

			// ---- F2 Q4: Upper Steward's Pantry ----
			Brazier(45.0f, 10.0f, Floor2Z, 90.f, 17.f, 1.38f);
			Sconce(31.0f, 14.5f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(58.5f, 10.0f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			Sconce(41.0f, 0.0f, Floor2Z + 2.55f, 0.f, 1.f, 68.f, 15.f);
			Sconce(49.0f, 19.5f, Floor2Z + 2.55f, 0.f, -1.f, 68.f, 15.f);

			// ---- F2 Q4: Grand Upper Colonnade ----
			Brazier(8.0f, 25.0f, Floor2Z, 94.f, 17.5f, 1.42f);
			Brazier(24.0f, 25.0f, Floor2Z, 94.f, 17.5f, 1.42f);
			Brazier(8.0f, 35.0f, Floor2Z, 94.f, 17.5f, 1.42f);
			Brazier(24.0f, 35.0f, Floor2Z, 94.f, 17.5f, 1.42f);
			Sconce(0.0f, 25.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(0.0f, 34.5f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(32.0f, 25.5f, Floor2Z + 2.75f, -1.f, 0.f, 70.f, 15.5f);

			// ---- F2 Q4: Royal Portrait & Banner Gallery ----
			Brazier(45.5f, 30.0f, Floor2Z, 96.f, 17.5f, 1.45f);
			Sconce(33.0f, 25.5f, Floor2Z + 2.75f, 1.f, 0.f, 68.f, 15.f);
			Sconce(33.0f, 34.5f, Floor2Z + 2.75f, 1.f, 0.f, 68.f, 15.f);
			Sconce(58.5f, 30.0f, Floor2Z + 2.75f, -1.f, 0.f, 68.f, 15.f);
			Sconce(41.0f, 20.5f, Floor2Z + 2.75f, 0.f, 1.f, 68.f, 15.f);
			Sconce(41.0f, 39.5f, Floor2Z + 2.75f, 0.f, -1.f, 68.f, 15.f);

			// ---- F2 Q4: High Command Council Hall ----
			Hearth(27.0f, 57.4f, Floor2Z, 124.f, 19.5f);                    // roaring North High Command Fireplace!
			Brazier(13.0f, 44.5f, Floor2Z, 94.f, 17.5f, 1.40f);             // welcoming Q4 stair arrival brazier!
			Brazier(24.0f, 50.0f, Floor2Z, 94.f, 17.5f, 1.42f);
			Sconce(9.2f, 40.5f, Floor2Z + 2.65f, 0.f, 1.f, 72.f, 16.f);     // over Q4 stair arrival landing!
			Sconce(0.0f, 45.7f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(0.0f, 53.3f, Floor2Z + 2.75f, 1.f, 0.f, 70.f, 15.5f);
			Sconce(33.0f, 45.5f, Floor2Z + 2.75f, -1.f, 0.f, 68.f, 15.f);

			// ---- F2 Q4: NE Watch Command & NE Bastion Upper Watchtower ----
			Brazier(46.0f, 49.5f, Floor2Z, 90.f, 17.f, 1.38f);
			Sconce(34.0f, 45.5f, Floor2Z + 2.55f, 1.f, 0.f, 68.f, 15.f);
			Sconce(58.5f, 46.8f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			Sconce(58.5f, 54.2f, Floor2Z + 2.55f, -1.f, 0.f, 68.f, 15.f);
			Sconce(45.5f, 58.5f, Floor2Z + 2.55f, 0.f, -1.f, 68.f, 15.f);
			{
				const FVector2D C = NEBastionCenter();
				Cage(C.X, C.Y, Floor2Z + 2.35f);
				Sconce(C.X - 4.34f, C.Y - 2.51f, Floor2Z + 2.45f, 0.866f, 0.5f, 66.f, 14.5f);
				Sconce(C.X - 4.34f, C.Y + 2.51f, Floor2Z + 2.45f, 0.866f, -0.5f, 66.f, 14.5f);
			}

			return T;
		}
	}

	const TArray<FRoom>& Rooms()
	{
		static const TArray<FRoom> Data = BuildRooms();
		return Data;
	}

	const TArray<FWallSpec>& Walls()
	{
		static const TArray<FWallSpec> Data = BuildWalls();
		return Data;
	}

	const TArray<FStairFlight>& Stairs()
	{
		static const TArray<FStairFlight> Data = BuildStairs();
		return Data;
	}

	const TArray<FTorchSpec>& Torches()
	{
		static const TArray<FTorchSpec> Data = BuildTorches();
		return Data;
	}

	const FRoom* RoomAt(const FVector& PosM)
	{
		const int32 TargetFloor = (PosM.Z >= 5.2f) ? 2 : 1;
		const FVector2D XY(PosM.X, PosM.Y);
		for (const FRoom& R : Rooms())
		{
			if (R.Floor == TargetFloor && R.Contains(XY))
			{
				return &R;
			}
		}
		return nullptr;
	}

	const FRoom* RoomAt(const FVector2D& XY)
	{
		return RoomAt(FVector(XY.X, XY.Y, 0.f));
	}

	FString RoomLabelAt(const FVector& PosM)
	{
		if (const FRoom* R = RoomAt(PosM))
		{
			return R->Name;
		}
		if (PosM.Z >= 5.2f)
		{
			if (PosM.Y >= 0.f)
			{
				return PosM.X < 0.f ? TEXT("F2 Q3 - BIG CASTLE (FLOOR 2)") : TEXT("F2 Q4 - BIG CASTLE (FLOOR 2)");
			}
			return PosM.X < 0.f ? TEXT("F2 Q1 - BIG CASTLE (FLOOR 2)") : TEXT("F2 Q2 - BIG CASTLE (FLOOR 2)");
		}
		if (PosM.Y >= 0.f)
		{
			return PosM.X < 0.f ? TEXT("Q3 - BIG CASTLE (FLOOR 1)") : TEXT("Q4 - BIG CASTLE (FLOOR 1)");
		}
		return PosM.X < 0.f ? TEXT("Q1 - BIG CASTLE (FLOOR 1)") : TEXT("Q2 - BIG CASTLE (FLOOR 1)");
	}

	FString RoomLabelAt(const FVector2D& XY)
	{
		return RoomLabelAt(FVector(XY.X, XY.Y, 0.f));
	}

	bool IsInsideFloor2(float X, float Y)
	{
		// Complete 120 x 120 m Floor 2 (all 4 quarters = 14,400 m^2 + all 4 Upper Corner Bastion Watchtowers)!
		return IsInsideCastle(X, Y);
	}

	bool IsInsideCastle(float X, float Y)
	{
		// Complete 120 x 120 m Floor 1 interior (all 4 quarters: X in [-58.5, +58.5], Y in [-58.5, +58.5])!
		if (X >= InMinX && X <= InMaxX && Y >= InMinY && Y <= Q3InMaxY)
		{
			return true;
		}
		const FVector2D P(X, Y);
		for (const FVector2D& C : { SWBastionCenter(), SEBastionCenter(), NWBastionCenter(), NEBastionCenter() })
		{
			if (FVector2D::DistSquared(P, C) <= FMath::Square(TowerRadiusIn))
			{
				return true;
			}
		}
		// Axis-aligned entry passages into all four corner Bastion Towers.
		if ((FMath::Abs(Y - (-50.5f)) <= 2.0f || FMath::Abs(Y - 50.5f) <= 2.0f)
			&& ((X >= -61.5f && X <= InMinX) || (X >= InMaxX && X <= 61.5f)))
		{
			return true;
		}
		return false;
	}

	bool IsOverCisternWater(float X, float Y)
	{
		// Cistern room interior: X in [0.5, 29.5], Y in [-58.5, -36.5].
		// Perimeter walkways are 4.5 m wide on all 4 sides, leaving basin X in [5.0, 25.0], Y in [-54.0, -41.0],
		// crossed centrally North-South by a 4.6 m wide arched stone bridge (X in [12.7, 17.3])
		// and East-West by a 4.0 m wide stone bridge (Y in [-49.5, -45.5]).
		if (X < 5.0f || X > 25.0f || Y < -54.0f || Y > -41.0f)
		{
			return false;
		}
		if (X >= 12.7f && X <= 17.3f)
		{
			return false; // N-S central stone bridge
		}
		if (Y >= -49.5f && Y <= -45.5f)
		{
			return false; // E-W cross bridge
		}
		return true;
	}

	float GroundZAt(float X, float Y)
	{
		// Sunken Lower Granary Vault in Quarter 1.
		if (X >= InMinX && X <= -30.5f && Y >= -35.5f && Y <= -15.5f)
		{
			return SunkenFloorZ;
		}
		// Sunken Grand Undercroft in Quarter 4.
		if (X >= 0.0f && X <= 32.0f && Y >= 20.5f && Y <= 39.5f)
		{
			return SunkenFloorZ;
		}
		// Raised Council Dais in Quarter 2's Royal Council Chamber.
		if (X >= 53.0f && X <= InMaxX && Y >= -32.0f && Y <= -19.0f)
		{
			return CouncilDaisZ;
		}
		// Raised Sovereign Throne Dais in Quarter 3's Throne Hall.
		if (X >= -24.0f && X <= -11.0f && Y >= 53.5f && Y <= Q3InMaxY)
		{
			return ThroneDaisZ;
		}
		// Sunken Cistern water basin bed.
		if (IsOverCisternWater(X, Y))
		{
			return CisternWaterZ;
		}
		return FloorZ;
	}

	float FloorZAt(const FVector& PosM)
	{
		float Best = GroundZAt(PosM.X, PosM.Y);
		// Elevated Guardhouse Overlook Balcony (Q1) and War Hall Balcony (Q2) at Z = 2.8 m.
		auto Offer = [&](float Z)
		{
			if (Z <= PosM.Z + 0.9f && Z > Best)
			{
				Best = Z;
			}
		};
		if (PosM.X >= -20.5f && PosM.X <= -15.5f && PosM.Y >= -35.5f && PosM.Y <= -31.3f)
		{
			Offer(2.8f);
		}
		// Complete Floor 2 walkable deck at Z = 6.0 m (everywhere inside Floor 2 except the 4 open stairwell wells & 2-storey Cloister sky well!).
		if (IsInsideFloor2(PosM.X, PosM.Y) && !IsInCloisterSkyWell(PosM.X, PosM.Y)
			&& !IsInQ1StairWell(PosM.X, PosM.Y) && !IsInQ2StairWell(PosM.X, PosM.Y)
			&& !IsInQ3StairWell(PosM.X, PosM.Y) && !IsInQ4StairWell(PosM.X, PosM.Y))
		{
			if (PosM.X >= -24.0f && PosM.X <= -11.0f && PosM.Y >= 53.5f && PosM.Y <= Q3InMaxY)
			{
				Offer(Floor2CrownDaisZ);
			}
			else
			{
				Offer(Floor2Z);
			}
		}
		if (PosM.X >= 1.5f && PosM.X <= 6.5f && PosM.Y >= -35.5f && PosM.Y <= -31.3f)
		{
			Offer(2.8f);
		}
		// Elevated Royal Overlook Balcony in Quarter 3's Sovereign Throne Hall at Z = 2.8 m.
		if (PosM.X >= -32.5f && PosM.X <= -27.5f && PosM.Y >= 40.5f && PosM.Y <= 44.7f)
		{
			Offer(2.8f);
		}
		// Elevated Command Overlook Balcony in Quarter 4's Royal War Room at Z = 2.8 m.
		if (PosM.X >= 1.5f && PosM.X <= 6.5f && PosM.Y >= 40.5f && PosM.Y <= 44.7f)
		{
			Offer(2.8f);
		}
		// Stairs elevation interpolation.
		const FVector2D XY(PosM.X, PosM.Y);
		for (const FStairFlight& St : Stairs())
		{
			const FVector2D Run = St.EndXY - St.StartXY;
			const float Len = Run.Size();
			if (Len < 0.1f)
			{
				continue;
			}
			const FVector2D Dir = Run / Len;
			const FVector2D Side(-Dir.Y, Dir.X);
			const FVector2D Rel = XY - St.StartXY;
			const float Along = FVector2D::DotProduct(Rel, Dir);
			const float Across = FMath::Abs(FVector2D::DotProduct(Rel, Side));
			if (Along >= -0.15f && Along <= Len + 0.15f && Across <= St.HalfWidth + 0.15f)
			{
				const float Alpha = FMath::Clamp(Along / Len, 0.f, 1.f);
				Offer(FMath::Lerp(St.StartZ, St.EndZ, Alpha));
			}
		}
		return Best;
	}

	TArray<FBox2D> WallFootprints2D(int32 Floor)
	{
		TArray<FBox2D> Out;
		for (const FWallSpec& W : Walls())
		{
			const int32 WallFloor = (W.Z0 >= 5.0f) ? 2 : 1;
			if (WallFloor != Floor)
			{
				continue;
			}
			// Collect sorted door openings (BottomZ <= FloorBase + 0.1 and not a sealed portcullis) so solid wall runs show doorways on the minimap.
			const float BaseZ = (Floor == 2) ? Floor2Z : FloorZ;
			TArray<FVector2D> Gaps;
			for (const FOpening& O : W.Openings)
			{
				if (!O.bArrowSlit && !O.bPortcullis && O.BottomZ <= BaseZ + 0.1f)
				{
					Gaps.Add(FVector2D(O.Center - O.HalfWidth, O.Center + O.HalfWidth));
				}
			}
			Gaps.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
			float Cur = W.A0;
			auto Emit = [&](float Seg0, float Seg1)
			{
				if (Seg1 - Seg0 < 0.1f)
				{
					return;
				}
				if (W.bAlongX)
				{
					Out.Add(FBox2D(FVector2D(Seg0, W.Fixed - W.HalfThick), FVector2D(Seg1, W.Fixed + W.HalfThick)));
				}
				else
				{
					Out.Add(FBox2D(FVector2D(W.Fixed - W.HalfThick, Seg0), FVector2D(W.Fixed + W.HalfThick, Seg1)));
				}
			};
			for (const FVector2D& G : Gaps)
			{
				Emit(Cur, FMath::Max(Cur, G.X));
				Cur = FMath::Max(Cur, G.Y);
			}
			Emit(Cur, W.A1);
		}
		return Out;
	}
}
