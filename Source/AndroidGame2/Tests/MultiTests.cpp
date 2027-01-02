#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ally/AllyFighter.h"
#include "Audio/MusicRules.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LabyrinthRules.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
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
#include "Net/InternetPlay.h"
#include "Net/InternetRules.h"
#include "Net/LocalUdp.h"
#include "Net/OpenGames.h"
#include "Net/WifiPlay.h"
#include "World/LakeTerrain.h"

namespace MultiTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The world a host's phone loads for that map. */
	struct FMultiWorld
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		explicit FMultiWorld(MultiRules::EMap Map) : FMultiWorld(MultiRules::HostOptions(Map)) {}
		/** bWithGame: with the game mode of these options (ALakeGameMode), as when the map is opened. */
		explicit FMultiWorld(const FString& Options, bool bWithGame = false)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("MultiWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			const FURL URL(nullptr, *(TEXT("/Game/Maps/Lake?") + Options), TRAVEL_Absolute);
			if (bWithGame)
			{
				World->SetGameInstance(NewObject<UGameInstance>(GEngine));
				World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
				World->SetGameMode(URL);
			}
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

	// ... but not on NOTHINGNESS.
	G.Reserve = 0;
	B.SetSlotState(ShotgunSlot, G);
	KeepUnlimitedFull(B, IsShotgunUnlimited(EMap::Ruins));
	TestEqual(TEXT("elsewhere the shotgun runs out"), B.StateOfSlot(ShotgunSlot).Reserve, 0);
	KeepUnlimitedFull(B, IsShotgunUnlimited(EMap::Nothingness));
	TestTrue(TEXT("endless on NOTHINGNESS"), B.StateOfSlot(ShotgunSlot).Reserve >= G.MagazineSize);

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
	TestEqual(TEXT("all survival maps + the plain square, Castle Defence and the labyrinth"), NumMaps, SurvivalMaps::Num + 2);
	for (int32 i = 0; i < SurvivalMaps::Num; ++i)
	{
		TestEqual(TEXT("same map on the same card"), FString(Get(EMap(i)).Name), FString(SurvivalMaps::Get(SurvivalMaps::EMap(i)).Name));
		TestEqual(TEXT("locked like for one player, but for the plain square"), IsOpen(EMap(i), false), EMap(i) == EMap::Nothingness);
		TestTrue(TEXT("open like for one player"), IsOpen(EMap(i), true));
	}
	TestTrue(TEXT("the plain square is never locked"), IsOpen(EMap::Nothingness, false));
	TestTrue(TEXT("nor Castle Defence and the labyrinth"), IsOpen(EMap::CastleDefence, false) && IsOpen(EMap::Labyrinth, false));
	TestEqual(TEXT("the joining phone learns which maze"), MazeFromOption(OptionOf(EMap::Labyrinth, 27)), 27);
	TestEqual(TEXT("and that it is one"), FromOption(OptionOf(EMap::Labyrinth, 27)), EMap::Labyrinth);
	TestEqual(TEXT("no number: the first"), MazeFromOption(TEXT("Labyrinth")), 1);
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
		TestEqual(TEXT("built as the castle"), W.Lake->IsCastle(), Map == EMap::CastleDefence);
		TestEqual(TEXT("built as the labyrinth"), W.Lake->IsLabyrinth(), Map == EMap::Labyrinth);
		// Survival waves with the same guns on the survival maps, the castle's and the labyrinth's own rules there; never a shop.
		ALakeGameMode* GM = W.World->SpawnActor<ALakeGameMode>();
		FString Error;
		GM->InitGame(TEXT("/Game/Maps/Lake"), TEXT("?") + HostOptions(Map), Error);
		TestTrue(TEXT("multiplayer game"), GM->IsMulti() && GM->IsSurvival() == !HasOwnRules(Map) && GM->IsCastle() == (Map == EMap::CastleDefence) && GM->IsLabyrinth() == (Map == EMap::Labyrinth) && !GM->IsSurvival2() && !GM->IsGrandCastle());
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
			TestEqual(TEXT("unlimited shotgun"), C->IsEndless(EWeapon::Shotgun), Map == EMap::Nothingness);
			TestEqual(TEXT("grenades"), C->GetGrenades(), GrenadesOf(Map));
			const FArsenal Due = ArsenalOf(Map);
			for (int32 g = 0; g < int32(EWeapon::Count); ++g)
			{
				TestEqual(FString::Printf(TEXT("%s on %s"), FWeaponSpec::Get(EWeapon(g)).Name, Get(Map).Name), C->GetArsenal().Has(EWeapon(g)), Due.Has(EWeapon(g)));
			}
			TestTrue(TEXT("knife everywhere"), Due.Has(EWeapon::Knife));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapRecordsTest, "AndroidGame2.Game.MapRecords", MultiTestsLocal::Flags)
bool FMapRecordsTest::RunTest(const FString& Parameters)
{
	using MultiRules::EMap;
	// Every map has its own record of two, and the best of all maps stays too.
	ULakeSaveGame* Saves = NewObject<ULakeSaveGame>();
	TestFalse(TEXT("nothing yet"), Saves->HasAnySaveOrRecord());
	TestTrue(TEXT("first on RUINS"), Saves->OfferMultiKills(EMap::Ruins, 50));
	TestTrue(TEXT("fewer, but the first on FOG"), Saves->OfferMultiKills(EMap::Fog, 20));
	TestFalse(TEXT("no better on RUINS"), Saves->OfferMultiKills(EMap::Ruins, 50));
	TestEqual(TEXT("RUINS"), Saves->MultiMapKills.FindRef(MultiRules::Get(EMap::Ruins).Option), 50);
	TestEqual(TEXT("FOG"), Saves->MultiMapKills.FindRef(MultiRules::Get(EMap::Fog).Option), 20);
	TestEqual(TEXT("any map"), Saves->BestMultiKills, 50);
	TestTrue(TEXT("somebody played"), Saves->HasAnySaveOrRecord());

	// The labyrinth: times of two apart from those alone; what two have beaten counts as beaten.
	TMap<int32, double> ForTwo;
	TestTrue(TEXT("first time of two"), LabyrinthRules::OfferTimeForTwo(ForTwo, 2, 90.0));
	TestFalse(TEXT("slower"), LabyrinthRules::OfferTimeForTwo(ForTwo, 2, 91.0));
	TestTrue(TEXT("faster"), LabyrinthRules::OfferTimeForTwo(ForTwo, 2, 80.0));
	TestFalse(TEXT("no such labyrinth"), LabyrinthRules::OfferTimeForTwo(ForTwo, LabyrinthRules::TotalLevels + 1, 80.0));
	TestEqual(TEXT("kept by maze"), ForTwo.FindRef(LabyrinthRules::MazeOf(2)), 80.0);
	TestEqual(TEXT("one alone and one by two"), LabyrinthRules::NumBeaten(LabyrinthRules::BeatenBy1Or2({ 100.0 }, ForTwo)), 2);
	TestEqual(TEXT("both ways is one"), LabyrinthRules::NumBeaten(LabyrinthRules::BeatenBy1Or2({ 0.0, 100.0 }, ForTwo)), 1);

	// The survival screen's cards use the same indices as the multiplayer's.
	for (int32 i = 0; i < SurvivalMaps::Num; ++i)
	{
		TestEqual(TEXT("same map"), FString(SurvivalMaps::Get(SurvivalMaps::EMap(i)).Name), FString(MultiRules::Get(EMap(i)).Name));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNothingnessAloneTest, "AndroidGame2.Game.NothingnessAlone", MultiTestsLocal::Flags)
bool FNothingnessAloneTest::RunTest(const FString& Parameters)
{
	// NOTHINGNESS for one player: FOG's waves on the plain square with fog only at its edges, no shop, the weapons of two.
	MultiTestsLocal::FMultiWorld W(FString(TEXT("NewGame?Survival?Nothingness")), true);
	ALakeGameMode* GM = W.World->GetAuthGameMode<ALakeGameMode>();
	TestTrue(TEXT("the plain square"), W.Lake->IsMultiArena() && W.Lake->IsPlainArena() && !W.Lake->IsMultiplayer());
	if (!TestNotNull(TEXT("game"), GM))
	{
		return false;
	}
	TestTrue(TEXT("survival for one"), GM->IsSurvival() && GM->IsNothingness() && !GM->IsMulti());
	TestEqual(TEXT("its music"), GM->GetMusicState().Mode, EMusicMode::Nothingness);
	APlayerController* PC = W.World->SpawnActor<APlayerController>();
	AFPSCharacter* Player = W.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), W.Lake->GetPlayerSpawnTransform());
	PC->Possess(Player);
	GM->StartNewGame(true);
	TestFalse(TEXT("no shop first"), GM->IsInStartShop());
	TestEqual(TEXT("no money"), GM->GetEuros(), 0);
	if (AFPSCharacter* Started = Cast<AFPSCharacter>(PC->GetPawn()))
	{
		const FArsenal Due = MultiRules::ArsenalOf(MultiRules::EMap::Nothingness);
		for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
		{
			TestEqual(TEXT("the weapons of two"), Started->GetArsenal().GetWeaponInSlot(i), Due.GetWeaponInSlot(i));
		}
		TestTrue(TEXT("endless pistol and shotgun, a grenade button"), Started->IsEndless(EWeapon::Pistol) && Started->IsEndless(EWeapon::Shotgun) && !Started->IsEndless(EWeapon::WallGun) && Started->HasGrenadeButton());
		TestEqual(TEXT("grenades"), Started->GetGrenades(), MultiRules::Grenades);
	}
	TestFalse(TEXT("nothing to cap"), GM->IsDamageCapped());
	TestTrue(TEXT("a wave comes"), GM->GetAliveEnemies() > 0);
	TestTrue(TEXT("can be saved"), GM->CanSave());
	// Where FOG has its shop: straight on.
	for (int32 Wave = 1; Wave <= 7; ++Wave)
	{
		TestEqual(TEXT("wave"), GM->GetDayClock().Day, Wave);
		TestTrue(TEXT("still playing"), GM->GetMatchState() == ELakeMatchState::Playing);
		for (TActorIterator<AEnemyCreature> It(W.World); It; ++It)
		{
			It->Destroy();
		}
		GM->Tick(0.1f);
		GM->Tick(SurvivalRules::NextWaveDelay + 0.1f);
	}

	FLakeSaveEntry Plain, Fog;
	Plain.bSurvival = Plain.bNothingness = Fog.bSurvival = true;
	Plain.Day = Fog.Day = 7;
	TestEqual(TEXT("its save"), Plain.DayLabel(), FString(TEXT("Nothingness wave 7")));
	TestEqual(TEXT("the fog's"), Fog.DayLabel(), FString(TEXT("Wave 7")));

	MultiTestsLocal::FMultiWorld Two(FString(TEXT("NewGame?Survival")), true);
	const ALakeGameMode* FogGame = Two.World->GetAuthGameMode<ALakeGameMode>();
	TestTrue(TEXT("FOG stays FOG"), FogGame && !FogGame->IsNothingness() && FogGame->IsDamageCapped() && !Two.Lake->IsPlainArena());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMultiCreatureLookTest, "AndroidGame2.Game.MultiCreatureLook", MultiTestsLocal::Flags)
bool FMultiCreatureLookTest::RunTest(const FString& Parameters)
{
	// The joining phone builds the same body as the host's from the few numbers it is told.
	MultiTestsLocal::FMultiWorld W(MultiRules::EMap::CastleDefence);
	const TPair<const TCHAR*, TFunction<void(AEnemyCreature&)>> Who[] = {
		{ TEXT("spear creature"), [](AEnemyCreature& E) { E.SetKind(EEnemyKind::Spear); } },
		{ TEXT("small flyer"), [](AEnemyCreature& E) { E.SetKind(EEnemyKind::Flyer); E.MakeCastleFlyer(false, 9, 10.f); } },
		{ TEXT("big-winged flyer"), [](AEnemyCreature& E) { E.SetKind(EEnemyKind::Flyer); E.MakeCastleFlyer(true, 9, 10.f); } },
		{ TEXT("fire breather"), [](AEnemyCreature& E) { E.MakeFireFlyer(42); } },
		{ TEXT("gate giant"), [](AEnemyCreature& E) { E.MakeCastleGiant(); } },
		{ TEXT("boss brute"), [](AEnemyCreature& E) { E.MakeCastleBossBrute(); } },
	};
	float X = -15.f;
	for (const auto& One : Who)
	{
		const FTransform T(FRotator::ZeroRotator, W.At(FVector(X, -12.f, 4.f))), T2(FRotator::ZeroRotator, W.At(FVector(X, 12.f, 4.f)));
		X += 7.f;
		AEnemyCreature* Host = W.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		One.Value(*Host);
		Host->FinishSpawning(T);
		AEnemyCreature* Copy = W.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T2, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Host->FillNetLook();
		Copy->ShowFromNet(Host->GetNetLook());
		Copy->FinishSpawning(T2);
		const FString Name = FString(One.Key) + TEXT(": ");
		TestEqual(Name + TEXT("kind"), Copy->GetKind(), Host->GetKind());
		TestEqual(Name + TEXT("height"), Copy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Host->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), 0.5f);
		TArray<USkeletalMeshComponent*> A, B;
		Host->GetComponents(A);
		Copy->GetComponents(B);
		if (TestTrue(Name + TEXT("the same number of models"), A.Num() == B.Num() && A.Num() > 0))
		{
			TestTrue(Name + TEXT("the same model"), A[0]->GetSkeletalMeshAsset() == B[0]->GetSkeletalMeshAsset());
			TestEqual(Name + TEXT("as big"), float(B[0]->GetComponentScale().Z), float(A[0]->GetComponentScale().Z), 0.01f);
		}
		Host->Destroy();
		Copy->Destroy();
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

	// Wherever somebody stands, there is a way to them, for the wide ones too (nooks the grid has no way into: those were safe places).
	int32 Cut = 0, CutWide = 0, Asked = 0;
	FVector Example = FVector::ZeroVector;
	for (int32 Storey = 0; Storey < NumStoreys; ++Storey)
	{
		for (float X = -63.5f; X < 64.f; X += 1.f)
		{
			for (float Y = -63.5f; Y < 64.f; Y += 1.f)
			{
				if (!IsWalkableXY(X, Y, Storey))
				{
					continue;
				}
				const FVector P(X, Y, FloorZ(Storey));
				++Asked;
				if (Nav.WalkMetres(P, Start) < 0.f)
				{
					++Cut;
					Example = P;
				}
				CutWide += Nav.Next(P, Start, true).Way < 0.f;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d places, no way from %d of them, %d for a giant (such as %s)"), Asked, Cut, CutWide, *Example.ToCompactString()));
	TestEqual(TEXT("places nobody finds the way to"), Cut, 0);
	TestEqual(TEXT("places no giant finds the way to"), CutWide, 0);

	// The other storeys, by the stairs: every hall of them, for the wide ones (giants) too. Never through a ceiling.
	TArray<FVector> Upstairs;
	for (const FRoomSpec& R : Rooms())
	{
		FVector P;
		if (!TestTrue(FString::Printf(TEXT("room for a giant in %s"), R.Name), Nav.NearestFree(R.Center(), R.Floor, true, P)))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s: on its own floor (%s)"), R.Name, *P.ToCompactString()), FMath::Abs(P.Z - R.BaseFloorZ()) < 0.6f && R.Contains(P.X, P.Y));
		const float Metres = Nav.WalkMetres(Start, P);
		TestTrue(FString::Printf(TEXT("way up to %s: %.0f m"), R.Name, Metres), Metres >= (P.Z - BaseZ) * 2.f && Metres < 480.f);
		const float Wide = Nav.Next(Start, P, true).Way;
		TestTrue(FString::Printf(TEXT("a giant's way to %s: %.0f m"), R.Name, Wide), Wide >= 0.f && Wide < Metres + 40.f);
		if (R.Floor > 0 && R.GX == 2)
		{
			Upstairs.Add(P);
		}
	}
	{
		// How long the ways take to work out (the player runs: a new one for almost every metre).
		const double T0 = FPlatformTime::Seconds();
		FRandomStream Where(3);
		for (int32 i = 0; i < 100; ++i)
		{
			FVector P;
			if (Nav.RandomSpot(Spots[14], 0, 5.f, 60.f, false, Where, P))
			{
				Nav.Next(P + FVector(20.f, 0.f, 0.f), P);
			}
		}
		AddInfo(FString::Printf(TEXT("a way: %.2f ms"), (FPlatformTime::Seconds() - T0) * 10.0));
	}

	// The open roof: from the start up to its middle, its corners (over their steps) and all its sides, for the wide ones too; down again.
	TArray<FVector> Roof;
	for (const FVector2D& At : { FVector2D(12.f, -20.f), FVector2D(-4.5f, 0.f), FVector2D(-60.f, -60.f), FVector2D(-60.f, 60.f), FVector2D(60.f, -60.f), FVector2D(60.f, 60.f), FVector2D(-57.f, 0.f), FVector2D(57.f, 0.f), FVector2D(0.f, 57.f) })
	{
		FVector P;
		if (TestTrue(TEXT("free on the roof"), Nav.NearestFree(At, RoofFloorIndex, true, P, 4.f)))
		{
			TestTrue(TEXT("on the roof"), P.Z >= RoofZ - 0.01f && P.Z < RoofZ + 1.1f);
			const float Metres = Nav.WalkMetres(Start, P), Wide = Nav.Next(Start, P, true).Way, Down = Nav.WalkMetres(P, Start);
			TestTrue(FString::Printf(TEXT("way up to %s: %.0f m, a giant's %.0f m, down %.0f m"), *P.ToCompactString(), Metres, Wide, Down), Metres > 66.f && Metres < 480.f && Wide >= 0.f && Down >= 0.f);
			Roof.Add(P);
		}
	}
	TestFalse(TEXT("not over the stairs' openings"), Nav.IsFreeAt(FVector(-57.f, -13.f, RoofZ)));

	// Waves: never near a player, never inside a wall or a pillar.
	FRandomStream Rng(5);
	for (const FVector& P : Nav.SpawnPoints({ Roof[0] }, 12, Rng))
	{
		TestEqual(TEXT("somebody on the roof: they come up from the floor below"), FloorIndexAtZ(P.Z), NumFloors - 1);
	}
	const TArray<TArray<FVector>> Cases = { { Start }, { Start, FVector(Room(35).Center() + FVector2D(4.f, 4.f), BaseZ) }, { Spots[14], Spots[21] } };
	for (const TArray<FVector>& Players : Cases)
	{
		for (const int32 Count : { 6, 18 })
		{
			const TArray<FVector> Wave = Nav.SpawnPoints(Players, Count, Rng);
			TestEqual(TEXT("everybody placed"), Wave.Num(), Count);
			for (const FVector& P : Wave)
			{
				TestTrue(TEXT("free floor"), Nav.IsFreeAt(P) && FloorIndexAtZ(P.Z) == 0);
				for (const FVector& Player : Players)
				{
					TestTrue(TEXT("20 m from every player"), FVector2D::Distance(FVector2D(P), FVector2D(Player)) >= 20.f);
				}
			}
		}
	}

	// Real spear creatures get to somebody standing anywhere: far halls, the top of the stairs.
	struct FWalk { FVector From, To; };
	const FWalk Walks[] = { { Spots[35], Start }, { Spots[0], Spots[21] }, { Spots[30], Spots[8] }, { Spots[14], Spots[36] }, { Spots[20], Spots[39] }, { Spots[37], Spots[5] },
		{ Spots[14], Upstairs[0] }, { Upstairs[5], Upstairs[6] }, { Upstairs[13], Upstairs[16] }, { Upstairs.Last(), Upstairs[3] }, { Upstairs.Last(), Start }, { Upstairs.Last(), Roof[0] }, { Roof[2], Roof[5] }, { Roof[6], Upstairs.Last() } };
	for (const FWalk& Walk : Walks)
	{
		AAllyFighter* Victim = W.Victim(Walk.To);
		AEnemyCreature* E = W.Spear(Walk.From);
		const float Way = Nav.WalkMetres(Walk.From, Walk.To);
		float Reached = -1.f;
		for (int32 f = 0; f < 60 * 150 && Reached < 0.f; ++f)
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
		if (Reached < 0.f)
		{
			const FGrandCastleNav::FStep Step = Nav.Next(W.FeetM(E), Walk.To);
			AddInfo(FString::Printf(TEXT("stuck at %s, next %s, way %.1f, velocity %s"), *W.FeetM(E).ToString(), *Step.Point.ToString(), Step.Way, *E->GetVelocity().ToString()));
		}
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

/** Multiplayer over the internet: the code, the host's options and the tunnel's end on this phone (Epic's part needs the internet). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInternetPlayTest, "AndroidGame2.Game.InternetPlay", MultiTestsLocal::Flags)
bool FInternetPlayTest::RunTest(const FString&)
{
	FRandomStream Rng(7);
	TSet<FString> Codes;
	for (int32 i = 0; i < 200; ++i)
	{
		const FString Code = InternetRules::MakeCode(Rng);
		Codes.Add(Code);
		TestEqual(TEXT("a new code is valid as it is"), InternetRules::Normalise(Code), Code);
		TestEqual(TEXT("and as it is shown"), InternetRules::Normalise(InternetRules::Shown(Code)), Code);
	}
	TestTrue(TEXT("codes differ"), Codes.Num() > 195);
	TestEqual(TEXT("shown in two halves"), InternetRules::Shown(TEXT("042917")), FString(TEXT("042 917")));
	TestTrue(TEXT("too short"), InternetRules::Normalise(TEXT("12345")).IsEmpty());
	TestTrue(TEXT("too long"), InternetRules::Normalise(TEXT("1234567")).IsEmpty());
	TestTrue(TEXT("letters"), InternetRules::Normalise(TEXT("12a456")).IsEmpty());
	const int32 RoomLen = InternetRules::RoomId(TEXT("042917")).Len();
	TestTrue(TEXT("a room name Epic allows (4-60 characters)"), RoomLen >= 4 && RoomLen <= 60);

	const FString Wifi = MultiRules::HostOptions(MultiRules::EMap::Ruins), Internet = MultiRules::HostOptions(MultiRules::EMap::Ruins, true);
	TestFalse(TEXT("Wi-Fi: no room at Epic"), Wifi.Contains(TEXT("Internet")));
	TestTrue(TEXT("internet: a room"), Internet.Contains(TEXT("?Internet?")));
	TestTrue(TEXT("the same map"), Internet.EndsWith(TEXT("MultiMap=Ruins")) && Wifi.EndsWith(TEXT("MultiMap=Ruins")));

	// Packets go there and back between two local sockets, whole and with the right sender.
	FLocalUdp A, B;
	if (!TestTrue(TEXT("sockets"), A.Open() && B.Open() && A.GetPort() != B.GetPort()))
	{
		return false;
	}
	uint8 Out[InternetRules::MaxPacket], In[InternetRules::MaxPacket];
	for (int32 i = 0; i < InternetRules::MaxPacket; ++i)
	{
		Out[i] = uint8(i * 7);
	}
	TestTrue(TEXT("sent"), A.Send(B.GetPort(), Out, sizeof(Out)));
	int32 From = 0, Size = 0;
	for (int32 i = 0; i < 100 && Size == 0; ++i)
	{
		Size = B.Receive(In, sizeof(In), From);
		if (Size == 0)
		{
			FPlatformProcess::Sleep(0.005f);
		}
	}
	TestEqual(TEXT("the biggest packet arrives whole"), Size, int32(sizeof(Out)));
	TestTrue(TEXT("unchanged"), FMemory::Memcmp(In, Out, sizeof(Out)) == 0);
	TestEqual(TEXT("from A"), From, A.GetPort());
	TestEqual(TEXT("nothing more"), B.Receive(In, sizeof(In), From), 0);

	// Nothing starts by itself, and a wrong code never gets as far as Epic.
	FInternetPlay& Play = FInternetPlay::Get();
	TestTrue(TEXT("off"), Play.GetState() == FInternetPlay::EState::Off);
	AddExpectedError(TEXT("The code has"), EAutomationExpectedErrorFlags::Contains, 0);
	Play.Join(TEXT("12"));
	TestTrue(TEXT("refused"), Play.GetState() == FInternetPlay::EState::Failed && !Play.GetError().IsEmpty());
	Play.Stop();
	TestTrue(TEXT("off again"), Play.GetState() == FInternetPlay::EState::Off);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenGamesTest, "AndroidGame2.Game.OpenGames", MultiTestsLocal::Flags)
bool FOpenGamesTest::RunTest(const FString&)
{
	// What a game says about itself comes out the same on the other phone; odd texts from strangers are refused.
	for (int32 i = 0; i < MultiRules::NumMaps; ++i)
	{
		FOpenGame A, B;
		A.Map = MultiRules::EMap(i);
		A.Wave = i * 7;
		A.Version = FOpenGame::OwnVersion();
		TestTrue(TEXT("read"), FOpenGame::FromText(A.ToText(), B) && A == B && B.IsSameVersion());
	}
	FOpenGame G;
	for (const TCHAR* Bad : { TEXT(""), TEXT("Ruins"), TEXT("Moon|1|abc"), TEXT("Ruins|-1|abc"), TEXT("Ruins|x|abc"), TEXT("Ruins|123456|abc"), TEXT("Ruins|1|abc|d"), TEXT("Ruins|1|aaaaaaaaaaaaaaaaaaaaaaaaaaa") })
	{
		TestFalse(FString::Printf(TEXT("refused: %s"), Bad), FOpenGame::FromText(Bad, G));
	}

	// Who gets an answer on the Wi-Fi.
	WifiRules::FHost Host;
	Host.Code = TEXT("123456");
	Host.GamePort = 7777;
	Host.Game.Map = MultiRules::EMap::Ruins;
	Host.Game.Wave = 4;
	TestTrue(TEXT("private: not in the list"), WifiRules::Answer(WifiRules::Ask(), Host).IsEmpty());
	TestTrue(TEXT("wrong code"), WifiRules::Answer(WifiRules::Ask(TEXT("123457")), Host).IsEmpty());
	TestTrue(TEXT("something else"), WifiRules::Answer(TEXT("hello"), Host).IsEmpty());
	WifiRules::FAnswer Answer;
	TestTrue(TEXT("the right code"), WifiRules::ReadAnswer(WifiRules::Answer(WifiRules::Ask(TEXT("123456")), Host), Answer) && Answer.GamePort == 7777 && Answer.bFree && Answer.Game.Wave == 4 && Answer.Game.Map == MultiRules::EMap::Ruins);
	Host.bPublic = true;
	TestTrue(TEXT("open to anyone: in the list"), WifiRules::ReadAnswer(WifiRules::Answer(WifiRules::Ask(), Host), Answer));
	Host.bFree = false;
	TestTrue(TEXT("full: not in the list"), WifiRules::Answer(WifiRules::Ask(), Host).IsEmpty());
	TestTrue(TEXT("full, with the code: says so"), WifiRules::ReadAnswer(WifiRules::Answer(WifiRules::Ask(Host.Code), Host), Answer) && !Answer.bFree);
	TestFalse(TEXT("an answer that is none"), WifiRules::ReadAnswer(TEXT("GUNS1!x|1|Ruins|1|a"), Answer));
	TestEqual(TEXT("a home network"), WifiRules::Neighbours(0xC0A80117).Num(), 254);
	TestEqual(TEXT("never out into the internet"), WifiRules::Neighbours(0x08080808).Num(), 0);

	using namespace MultiRules;
	TestTrue(TEXT("options"), HostOptions(EMap::Ruins, true, true).Contains(TEXT("?Public?")) && HostOptions(EMap::Ruins).Contains(TEXT("?Private?")) && !HostOptions(EMap::Ruins).Contains(TEXT("Public")));

	FWifiPlay& Play = FWifiPlay::Get();
	AddExpectedError(TEXT("The code has"), EAutomationExpectedErrorFlags::Contains, 0);
	Play.Join(TEXT("12"));
	TestTrue(TEXT("refused"), Play.GetState() == FWifiPlay::EState::Failed && !Play.GetStatus().IsEmpty());
	Play.Browse();
	TestTrue(TEXT("looking"), Play.GetState() == FWifiPlay::EState::Browsing);
	Play.Stop();
	TestTrue(TEXT("off"), Play.GetState() == FWifiPlay::EState::Off);
	return true;
}

#endif
