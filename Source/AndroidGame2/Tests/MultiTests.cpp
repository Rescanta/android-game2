#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ally/AllyFighter.h"
#include "Audio/MusicRules.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/LakeGameMode.h"
#include "Game/MultiRules.h"
#include "Game/Survival2Rules.h"
#include "Game/SurvivalMaps.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "Player/WallBlock.h"
#include "World/GrandCastleLayout.h"
#include "World/GrandCastleNav.h"
#include "World/LakeWorld.h"
#include "World/RuinsLayout.h"
#include "Game/SurvivalRules.h"
#include "World/LakeTerrain.h"

namespace MultiTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The world a host's phone loads for that map. */
	struct FMultiWorld
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		explicit FMultiWorld(MultiRules::EMap Map)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("MultiWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			const FURL URL(nullptr, *(TEXT("/Game/Maps/Lake?") + MultiRules::HostOptions(Map)), TRAVEL_Absolute);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
			Lake = World->SpawnActor<ALakeWorld>();
			Tick(3);
		}
		~FMultiWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(int32 Frames = 1)
		{
			for (int32 i = 0; i < Frames; ++i)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
		}
		FVector At(const FVector& M) const { return Lake->GetActorLocation() + M * 100.f; }
		FVector FeetM(const APawn* P) const { return Lake->ToMetres(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight())); }
		AEnemyCreature* Spear(const FVector& FloorM)
		{
			const FTransform T(FRotator::ZeroRotator, At(FloorM) + FVector(0, 0, 120.f));
			AEnemyCreature* E = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T);
			E->SetKind(EEnemyKind::Spear);
			E->MakeSurvivor(1);
			E->FinishSpawning(T);
			return E;
		}
		/** Somebody for them to go for, who just stands there. */
		AAllyFighter* Victim(const FVector& FloorM)
		{
			AAllyFighter* F = World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), FTransform(At(FloorM) + FVector(0, 0, 100.f)));
			F->SetActorTickEnabled(false);
			return F;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMultiRulesTest, "AndroidGame2.Game.MultiRules", MultiTestsLocal::Flags)
bool FMultiRulesTest::RunTest(const FString& Parameters)
{
	using namespace MultiRules;
	// Only the pistol, the knife, the shotgun and the wall gun with one wall, pistol in hand; 5 grenades besides.
	const FArsenal A = StartingArsenal();
	TestEqual(TEXT("four weapons"), A.NumCarried(), 4);
	TestTrue(TEXT("pistol"), A.Has(EWeapon::Pistol));
	TestTrue(TEXT("knife"), A.Has(EWeapon::Knife));
	TestTrue(TEXT("shotgun"), A.Has(EWeapon::Shotgun));
	TestTrue(TEXT("wall gun, one wall"), A.Has(EWeapon::WallGun) && A.StateOfSlot(A.FindSlot(EWeapon::WallGun)).TotalAmmo() == 1);
	TestEqual(TEXT("5 grenades"), Grenades, 5);
	TestEqual(TEXT("pistol in hand"), A.GetCurrent(), EWeapon::Pistol);
	TestTrue(TEXT("pistol unlimited"), IsUnlimited(EWeapon::Pistol));
	TestFalse(TEXT("shotgun not"), IsUnlimited(EWeapon::Shotgun));

	// The pistol never runs out: shoot a whole magazine and more, the reserve stays full.
	FArsenal B = StartingArsenal();
	const int32 Full = B.StateOfSlot(0).Reserve;
	for (int32 Shot = 0; Shot < 500; ++Shot)
	{
		FRifleState S = B.StateOfSlot(0);
		if (S.Ammo <= 0)
		{
			S.Ammo = S.MagazineSize; // reloaded from the reserve
			S.Reserve -= S.MagazineSize;
		}
		--S.Ammo;
		B.SetSlotState(0, S);
		KeepUnlimitedFull(B);
	}
	TestTrue(TEXT("pistol never empty"), !B.StateOfSlot(0).IsEmpty());
	TestTrue(TEXT("reserve topped up"), B.StateOfSlot(0).Reserve >= FMath::Min(Full, B.StateOfSlot(0).MagazineSize));
	// The shotgun counts down as always.
	const int32 ShotgunSlot = B.FindSlot(EWeapon::Shotgun);
	FRifleState G = B.StateOfSlot(ShotgunSlot);
	G.Ammo -= 1;
	B.SetSlotState(ShotgunSlot, G);
	KeepUnlimitedFull(B);
	TestEqual(TEXT("shotgun not refilled"), B.StateOfSlot(ShotgunSlot).Ammo, G.Ammo);

	// HUD: the unlimited pistol shows only its magazine, no total.
	FRifleState P = A.StateOfSlot(0);
	P.Ammo = 7;
	TestEqual(TEXT("magazine only"), AmmoText(P, true), FString(TEXT("7")));
	TestTrue(TEXT("others show the total"), AmmoText(P, false).Contains(TEXT("/")));
	TestTrue(TEXT("knife shows nothing"), AmmoText(A.StateOfSlot(A.FindSlot(EWeapon::Knife)), true).IsEmpty());

	// Joining: an IPv4 address only.
	TestTrue(TEXT("lan ip"), IsValidIPv4(TEXT("192.168.1.23")));
	TestTrue(TEXT("spaces trimmed"), IsValidIPv4(TEXT(" 10.0.0.5 ")));
	TestFalse(TEXT("too few parts"), IsValidIPv4(TEXT("192.168.1")));
	TestFalse(TEXT("too many"), IsValidIPv4(TEXT("1.2.3.4.5")));
	TestFalse(TEXT("over 255"), IsValidIPv4(TEXT("192.168.1.256")));
	TestFalse(TEXT("letters"), IsValidIPv4(TEXT("192.168.a.1")));
	TestFalse(TEXT("empty part"), IsValidIPv4(TEXT("192..1.1")));
	TestFalse(TEXT("empty"), IsValidIPv4(TEXT("")));

	// Players: side by side, game over only when both are down, the first group waits for player 2.
	TestTrue(TEXT("spawns apart"), FVector2D::Distance(SpawnXY(0), SpawnXY(1)) >= 2.f);
	TestFalse(TEXT("one alive: on"), IsGameOver(1, 2));
	TestTrue(TEXT("both down: over"), IsGameOver(0, 2));
	TestTrue(TEXT("alone and down: over"), IsGameOver(0, 1));
	TestFalse(TEXT("waits alone"), CanStart(1));
	TestTrue(TEXT("starts with two"), CanStart(2));

	// The fog only at the edges: the middle (and most of the square) is clear, the band starts before the wall.
	TestFalse(TEXT("middle clear"), InFogBand(FVector2D::ZeroVector));
	TestFalse(TEXT("most of the square clear"), InFogBand(FVector2D(WalkHalfMetres - 6.f, 0.f)));
	TestTrue(TEXT("fog at the wall"), InFogBand(FVector2D(0.f, -WalkHalfMetres)));
	for (int32 L = 1; L < NumFogLayers; ++L)
	{
		TestTrue(TEXT("layers go outwards"), FogLayerDistance[L] > FogLayerDistance[L - 1]);
		TestTrue(TEXT("and get thicker"), FogLayerOpacity[L] > FogLayerOpacity[L - 1]);
	}
	TestEqual(TEXT("the last one is solid"), FogLayerOpacity[NumFogLayers - 1], 1.f);
	TestTrue(TEXT("floor reaches past the solid sheet"), FloorHalfMetres > WalkHalfMetres + FogLayerDistance[NumFogLayers - 1]);
	TestTrue(TEXT("survival groups fit inside"), WalkHalfMetres >= SurvivalRules::ArenaHalfMetres);

	// Wave spawns: never within 20 m of a living player, wherever the two stand (apart, together, by a wall, in a
	// corner), and spots already far enough stay where they were.
	const float Limit = WalkHalfMetres - 2.f;
	const TArray<TArray<FVector2D>> Cases = {
		{ FVector2D(0.f, -1.5f), FVector2D(0.f, 1.5f) },
		{ FVector2D(-20.f, 0.f), FVector2D(25.f, 0.f) },
		{ FVector2D(55.f, 55.f), FVector2D(-55.f, -55.f) },
		{ FVector2D(57.f, 0.f), FVector2D(57.f, 10.f) },
		{ FVector2D(30.f, 30.f) },
	};
	FRandomStream Rng(7);
	for (const TArray<FVector2D>& Players : Cases)
	{
		for (int32 Try = 0; Try < 20; ++Try)
		{
			FVector2D Mid = FVector2D::ZeroVector;
			for (const FVector2D& Pl : Players)
			{
				Mid += Pl / Players.Num();
			}
			TArray<FVector2D> Spots = SurvivalRules::GroupSpawn(Mid, FVector2D(FMath::Cos(Try * 1.3f), FMath::Sin(Try * 1.3f)), Rng);
			const TArray<FVector2D> Before = Spots;
			KeepAwayFromPlayers(Spots, Players, Limit);
			for (int32 i = 0; i < Spots.Num(); ++i)
			{
				TestTrue(FString::Printf(TEXT("spawn %.0f m from the nearest player (>= 20)"), NearestPlayerMetres(Spots[i], Players)),
					NearestPlayerMetres(Spots[i], Players) >= MinEnemySpawnMetres - 0.01f);
				TestTrue(TEXT("spawn inside the wall"), FMath::Abs(Spots[i].X) <= Limit && FMath::Abs(Spots[i].Y) <= Limit);
				if (NearestPlayerMetres(Before[i], Players) >= MinEnemySpawnMetres && FMath::Abs(Before[i].X) <= Limit && FMath::Abs(Before[i].Y) <= Limit)
				{
					TestEqual(TEXT("far enough already: kept"), Spots[i], Before[i]);
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMultiFieldTest, "AndroidGame2.World.MultiField", MultiTestsLocal::Flags)
bool FMultiFieldTest::RunTest(const FString& Parameters)
{
	// The multiplayer square: plain (no grass, no fog over the field), walkable up to the wall, flat.
	const FLakeTerrain T = FLakeTerrain::MakeMultiArena();
	TestTrue(TEXT("arena"), T.bArena);
	TestTrue(TEXT("plain: no grass"), T.bPlainArena);
	TestTrue(TEXT("fog band"), T.bEdgeFog);
	TestEqual(TEXT("walkable half"), T.ArenaHalf, MultiRules::WalkHalfMetres);
	TestTrue(TEXT("walkable inside"), T.DistanceInsideBoundary(0.f, 0.f) > 0.f && T.DistanceInsideBoundary(MultiRules::WalkHalfMetres - 1.f, 0.f) > 0.f);
	TestTrue(TEXT("not past the wall"), T.DistanceInsideBoundary(MultiRules::WalkHalfMetres + 1.f, 0.f) < 0.f);
	TestEqual(TEXT("flat"), T.Height(10.f, -20.f), T.Height(-40.f, 35.f));
	TestTrue(TEXT("ground covers the fog band"), T.HalfX >= MultiRules::FloorHalfMetres);
	TestEqual(TEXT("single player survival keeps its fog field"), FLakeTerrain::MakeArena(SurvivalRules::ArenaHalfMetres).bEdgeFog, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMultiMapsTest, "AndroidGame2.Game.MultiMaps", MultiTestsLocal::Flags)
bool FMultiMapsTest::RunTest(const FString& Parameters)
{
	using namespace MultiRules;
	// Every SURVIVAL map can be hosted (same order, name and picture), and the plain square.
	TestEqual(TEXT("all survival maps + the plain square"), NumMaps, SurvivalMaps::Num + 1);
	for (int32 i = 0; i < SurvivalMaps::Num; ++i)
	{
		TestEqual(TEXT("same map on the same card"), FString(Get(EMap(i)).Name), FString(SurvivalMaps::Get(SurvivalMaps::EMap(i)).Name));
		TestFalse(TEXT("locked like for one player"), IsOpen(EMap(i), false));
		TestTrue(TEXT("open like for one player"), IsOpen(EMap(i), true));
	}
	TestTrue(TEXT("the plain square is never locked"), IsOpen(EMap::Nothingness, false));
	TestEqual(TEXT("bad index"), FromIndex(99), EMap::Nothingness);
	TestEqual(TEXT("no map told"), FromOption(FString()), EMap::Nothingness);
	for (int32 i = 0; i < NumMaps; ++i)
	{
		const EMap Map = EMap(i);
		TestEqual(TEXT("option read back"), FromOption(Get(Map).Option), Map);
		TestNotNull(FString::Printf(TEXT("picture of %s"), Get(Map).Name), LoadObject<UTexture2D>(nullptr, Get(Map).Texture, nullptr, LOAD_NoWarn | LOAD_Quiet));
		// The host's world builds that map, multiplayer on.
		MultiTestsLocal::FMultiWorld W(Map);
		TestTrue(TEXT("multiplayer"), W.Lake->IsMultiplayer());
		TestEqual(FString::Printf(TEXT("%s is built"), Get(Map).Name), W.Lake->GetMultiMap(), Map);
		TestEqual(TEXT("host's map"), ALakeWorld::MultiMapOf(*W.World), Map);
		// The same rules everywhere: survival waves, no shop, the same guns.
		ALakeGameMode* GM = W.World->SpawnActor<ALakeGameMode>();
		FString Error;
		GM->InitGame(TEXT("/Game/Maps/Lake"), TEXT("?") + HostOptions(Map), Error);
		TestTrue(TEXT("multiplayer game"), GM->IsMulti() && GM->IsSurvival() && !GM->IsSurvival2() && !GM->IsGrandCastle());
		FString Told;
		GM->GameWelcomePlayer(nullptr, Told);
		TestEqual(TEXT("the joining phone is told the map"), FromOption(Told), Map);
		GM->StartNewGame(true);
		TestFalse(TEXT("no shop at the start"), GM->IsInStartShop());
		TestTrue(TEXT("waits for player 2"), GM->IsWaitingForPlayer());
		TestEqual(TEXT("nobody comes meanwhile"), GM->GetAliveEnemies(), 0);
		AFPSCharacter* C = W.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), W.Lake->GetPlayerSpawnTransform());
		if (TestNotNull(TEXT("player"), C))
		{
			TestTrue(TEXT("unlimited pistol"), C->HasUnlimitedPistol());
			TestEqual(TEXT("grenades"), C->GetGrenades(), Grenades);
			TestTrue(TEXT("the multiplayer guns"), C->GetArsenal().Has(EWeapon::Shotgun) && C->GetArsenal().Has(EWeapon::WallGun) && C->GetArsenal().Has(EWeapon::Knife));
		}
	}
	TestEqual(TEXT("fog's music"), ALakeGameMode::MusicModeOf(EMap::Fog), EMusicMode::Fog);
	TestEqual(TEXT("ruins' music"), ALakeGameMode::MusicModeOf(EMap::Ruins), EMusicMode::Ruins);
	TestEqual(TEXT("grand castle's music"), ALakeGameMode::MusicModeOf(EMap::GrandCastle), EMusicMode::GrandCastle);

	// RUINS: a wave never appears next to either player, wherever the two are, and always inside the pit.
	FRandomStream Rng(3);
	const TArray<TArray<FVector2D>> Cases = { { FVector2D(0.f, -1.5f), FVector2D(0.f, 1.5f) }, { FVector2D(-30.f, 0.f), FVector2D(30.f, 0.f) },
		{ FVector2D(0.f, 20.f), FVector2D(0.f, -8.f) }, { FVector2D(20.f, 20.f) } };
	for (const TArray<FVector2D>& Players : Cases)
	{
		for (int32 Try = 0; Try < 20; ++Try)
		{
			const TArray<FVector2D> Spots = Survival2Rules::WaveSpawns(Players, MinEnemySpawnMetres, Rng, 6 + 6 * (Try % 3));
			TestEqual(TEXT("everybody placed"), Spots.Num(), 6 + 6 * (Try % 3));
			for (const FVector2D& P : Spots)
			{
				TestTrue(FString::Printf(TEXT("ruins spawn %.1f m from the nearest player"), NearestPlayerMetres(P, Players)), NearestPlayerMetres(P, Players) >= MinEnemySpawnMetres - 0.01f);
				TestTrue(TEXT("in the pit"), RuinsLayout::IsInsideArena(P.X, P.Y));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrandCastleNavTest, "AndroidGame2.World.GrandCastleNav", MultiTestsLocal::Flags)
bool FGrandCastleNavTest::RunTest(const FString& Parameters)
{
	using namespace GrandCastleLayout;
	MultiTestsLocal::FMultiWorld W(MultiRules::EMap::GrandCastle);
	FGrandCastleNav& Nav = W.Lake->GetGrandCastleNav();
	const FVector Start(PlayerSpawnXY(), BaseZ);
	TestTrue(TEXT("free at the start"), Nav.IsFreeAt(Start));

	// A free spot in every Floor-1 hall, and every one of them can be reached from the start; the landings up the stairs too.
	TArray<FVector> Spots;
	for (const FRoomSpec& R : Rooms())
	{
		if (R.Floor != 0)
		{
			continue;
		}
		FVector Best(R.Center(), BaseZ);
		float BestD = 1e9f;
		for (float X = R.X0 + 1.f; X < R.X1; X += 1.f)
		{
			for (float Y = R.Y0 + 1.f; Y < R.Y1; Y += 1.f)
			{
				const FVector P(X, Y, BaseZ);
				if (Nav.IsFreeAt(P) && FVector2D::Distance(FVector2D(P), R.Center()) < BestD)
				{
					BestD = FVector2D::Distance(FVector2D(P), R.Center());
					Best = P;
				}
			}
		}
		Spots.Add(Best);
	}
	for (const FGrandStairSpec& St : GrandStairs())
	{
		if (St.Floor != 0)
		{
			continue;
		}
		Spots.Add(FVector((St.LandX0 + St.LandX1) * 0.5f, (St.Y0 + St.Y1) * 0.5f, St.LandingZ));
	}
	for (const FVector& P : Spots)
	{
		const float Metres = Nav.WalkMetres(Start, P);
		TestTrue(FString::Printf(TEXT("way to %s: %.0f m"), *P.ToCompactString(), Metres), Metres >= 0.f && Metres < 260.f);
	}

	// Waves: never near a player, never inside a wall or a pillar.
	FRandomStream Rng(5);
	const TArray<TArray<FVector>> Cases = { { Start }, { Start, FVector(Room(35).Center() + FVector2D(4.f, 4.f), BaseZ) }, { Spots[14], Spots[21] } };
	for (const TArray<FVector>& Players : Cases)
	{
		for (const int32 Count : { 6, 18 })
		{
			const TArray<FVector2D> Wave = Nav.SpawnPoints(Players, Count, Rng);
			TestEqual(TEXT("everybody placed"), Wave.Num(), Count);
			for (const FVector2D& P : Wave)
			{
				TestTrue(TEXT("free floor"), Nav.IsFreeAt(FVector(P, BaseZ)));
				for (const FVector& Player : Players)
				{
					TestTrue(TEXT("20 m from every player"), FVector2D::Distance(P, FVector2D(Player)) >= 20.f);
				}
			}
		}
	}

	// Real spear creatures get to somebody standing anywhere: far halls, the top of the stairs.
	struct FWalk { FVector From, To; };
	const FWalk Walks[] = { { Spots[35], Start }, { Spots[0], Spots[21] }, { Spots[30], Spots[8] }, { Spots[14], Spots[36] }, { Spots[20], Spots[39] }, { Spots[37], Spots[5] } };
	for (const FWalk& Walk : Walks)
	{
		AAllyFighter* Victim = W.Victim(Walk.To);
		AEnemyCreature* E = W.Spear(Walk.From);
		const float Way = Nav.WalkMetres(Walk.From, Walk.To);
		float Reached = -1.f;
		for (int32 f = 0; f < 60 * 60 && Reached < 0.f; ++f)
		{
			W.Tick();
			if (FVector::Dist(W.FeetM(E), W.FeetM(Victim)) < 2.f)
			{
				Reached = f / 60.f;
			}
		}
		TestTrue(FString::Printf(TEXT("creature from %s to %s (%.0f m) there after %.1f s (at %s now)"), *Walk.From.ToCompactString(), *Walk.To.ToCompactString(), Way, Reached,
			*W.FeetM(E).ToCompactString()), Reached >= 0.f && Reached < 6.f + Way / 3.f); // (walking pace is 3.4 m/s)
		AddInfo(FString::Printf(TEXT("%.0f m in %.1f s"), Way, Reached));
		E->Destroy();
		Victim->Destroy();
	}

	// Somebody walled in: a corner bastion's doorways closed with wall-gun walls. They go round while one way is open,
	// and break a wall down when none is.
	{
		const FRoomSpec& Bastion = Room(0);
		const FVector Inside = Spots[0], Outside = Spots[7];
		TArray<FTransform> Doors;
		for (const FDoorway& D : Doorways())
		{
			if (D.RoomA == Bastion.Id || D.RoomB == Bastion.Id)
			{
				const float Across = (D.WallMin + D.WallMax) * 0.5f;
				Doors.Add(FTransform(FRotator(0.f, D.bAlongX ? 0.f : 90.f, 0.f), D.bAlongX ? FVector(D.MidAlong(), Across, BaseZ) : FVector(Across, D.MidAlong(), BaseZ)));
			}
		}
		TestEqual(TEXT("the bastion has two doorways"), Doors.Num(), 2);
		TArray<AWallBlock*> Walls;
		for (int32 i = 0; i < Doors.Num(); ++i)
		{
			bool bOff = false;
			W.Lake->GetGrandCastleNav().NextPoint(Outside, Inside, &bOff);
			TestFalse(TEXT("one way still open"), bOff);
			Walls.Add(AWallBlock::Raise(W.World, W.At(Doors[i].GetLocation()), Doors[i].Rotator().Yaw, 0.f, WallRules::WidthCm, 10));
			W.Tick(60);
		}
		bool bOff = false;
		W.Lake->GetGrandCastleNav().NextPoint(Outside, Inside, &bOff);
		TestTrue(TEXT("walled off"), bOff);
		AAllyFighter* Victim = W.Victim(Inside);
		AEnemyCreature* E = W.Spear(Outside);
		bool bThere = false;
		for (int32 f = 0; f < 60 * 60 && !bThere; ++f)
		{
			W.Tick();
			bThere = FVector::Dist(W.FeetM(E), W.FeetM(Victim)) < 2.f;
		}
		TestTrue(FString::Printf(TEXT("breaks in (at %s)"), *W.FeetM(E).ToCompactString()), bThere);
	}
	return true;
}

#endif
