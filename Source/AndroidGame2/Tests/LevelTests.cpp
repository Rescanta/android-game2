#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ally/AllyGunner.h"
#include "Ally/GunnerRules.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SnakeEnemy.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Ally/AllyFighter.h"
#include "Game/SpawnRules.h"
#include "World/LakeWorld.h"
#include "Game/LakeSave.h"
#include "Ally/FighterRules.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/EnemyPointer.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/LevelPlan.h"
#include "Player/FPSCharacter.h"
#include "Game/Survival2Rules.h"
#include "Game/SurvivalRules.h"
#include "Game/NightSpiderRules.h"
#include "Game/Shop.h"
#include "Player/AllyRules.h"
#include "UI/FPSHUD.h"
#include "Player/TouchControls.h"
#include "Player/Weapons.h"
#include "Enemy/EnemyCreature.h"

namespace LevelTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelOneTest, "AndroidGame2.Level.One", LevelTestsLocal::Flags)
bool FLevelOneTest::RunTest(const FString& Parameters)
{
	const FLevelPlan P = LevelPlans::Make(1);
	TestTrue(TEXT("level 1 is the user's own"), P.bCustom);
	TestEqual(TEXT("4 + 6 + 10 + 10 enemies"), P.Total(), 30);
	TestEqual(TEXT("all spear creatures"), P.CountOf(EEnemyKind::Spear), 30);
	TestEqual(TEXT("briefing text"), P.ObjectiveText(), FString(TEXT("Kill 30 enemies with spears")));
	TestEqual(TEXT("the opening wave + 3 more"), P.Waves.Num(), 4);
	for (const FWave& W : P.Waves)
	{
		const bool bFirst = &W == &P.Waves[0];
		TestEqual(TEXT("4, then 6, then 10 per wave"), W.Enemies(), bFirst ? 4 : &W == &P.Waves[1] ? 6 : 10);
		TestEqual(TEXT("only the first is there from the start"), W.bOpening, bFirst);
		TestFalse(TEXT("no big waves on level 1"), W.bBig);
	}
	TestFalse(TEXT("no fighter on level 1"), P.bFighter);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelComputedTest, "AndroidGame2.Level.Computed", LevelTestsLocal::Flags)
bool FLevelComputedTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("level 2 = old day 2"), LevelPlans::OldDay(2), 2);
	TestEqual(TEXT("new level 3 = old day 3 (harder)"), LevelPlans::OldDay(3), 3);
	TestEqual(TEXT("old day 3 is now level 4"), LevelPlans::OldDay(4), 3);
	TestEqual(TEXT("level 5 = level 4 again"), LevelPlans::OldDay(5), 3);
	TestEqual(TEXT("level 6 = level 7 (old day 4)"), LevelPlans::OldDay(6), 4);
	TestEqual(TEXT("old day 4 is now level 7"), LevelPlans::OldDay(7), 4);
	TestEqual(TEXT("old day 5 is now level 8"), LevelPlans::OldDay(8), 5);
	TestEqual(TEXT("old day 6 is now level 9"), LevelPlans::OldDay(9), 6);
	TestEqual(TEXT("level 6 has level 7's enemies, but no big waves"), LevelPlans::Make(6).Total() - LevelPlans::Make(6).NightExtras(), LevelPlans::Make(7).Total() - 2 * LevelPlans::BigWave().Enemies());
	TestEqual(TEXT("no snakes in the 7-minute count (they come on their own)"), LevelPlans::SevenMinuteCount(EEnemyKind::Snake, 1), 0);
	TestTrue(TEXT("day 1 had spear creatures"), LevelPlans::SevenMinuteCount(EEnemyKind::Spear, 1) > 10);

	for (int32 Level = 2; Level <= 8; ++Level)
	{
		const FLevelPlan P = LevelPlans::Make(Level);
		TestTrue(FString::Printf(TEXT("level %d has enemies"), Level), P.Total() > 0);
		TestFalse(FString::Printf(TEXT("level %d computed"), Level), P.bCustom);
		int32 Sum = 0;
		for (int32 i = 0; i < P.Waves.Num(); ++i)
		{
			const FWave& W = P.Waves[i];
			Sum += W.Enemies();
			// Every 3rd wave is big (after two normal ones); big waves have flyers, brutes, runners and trees.
			TestEqual(FString::Printf(TEXT("level %d wave %d big every 3rd"), Level, i + 1), W.bBig, Level > 6 && (i + 1) % LevelPlans::BigWaveEvery == 0);
			for (const FSpawnUnit& U : W.Units)
			{
				if (U.Kind == EEnemyKind::Flyer)
				{
					TestEqual(TEXT("flyers always in threes"), U.Count, 3);
					TestTrue(TEXT("each flyer group carries a spear creature or a snake"), U.Passenger == EEnemyKind::Spear || U.Passenger == EEnemyKind::Snake);
				}
			}
		}
		TestEqual(FString::Printf(TEXT("level %d waves add up"), Level), Sum + P.HutArchers + P.NightExtras(), P.Total());
		TestEqual(TEXT("20 spiders at night only (day 6)"), P.NightSpiders, Level == 6 ? 20 : 0);
		TestEqual(TEXT("objective names the spiders"), P.ObjectiveText().Contains(TEXT("20 spiders")), Level == 6);
		TestEqual(TEXT("then 20 walking trees"), P.NightWalkingTrees, Level == 6 ? 20 : 0);
		TestEqual(TEXT("then 20 twisted trees"), P.NightTwistedTrees, Level == 6 ? 20 : 0);
		TestEqual(TEXT("objective tells their order"), P.ObjectiveText().Contains(TEXT("20 spiders, then 20 walking trees, then 20 twisted trees")), Level == 6);
		TestEqual(TEXT("archers in the hut"), P.HutArchers, Level == 2 ? 0 : 18);
		TestEqual(TEXT("objective names the hut"), P.ObjectiveText().Contains(TEXT("archers in the hut")), Level != 2);
		TestTrue(TEXT("objective names something"), P.ObjectiveText().StartsWith(TEXT("Kill ")));
	}
	for (int32 Level = 1; Level < LevelPlans::MaxLakeDays; ++Level)
	{
		const FLevelPlan P = LevelPlans::Make(Level);
		TestEqual(FString::Printf(TEXT("day %d: waves (6 at most)"), Level), P.Waves.Num(), Level <= 6 ? 4 : LevelPlans::MaxWaves);
		if (Level >= 2 && Level <= 6)
		{
			TestEqual(FString::Printf(TEXT("day %d: no big waves"), Level), P.NumBigWaves(), 0);
		}
		if (Level >= 3 && Level <= 5)
		{
			for (const FWave& W : P.Waves)
			{
				int32 Spears = 0;
				for (const FSpawnUnit& U : W.Units)
				{
					Spears += U.Kind == EEnemyKind::Spear ? U.Count : U.HasPassenger() && U.Passenger == EEnemyKind::Spear ? 1 : 0;
				}
				TestTrue(FString::Printf(TEXT("day %d: %d spear creatures in a wave, 10 at most"), Level, Spears), Spears <= 10 && Spears > 0);
			}
		}
		const int32 GiantsInWave1 = P.Waves[0].Units.FilterByPredicate([](const FSpawnUnit& U) { return U.Kind == EEnemyKind::Giant; }).Num();
		if (Level == 6 || Level == 7 || Level >= 9)
		{
			TestTrue(FString::Printf(TEXT("day %d: its one giant comes in wave 1"), Level), GiantsInWave1 == 1 && P.CountOf(EEnemyKind::Giant) == 1);
		}
		else if (Level == 8)
		{
			TestEqual(TEXT("day 8: 9 giants, 3 in wave 1"), GiantsInWave1 * 10 + P.CountOf(EEnemyKind::Giant), 39);
		}
		else if (Level == 2)
		{
			TestTrue(TEXT("day 2: one giant, the last enemy of the last wave"), P.CountOf(EEnemyKind::Giant) == 1 && P.Waves.Last().Units.Last().Kind == EEnemyKind::Giant);
			TestEqual(TEXT("day 2: no walking trees"), P.CountOf(EEnemyKind::Tree), 0);
			for (const FWave& W : P.Waves)
			{
				TestFalse(TEXT("day 2: no brutes or runners"), W.Units.ContainsByPredicate([](const FSpawnUnit& U) { return U.Variant != EEnemyVariant::Normal; }));
			}
		}
		FString Sizes;
		for (const FWave& W : P.Waves)
		{
			Sizes += FString::Printf(TEXT(" %d"), W.Enemies());
		}
		AddInfo(FString::Printf(TEXT("Day %d waves:%s, total %d: %s"), Level, *Sizes, P.Total(), *P.ObjectiveText()));
	}
	const FWave Big = LevelPlans::BigWave();
	TestTrue(TEXT("big wave is bigger"), Big.bBig && Big.Enemies() > LevelPlans::WaveSize);
	int32 Flyers = 0, Brutes = 0, Runners = 0, Trees = 0;
	for (const FSpawnUnit& U : Big.Units)
	{
		Flyers += U.Kind == EEnemyKind::Flyer ? U.Count : 0;
		Brutes += U.Variant == EEnemyVariant::Brute ? U.Count : 0;
		Runners += U.Variant == EEnemyVariant::Runner ? U.Count : 0;
		Trees += U.Kind == EEnemyKind::Tree ? U.Count : 0;
	}
	TestTrue(TEXT("big wave: many flyers, brutes, runners, walking trees"), Flyers >= 9 && Brutes > 0 && Runners > 0 && Trees > 0);

	// Level 4 (the old day 3): the fighter, waves twice as big, one more giant.
	const FLevelPlan L4 = LevelPlans::Make(4);
	TestTrue(TEXT("fighter on level 4"), L4.bFighter);
	TestTrue(TEXT("a giant on level 4"), L4.CountOf(EEnemyKind::Giant) >= 1);
	TestEqual(TEXT("level 4 waves of 20"), LevelPlans::WaveSizeFor(4), 20);
	TestEqual(TEXT("other levels waves of 10"), LevelPlans::WaveSizeFor(6), 10);
	// Level 5: level 4 again with no allies.
	const FLevelPlan L5 = LevelPlans::Make(5);
	TestTrue(TEXT("level 5 = level 4's enemies"), L5.Total() == LevelPlans::Make(4).Total() && LevelPlans::WaveSizeFor(5) == 20);
	TestFalse(TEXT("no fighter on level 5"), L5.bFighter);
	for (int32 Level = 1; Level <= 13; ++Level)
	{
		TestEqual(FString::Printf(TEXT("gunner on level %d only if a multiple of 3"), Level), LevelPlans::GunnerHelps(Level), Level % 3 == 0);
	}
	// Level 3: the same harder old day 3, without the fighter.
	const FLevelPlan L3 = LevelPlans::Make(3);
	TestFalse(TEXT("no fighter on level 3"), L3.bFighter);
	TestEqual(TEXT("level 3 waves of 20"), LevelPlans::WaveSizeFor(3), 20);
	TestEqual(TEXT("level 3 has the same enemies as level 4"), L3.Total(), L4.Total());
	TestTrue(TEXT("a giant and flyers on level 3"), L3.CountOf(EEnemyKind::Giant) >= 1 && L3.CountOf(EEnemyKind::Flyer) >= 3);
	TestEqual(TEXT("FighterRules on level 4 only"), int32(FighterRules::PresentOnDay(4)) + int32(FighterRules::PresentOnDay(3)) + int32(FighterRules::PresentOnDay(5)), 1);
	TestEqual(TEXT("fighter has 58 shells"), FighterRules::Shells, 58);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaveRunTest, "AndroidGame2.Level.WaveRun", LevelTestsLocal::Flags)
bool FWaveRunTest::RunTest(const FString& Parameters)
{
	FWaveRun R;
	R.Start(LevelPlans::Make(1));
	TestFalse(TEXT("not complete before it starts"), R.IsComplete(0, true));
	TestTrue(TEXT("first wave comes at once"), R.Advance(0, true) && R.Wave == 0);
	TestFalse(TEXT("no second wave while the first is still being placed"), R.Advance(0, false));
	TestFalse(TEXT("no second wave while some of the first live"), R.Advance(3, true));
	TestTrue(TEXT("minimap shows the opening wave"), R.RevealsEnemies(4, true));
	R.Tick(500.f);
	TestFalse(TEXT("the opening wave: not even one may be left, however long it takes"), R.Advance(1, true));
	for (int32 i = 0; i < 4; ++i)
	{
		R.OnKilled();
	}
	TestEqual(TEXT("remaining"), R.Remaining(), 26);
	TestTrue(TEXT("all dead: the next wave at once, no pause"), R.Advance(0, true) && R.Wave == 1);
	TestFalse(TEXT("minimap hides enemies with 4 of a wave left"), R.RevealsEnemies(4, true));
	TestTrue(TEXT("minimap shows the last 3 of every wave, not only the last one"), R.RevealsEnemies(3, true));
	TestFalse(TEXT("not while the wave is still being placed"), R.RevealsEnemies(3, false));
	R.Advance(0, true);
	R.Advance(0, true);
	TestEqual(TEXT("on the last wave"), R.Wave, 3);
	for (int32 i = 0; i < 23; ++i)
	{
		R.OnKilled();
	}
	TestEqual(TEXT("3 left"), R.Remaining(), 3);
	TestTrue(TEXT("minimap shows the last 3 of the level"), R.RevealsEnemies(3, true));
	TestFalse(TEXT("not won while some live"), R.IsComplete(3, true));
	TestFalse(TEXT("no wave after the last"), R.Advance(0, true));
	TestTrue(TEXT("won when the last wave is dead"), R.IsComplete(0, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyPointerTest, "AndroidGame2.Level.EnemyPointer", LevelTestsLocal::Flags)
bool FEnemyPointerTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("mission 1 before the first kill"), EnemyPointer::IsShown(true, 1, false));
	TestFalse(TEXT("gone after the first kill"), EnemyPointer::IsShown(true, 1, true));
	TestFalse(TEXT("not on mission 2"), EnemyPointer::IsShown(true, 2, false));
	TestFalse(TEXT("not in other modes"), EnemyPointer::IsShown(false, 1, false));
	const FVector Me(1000.f, 2000.f, 100.f);
	const TArray<FVector> Places = { Me + FVector(9000.f, 0.f, 0.f), Me + FVector(0.f, 4240.f, 0.f), Me - FVector(5000.f, 0.f, 0.f) };
	TestEqual(TEXT("the closest one"), EnemyPointer::Closest(Me, Places), 1);
	TestEqual(TEXT("nobody there"), EnemyPointer::Closest(Me, TArray<FVector>()), int32(INDEX_NONE));
	TestEqual(TEXT("metres"), EnemyPointer::Label(Me, Places[1]), FString(TEXT("closest enemy: 42 m")));
	TestTrue(TEXT("ahead = up"), EnemyPointer::ScreenDirection(Me, Places[0], 0.f).Equals(FVector2D(0, -1), 1e-3));
	TestTrue(TEXT("to the right = right"), EnemyPointer::ScreenDirection(Me, Places[1], 0.f).Equals(FVector2D(1, 0), 1e-3));
	TestTrue(TEXT("behind = down"), EnemyPointer::ScreenDirection(Me, Places[2], 0.f).Equals(FVector2D(0, 1), 1e-3));
	TestTrue(TEXT("turned to it = up"), EnemyPointer::ScreenDirection(Me, Places[1], 90.f).Equals(FVector2D(0, -1), 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpeningWaveTest, "AndroidGame2.Level.OpeningWave", LevelTestsLocal::Flags)
bool FOpeningWaveTest::RunTest(const FString& Parameters)
{
	// Real creatures walk from their places to somebody standing at the player's spawn, from either side of the lake.
	for (const float Side : { -1.f, 1.f })
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("OpeningWaveTestWorld"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		ON_SCOPE_EXIT
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		};
		ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
		Lake->SetChickenHutPresent(false);
		const FLakeTerrain& T = Lake->GetTerrain();
		const FVector2D Origin(Lake->GetActorLocation());
		AAllyFighter* Victim = World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), Lake->GetPlayerSpawnTransform());
		Victim->GetCharacterMovement()->DisableMovement();
		Victim->SetActorTickEnabled(false);
		TestEqual(TEXT("3x ENEMY COUNT: a place for each"), SpawnRules::OpeningSpawns(T, T.PlayerSpawnXY(), 12, Side).Num(), 12);
		const TArray<FVector2D> Spots = SpawnRules::OpeningSpawns(T, T.PlayerSpawnXY(), 4, Side);
		TArray<AEnemyCreature*> A;
		TArray<float> Came;
		for (const FVector2D& P : Spots)
		{
			TestTrue(TEXT("on walkable ground"), T.IsWalkable(P.X, P.Y));
			const FVector2D XY = Origin + P * 100.f;
			const FTransform At(FVector(XY, Lake->GetGroundZ(XY) + 130.f));
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
			C->SetKind(EEnemyKind::Spear);
			C->FinishSpawning(At);
			A.Add(C);
			Came.Add(-1.f);
		}
		for (int32 Frame = 0; Frame < 30 * 90 && Came.Contains(-1.f); ++Frame)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 30.f);
			for (int32 i = 0; i < A.Num(); ++i)
			{
				if (Came[i] < 0.f && IsValid(A[i]) && FVector::Dist2D(A[i]->GetActorLocation(), Victim->GetActorLocation()) < 250.f)
				{
					Came[i] = Frame / 30.f;
					A[i]->Destroy(); // (or it kills him before the others are there)
				}
			}
		}
		for (int32 i = 0; i < A.Num(); ++i)
		{
			const float Wanted = i == 0 ? SpawnRules::OpeningFirstArrival : SpawnRules::OpeningRestArrival;
			const FString What = FString::Printf(TEXT("side %.0f, enemy %d from %.0f m away: there after %.1f s (about %.0f wanted)"), Side, i + 1,
				FVector2D::Distance(Spots[i], T.PlayerSpawnXY()), Came[i], Wanted);
			AddInfo(What);
			// (those behind the first of the three see the player later, past his back, and walk until then: they trail by a few seconds)
			TestTrue(What, i <= 1 ? FMath::Abs(Came[i] - Wanted) <= 3.f : Came[i] > Wanted - 3.f && Came[i] < Wanted + 16.f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaveNeverEarlyTest, "AndroidGame2.Level.WaveNeverEarly", LevelTestsLocal::Flags)
bool FWaveNeverEarlyTest::RunTest(const FString& Parameters)
{
	// On every Lake day: no next wave while even one enemy of this one lives, however long it takes.
	for (int32 Day = 1; Day <= LevelPlans::MaxLakeDays; ++Day)
	{
		FWaveRun R;
		R.Start(LevelPlans::Make(Day));
		R.Advance(0, true);
		const int32 Wave = R.Wave;
		R.Tick(1000.f);
		TestFalse(FString::Printf(TEXT("day %d: not with 4 left"), Day), R.Advance(4, true));
		TestFalse(TEXT("not with 1 left"), R.Advance(1, true));
		TestFalse(TEXT("not while some are still being placed"), R.Advance(0, false));
		TestTrue(TEXT("all dead: at once"), R.Advance(0, true) && R.Wave == Wave + 1);
	}
	FWaveRun Last;
	Last.Start(LevelPlans::Make(1));
	TestTrue(TEXT("no pause after mission 1's opening wave"), Last.Advance(0, true) && Last.Current()->bOpening && Last.Advance(0, true) && Last.Wave == 1);
	while (Last.Advance(0, true)) {}
	TestEqual(TEXT("on the last wave"), Last.Wave, Last.Plan.Waves.Num() - 1);
	Last.Tick(100.f);
	TestFalse(TEXT("nothing after the last wave"), Last.Advance(4, true));
	TestFalse(TEXT("the day waits for the last 4"), Last.IsComplete(4, true));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSoldierBetrayalTest, "AndroidGame2.Level.SoldierBetrayal", LevelTestsLocal::Flags)
bool FSoldierBetrayalTest::RunTest(const FString& Parameters)
{
	using namespace AllyRules;
	TestEqual(TEXT("hired for 30000"), HirePrice, 30000);
	FBetrayal B;
	B.OnPlayerHit(30.f, true);
	TestFalse(TEXT("a weaker gun doesn't bother him"), B.bTurned);
	B.OnPlayerHit(160.f, false);
	TestFalse(TEXT("a stronger gun he doesn't see doesn't either"), B.bTurned);
	B.OnPlayerHit(160.f, true);
	TestTrue(TEXT("seeing a stronger gun hit an enemy turns him"), B.bTurned);
	TestFalse(TEXT("watched: he waits"), B.Tick(25.f, true));
	TestFalse(TEXT("19 s unwatched: not yet"), B.Tick(19.f, false));
	TestFalse(TEXT("looking at him again resets it"), B.Tick(0.1f, true));
	TestFalse(TEXT("19.9 s"), B.Tick(19.9f, false));
	TestTrue(TEXT("20 s unwatched: he shoots"), B.Tick(0.2f, false));
	TestFalse(TEXT("only once"), B.Tick(30.f, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGunnerTargetTest, "AndroidGame2.Level.GunnerTarget", LevelTestsLocal::Flags)
bool FGunnerTargetTest::RunTest(const FString& Parameters)
{
	using namespace GunnerRules;
	const FVector2D Player(0, 0), Forward(1, 0);
	TArray<FSeen> Seen;
	Seen.Add({ FVector2D(500, 0), 500.f, true });    // in front, near
	Seen.Add({ FVector2D(-2000, 0), 2000.f, true }); // behind, far
	TestEqual(TEXT("behind the player first, even if further"), PickTarget(Seen, Player, Forward), 1);
	Seen[1].bVisible = false;
	TestEqual(TEXT("nothing visible behind: the front"), PickTarget(Seen, Player, Forward), 0);
	Seen[0].Distance = RangeCm + 1.f;
	TestEqual(TEXT("out of range: nobody"), PickTarget(Seen, Player, Forward), int32(INDEX_NONE));
	TestTrue(TEXT("he stands behind the player"), IsBehind(Player, Forward, CoverSpot(Player, Forward)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponEconomyTest, "AndroidGame2.Level.WeaponEconomy", LevelTestsLocal::Flags)
bool FWeaponEconomyTest::RunTest(const FString& Parameters)
{
	const FArsenal Start = FArsenal::Starting();
	TestTrue(TEXT("a new game: only the knife"), Start.NumCarried() == 1 && Start.GetCurrent() == EWeapon::Knife);
	TestEqual(TEXT("pistol 4000"), Shop::BuyPrice(EWeapon::Pistol), 4000);
	TestEqual(TEXT("machine gun 12000"), Shop::BuyPrice(EWeapon::MachineGun), 12000);
	TestEqual(TEXT("rocket launcher 12000"), Shop::BuyPrice(EWeapon::Rocket), 12000);
	TestTrue(TEXT("machine gun in the shop"), Shop::BuyList().Contains(EWeapon::MachineGun));
	TestEqual(TEXT("magazine: pistol 25"), Shop::MagazinePrice(EWeapon::Pistol), 25);
	TestEqual(TEXT("magazine: shotgun 100"), Shop::MagazinePrice(EWeapon::Shotgun), 100);
	TestEqual(TEXT("magazine: sniper 100"), Shop::MagazinePrice(EWeapon::Sniper), 100);
	TestEqual(TEXT("magazine: rifle half the sniper's"), Shop::MagazinePrice(EWeapon::Rifle), 50);
	TestEqual(TEXT("magazine: machine gun 100"), Shop::MagazinePrice(EWeapon::MachineGun), 100);
	TestEqual(TEXT("sniper max 120"), FWeaponSpec::Get(EWeapon::Sniper).TotalAmmo, 120);
	TestEqual(TEXT("shotgun max 120"), FWeaponSpec::Get(EWeapon::Shotgun).TotalAmmo, 120);

	// Picked up from the ground: one magazine only; then magazines bought one by one up to the max.
	FArsenal A = FArsenal::Starting();
	A.SetSlot(1, EWeapon::Sniper);
	A.LoadOneMagazine(1);
	TestTrue(TEXT("one magazine"), A.StateOfSlot(1).Ammo == 5 && A.StateOfSlot(1).Reserve == 0);
	int32 Money = 150;
	TestTrue(TEXT("buy a magazine"), Shop::BuyMagazine(A, 1, Money) == Shop::EResult::Ok && Money == 50 && A.StateOfSlot(1).TotalAmmo() == 10);
	TestTrue(TEXT("not enough money"), Shop::BuyMagazine(A, 1, Money) == Shop::EResult::NotEnoughMoney);
	Money = 100000;
	while (Shop::BuyMagazine(A, 1, Money) == Shop::EResult::Ok) {}
	TestEqual(TEXT("up to 120"), A.StateOfSlot(1).TotalAmmo(), 120);
	TestTrue(TEXT("then full"), Shop::BuyMagazine(A, 1, Money) == Shop::EResult::Maxed);
	TestTrue(TEXT("no magazines for the knife"), Shop::BuyMagazine(A, 0, Money) == Shop::EResult::NotAvailable);
	A.SetSlot(2, EWeapon::Shotgun);
	A.LoadOneMagazine(2);
	A.RefillGuns();
	TestEqual(TEXT("shotgun is not refilled by a new level (magazines are bought)"), A.StateOfSlot(2).TotalAmmo(), 6);
	// The two guns of day 1: what is in them and one reload.
	TestTrue(TEXT("day 1: shotgun 12, sniper 10"), PickupRules::Day1Bullets(EWeapon::Shotgun) == 12 && PickupRules::Day1Bullets(EWeapon::Sniper) == 10);
	A.LoadBullets(2, PickupRules::Day1Bullets(EWeapon::Shotgun));
	TestTrue(TEXT("6 in the shotgun, 6 besides"), A.StateOfSlot(2).Ammo == 6 && A.StateOfSlot(2).Reserve == 6);
	A.LoadBullets(1, 35);
	TestTrue(TEXT("a full magazine, the rest in reserve"), A.StateOfSlot(1).Ammo == 5 && A.StateOfSlot(1).TotalAmmo() == 35);
	A.AddBullets(1, 35);
	TestEqual(TEXT("already carried: that many more"), A.StateOfSlot(1).TotalAmmo(), 70);
	A.AddBullets(1, 1000);
	TestEqual(TEXT("... up to its max"), A.StateOfSlot(1).TotalAmmo(), 120);
	A.SetSlot(3, EWeapon::MachineGun);
	A.State();
	TestTrue(TEXT("machine gun comes full"), A.StateOfSlot(3).TotalAmmo() == FWeaponSpec::Get(EWeapon::MachineGun).TotalAmmo);
	TestTrue(TEXT("one trigger pull's damage counts all pellets"), FMath::IsNearlyEqual(
		[&] { FArsenal S = FArsenal::Starting(); S.SetSlot(0, EWeapon::Shotgun); S.SelectSlot(0); return S.ShotDamage(); }(),
		FWeaponSpec::Get(EWeapon::Shotgun).Damage * FWeaponSpec::Get(EWeapon::Shotgun).Pellets));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPassengerAndVariantTest, "AndroidGame2.Level.PassengerVariant", LevelTestsLocal::Flags)
bool FPassengerAndVariantTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("brutes are big and tough"), VariantRules::Scale(EEnemyVariant::Brute) > 1.f && VariantRules::HealthFactor(EEnemyVariant::Brute) >= 10.f);
	TestTrue(TEXT("runners are fast and weak"), VariantRules::SpeedFactor(EEnemyVariant::Runner) > 1.5f && VariantRules::HealthFactor(EEnemyVariant::Runner) < 1.f);
	TestEqual(TEXT("plain spear creature: its own pace"), VariantRules::SpeedFactor(EEnemyVariant::Normal), 1.f);
	TestNearlyEqual(TEXT("brutes run as fast as the player walks"), VariantRules::SpeedFactor(EEnemyVariant::Brute) * FCreatureBrain::ChaseSpeed, AFPSCharacter::WalkSpeed, 0.1f);
	TestEqual(TEXT("runners do full damage"), VariantRules::DamageFactor(EEnemyVariant::Runner), 1.f);
	TestEqual(TEXT("plain damage unchanged"), VariantRules::DamageFactor(EEnemyVariant::Normal), 1.f);
	// A passenger thrown from 10 m up lands near (just short of) the player.
	const FVector From(0, 0, 1000.f), Target(1000.f, 0, 0);
	const FVector V = AEnemyCreature::PassengerThrow(From, Target, 1000.f);
	TestTrue(TEXT("thrown towards the player"), V.X > 0.f && FMath::Abs(V.Y) < 1.f);
	const float G = 980.f;
	// Time to fall 10 m with the throw's vertical speed, then where it lands.
	const float T = (V.Z + FMath::Sqrt(V.Z * V.Z + 2.f * G * 1000.f)) / G;
	const float Land = V.X * T;
	TestTrue(FString::Printf(TEXT("lands near the player (%.0f cm)"), Land), Land > 300.f && Land < 1000.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTurnButtonTest, "AndroidGame2.Level.TurnButton", LevelTestsLocal::Flags)
bool FTurnButtonTest::RunTest(const FString& Parameters)
{
	FTouchControls T;
	T.SetViewport(FVector2D(2400.f, 1080.f));
	T.TouchBegin(0, T.TurnCenter());
	T.TouchEnd(0);
	TestTrue(TEXT("tapping 180 turns once"), T.ConsumeTurn());
	TestFalse(TEXT("...only once"), T.ConsumeTurn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCountTest, "AndroidGame2.Levels.EnemyCount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyCountTest::RunTest(const FString& Parameters)
{
	// The slider.
	FGameSettings S;
	TestNearlyEqual(TEXT("default: as many as ever"), S.EnemyCountScale(), 1.f, 0.001f);
	S.SetEnemyCountFromSlider(1.f);
	TestNearlyEqual(TEXT("+2 = 3 times as many"), S.EnemyCountScale(), 3.f, 0.001f);
	S.SetEnemyCountFromSlider(0.5f);
	TestNearlyEqual(TEXT("half way = twice as many"), S.EnemyCountScale(), 2.f, 0.001f);
	TestNearlyEqual(TEXT("the knob stays half way"), S.EnemyCountToSlider(), 0.5f, 0.001f);
	S.SetEnemyCountFromSlider(0.05f);
	TestNearlyEqual(TEXT("one step = +10%"), S.EnemyCountScale(), 1.1f, 0.001f);
	S.SetEnemyCountFromSlider(0.f);
	TestNearlyEqual(TEXT("far left = the default"), S.EnemyCountScale(), 1.f, 0.001f);
	S.EnemyCount = -1.5f; // saved by an older version
	S.Clamp();
	TestNearlyEqual(TEXT("an old saved 'fewer' becomes the default"), S.EnemyCountScale(), 1.f, 0.001f);
	TestNearlyEqual(TEXT("health and damage not touched"), S.DifficultyScale(), 1.f, 0.001f);
	S.SetEnemyCountFromSlider(0.65f);
	TestEqual(TEXT("shown as a plain number"), S.EnemyCountLabel(), FString(TEXT("1.3")));
	S.SetEnemyCountFromSlider(0.f);
	TestEqual(TEXT("from 0.0"), S.EnemyCountLabel(), FString(TEXT("0.0")));

	// A saved game keeps the difficulty it was begun with.
	S.EnemyCount = 1.3f;
	S.Difficulty = -0.7f;
	FLakeSaveEntry Entry;
	Entry.StoreDifficulty(S);
	FGameSettings Now;
	Now.EnemyCount = 0.4f;
	Now.Difficulty = 2.f;
	FLakeSaveEntry().RestoreDifficulty(Now); // from before it was kept
	TestTrue(TEXT("an old save leaves it as it is"), Now.EnemyCount == 0.4f && Now.Difficulty == 2.f);
	Entry.RestoreDifficulty(Now);
	TestTrue(TEXT("a loaded game has its own"), Now.EnemyCount == 1.3f && Now.Difficulty == -0.7f);
	// A new game of the Lake or Castle Defence asks for it; other modes and going on with a game don't.
	for (const EMenuButton B : { EMenuButton::NewGame, EMenuButton::CastleSurvival, EMenuButton::ReplayDay1 })
	{
		TestTrue(TEXT("a new game asks for the difficulty"), AFPSHUD::AsksDifficulty(B, true));
	}
	TestFalse(TEXT("PLAY AGAIN in another mode doesn't"), AFPSHUD::AsksDifficulty(EMenuButton::NewGame, false));
	for (const EMenuButton B : { EMenuButton::Survival, EMenuButton::MultiHost, EMenuButton::TestStart, EMenuButton::LabyrinthLevel,
		EMenuButton::ContinueLake, EMenuButton::LoadEntry, EMenuButton::NextDay, EMenuButton::Continue, EMenuButton::Settings, EMenuButton::DifficultyStart })
	{
		TestFalse(TEXT("other modes and going on don't"), AFPSHUD::AsksDifficulty(B, true));
	}
	// The other modes play at the default whatever was chosen last, and the choice is still there afterwards.
	{
		FGameSettings& Live = FGameSettings::Get();
		const FGameSettings Before = Live;
		Live.EnemyCount = 2.f;
		Live.Difficulty = 2.f;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		const TPair<const TCHAR*, bool> Modes[] = { { TEXT("?NewGame"), true }, { TEXT("?NewGame?Castle"), true }, { TEXT("?NewGame?Survival"), false },
			{ TEXT("?NewGame?Survival2"), false }, { TEXT("?NewGame?GrandCastle"), false }, { TEXT("?NewGame?Labyrinth?LabyrinthLevel=1"), false },
			{ TEXT("?NewGame?Test"), false }, { TEXT("?listen?NewGame?Survival?Multi"), false }, { TEXT(""), true } };
		for (const TPair<const TCHAR*, bool>& Mode : Modes)
		{
			ALakeGameMode* GM = World->SpawnActor<ALakeGameMode>();
			FString Error;
			GM->InitGame(TEXT("/Game/Maps/Lake"), Mode.Key, Error);
			const float Expected = Mode.Value ? 3.f : 1.f;
			TestEqual(FString::Printf(TEXT("enemy count in '%s'"), Mode.Key), Live.EnemyCountScale(), Expected);
			TestEqual(FString::Printf(TEXT("health and damage in '%s'"), Mode.Key), Live.DifficultyScale(), Expected);
			GM->Destroy();
		}
		World->DestroyWorld(false);
		Live = Before;
	}
	// Lake: every wave, the same number of waves, flyers still in groups of up to three.
	for (int32 Level = 1; Level <= LevelPlans::MaxLakeDays; ++Level)
	{
		const FLevelPlan P = LevelPlans::Make(Level);
		TestEqual(TEXT("1x: untouched"), LevelPlans::Scaled(P, 1.f).Total(), P.Total());
		for (const float Scale : { 1.f / 3.f, 0.5f, 1.3f, 2.f, 3.f })
		{
			const FLevelPlan Q = LevelPlans::Scaled(P, Scale);
			bool bOk = Q.Waves.Num() == P.Waves.Num() && Q.bEndless == P.bEndless && Q.bFighter == P.bFighter;
			for (int32 i = 0; bOk && i < P.Waves.Num(); ++i)
			{
				bOk &= Q.Waves[i].Enemies() == FGameSettings::ScaledCount(P.Waves[i].Enemies(), Scale) && Q.Waves[i].bBig == P.Waves[i].bBig;
				for (const FSpawnUnit& U : Q.Waves[i].Units)
				{
					bOk &= U.Count >= 1 && U.Count <= (U.Kind == EEnemyKind::Flyer ? 3 : 1);
				}
			}
			TestTrue(FString::Printf(TEXT("day %d at %.2fx: every wave"), Level, Scale), bOk);
		}
	}
	const FLevelPlan Last = LevelPlans::Scaled(LevelPlans::Make(LevelPlans::MaxLakeDays), 3.f);
	TestEqual(TEXT("3 times the giants too"), Last.CountOf(EEnemyKind::Giant), 6);
	TestEqual(TEXT("day 1 at 3x"), LevelPlans::Scaled(LevelPlans::Make(1), 3.f).Total(), 90);
	TestEqual(TEXT("day 1 at 1/3"), LevelPlans::Scaled(LevelPlans::Make(1), 1.f / 3.f).Total(), 9);
	// Castle and the survival maps.
	FRandomStream Rng(5);
	TestEqual(TEXT("castle 3x"), CastleSurvivalRules::RollWave(10, Rng, false, 3.f).Num(), 24);
	TestEqual(TEXT("castle 1/3"), CastleSurvivalRules::WaveCount(1, 1.f / 3.f), 1);
	for (const int32 N : { 2, 6, 18 })
	{
		const FVector2D Player(4.f, -3.f);
		const TArray<FVector2D> Fog = SurvivalRules::GroupSpawn(Player, FVector2D(1.f, 0.f), Rng, N);
		const TArray<FVector2D> Ruins = Survival2Rules::WaveSpawns(Player, Rng, N);
		TestTrue(FString::Printf(TEXT("%d spawns"), N), Fog.Num() == N && Ruins.Num() == N);
		for (int32 i = 0; i < N; ++i)
		{
			TestTrue(TEXT("not on top of the player"), FVector2D::Distance(Fog[i], Player) > 12.f && FVector2D::Distance(Ruins[i], Player) > 12.f);
			for (int32 j = 0; j < i; ++j)
			{
				TestTrue(TEXT("apart"), FVector2D::Distance(Fog[i], Fog[j]) > 1.f && FVector2D::Distance(Ruins[i], Ruins[j]) > 1.f);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNightSpidersTest, "AndroidGame2.Game.NightSpiders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNightSpidersTest::RunTest(const FString& Parameters)
{
	NightSpiderRules::FRun Run;
	TestTrue(TEXT("other days: none"), Run.IsBeaten(0) && !Run.Tick(1.f, 0));
	Run.Start(NightSpiderRules::CountOnDay(6), NightSpiderRules::WalkingTreesOnDay(6), NightSpiderRules::TwistedTreesOnDay(6));
	TArray<EEnemyKind> Kinds;
	int32 Alive = 0, Killed = 0;
	while (Killed < 60)
	{
		for (int32 i = 0; i < 100; ++i)
		{
			if (Run.Tick(0.1f, Alive))
			{
				Kinds.Add(Run.NextKind());
				Run.OnCame();
				++Alive;
			}
		}
		TestEqual(FString::Printf(TEXT("%d killed: alive"), Killed), Alive, Killed < 20 ? FMath::Min(5, 20 - Killed) : Killed < 40 ? 40 - Killed : 60 - Killed);
		TestFalse(TEXT("not beaten yet"), Run.IsBeaten(Alive));
		--Alive;
		++Killed;
	}
	if (TestEqual(TEXT("60 in all"), Kinds.Num(), 60))
	{
		for (int32 i = 0; i < 60; ++i)
		{
			TestEqual(FString::Printf(TEXT("number %d"), i + 1), Kinds[i], i < 20 ? EEnemyKind::Spider : i < 40 ? EEnemyKind::Tree : EEnemyKind::Sentinel);
		}
	}
	TestEqual(TEXT("none to come"), Run.ToCome(EEnemyKind::Spider) + Run.ToCome(EEnemyKind::Tree) + Run.ToCome(EEnemyKind::Sentinel), 0);
	TestTrue(TEXT("60 came, all dead"), Run.Came == 60 && Run.IsBeaten(Alive) && !Run.Tick(10.f, Alive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeEnemyHealthTest, "AndroidGame2.Game.LakeEnemyHealth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakeEnemyHealthTest::RunTest(const FString& Parameters)
{
	// A game mode without any mode option is the Lake campaign.
	const ALakeGameMode* Lake = GetDefault<ALakeGameMode>();
	TestTrue(TEXT("lake days"), Lake->IsLakeCampaign());
	TestEqual(TEXT("enemies there have 1.5 x 1.5 the health"), Lake->EnemyHealthFactor(), 2.25f);
	TestEqual(TEXT("everywhere else 1.5x"), LevelPlans::EnemyHealthFactor, 1.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGunnerFallenTest, "AndroidGame2.Level.GunnerFallen", LevelTestsLocal::Flags)
bool FGunnerFallenTest::RunTest(const FString& Parameters)
{
	for (int32 Day = 1; Day <= LevelPlans::MaxLakeDays; ++Day)
	{
		TestFalse(FString::Printf(TEXT("once fallen he is not there on day %d"), Day), LevelPlans::GunnerHelps(Day, true));
	}
	TestFalse(TEXT("older saves: he has not fallen"), FLakeSaveEntry().bGunnerFallen);

	// A real one in a world with the Lake's game mode: his death is remembered; a castle ally's is not.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(Instance);
	World->SetGameMode(FURL());
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	if (TestNotNull(TEXT("game mode"), GM))
	{
		// The Lake's 2.25x health holds for the snakes too (also the one that climbs out of the lake).
		if (ASnakeEnemy* Snake = World->SpawnActor<ASnakeEnemy>())
		{
			Snake->SetLength(6.f);
			const float Before = Snake->GetMaxHealth();
			Snake->Tick(0.01f);
			TestEqual(TEXT("snake: 2.25x health"), Snake->GetMaxHealth(), Before * 2.25f * FGameSettings::Get().DifficultyScale(), 0.5f);
			Snake->Destroy();
		}
		AEnemyCreature* Enemy = World->SpawnActor<AEnemyCreature>();
		for (const bool bCastle : { true, false })
		{
			AAllyGunner* Gunner = World->SpawnActor<AAllyGunner>();
			if (TestTrue(TEXT("spawned"), Enemy && Gunner))
			{
				Gunner->SetCastleAlly(bCastle);
				Gunner->TakeDamage(1.f, FDamageEvent(), nullptr, Enemy);
				TestFalse(TEXT("hurt is not fallen"), GM->HasGunnerFallen());
				Gunner->TakeDamage(1.e6f, FDamageEvent(), nullptr, Enemy);
				TestTrue(TEXT("dead"), Gunner->IsDead());
				TestEqual(TEXT("remembered only on the Lake"), GM->HasGunnerFallen(), !bCastle);
			}
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
