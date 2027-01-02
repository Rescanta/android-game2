#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BigCastleRules.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
#include "Game/Shop.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Player/FPSCharacter.h"
#include "World/BigCastleLayout.h"
#include "World/LakeWorld.h"

// SURVIVAL -> BIG CASTLE: its rules, the way through its halls and a game of it.
namespace BigCastleSurvivalTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FGame
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		ALakeGameMode* GM = nullptr;
		AFPSCharacter* Player = nullptr;
		float Dt = 1.f / 30.f;

		FGame()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BigCastleSurvivalWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
			FURL URL;
			URL.AddOption(TEXT("BigCastle"));
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Lake = World->SpawnActor<ALakeWorld>();
			GM = World->GetAuthGameMode<ALakeGameMode>();
			APlayerController* PC = World->SpawnActor<APlayerController>();
			if (GM && PC)
			{
				PC->SetAsLocalPlayerController(); // (or the body would not move at all)
				GM->SetRandomSeed(7);
				PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
				GM->StartNewGame(false);
				Player = Cast<AFPSCharacter>(PC->GetPawn());
			}
		}
		~FGame()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(int32 Frames = 1)
		{
			for (int32 i = 0; i < Frames; ++i)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, Dt);
			}
		}
		FVector FeetM(const APawn* P) const { return Lake->ToMetres(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight())); }
		void Put(APawn* P, const FVector& FeetOnFloorM) const
		{
			P->SetActorLocation(Lake->GetActorLocation() + FeetOnFloorM * 100.f + FVector(0, 0, P->GetSimpleCollisionHalfHeight() + 3.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
		TArray<AEnemyCreature*> Alive() const
		{
			TArray<AEnemyCreature*> Out;
			for (TActorIterator<AEnemyCreature> It(World); It; ++It)
			{
				if (!It->IsDead())
				{
					Out.Add(*It);
				}
			}
			return Out;
		}
	};

	/** Nothing of the player's own records is touched. */
	struct FKeepRecord
	{
		int32 Wave = 0, Kills = 0;
		bool bAutoFire = FGameSettings::Get().bAutoFire;
		FKeepRecord()
		{
			FGameSettings::Get().bAutoFire = false;
			if (ULakeSaveGame* S = ULakeSaveGame::LoadOrCreate())
			{
				Wave = S->BestBigCastleWave;
				Kills = S->BestBigCastleKills;
				S->BestBigCastleWave = S->BestBigCastleKills = 0;
				S->Write();
			}
		}
		~FKeepRecord()
		{
			FGameSettings::Get().bAutoFire = bAutoFire;
			if (ULakeSaveGame* S = ULakeSaveGame::LoadOrCreate())
			{
				S->BestBigCastleWave = Wave;
				S->BestBigCastleKills = Kills;
				S->Write();
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastleRulesTest, "AndroidGame2.BigCastle.Rules", BigCastleSurvivalTestsLocal::Flags)
bool FBigCastleRulesTest::RunTest(const FString& Parameters)
{
	using namespace BigCastleRules;
	TestTrue(TEXT("wave 1: 6 with spears"), Wave(1).Spears == 6 && Wave(1).Archers == 0);
	TestTrue(TEXT("wave 2: 4 with spears, 2 with bows"), Wave(2).Spears == 4 && Wave(2).Archers == 2);
	TestTrue(TEXT("they go on, stronger"), Wave(3).Total() == 6 && Wave(14).Total() == 6 && HealthScale(3) > HealthScale(2) && HealthScale(1) == 1.f && Damage(14.f, 2) >= 15.f);
	// One blink in every 3 seconds.
	int32 Blinks = 0;
	for (int32 i = 1; i <= 300; ++i)
	{
		Blinks += BlinkOn(i * 0.1f + 0.05f) && !BlinkOn(i * 0.1f - 0.05f) ? 1 : 0;
	}
	TestEqual(TEXT("10 blinks in 30 s"), Blinks, 10);
	TestTrue(TEXT("mostly dark"), BlinkOn(0.1f) && !BlinkOn(1.f) && !BlinkOn(2.9f) && BlinkOn(3.1f));
	FRecord R;
	TestEqual(TEXT("none yet"), RecordLine(R), FString(TEXT("RECORD: -")));
	TestFalse(TEXT("no kill, no record"), R.Offer(1, 0));
	TestTrue(TEXT("first"), R.Offer(3, 14));
	TestEqual(TEXT("wave and kills"), RecordLine(R), FString(TEXT("RECORD: wave 3, 14 kills")));
	TestTrue(TEXT("more kills"), R.Offer(2, 15) && R.Wave == 3 && R.Kills == 15);
	TestFalse(TEXT("nothing better"), R.Offer(3, 15));

	// The shop: no more damage for any weapon; reloading, firing, bullets and a longer wall as ever.
	for (const EWeapon W : Shop::BuyList())
	{
		FArsenal A = FArsenal::Empty();
		A.SetSlot(0, W);
		A.SelectSlot(0);
		A.bNoDamageUpgrades = true;
		int32 Money = 1000000;
		const float Before = A.Damage(), Blast = A.BlastDamage();
		const bool bWall = FWeaponSpec::Get(W).bBuildsWall;
		for (int32 u = 0; u < int32(EUpgrade::Count); ++u)
		{
			const bool bWant = Shop::HasUpgrade(W, EUpgrade(u)) && (EUpgrade(u) != EUpgrade::Damage || bWall);
			TestEqual(FString::Printf(TEXT("%s: %s"), FWeaponSpec::Get(W).Name, Shop::UpgradeName(W, EUpgrade(u))), Shop::HasUpgrade(A, W, EUpgrade(u)), bWant);
			TestEqual(TEXT("sold or not"), Shop::Upgrade(A, 0, EUpgrade(u), Money) == Shop::EResult::Ok, bWant);
		}
		TestTrue(TEXT("its damage stays"), bWall || (A.Damage() == Before && A.BlastDamage() == Blast));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastleNavTest, "AndroidGame2.BigCastle.FoesFindTheWay", BigCastleSurvivalTestsLocal::Flags)
bool FBigCastleNavTest::RunTest(const FString& Parameters)
{
	using namespace BigCastleSurvivalTestsLocal;
	FKeepRecord Keep;
	FGame G;
	if (!TestTrue(TEXT("the game runs"), G.Player && G.GM->IsBigCastle()))
	{
		return false;
	}
	G.GM->SetActorTickEnabled(false); // (nobody turns up somewhere else)
	FBigCastleNav& Nav = G.Lake->GetBigCastleNav();
	AddInfo(FString::Printf(TEXT("%d places to stand"), Nav.CountOpen()));
	const FVector Start = G.FeetM(G.Player);
	// Every room hangs together with where the player starts.
	TArray<FVector> Rooms;
	for (const BigCastleLayout::FRoom& R : BigCastleLayout::Rooms())
	{
		const FVector2D C = R.Center();
		FVector Free = FVector::ZeroVector;
		// (round the cloister's open sky well, not in the middle of it: one storey further down there)
		const FVector2D Look = BigCastleLayout::IsInCloisterSkyWell(C.X, C.Y) && R.FloorLevel > 3.f ? FVector2D(C.X, 22.5f) : C;
		const bool bFound = Nav.NearestFree(FVector(Look, R.FloorLevel), Free) && R.Contains(FVector2D(Free), -0.5f) && FMath::Abs(Free.Z - R.FloorLevel) < 1.f;
		TestTrue(FString::Printf(TEXT("%s: a place in it (%s)"), *R.Name, *Free.ToCompactString()), bFound);
		if (bFound)
		{
			TestTrue(FString::Printf(TEXT("%s: a way there"), *R.Name), Nav.WalkMetres(Start, Free) > 0.f || FVector::Dist(Start, Free) < 2.f);
			Rooms.Add(Free);
		}
	}
	// Real creatures walk to a player standing in the rooms, on both floors and from one floor to the other.
	G.Player->SetInvincible(1e6f);
	TArray<AEnemyCreature*> Foes = G.Alive();
	TestEqual(TEXT("6 of them"), Foes.Num(), 6);
	FRandomStream Rng(3);
	for (int32 Round = 0; Round < 14; ++Round)
	{
		const FVector Me = Rooms[(Round * 7 + 3) % Rooms.Num()];
		G.Put(G.Player, Me);
		TArray<FVector> From;
		TArray<float> Near;
		float Longest = 0.f;
		for (int32 i = 0; i < Foes.Num(); ++i)
		{
			FVector P = Rooms[Rng.RandHelper(Rooms.Num())];
			for (int32 Try = 0; Try < 40 && (Nav.WalkMetres(P, Me) > 110.f || FVector::Dist(P, Me) < 8.f || From.ContainsByPredicate([&](const FVector& O) { return FVector::Dist(O, P) < 2.f; })); ++Try)
			{
				P = Rooms[Rng.RandHelper(Rooms.Num())];
			}
			From.Add(P);
			Near.Add(1e9f);
			Longest = FMath::Max(Longest, Nav.WalkMetres(P, Me));
			G.Put(Foes[i], P);
			Foes[i]->OnTeleported();
		}
		for (float T = 0.f; T < Longest / 2.2f + 15.f; T += G.Dt)
		{
			G.Tick();
			int32 There = 0;
			for (int32 i = 0; i < Foes.Num(); ++i)
			{
				Near[i] = FMath::Min(Near[i], float(FVector::Dist(Foes[i]->GetActorLocation(), G.Player->GetActorLocation())) / 100.f);
				There += Near[i] < 5.f ? 1 : 0;
			}
			if (There == Foes.Num())
			{
				break;
			}
		}
		for (int32 i = 0; i < Foes.Num(); ++i)
		{
			TestTrue(FString::Printf(TEXT("round %d: from %s (%.0f m) to %s: nearest %.1f m, now at %s"), Round, *From[i].ToCompactString(), Nav.WalkMetres(From[i], Me), *Me.ToCompactString(),
				Near[i], *G.FeetM(Foes[i]).ToCompactString()), Near[i] < 5.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigCastlePlayTest, "AndroidGame2.BigCastle.WholePlay", BigCastleSurvivalTestsLocal::Flags)
bool FBigCastlePlayTest::RunTest(const FString& Parameters)
{
	using namespace BigCastleSurvivalTestsLocal;
	FKeepRecord Keep;
	FGame G;
	if (!TestTrue(TEXT("the game runs at once, without a shop"), G.Player && G.GM->GetMatchState() == ELakeMatchState::Playing && !G.GM->IsInStartShop()))
	{
		return false;
	}
	const FArsenal& A = G.Player->GetArsenal();
	TestEqual(TEXT("no money"), G.GM->GetEuros(), 0);
	TestTrue(TEXT("pistol in hand, knife, nothing else"), A.GetWeaponInSlot(0) == EWeapon::Pistol && A.GetWeaponInSlot(1) == EWeapon::Knife && A.GetWeaponInSlot(2) == NoWeapon && A.GetWeaponInSlot(3) == NoWeapon && A.GetSlot() == 0);
	TestTrue(TEXT("no damage upgrades"), A.bNoDamageUpgrades);
	int32 Kills = 0;
	float LastHealth = 0.f;
	for (int32 Wave = 1; Wave <= 4; ++Wave)
	{
		TArray<AEnemyCreature*> Foes = G.Alive();
		int32 Archers = 0;
		float SpearHealth = 0.f;
		for (const AEnemyCreature* E : Foes)
		{
			Archers += E->GetKind() == EEnemyKind::Archer ? 1 : 0;
			SpearHealth = E->GetKind() == EEnemyKind::Spear ? E->GetMaxHealth() : SpearHealth;
			TestTrue(TEXT("not right beside the player"), FVector::Dist(E->GetActorLocation(), G.Player->GetActorLocation()) > BigCastleRules::SpawnMinStraight * 90.f);
			TestTrue(TEXT("on a floor"), FMath::Abs(G.FeetM(E).Z - BigCastleLayout::FloorZAt(G.FeetM(E))) < 0.5f);
		}
		TestTrue(FString::Printf(TEXT("wave %d: %d, %d with bows"), Wave, Foes.Num(), Archers), Foes.Num() == 6 && Archers == (Wave % 2 == 1 ? 0 : 2));
		TestTrue(TEXT("stronger than the last ones"), SpearHealth > LastHealth);
		LastHealth = SpearHealth;
		const FVector Here = G.Player->GetActorLocation();
		const int32 Money = G.GM->GetEuros();
		for (AEnemyCreature* E : Foes)
		{
			UGameplayStatics::ApplyDamage(E, 1e6f, G.Player->GetController(), G.Player, nullptr);
			++Kills;
		}
		TestEqual(TEXT("all dead"), G.GM->GetAliveEnemies(), 0);
		TestTrue(TEXT("they paid"), G.GM->GetEuros() > Money);
		G.Tick(int32((BigCastleRules::WaveClearDelay + 0.5f) / G.Dt));
		TestTrue(TEXT("the wave is over: the shop's time"), G.GM->GetMatchState() == ELakeMatchState::DayEnd);
		TestTrue(TEXT("both records"), G.GM->GetBigCastleBest().Wave == Wave && G.GM->GetBigCastleBest().Kills == Kills && G.GM->IsNewHighscore());
		TestFalse(TEXT("no soldier for hire"), G.GM->HireAlly() == Shop::EResult::Ok);
		G.GM->NextDay();
		G.Tick(2);
		TestTrue(TEXT("the next one where the player stands"), G.GM->GetMatchState() == ELakeMatchState::Playing && FVector::Dist2D(Here, G.Player->GetActorLocation()) < 100.f);
	}
	if (const ULakeSaveGame* S = ULakeSaveGame::LoadOrCreate())
	{
		TestTrue(TEXT("kept"), S->BestBigCastleWave == 4 && S->BestBigCastleKills == Kills);
	}
	// One that is shut in somewhere doesn't hold the wave up for good: see SpawnBigCastleWave's tracks. And they do get at the player.
	float HurtAt = -1.f;
	for (float T = 0.f; T < 90.f && HurtAt < 0.f; T += G.Dt)
	{
		G.Tick();
		HurtAt = G.Player->GetHealth() < G.Player->GetMaxHealth() - 1.f ? T : -1.f;
	}
	TestTrue(FString::Printf(TEXT("the player is hurt (after %.0f s)"), HurtAt), HurtAt >= 0.f);
	return true;
}

#endif
