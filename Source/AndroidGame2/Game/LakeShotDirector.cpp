#include "Game/LakeShotDirector.h"
#include "World/CastleLayout.h"
#include "World/LakeCastleRules.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/GameSettings.h"
#include "World/ChickenHutRules.h"
#include "World/HutArchers.h"
#include "World/ChickenHut.h"
#include "World/ChickenHutWalk.h"
#include "World/LabyrinthLayout.h"
#include "World/RuinsLayout.h"
#include "World/BigCastleLayout.h"
#include "World/BigCastleTorches.h"
#include "World/CastleSupply.h"
#include "World/GrandCastleLayout.h"

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Player/AllySoldier.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/DamageEvents.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SnakeEnemy.h"
#include "Enemy/SlimeEnemy.h"
#include "Enemy/MosquitoEnemy.h"
#include "Enemy/SpearProjectile.h"
#include "Enemy/SpiderEnemy.h"
#include "Enemy/TreeEnemy.h"
#include "EngineUtils.h"
#include "Player/WeaponPickup.h"
#include "Game/LakeGameMode.h"
#include "Player/Barrel.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/Landmine.h"
#include "Player/FPSPlayerController.h"
#include "UI/FPSHUD.h"
#include "HighResScreenshot.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "World/GrassField.h"
#include "World/CharacterPreviewRoom.h"
#include "Player/CharacterFigure.h"
#include "Game/CharacterLook.h"
#include "World/LakeWorld.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

bool ALakeShotDirector::bHideHud = true;

namespace
{
	FTransform Look(const FVector& From, const FVector& At)
	{
		return FTransform((At - From).Rotation(), From);
	}
}

ALakeShotDirector::ALakeShotDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	PrimaryActorTick.bTickEvenWhenPaused = true; // the pause/settings shots
}

bool ALakeShotDirector::IsRequested()
{
	return FParse::Param(FCommandLine::Get(), TEXT("lakeshots"));
}

void ALakeShotDirector::ShootAfterReload(ALakeGameMode* GM)
{
	bHideHud = false;
	int32 Frame = 0;
	// (the core ticker: the world is new and paused)
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Frame, Mode = TWeakObjectPtr<ALakeGameMode>(GM), Time = 0.f](float Dt) mutable
	{
		Time += Dt;
		++Frame;
		const TCHAR* Name = Frame == 3 ? TEXT("19y_new_game_after_death_choice") : Frame == 8 ? TEXT("19y_new_game_after_death_first") : Time > 3.f && Frame > 8 ? TEXT("19y_new_game_after_death") : nullptr;
		if (Name)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString(Name) + TEXT(".png")), false, false);
		}
		if (Frame == 5 && Mode.IsValid())
		{
			Mode->ChooseSpecial(SpecialRules::EPlan::None, NoWeapon); // on to the start shop
		}
		if (Time > 3.f && Frame > 8)
		{
			Frame = -100000;
		}
		if (Time > 4.5f)
		{
			FPlatformMisc::RequestExit(false);
			return false;
		}
		return true;
	}));
}

void ALakeShotDirector::BeginPlay()
{
	Super::BeginPlay();
	Setup();
}

void ALakeShotDirector::Setup()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	const FVector O = Lake->GetActorLocation();
	auto W = [&](const FVector2D& XY, float ZAboveGround) { return FVector(O.X + XY.X * 100.f, O.Y + XY.Y * 100.f, Lake->GetGroundZ(FVector2D(O) + XY * 100.f) + ZAboveGround * 100.f); };
	if (Lake->IsBigCastle())
	{
		// SURVIVAL -> BIG CASTLE ("?BigCastle"): showcase Floor 1 (all 4 quarters = 14,400 m^2) torchlit interior!
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(84.f);
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetSunStage(5); // midnight sky + torchlit interior
		}
		auto Pt = [&](float X, float Y, float Z) { return O + FVector(X, Y, Z) * 100.f; };
		// Quarter 1 shots
		Shots.Add({ TEXT("90_bc_q1_dungeon_spawn"), Look(Pt(-52.f, -47.0f, 1.85f), Pt(-36.f, -47.5f, 1.75f)) });
		// (door frames, sills and floor edges in the walls: they flickered where two surfaces lay in one plane)
		Shots.Add({ TEXT("90b_bc_q1_dungeon_door"), Look(Pt(-36.2f, -45.6f, 1.75f), Pt(-31.f, -48.6f, 1.5f)) });
		Shots.Add({ TEXT("90c_bc_q1_dungeon_door_floor"), Look(Pt(-34.6f, -47.0f, 1.75f), Pt(-31.6f, -47.8f, 0.f)) });
		Shots.Add({ TEXT("91_bc_q1_granary"), Look(Pt(-55.5f, -25.5f, 1.35f), Pt(-33.f, -25.5f, 1.15f)) });
		Shots.Add({ TEXT("92_bc_q1_guardhouse_hearth"), Look(Pt(-12.f, -29.0f, 1.95f), Pt(-28.f, -19.5f, 1.65f)) });
		Shots.Add({ TEXT("93_bc_spine_crossing"), Look(Pt(-28.f, -8.0f, 2.25f), Pt(25.f, -8.0f, 2.15f)) });
		// Quarter 2 shots
		Shots.Add({ TEXT("94_bc_q2_war_hall"), Look(Pt(4.5f, -25.5f, 2.1f), Pt(26.f, -19.5f, 1.85f)) });
		Shots.Add({ TEXT("95_bc_q2_cistern"), Look(Pt(3.5f, -47.5f, 2.15f), Pt(22.f, -44.5f, 0.95f)) });
		Shots.Add({ TEXT("96_bc_q2_council_chamber"), Look(Pt(34.f, -25.5f, 2.05f), Pt(57.f, -25.5f, 2.1f)) });
		Shots.Add({ TEXT("97_bc_q2_archive_tower"), Look(Pt(61.5f, -50.5f, 1.95f), Pt(69.f, -50.5f, 2.2f)) });
		// Quarter 3 shots
		Shots.Add({ TEXT("97a_bc_q3_workshop"), Look(Pt(-56.5f, 4.5f, 2.0f), Pt(-36.f, 13.5f, 1.6f)) });
		Shots.Add({ TEXT("97b_bc_q3_rotunda"), Look(Pt(-24.f, 3.5f, 2.15f), Pt(-11.f, 14.5f, 2.2f)) });
		Shots.Add({ TEXT("97c_bc_q3_midnight_cloister"), Look(Pt(-53.f, 23.f, 2.1f), Pt(-36.f, 33.f, 3.6f)) });
		Shots.Add({ TEXT("97d_bc_q3_throne_hall"), Look(Pt(-17.5f, 42.f, 2.15f), Pt(-17.5f, 57.5f, 2.4f)) });
		// Quarter 4 shots
		Shots.Add({ TEXT("97e_bc_q4_foundry"), Look(Pt(4.5f, 5.5f, 2.1f), Pt(18.f, 11.5f, 1.85f)) });
		Shots.Add({ TEXT("97f_bc_q4_undercroft"), Look(Pt(3.5f, 30.f, 1.55f), Pt(28.f, 30.f, 1.65f)) });
		Shots.Add({ TEXT("97g_bc_q4_war_room"), Look(Pt(7.5f, 46.5f, 2.15f), Pt(26.f, 53.5f, 1.95f)) });
		// Floor 2 Quarter 1 shots (1/4 of Floor 2 = 3,600 m^2, Z = 6.0..12.0 m!)
		Shots.Add({ TEXT("99a_bc_f2_stair_hall"), Look(Pt(-8.0f, -33.8f, 7.95f), Pt(-21.f, -24.5f, 7.8f)) });
		Shots.Add({ TEXT("99b_bc_f2_banquet_hall"), Look(Pt(-33.5f, -25.5f, 8.1f), Pt(-57.5f, -25.5f, 7.9f)) });
		Shots.Add({ TEXT("99c_bc_f2_upper_gallery"), Look(Pt(-54.f, -8.0f, 8.15f), Pt(-6.f, -8.0f, 8.05f)) });
		Shots.Add({ TEXT("99d_bc_f2_castellan_solar"), Look(Pt(-44.f, -43.5f, 7.9f), Pt(-53.f, -55.f, 7.6f)) });
		Shots.Add({ TEXT("99e_bc_f2_cartography_room"), Look(Pt(-24.f, -41.5f, 7.95f), Pt(-24.f, -55.f, 7.3f)) });
		// Floor 2 Quarter 2 shots (+3,600 m^2 -> 7,200 m^2 South half of Floor 2!)
		Shots.Add({ TEXT("99f_bc_f2_q2_ballroom"), Look(Pt(13.5f, -33.5f, 8.0f), Pt(22.f, -18.5f, 7.9f)) });
		Shots.Add({ TEXT("99g_bc_f2_q2_library"), Look(Pt(33.5f, -25.5f, 8.1f), Pt(57.5f, -25.5f, 8.1f)) });
		Shots.Add({ TEXT("99h_bc_f2_q2_archery_gallery"), Look(Pt(21.f, -52.5f, 8.0f), Pt(7.5f, -37.5f, 7.8f)) });
		Shots.Add({ TEXT("99i_bc_f2_q2_treasury"), Look(Pt(38.f, -40.5f, 7.95f), Pt(38.f, -55.5f, 7.3f)) });
		Shots.Add({ TEXT("99j_bc_f2_q2_upper_spine"), Look(Pt(-28.f, -8.0f, 8.15f), Pt(30.f, -8.0f, 8.1f)) });
		// Floor 2 Quarter 3 & Quarter 4 shots (Complete 4/4 Floor 2 = 14,400 m^2!)
		Shots.Add({ TEXT("99k_bc_f2_q3_cloister"), Look(Pt(-54.f, 22.8f, 8.0f), Pt(-36.f, 33.5f, 8.2f)) });
		Shots.Add({ TEXT("99l_bc_f2_q3_crown_hall"), Look(Pt(-17.5f, 42.5f, 8.1f), Pt(-17.5f, 57.5f, 8.3f)) });
		Shots.Add({ TEXT("99m_bc_f2_q4_colonnade"), Look(Pt(3.5f, 30.f, 8.1f), Pt(28.f, 30.f, 8.0f)) });
		Shots.Add({ TEXT("99n_bc_f2_q4_command_hall"), Look(Pt(13.5f, 43.2f, 8.05f), Pt(26.5f, 56.5f, 7.8f)) });
		// Live HUD with Big Castle complete Floor 1 + Floor 2 (4/4) floorplan minimap & room banner
		FShot Hud{ TEXT("98_bc_hud"), Start };
		Hud.HudMode = 2;
		Hud.Delay = 1.4f;
		Shots.Add(Hud);
		// A game of it: wave 2 in the gallery (one of the pictures half a second apart has the map's red dots on: they blink once in 3 s), its shop, the menu, dead.
		for (int32 i = 0; i < 6; ++i)
		{
			FShot Play{ *FString::Printf(TEXT("98p%d_bc_wave"), i + 1), Look(Pt(-28.f, -8.0f, 1.65f), Pt(-5.f, -8.0f, 1.5f)) };
			Play.HudMode = 2;
			Play.Special = i == 0 ? 90 : 95;
			Play.Delay = i == 0 ? 0.6f : 0.4f;
			Shots.Add(Play);
		}
		for (int32 i = 0; i < 4; ++i)
		{
			static const TCHAR* const Names[] = { TEXT("98q_bc_shop_upgrade"), TEXT("98r_bc_shop_buy"), TEXT("98s_bc_wave_menu"), TEXT("98t_bc_dead") };
			FShot Screen{ Names[i], Look(Pt(-28.f, -8.0f, 1.65f), Pt(-5.f, -8.0f, 1.5f)) };
			Screen.HudMode = 2;
			Screen.Special = 91 + i;
			Screen.Delay = i == 0 ? 4.f : 1.f;
			Shots.Add(Screen);
		}
		FString Only;
		if (FParse::Value(FCommandLine::Get(), TEXT("shots="), Only, false))
		{
			TArray<FString> Prefixes;
			Only.ParseIntoArray(Prefixes, TEXT(","));
			Shots.RemoveAll([&](const FShot& S) { return !Prefixes.ContainsByPredicate([&](const FString& P) { return S.Name.StartsWith(P); }); });
		}
		return;
	}
	if (Lake->IsLabyrinth())
	{
		// LABYRINTH (map URL "?Labyrinth"): showcase underground stone corridors, staircases, drop shafts,
		// sunlit open-sky Floor 2 corridors, Golden Exit Portal Archway, live HUD (no minimap!), and Level Grid.
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(84.f);
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetSunStage(0);
		}
		const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(Lake->GetLabyrinthLevel());
		auto Pt = [&](float X, float Y, float Z) { return O + FVector(X, Y, Z) * 100.f; };

		// 1. Spawn corridor view on Floor 1 (underground fieldstone walls + blocky stone floor + torches).
		const FVector SpawnM = Maze.PlayerSpawnMetres();
		const float SpawnYawRad = FMath::DegreesToRadians(Maze.PlayerSpawnYawDeg());
		const FVector SpawnLook = SpawnM + FVector(FMath::Cos(SpawnYawRad) * 8.f, FMath::Sin(SpawnYawRad) * 8.f, 1.55f);
		Shots.Add({ TEXT("88a_labyrinth_corridor_f1"), Look(Pt(SpawnM.X, SpawnM.Y, SpawnM.Z + 1.65f), Pt(SpawnLook.X, SpawnLook.Y, SpawnLook.Z)) });

		// 1b. Levels 2+: a crossing far along the way out, a landmark in a dead end, every kind of gate from both sides, a key.
		auto AtCell = [&](const LabyrinthLayout::FCellCoord& C, float Z) { const FVector P = Maze.CellFloorPos(C); return Pt(P.X, P.Y, P.Z + Z); };
		if (Maze.IsSketch())
		{
			const TArray<LabyrinthLayout::FCellCoord> Path = Maze.FindShortestPath();
			for (int32 Part = 1; Part <= 2; ++Part)
			{
				const int32 i = Path.Num() * Part / 3;
				if (Path.IsValidIndex(i + 2))
				{
					Shots.Add({ FString::Printf(TEXT("88a%d_labyrinth_on_the_way"), Part), Look(AtCell(Path[i], 1.65f), AtCell(Path[i + 1], 1.5f)) });
				}
			}
			int32 DeadEnds = 0;
			for (int32 Idx = 0; Idx < Maze.Cells.Num() && DeadEnds < 4; ++Idx)
			{
				const LabyrinthLayout::FCell& C = Maze.Cells[Idx];
				for (int32 D = 0; D < 4 && C.Role == LabyrinthLayout::ECellRole::Normal; ++D)
				{
					if (C.OpenMask == LabyrinthLayout::DirBit[D] && ++DeadEnds)
					{
						const LabyrinthLayout::FCellCoord P = Maze.FromIndex(Idx);
						Shots.Add({ FString::Printf(TEXT("88j%d_labyrinth_dead_end"), DeadEnds), Look(AtCell(Maze.FromIndex(Maze.Step(Idx, D)), 1.75f), AtCell(P, 1.f)) });
					}
				}
			}
			int32 Shown = 0;
			for (const LabyrinthLayout::FGate& G : Maze.Gates)
			{
				if (Shown < 3)
				{
					const FVector At = Maze.GatePos(G), Dir(LabyrinthLayout::DirDX[G.Dir], LabyrinthLayout::DirDY[G.Dir], 0.f);
					const FVector From = At - Dir * 4.2f, Back = At + Dir * 4.2f;
					Shots.Add({ FString::Printf(TEXT("88k%d_labyrinth_gate"), Shown), Look(Pt(From.X, From.Y, From.Z + 1.7f), Pt(At.X, At.Y, At.Z + 2.f)) });
					Shots.Add({ FString::Printf(TEXT("88k%d_labyrinth_gate_back"), Shown), Look(Pt(Back.X, Back.Y, Back.Z + 1.7f), Pt(At.X, At.Y, At.Z + 2.f)) });
					++Shown;
				}
			}
			for (const LabyrinthLayout::FMazeKey& K : Maze.Keys)
			{
				const int32 Idx = Maze.Index(K.X, K.Y, K.Floor);
				for (int32 D = 0; D < 4; ++D)
				{
					if (const int32 Next = Maze.Step(Idx, D); Next >= 0)
					{
						Shots.Add({ FString::Printf(TEXT("88l%d_labyrinth_key"), K.Key), Look(AtCell(Maze.FromIndex(Next), 1.7f), AtCell(Maze.FromIndex(Idx), 1.3f)) });
						break;
					}
				}
			}
		}

		// 2. Looking UP a staircase to the open top storey!
		for (const LabyrinthLayout::FStaircase& S : Maze.Stairs)
		{
			if (S.LowerFloor == Maze.Floors - 2)
			{
				const FVector2D EntryXY = Maze.CellCenterXY(S.AX - LabyrinthLayout::DirDX[S.Dir], S.AY - LabyrinthLayout::DirDY[S.Dir]);
				const FVector2D TopXY = Maze.CellCenterXY(S.BX, S.BY);
				const float ZLow = LabyrinthLayout::FMaze::FloorZ(S.LowerFloor);
				const float ZHigh = LabyrinthLayout::FMaze::FloorZ(S.LowerFloor + 1);
				Shots.Add({ TEXT("88b_labyrinth_staircase"), Look(Pt(EntryXY.X, EntryXY.Y, ZLow + 1.75f), Pt(TopXY.X, TopXY.Y, ZHigh + 0.6f)) });
				break;
			}
		}

		// 3. Peering down a one-way Drop Shaft opening on Floor 2!
		for (const LabyrinthLayout::FDropShaft& D : Maze.Drops)
		{
			if (D.TopFloor == 2)
			{
				const int32 OpenSide = LabyrinthLayout::DirOpp[D.EntryDir];
				const FVector2D EntryXY = Maze.CellCenterXY(D.X + LabyrinthLayout::DirDX[OpenSide], D.Y + LabyrinthLayout::DirDY[OpenSide]);
				const FVector2D HoleXY = Maze.CellCenterXY(D.X, D.Y);
				const float ZTop = LabyrinthLayout::FMaze::FloorZ(D.TopFloor);
				Shots.Add({ TEXT("88c_labyrinth_drop_shaft"), Look(Pt(EntryXY.X, EntryXY.Y, ZTop + 1.85f), Pt(HoleXY.X, HoleXY.Y, ZTop - 2.2f)) });
				break;
			}
		}

		// 4. Floor 2 open-sky towering walls leading into the Golden Exit Portal Archway!
		const FVector ExitM = Maze.ExitPositionMetres();
		const LabyrinthLayout::FCell& ExitC = Maze.At(Maze.ExitCell.X, Maze.ExitCell.Y, Maze.ExitCell.Floor);
		FVector2D ApproachXY(ExitM.X, ExitM.Y);
		for (int32 D = 0; D < 4; ++D)
		{
			if (ExitC.IsOpen(D))
			{
				ApproachXY = Maze.CellCenterXY(Maze.ExitCell.X + LabyrinthLayout::DirDX[D], Maze.ExitCell.Y + LabyrinthLayout::DirDY[D]);
				break;
			}
		}
		Shots.Add({ TEXT("88d_labyrinth_exit_portal"), Look(Pt(ApproachXY.X, ApproachXY.Y, ExitM.Z + 1.8f), Pt(ExitM.X, ExitM.Y, ExitM.Z + 2.2f)) });

		// 5. High aerial overview showing the 3-storey stone fortress labyrinth!
		Shots.Add({ TEXT("88e_labyrinth_overview"), Look(Pt(-1.35f * Maze.HalfX(), -1.22f * Maze.HalfY(), 24.f + Maze.HalfX()), Pt(0.f, 0.f, 0.f)) });
		Shots.Add({ TEXT("88m_labyrinth_from_above"), FTransform(FRotator(-90.f, -90.f, 0.f), Pt(0.f, 0.f, Maze.HalfY() * 2.6f)) });

		// 6. Live gameplay HUD in Labyrinth (verifying NO minimap + live timer + RECORD line!).
		FShot Hud{ TEXT("88f_labyrinth_hud"), Start };
		Hud.HudMode = 2;
		Hud.Special = 46;
		Hud.Delay = 1.2f;
		Shots.Add(Hud);

		// 6b. Played: a key just taken, a locked door, a one-way gate opening for the player.
		if (Maze.Keys.Num() > 0 || Maze.Gates.Num() > 0)
		{
			auto Played = [&](const TCHAR* Name, const FVector& AtM, const FVector& ToM)
			{
				FShot P{ Name, Look(Pt(AtM.X, AtM.Y, AtM.Z + 1.65f), Pt(ToM.X, ToM.Y, ToM.Z + 1.5f)) };
				P.HudMode = 2;
				P.Special = 52; // the player really stands there
				P.Delay = 0.8f;
				Shots.Add(P);
			};
			if (Maze.Keys.Num() > 0)
			{
				const LabyrinthLayout::FMazeKey& K = Maze.Keys[0];
				const FVector At = Maze.CellFloorPos({ K.X, K.Y, K.Floor });
				Played(TEXT("88n_labyrinth_key_taken"), At, At + FVector(3.f, 0.f, 0.f));
			}
			const LabyrinthLayout::FGate& G = Maze.Gates[0];
			const FVector Gate = Maze.GatePos(G);
			Played(TEXT("88o_labyrinth_at_gate"), Gate - FVector(LabyrinthLayout::DirDX[G.Dir], LabyrinthLayout::DirDY[G.Dir], 0.f) * 2.3f, Gate);
		}

		// 6c. Its enemies (LabyrinthFoes), one kind after the other coming down the longest straight passage of the top and of the
		// bottom storey, then 25 s of real play from the giants on, and the screen after dying.
		{
			auto LongestPassage = [&](int32 Floor, LabyrinthLayout::FCellCoord& From, int32& Dir)
			{
				int32 Best = 0;
				for (int32 Idx = 0; Idx < Maze.Cells.Num(); ++Idx)
				{
					const LabyrinthLayout::FCellCoord C = Maze.FromIndex(Idx);
					for (int32 D = 0; D < 4 && C.Floor == Floor; ++D)
					{
						int32 N = 0;
						for (int32 At = Idx, Next; (Next = Maze.Step(At, D)) >= 0 && Maze.FromIndex(Next).Floor == Floor && Maze.Cells[Next].Role == LabyrinthLayout::ECellRole::Normal && N < 12; At = Next)
						{
							++N;
						}
						if (N > Best && Maze.Cells[Idx].Role == LabyrinthLayout::ECellRole::Normal)
						{
							Best = N;
							From = C;
							Dir = D;
						}
					}
				}
				return Best;
			};
			for (int32 Storey = 0; Storey < FMath::Min(2, Maze.Floors); ++Storey)
			{
				LabyrinthLayout::FCellCoord From;
				int32 Dir = 0;
				LongestPassage(Storey == 0 ? Maze.Floors - 1 : 0, From, Dir);
				const FVector A = Maze.CellFloorPos(From), To = A + FVector(LabyrinthLayout::DirDX[Dir], LabyrinthLayout::DirDY[Dir], 0.f) * 5.f;
				for (int32 k = 0; k < LabyrinthFoes::NumFoes; ++k)
				{
					FShot F{ FString::Printf(TEXT("88p%d%s_labyrinth_foe"), k, Storey == 0 ? TEXT("a") : TEXT("b")), Look(Pt(A.X, A.Y, A.Z + 1.65f), Pt(To.X, To.Y, To.Z + 1.75f)) };
					F.HudMode = 2;
					F.Special = 60 + k;
					F.Delay = k == int32(LabyrinthFoes::EFoe::Giant) ? 1.1f : 0.8f;
					Shots.Add(F);
				}
			}
			FShot Real{ TEXT("88q_labyrinth_foes_played"), Start };
			Real.HudMode = 2;
			Real.Special = 66;
			Real.Delay = 25.f;
			Shots.Add(Real);
			FShot Died{ TEXT("88r_labyrinth_died"), Start };
			Died.HudMode = 2;
			Died.Special = 67;
			Died.Delay = 1.5f;
			if (FString Wanted; FParse::Value(FCommandLine::Get(), TEXT("shots="), Wanted, false) && Wanted.Contains(TEXT("88r")))
			{
				Shots.Add(Died); // (only when asked for: the shots after it would have to reload the map)
			}
		}

		// 7. Labyrinth Level Grid screen (showing Level 1's recorded finish time + Level 2 reached)!
		FShot Grid{ TEXT("88g_labyrinth_grid"), Start };
		Grid.HudMode = 2;
		Grid.MenuScreen = 32;
		Grid.Delay = 0.6f;
		Shots.Add(Grid);

		// 8. Labyrinth Escaped Victory screen with finish time & NEW RECORD!
		FShot Vic{ TEXT("88h_labyrinth_victory"), Start };
		Vic.HudMode = 2;
		Vic.MenuScreen = 60;
		Vic.Delay = 0.6f;
		Shots.Add(Vic);

		FString Only;
		if (FParse::Value(FCommandLine::Get(), TEXT("shots="), Only, false))
		{
			TArray<FString> Prefixes;
			Only.ParseIntoArray(Prefixes, TEXT(","));
			Shots.RemoveAll([&](const FShot& S) { return !Prefixes.ContainsByPredicate([&](const FString& P) { return S.Name.StartsWith(P); }); });
		}
		return;
	}
	if (Lake->IsGrandCastle())
	{
		// GRAND CASTLE (map URL "?GrandCastle"): showcase COMPLETE Floors 1-5 + Open-Air Rooftop (98,304 m², 180 halls):
		// 125 m axial vistas, torches, braziers, Throne Halls, Royal Libraries, Chapels, Central Rotundas, Grand Kitchen,
		// Knights' Tourney Hall, Treasury Vaults, Imperial & Celestial Ballrooms, 20 open switchbacks & crenellated rooftop!
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(84.f);
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetSunStage(0);
		}
		auto Pt = [&](float X, float Y, float Z) { return O + FVector(X, Y, Z) * 100.f; };
		// Part 1 (SW Quarter): Entry Vestibule 125 m vista, Great Hall, SW Grand Stairwell
		Shots.Add({ TEXT("90_grand_castle_spawn"), Look(Pt(-58.0f, -33.5f, 2.3f), Pt(0.0f, -33.5f, 3.0f)) });
		Shots.Add({ TEXT("91_grand_castle_great_hall"), Look(Pt(-42.5f, -36.5f, 2.4f), Pt(-10.0f, -31.0f, 3.1f)) });
		Shots.Add({ TEXT("92_grand_castle_rotunda"), Look(Pt(-18.5f, -18.5f, 2.4f), Pt(6.0f, 6.0f, 3.0f)) });
		Shots.Add({ TEXT("93_grand_castle_stairwell"), Look(Pt(-47.0f, -11.25f, 2.3f), Pt(-61.5f, -11.25f, 4.3f)) });
		Shots.Add({ TEXT("93b_grand_castle_nw_stairwell"), Look(Pt(-46.0f, 8.0f, 2.3f), Pt(-60.0f, 15.0f, 3.3f)) });
		// Part 2 (NW Quarter): Grand Throne Hall, Royal Library, Vaulted Chapel, West Forge
		Shots.Add({ TEXT("94_grand_castle_throne_hall"), Look(Pt(24.5f, -33.5f, 2.4f), Pt(35.0f, -33.5f, 2.6f)) });
		Shots.Add({ TEXT("95_grand_castle_library"), Look(Pt(25.0f, -57.0f, 2.3f), Pt(42.0f, -49.0f, 2.7f)) });
		Shots.Add({ TEXT("96_grand_castle_chapel"), Look(Pt(25.0f, -11.25f, 2.4f), Pt(41.0f, -11.25f, 2.5f)) });
		// The user's black flicker (lights dropped by the phone's light grid): the cathedral nave, looking through the arches to the far halls.
		// Only shows with the phone's limits: -mobileperf at 1120 x 504.
		for (int32 i = 0; i < 8; ++i)
		{
			Shots.Add({ FString::Printf(TEXT("96b_grand_castle_far_lights_%02d"), i), FTransform(FRotator(2.f, 120.f + 15.f * i, 0.f), Pt(13.f, -36.f, 2.2f)) });
		}
		// Part 3 (SE Quarter): Grand Kitchen & Hearths, Knights' Tourney Hall, Royal Treasury Vault
		Shots.Add({ TEXT("97_grand_castle_kitchen"), Look(Pt(-41.5f, 6.0f, 2.4f), Pt(-24.0f, 18.0f, 2.4f)) });
		Shots.Add({ TEXT("98_grand_castle_tourney_hall"), Look(Pt(-42.0f, 30.0f, 2.4f), Pt(-14.0f, 36.0f, 3.0f)) });
		Shots.Add({ TEXT("98b_grand_castle_treasury"), Look(Pt(-20.0f, 48.0f, 2.4f), Pt(-2.0f, 56.0f, 2.5f)) });
		// Part 4 (NE Quarter): Imperial Ballroom, NE Rotunda Hub, East Royal Archives
		Shots.Add({ TEXT("98c_grand_castle_imperial_ballroom"), Look(Pt(24.5f, 33.5f, 2.4f), Pt(36.0f, 33.5f, 2.6f)) });
		Shots.Add({ TEXT("98d_grand_castle_archives"), Look(Pt(25.0f, 57.0f, 2.3f), Pt(42.0f, 49.0f, 2.7f)) });
		// Floor 2 COMPLETE (all 4 quarters, Z = 7.1 m): open double-height switchback staircases (SW/NW/SE/NE),
		// Royal Audience Hall, Scholars Scriptorium, High Royal Council, Grand Imperial Ballroom, and live Floor-2 HUD!
		Shots.Add({ TEXT("99b_grand_castle_f1_switchback"), Look(Pt(-46.5f, -13.5f, 2.5f), Pt(-61.5f, -14.0f, 6.2f)) });
		Shots.Add({ TEXT("99c_grand_castle_f2_stairwell"), Look(Pt(-47.0f, -15.5f, 9.0f), Pt(-60.5f, -10.0f, 8.2f)) });
		Shots.Add({ TEXT("99d_grand_castle_f2_audience"), Look(Pt(-42.5f, -36.5f, 9.0f), Pt(-10.0f, -31.0f, 9.7f)) });
		Shots.Add({ TEXT("99e_grand_castle_f2_scriptorium"), Look(Pt(-20.0f, -57.0f, 8.9f), Pt(-2.0f, -49.0f, 9.3f)) });
		Shots.Add({ TEXT("99g_grand_castle_f2_throne"), Look(Pt(24.5f, -33.5f, 9.0f), Pt(35.0f, -33.5f, 9.2f)) });
		Shots.Add({ TEXT("99h_grand_castle_f2_ballroom"), Look(Pt(24.5f, 33.5f, 9.0f), Pt(36.0f, 33.5f, 9.2f)) });
		Shots.Add({ TEXT("99i_grand_castle_f2_se_stair"), Look(Pt(-47.0f, 15.5f, 9.0f), Pt(-60.5f, 10.0f, 8.2f)) });
		Shots.Add({ TEXT("99j_grand_castle_f1_nw_switchback"), Look(Pt(46.5f, -13.5f, 2.5f), Pt(61.5f, -14.0f, 6.2f)) });
		// Floor 3 Parts 1-2 (West Half, Z = 13.7 m): open SW & NW Floor 2->3 switchbacks, Spire Stairwells + Floor-4 gates,
		// High Sovereign Hall, Skyline Chapel, 125 m West-axis vista, High Imperial Throne, and live Floor-3 HUD + minimap!
		Shots.Add({ TEXT("99k_grand_castle_f2_to_f3_switchback"), Look(Pt(-46.5f, -6.5f, 9.2f), Pt(-61.5f, -4.5f, 12.8f)) });
		Shots.Add({ TEXT("99l_grand_castle_f3_stairwell"), Look(Pt(-49.2f, -4.5f, 15.6f), Pt(-60.5f, -11.5f, 14.8f)) });
		Shots.Add({ TEXT("99m_grand_castle_f3_sovereign"), Look(Pt(-42.5f, -33.5f, 15.6f), Pt(-26.0f, -33.5f, 15.6f)) });
		Shots.Add({ TEXT("99n_grand_castle_f3_chapel"), Look(Pt(-42.0f, -11.25f, 15.6f), Pt(-25.0f, -11.25f, 15.4f)) });
		Shots.Add({ TEXT("99p_grand_castle_f3_throne"), Look(Pt(24.5f, -33.5f, 15.6f), Pt(35.0f, -33.5f, 15.8f)) });
		Shots.Add({ TEXT("99q_grand_castle_f3_nw_stair"), Look(Pt(49.2f, -4.5f, 15.6f), Pt(60.5f, -11.5f, 14.8f)) });
		Shots.Add({ TEXT("99r_grand_castle_f3_vista"), Look(Pt(-58.0f, -33.5f, 15.6f), Pt(10.0f, -33.5f, 16.0f)) });
		Shots.Add({ TEXT("99s_grand_castle_f3_se_stair"), Look(Pt(-49.2f, 4.5f, 15.6f), Pt(-60.5f, 11.5f, 14.8f)) });
		Shots.Add({ TEXT("99t_grand_castle_f3_heraldic"), Look(Pt(-42.5f, 30.0f, 15.6f), Pt(-14.0f, 36.0f, 16.0f)) });
		Shots.Add({ TEXT("99u_grand_castle_f3_crown_vault"), Look(Pt(-20.0f, 48.0f, 15.6f), Pt(-2.0f, 56.0f, 15.6f)) });
		Shots.Add({ TEXT("99v_grand_castle_f3_celestial"), Look(Pt(24.5f, 33.5f, 15.6f), Pt(36.0f, 33.5f, 15.8f)) });
		Shots.Add({ TEXT("99w_grand_castle_f3_ne_stair"), Look(Pt(49.2f, 4.5f, 15.6f), Pt(60.5f, 11.5f, 14.8f)) });
		// Floor 4 (ALL 4/4 Quarters, Z = 20.3 m): open Floor 3->4 switchbacks, SW & SE Zenith Stairwells + Floor-5 gates,
		// High Citadel Throne (SW), Zenith Imperial Hall (NW), Sovereign Sky Throne (NE), and live Floor-4 FULL HUD + minimap!
		Shots.Add({ TEXT("99x_grand_castle_f3_to_f4_switchback"), Look(Pt(-46.5f, -13.5f, 15.7f), Pt(-61.5f, -14.0f, 19.4f)) });
		Shots.Add({ TEXT("99y_grand_castle_f4_stairwell"), Look(Pt(-47.0f, -15.5f, 22.2f), Pt(-60.5f, -10.0f, 21.4f)) });
		Shots.Add({ TEXT("99z_grand_castle_f4_throne"), Look(Pt(-42.5f, -33.5f, 22.2f), Pt(-31.0f, -33.5f, 22.4f)) });
		Shots.Add({ TEXT("99z3_grand_castle_f4_imperial"), Look(Pt(24.5f, -33.5f, 22.2f), Pt(36.0f, -33.5f, 22.4f)) });
		Shots.Add({ TEXT("99z4_grand_castle_f4_sky_throne"), Look(Pt(24.5f, 33.5f, 22.2f), Pt(35.0f, 33.5f, 22.4f)) });
		Shots.Add({ TEXT("99z5_grand_castle_f4_se_stair"), Look(Pt(-47.0f, 15.5f, 22.2f), Pt(-60.5f, 10.0f, 21.4f)) });
		// Floor 5 (FINAL interior floor, Z = 26.9 m) + Open-Air Grand Castle Rooftop (Z = 33.5 m)!
		Shots.Add({ TEXT("99z6_grand_castle_f5_throne"), Look(Pt(24.5f, -33.5f, 28.8f), Pt(35.0f, -33.5f, 29.0f)) });
		Shots.Add({ TEXT("99z7_grand_castle_f5_to_roof_stair"), Look(Pt(-46.5f, -13.5f, 28.9f), Pt(-61.0f, -14.5f, 33.6f)) });
		Shots.Add({ TEXT("99z8_grand_castle_roof_stair_exit"), Look(Pt(-43.0f, -20.5f, 35.6f), Pt(-58.0f, -12.5f, 34.4f)) });
		Shots.Add({ TEXT("99z9_grand_castle_roof_sanctuary"), Look(Pt(-28.0f, -22.0f, 36.2f), Pt(0.0f, 0.0f, 36.0f)) });
		Shots.Add({ TEXT("99z9a_grand_castle_roof_bastion"), Look(Pt(-55.5f, -55.5f, 36.5f), Pt(0.0f, 0.0f, 35.2f)) });
		FShot Hud{ TEXT("99_grand_castle_hud"), Start };
		Hud.HudMode = 2;
		Hud.Delay = 1.2f;
		Shots.Add(Hud);
		FShot Hud2{ TEXT("99f_grand_castle_f2_hud"), FTransform(FRotator(0.f, 0.f, 0.f), Pt(-41.0f, -33.5f, 8.15f)) };
		Hud2.HudMode = 2;
		Hud2.Special = 40;
		Hud2.Delay = 1.0f;
		Shots.Add(Hud2);
		FShot Hud3{ TEXT("99o_grand_castle_f3_hud"), FTransform(FRotator(0.f, 0.f, 0.f), Pt(-41.0f, -33.5f, 14.75f)) };
		Hud3.HudMode = 2;
		Hud3.Special = 40;
		Hud3.Delay = 1.0f;
		Shots.Add(Hud3);
		FShot Hud4{ TEXT("99z2_grand_castle_f4_hud"), FTransform(FRotator(0.f, 0.f, 0.f), Pt(-41.0f, -33.5f, 21.35f)) };
		Hud4.HudMode = 2;
		Hud4.Special = 40;
		Hud4.Delay = 1.0f;
		Shots.Add(Hud4);
		FShot HudRoof{ TEXT("99z9b_grand_castle_roof_hud"), FTransform(FRotator(0.f, 36.f, 0.f), Pt(-28.0f, -22.0f, 34.55f)) };
		HudRoof.HudMode = 2;
		HudRoof.Special = 40;
		HudRoof.Delay = 1.0f;
		Shots.Add(HudRoof);
		// Its survival: every kind of enemy in a row, what lies there, the game being played, fallen, paused.
		auto Survival = [&](const TCHAR* Name, const FTransform& View, int32 Special, float Delay)
		{
			FShot G{ Name, View };
			G.HudMode = 2;
			G.Special = Special;
			G.Delay = Delay;
			Shots.Add(G);
		};
		const FTransform Hall = Look(Pt(-42.5f, -33.5f, 2.2f), Pt(-20.f, -33.5f, 2.2f));
		Survival(TEXT("gs1_foes_small"), Hall, 70, 0.7f);
		Survival(TEXT("gs2_foes_big"), Hall, 71, 0.7f);
		Survival(TEXT("gs3_supplies"), Look(Pt(-42.5f, -33.5f, 2.2f), Pt(-36.5f, -33.5f, 0.6f)), 72, 1.2f);
		Survival(TEXT("gs4_played"), Hall, 73, 1.6f);
		Survival(TEXT("gs5_floor3_boss"), Look(Pt(-42.5f, -33.5f, 15.4f), Pt(-20.f, -33.5f, 15.4f)), 74, 1.4f);
		Survival(TEXT("gs6_paused"), Hall, 75, 0.7f);
		// The roof: played, and what comes over the battlements a few seconds later.
		Survival(TEXT("gs8_roof"), Look(Pt(-20.f, -34.f, 35.1f), Pt(14.f, 0.f, 35.1f)), 77, 0.9f);
		Survival(TEXT("gs9_roof_flyers"), Look(Pt(-20.f, 0.f, 35.1f), Pt(20.f, 1.f, 37.f)), 78, 7.f);
		Survival(TEXT("gsa_floor5"), Look(Pt(-42.5f, -33.5f, 28.6f), Pt(-20.f, -33.5f, 28.6f)), 77, 0.9f);
		Survival(TEXT("gsb_new_record"), Hall, 76, 2.6f);
		FString Only;
		if (FParse::Value(FCommandLine::Get(), TEXT("shots="), Only, false))
		{
			TArray<FString> Prefixes;
			Only.ParseIntoArray(Prefixes, TEXT(","));
			Shots.RemoveAll([&](const FShot& S) { return !Prefixes.ContainsByPredicate([&](const FString& P) { return S.Name.StartsWith(P); }); });
		}
		return;
	}
	if (Lake->IsRuins())
	{
		// SURVIVAL 2 (map URL "?Survival2"): showcase the shattered ruined concrete colosseum pit from the video.
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(84.f);
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetSunStage(0);
		}
		auto Pt = [&](float X, float Y, float Z) { return O + FVector(X, Y, Z) * 100.f; };
		Shots.Add({ TEXT("70_ruins_spawn"), Look(Pt(0.f, 0.f, 2.2f), Pt(42.f, 6.f, 9.f)) });
		Shots.Add({ TEXT("71_ruins_low_hero"), Look(Pt(-12.f, -8.f, 1.4f), Pt(36.f, 14.f, 11.5f)) });
		Shots.Add({ TEXT("72_ruins_overview"), Look(Pt(-52.f, -40.f, 38.f), Pt(4.f, 0.f, 3.f)) });
		FShot Hud{ TEXT("73_ruins_hud"), Start };
		Hud.HudMode = 2;
		Hud.Delay = 1.6f;
		Shots.Add(Hud);
		FString Only;
		if (FParse::Value(FCommandLine::Get(), TEXT("shots="), Only, false))
		{
			TArray<FString> Prefixes;
			Only.ParseIntoArray(Prefixes, TEXT(","));
			Shots.RemoveAll([&](const FShot& S) { return !Prefixes.ContainsByPredicate([&](const FString& P) { return S.Name.StartsWith(P); }); });
		}
		return;
	}
	if (Lake->IsCastle())
	{
		// CASTLE DEFENCE (map URL "?Castle"): showcase the sunlit castle architecture, open North Sky-Terrace & valley,
		// towers, ramparts, cloister arches, vaulted Great Hall, aerial overview and live HUD with Castle minimap.
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(82.f);
		int32 Stage = 7; // golden morning sun by default (or -sunstage=N to preview sunset/night)
		FParse::Value(FCommandLine::Get(), TEXT("sunstage="), Stage);
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetSunStage(Stage);
		}
		auto Pt = [&](float X, float Y, float Z) { return O + FVector(X, Y, Z) * 100.f; };
		// Showcase the new Big-Winged Flyer (2x wings, improved articulated flight pose) next to the Small-Winged Flyer!
		auto SpawnShowcaseFlyer = [&](bool bBig, const FVector& Loc, float Yaw, float Phase, FFlyerBrain::EState State, float Bank)
		{
			AEnemyCreature* F = GetWorld()->SpawnActorDeferred<AEnemyCreature>(
				AEnemyCreature::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Loc), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (F)
			{
				F->SetKind(EEnemyKind::Flyer);
				F->MakeCastleFlyer(bBig, 1, 0.f);
				F->HoldFlyerPhaseForShots(Phase, State, Bank);
				F->FinishSpawning(FTransform(FRotator(0.f, Yaw, 0.f), Loc));
				F->SetActorHiddenInGame(true);
				Extras.Add(F);
			}
			return F;
		};
		// Pair hovering in sunlit air above the courtyard: Big-Winged on the left (huge sweeping wings), Small-Winged on the right.
		const int32 BigIdx = Extras.Num();
		SpawnShowcaseFlyer(true, Pt(12.f, -3.2f, 8.2f), 170.f, 0.4f, FFlyerBrain::EState::Fly, -14.f);
		SpawnShowcaseFlyer(false, Pt(12.f, 3.8f, 7.6f), 190.f, 0.4f, FFlyerBrain::EState::Fly, 0.f);

		// The fire breather (days 7 and 8), blowing.
		const int32 FireIdx = Extras.Num();
		{
			const FTransform At(FRotator(0.f, 180.f, 0.f), Pt(12.f, 0.f, 7.5f));
			AEnemyCreature* F = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			F->SetKind(EEnemyKind::Flyer);
			F->MakeFireFlyer(CastleSurvivalRules::FirstWaveOfDay(8) + 5);
			F->HoldFlyerPhaseForShots(0.4f, FFlyerBrain::EState::Fly, 0.f);
			F->HoldFireForShots(FVector(-1.f, 0.25f, -0.3f));
			F->FinishSpawning(At);
			F->SetActorHiddenInGame(true);
			Extras.Add(F);
		}
		Extras.Add(nullptr);

		// A SWIFT wave's flyer (big wings, weak) in the same place.
		const int32 SwiftIdx = Extras.Num();
		if (AEnemyCreature* F = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), Pt(12.f, 0.f, 7.8f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			F->SetKind(EEnemyKind::Flyer);
			F->MakeCastleFlyer(false, 1, 0.f, true);
			F->HoldFlyerPhaseForShots(0.4f, FFlyerBrain::EState::Fly, 0.f);
			F->FinishSpawning(FTransform(FRotator(0.f, 180.f, 0.f), Pt(12.f, 0.f, 7.8f)));
			F->SetActorHiddenInGame(true);
			Extras.Add(F);
		}
		Extras.Add(nullptr);

		Shots.Add({ TEXT("50_castle_spawn"), Look(Pt(-16.f, 0.f, 2.3f), Pt(28.f, 0.f, 3.8f)) });
		Shots.Add({ TEXT("51_castle_keep"), Look(Pt(14.f, 4.f, 3.0f), Pt(-34.f, 0.f, 13.5f)) });
		Shots.Add({ TEXT("52_castle_terrace_valley"), Look(Pt(31.8f, 0.f, 3.9f), Pt(115.f, 0.f, -10.f)) });
		Shots.Add({ TEXT("53_castle_tower_snipe"), Look(Pt(33.f, -30.f, 12.1f), Pt(22.f, 12.f, 3.0f)) });
		Shots.Add({ TEXT("54_castle_rampart_cloister"), Look(Pt(8.f, -27.f, 7.8f), Pt(-26.f, 10.f, 7.5f)) });
		Shots.Add({ TEXT("55_castle_hall_inside"), Look(Pt(-37.f, 0.f, 2.3f), Pt(4.f, 0.f, 2.5f)) });
		Shots.Add({ TEXT("55b_castle_hall_gate"), Look(Pt(-32.f, 1.5f, 2.3f), Pt(-41.f, 0.f, 3.4f)) });
		Shots.Add({ TEXT("56_castle_overview"), Look(Pt(-68.f, -54.f, 52.f), Pt(8.f, 0.f, 3.f)) });
		Shots.Add({ TEXT("57_castle_north_exterior"), Look(Pt(74.f, 42.f, 18.f), Pt(0.f, 0.f, 8.f)) });
		// The storeys below: the whole castle from the South, the closed yard, the rooms round and under it.
		Shots.Add({ TEXT("74_castle_south_overview"), Look(Pt(-150.f, -78.f, 34.f), Pt(-48.f, 0.f, -10.f)) });
		Shots.Add({ TEXT("74b_castle_east_side"), Look(Pt(-30.f, 128.f, 14.f), Pt(-34.f, 0.f, -8.f)) });
		Shots.Add({ TEXT("67_castle_yard"), Look(Pt(-81.f, -15.f, -10.7f), Pt(-58.f, 9.f, -5.5f)) });
		Shots.Add({ TEXT("67b_castle_yard_from_roof"), Look(Pt(-51.f, -14.f, 3.2f), Pt(-76.f, 6.f, -9.f)) });
		Shots.Add({ TEXT("68_castle_roof_terrace"), Look(Pt(-88.f, 17.f, 2.4f), Pt(-46.f, -10.f, 4.5f)) });
		Shots.Add({ TEXT("69_castle_knights_hall"), Look(Pt(-40.f, 4.f, -4.2f), Pt(-9.f, -2.5f, -3.7f)) });
		Shots.Add({ TEXT("69b_castle_gallery"), Look(Pt(20.f, -21.5f, -4.2f), Pt(-20.f, -21.f, -4.3f)) });
		Shots.Add({ TEXT("69c_castle_mid_wing"), Look(Pt(-48.5f, 23.4f, -4.2f), Pt(-84.f, 23.f, -4.6f)) });
		Shots.Add({ TEXT("70_castle_cellar"), Look(Pt(-40.f, -13.f, -10.7f), Pt(-21.f, 6.f, -10.2f)) });
		Shots.Add({ TEXT("70b_castle_main_gate"), Look(Pt(-86.f, 9.f, -10.7f), Pt(-93.f, 0.f, -9.8f)) });
		Shots.Add({ TEXT("71_castle_stairs_down"), Look(Pt(21.5f, -25.2f, 2.4f), Pt(9.f, -27.8f, -2.f)) });
		Shots.Add({ TEXT("71c_castle_stairwell_edge"), Look(Pt(9.6f, 25.2f, 2.4f), Pt(13.f, 28.6f, 0.5f)) });
		Shots.Add({ TEXT("71d_castle_stairwell_roof"), Look(Pt(-58.f, 24.6f, 2.2f), Pt(-55.f, 28.6f, 0.4f)) });
		Shots.Add({ TEXT("71e_castle_stairwell_below"), Look(Pt(-73.f, 19.f, -11.f), Pt(-71.f, 27.f, -6.6f)) });
		Shots.Add({ TEXT("71f_castle_stairwell_mid"), Look(Pt(-62.f, 23.5f, -4.4f), Pt(-56.f, 27.5f, 0.2f)) });
		Shots.Add({ TEXT("71g_castle_stairwell_cloister"), Look(Pt(6.5f, 24.f, -4.4f), Pt(13.f, 28.f, 0.3f)) });
		Shots.Add({ TEXT("71h_castle_courtyard_stairs"), Look(Pt(11.f, -14.f, 2.6f), Pt(1.f, -23.f, 2.6f)) });
		Shots.Add({ TEXT("71i_castle_terrace_stairs"), Look(Pt(17.f, 9.f, 3.f), Pt(26.f, 24.f, 3.6f)) });
		// The stairs' other side, away from the middle of the castle: field stone.
		Shots.Add({ TEXT("71j_castle_stairs_stone_side"), Look(Pt(-9.f, -29.4f, 2.3f), Pt(1.f, -25.f, 2.4f)) });
		Shots.Add({ TEXT("71k_castle_terrace_stairs_stone_side"), Look(Pt(32.3f, 13.5f, 4.f), Pt(28.5f, 21.f, 3.6f)) });
		Shots.Add({ TEXT("71l_castle_south_stairs_stone_side"), Look(Pt(-50.f, -27.5f, 2.6f), Pt(-39.f, -22.f, 2.6f)) });
		// Where the user saw a gap between the steps and the handrail.
		Shots.Add({ TEXT("71m_castle_handrail"), Look(Pt(-9.8f, -23.6f, 2.6f), Pt(-6.5f, -21.f, 1.4f)) });
		Shots.Add({ TEXT("77_castle_boulder"), Look(Pt(-6.6f, 15.2f, 1.9f), Pt(-5.4f, 17.1f, 0.8f)) });
		Shots.Add({ TEXT("77b_castle_garden_boulders"), Look(Pt(-17.5f, 7.5f, 2.3f), Pt(-9.f, 14.f, 0.9f)) });
		Shots.Add({ TEXT("71b_castle_stairs_roof"), Look(Pt(-52.f, -11.f, 3.4f), Pt(-36.f, -22.f, 3.f)) });
		Shots.Add({ TEXT("72_castle_thrown_view"), Look(Pt(48.f, 20.f, 18.f), Pt(20.f, 6.f, -16.f)) });
		auto AddFlyerShot = [&](const TCHAR* Name, const FTransform& View, int32 Extra)
		{
			FShot S{ Name, View };
			S.Extra = Extra;
			S.Special = 3;
			Shots.Add(S);
		};
		// Big-winged (2x wings) vs small-winged flyer comparison in crisp sunlight.
		AddFlyerShot(TEXT("58_castle_big_flyer"), Look(Pt(-1.f, 0.f, 6.2f), Pt(12.f, 0.f, 8.2f)), BigIdx);
		AddFlyerShot(TEXT("62s_castle_swift"), Look(Pt(3.f, 0.f, 6.6f), Pt(12.f, 0.f, 8.f)), SwiftIdx);
		AddFlyerShot(TEXT("75_castle_fire_breather"), Look(Pt(7.5f, -7.f, 7.2f), Pt(8.f, 0.6f, 6.4f)), FireIdx);
		AddFlyerShot(TEXT("75b_castle_fire_breather_front"), Look(Pt(8.2f, -1.1f, 7.8f), Pt(12.f, 0.f, 7.9f)), FireIdx);
		// Day 8's last wave, one of its flyers down: three of them rise out of the yard.
		FShot Rise{ TEXT("76_castle_fire_breathers_rise"), Look(Pt(-52.f, 0.f, 4.f), Pt(-74.f, 5.f, 0.f)) };
		Rise.Special = 20;
		Rise.Delay = 1.8f;
		Shots.Add(Rise);
		// Live Castle Defence HUD: floor weapons, Shotgun Fighter + Machine Gunner allies, Wave 1 flyers over mountains, dual records!
		FShot Hud{ TEXT("59_castle_hud"), Start };
		Hud.HudMode = 2;
		Hud.Special = 4; // starts Wave 1 immediately so flyers + HUD + minimap show live!
		Hud.Delay = 1.8f;
		Shots.Add(Hud);
		// North Sky-Terrace view looking at incoming Wave 1 flyers soaring over the 3D mountains (left-to-right spread)!
		FShot MountainWave{ TEXT("60_castle_mountain_wave"), Look(Pt(30.f, 0.f, 4.2f), Pt(220.f, 0.f, 42.f)) };
		MountainWave.Delay = 1.5f;
		Shots.Add(MountainWave);
		// Running water in the fountain (droplets pouring along the arcs) and the gate from outside (the day-4 giant's spot).
		Shots.Add({ TEXT("61_castle_fountain"), Look(Pt(10.5f, 3.5f, 2.6f), Pt(4.f, 0.f, 2.6f)) });
		Shots.Add({ TEXT("62_castle_gate_outside"), Look(Pt(-53.f, 5.f, 3.2f), Pt(-41.5f, 0.f, 2.6f)) });
		FShot GateGiant{ TEXT("63_castle_gate_giant"), Look(Pt(-55.f, -9.f, 4.f), Pt(-43.f, 0.f, 3.f)) };
		GateGiant.Special = 5;
		GateGiant.Delay = 3.4f;
		Shots.Add(GateGiant);
		// The next days: the broken gateway seen from the hall, the new giant coming in.
		FShot BrokenGate{ TEXT("63b_castle_gate_broken"), Look(Pt(-30.f, 1.5f, 2.2f), Pt(-43.f, 0.f, 2.6f)) };
		BrokenGate.Special = 6;
		BrokenGate.Delay = 0.45f;
		Shots.Add(BrokenGate);
		// The player on each storey with the bought castle map.
		auto AddMapShot = [&](const TCHAR* Name, const FVector& Eye, const FVector& Target)
		{
			FShot S{ Name, Look(Eye, Target) };
			S.HudMode = 2;
			S.Special = 17;
			S.Delay = 0.8f;
			Shots.Add(S);
		};
		AddMapShot(TEXT("73_castle_map_roof"), Pt(-88.f, 12.f, 2.f), Pt(-46.f, -10.f, 2.f));
		AddMapShot(TEXT("73b_castle_map_mid"), Pt(-38.f, 4.f, -4.5f), Pt(-9.f, -2.5f, -4.5f));
		AddMapShot(TEXT("73c_castle_map_yard"), Pt(-81.f, 0.f, -11.f), Pt(-58.f, 3.f, -11.f));
		// Day 9: the boss brute with his axe, bent under the gateway's arch, then up in the hall.
		FShot Boss{ TEXT("66_castle_boss_gate"), Look(Pt(-31.f, 2.f, 2.4f), Pt(-43.f, 0.f, 2.6f)) };
		Boss.Special = 12;
		Boss.Delay = 1.2f;
		Shots.Add(Boss);
		FShot Boss2{ TEXT("66b_castle_boss_outside"), Look(Pt(-54.f, -7.f, 4.f), Pt(-44.f, 2.f, 3.f)) };
		Boss2.Special = 12;
		Boss2.Delay = 0.25f;
		Shots.Add(Boss2);
		FShot Victory{ TEXT("65_castle_victory"), Start };
		Victory.HudMode = 2;
		Victory.Special = 7;
		Victory.Delay = 0.6f;
		Shots.Add(Victory);
		FShot CastleLoad{ TEXT("64_castle_load"), Start };
		CastleLoad.HudMode = 2;
		CastleLoad.MenuScreen = 8;
		CastleLoad.Delay = 0.6f;
		Shots.Add(CastleLoad);
		FString Only;
		if (FParse::Value(FCommandLine::Get(), TEXT("shots="), Only, false))
		{
			TArray<FString> Prefixes;
			Only.ParseIntoArray(Prefixes, TEXT(","));
			Shots.RemoveAll([&](const FShot& S) { return !Prefixes.ContainsByPredicate([&](const FString& P) { return S.Name.StartsWith(P); }); });
		}
		return;
	}
	if (Lake->IsMultiArena())
	{
		// SURVIVAL MULTIPLAYER square (map URL "?Survival?Multi"): plain floor, clear middle, the fog band at the edges,
		// a creature for scale, then the host's HUD waiting for player 2.
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(80.f);
		Model = GetWorld()->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), W(FVector2D(12.f, 2.f), 0.f) + FVector(0, 0, 92.f), FRotator(0, 180.f, 0), SP);
		Shots.Add({ TEXT("45_multi_centre"), Look(W(FVector2D(0.f, 0.f), 1.7f), W(FVector2D(60.f, 0.f), 1.2f)) });
		Shots.Add({ TEXT("46_multi_edge"), Look(W(FVector2D(45.f, -10.f), 1.7f), W(FVector2D(60.f, 10.f), 1.5f)) });
		Shots.Add({ TEXT("47_multi_corner"), Look(W(FVector2D(-20.f, -20.f), 6.f), W(FVector2D(-60.f, -60.f), 0.f)) });
		FShot Hud{ TEXT("48_multi_hud"), Start };
		Hud.HudMode = 2;
		Hud.Delay = 1.5f;
		Shots.Add(Hud);
		return;
	}
	if (Lake->IsPlainArena())
	{
		// TEST plain square (map URL "?Test?TestCounts=..."): verify the square is totally plain and chosen enemies spawn.
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(80.f);
		if (const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); GM && GM->IsTutorial())
		{
			// TUTORIAL (map URL "?Test?Tutorial"): every step as it begins, its pause menu, its end (Special = 100 + step).
			// First what one sees in the four directions: ahead, right, behind, left.
			for (int32 i = 0; i < 4; ++i)
			{
				FTransform View = Start;
				View.SetRotation(FRotator(0.f, Start.Rotator().Yaw + 90.f * i, 0.f).Quaternion());
				View.AddToTranslation(FVector(0.f, 0.f, 65.f));
				FShot Side{ FString::Printf(TEXT("tut_00_view%d"), i), View };
				Side.Delay = i == 0 ? 4.f : 1.f;
				Shots.Add(Side);
			}
			for (int32 i = 0; i <= TutorialRules::NumSteps + 2; ++i)
			{
				FShot Step{ FString::Printf(TEXT("tut_%02d"), i + 1), Start };
				Step.HudMode = 2;
				Step.Special = 100 + i;
				Step.Delay = i == 0 ? 3.f : i > TutorialRules::NumSteps + 1 ? 4.f : 0.9f;
				Shots.Add(Step);
			}
			return;
		}
		FShot Hud{ TEXT("44_test_plain"), Start };
		Hud.HudMode = 2;
		Hud.Delay = 1.5f;
		Shots.Add(Hud);
		return;
	}
	if (Lake->IsArena())
	{
		// SURVIVAL field (map URL "?Survival"): the fog from the middle and from near the edge with a creature 8 m and
		// 16 m away, then the game running (HUD, kills, minimap).
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Start = Lake->GetPlayerSpawnTransform();
		Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Start, SP);
		Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Camera->GetCameraComponent()->SetFieldOfView(80.f);
		Model = GetWorld()->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), W(FVector2D(8.f, 0.f), 0.f) + FVector(0, 0, 92.f), FRotator(0, 180.f, 0), SP);
		if (Model)
		{
			Model->SetActorHiddenInGame(true);
		}
		Shots.Add({ TEXT("40_survival_centre"), Look(W(FVector2D(0.f, 0.f), 1.7f), W(FVector2D(20.f, 0.f), 1.2f)), true, false });
		Shots.Add({ TEXT("41_survival_far"), Look(W(FVector2D(-8.f, 0.f), 1.7f), W(FVector2D(20.f, 0.f), 1.2f)), true, false });
		Shots.Add({ TEXT("42_survival_edge"), Look(W(FVector2D(44.f, -6.f), 1.7f), W(FVector2D(60.f, 0.f), 1.2f)) });
		FShot Hud{ TEXT("43_survival_hud"), Start };
		Hud.HudMode = 2;
		Hud.Delay = 2.f;
		Shots.Add(Hud);
		FShot Buy{ TEXT("44_survival_shop"), Start }; // no fog in the shop's room
		Buy.HudMode = 2;
		Buy.MenuScreen = 7;
		Buy.Delay = 0.6f;
		Shots.Add(Buy);
		return;
	}
	const FLakeTerrain::FFrame Yard = T.YardFrame();
	const FVector2D H = FLakeTerrain::HouseLocal();

	const FTransform Spawn = Lake->GetPlayerSpawnTransform();
	Shots.Add({ TEXT("01_yard_view"), FTransform(Spawn.Rotator(), Spawn.GetLocation() + FVector(0, 0, 60)) });
	Shots.Add({ TEXT("02a_grass_ground"), Look(W(Yard.ToWorld(-1.f, 6.f), 1.7f), W(Yard.ToWorld(-2.f, 8.5f), 0.f)) });
	{
		// Out on the meadow towards the fog: the rocks where bushes used to stand.
		const float Theta = T.YardAngle + 0.75f, S = T.ShoreWidth(Theta);
		Shots.Add({ TEXT("02c_meadow_edge"), Look(W(T.PointAt(Theta, S - 9.f), 1.7f), W(T.PointAt(Theta + 0.2f, S - 1.f), 0.6f)) });
	}
	Shots.Add({ TEXT("02_yard_props"), Look(W(Yard.ToWorld(-2.f, 3.f), 1.7f), W(Yard.ToWorld(-9.f, 9.f), 0.8f)) });
	Shots.Add({ TEXT("02b_yard_boulders"), Look(W(Yard.ToWorld(-4.6f, 7.2f), 1.7f), W(Yard.ToWorld(-8.f, 8.4f), 0.4f)) });
	FShot HouseShot{ TEXT("03_house"), Look(W(Yard.ToWorld(H.X + 9.f, H.Y - 16.f), 2.2f), W(Yard.ToWorld(H.X, H.Y + 2.5f), 4.2f)) };
	HouseShot.HouseRuined = 0;
	Shots.Add(HouseShot);
	FShot HouseFront{ TEXT("03a_house_front"), Look(W(Yard.ToWorld(H.X - 3.5f, H.Y - 16.5f), 2.2f), W(Yard.ToWorld(H.X, H.Y + 1.5f), 4.2f)) };
	HouseFront.HouseRuined = 0;
	Shots.Add(HouseFront);
	// The stones of the wall, from 1.5 m away (left of the door, between it and the window).
	FShot HouseWall{ TEXT("03a2_house_wall"), Look(W(Yard.ToWorld(H.X + 6.6f, H.Y + 3.f), 2.2f), W(Yard.ToWorld(H.X + 5.1f, H.Y + 3.6f), 2.1f)) };
	HouseWall.HouseRuined = 0;
	Shots.Add(HouseWall);
	{
		// The hut on chicken legs (World/ChickenHutRules.h): hut frame metres, +Y = its front (towards the lake).
		const FLakeTerrain::FFrame F = T.HutFrame();
		const float Floor = ChickenHutRules::FloorHeight;
		const int32 FirstHut = Shots.Num();
		Shots.Add({ TEXT("03b_hut"), Look(W(F.ToWorld(16.f, 30.f), 1.7f), W(F.ToWorld(3.f, 0.f), 8.f)) });
		Shots.Add({ TEXT("03c_hut_stair_foot"), Look(W(F.ToWorld(21.5f, 3.95f), 1.7f), W(F.ToWorld(4.f, 3.95f), Floor + 1.f)) });
		Shots.Add({ TEXT("03d_hut_porch"), Look(W(F.ToWorld(3.4f, 3.95f), Floor + 1.7f), W(F.ToWorld(1.1f, 2.6f), Floor + 1.2f)) });
		Shots.Add({ TEXT("03e_hut_inside"), Look(W(F.ToWorld(1.2f, 2.f), Floor + 1.65f), W(F.ToWorld(-1.5f, -2.f), Floor + 1.f)) });
		Shots.Add({ TEXT("03f_hut_far"), Look(W(Yard.ToWorld(0.f, 2.f), 1.7f), W(F.ToWorld(0.f, 0.f), 9.f)) });
		for (int32 i = FirstHut; i < Shots.Num(); ++i)
		{
			Shots[i].HutSeconds = 0.f; // where it starts
		}
		FShot Archers{ TEXT("03i_hut_archers"), Look(W(F.ToWorld(6.f, 14.f), 15.f), W(F.ToWorld(0.8f, 2.f), 13.6f)) };
		Archers.HutSeconds = 0.f;
		Archers.Special = 31; // the archers (days 3-11) on the porch and in the room
		// Walking (World/ChickenHutWalk.h): where the route has it then, seen from its side.
		const float WalkT = 32.f;
		ChickenHutWalk::FHutRoute Route = ChickenHutWalk::FHutRoute::Make(T);
		while (Route.GetTime() < WalkT)
		{
			Route.Advance(1.f / 30.f);
		}
		const FVector2D P = Route.GetPos();
		// From the shore between it and the lake (the forest is on the other side).
		const FVector2D ToLake = -T.InlandNormal(P.X, P.Y);
		const FVector2D Along(-ToLake.Y, ToLake.X);
		FShot Walk{ TEXT("03g_hut_walking"), Look(W(P + ToLake * 21.f + Along * 8.f, 2.f), W(P, 7.5f)) };
		Walk.HutSeconds = WalkT;
		Shots.Add(Walk);
		if (FParse::Param(FCommandLine::Get(), TEXT("hutvideo")))
		{
			// From its start to the far end of its walk and a little of its turn there; the camera stands out over
			// the lake facing the middle of that stretch.
			bHutVideo = true;
			VideoStart = 0.f;
			ChickenHutWalk::FHutRoute R = ChickenHutWalk::FHutRoute::Make(T);
			const FVector2D Dock = R.GetPos();
			float EndT = VideoStart;
			while (R.GetTime() < 400.f && !R.IsReturning())
			{
				R.Advance(1.f / 30.f);
				EndT = R.GetTime();
			}
			EndT += 5.f; // turning round at the far end
			int32 FramesParam = 0;
			VideoFrames = FParse::Value(FCommandLine::Get(), TEXT("hutvideoframes="), FramesParam) ? FramesParam : FMath::CeilToInt((EndT - VideoStart) * 30.f);
			ChickenHutWalk::FHutRoute Mid = ChickenHutWalk::FHutRoute::Make(T);
			while (Mid.GetTime() < (VideoStart + EndT) * 0.5f + 6.f)
			{
				Mid.Advance(1.f / 30.f);
			}
			const FVector2D Centre = (Dock + Mid.GetPos()) * 0.5f;
			const FVector2D VideoToLake = -T.InlandNormal(Centre.X, Centre.Y);
			const float GroundZ = W(Dock, 0.f).Z;
			const FVector2D CamXY = Centre + VideoToLake * 46.f;
			VideoCamera = FVector(O.X + CamXY.X * 100.f, O.Y + CamXY.Y * 100.f, GroundZ + 500.f);
			VideoLookZ = GroundZ + 750.f;
			UE_LOG(LogTemp, Log, TEXT("[hutvideo] %d frames from walk second %.1f"), VideoFrames, VideoStart);
		}
		Shots.Add(Archers);
	}
	Shots.Add({ TEXT("05_overview"), Look(W(Yard.ToWorld(0.f, 60.f), 130.f), W(FVector2D(0.f, 40.f), 0.f)) });
	Shots.Add({ TEXT("06_far_shore"), Look(W(T.ShorePoint(UE_HALF_PI) + FVector2D(0.f, 14.f), 1.7f), W(T.ShorePoint(UE_HALF_PI + 0.5f) + FVector2D(0.f, 30.f), 3.f)) });
	{
		// Standing at the invisible boundary, looking along the forest wall.
		const float Th = UE_HALF_PI + 0.25f;
		const FVector2D At = T.PointAt(Th, T.ShoreWidth(Th) + T.BoundaryInset - 6.f);
		const FVector2D Along = T.PointAt(Th + 0.12f, T.ShoreWidth(Th + 0.12f) + T.BoundaryInset);
		Shots.Add({ TEXT("06b_forest_wall"), Look(W(At, 1.7f), W(Along, 6.f)) });
	}
	{
		const FVector2D PierShore = T.ShorePoint(T.YardAngle + 0.75f);
		const FVector2D In = T.InlandNormal(PierShore.X, PierShore.Y);
		const FVector2D Side(In.Y, -In.X);
		Shots.Add({ TEXT("07_pier"), Look(W(PierShore + In * 9.f + Side * 5.f, 1.7f), W(PierShore - In * 10.f, 0.f)) });
		// Standing at its start, looking along the deck (the plank gaps made a moire there); its sides from the shore.
		Shots.Add({ TEXT("07b_pier_deck"), Look(W(PierShore + In * 3.2f + Side * 1.2f, 2.1f), W(PierShore - In * 14.f - Side * 2.f, 0.f)) });
	}

	// Creature model shots: stand it on the lawn and frame it.
	const FVector2D CreatureXY = Yard.ToWorld(6.f, 16.f);
	const FVector Feet = W(CreatureXY, 0.f);
	const FVector Face = Feet + FVector(0, 0, 168.f);
	const FVector Front = (W(Yard.ToWorld(6.f, 12.f), 0.f) - Feet).GetSafeNormal2D();
	FShot Full{ TEXT("08_creature"), Look(Feet + Front * 360.f + FVector(0, 0, 140.f), Feet + FVector(0, 0, 100.f)), true, false };
	FShot Close{ TEXT("09_creature_face"), Look(Face + Front * 85.f + FVector(0, 0, 5.f), Face), true, false };
	FShot Surprised{ TEXT("10_creature_surprised"), Close.View, true, true };
	FShot Confused{ TEXT("10z_creature_confused"), Look(Feet + Front * 420.f + FVector(0, 0, 190.f), Feet + FVector(0, 0, 135.f)), true };
	Confused.Special = 10;
	Shots.Add(Full);
	Shots.Add(Close);
	Shots.Add(Surprised);
	// From 35 m away (over the water).
	Shots.Add({ TEXT("10b_creature_far"), Look(Feet + Front * 3500.f + FVector(0, 0, 170.f), Feet + FVector(0, 0, 100.f)), true, false });
	// From 80 m: still the 3D model.
	Shots.Add({ TEXT("10b2_creature_80m"), Look(Feet + Front * 8000.f + FVector(0, 0, 170.f), Feet + FVector(0, 0, 100.f)), true, false });
	// From 24 m.
	Shots.Add({ TEXT("10b3_creature_24m"), Look(Feet + Front * 2400.f + FVector(0, 0, 170.f), Feet + FVector(0, 0, 100.f)), true, false });
	// The other enemy kinds, one at a time on the same spot.
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Front);
	{
		FShot S{ TEXT("10c_archer"), Look(Feet + Front * 300.f + Side * 150.f + FVector(0, 0, 150.f), Feet + FVector(0, 0, 100.f)) };
		S.Extra = 0;
		Shots.Add(S);
		FShot G{ TEXT("10d_giant"), Look(Feet + Front * 1300.f + FVector(0, 0, 250.f), Feet + FVector(0, 0, 330.f)) };
		G.Extra = 1;
		Shots.Add(G);
		// A giant with one foot up on a big stone (the other foot on the ground, the knee bent).
		const FVector2D Stone = T.BigStones()[1];
		const FVector2D StoneIn = T.InlandNormal(Stone.X, Stone.Y);
		FShot GS{ TEXT("10d2_giant_on_stone"), Look(W(Stone + StoneIn * 9.f, 1.2f), W(Stone, 1.5f)) };
		GS.Extra = 4;
		Shots.Add(GS);
		// The user's Meshy action clips: the giant's club swing (up, landing) and the archer at full draw.
		const FTransform GiantView = Look(Feet + Front * 1100.f + Side * 700.f + FVector(0, 0, 250.f), Feet + FVector(0, 0, 300.f));
		const struct { const TCHAR* Name; int32 Extra; uint8 State; float Progress; } Holds[] = {
			{ TEXT("10d3_giant_club_up"), 5, uint8(FGiantBrain::EState::Windup), 1.f },
			{ TEXT("10d4_giant_club_lands"), 6, uint8(FGiantBrain::EState::Smash), 1.f },
		};
		for (const auto& Hold : Holds)
		{
			FShot A{ Hold.Name, GiantView };
			A.Extra = Hold.Extra;
			Shots.Add(A);
		}
		// The ally (user's Meshy "Hunger's Shadow"): shotgun in hand, axe on his back.
		const FVector AllyFeet = Feet - Side * 600.f; // his own spot, clear of the creatures' capsules
		FShot Ally{ TEXT("10i_ally"), Look(AllyFeet + Front * 330.f + Side * 120.f + FVector(0, 0, 150.f), AllyFeet + FVector(0, 0, 100.f)) };
		Ally.Extra = 9;
		Shots.Add(Ally);
		// A giant mid-jump (the user's Meshy jump clip, as when he hops over a big stone).
		FShot GJ{ TEXT("10d5_giant_jump"), Look(Feet + Front * 1100.f + Side * 900.f + FVector(0, 0, 250.f), Feet + FVector(0, 0, 300.f)) };
		GJ.Extra = 10;
		Shots.Add(GJ);
		FShot AD{ TEXT("10c2_archer_draw"), Look(Feet + Front * 350.f + Side * 120.f + FVector(0, 0, 150.f), Feet + FVector(0, 0, 100.f)) };
		AD.Extra = 7;
		Shots.Add(AD);
		// A spear creature shot dead: falling backwards (the user's death clip), then lying on the ground.
		const FTransform DeathView = Look(Feet + Front * 260.f + Side * 380.f + FVector(0, 0, 140.f), Feet + FVector(0, 0, 50.f));
		FShot D1{ TEXT("10i_spear_dying"), DeathView };
		D1.Extra = 8;
		D1.bKillExtra = true;
		D1.Delay = 1.3f;
		Shots.Add(D1);
		FShot D2{ TEXT("10j_spear_dead"), DeathView };
		D2.Extra = 8;
		D2.Delay = 3.4f;
		Shots.Add(D2);
		FShot Br{ TEXT("10k_brute"), Look(Feet + Front * 480.f + Side * 120.f + FVector(0, 0, 180.f), Feet + FVector(0, 0, 140.f)) };
		Br.Extra = 11;
		Shots.Add(Br);
		FShot Ru{ TEXT("10l_runner"), Look(Feet + Front * 300.f + Side * 90.f + FVector(0, 0, 120.f), Feet + FVector(0, 0, 75.f)) };
		Ru.Extra = 12;
		Shots.Add(Ru);
		FShot F{ TEXT("10e_flyer"), Look(Feet + Front * 550.f + Side * 200.f + FVector(0, 0, 350.f), Feet + FVector(0, 0, 590.f)) };
		F.Extra = 2;
		Shots.Add(F);
		FShot F2{ TEXT("10f_flyer_close"), Look(Feet + Front * 230.f + FVector(0, 0, 640.f), Feet + FVector(0, 0, 600.f)) };
		F2.Extra = 2;
		Shots.Add(F2);
		FShot Sn{ TEXT("10g_snake"), Look(Feet + Front * 650.f + Side * 300.f + FVector(0, 0, 380.f), Feet + Side * 300.f) };
		Sn.Extra = 3;
		Shots.Add(Sn);
		FShot Sh{ TEXT("10h_snake_head"), Look(Feet + Front * 170.f - Side * 90.f + FVector(0, 0, 70.f), Feet + FVector(0, 0, 25.f)) };
		Sh.Extra = 3;
		Shots.Add(Sh);
		// The user's Meshy enemies (Dec 2026).
		const struct { const TCHAR* Name; int32 Extra; FVector Eye; FVector At; } Meshy[] = {
			{ TEXT("10p_slime"), 13, Front * 380.f + Side * 120.f + FVector(0, 0, 170.f), FVector(0, 0, 50.f) },
			{ TEXT("10q_anaconda"), 14, Front * 1300.f + Side * 800.f + FVector(0, 0, 900.f), Side * 800.f },
			{ TEXT("10q2_anaconda_head"), 14, Front * 300.f - Side * 150.f + FVector(0, 0, 160.f), FVector(0, 0, 40.f) },
			{ TEXT("10r_mosquito"), 15, Front * 380.f + Side * 150.f + FVector(0, 0, 260.f), FVector(0, 0, 300.f) },
			{ TEXT("10s_twisted_tree"), 16, Front * 850.f + Side * 200.f + FVector(0, 0, 260.f), FVector(0, 0, 230.f) },
		};
		for (const auto& M : Meshy)
		{
			FShot X{ M.Name, Look(Feet + M.Eye, Feet + M.At) };
			X.Extra = M.Extra;
			Shots.Add(X);
		}
	}
	Shots.Add(Confused); // (the last one of this creature)
	FShot Menu{ TEXT("11_menu"), Spawn };
	Menu.HudMode = 1;
	Shots.Add(Menu);
	FShot Hud{ TEXT("12_hud"), Spawn };
	Hud.HudMode = 2;
	Shots.Add(Hud);
	// Weapons in use (the game is running from the HUD shot on): a wall going up, then shots in flight and landing.
	auto Firing = [&](const TCHAR* Name, EWeapon W, float Pitch, float Delay)
	{
		FShot F{ Name, Spawn };
		F.HudMode = 2;
		F.FireWeapon = int32(W);
		F.Pitch = Pitch;
		F.Delay = Delay;
		Shots.Add(F);
	};
	Firing(TEXT("13_wall_gun"), EWeapon::WallGun, -6.f, 1.5f);
	Firing(TEXT("14_muzzle_fire"), EWeapon::Shotgun, -3.f, 0.03f);
	Firing(TEXT("15_tracers"), EWeapon::Pistol, -4.f, 0.07f);
	Firing(TEXT("16_impact_wall"), EWeapon::Shotgun, -3.f, 0.3f);
	Firing(TEXT("17_impact_ground"), EWeapon::Pistol, -12.f, 0.3f);
	Firing(TEXT("17b_bullet_line"), EWeapon::Sniper, -1.f, 0.35f);
	Firing(TEXT("17b2_rifle"), EWeapon::Rifle, -3.f, 0.03f);
	Firing(TEXT("17b3_machine_gun"), EWeapon::MachineGun, -3.f, 0.25f);
	Firing(TEXT("17c_rocket_flying"), EWeapon::Rocket, 0.f, 0.25f);
	Firing(TEXT("17d_rocket_boom"), EWeapon::Rocket, -9.f, 0.4f);
	Firing(TEXT("17e_grenade"), EWeapon::LongGrenade, 8.f, 0.3f);
	Firing(TEXT("17f_dynamite_hand"), EWeapon::Dynamite, 8.f, 1.2f);
	{
		FShot D{ TEXT("17g_damage_arrows"), Spawn };
		D.HudMode = 2;
		D.Special = 1;
		D.Delay = 0.3f;
		Shots.Add(D);
		FShot F{ TEXT("17h_last_two_minutes"), Spawn };
		F.HudMode = 2;
		F.Special = 2;
		F.Delay = 0.8f;
		Shots.Add(F);
		FShot C4{ TEXT("17i_c4_shrapnel"), Spawn };
		C4.HudMode = 2;
		C4.Special = 3;
		C4.Pitch = -6.f;
		C4.Delay = 0.45f;
		Shots.Add(C4);
	}
	// The special items of the Lake (SpecialItems.h): the new models in hand, the dark laser, the chicken being eaten, all
	// 14 lying near the spawn on day 14.
	Firing(TEXT("66_special_confusion"), EWeapon::Confusion, 0.f, 0.15f);
	Firing(TEXT("66b_special_wire"), EWeapon::WireGun, -4.f, 0.12f);
	Firing(TEXT("66c_special_swap"), EWeapon::SwapGun, 2.f, 0.1f);
	Firing(TEXT("66d_special_dark_laser"), EWeapon::DarkLaser, -5.f, 0.1f);
	Firing(TEXT("66d2_special_chicken"), EWeapon::Thighs, 0.f, 0.8f);
	for (const int32 Which : { 76, 77 })
	{
		FShot F{ Which == 76 ? TEXT("87g_grass_full_tufts") : TEXT("87h_grass_simple_tufts"), Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = 1.5f;
		Shots.Add(F);
	}
	for (const int32 Which : { 994, 995, 993 })
	{
		// Along the shore with the rifle: aiming, not aiming, not aiming with the 2D grass on the whole map.
		static const TCHAR* const Names[] = { TEXT("87o_rifle_aim"), TEXT("87p_rifle"), TEXT("87q_rifle_grass_field") };
		const FLakeTerrain& Land = Lake->GetTerrain();
		auto At = [&](float Th, float D)
		{
			const FVector2D S = Land.ShorePoint(Th);
			const FVector2D XY = (S + Land.InlandNormal(S.X, S.Y) * D) * 100.f + FVector2D(Lake->GetActorLocation());
			return FVector(XY, Lake->GetGroundZ(XY));
		};
		const FVector From = At(1.7f, 9.f) + FVector(0, 0, 100.f);
		FShot F{ Names[Which - 993], FTransform((At(2.3f, 14.f) + FVector(0, 0, 100.f) - From).Rotation(), From) };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = 2.f;
		Shots.Add(F);
	}
	for (int32 i = 0; i < 4; ++i)
	{
		// The bare trees in the fog, from the invisible wall and from the meadow, as in the game and all in their simplest version.
		static const TCHAR* const Names[] = { TEXT("87i_fog_trees"), TEXT("87j_fog_trees_simplest"), TEXT("87l_fog_far"), TEXT("87m_fog_far_simplest") };
		const FLakeTerrain& Land = Lake->GetTerrain();
		const float Edge = Land.BoundaryDistance(1.7f);
		auto At = [&](float Th, float D)
		{
			const FVector2D S = Land.ShorePoint(Th);
			const FVector2D XY = (S + Land.InlandNormal(S.X, S.Y) * D) * 100.f + FVector2D(Lake->GetActorLocation());
			return FVector(XY, Lake->GetGroundZ(XY));
		};
		const FVector From = At(1.7f, Edge - (i < 2 ? 1.f : 14.f)) + FVector(0, 0, 100.f);
		FShot F{ Names[i], FTransform((At(1.78f, Edge + 3.f) + FVector(0, 0, 250.f) - From).Rotation(), From) };
		F.HudMode = 2;
		F.Special = 990 + i % 2;
		F.Delay = 1.5f;
		Shots.Add(F);
	}
	for (const int32 Which : { 74, 75, 70, 71 })
	{
		// The meadow far away through the sniper's scope: the 2D grass of the whole map; 74, 75 bare ground.
		static const TCHAR* const Names[] = { TEXT("87a_scope_grass"), TEXT("87b_scope_grass_2"), nullptr, nullptr, TEXT("87e_scope_bare"), TEXT("87f_scope_bare_2") };
		auto On = [&](float Th, float D)
		{
			const FVector2D S = Lake->GetTerrain().ShorePoint(Th);
			const FVector2D XY = (S + Lake->GetTerrain().InlandNormal(S.X, S.Y) * D) * 100.f + FVector2D(Lake->GetActorLocation());
			return FVector(XY, Lake->GetGroundZ(XY));
		};
		const FVector From = On(1.7f, 15.f) + FVector(0, 0, 100.f);
		const FVector To = Which % 2 == 0 ? On(2.45f, 20.f) : On(2.1f, 18.f);
		FShot F{ Names[Which - 70], FTransform((To - From - FVector(0, 0, 70.f)).Rotation(), From) };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = 2.5f;
		Shots.Add(F);
	}
	for (const int32 Which : { 42, 43, 44, 45 })
	{
		// Reloading: out of sight (the longest guns too), coming up again; FIRE held with no bullets left.
		static const TCHAR* const Names[] = { TEXT("86b_reload_sniper"), TEXT("86c_reload_rocket"), TEXT("86d_reload_done"), TEXT("86e_no_ammo") };
		FShot F{ Names[Which - 42], Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = 0.1f;
		Shots.Add(F);
	}
	for (const int32 Which : { 21, 22 })
	{
		FShot F{ Which == 21 ? TEXT("66g_special_dash_ready") : TEXT("66h_special_dash"), Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = Which == 21 ? 0.6f : 0.08f;
		Shots.Add(F);
	}
	for (const int32 Which : { 8, 25 })
	{
		FShot F{ Which == 8 ? TEXT("66e_special_eating") : TEXT("66f_special_day14"), Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Pitch = Which == 25 ? -12.f : 0.f;
		F.Delay = Which == 8 ? 2.6f : 1.2f;
		Shots.Add(F);
	}
	for (const int32 Which : { 23, 24 })
	{
		// Rage with its number on screen, then instinct with its map.
		FShot F{ Which == 23 ? TEXT("66i_special_rage") : TEXT("66j_special_instinct"), Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = 1.2f;
		Shots.Add(F);
	}
	for (const int32 Which : { 80, 81 })
	{
		// One of the player's landmines in the grass ahead (its light blinks), then blowing up among enemies.
		FShot F{ Which == 80 ? TEXT("66k_landmine") : TEXT("66l_landmine_blast"), Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Pitch = -9.f;
		F.Delay = Which == 80 ? 0.6f : 0.25f;
		Shots.Add(F);
	}
	{
		// Day 14's special items lying to the right of the spawn (the last of them: the barrels).
		FShot F{ TEXT("66f2_special_day14_side"), Spawn };
		F.HudMode = 2;
		F.Special = 89;
		F.Pitch = -10.f;
		F.Delay = 1.2f;
		Shots.Add(F);
	}
	for (const int32 Which : { 82, 83 })
	{
		// Marking places for the next mission's landmines (the second: the invisible ones).
		FShot F{ Which == 82 ? TEXT("66q_planting") : TEXT("66r_planting_invisible"), Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = 1.2f;
		Shots.Add(F);
	}
	for (const int32 Which : { 85, 86, 87, 88 })
	{
		// The red barrels: one in the arms and one put down, five standing about, the first of them going off, the whole row.
		static const TCHAR* const Names[] = { TEXT("66m_special_barrel"), TEXT("66n_special_barrels"), TEXT("66o_special_barrel_blast"), TEXT("66p_special_barrel_chain") };
		FShot F{ Names[Which - 85], Spawn };
		F.HudMode = 2;
		F.Special = Which;
		F.Delay = Which < 87 ? 1.2f : Which == 87 ? 0.3f : 0.75f;
		Shots.Add(F);
	}
	const TCHAR* MenuNames[] = { TEXT("18_pause"), TEXT("19_settings"), TEXT("19b_codes"), TEXT("19c_save"), TEXT("19d_day_end"), TEXT("19e_shop_upgrade"),
		TEXT("19f_shop_buy"), TEXT("19g_load"), TEXT("19h_test_setup"), TEXT("19i_info_waves"), TEXT("19j_info_survival"), TEXT("19k_info_dps"), TEXT("19l_survival_maps"), TEXT("19m_mission_11_free"), TEXT("19n_privacy"), TEXT("19o_load_menu"), TEXT("19p_lake_victory"), TEXT("19q_extras"), TEXT("19r_lake_victory_old_save"),
		TEXT("19s_special_choice"), TEXT("19t_special_days"), TEXT("19u_special_none"), TEXT("19v_extras_locked"), TEXT("19w_new_game_shop"), TEXT("19x_how_to_play"), TEXT("19y_new_game_after_death"), TEXT("19z_special_instinct"), TEXT("19z2_special_rage"), TEXT("19z3_shop_no_upgrades"), TEXT("19z4_difficulty"), TEXT("19z5_difficulty_more"), TEXT("19z6_labyrinth_grid"), TEXT("19z7_multi"), TEXT("19z8_multi_maps"), TEXT("19z9_labyrinth_code"), TEXT("19za_labyrinth_all_open"), TEXT("19zb_main_menu"), TEXT("19zc_special_landmines"), TEXT("19zd_special_landmines_invisible"), TEXT("19zg_special_barrels"), TEXT("19zh_special_barrels_stay"), TEXT("19zi_tutorial_ask"), TEXT("19zj_rate_app"), TEXT("19zk_settings_general"),
		TEXT("19zl_join_code"), TEXT("19zm_open_games"), TEXT("19zn_settings_multiplayer") };
	for (int32 Screen = 1; Screen <= UE_ARRAY_COUNT(MenuNames); ++Screen)
	{
		FShot M{ MenuNames[Screen - 1], Spawn };
		M.HudMode = 2;
		M.MenuScreen = Screen;
		M.Delay = Screen == 24 ? 0.02f : 0.6f; // (24: right after the tap: the room must be there at once)
		Shots.Add(M);
	}
	Shots.StableSort([](const FShot& A, const FShot& B) { return A.MenuScreen != 26 && B.MenuScreen == 26; }); // it reloads the map: last

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Spawn, P);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	Camera->GetCameraComponent()->SetFieldOfView(80.f);
	Model = GetWorld()->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), Feet + FVector(0, 0, 92.f), Front.Rotation(), P);
	if (Model)
	{
		Model->SetActorTickEnabled(true);
		Model->HoldActionForShots(0, 0.f); // stays on its spot (it used to walk off towards the ally's showcase spot)
		Model->SetActorHiddenInGame(true);
	}
	for (const EEnemyKind K : { EEnemyKind::Archer, EEnemyKind::Giant, EEnemyKind::Flyer })
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->SetKind(K, 6.f);
			const float Up = C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + (K == EEnemyKind::Flyer ? 500.f : 2.f);
			C->FinishSpawning(FTransform(Front.Rotation(), Feet + FVector(0, 0, Up)));
			C->SetActorHiddenInGame(true);
		}
		Extras.Add(C);
	}
	// The snake lies across the view: head on the spot, body stretching off to one side.
	ASnakeEnemy* Snake = GetWorld()->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), FTransform(Side.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Snake)
	{
		Snake->SetLength(7.f);
		Snake->FinishSpawning(FTransform((-Side).Rotation(), Feet + FVector(0, 0, Snake->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
		Snake->SetActorHiddenInGame(true);
	}
	Extras.Add(Snake);
	{
		// Extra 4: a 6 m giant standing beside a big stone, facing the camera, its right foot over the stone.
		const FVector2D Stone = T.BigStones()[1];
		const FVector2D In = T.InlandNormal(Stone.X, Stone.Y);
		const FVector2D Right(-In.Y, In.X); // the giant faces +In (towards the camera); its right is this way
		const FVector2D At = Stone - Right * 0.6f;
		AEnemyCreature* G = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FVector(In, 0.f).Rotation(), W(At, 0.f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (G)
		{
			G->SetKind(EEnemyKind::Giant, 6.f);
			G->HoldActionForShots(uint8(FGiantBrain::EState::Approach), 0.f); // stays put for the picture
			// Dropped from above, so the capsule settles on the stone's edge instead of being pushed out of it.
			G->FinishSpawning(FTransform(FVector(In, 0.f).Rotation(), W(At, 1.5f) + FVector(0, 0, G->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())));
			G->SetActorHiddenInGame(true);
		}
		Extras.Add(G);
	}
	// Extras 5-7: two giants held mid-swing (club up, club landing) and an archer held at full draw.
	const struct { EEnemyKind Kind; uint8 State; float Progress; } Held[] = {
		{ EEnemyKind::Giant, uint8(FGiantBrain::EState::Windup), 1.f },
		{ EEnemyKind::Giant, uint8(FGiantBrain::EState::Smash), 1.f },
		{ EEnemyKind::Archer, uint8(FArcherBrain::EState::Draw), 1.f },
	};
	for (const auto& Pose : Held)
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->SetKind(Pose.Kind, 6.f);
			C->FinishSpawning(FTransform(Front.Rotation(), Feet + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
			C->HoldActionForShots(Pose.State, Pose.Progress);
			C->SetActorHiddenInGame(true);
		}
		Extras.Add(C);
	}
	// Extra 8: a spear creature to shoot dead.
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->SetKind(EEnemyKind::Spear);
			C->FinishSpawning(FTransform(Front.Rotation(), Feet + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
			C->HoldActionForShots(0, 0.f);
			C->SetActorHiddenInGame(true);
		}
		Extras.Add(C);
	}
	// Extra 9: the ally, standing (ignores the creatures around him).
	{
		AAllyFighter* A = GetWorld()->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), Feet - Side * 600.f + FVector(0, 0, FighterRules::HeightCm * 0.5f + 2.f), Front.Rotation(), P);
		if (A)
		{
			A->bShowcase = true;
			UE_LOG(LogTemp, Log, TEXT("[shots] ally spawned at %s (feet %s)"), *A->GetActorLocation().ToString(), *Feet.ToString());
			A->SetActorHiddenInGame(true);
		}
		Extras.Add(A);
	}
	// Extra 10: a 6 m giant held in the air in his jump.
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Side.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->SetKind(EEnemyKind::Giant, 6.f);
			C->FinishSpawning(FTransform(Side.Rotation(), Feet + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
			C->HoldJumpForShots(0.36f);
			C->SetActorHiddenInGame(true);
		}
		Extras.Add(C);
	}
	// Extras 11-12: a brute and a runner (the same model as the spear creature, sized and tinted).
	for (const EEnemyVariant V : { EEnemyVariant::Brute, EEnemyVariant::Runner })
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->SetKind(EEnemyKind::Spear);
			C->SetVariant(V);
			C->FinishSpawning(FTransform(Front.Rotation(), Feet + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
			C->HoldActionForShots(0, 0.f);
			C->SetActorHiddenInGame(true);
		}
		Extras.Add(C);
	}
	// Extras 13-16: the user's Meshy enemies of Dec 2026 (slime, anaconda, mosquito, twisted tree).
	{
		auto Finish = [&](AEnemyBase* E, const FRotator& Facing, float Up)
		{
			if (E)
			{
				E->FinishSpawning(FTransform(Facing, Feet + FVector(0, 0, E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Up)));
				E->SetActorHiddenInGame(true);
				E->GetCharacterMovement()->DisableMovement(); // posing on the spot (they still animate)
			}
			Extras.Add(E);
		};
		const ESpawnActorCollisionHandlingMethod Always = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASlimeEnemy* Slime = GetWorld()->SpawnActorDeferred<ASlimeEnemy>(ASlimeEnemy::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, Always);
		Finish(Slime, Front.Rotation(), 2.f);
		ASnakeEnemy* Anaconda = GetWorld()->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), FTransform((-Side).Rotation(), Feet), nullptr, nullptr, Always);
		if (Anaconda)
		{
			Anaconda->MakeAnaconda();
		}
		Finish(Anaconda, (-Side).Rotation(), 2.f);
		AMosquitoEnemy* Mosquito = GetWorld()->SpawnActorDeferred<AMosquitoEnemy>(AMosquitoEnemy::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, Always);
		if (Mosquito)
		{
			Mosquito->SetFlyHeight(2.5f);
		}
		Finish(Mosquito, Front.Rotation(), 250.f);
		ATreeEnemy* Tree = GetWorld()->SpawnActorDeferred<ATreeEnemy>(ATreeEnemy::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, Always);
		if (Tree)
		{
			Tree->MakeSentinel();
		}
		Finish(Tree, Front.Rotation(), 2.f);
	}
	// A 6 m giant with a rock over his head, about to throw it.
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->SetKind(EEnemyKind::Giant, 6.f);
			C->FinishSpawning(FTransform(Front.Rotation(), Feet + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
			C->HoldStoneForShots();
			C->SetActorHiddenInGame(true);
			const FVector Eye = Feet + Front * 1100.f + Side * 700.f + FVector(0, 0, 250.f);
			FShot R{ TEXT("10d6_giant_rock"), FTransform((Feet + FVector(0, 0, 380.f) - Eye).Rotation(), Eye) };
			R.Extra = Extras.Add(C);
			Shots.Add(R);
		}
	}
	// The spider, held just above the grass that would hide it.
	if (ASpiderEnemy* Spider = GetWorld()->SpawnActorDeferred<ASpiderEnemy>(ASpiderEnemy::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		const FVector At = Feet + FVector(0, 0, 110.f);
		Spider->FinishSpawning(FTransform(Front.Rotation(), At));
		Spider->GetCharacterMovement()->DisableMovement();
		Spider->SetActorHiddenInGame(true);
		FShot S{ TEXT("10t_spider"), Look(At + Front * 230.f + Side * 170.f + FVector(0, 0, 110.f), At) };
		S.Extra = Extras.Add(Spider);
		Shots.Add(S);
	}
	// Day 14's bosses: the brute with the axe (carried, chop up / landing, leap in the air / landed) and the giant with the
	// bow (front, back, short + long draw, eating a drumstick, dying, dead).
	{
		auto Add = [&](const TCHAR* Name, bool bBow, const FVector& Facing, float Right, TFunctionRef<void(AEnemyCreature*)> Pose)
		{
			AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing.Rotation(), Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!C)
			{
				return;
			}
			if (bBow)
			{
				C->MakeBowGiant();
			}
			else
			{
				C->MakeCastleBossBrute();
			}
			C->FinishSpawning(FTransform(Facing.Rotation(), Feet + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
			C->GetCharacterMovement()->DisableMovement();
			Pose(C);
			C->SetActorHiddenInGame(true);
			const float Tall = bBow ? 600.f : 520.f;
			FShot B{ Name, Look(Feet + Front * Tall * 1.7f + Side * Tall * Right + FVector(0, 0, Tall * 0.5f), Feet + FVector(0, 0, Tall * 0.52f)) };
			B.Extra = Extras.Add(C);
			Shots.Add(B);
		};
		using EBrute = FCreatureBrain::EState;
		using EBow = FBowGiantBrain::EState;
		Add(TEXT("10m1_brute_axe"), false, Front, 0.5f, [](AEnemyCreature* C) { C->HoldActionForShots(uint8(EBrute::Chase), 0.f); });
		Add(TEXT("10m2_brute_chop_up"), false, Front, 1.f, [](AEnemyCreature* C) { C->HoldActionForShots(uint8(EBrute::StabWindup), 0.6f); });
		Add(TEXT("10m3_brute_chop_lands"), false, Front, 1.f, [](AEnemyCreature* C) { C->HoldActionForShots(uint8(EBrute::Stab), 1.f); });
		Add(TEXT("10m4_brute_leap_air"), false, Front, 1.f, [](AEnemyCreature* C) { C->HoldLeapForShots(0.6f, -1.f); });
		Add(TEXT("10m5_brute_leap_lands"), false, Front, 1.f, [](AEnemyCreature* C) { C->HoldLeapForShots(1.f, 0.05f); });
		Add(TEXT("10n1_bow_giant"), true, Front, 0.4f, [](AEnemyCreature* C) { C->HoldBowForShots(EBow::Approach, 0.f); });
		Add(TEXT("10n2_bow_giant_back"), true, -Front, 0.5f, [](AEnemyCreature* C) { C->HoldBowForShots(EBow::Approach, 0.f); });
		Add(TEXT("10n3_bow_giant_near_shot"), true, Front, 0.9f, [](AEnemyCreature* C) { C->HoldBowForShots(EBow::DrawNear, 0.92f); });
		Add(TEXT("10n4_bow_giant_far_shot"), true, Front, 0.9f, [](AEnemyCreature* C) { C->HoldBowForShots(EBow::DrawFar, 0.92f); });
		Add(TEXT("10n5_bow_giant_eats"), true, Front, 0.4f, [](AEnemyCreature* C) { C->HoldBowForShots(EBow::Eat, 0.5f); });
		Add(TEXT("10n6_bow_giant_dying"), true, Front, 1.2f, [](AEnemyCreature* C) { C->HoldBowForShots(EBow::Approach, 0.f); });
		if (Shots.Last().Name.StartsWith(TEXT("10n6")))
		{
			Shots.Last().bKillExtra = true;
			Shots.Last().Delay = 1.2f;
			FShot Dead = Shots.Last();
			Dead.Name = TEXT("10n7_bow_giant_dead");
			Dead.bKillExtra = false;
			Dead.Delay = 3.5f;
			Shots.Add(Dead);
		}
		// A tree being struck down (Special 8): in mid-fall, then lying.
		const TArray<ALakeWorld::FFellableTree>& Trees = Lake->GetFellableTrees();
		int32 Nearest = INDEX_NONE;
		for (int32 i = 0; i < Trees.Num(); ++i)
		{
			Nearest = Nearest == INDEX_NONE || FVector::Dist2D(Trees[i].MeshT.GetLocation(), Feet) < FVector::Dist2D(Trees[Nearest].MeshT.GetLocation(), Feet) ? i : Nearest;
		}
		if (Nearest != INDEX_NONE)
		{
			const FVector Foot = Trees[Nearest].MeshT.GetLocation();
			FShot T1{ TEXT("32_tree_standing"), Look(Foot + Front * 1500.f + FVector(0, 0, 250.f), Foot + FVector(0, 0, 250.f)) };
			Shots.Add(T1);
			FShot T2 = T1;
			T2.Name = TEXT("32b_tree_falling");
			T2.Special = 8;
			T2.Extra = -1;
			T2.Delay = 1.1f;
			Shots.Add(T2);
			FShot T3 = T1;
			T3.Name = TEXT("32c_tree_lies");
			T3.Delay = 2.f;
			Shots.Add(T3);
			TreeToFell = Nearest;
		}
	}
	// Day 14 as it is played: the briefing, the giant with the bow on his way with his health bar, an arrow in the ground.
	{
		FShot Brief{ TEXT("33_day14_briefing"), Look(Feet, Feet + Front) };
		Brief.HudMode = 2;
		Brief.Special = 9;
		Shots.Add(Brief);
		for (const int32 D : { 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 })
		{
			FShot Other{ FString::Printf(TEXT("35_day%02d_briefing"), D), Brief.View };
			Other.HudMode = 2;
			Other.Special = 32;
			Other.LakeDay = D;
			Shots.Add(Other);
		}
		// The same after a load: with the SHOP.
		for (const int32 D : { 3, 14 })
		{
			FShot Loaded{ FString::Printf(TEXT("35c_day%02d_loaded"), D), Brief.View };
			Loaded.HudMode = 2;
			Loaded.Special = 32;
			Loaded.LakeDay = D;
			Shots.Add(Loaded);
		}
		FShot Night{ TEXT("35b_day06_played"), Brief.View };
		Night.HudMode = 2;
		Night.Special = 33;
		Night.LakeDay = 6;
		Night.Delay = 8.f;
		Shots.Add(Night);
		// Day 1 before the first kill: the red arrow to the closest enemy, looking ahead and to the side.
		for (const bool bTurned : { false, true })
		{
			FShot Pointer{ bTurned ? TEXT("36b_day01_enemy_arrow_turned") : TEXT("36a_day01_enemy_arrow"), Brief.View };
			Pointer.HudMode = 2;
			Pointer.Special = bTurned ? 36 : 35;
			Pointer.LakeDay = 1;
			Pointer.Delay = 2.f;
			Shots.Add(Pointer);
		}
		// Day 1 with its last 3 enemies left: the minimap comes up with their red dots.
		FShot LastThree{ TEXT("36_day01_last_three"), Brief.View };
		LastThree.HudMode = 2;
		LastThree.Special = 33;
		LastThree.LakeDay = 1;
		LastThree.Delay = 2.f;
		Shots.Add(LastThree);
		FShot Day{ TEXT("33b_day14_bow_giant"), Brief.View };
		Day.HudMode = 2;
		Day.Special = 10;
		Day.Delay = 5.6f;
		Shots.Add(Day);
		FShot Brute{ TEXT("33c_day14_brute"), Brief.View };
		Brute.HudMode = 2;
		Brute.Special = 11;
		Brute.Delay = 2.6f;
		Shots.Add(Brute);
		// The day's real ending: the giant dies, the brute comes by himself, dies, the banner, the victory screen.
		// The archers in the hut: two shooting from the porch; then those two killed and the waiting ones on their way out.
		for (const int32 Special : { 18, 19 })
		{
			FShot Hut = Brute;
			Hut.Name = Special == 18 ? TEXT("33g_day14_hut_archers") : TEXT("33h_day14_hut_relief");
			Hut.Special = Special;
			Hut.Delay = Special == 18 ? 6.f : 1.6f;
			Shots.Add(Hut);
		}
		const struct { const TCHAR* Name; int32 Special; float Delay; } End[] = { { TEXT("33d_day14_giant_dead"), 13, 7.f }, { TEXT("33d2_day14_fire_breathers"), 53, 0.05f }, { TEXT("33d3_day14_fire_breathers_near"), 53, 0.05f }, { TEXT("33d4_day14_fire_breathers_dead"), 54, 6.5f }, { TEXT("33e_day14_brute_dead"), 14, 1.5f }, { TEXT("33e2_day14_all_flee"), 15, 5.f }, { TEXT("33e3_day14_crocodile"), 50, 1.2f }, { TEXT("33e4_day14_crocodile_near"), 50, 0.8f }, { TEXT("33e5_day14_crocodile_dead"), 51, 1.2f }, { TEXT("33f_day14_victory"), 15, 4.f } };
		for (const auto& E : End)
		{
			FShot X{ E.Name, Brief.View };
			X.HudMode = 2;
			X.Special = E.Special;
			X.Delay = E.Delay;
			Shots.Add(X);
		}
		FShot Arrow{ TEXT("34_giant_arrow"), Look(Feet + Front * 700.f + Side * 200.f + FVector(0, 0, 170.f), Feet + FVector(0, 0, 60.f)) };
		Arrow.Special = 16;
		Arrow.Delay = 1.5f;
		Shots.Insert(Arrow, 0);
	}
	if (FString Wanted; FParse::Value(FCommandLine::Get(), TEXT("shots="), Wanted, false) && Wanted.Contains(TEXT("fight")))
	{
		// Two of the big ones fighting each other for real (one is confused), each picture as a blow lands.
		const TCHAR* const Names[] = { TEXT("4v8"), TEXT("6v6"), TEXT("8v4"), TEXT("brute_v6"), TEXT("6vbrute"), TEXT("lake") };
		for (int32 i = 0; i < int32(UE_ARRAY_COUNT(Names)); ++i)
		{
			for (int32 k = 0; k < 4; ++k)
			{
				const FVector From = k % 2 == 0 ? Front * 1500.f + FVector(0, 0, 400.f) : Front * 900.f + FVector(0, 0, 1500.f);
				FShot S{ FString::Printf(TEXT("fight_%s_%d"), Names[i], k), Look(Feet + From, Feet + FVector(0, 0, 250.f)) };
				if (i == 5)
				{
					// Two spear enemies swimming in the lake.
					const FVector Water = W(T.PointAt(0.4f, -18.f), 0.f);
					S.View = Look(Water + Front * 1500.f + FVector(0, 0, 400.f), Water + FVector(0, 0, 250.f));
					S.Fov = 35.f;
				}
				S.Special = 70 + i;
				S.bCreature = k > 0; // (the same two go on)
				S.Delay = k == 0 ? 4.f : 0.9f;
				Shots.Add(S);
			}
		}
	}
	if (FString Wanted; FParse::Value(FCommandLine::Get(), TEXT("shots="), Wanted, false) && Wanted.Contains(TEXT("grip")))
	{
		AddGripShots(Feet, Front);
	}
	// Several of them share the spot (hidden ones still collide): they must not stand on each other's heads.
	for (AActor* E : Extras)
	{
		if (const ACharacter* Ch = Cast<ACharacter>(E))
		{
			Ch->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}
	}

	{
		// The old tree in the yard: whole, from where a player stands, the bark close up, up into the crown.
		const FVector2D At = ALakeWorld::OldTreeLocal();
		const FVector2D Tree = Yard.ToWorld(At.X, At.Y);
		Shots.Add({ TEXT("80_old_tree"), Look(W(Yard.ToWorld(At.X - 4.f, At.Y - 16.f), 1.7f), W(Tree, 5.6f)) });
		Shots.Add({ TEXT("80b_old_tree_side"), Look(W(Yard.ToWorld(At.X - 1.5f, At.Y + 13.f), 1.7f), W(Tree, 6.3f)) });
		// The yard's trees from the footpath: with -treenear=5 all of them are pictures, with -treenear=300 all are models; both must look alike.
		const float PathAt = T.YardAngle + 0.55f, PathAt2 = T.YardAngle - 0.45f;
		Shots.Add({ TEXT("80c_trees"), Look(W(T.PointAt(PathAt, T.PathOffset(PathAt)), 1.7f), W(Tree, 5.f)) });
		Shots.Add({ TEXT("80d_trees"), Look(W(T.PointAt(PathAt2, T.PathOffset(PathAt2)), 1.7f), W(Tree, 5.f)) });
		Shots.Add({ TEXT("81_old_tree_trunk"), Look(W(Yard.ToWorld(At.X - 1.2f, At.Y - 4.2f), 1.7f), W(Tree, 1.7f)) });
		Shots.Add({ TEXT("81b_old_tree_trunk_lit"), Look(W(Yard.ToWorld(At.X - 1.5f, At.Y + 4.f), 1.7f), W(Tree, 1.8f)) });
		Shots.Add({ TEXT("82_old_tree_up"), Look(W(Yard.ToWorld(At.X - 1.5f, At.Y - 3.f), 1.7f), W(Tree, 6.f)) });
	}
	{
		// The landmines going off under the player: on the pier, on the house's roof (Special 40; the last one kills).
		const float A = T.YardAngle + FLakeTerrain::PierAngleOffset;
		const FVector2D S = T.ShorePoint(A), In = T.InlandNormal(S.X, S.Y);
		const FVector2D RoofAt = Yard.ToWorld(H.X, H.Y + 4.f);
		const FTransform Roof = Look(O + FVector(RoofAt.X, RoofAt.Y, T.HouseBaseZ() + 11.f) * 100.f, W(Yard.ToWorld(H.X, H.Y - 30.f), 0.f));
		const struct { const TCHAR* Name; float Delay; } Mines[] = { { TEXT("85a_mine_roof"), 0.12f }, { TEXT("85b_mine_roof"), 0.35f },
			{ TEXT("85c_mine_roof"), 0.7f }, { TEXT("85d_mine_roof"), 1.4f }, { TEXT("85f_mine_death"), 0.6f } };
		for (const auto& Mine : Mines)
		{
			FShot F{ Mine.Name, Roof };
			F.HudMode = 2;
			F.Special = 40;
			F.Delay = Mine.Delay;
			Shots.Add(F);
		}
	}
	{
		// The footpath's ground (T_Path), along the path and down at the feet, and the one from the house door.
		const auto OnPath = [&](float Theta) { const FVector2D P = T.ShorePoint(Theta); return FVector2D(P + T.InlandNormal(P.X, P.Y) * T.PathOffset(Theta)); };
		Shots.Add({ TEXT("83_path"), Look(W(OnPath(0.6f), 1.7f), W(OnPath(0.75f), 0.4f)) });
		Shots.Add({ TEXT("83b_path_feet"), Look(W(OnPath(0.6f), 1.7f), W(OnPath(0.625f), 0.f)) });
		Shots.Add({ TEXT("83c_path_house"), Look(W(Yard.ToWorld(H.X, H.Y - 13.f), 1.7f), W(Yard.ToWorld(H.X, H.Y), 0.5f)) });
	}
	{
		// The big old mossy-stone castle across the lake (World/LakeCastleRules.h).
		const FLakeTerrain::FFrame CF = T.LakeCastleFrame();
		const float BaseZ = T.LakeCastleBaseZ();
		auto CAt = [&](float LX, float LY, float LZ) { const FVector2D P = CF.ToWorld(LX, LY); return O + FVector(P.X * 100.f, P.Y * 100.f, (BaseZ + LZ) * 100.f); };
		// 1. From the yard shore looking across the lake at the big old castle.
		Shots.Add({ TEXT("84a_lake_castle_across"), Look(W(Yard.ToWorld(0.f, 4.f), 1.8f), CAt(0.f, 0.f, 11.f)) });
		// 2. Hero front-3/4 approach from the footpath across the lake showing all 3+ storeys & mossy stone wall photo.
		Shots.Add({ TEXT("84b_lake_castle_front"), Look(CAt(-18.f, 34.f, 2.2f), CAt(0.f, 4.f, 10.f)) });
		// 3. Close-up of the mossy stone gatehouse archway & wall texture detail.
		Shots.Add({ TEXT("84c_lake_castle_gate_close"), Look(CAt(-2.8f, 24.5f, 2.2f), CAt(0.f, 14.5f, 4.2f)) });
		// 4. Side/rear 3/4 view showing rear tall spired towers, buttresses, and upper donjon.
		Shots.Add({ TEXT("84d_lake_castle_side"), Look(CAt(25.f, -20.f, 5.5f), CAt(0.f, 0.f, 11.f)) });
		// 5. Inside the Ground Great Hall looking at columns, arched windows, torches & stairs going up.
		Shots.Add({ TEXT("84e_lake_castle_interior"), Look(CAt(3.f, 7.5f, 2.2f), CAt(-9.f, -3.f, 3.0f)) });
		// 6. From the Level 4 Roof Battlements / Watchtower looking out over the Lake map!
		Shots.Add({ TEXT("84f_lake_castle_roof"), Look(CAt(-LakeCastleRules::TowerOffsetX + 0.5f, LakeCastleRules::TowerOffsetY - 0.5f, LakeCastleRules::FrontTowerDeckZ + 1.8f), CAt(8.f, 22.f, 13.f)) });
		// 7. Roof courtyard showing the Gatehouse stair, Gatehouse deck railings, Watchtower stair handrails & bridge join.
		Shots.Add({ TEXT("84g_lake_castle_handrails"), Look(CAt(4.5f, 1.2f, LakeCastleRules::RoofZ + 2.5f), CAt(-9.5f, 10.2f, LakeCastleRules::RoofZ + 3.2f)) });
		// 8. Interior close-up on Storey 2 landing showing stairwell balustrade, shared stone landing pier & stair handrails.
		Shots.Add({ TEXT("84h_lake_castle_stair_close"), Look(CAt(-8.2f, 7.6f, LakeCastleRules::FloorZ(1) + 1.85f), CAt(-12.6f, 0.5f, LakeCastleRules::FloorZ(1) - 0.5f)) });
	}
	// -sunstage=N: that time of day (DayRules::Stage; 5 = night with the fires). Adds views of the yard fire and the
	// drawn shadows. -shots=01,05,...: only the shots whose names start with these.
	int32 Stage = INDEX_NONE;
	if (FParse::Value(FCommandLine::Get(), TEXT("sunstage="), Stage))
	{
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetSunStage(Stage);
			const TArray<FVector2D> Fires = T.FirePlaces();
			Shots.Add({ TEXT("30_fire"), Look(W(Fires[0] + FVector2D(-7.f, -6.f), 1.8f), W(Fires[0], 0.5f)) });
			Shots.Add({ TEXT("31_shadows_meadow"), Look(W(Yard.ToWorld(10.f, 22.f), 6.f), W(Yard.ToWorld(25.f, 45.f), 0.f)) });
		}
	}
	if (FString Wanted; FParse::Value(FCommandLine::Get(), TEXT("shots="), Wanted, false) && Wanted.Contains(TEXT("char")))
	{
		// Create a Character page shots (every outfit, every mask incl. Welding Mask, every helmet, tabs) +
		// close-up weapon hand-grip checks (all 4 multiplayer weapons) + full head-to-toe in-game views (day, walk, night).
		// Checked by name prefix ("char_") so MenuNames indices are never touched.
		const TCHAR* const PageShots[] = {
			TEXT("char_page_multi"),
			TEXT("char_page_outfit"),
			TEXT("char_page_hoodie_goggles"),
			TEXT("char_page_army_gasmask"),
			TEXT("char_page_tracksuit_hockey"),
			TEXT("char_page_overalls_bandana"),
			TEXT("char_page_balaclava"),
			TEXT("char_page_cyber_visor"),
			TEXT("char_page_welding"),
			TEXT("char_page_faces"),
			TEXT("char_grip_pistol"),
			TEXT("char_grip_shotgun"),
			TEXT("char_grip_wallgun"),
			TEXT("char_grip_knife"),
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(PageShots); ++i)
		{
			FShot S{ PageShots[i], Spawn };
			S.HudMode = 1;
			S.Delay = 0.6f;
			Shots.Add(S);
		}
		// How every other ordinary weapon is held (Castle Defence for two has them all): char_hold_<its number>.
		for (int32 w = 0; w < int32(EWeapon::Count); ++w)
		{
			if (!IsSpecialItem(EWeapon(w)))
			{
				FShot S{ FString::Printf(TEXT("char_hold_%02d"), w), Spawn };
				S.HudMode = 1;
				S.Delay = 0.6f;
				Shots.Add(S);
			}
		}
		// Stand the showcase figure cleanly ON the bare dirt footpath (boots 100% unobstructed, fireplace nearby for night!).
		const FVector FigFeet = W(Yard.ToWorld(5.0f, 12.6f), 0.f);
		const FVector Aim = FigFeet + FVector(0.f, 0.f, 92.f);
		Shots.Add({ TEXT("char_ingame_front"), Look(FigFeet + Front * 340.f + Side * 100.f + FVector(0, 0, 118.f), Aim) });
		Shots.Add({ TEXT("char_ingame_side"),  Look(FigFeet + Side * 355.f + Front * 30.f + FVector(0, 0, 112.f), Aim) });
		Shots.Add({ TEXT("char_ingame_back"),  Look(FigFeet - Front * 340.f - Side * 85.f + FVector(0, 0, 118.f), Aim) });
		Shots.Add({ TEXT("char_ingame_walk"),  Look(FigFeet + Front * 220.f + Side * 280.f + FVector(0, 0, 112.f), Aim) });
		Shots.Add({ TEXT("char_ingame_night"), Look(FigFeet + Front * 320.f + Side * 115.f + FVector(0, 0, 116.f), Aim) });
	}
	FString Only;
	if (FParse::Value(FCommandLine::Get(), TEXT("shots="), Only, false))
	{
		TArray<FString> Prefixes;
		Only.ParseIntoArray(Prefixes, TEXT(","));
		Shots.RemoveAll([&](const FShot& S) { return !Prefixes.ContainsByPredicate([&](const FString& P) { return S.Name.StartsWith(P); }); });
	}
	else
	{
		Shots.RemoveAll([](const FShot& S) { return S.Name.StartsWith(TEXT("19y")) || S.Name.StartsWith(TEXT("19zb")); }); // 19y reloads the map and quits, 19zb needs a fresh start: only when asked for
	}
}

void ALakeShotDirector::SetUpPlantingForShots(APlayerController* PC, ALakeGameMode* GM, int32 Way)
{
	AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
	if (!Player)
	{
		return;
	}
	GM->SetSpecialForShots(EWeapon::Landmines, Way);
	GM->BeginPlanting();
	// Along the shore, away from the water: as a player would, looking at each place and pressing FIRE.
	const float Yaw = PC->GetControlRotation().Yaw + 100.f;
	for (const FRotator& Look : { FRotator(-16.f, Yaw - 14.f, 0.f), FRotator(-20.f, Yaw + 14.f, 0.f), FRotator(-24.f, Yaw - 4.f, 0.f) })
	{
		PC->SetControlRotation(Look);
		Player->FindComponentByClass<UCameraComponent>()->SetWorldRotation(Look);
		Player->MarkMine();
	}
	PC->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
	UE_LOG(LogTemp, Display, TEXT("Landmines check: planting %d, %d of %d marked"), GM->IsPlanting(), GM->GetMineMarks().Num(), GM->GetMaxMarks());
}

void ALakeShotDirector::AddGripShots(const FVector& Feet, const FVector& Front)
{
	using EBrute = FCreatureBrain::EState;
	using EArcher = FArcherBrain::EState;
	using EGiant = FGiantBrain::EState;
	using EBow = FBowGiantBrain::EState;
	using EFight = FFighterBrain::EState;
	using EGun = FGunnerBrain::EState;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Front); // their right
	auto AddViews = [&](const TCHAR* Name, AActor* A, float Tall, const FVector& From)
	{
		if (!A)
		{
			return;
		}
		A->SetActorHiddenInGame(true);
		const int32 Extra = Extras.Add(A);
		const FVector At = From + FVector(0, 0, Tall * 0.52f);
		const struct { const TCHAR* Suffix; FVector Dir; } Views[] = {
			{ TEXT("a_front"), (Front + Side * 0.25f).GetSafeNormal() }, { TEXT("b_right"), (Side + Front * 0.2f).GetSafeNormal() }, { TEXT("c_left"), (-Side + Front * 0.2f).GetSafeNormal() } };
		for (const auto& V : Views)
		{
			const FVector Eye = At + V.Dir * Tall * 2.6f + FVector(0, 0, Tall * 0.1f);
			FShot S{ FString::Printf(TEXT("grip_%s_%s"), Name, V.Suffix), FTransform((At - Eye).Rotation(), Eye) };
			S.Extra = Extra;
			S.Fov = 38.f;
			S.Delay = 0.5f;
			Shots.Add(S);
		}
		for (int32 Hand = 1; Hand <= 2; ++Hand)
		{
			const FVector Out = Hand == 1 ? Side : -Side;
			FShot S{ FString::Printf(TEXT("grip_%s_%s"), Name, Hand == 1 ? TEXT("d_righthand") : TEXT("e_lefthand")), FTransform((Out + Front * 0.7f + FVector(0, 0, 0.35f)).GetSafeNormal() * Tall * 0.65f) };
			S.Extra = Extra;
			S.Fov = 38.f;
			S.Delay = 0.5f;
			S.CloseHand = Hand;
			Shots.Add(S);
		}
	};
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Lifted = Feet + FVector(0, 0, 2500.f); // nothing but the sky behind them, and no enemy gets there
	enum class EWho { Spear, Archer, Giant, BowGiant, AxeBrute };
	const struct { const TCHAR* Name; EWho Who; uint8 State; float Progress; float Speed; float Phase; } Creatures[] = {
		{ TEXT("spear_1stand"), EWho::Spear, uint8(EBrute::Approach), 0.f, 0.f, 0.f },
		{ TEXT("spear_2walk"), EWho::Spear, uint8(EBrute::Approach), 0.f, 306.f, 0.2f },
		{ TEXT("spear_3run"), EWho::Spear, uint8(EBrute::Chase), 0.f, 693.f, 0.2f },
		{ TEXT("spear_4throw"), EWho::Spear, uint8(EBrute::ThrowWindup), 1.f, 693.f, 0.2f },
		{ TEXT("spear_5stab_back"), EWho::Spear, uint8(EBrute::StabWindup), 1.f, 693.f, 0.2f },
		{ TEXT("spear_6stab"), EWho::Spear, uint8(EBrute::Stab), 1.f, 693.f, 0.2f },
		{ TEXT("spear_7stab_back_still"), EWho::Spear, uint8(EBrute::StabWindup), 1.f, 0.f, 0.f },
		{ TEXT("spear_8stab_still"), EWho::Spear, uint8(EBrute::Stab), 1.f, 0.f, 0.f },
		{ TEXT("archer_1stand"), EWho::Archer, uint8(EArcher::Approach), 0.f, 0.f, 0.f },
		{ TEXT("archer_2run"), EWho::Archer, uint8(EArcher::Approach), 0.f, 600.f, 0.2f },
		{ TEXT("archer_3draw_half"), EWho::Archer, uint8(EArcher::Draw), 0.6f, 0.f, 0.f },
		{ TEXT("archer_4draw"), EWho::Archer, uint8(EArcher::Draw), 1.f, 0.f, 0.f },
		{ TEXT("giant_1stand"), EWho::Giant, uint8(EGiant::Approach), 0.f, 0.f, 0.f },
		{ TEXT("giant_2walk"), EWho::Giant, uint8(EGiant::Approach), 0.f, 770.f, 0.2f },
		{ TEXT("giant_3club_up"), EWho::Giant, uint8(EGiant::Windup), 1.f, 0.f, 0.f },
		{ TEXT("giant_3a_raising"), EWho::Giant, uint8(EGiant::Windup), 0.45f, 0.f, 0.f },
		{ TEXT("giant_3b_halfway_down"), EWho::Giant, uint8(EGiant::Smash), 0.7f, 0.f, 0.f },
		{ TEXT("giant_5recover"), EWho::Giant, uint8(EGiant::Recover), 0.6f, 0.f, 0.f },
		{ TEXT("giant_4club_lands"), EWho::Giant, uint8(EGiant::Smash), 1.f, 0.f, 0.f },
		{ TEXT("bowgiant_1walk"), EWho::BowGiant, uint8(EBow::Approach), 0.f, 600.f, 0.2f },
		{ TEXT("bowgiant_2near"), EWho::BowGiant, uint8(EBow::DrawNear), 0.92f, 0.f, 0.f },
		{ TEXT("bowgiant_3far"), EWho::BowGiant, uint8(EBow::DrawFar), 0.92f, 0.f, 0.f },
		{ TEXT("bowgiant_4eat"), EWho::BowGiant, uint8(EBow::Eat), 0.5f, 0.f, 0.f },
		{ TEXT("axe_1run"), EWho::AxeBrute, uint8(EBrute::Chase), 0.f, 700.f, 0.2f },
		{ TEXT("axe_2chop_up"), EWho::AxeBrute, uint8(EBrute::StabWindup), 0.6f, 0.f, 0.f },
		{ TEXT("axe_3chop_lands"), EWho::AxeBrute, uint8(EBrute::Stab), 1.f, 0.f, 0.f },
	};
	for (const auto& Pose : Creatures)
	{
		AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Front.Rotation(), Feet), nullptr, nullptr, P.SpawnCollisionHandlingOverride);
		if (!C)
		{
			continue;
		}
		float Tall = 215.f;
		switch (Pose.Who)
		{
		case EWho::Archer: C->SetKind(EEnemyKind::Archer); break;
		case EWho::Giant: C->SetKind(EEnemyKind::Giant, 5.f); Tall = 700.f; break;
		case EWho::BowGiant: C->MakeBowGiant(); Tall = 720.f; break;
		case EWho::AxeBrute: C->MakeCastleBossBrute(); Tall = 640.f; break;
		default: break;
		}
		const FVector At = Lifted;
		C->FinishSpawning(FTransform(Front.Rotation(), At + FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f)));
		C->GetCharacterMovement()->DisableMovement();
		if (Pose.Who == EWho::BowGiant)
		{
			C->HoldBowForShots(EBow(Pose.State), Pose.Progress);
		}
		else
		{
			C->HoldActionForShots(Pose.State, Pose.Progress);
		}
		C->HoldGaitForShots(Pose.Speed, Pose.Phase);
		AddViews(Pose.Name, C, Tall, At);
	}
	const struct { const TCHAR* Name; EFight State; float Progress; float Speed; bool bNoShells; } Fighters[] = {
		{ TEXT("shotgunner_1stand"), EFight::Follow, 0.f, 0.f, false },
		{ TEXT("shotgunner_2walk"), EFight::Follow, 0.f, 260.f, false },
		{ TEXT("shotgunner_3run"), EFight::Follow, 0.f, 720.f, false },
		{ TEXT("shotgunner_4shoot"), EFight::Fight, 0.f, 0.f, false },
		{ TEXT("shotgunner_5shoot_run"), EFight::Fight, 0.f, 720.f, false },
		{ TEXT("shotgunner_6axe_up"), EFight::Melee, 0.3f, 0.f, false },
		{ TEXT("shotgunner_7axe_hits"), EFight::Melee, 0.5f, 0.f, false },
		{ TEXT("shotgunner_8axe_down"), EFight::Melee, 0.7f, 0.f, false },
		{ TEXT("shotgunner_9axe_run"), EFight::Fight, 0.f, 720.f, true },
	};
	for (const auto& Pose : Fighters)
	{
		if (AAllyFighter* A = GetWorld()->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), Lifted + FVector(0, 0, FighterRules::HeightCm * 0.5f), Front.Rotation(), P))
		{
			A->HoldForShots(Pose.State, Pose.Progress, Pose.Speed, 0.2f, Pose.bNoShells);
			AddViews(Pose.Name, A, 200.f, Lifted);
		}
	}
	const struct { const TCHAR* Name; EGun State; float Progress; float Speed; } Gunners[] = {
		{ TEXT("machinegunner_1stand"), EGun::Cover, 0.f, 0.f },
		{ TEXT("machinegunner_2walk"), EGun::Cover, 0.f, 280.f },
		{ TEXT("machinegunner_3run"), EGun::Cover, 0.f, 700.f },
		{ TEXT("machinegunner_4shoot"), EGun::Shoot, 0.f, 0.f },
		{ TEXT("machinegunner_5knife_back"), EGun::Knife, 0.25f, 0.f },
		{ TEXT("machinegunner_6knife_hits"), EGun::Knife, 0.45f, 0.f },
		{ TEXT("machinegunner_7knife_after"), EGun::Knife, 0.65f, 0.f },
		{ TEXT("machinegunner_8kick"), EGun::Kick, 0.45f, 0.f },
	};
	for (const auto& Pose : Gunners)
	{
		if (AAllyGunner* A = GetWorld()->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Lifted + FVector(0, 0, GunnerRules::HeightCm * 0.5f), Front.Rotation(), P))
		{
			A->HoldForShots(Pose.State, Pose.Progress, Pose.Speed, 0.2f);
			AddViews(Pose.Name, A, 200.f, Lifted);
		}
	}
	if (AAllySoldier* A = GetWorld()->SpawnActor<AAllySoldier>(AAllySoldier::StaticClass(), Lifted + FVector(0, 0, 90.f), Front.Rotation(), P))
	{
		A->bShowcase = true;
		A->GetCharacterMovement()->DisableMovement();
		AddViews(TEXT("soldier_1stand"), A, 190.f, Lifted);
	}
}

void ALakeShotDirector::AimAtHand(const FShot& Shot)
{
	const AActor* A = Extras.IsValidIndex(Shot.Extra) ? Extras[Shot.Extra].Get() : nullptr;
	const USkeletalMeshComponent* Body = A ? A->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	const ACharacter* Who = Cast<ACharacter>(A);
	for (TInlineComponentArray<USkeletalMeshComponent*> Bodies(A); const USkeletalMeshComponent* B : Bodies)
	{
		Body = B->GetSkeletalMeshAsset() ? B : Body; // (a character's own, empty mesh component comes first)
	}
	if (!Who)
	{
		return;
	}
	const FVector At = Body && Body->GetSkeletalMeshAsset() ? Body->GetSocketLocation(Shot.CloseHand == 1 ? TEXT("RightHandMiddle1") : TEXT("LeftHandMiddle1"))
		: A->GetActorTransform().TransformPosition(FVector(48.f, 15.f, 58.f));
	const FVector Eye = At + Shot.View.GetLocation();
	Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
}

void ALakeShotDirector::ApplyShot(const FShot& Shot)
{
	if (ALakeGameMode* Mode = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		Mode->StopPlantingForShots(); // (the shot before)
	}
	if (Shot.Special >= 70 && !Shot.bCreature && Shot.HudMode != 2)
	{
		for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
		{
			It->Destroy();
		}
		Extras.Reset();
		static const float Pairs[][2] = { { 4.f, 8.f }, { 6.f, 6.f }, { 8.f, 4.f }, { -1.f, 6.f }, { 6.f, -1.f }, { 0.f, 0.f } };
		const FVector Mid = FVector(Shot.View.GetLocation() + Shot.View.GetRotation().GetForwardVector() * 1507.f);
		const FVector Side = Shot.View.GetRotation().GetRightVector();
		for (int32 i = 0; i < 2; ++i)
		{
			const float Metres = Pairs[Shot.Special - 70][i];
			FVector At = Mid + Side * (i == 0 ? -500.f : 500.f);
			At.Z = ALakeWorld::Find(GetWorld())->GetGroundZ(FVector2D(At)) + 50.f * FMath::Max(Metres, 6.f);
			const FTransform T(At);
			AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Metres == 0.f)
			{
				C->SetKind(EEnemyKind::Spear);
			}
			else if (Metres < 0.f)
			{
				C->MakeCastleBossBrute();
			}
			else
			{
				C->SetKind(EEnemyKind::Giant, Metres);
			}
			C->FinishSpawning(T);
			if (i == 0)
			{
				C->Confuse();
				Fighter = C;
			}
		}
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !Camera)
	{
		return;
	}
	bHideHud = Shot.HudMode == 0;
	if (Shot.Name.StartsWith(TEXT("char_")))
	{
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		AFPSHUD* HUD = PC->GetHUD<AFPSHUD>();
		if (Shot.Name.StartsWith(TEXT("char_hold_")) && GM && HUD)
		{
			bHideHud = false;
			GM->ShowMenuCameraForShots();
			FCharacterLook::Get() = FCharacterLook::Default();
			HUD->OpenCharacterCreator();
			HUD->CharacterTab = ECharacterTab::Weapon;
			HUD->bCharacterCloseUp = true;
			if (ACharacterPreviewRoom* Room = ACharacterPreviewRoom::FindOrMake(GetWorld()))
			{
				Room->SetLook(FCharacterLook::Get());
				Room->SetPreviewWeapon(EWeapon(FCString::Atoi(*Shot.Name.Right(2))));
				Room->SetCloseUp(true, true);
				Room->SetTurnYaw(128.f);
			}
			return;
		}
		if ((Shot.Name.StartsWith(TEXT("char_page_")) || Shot.Name.StartsWith(TEXT("char_grip_"))) && GM && HUD)
		{
			bHideHud = false;
			GM->ShowMenuCameraForShots();
			if (Shot.Name == TEXT("char_page_multi"))
			{
				HUD->SetScreen(EMenuScreen::Multi);
				return;
			}
			// Showcase looks covering all 5 outfits, all 5 helmets, all 7 masks + None, multiple faces, tabs & all 4 weapon grips.
			struct FCharShotSpec { const TCHAR* Name; FCharacterLook Look; ECharacterTab Tab; int32 WeaponIdx; bool bCloseUp; float Yaw; };
			auto Mk = [](uint8 O, uint8 T, uint8 P, uint8 Sk, uint8 F, uint8 M, uint8 H, uint8 HC, uint8 WC)
			{
				return FCharacterLook::FromFirstVersion(O, T, P, Sk, F, M, H, HC, WC);
			};
			const FCharShotSpec Specs[] = {
				{ TEXT("char_page_outfit"),           Mk(0, 0, 1, 2, 0, 0, 0, 0, 0), ECharacterTab::Outfit, 0, false, 162.f },
				{ TEXT("char_page_hoodie_goggles"),   Mk(1, 3, 5, 6, 1, 5, 1, 1, 4), ECharacterTab::Mask,   1, true,  166.f },
				{ TEXT("char_page_army_gasmask"),     Mk(2, 3, 4, 3, 2, 2, 2, 4, 5), ECharacterTab::Helmet, 1, true,  156.f },
				{ TEXT("char_page_tracksuit_hockey"), Mk(3, 6, 6, 9, 3, 3, 3, 5, 8), ECharacterTab::Skin,   2, false, 164.f },
				{ TEXT("char_page_overalls_bandana"), Mk(4, 2, 1, 1, 5, 4, 4, 7, 7), ECharacterTab::Weapon, 1, false, 155.f },
				{ TEXT("char_page_balaclava"),        Mk(2, 4, 4, 4, 7, 1, 0, 2, 1), ECharacterTab::Mask,   0, true,  172.f },
				{ TEXT("char_page_cyber_visor"),      Mk(1, 2, 4, 7, 2, 6, 4, 11, 7),ECharacterTab::Mask,   3, true,  170.f },
				{ TEXT("char_page_welding"),          Mk(4, 8, 4, 5, 0, 7, 3, 5, 9), ECharacterTab::Mask,   2, true,  164.f },
				{ TEXT("char_page_faces"),            Mk(0, 10, 4, 2, 4, 0, 2, 6, 6),ECharacterTab::Face,   0, true,  162.f },
				// 3/4 side close-ups proving right & left fists are closed squarely round every multiplayer weapon grip:
				{ TEXT("char_grip_pistol"),           Mk(0, 0, 1, 2, 0, 0, 0, 0, 0), ECharacterTab::Weapon, 0, true,  125.f },
				{ TEXT("char_grip_shotgun"),          Mk(2, 3, 4, 3, 2, 0, 1, 0, 7), ECharacterTab::Weapon, 1, true,  120.f },
				{ TEXT("char_grip_wallgun"),          Mk(3, 6, 6, 2, 3, 0, 3, 5, 8), ECharacterTab::Weapon, 2, true,  118.f },
				{ TEXT("char_grip_knife"),            Mk(1, 2, 4, 5, 1, 0, 4, 7, 7), ECharacterTab::Weapon, 3, false, 132.f },
			};
			for (const FCharShotSpec& Sp : Specs)
			{
				if (Shot.Name == Sp.Name)
				{
					FCharacterLook::Get() = Sp.Look;
					HUD->OpenCharacterCreator();
					HUD->CharacterTab = Sp.Tab;
					HUD->CharacterPreviewWeaponIdx = Sp.WeaponIdx;
					HUD->bCharacterCloseUp = Sp.bCloseUp;
					if (ACharacterPreviewRoom* Room = ACharacterPreviewRoom::FindOrMake(GetWorld()))
					{
						Room->SetLook(Sp.Look);
						Room->SetPreviewWeapon(FCharacterLook::PreviewWeapon(Sp.WeaponIdx));
						Room->SetCloseUp(Sp.bCloseUp, true);
						Room->SetTurnYaw(Sp.Yaw);
					}
					break;
				}
			}
			return;
		}
		if (Shot.Name.StartsWith(TEXT("char_ingame_")))
		{
			bHideHud = true;
			if (HUD) { HUD->SetScreen(EMenuScreen::None); }
			if (Model) { Model->SetActorHiddenInGame(true); }
			for (AActor* Ex : Extras) { if (Ex) { Ex->SetActorHiddenInGame(true); } }
			AFPSCharacter* Showcase = nullptr;
			for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
			{
				if (It->ActorHasTag(TEXT("CharShowcase")))
				{
					Showcase = *It;
					break;
				}
			}
			if (!Showcase)
			{
				const ALakeWorld* LakeW = ALakeWorld::Find(GetWorld());
				const FLakeTerrain& Terr = LakeW->GetTerrain();
				const FLakeTerrain::FFrame Yd = Terr.YardFrame();
				auto WorldAt = [&](const FVector2D& XY) { return LakeW->GetActorLocation() + FVector(XY.X, XY.Y, Terr.Height(XY.X, XY.Y)) * 100.f; };
				const FVector BaseFeet = WorldAt(Yd.ToWorld(6.f, 16.f));
				const FVector FrontDir = (WorldAt(Yd.ToWorld(6.f, 12.f)) - BaseFeet).GetSafeNormal2D();
				const FVector FigFeet = WorldAt(Yd.ToWorld(5.0f, 12.6f));
				FActorSpawnParameters P;
				P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Showcase = GetWorld()->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FigFeet + FVector(0.f, 0.f, 92.f), FrontDir.Rotation(), P);
				if (Showcase)
				{
					Showcase->Tags.Add(TEXT("CharShowcase"));
					Showcase->GetCharacterMovement()->DisableMovement();
					// Army vest, orange jacket, sand trousers, scarred, gas mask, olive tactical helmet, gold shotgun.
					const FCharacterLook L = FCharacterLook::FromFirstVersion(2, 0, 5, 3, 2, 2, 1, 0, 7);
					Showcase->SetCharacterLookForPreview(L, EWeapon::Shotgun, /*bVisibleToOwner=*/true);
				}
			}
			// Handle walking mid-stride pose & night sunstage lighting on the in-game showcase figure.
			if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
			{
				const int32 DesiredStage = Shot.Name == TEXT("char_ingame_night") ? 5 : 0;
				if (LakeW->GetSunStage() != DesiredStage)
				{
					LakeW->SetSunStage(DesiredStage);
				}
			}
			if (Showcase && Showcase->GetCharacterFigure())
			{
				UCharacterFigureComponent* Fig = Showcase->GetCharacterFigure();
				Fig->UpdateWorldLighting(GetWorld());
				if (Shot.Name == TEXT("char_ingame_walk"))
				{
					// Advance figure animation into a clear mid-stride walking pose!
					for (int32 s = 0; s < 14; ++s)
					{
						Fig->UpdateAnimation(0.04f, 750.f, false, false, false);
					}
					// Pause showcase actor tick briefly so Tick(0 velocity) doesn't immediately blend the stride back to 0!
					Showcase->SetActorTickEnabled(false);
				}
				else
				{
					Showcase->SetActorTickEnabled(true);
					for (int32 s = 0; s < 10; ++s)
					{
						Fig->UpdateAnimation(0.08f, 0.f, false, false, false);
					}
				}
			}
			Camera->GetCameraComponent()->SetFieldOfView(50.f);
			Camera->SetActorTransform(Shot.View);
			PC->SetViewTarget(Camera);
			return;
		}
	}
	if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
	{
		if (UBigCastleTorchesComponent* Torches = LakeW->GetBigCastleTorches())
		{
			Torches->UpdateForView(Shot.View.GetLocation(), 0.05f);
		}
	}
	if (Shot.HutSeconds >= 0.f)
	{
		for (TActorIterator<AChickenHut> It(GetWorld()); It; ++It)
		{
			It->SetPresent(true); // the shots start on day 1, which has no hut
			It->ShowAt(Shot.HutSeconds);
		}
	}
	if (Shot.HouseRuined >= 0)
	{
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->SetHouseRuined(Shot.HouseRuined != 0);
		}
	}
	if (Shot.Name == TEXT("32_tree_standing") || Shot.Name.Contains(TEXT("_old_tree")))
	{
		// A posed giant next to the yard may have struck the old tree down meanwhile.
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->RestoreTrees();
		}
	}
	if (Shot.Special == 8)
	{
		if (ALakeWorld* LakeW = ALakeWorld::Find(GetWorld()))
		{
			LakeW->FellTree(TreeToFell, Shot.View.GetRotation().GetRightVector());
		}
	}
	if (Shot.Special == 31)
	{
		for (TActorIterator<AChickenHut> It(GetWorld()); It; ++It)
		{
			for (int32 i = 0; i < HutArcherRules::Total; ++i)
			{
				const FTransform At(It->GetActorLocation() + FVector(0, 0, 1400.f));
				if (AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
				{
					C->SetKind(EEnemyKind::Archer);
					C->FinishSpawning(At);
					C->StationInHut(*It, i, HutArcherRules::Spot(i));
				}
			}
		}
	}
	if (Shot.Special == 16)
	{
		const FVector From = Shot.View.TransformPosition(FVector(300.f, 900.f, 500.f));
		const FVector Speed = (Shot.View.TransformPosition(FVector(700.f, 0.f, -170.f)) - From).GetSafeNormal() * BowGiantRules::ArrowSpeedCmS;
		if (ASpearProjectile* A = GetWorld()->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), From, Speed.Rotation()))
		{
			A->LaunchGiantArrow(Speed, nullptr);
		}
	}
	if (Shot.HudMode == 2 && Shot.Special >= 18 && Shot.Special <= 19)
	{
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		const ALakeWorld* LakeW = ALakeWorld::Find(GetWorld());
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		const AChickenHut* Hut = LakeW ? LakeW->GetChickenHut() : nullptr;
		if (!GM || !Hut || !Player)
		{
			return;
		}
		if (GM->GetMatchState() == ELakeMatchState::Menu || GM->GetDayClock().Day != LevelPlans::MaxLakeDays)
		{
			GM->StartNewGame(false);
			GM->GoToDay(LevelPlans::MaxLakeDays);
		}
		GM->ContinueFromBriefing();
		Player->SetInvincible(100.f);
		int32 Porch = 0, Inside = 0;
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
		{
			AEnemyCreature* C = Cast<AEnemyCreature>(E);
			if (IsValid(C) && !C->IsDead() && C->IsStationedInHut())
			{
				(C->IsAtHutPost() ? Porch : Inside) += 1;
				if (Shot.Special == 19 && C->IsAtHutPost())
				{
					C->TakeDamage(1.e6f, FDamageEvent(), nullptr, this);
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[shots] hut archers: %d on the porch, %d inside"), Porch, Inside);
		const FVector At = Hut->GetActorTransform().TransformPosition(FVector(0.6f, 3.5f, ChickenHutRules::FloorHeight + 1.f) * 100.f);
		const FVector Eye = Hut->GetActorTransform().TransformPosition(FVector(3.f, 12.f, ChickenHutRules::FloorHeight + 2.6f) * 100.f);
		Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
		PC->SetViewTarget(Camera);
		return;
	}
	if (Shot.HudMode == 2 && Shot.Special >= 13 && Shot.Special <= 15)
	{
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		if (!GM || Shot.Special == 15)
		{
			return;
		}
		const AEnemyCreature* Boss = Shot.Special == 13 ? GM->GetLakeBowGiant() : GM->GetLakeBossBrute();
		UE_LOG(LogTemp, Display, TEXT("[shots] day 14 finale: %s %s"), Shot.Special == 13 ? TEXT("bow giant") : TEXT("brute"), Boss ? TEXT("there, dies now") : TEXT("MISSING"));
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
		{
			const AEnemyCreature* C = Cast<AEnemyCreature>(E);
			if (IsValid(E) && C && C != Boss && (C->IsBowGiant() || C->IsCastleBossBrute()))
			{
				E->Destroy(); // (the close-up ones of the shots before)
			}
		}
		if (Boss)
		{
			const_cast<AEnemyCreature*>(Boss)->TakeDamage(1.e6f, FDamageEvent(), nullptr, this);
		}
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.HudMode == 2 && Shot.Special >= 90 && Shot.Special <= 95 && GM && PC && GM->IsBigCastle())
	{
		// BIG CASTLE's survival.
		if (Shot.Special == 90)
		{
			GM->StartNewGame(false); // (nothing if it is being played already; in the shop after a wave it would start anew)
		}
		FGameSettings::Get().bAutoFire = false;
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		AFPSHUD* HUD = PC->GetHUD<AFPSHUD>();
		if (!Player || !HUD || Shot.Special == 95)
		{
			return;
		}
		PC->SetViewTarget(Player);
		switch (Shot.Special)
		{
		case 90:
		{
			const FVector Ahead = Shot.View.Rotator().Vector().GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.f), Feet = Shot.View.GetLocation() - FVector(0.f, 0.f, 165.f);
			Player->SetInvincible(60.f);
			Player->SetActorLocation(Feet + FVector(0.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(Shot.View.Rotator());
			HUD->SetScreen(EMenuScreen::None);
			GM->GoToDay(2);
			int32 N = 0;
			for (AEnemyBase* E : GM->GetEnemies())
			{
				if (IsValid(E) && !E->IsDead() && N < 4) // (the other two come from where they appeared)
				{
					E->SetActorLocation(Feet + Ahead * (1500.f + 250.f * (N % 2)) + Right * (N - 1.5f) * 220.f + FVector(0, 0, E->GetSimpleCollisionHalfHeight() + 5.f), false, nullptr, ETeleportType::TeleportPhysics);
					++N;
				}
			}
			break;
		}
		case 91:
			for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
			{
				if (IsValid(E) && !E->IsDead())
				{
					E->TakeDamage(1e6f, FDamageEvent(), PC, Player);
				}
			}
			HUD->ShopTab = EShopTab::Upgrade; // (the shop opens by itself 2 s later)
			HUD->ShopSlot = 0;
			break;
		case 92:
			HUD->ShopTab = EShopTab::Buy;
			HUD->SetScreen(EMenuScreen::Shop);
			break;
		case 93:
			HUD->SetScreen(EMenuScreen::None);
			break;
		default:
			GM->NextDay();
			Player->SetInvincible(0.f);
			UGameplayStatics::ApplyDamage(Player, 1e6f, nullptr, nullptr, nullptr);
			break;
		}
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.HudMode == 2 && Shot.Special >= 70 && Shot.Special <= 78 && GM && PC && GM->IsGrandCastle())
	{
		// GRAND CASTLE's survival.
		using GrandSurvival::EFoe;
		using GrandSurvival::ESupply;
		GM->StartNewGame(false); // (nothing if it is being played already)
		GM->SetPaused(false);
		FGameSettings::Get().bAutoFire = false;
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		AFPSHUD* HUD = PC->GetHUD<AFPSHUD>();
		if (!Player || !HUD)
		{
			return;
		}
		HUD->SetScreen(EMenuScreen::None);
		PC->SetViewTarget(Player);
		const FVector Ahead = Shot.View.Rotator().Vector().GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.f);
		const FVector Feet = Shot.View.GetLocation() - FVector(0.f, 0.f, 165.f);
		Player->SetInvincible(60.f);
		Player->SetActorLocation(Feet + FVector(0.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(Shot.View.Rotator());
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
		{
			if (IsValid(E))
			{
				E->Destroy();
			}
		}
		auto Place = [&](EFoe Kind, float AheadM, float RightM, bool bStill)
		{
			AEnemyBase* E = GM->PlaceGrandFoe(Kind, Feet + Ahead * AheadM * 100.f + Right * RightM * 100.f, (-Ahead).Rotation().Yaw);
			if (E && bStill)
			{
				E->GetCharacterMovement()->MaxWalkSpeed = E->GetCharacterMovement()->MaxFlySpeed = 0.f;
			}
			return E;
		};
		switch (Shot.Special)
		{
		case 70:
		{
			const EFoe Small[] = { EFoe::Spear, EFoe::Spider, EFoe::Archer, EFoe::Bomber, EFoe::Runner, EFoe::Thief };
			for (int32 i = 0; i < UE_ARRAY_COUNT(Small); ++i)
			{
				Place(Small[i], 6.5f, (i - 2.5f) * 1.9f, true);
			}
			break;
		}
		case 71:
		{
			const EFoe Big[] = { EFoe::Brute, EFoe::Flyer, EFoe::Giant, EFoe::Fire, EFoe::Axe };
			for (int32 i = 0; i < UE_ARRAY_COUNT(Big); ++i)
			{
				Place(Big[i], 13.f, (i - 2.f) * 3.4f, true);
			}
			break;
		}
		case 72:
		{
			for (int32 i = 0; i < 10; ++i)
			{
				if (ACastleSupply* S = GetWorld()->SpawnActor<ACastleSupply>(ACastleSupply::StaticClass(), FTransform(Feet + Ahead * (i < 5 ? 450.f : 750.f) + Right * (float(i % 5) - 2.f) * 170.f)))
				{
					S->Setup(ESupply(i % 5), i >= 5);
					S->SetTimeLeft(1000.f);
				}
			}
			break;
		}
		case 73:
			GM->SetGrandRunForShots(432.f, 18450, 74, 12, 7, false);
			Player->GetArsenalMutable().SetSlot(2, EWeapon::Shotgun);
			Place(EFoe::Spear, 9.f, -2.5f, false);
			Place(EFoe::Spear, 11.f, 1.5f, false);
			Place(EFoe::Bomber, 15.f, 0.f, false);
			Place(EFoe::Archer, 16.f, 3.f, false);
			Place(EFoe::Thief, 14.f, -4.f, false);
			break;
		case 74:
			GM->SetGrandRunForShots(1130.f, 96200, 301, 88, 14, false);
			Player->GiveFury(14.f);
			Place(EFoe::Axe, 13.f, 0.f, false);
			Place(EFoe::Flyer, 12.f, -4.f, false);
			Place(EFoe::Flyer, 13.f, 4.f, false);
			GM->SayGrandNews(GrandSurvival::Foe(EFoe::Axe).Coming, false, 5.f);
			break;
		case 75:
			GM->SetPaused(true);
			break;
		case 77:
			GM->SetGrandRunForShots(1330.f, 268400, 402, 131, 5, false);
			Place(EFoe::Giant, 14.f, 5.f, false);
			Place(EFoe::Archer, 18.f, -3.f, false);
			Place(EFoe::Runner, 15.f, 0.f, false);
			break;
		case 78:
			GM->SetGrandRunForShots(1330.f, 268400, 402, 131, 5, false);
			break;
		default:
			GM->SetGrandRunForShots(847.f, 52350, 212, 61, 19, true);
			Player->SetInvincible(0.f);
			UGameplayStatics::ApplyDamage(Player, 1e6f, nullptr, nullptr, nullptr);
			break;
		}
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.HudMode == 2 && Shot.Special >= 60 && Shot.Special <= 67 && GM && PC)
	{
		// LABYRINTH: one of its enemies 11 m in front of the player / real play from the giants on / the player dies.
		GM->StartNewGame(false); // (nothing if it is being played already)
		AFPSCharacter* InMaze = Cast<AFPSCharacter>(PC->GetPawn());
		if (!InMaze)
		{
			return;
		}
		if (Shot.Special < 65)
		{
			const FVector Ahead = Shot.View.Rotator().Vector().GetSafeNormal2D();
			const FVector Feet = Shot.View.GetLocation() - FVector(0.f, 0.f, 165.f);
			InMaze->SetInvincible(60.f);
			InMaze->SetActorLocation(Feet + FVector(0.f, 0.f, 92.f), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(Shot.View.Rotator());
			for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
			{
				if (IsValid(E))
				{
					E->Destroy();
				}
			}
			const LabyrinthFoes::EFoe Foe = LabyrinthFoes::EFoe(Shot.Special - 60);
			const float Skip = LabyrinthFoes::Stages()[int32(Foe)].FromSeconds + 1.f - GM->GetLabyrinthFoes().Seconds;
			GM->SkipLabyrinthTime(FMath::Max(0.f, Skip));
			GM->PlaceLabyrinthFoe(Foe, Feet + Ahead * 1100.f, (-Ahead).Rotation().Yaw);
		}
		else if (Shot.Special == 66)
		{
			InMaze->SetInvincible(600.f);
			InMaze->SetActorLocation(Shot.View.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(Shot.View.Rotator());
		}
		else
		{
			InMaze->SetInvincible(0.f);
			UGameplayStatics::ApplyDamage(InMaze, 1e6f, nullptr, nullptr, nullptr);
		}
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.HudMode == 2 && Shot.Special == 54 && GM)
	{
		// They die: 5 s later the brute comes.
		for (const AEnemyBase* Flyer : GM->GetLakeFireFlyers())
		{
			const_cast<AEnemyBase*>(Flyer)->TakeDamage(1.e6f, FDamageEvent(), nullptr, this);
		}
		PC->SetViewTarget(PC->GetPawn());
		return;
	}
	if (Shot.HudMode == 2 && Shot.Special == 53)
	{
		// The fire breathers who come before the brute, seen from the grass in front of them.
		for (TActorIterator<AEnemyCreature> It(GetWorld()); It; ++It)
		{
			if (It->IsFireFlyer() && !It->IsDead() && !It->IsHidden())
			{
				const FVector At = It->GetActorLocation();
				if (Shot.Name.EndsWith(TEXT("_near")))
				{
					const FVector Close = At + It->GetActorForwardVector().GetSafeNormal2D() * 900.f - FVector(0.f, 0.f, 250.f);
					Camera->SetActorLocationAndRotation(Close, (At - Close).Rotation());
					PC->SetViewTarget(Camera);
					break;
				}
				const FVector Eye = At + It->GetActorForwardVector().GetSafeNormal2D() * 3500.f;
				const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
				const FVector Low(Eye.X, Eye.Y, FMath::Max(Lake->GetGroundZ(FVector2D(Eye)), Lake->GetWaterZ()) + 170.f);
				UE_LOG(LogTemp, Display, TEXT("[shots] day 14 fire breather: over the trees %d, still coming %d"), It->IsComingOverTrees(), It->IsEntering());
				Camera->SetActorLocationAndRotation(Low, (At - FVector(0.f, 0.f, 500.f) - Low).Rotation());
				PC->SetViewTarget(Camera);
				break;
			}
		}
		return;
	}
	if (Shot.HudMode == 2 && (Shot.Special == 50 || Shot.Special == 51))
	{
		// The crocodile, looked at / killed.
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		AEnemyBase* Croc = GM ? const_cast<AEnemyBase*>(GM->GetLakeCrocodile()) : nullptr;
		UE_LOG(LogTemp, Display, TEXT("[shots] day 14 crocodile: %s"), Croc ? *Croc->GetActorLocation().ToString() : TEXT("MISSING"));
		if (Croc && PC->GetPawn())
		{
			PC->SetViewTarget(PC->GetPawn());
			PC->SetControlRotation((Croc->GetActorLocation() - PC->GetPawn()->GetPawnViewLocation()).Rotation());
			if (Shot.Special == 51)
			{
				Croc->TakeDamage(1.e6f, FDamageEvent(), nullptr, this);
			}
		}
		return;
	}
	if (Shot.HudMode == 2 && Shot.Special == 40)
	{
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		if (GM && GM->GetMatchState() == ELakeMatchState::Menu)
		{
			GM->StartNewGame(false);
		}
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		if (!GM || !Player)
		{
			return;
		}
		GM->ContinueFromBriefing();
		if (AFPSHUD* HUD = PC->GetHUD<AFPSHUD>())
		{
			HUD->SetScreen(EMenuScreen::None);
		}
		PC->SetViewTarget(Player);
		Player->ResetToSpawn(Shot.View); // (the mine is armed again)
		PC->SetControlRotation(Shot.View.Rotator());
		Player->SetInvincible(Shot.Name.EndsWith(TEXT("_death")) ? 0.f : 100.f);
		return;
	}
	if (Shot.HudMode == 2 && Shot.Special >= 32 && Shot.Special < 40)
	{
		if (Model)
		{
			Model->SetActorHiddenInGame(true);
		}
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		if (GM && GM->GetMatchState() == ELakeMatchState::Menu)
		{
			GM->StartNewGame(false);
		}
		if (GM)
		{
			GM->GoToDay(Shot.LakeDay);
			PC->SetViewTarget(PC->GetPawn());
			if (Shot.Special == 32)
			{
				if (Shot.Name.EndsWith(TEXT("_loaded")))
				{
					FLakeSaveEntry Save;
					Save.Day = Shot.LakeDay;
					Save.Health = 240.f;
					Save.StoreArsenal(CastChecked<AFPSCharacter>(PC->GetPawn())->GetArsenal());
					GM->ApplySave(Save);
				}
				GM->ShowBriefingForShots();
			}
			else
			{
				GM->ContinueFromBriefing();
				if (Shot.Special == 36)
				{
					PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, 110.f, 0.f));
				}
				if (Shot.LakeDay == 1 && Shot.Special == 33)
				{
					GM->LeaveEnemiesForShots(3);
				}
			}
		}
		return;
	}
	if (Shot.HudMode == 2 && Shot.Special >= 9 && Shot.Special <= 11)
	{
		if (Model)
		{
			Model->SetActorHiddenInGame(true);
		}
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		if (GM && (GM->GetMatchState() == ELakeMatchState::Menu || GM->GetDayClock().Day != LevelPlans::MaxLakeDays))
		{
			GM->StartNewGame(false);
			GM->GoToDay(LevelPlans::MaxLakeDays);
		}
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		if (!GM || !Player)
		{
			return;
		}
		PC->SetViewTarget(Player);
		if (Shot.Special == 9)
		{
			GM->ShowBriefingForShots();
			return;
		}
		GM->ContinueFromBriefing();
		Player->SetInvincible(100.f);
		// Close by, so that he can be seen well in the picture.
		if (AEnemyCreature* Boss = GM->SpawnBossForShots(Shot.Special == 11))
		{
			if (Shot.Special == 10)
			{
				Boss->TakeDamage(Boss->GetMaxHealth() * 0.35f, FDamageEvent(), nullptr, this);
				GM->SetBowGiantForShots(Boss);
			}
			PC->SetControlRotation((Boss->GetActorLocation() - Player->GetActorLocation()).Rotation());
		}
		return;
	}
	if (Shot.HudMode == 2)
	{
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		AFPSHUD* HUD = PC->GetHUD<AFPSHUD>();
		if (Shot.Special == 1 && Player)
		{
			// Hit by two creatures (wherever they are): two red arrows.
			int32 N = 0;
			for (TActorIterator<AEnemyBase> It(GetWorld()); It && N < 2; ++It)
			{
				if (!It->IsHidden())
				{
					Player->TakeDamage(3.f, FDamageEvent(), nullptr, *It);
					++N;
				}
			}
			return;
		}
		if (Shot.Special == 3 && Player)
		{
			// A C4 charge going off on the ground 20 m ahead: fireball + shrapnel arcs out to its 14 m reach.
			FRotator R = PC->GetControlRotation();
			R.Pitch = Shot.Pitch;
			PC->SetControlRotation(R);
			const FVector Fwd = FVector(R.Vector().GetSafeNormal2D());
			FVector At = Player->GetActorLocation() + Fwd * 2000.f;
			FHitResult Ground;
			if (GetWorld()->LineTraceSingleByChannel(Ground, At + FVector(0, 0, 2000.f), At - FVector(0, 0, 4000.f), ECC_Visibility))
			{
				At = Ground.ImpactPoint + FVector(0, 0, 4.f);
			}
			const FWeaponSpec& C4Spec = FWeaponSpec::Get(EWeapon::C4);
			AExplosive::Blast(GetWorld(), At, C4Spec.BlastRadiusCm, C4Spec.BlastDamage, Player, PC);
			return;
		}
		if ((Shot.Special == 8 || Shot.Special == 25 || Shot.Special == 89) && Player && GM)
		{
			Player->bHoldFireForShots = false;
			if (Shot.Special != 8)
			{
				GM->GoToDay(SpecialRules::LastDay);
				GM->ContinueFromBriefing();
			}
			else
			{
				Player->TakeDamage(150.f, FDamageEvent(), nullptr, nullptr);
				Player->GetArsenalMutable().TakeWeapon(EWeapon::Thighs);
				Player->WeaponsChanged();
				Player->bHoldFireForShots = true;
			}
			FRotator R = PC->GetControlRotation();
			R.Pitch = Shot.Pitch;
			R.Yaw += Shot.Special == 89 ? 80.f : 0.f;
			PC->SetControlRotation(R);
			return;
		}
		if (Shot.Special == 76 || Shot.Special == 77)
		{
			if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->GetGrassRing())
			{
				Lake->GetGrassRing()->SetSimpleTufts(Shot.Special == 77);
			}
			return;
		}
		if (Shot.Special >= 993 && Shot.Special <= 995 && Player)
		{
			Player->GetArsenalMutable().TakeWeapon(EWeapon::Rifle);
			Player->WeaponsChanged();
			Player->SetActorLocation(Shot.View.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(Shot.View.Rotator());
			if (Player->IsAiming() != (Shot.Special == 993))
			{
				Player->ToggleAim();
			}
			if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->GetGrassField())
			{
				while (!Lake->GetGrassField()->Build(1.0)) {}
				Lake->GetGrassField()->ForceShown = Shot.Special == 995 ? 1 : -1;
			}
			return;
		}
		if (Shot.Special >= 990 && Shot.Special <= 992 && Player)
		{
			Player->SetActorLocation(Shot.View.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(Shot.View.Rotator());
			if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
			{
				Lake->SetFogTreeLod(Shot.Special - 990);
			}
			return;
		}
		if (Shot.Special >= 70 && Shot.Special <= 75 && Player)
		{
			Player->GetArsenalMutable().TakeWeapon(EWeapon::Sniper);
			Player->WeaponsChanged();
			Player->SetActorLocation(Shot.View.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(Shot.View.Rotator());
			if (!Player->IsAiming())
			{
				Player->ToggleAim();
			}
			if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->GetGrassField())
			{
				while (!Lake->GetGrassField()->Build(1.0)) {}
				UE_LOG(LogTemp, Display, TEXT("[shots] 2D grass on the whole map: %d in %d tiles"), Lake->GetGrassField()->GetCount(), Lake->GetGrassField()->GetTiles().Num());
				Lake->GetGrassField()->ForceShown = Shot.Special < 72 ? 1 : 0;
			}
			return;
		}
		if (Shot.Special >= 42 && Shot.Special <= 45 && Player)
		{
			FArsenal& A = Player->GetArsenalMutable();
			A.TakeWeapon(Shot.Special == 42 ? EWeapon::Sniper : Shot.Special == 43 ? EWeapon::Rocket : EWeapon::Shotgun);
			Player->WeaponsChanged();
			A.State().Ammo = 0;
			A.State().Cooldown = 0.f;
			if (Shot.Special == 45)
			{
				A.State().Reserve = 0;
			}
			else
			{
				A.State().StartReload();
				A.State().Tick(A.State().ReloadTime * (Shot.Special == 44 ? 0.9f : 0.4f));
			}
			Player->bHoldFireForShots = Shot.Special == 45;
			Player->SetFiring(Shot.Special == 45);
			return;
		}
		if ((Shot.Special == 21 || Shot.Special == 22) && Player)
		{
			Player->GetArsenalMutable().bDash = true;
			if (Shot.Special == 22)
			{
				UE_LOG(LogTemp, Display, TEXT("[shots] dash: %d"), Player->TryDash());
			}
			return;
		}
		if ((Shot.Special == 82 || Shot.Special == 83) && Player)
		{
			SetUpPlantingForShots(PC, GetWorld()->GetAuthGameMode<ALakeGameMode>(), Shot.Special - 82);
			return;
		}
		if ((Shot.Special == 80 || Shot.Special == 81) && Player)
		{
			ALandmine::RemoveAll(GetWorld());
			// Along the shore (straight ahead is the lake): one close by, the others further and further away.
			Player->SetInvincible(100.f);
			const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
			const FRotator R(Shot.Pitch, Shot.View.Rotator().Yaw + 100.f, 0.f);
			const FVector Fwd = FRotator(0.f, R.Yaw, 0.f).Vector(), Right = FVector::CrossProduct(FVector::UpVector, Fwd);
			PC->SetControlRotation(R);
			FVector At = FVector::ZeroVector;
			TArray<FVector2D> Places = { FVector2D(14.f, 0.f) };
			if (Shot.Special == 80)
			{
				Places = { FVector2D(4.5f, 0.f), FVector2D(12.f, -2.f), FVector2D(25.f, 2.f), FVector2D(45.f, -3.f), FVector2D(70.f, 6.f) };
			}
			for (const FVector2D& Place : Places)
			{
				At = Player->GetActorLocation() + (Fwd * Place.X + Right * Place.Y) * 100.f;
				At.Z = Lake->GetGroundZ(FVector2D(At));
				ALandmine::Lay(GetWorld(), At);
			}
			if (Shot.Special == 81)
			{
				for (const float Side : { -250.f, 0.f, 260.f })
				{
					FActorSpawnParameters Always;
					Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					GetWorld()->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), At + Right * Side + Fwd * 200.f + FVector(0, 0, 100.f), (-Fwd).Rotation(), Always);
				}
				ALandmine::ShotAlong(GetWorld(), Player->GetActorLocation(), At + FVector(0, 0, 20.f));
			}
			return;
		}
		if ((Shot.Special == 23 || Shot.Special == 24) && Player)
		{
			Player->GetArsenalMutable().bRage = Shot.Special == 23;
			Player->GetArsenalMutable().bInstinct = Shot.Special == 24;
			if (Shot.Special == 23)
			{
				Player->SetRageForShots(0.75f);
			}
			else
			{
				Player->TakeDamage(100.f, FDamageEvent(), nullptr, nullptr); // the health on screen is more than 140 again in the picture
			}
			return;
		}
		if (Shot.Special >= 85 && Shot.Special <= 88 && Player)
		{
			// (Away from the lake.)
			PC->SetControlRotation(FRotator(Shot.Special == 85 ? -14.f : -4.f, Shot.View.Rotator().Yaw + 180.f, 0.f));
			Player->SetInvincible(100.f);
			for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
			{
				It->Destroy();
			}
			if (ALakeWorld* L = ALakeWorld::Find(GetWorld()))
			{
				L->RestoreTrees();
			}
			if (Shot.Special == 85)
			{
				Player->FireForShots(EWeapon::Barrels);
				return;
			}
			ABarrel::RemoveAll(GetWorld());
			Player->GetArsenalMutable().TakeWeapon(EWeapon::Pistol);
			Player->WeaponsChanged();
			const FVector Ahead = FRotator(0.f, PC->GetControlRotation().Yaw, 0.f).Vector(), Side(-Ahead.Y, Ahead.X, 0.f);
			const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
			ABarrel* First = nullptr;
			for (int32 i = 0; i < 5; ++i)
			{
				const float Far = Shot.Special == 86 ? 450.f + 160.f * i : 1700.f;
				const FVector2D XY(Player->GetActorLocation() + Ahead * Far + Side * (i - 2) * (Shot.Special == 86 ? 170.f : 430.f));
				ABarrel* const B = ABarrel::Place(GetWorld(), FVector(XY, Lake ? Lake->GetGroundZ(XY) : 0.f), 70.f * i, BarrelRules::BlastDamage, Player);
				First = First ? First : B;
			}
			if (Shot.Special >= 87 && First)
			{
				First->Strike(0.05f);
			}
			return;
		}
		if (Shot.Special >= 100 && GM && GM->IsTutorial())
		{
			if (GM->GetMatchState() == ELakeMatchState::Menu)
			{
				GM->StartNewGame(true);
				Player = Cast<AFPSCharacter>(PC->GetPawn());
			}
			TutorialRules::EStep Step = TutorialRules::EStep(Shot.Special - 100);
			if (!Player)
			{
				return;
			}
			FArsenal& A = Player->GetArsenalMutable();
			for (TActorIterator<AWeaponPickup> It(GetWorld()); It; ++It)
			{
				It->Destroy(); // (taken by now)
			}
			if (Shot.Special - 100 == TutorialRules::NumSteps + 2)
			{
				GM->SetPaused(false);
				HUD->SetScreen(EMenuScreen::None);
				GM->GoToTutorialStep(TutorialRules::EStep::Grenade);
				GM->TutorialDo(TutorialRules::EAction::ThrewGrenade); // and the end screen after GOOD!
				return;
			}
			if (Step > TutorialRules::EStep::Count)
			{
				GM->SetPaused(true);
				return;
			}
			if (Step == TutorialRules::EStep::ThrowC4)
			{
				GM->LeaveStartShop();
				HUD->SetScreen(EMenuScreen::None);
			}
			if (Step == TutorialRules::EStep::Fire || Step == TutorialRules::EStep::Aim)
			{
				A.TakeWeapon(Step == TutorialRules::EStep::Aim ? EWeapon::Sniper : EWeapon::Shotgun);
				A.SetSlot(2, EWeapon::Shotgun);
			}
			if (Step == TutorialRules::EStep::ThrowC4)
			{
				A.SetSlot(3, EWeapon::C4);
				A.SelectSlot(3);
			}
			if (Step == TutorialRules::EStep::Detonate)
			{
				Player->FireForShots(EWeapon::C4);
			}
			Player->WeaponsChanged();
			if (Step == TutorialRules::EStep::Count)
			{
				GM->GoToTutorialStep(TutorialRules::EStep::Grenade);
				GM->TutorialDo(TutorialRules::EAction::ThrewGrenade); // GOOD! first
				return;
			}
			GM->GoToTutorialStep(Step);
			if (TutorialRules::IsInShop(Step))
			{
				HUD->ShopTab = Step == TutorialRules::EStep::Sell ? EShopTab::Sell : Step == TutorialRules::EStep::Buy ? EShopTab::Buy : EShopTab::Upgrade;
				HUD->ShopSlot = FMath::Max(0, A.FindSlot(Step == TutorialRules::EStep::Sell ? EWeapon::Shotgun : EWeapon::Sniper));
			}
			return;
		}
		if (Shot.Special == 2 && GM)
		{
			GM->ApplyCode(TEXT("skipTime8"));
			return;
		}
		if (Shot.MenuScreen > 0 && GM && HUD)
		{
			const int32 M = Shot.MenuScreen;
			if (M >= 9)
			{
				if (GM->GetMatchState() == ELakeMatchState::Menu)
				{
					// Already on the main menu (if filtered via -shots).
				}
				else if (!GM->IsPaused())
				{
					GM->SetPaused(true);
				}
				if (M == 9)
				{
					HUD->TestConfig.Clear();
					HUD->TestConfig.Set(0, 5);
					HUD->TestConfig.Set(3, 2);
					HUD->TestConfig.Set(5, 1);
					HUD->SetScreen(EMenuScreen::TestSetup);
				}
				else if (M == 16)
				{
					// The main menu's LOAD on its castle tab, with a few made-up games in both files.
					if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
					{
						for (int32 i = 1; i <= 8; ++i)
						{
							FLakeSaveEntry E;
							E.bCastle = i % 2 == 0;
							E.Day = i;
							E.Money = 1500 * i;
							E.Name = FString::Printf(TEXT("%s %d"), E.bCastle ? TEXT("Tower") : TEXT("Yard"), i);
							Saves->Add(E);
						}
						const ULakeSaveGame* Again = ULakeSaveGame::LoadOrCreate();
						UE_LOG(LogTemp, Display, TEXT("Save files check: %d castle, %d other, castle file there %d"), ULakeSaveGame::Only(Again->Entries, true).Num(),
							ULakeSaveGame::Only(Again->Entries, false).Num(), UGameplayStatics::DoesSaveGameExist(ULakeSaveGame::CastleSlotName(), 0));
					}
					HUD->LoadTab = int32(ESaveKind::Castle);
					HUD->SetScreen(EMenuScreen::Load);
				}
				else if (M == 20)
				{
					if (GM->GetMatchState() == ELakeMatchState::Menu)
					{
						// On its own (-shots=19s) it goes the real way: NEW GAME asks for the choice, then the start shop, the
						// briefing, the days.
						GM->StartNewGame(true);
						const bool bAsked = GM->IsChoosingSpecial() && !GM->IsInStartShop() && HUD->GetScreen() == EMenuScreen::SpecialChoice;
						GM->LeaveStartShop();
						const bool bNoSkip = GM->IsChoosingSpecial();
						GM->ChooseSpecial(SpecialRules::EPlan::FirstHalf, EWeapon::WireGun);
						auto HasIt = [&]() { const AFPSCharacter* C = Cast<AFPSCharacter>(PC->GetPawn()); return C && C->GetArsenal().Has(EWeapon::WireGun); };
						const bool bShop = GM->IsInStartShop() && HUD->GetScreen() == EMenuScreen::Shop && !GM->IsChoosingSpecial() && HasIt();
						GM->LeaveStartShop();
						const bool bGotIt = GM->GetMatchState() == ELakeMatchState::Briefing && HasIt();
						GM->ContinueFromBriefing();
						const bool bHowTo = GM->GetMatchState() == ELakeMatchState::Briefing && HUD->GetScreen() == EMenuScreen::HowToPlay;
						GM->ContinueFromBriefing();
						const bool bStarted = GM->GetMatchState() == ELakeMatchState::Playing && HUD->GetScreen() == EMenuScreen::None;
						UE_LOG(LogTemp, Display, TEXT("How to play check: after the briefing %d, then the mission starts %d"), bHowTo, bStarted);
						GM->GoToDay(SpecialRules::HalfDays);
						const bool bHalf = HasIt();
						GM->SaveGame(TEXT("Special"));
						GM->GoToDay(SpecialRules::HalfDays + 1);
						const bool bAfter = HasIt();
						GM->GoToDay(SpecialRules::LastDay);
						const bool bLast = HasIt();
						const bool bLoaded = GM->LoadGame(0) && HasIt() && GM->GetSpecialChoice().Plan == SpecialRules::EPlan::FirstHalf;
						UE_LOG(LogTemp, Display, TEXT("Special choice check: asked first %d, can't skip %d, then the shop %d, briefing with it %d, day 7 has it %d, day 8 %d, day 14 %d, loaded %d"),
							bAsked, bNoSkip, bShop, bGotIt, bHalf, bAfter, bLast, bLoaded);
						GM->SetPaused(true);
					}
					HUD->SpecialPicked = NoWeapon;
					HUD->bSpecialNone = false;
					HUD->SetScreen(EMenuScreen::SpecialChoice);
				}
				else if (M == 21 || M == 22)
				{
					HUD->SpecialPicked = M == 21 ? EWeapon::WireGun : NoWeapon;
					HUD->bSpecialNone = M == 22;
					HUD->SetScreen(EMenuScreen::SpecialChoice);
				}
				else if (M == 27 || M == 28 || M == 40 || M == 41)
				{
					HUD->SpecialPicked = M == 27 ? EWeapon::Instinct : M >= 40 ? EWeapon::Barrels : EWeapon::Rage;
					HUD->SpecialWay = M == 41 ? 1 : 0;
					HUD->bSpecialNone = false;
					HUD->SetScreen(EMenuScreen::SpecialChoice);
				}
				else if (M == 38 || M == 39)
				{
					HUD->SpecialPicked = EWeapon::Landmines;
					HUD->SpecialWay = M - 38;
					HUD->bSpecialNone = false;
					HUD->SetScreen(EMenuScreen::SpecialChoice);
				}
				else if (M == 29)
				{
					if (Player)
					{
						Player->GetArsenalMutable().bInstinct = true;
					}
					HUD->ShopTab = EShopTab::Upgrade;
					HUD->SetScreen(EMenuScreen::Shop);
				}
				else if (M == 32)
				{
					GM->SetLabyrinthPreviewForShots(LabyrinthRules::LevelOf(ALakeWorld::Find(GetWorld())->GetLabyrinthLevel()), 225.48, false);
					if (!FParse::Param(FCommandLine::Get(), TEXT("norecords")))
					{
						GM->SetRecordsForShots();
					}
					HUD->bLabyrinthForTwo = FParse::Param(FCommandLine::Get(), TEXT("fortwo")); // (-fortwo: the host's choice)
					HUD->SetScreen(EMenuScreen::LabyrinthLevels);
				}
				else if (M == 35 || M == 36)
				{
					if (M == 35)
					{
						HUD->SetScreen(EMenuScreen::LabyrinthCode);
						HUD->GetTyped() = LabyrinthRules::UnlockAllCode;
					}
					else if (AFPSPlayerController* Typist = Cast<AFPSPlayerController>(PC))
					{
						Typist->SubmitTypedSoon(LabyrinthRules::UnlockAllCode); // as from the phone's keyboard, on the screen of the shot before
					}
				}
				else if (M == 37)
				{
					GM->ShowMenuCameraForShots(); // (alone; -storebuild: EXTRAS is there only once mission 4 is beaten, so again after a run of 19m)
					HUD->SetScreen(EMenuScreen::None);
				}
				else if (M == 60)
				{
					GM->SetLabyrinthPreviewForShots(LabyrinthRules::LevelOf(ALakeWorld::Find(GetWorld())->GetLabyrinthLevel()), 225.48, true);
					HUD->SetScreen(EMenuScreen::None);
				}
				else if (M == 30 || M == 31)
				{
					FGameSettings::Get().EnemyCount = M == 30 ? 0.f : 1.3f;
					FGameSettings::Get().Difficulty = M == 30 ? 0.f : -0.7f;
					FGameSettings::Get().MoneyGain = M == 30 ? 0.f : -1.4f;
					HUD->AskDifficulty(EMenuButton::NewGame, 0);
				}
				else if (M == 47)
				{
					HUD->SetScreen(EMenuScreen::Settings);
					HUD->SettingsTab = ESettingsTab::Multiplayer;
				}
				else if (M == 46)
				{
					HUD->bShotGames = true;
					HUD->bHostInternet = true;
					HUD->SetScreen(EMenuScreen::OpenGames);
				}
				else if (M == 45)
				{
					HUD->SetScreen(EMenuScreen::JoinCode);
					for (const TCHAR* C = TEXT("4821"); *C; ++C)
					{
						HUD->TypeChar(*C);
					}
				}
				else if (M == 33 || M == 34)
				{
					GM->SetRecordsForShots();
					HUD->SetScreen(M == 33 ? EMenuScreen::Multi : EMenuScreen::MultiMaps);
				}
				else if (M == 25)
				{
					HUD->SetScreen(EMenuScreen::HowToPlay);
				}
				else if (M == 23)
				{
					HUD->SetScreen(EMenuScreen::ExtrasLocked); // (-storebuild: what the locked EXTRAS button shows)
				}
				else if (M == 18)
				{
					GM->SetRecordsForShots();
					HUD->SetScreen(EMenuScreen::Extras);
				}
				else if (M == 17 || M == 19)
				{
					// The Lake beaten: a saved day 14 is loaded and won.
					if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
					{
						FLakeSaveEntry E;
						E.Name = TEXT("Last day");
						E.Day = LevelPlans::MaxLakeDays;
						E.Kills = 1284;
						// (19: begun before the time was counted, days 9-14 since then.)
						E.PlaySeconds = M == 17 ? 0.0 : -1.0;
						E.Headshots = M == 17 ? 317 : -1;
						E.DaySeconds.SetNumZeroed(LevelPlans::MaxLakeDays);
						for (int32 Day = M == 17 ? 1 : 9; Day <= LevelPlans::MaxLakeDays; ++Day)
						{
							E.DaySeconds[Day - 1] = 200.37 + 61.5 * Day + (Day == LevelPlans::MaxLakeDays ? 3300.0 : 0.0);
							E.PlaySeconds += M == 17 ? E.DaySeconds[Day - 1] : 0.0;
						}
						Saves->Add(E);
					}
					GM->LoadGame(0);
					GM->ContinueFromBriefing();
					GM->EndDayForShots(5200);
					HUD->SetScreen(EMenuScreen::None);
				}
				else if (M == 15)
				{
					// -storebuild -reviewcode=<the code>: it must open everything, a wrong one nothing.
					if (FString Review; FParse::Value(FCommandLine::Get(), TEXT("reviewcode="), Review))
					{
						auto State = [&]() { return FString::Printf(TEXT("extras open %d, survival %d, codes %d"), GM->AreExtrasUnlocked(),
							 GM->IsSurvivalUnlocked(), GM->AreCodesAllowed()); };
						const FString Before = State();
						GM->ApplyCode(TEXT("wrong1"));
						const FString Wrong = State();
						const FString Said = GM->ApplyCode(Review);
						UE_LOG(LogTemp, Display, TEXT("Review code check: before [%s], wrong [%s], right [%s] '%s'"), *Before, *Wrong, *State(), *Said);
						if (GM->GetMatchState() == ELakeMatchState::Menu)
						{
							GM->StartNewGame(false);
						}
						GM->ContinueFromBriefing();
						const FString Skipped = GM->ApplyCode(TEXT("skipDay10"));
						UE_LOG(LogTemp, Display, TEXT("Review skipDay10 check: '%s', now day %d"), *Skipped, GM->GetDayClock().Day);
					}
					HUD->SetScreen(EMenuScreen::Privacy);
				}
				else if (M == 14)
				{
					// With -storebuild: EXTRAS are locked, but mission 11 follows mission 10 as in the phone version.
					if (DayLock::IsStoreBuild())
					{
						if (GM->GetMatchState() == ELakeMatchState::Menu)
						{
							GM->StartNewGame(false);
						}
						GM->ShowExtrasLocked();
						const bool bLocked = !GM->AreExtrasUnlocked() && HUD->GetScreen() == EMenuScreen::ExtrasLocked;
						HUD->SetScreen(EMenuScreen::None);
						GM->GoToDay(10);
						GM->ContinueFromBriefing();
						GM->EndDayForShots(5200);
						GM->NextDay();
						if (AFPSCharacter* Me = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
						{
							Me->SetInvincible(60.f); // (the game runs on, among the giants posed for other shots)
						}
						UE_LOG(LogTemp, Display, TEXT("Extras lock check: locked %d, after mission 10 comes %d, waiting %d, left %s"), bLocked, GM->GetDayClock().Day,
							GM->GetExtrasLock().IsWaiting(), *DayLock::FormatLeft(GM->GetExtrasLock().TimeLeft(FDateTime::UtcNow())));
					}
				}
				else if (M == 24)
				{
					GM->ShowMenuCameraForShots(); // the real way: main menu, NEW GAME, the item choice
					GM->StartNewGame(true);
					GM->ChooseSpecial(SpecialRules::EPlan::None, NoWeapon);
				}
				else if (FString(Shot.Name) == TEXT("19zi_tutorial_ask"))
				{
					HUD->SetScreen(EMenuScreen::TutorialAsk);
					UE_LOG(LogTemp, Display, TEXT("Tutorial check: would be offered %d"), ALakeGameMode::ShouldOfferTutorial());
				}
				else if (M == 43)
				{
					HUD->SetScreen(EMenuScreen::RateApp);
				}
				else if (M == 44)
				{
					HUD->SettingsTab = ESettingsTab::General;
					HUD->SetScreen(EMenuScreen::Settings);
				}
				else if (M == 26)
				{
					GM->StartNewGame(false);
					GM->OnPlayerDied();
					GM->StartNewGame(true); // reloads the map: ShootAfterReload takes over
				}
				else if (M == 13)
				{
					GM->SetRecordsForShots();
					HUD->SetScreen(EMenuScreen::SurvivalMaps);
				}
				else
				{
					HUD->InfoTab = M == 10 ? EInfoTab::Waves : M == 11 ? EInfoTab::Survival : EInfoTab::GunDps;
					HUD->InfoLevel = 2;
					HUD->InfoWavesPage = 0;
					HUD->InfoSurvivalStart = 1;
					HUD->InfoDpsStartLevel = 0;
					HUD->SetScreen(EMenuScreen::Info);
				}
				return;
			}
			if (M <= 4)
			{
				if (!GM->IsPaused())
				{
					GM->SetPaused(true);
				}
				const EMenuScreen Screens[] = { EMenuScreen::None, EMenuScreen::Settings, EMenuScreen::Codes, EMenuScreen::Save };
				HUD->SetScreen(Screens[M - 1]);
				HUD->SettingsTab = ESettingsTab::Graphics; // the fuller one
				if (M == 3)
				{
					HUD->GetTyped() = TEXT("invincibility10");
				}
				if (M == 4)
				{
					HUD->GetTyped() = TEXT("Lake house");
					GM->SaveGame(TEXT("Lake house")); // so the LOAD screen has something in it
				}
				return;
			}
			if (M == 8)
			{
				// LOAD in a game: only the saved games of this map.
				if (GM->GetMatchState() == ELakeMatchState::Menu)
				{
					GM->StartNewGame(false);
				}
				GM->SetPaused(true);
				HUD->SetScreen(EMenuScreen::Load);
				return;
			}
			if (GM->GetMatchState() == ELakeMatchState::Menu)
			{
				GM->StartNewGame(false); // (one of these shots on its own)
			}
			if (GM->GetMatchState() != ELakeMatchState::DayEnd)
			{
				GM->SetPaused(false);
				GM->EndDayForShots(5200);
			}
			if (int32 Euros = 0; FParse::Value(FCommandLine::Get(), TEXT("shopeuros="), Euros))
			{
				GM->GetEurosMutable() = Euros; // (which weapons are grey)
			}
			if (AFPSCharacter* Buyer = M == 7 ? Cast<AFPSCharacter>(PC->GetPawn()) : nullptr)
			{
				// A full gun, two that need a refill and the knife: bullets, refill prices, OWNED.
				FArsenal& Carried = Buyer->GetArsenalMutable();
				Carried.SetSlot(0, EWeapon::Knife);
				Carried.SetSlot(1, EWeapon::Pistol);
				Carried.SetSlot(2, EWeapon::Shotgun);
				Carried.LoadOneMagazine(2);
				Carried.SetSlot(3, EWeapon::Rocket);
				Carried.SelectSlot(3);
				Carried.State().Reserve = 2;
			}
			HUD->ShopTab = M == 7 ? EShopTab::Buy : EShopTab::Upgrade;
			HUD->SetScreen(M == 5 ? EMenuScreen::None : EMenuScreen::Shop);
			return;
		}
		if (Shot.FireWeapon >= 0 && Player)
		{
			FRotator R = PC->GetControlRotation();
			R.Pitch = Shot.Pitch;
			PC->SetControlRotation(R);
			Player->FireForShots(EWeapon(Shot.FireWeapon));
			return;
		}
		// Start a real game so the in-game HUD + touch controls are drawn.
		if (GM)
		{
			GM->StartNewGame(false);
			if (Shot.Special == 46)
			{
				GM->SetLabyrinthPreviewForShots(LabyrinthRules::LevelOf(ALakeWorld::Find(GetWorld())->GetLabyrinthLevel()), 225.48, false);
			}
			if (Shot.Special == 52 && Player)
			{
				Player->SetActorLocation(Shot.View.GetLocation() - FVector(0.f, 0.f, 60.f), false, nullptr, ETeleportType::TeleportPhysics);
				PC->SetControlRotation(Shot.View.Rotator());
			}
			if (Shot.Special == 7)
			{
				GM->WinCastleForShots(300.f);
			}
			if (Shot.Special == 17 && Player)
			{
				GM->ApplyCode(TEXT("moneyadd10000"));
				GM->ApplyCode(TEXT("moneyadd10000"));
				GM->BuyCastleMap();
				GM->SetPaused(false);
				Player->SetActorLocation(Shot.View.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
				PC->SetControlRotation(Shot.View.Rotator());
				if (HUD)
				{
					HUD->SetScreen(EMenuScreen::None);
				}
			}
			if (Shot.Special == 4)
			{
				// Castle Defence live shot: hide showcase pair and launch Wave 1 immediately!
				for (AActor* E : Extras)
				{
					if (E)
					{
						E->SetActorHiddenInGame(true);
					}
				}
				GM->ForceCastleWaveForShots(1);
			}
		}
		if (Model)
		{
			Model->SetActorHiddenInGame(true);
		}
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.Special == 5 && GM)
	{
		// Castle Defence day 4, wave 4: the giant beats on the gate (seen from outside).
		GM->StartNewGame(false);
		GM->ForceCastleWaveForShots(CastleSurvivalRules::FirstWaveOfDay(CastleSurvivalRules::GiantDay) + CastleSurvivalRules::GiantArrivesWaveInDay - 1);
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.Special == 20 && GM)
	{
		GM->StartNewGame(false);
		GM->ForceCastleWaveForShots(CastleSurvivalRules::FirstWaveOfDay(8) + CastleSurvivalRules::WavesPerDay - 1);
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
		{
			if (IsValid(E) && E->GetKind() == EEnemyKind::Flyer && !E->IsDead())
			{
				UGameplayStatics::ApplyDamage(E, 1e6f, nullptr, nullptr, UDamageType::StaticClass());
				break;
			}
		}
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.Special == 6 && GM)
	{
		// Castle Defence day 5, wave 4: the gate is broken already and another giant comes in.
		GM->StartNewGame(false);
		if (AEnemyCreature* Old = GM->GetCastleGiant())
		{
			Old->Destroy();
		}
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->SetCastleGateBroken(true);
		}
		GM->ForceCastleWaveForShots(CastleSurvivalRules::FirstWaveOfDay(CastleSurvivalRules::GiantDay + 1) + CastleSurvivalRules::GiantArrivesWaveInDay - 1);
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); Shot.Special == 12 && GM)
	{
		// Castle Defence day 9: the boss brute comes in through the broken gate.
		GM->StartNewGame(false);
		for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
		{
			if (IsValid(E))
			{
				E->Destroy();
			}
		}
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->SetCastleGateBroken(true);
		}
		GM->ForceCastleWaveForShots(CastleSurvivalRules::FirstWaveOfDay(CastleSurvivalRules::Days));
		GM->SpawnCastleBossBrute();
	}
	Camera->SetActorTransform(Shot.View);
	Camera->GetCameraComponent()->SetFieldOfView(Shot.Fov);
	PC->SetViewTarget(Camera);
	if (Shot.Special == 3)
	{
		// Show both side-by-side showcase flyers (Big-Winged + Small-Winged).
		for (int32 i = 0; i < Extras.Num(); ++i)
		{
			if (Extras[i])
			{
				Extras[i]->SetActorHiddenInGame(i != Shot.Extra && i != Shot.Extra + 1);
			}
		}
		return;
	}
	if (Model)
	{
		FHitResult Hit;
		const FVector L = Model->GetActorLocation();
		const bool bGround = GetWorld()->LineTraceSingleByChannel(Hit, L + FVector(0, 0, 500), L - FVector(0, 0, 5000), ECC_WorldStatic);
		UE_LOG(LogTemp, Log, TEXT("[shots] %s: creature at %s, ground trace %d at %s (%s)"), *Shot.Name, *L.ToString(), bGround, *Hit.Location.ToString(), *GetNameSafe(Hit.GetComponent()));
		Model->SetActorHiddenInGame(!Shot.bCreature);
		if (Extras.IsValidIndex(Shot.Extra) && Extras[Shot.Extra])
		{
			const AAllyFighter* A = Cast<AAllyFighter>(Extras[Shot.Extra]);
			UE_LOG(LogTemp, Log, TEXT("[shots] %s: extra %s at %s, velocity %s, health %.0f"), *Shot.Name, *Extras[Shot.Extra]->GetName(), *Extras[Shot.Extra]->GetActorLocation().ToString(),
				*Extras[Shot.Extra]->GetVelocity().ToString(), A ? A->GetHealth() : -1.f);
		}
		for (int32 i = 0; i < Extras.Num(); ++i)
		{
			if (Extras[i])
			{
				Extras[i]->SetActorHiddenInGame(i != Shot.Extra);
			}
		}
		if (Shot.bKillExtra && Extras.IsValidIndex(Shot.Extra) && Extras[Shot.Extra])
		{
			Extras[Shot.Extra]->TakeDamage(1.e6f, FDamageEvent(), nullptr, this);
		}
		if (Shot.Special == 10)
		{
			Model->Confuse();
		}
		if (Shot.bSurprised)
		{
			Model->TakeDamage(1.f, FDamageEvent(), nullptr, this);
		}
	}
}

void ALakeShotDirector::TickHutVideo(float DeltaSeconds)
{
	if (bVideoPending)
	{
		bVideoPending = false; // this frame's screenshot is being written
		return;
	}
	AChickenHut* Hut = nullptr;
	for (TActorIterator<AChickenHut> It(GetWorld()); It; ++It)
	{
		Hut = *It;
	}
	if (!Hut || VideoFrame >= VideoFrames)
	{
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
		bHutVideo = false;
		return;
	}
	const float WalkT = VideoStart + VideoFrame / 30.f;
	Hut->ShowAt(WalkT);
	const FVector At = Hut->GetActorLocation();
	FShot Frame{ TEXT("hutvideo"), Look(VideoCamera, FVector(At.X, At.Y, VideoLookZ)) };
	Frame.HutSeconds = WalkT;
	ApplyShot(Frame);
	// Frame 0 is held while the world settles (sky capture, shaders, grass round the camera).
	VideoSettle += DeltaSeconds;
	if (VideoSettle < 5.f)
	{
		return;
	}
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / FString::Printf(TEXT("hutvideo/f_%05d.png"), VideoFrame));
	FScreenshotRequest::RequestScreenshot(File, false, false);
	bVideoPending = true;
	++VideoFrame;
}

void ALakeShotDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHutVideo)
	{
		TickHutVideo(DeltaSeconds);
		return;
	}
	if (Shots.Num() == 0)
	{
		return;
	}
	Timer -= DeltaSeconds;
	if (Index < 0)
	{
		// Let the world settle (sky capture, shaders) before the first shot.
		if (Timer < -4.f)
		{
			Index = 0;
			ApplyShot(Shots[0]);
			Timer = 1.2f;
			bCaptured = false;
		}
		return;
	}
	if (Shots[Index].CloseHand > 0 && Camera)
	{
		AimAtHand(Shots[Index]);
	}
	if (Timer > 0.f)
	{
		return;
	}
	if (!bCaptured && Shots[Index].Special >= 70 && Fighter.IsValid() && !Fighter->IsDead() && !Fighter->IsBlowLanding() && Timer > -4.f)
	{
		return;
	}
	if (!bCaptured && Shots[Index].Name.StartsWith(TEXT("char_")))
	{
#if WITH_EDITOR
		if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
		{
			GShaderCompilingManager->FinishAllCompilation();
			Timer = 0.25f;
			return;
		}
#endif
		if ((Shots[Index].Name.StartsWith(TEXT("char_page_")) || Shots[Index].Name.StartsWith(TEXT("char_grip_")))
			&& Shots[Index].Name != TEXT("char_page_multi"))
		{
			if (const ACharacterPreviewRoom* Room = ACharacterPreviewRoom::Find(GetWorld()); Room && !Room->IsDrawable() && Timer > -5.f)
			{
				return;
			}
		}
	}
	if (!bCaptured)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ScreenShotDir() / (Shots[Index].Name + TEXT(".png")));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		bCaptured = true;
		Timer = 0.4f;
		return;
	}
	++Index;
	if (Index >= Shots.Num())
	{
		UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
		Shots.Reset();
		return;
	}
	ApplyShot(Shots[Index]);
	Timer = Shots[Index].bSurprised ? 0.25f : Shots[Index].Delay;
	bCaptured = false;
}
