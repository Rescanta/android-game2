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
#include "EngineUtils.h"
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
#include "Game/Shop.h"
#include "Player/AllyRules.h"
#include "UI/FPSHUD.h"
#include "Player/TouchControls.h"
#include "Player/WeaponPickup.h"
#include "Player/Weapons.h"
#include "Enemy/EnemyCreature.h"

namespace LevelTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelOneTest, "AndroidGame2.Level.One", LevelTestsLocal::Flags)
bool FLevelOneTest::RunTest(const FString& Parameters)
{
	// The user's list: per wave how many of each kind, and when the next one comes.
	enum { Spear, Bow, Fly, Giant, Tree, Twisted, Anaconda, Brute, Runner, Kinds };
	struct FWant
	{
		TArray<TArray<int32>> Waves; // {spear, bow, fly, giant, tree, twisted, anaconda, brute, runner}
		TArray<int32> NextAt;
		TArray<int32> MaxAlive;
		int32 Hut;
		ESpawnFrom From = ESpawnFrom::Start;
		int32 Intro = 0;
		TArray<float> Delays;
	};
	const TArray<FWant> Want = {
		{ { { 4 }, { 6 }, { 10 }, { 8, 2 } }, { 0, 4, 4, 4 }, { 10, 10, 10, 10 }, 0 },
		{ { { 6, 3 }, { 8, 2 }, { 5, 5 }, { 3, 7 } }, { 6, 6, 6, 6 }, { 14, 14, 14, 14 }, 0 },
		{ { { 8, 0, 3 }, { 4, 0, 6 }, { 5, 0, 6 }, { 3, 0, 9 }, { 0, 0, 9 } }, { 6, 6, 6, 6, 6 }, { 14, 14, 14, 14, 14 }, 0 },
		{ { { 8, 0, 0, 1 }, { 0, 0, 9 }, { 0, 0, 9 }, { 0, 0, 9, 2 } }, { 0, 3, 3, 3 }, { 0, 0, 0, 0 }, 0 },
		{ { { 0, 0, 9, 1 }, { 0, 0, 9, 1 }, { 0, 0, 9, 1 }, { 0, 0, 9, 1 }, { 0, 0, 9, 1 } }, { 6, 6, 6, 6, 6 }, { 12, 12, 12, 12, 12 }, 14 },
		{ { { 8, 0, 3 }, { 5, 0, 6 }, { 8, 6 }, { 0, 0, 0, 1 }, { 0, 0, 0, 0, 20 }, { 0, 0, 0, 0, 0, 20, 1 } }, { 6, 6, 6, 0, 0, 0 }, { 11, 11, 11, 21, 21, 21 }, 18 },
		{ { { 0, 8, 0, 0, 0, 0, 0, 3 }, { 0, 4, 0, 0, 0, 0, 0, 6 }, { 0, 0, 0, 0, 0, 0, 0, 10 }, { 0, 10, 0, 1 } }, { 6, 6, 6, 6 }, { 12, 12, 12, 12 }, 12 },
		{ { { 18 }, { 12 }, { 10, 0, 0, 2 }, { 10 }, { 10, 0, 0, 3 } }, { 10, 10, 10, 10, 10 }, { 18, 18, 18, 18, 18 }, 18 },
		{ { { 0, 0, 0, 0, 0, 0, 0, 0, 1 }, { 0, 0, 0, 0, 0, 0, 0, 0, 3 }, { 0, 3, 0, 0, 0, 0, 0, 7 }, { 0, 3, 0, 0, 0, 0, 0, 7 }, { 0, 3, 0, 0, 0, 0, 0, 7 }, { 0, 7, 0, 0, 0, 0, 0, 4 } },
			{ 0, 0, 5, 5, 5, 5 }, { 12, 12, 12, 12, 12, 12 }, 18, ESpawnFrom::Player, 2, { 15.f, 10.f, 10.f } },
		{ { { 30 }, { 30 }, { 30 }, { 30 }, { 30 } }, { 29, 29, 29, 29, 29 }, { 30, 30, 30, 30, 30 }, 0, ESpawnFrom::AcrossFive },
		{ { { 0, 0, 0, 4 }, { 0, 0, 0, 4 }, { 0, 0, 0, 4 }, { 0, 0, 0, 4 }, { 0, 0, 0, 4 } }, { 3, 3, 3, 3, 3 }, { 4, 4, 4, 4, 4 }, 0 },
		{ { { 0, 0, 0, 0, 0, 0, 0, 0, 1 }, { 0, 6, 0, 0, 0, 0, 0, 10 }, { 0, 6, 0, 0, 0, 0, 1, 10 }, { 0, 6, 0, 0, 0, 0, 0, 10 }, { 0, 6, 0, 0, 0, 0, 1, 10 }, { 0, 6, 0, 0, 0, 0, 0, 10 } },
			{ 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0 }, 0, ESpawnFrom::Player, 0, { 10.f, 10.f } },
		{ { { 0, 0, 0, 0, 0, 0, 0, 0, 2 }, { 0, 0, 6, 0, 0, 0, 0, 10 }, { 0, 0, 6, 1, 0, 0, 0, 10 }, { 0, 0, 6, 0, 0, 0, 0, 10 }, { 0, 0, 6, 1, 0, 0, 0, 10 }, { 0, 0, 6, 0, 0, 0, 0, 10 } },
			{ 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0 }, 0, ESpawnFrom::Player, 0, { 10.f, 10.f } },
	};
	TestEqual(TEXT("all but the last (LastDay.Waves)"), Want.Num(), LevelPlans::MaxLakeDays - 1);
	for (int32 Level = 1; Level <= Want.Num(); ++Level)
	{
		const FLevelPlan P = LevelPlans::Make(Level);
		const FWant& W = Want[Level - 1];
		const FString Name = FString::Printf(TEXT("mission %d"), Level);
		TestTrue(Name + TEXT(" ends"), !P.bEndless);
		TestTrue(Name + TEXT(": waves before wave 1"), P.Intro == W.Intro && P.NumWaves() == W.Waves.Num() - W.Intro);
		TestEqual(Name + TEXT(": archers in the hut"), P.HutArchers, W.Hut);
		if (!TestEqual(Name + TEXT(": waves"), P.Waves.Num(), W.Waves.Num()))
		{
			continue;
		}
		int32 Sum = P.HutArchers, Group = 0;
		for (int32 i = 0; i < P.Waves.Num(); ++i)
		{
			const FWave& Wave = P.Waves[i];
			const FString At = FString::Printf(TEXT("mission %d wave %d"), Level, i + 1);
			int32 Got[Kinds] = {}, Snakes = 0;
			const bool bSpears = W.Waves[i][Spear] > 0;
			for (const FSpawnUnit& U : Wave.Units)
			{
				const int32 K = U.Variant == EEnemyVariant::Brute ? Brute : U.Variant == EEnemyVariant::Runner ? Runner : U.Kind == EEnemyKind::Spear ? Spear : U.Kind == EEnemyKind::Archer ? Bow : U.Kind == EEnemyKind::Flyer ? Fly
					: U.Kind == EEnemyKind::Giant ? Giant : U.Kind == EEnemyKind::Tree ? Tree : U.Kind == EEnemyKind::Sentinel ? Twisted : U.Kind == EEnemyKind::Anaconda ? Anaconda : INDEX_NONE;
				if (TestTrue(At + TEXT(": a kind of the list"), K != INDEX_NONE))
				{
					Got[K] += U.Count;
				}
				TestEqual(At + TEXT(": flyers in threes"), U.Count, U.Kind == EEnemyKind::Flyer ? 3 : 1);
				if (U.Kind == EEnemyKind::Flyer)
				{
					// Every group carries somebody: by turns one of the wave's own with a spear and a snake, an extra enemy.
					const EEnemyKind Carried = Group++ % 2 == 0 && bSpears ? EEnemyKind::Spear : EEnemyKind::Snake;
					TestTrue(At + TEXT(": what flyers carry"), U.Passenger == Carried);
					Got[Spear] += Carried == EEnemyKind::Spear ? 1 : 0;
					Snakes += Carried == EEnemyKind::Snake ? 1 : 0;
				}
				else
				{
					TestFalse(At + TEXT(": only flyers carry"), U.HasPassenger());
				}
				const ESpawnFrom From = Level == 6 && i >= 4 ? ESpawnFrom::AllRound : i < P.Intro ? ESpawnFrom::PlayerNearest
					: Level == 13 && U.Kind == EEnemyKind::Giant ? (i == 2 ? ESpawnFrom::PlayerAcross : ESpawnFrom::PlayerClose) : W.From;
				TestTrue(At + TEXT(": where from"), U.From == From);
			}
			for (int32 k = 0; k < Kinds; ++k)
			{
				TestEqual(FString::Printf(TEXT("%s: kind %d"), *At, k), Got[k], W.Waves[i].IsValidIndex(k) ? W.Waves[i][k] : 0);
			}
			TestEqual(At + TEXT(": the next at"), Wave.NextAt, W.NextAt[i]);
			TestEqual(At + TEXT(": at once"), Wave.MaxAlive, W.MaxAlive[i]);
			TestEqual(At + TEXT(": there from the start"), Wave.bOpening, Level == 1 && i == 0);
			TestEqual(At + TEXT(": calm before it"), Wave.Delay, W.Delays.IsValidIndex(i) ? W.Delays[i] : 0.f);
			int32 Listed = Snakes;
			for (const int32 N : W.Waves[i])
			{
				Listed += N;
			}
			TestEqual(At + TEXT(": enemies"), Wave.Enemies(), Listed);
			Sum += Listed;
		}
		TestEqual(Name + TEXT(": total"), P.Total(), Sum);
		AddInfo(Name + TEXT(": ") + P.ObjectiveText() + TEXT("; ") + P.NextWaveText());
	}
	TestEqual(TEXT("briefing text"), LevelPlans::Make(1).ObjectiveText(), FString(TEXT("Kill 28 enemies with spears, 2 archers")));
	TestTrue(TEXT("night's trees and the snake"), LevelPlans::Make(6).ObjectiveText().Contains(TEXT("20 walking trees")) && LevelPlans::Make(6).ObjectiveText().Contains(TEXT("20 twisted trees"))
		&& LevelPlans::Make(6).ObjectiveText().Contains(TEXT("1 anaconda")) && LevelPlans::Make(6).ObjectiveText().Contains(TEXT("all 18 archers in the hut")));
	TestEqual(TEXT("mission 1's waves"), LevelPlans::Make(1).NextWaveText(), FString(TEXT("the next comes when 4 or fewer are left (after the first: when all are dead)")));
	TestEqual(TEXT("mission 2's waves"), LevelPlans::Make(2).NextWaveText(), FString(TEXT("the next comes when 6 or fewer are left")));
	TestEqual(TEXT("mission 6's waves"), LevelPlans::Make(6).NextWaveText(), FString(TEXT("the next comes when 6 or fewer are left, from wave 4 on only when all are dead")));
	TestEqual(TEXT("mission 9's waves"), LevelPlans::Make(9).NextWaveText(), FString(TEXT("the next comes when 5 or fewer are left")));
	TestEqual(TEXT("mission 12's waves"), LevelPlans::Make(12).NextWaveText(), FString(TEXT("the next comes when all are dead")));
	// The rest of the shorthand, spaces or not.
	const TArray<FWave> Short = LevelPlans::Parse(TEXT("1z9y, 16s 1a"));
	TestTrue(TEXT("shorthand"), Short.Num() == 2 && Short[0].Enemies() == 10 && Short[1].Enemies() == 17 && Short[1].Units[0].Kind == EEnemyKind::Spider);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelAlliesTest, "AndroidGame2.Level.Allies", LevelTestsLocal::Flags)
bool FLevelAlliesTest::RunTest(const FString& Parameters)
{
	FRandomStream Rng(7);
	int32 Fighter[LevelPlans::MaxLakeDays + 1] = {}, Gunner[LevelPlans::MaxLakeDays + 1] = {};
	for (int32 i = 0; i < 1200; ++i)
	{
		const FLakeAllies A = FLakeAllies::Draw(Rng);
		TestTrue(TEXT("each on another one of missions 5-8"), A.IsSet());
		for (int32 Level = 1; Level <= LevelPlans::MaxLakeDays; ++Level)
		{
			Fighter[Level] += A.FighterHelps(Level) ? 1 : 0;
			Gunner[Level] += A.GunnerHelps(Level) ? 1 : 0;
			TestFalse(TEXT("never both"), A.FighterHelps(Level) && A.GunnerHelps(Level));
			TestFalse(TEXT("a fallen gunner never comes back"), A.GunnerHelps(Level, true));
		}
	}
	for (int32 Level = 1; Level <= LevelPlans::MaxLakeDays; ++Level)
	{
		const bool bDrawn = Level >= 5 && Level <= 8;
		TestTrue(FString::Printf(TEXT("fighter on mission %d: %d of 1200"), Level, Fighter[Level]), bDrawn ? FMath::Abs(Fighter[Level] - 300) < 75 : Fighter[Level] == 0);
		TestTrue(FString::Printf(TEXT("gunner on mission %d: %d of 1200"), Level, Gunner[Level]), bDrawn ? FMath::Abs(Gunner[Level] - 300) < 75 : Gunner[Level] == 0);
	}
	TestFalse(TEXT("older saves: still to be drawn"), FLakeAllies().IsSet());
	TestEqual(TEXT("fighter has 58 shells"), FighterRules::Shells, 58);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCalmStartTest, "AndroidGame2.Level.CalmStart", LevelTestsLocal::Flags)
bool FCalmStartTest::RunTest(const FString& Parameters)
{
	// Mission 9: 15 s of calm, a runner; 10 s after its death three more; 10 s after theirs wave 1.
	auto CalmFor = [this](FWaveRun& R, float Seconds, const TCHAR* What)
	{
		R.Tick(Seconds - 0.1f);
		TestFalse(FString::Printf(TEXT("%s: not yet"), What), R.Advance(0, 0));
		TestTrue(FString::Printf(TEXT("%s: nothing else comes"), What), R.IsQuiet());
		R.Tick(0.2f);
		TestTrue(FString::Printf(TEXT("%s: now"), What), R.Advance(0, 0));
	};
	FWaveRun R;
	R.Start(LevelPlans::Make(9));
	CalmFor(R, 15.f, TEXT("the first runner"));
	TestTrue(TEXT("one runner, before wave 1"), R.Current()->Enemies() == 1 && R.WaveNumber() < 1);
	R.Tick(300.f);
	TestFalse(TEXT("while it lives nothing comes, however long"), R.Advance(1, 0));
	CalmFor(R, 10.f, TEXT("three runners"));
	TestTrue(TEXT("three of them"), R.Current()->Enemies() == 3 && R.WaveNumber() < 1);
	TestFalse(TEXT("one left"), R.Advance(1, 0));
	CalmFor(R, 10.f, TEXT("wave 1"));
	TestTrue(TEXT("wave 1 of 4, the calm is over"), R.WaveNumber() == 1 && R.Plan.NumWaves() == 4 && !R.IsQuiet());
	TestTrue(TEXT("wave 2 at once with 5 left"), !R.Advance(6, 0) && R.Advance(5, 0));

	// Missions 12 and 13: 10 s before and after the first wave.
	for (const int32 Level : { 12, 13 })
	{
		R.Start(LevelPlans::Make(Level));
		CalmFor(R, 10.f, TEXT("wave 1"));
		TestTrue(TEXT("wave 1: only runners"), R.WaveNumber() == 1 && R.Current()->Enemies() == Level - 11 && R.Current()->Units[0].Variant == EEnemyVariant::Runner);
		TestFalse(TEXT("wave 1 lives"), R.Advance(1, 0));
		CalmFor(R, 10.f, TEXT("wave 2"));
		TestTrue(TEXT("then no more calm"), !R.IsQuiet() && !R.Advance(1, 0) && R.Advance(0, 0));
	}
	// Every other mission starts at once.
	for (const int32 Level : { 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 14 })
	{
		R.Start(LevelPlans::Make(Level));
		TestTrue(FString::Printf(TEXT("mission %d starts at once"), Level), !R.IsQuiet() && R.Advance(0, 0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaveRunTest, "AndroidGame2.Level.WaveRun", LevelTestsLocal::Flags)
bool FWaveRunTest::RunTest(const FString& Parameters)
{
	FWaveRun R;
	R.Start(LevelPlans::Make(1));
	TestFalse(TEXT("not complete before it starts"), R.IsComplete(0, true));
	TestTrue(TEXT("first wave comes at once"), R.Advance(0, 0) && R.Wave == 0);
	TestTrue(TEXT("minimap shows the opening wave"), R.RevealsEnemies(4, true));
	R.Tick(500.f);
	TestFalse(TEXT("the opening wave: not even one may be left, however long it takes"), R.Advance(1, 0) || R.Advance(0, 1));
	for (int32 i = 0; i < 4; ++i)
	{
		R.OnKilled();
	}
	TestEqual(TEXT("remaining"), R.Remaining(), 26);
	TestTrue(TEXT("all dead: the next wave at once, no pause"), R.Advance(0, 0) && R.Wave == 1);
	TestFalse(TEXT("then not with 5 left"), R.Advance(5, 0) || R.Advance(2, 3));
	TestTrue(TEXT("with 4 left"), R.Advance(4, 0) && R.Wave == 2);
	// 4 old ones + 10 new ones, but only 10 alive at once.
	const FSpawnUnit One = R.Current()->Units[0];
	TestTrue(TEXT("room for a tenth"), R.CanPlace(One, 9));
	TestFalse(TEXT("not for an eleventh"), R.CanPlace(One, 10));
	TestTrue(TEXT("the last wave"), R.Advance(4, 0) && R.Wave == 3);
	TestTrue(TEXT("minimap shows the last 3"), R.RevealsEnemies(3, true) && !R.RevealsEnemies(4, true) && !R.RevealsEnemies(3, false));
	TestFalse(TEXT("not won while some live"), R.IsComplete(3, true));
	TestFalse(TEXT("no wave after the last"), R.Advance(0, 0));
	TestTrue(TEXT("won when the last wave is dead"), R.IsComplete(0, true));

	// Every Lake day played out, always killing the oldest: everybody comes, never too many at once, no wave too early.
	for (int32 Day = 1; Day < LevelPlans::MaxLakeDays; ++Day)
	{
		for (const float Scale : { 1.f / 3.f, 1.f, 3.f })
		{
			FWaveRun G;
			G.Start(LevelPlans::Scaled(LevelPlans::Make(Day), Scale));
			TArray<FSpawnUnit> Queue;
			int32 Alive = 0, Came = 0, Steps = 0, Most = 0;
			bool bInTime = true;
			for (; Steps < 5000 && !G.IsComplete(Alive, Queue.Num() == 0); ++Steps)
			{
				int32 Queued = 0;
				for (const FSpawnUnit& U : Queue)
				{
					Queued += U.Enemies();
				}
				G.Tick(1.f);
				const int32 At = G.Current() ? G.Current()->NextAt : 0;
				if (G.Advance(Alive, Queued))
				{
					bInTime &= Alive + Queued <= At;
					Queue.Append(G.Current()->Units);
				}
				if (Queue.Num() > 0 && G.CanPlace(Queue[0], Alive))
				{
					Alive += Queue[0].Enemies();
					Came += Queue[0].Enemies();
					Queue.RemoveAt(0);
					bInTime &= G.Current()->MaxAlive == 0 || Alive <= FMath::Max(G.Current()->MaxAlive, 4);
				}
				else if (Alive > 0)
				{
					--Alive;
					G.OnKilled();
				}
				Most = FMath::Max(Most, Alive);
			}
			TestTrue(FString::Printf(TEXT("day %d at %.1fx: %d came, %d at once at most, %d steps"), Day, Scale, Came, Most, Steps),
				bInTime && G.IsComplete(Alive, Queue.Num() == 0) && Came == G.Total() - G.Plan.HutArchers);
		}
	}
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
	TestEqual(TEXT("magazine: machine gun 150"), Shop::MagazinePrice(EWeapon::MachineGun), 150);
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
	// The two free guns near the spawn: 40 bullets each.
	A.LoadBullets(2, PickupRules::StartGunBullets);
	TestTrue(TEXT("6 in the shotgun, 34 besides"), A.StateOfSlot(2).Ammo == 6 && A.StateOfSlot(2).Reserve == 34);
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

	// Money gained: from a third (-2) to twice as much (+1).
	S.SetMoneyFromSlider(0.f);
	TestNearlyEqual(TEXT("far left = a third of the money"), S.MoneyScale(), 1.f / 3.f, 0.001f);
	TestEqual(TEXT("shown as -2.0"), S.MoneyLabel(), FString(TEXT("-2.0")));
	S.SetMoneyFromSlider(1.f);
	TestNearlyEqual(TEXT("far right = twice the money"), S.MoneyScale(), 2.f, 0.001f);
	TestEqual(TEXT("shown as +1.0"), S.MoneyLabel(), FString(TEXT("+1.0")));
	TestEqual(TEXT("a 101 euro kill pays 202"), Rewards::Scaled(101, S.MoneyScale()), 202);
	S.SetMoneyFromSlider(2.f / 3.f);
	TestTrue(TEXT("two thirds of the way = the default"), S.MoneyScale() == 1.f && S.IsDefaultMoney());
	TestNearlyEqual(TEXT("and the knob stays there"), S.MoneyToSlider(), 2.f / 3.f, 0.001f);
	S.MoneyGain = -9.f;
	S.Clamp();
	TestEqual(TEXT("never below -2"), S.MoneyGain, -2.f);

	// A saved game keeps the difficulty it was begun with.
	S.MoneyGain = 0.6f;
	S.EnemyCount = 1.3f;
	S.Difficulty = -0.7f;
	FLakeSaveEntry Entry;
	Entry.StoreDifficulty(S);
	FGameSettings Now;
	Now.EnemyCount = 0.4f;
	Now.Difficulty = 2.f;
	FLakeSaveEntry().RestoreDifficulty(Now); // from before it was kept
	TestTrue(TEXT("an old save leaves it as it is"), Now.EnemyCount == 0.4f && Now.Difficulty == 2.f);
	Now.MoneyGain = -2.f;
	Entry.RestoreDifficulty(Now);
	TestTrue(TEXT("a loaded game has its own"), Now.EnemyCount == 1.3f && Now.Difficulty == -0.7f && Now.MoneyGain == 0.6f);
	Entry.MoneyGain = FLakeSaveEntry::NoDifficulty;
	Entry.RestoreDifficulty(Now);
	TestEqual(TEXT("one from before MONEY GAINED pays as ever"), Now.MoneyGain, 0.f);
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
		Live.MoneyGain = 1.f;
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
			TestEqual(FString::Printf(TEXT("money in '%s'"), Mode.Key), Live.MoneyScale(), Mode.Value ? 2.f : 1.f);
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
			bool bOk = Q.Waves.Num() == P.Waves.Num() && Q.bEndless == P.bEndless && Q.bFighter == P.bFighter && Q.Intro == P.Intro;
			for (int32 i = 0; bOk && i < P.Waves.Num(); ++i)
			{
				bOk &= Q.Waves[i].Enemies() == FGameSettings::ScaledCount(P.Waves[i].Enemies(), Scale) && Q.Waves[i].Delay == P.Waves[i].Delay;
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
			TestEqual(TEXT("6 m snake: as much health as a spear creature"), Before, AEnemyCreature::MaxHealthFor(EEnemyKind::Spear));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStartGunsTest, "AndroidGame2.Level.StartGuns", LevelTestsLocal::Flags)
bool FStartGunsTest::RunTest(const FString& Parameters)
{
	// Older saves: the ones they carry were taken.
	FLakeSaveEntry Old;
	FArsenal Carried = FArsenal::Starting();
	Carried.SetSlot(1, EWeapon::Shotgun);
	Old.StoreArsenal(Carried);
	TestEqual(TEXT("older save with a shotgun"), Old.GetStartGunsTaken(), PickupRules::StartGunBit(EWeapon::Shotgun));
	Old.StartGunsTaken = 0;
	TestEqual(TEXT("a bought one was not taken"), Old.GetStartGunsTaken(), 0);

	// The Lake itself: both lie there, each until it is taken.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("StartGunsWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	const FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	const ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	if (TestTrue(TEXT("game mode"), Lake && GM && GM->IsLakeCampaign() && PC))
	{
		PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
		GM->StartNewGame(false);
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		auto Lying = [World]
		{
			TArray<EWeapon> Out;
			for (TActorIterator<AWeaponPickup> It(World); It; ++It)
			{
				Out.Add(It->GetWeapon());
			}
			Out.Sort();
			return Out;
		};
		auto Take = [World, Player](EWeapon Weapon)
		{
			for (TActorIterator<AWeaponPickup> It(World); It; ++It)
			{
				if (It->GetWeapon() == Weapon)
				{
					Player->SetActorLocation(It->GetActorLocation() + FVector(0.f, 0.f, 90.f));
					Player->Tick(0.01f);
					return Player->TakePickup();
				}
			}
			return false;
		};
		TArray<EWeapon> Both = { EWeapon::Sniper, EWeapon::Shotgun };
		Both.Sort();
		if (TestNotNull(TEXT("player"), Player))
		{
			const FArsenal& A = Player->GetArsenal();
			TestTrue(TEXT("mission 1: sniper rifle and shotgun, no plain rifle"), Lying() == Both);
			TestTrue(TEXT("take the shotgun"), Take(EWeapon::Shotgun) && A.Has(EWeapon::Shotgun));
			TestEqual(TEXT("40 shells"), A.StateOfSlot(A.FindSlot(EWeapon::Shotgun)).TotalAmmo(), 40);
			GM->GoToDay(2);
			TestTrue(TEXT("mission 2: only the sniper rifle"), Lying() == TArray<EWeapon>{ EWeapon::Sniper });
			TestTrue(TEXT("take the sniper rifle"), Take(EWeapon::Sniper) && A.Has(EWeapon::Sniper));
			TestEqual(TEXT("40 bullets"), A.StateOfSlot(A.FindSlot(EWeapon::Sniper)).TotalAmmo(), 40);
			GM->GoToDay(3);
			TestEqual(TEXT("mission 3: nothing"), Lying().Num(), 0);
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCalmStartPlayedTest, "AndroidGame2.Level.CalmStartPlayed", LevelTestsLocal::Flags)
bool FCalmStartPlayedTest::RunTest(const FString& Parameters)
{
	// Missions 9 and 13 as the game itself plays them, their first enemies killed as they come.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("CalmStartWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	const FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	const ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	if (TestTrue(TEXT("game mode"), Lake && GM && PC))
	{
		PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
		GM->StartNewGame(false);
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
		auto Alive = [GM]
		{
			TArray<AEnemyBase*> Out;
			for (AEnemyBase* E : GM->GetEnemies())
			{
				if (IsValid(E) && !E->IsDead())
				{
					Out.Add(E);
				}
			}
			return Out;
		};
		// Seconds until somebody comes (-1 = nobody within Max).
		auto NextIn = [&](float Max)
		{
			for (float T = 0.f; T < Max; T += 1.f / 30.f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 30.f);
				if (Alive().Num() > 0)
				{
					return T;
				}
			}
			return -1.f;
		};
		auto RunFor = [&](float Seconds)
		{
			for (float T = 0.f; T < Seconds; T += 1.f / 30.f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 30.f);
			}
		};
		auto Runners = [&](int32 Want, bool bNearest, const TCHAR* What)
		{
			RunFor(1.f); // (one every 0.2 s)
			const TArray<AEnemyBase*> All = Alive();
			TestEqual(FString::Printf(TEXT("%s: how many"), What), All.Num(), Want);
			for (AEnemyBase* E : All)
			{
				const AEnemyCreature* C = Cast<AEnemyCreature>(E);
				const float Away = FVector::Dist2D(E->GetActorLocation(), Player->GetActorLocation()) / 100.f;
				TestTrue(FString::Printf(TEXT("%s: a runner, %.0f m away"), What, Away), C && C->GetVariant() == EEnemyVariant::Runner && (!bNearest || Away < 125.f));
				E->TakeDamage(1.e7f, FDamageEvent(), nullptr, nullptr);
			}
			TestEqual(FString::Printf(TEXT("%s: all dead"), What), Alive().Num(), 0);
		};
		if (TestNotNull(TEXT("player"), Player))
		{
			Player->SetInvincible(1000.f);
			GM->GoToDay(9);
			GM->ContinueFromBriefing();
			TestNearlyEqual(TEXT("mission 9: the first after 15 s, no snake or archer before"), NextIn(30.f), 15.f, 0.3f);
			Runners(1, true, TEXT("mission 9, the first"));
			TestNearlyEqual(TEXT("three more 10 s later"), NextIn(30.f), 10.f, 0.3f);
			Runners(3, true, TEXT("mission 9, the next"));
			TestEqual(TEXT("still before wave 1"), GM->GetWaves().WaveNumber(), 0);
			TestNearlyEqual(TEXT("wave 1 10 s later"), NextIn(30.f), 10.f, 0.3f);
			RunFor(4.f);
			TestEqual(TEXT("wave 1"), GM->GetWaves().WaveNumber(), 1);
			TestTrue(FString::Printf(TEXT("its 10 and the first archers in the hut (%d)"), Alive().Num()), Alive().Num() >= 10);
			TestEqual(TEXT("archers in the hut to kill"), GM->GetHutArchersLeft(), 18);

			GM->GoToDay(13);
			GM->ContinueFromBriefing();
			TestNearlyEqual(TEXT("mission 13: the first after 10 s"), NextIn(30.f), 10.f, 0.3f);
			Runners(2, false, TEXT("mission 13, wave 1"));
			TestNearlyEqual(TEXT("wave 2 10 s later"), NextIn(30.f), 10.f, 0.3f);
			TestEqual(TEXT("no hut"), GM->GetHutArchersLeft(), 0);

			// Mission 10: five at a time out of five places across the lake, also when the next wave fills up.
			GM->GoToDay(10);
			GM->ContinueFromBriefing();
			const TArray<SpawnRules::FWoodsEntry> Five = SpawnRules::FiveAcross(Lake->GetTerrain());
			auto Spears = [&Alive]
			{
				TArray<AEnemyBase*> Out = Alive();
				Out.RemoveAll([](const AEnemyBase* E) { return !E->bCountsForLevel; }); // (a snake may come meanwhile)
				return Out;
			};
			// Those that are new since Before must be at the five places, one at each.
			auto AtFive = [&](const TArray<AEnemyBase*>& Before, const TCHAR* What)
			{
				TSet<int32> Places;
				int32 New = 0;
				for (const AEnemyBase* E : Spears())
				{
					if (Before.Contains(E))
					{
						continue;
					}
					++New;
					for (int32 k = 0; k < Five.Num(); ++k)
					{
						if (FVector2D::Distance(FVector2D(Lake->ToMetres(E->GetActorLocation())), Five[k].From) < 5.f)
						{
							Places.Add(k);
						}
					}
				}
				TestTrue(FString::Printf(TEXT("%s: %d new ones at %d places"), What, New, Places.Num()), New == 5 && Places.Num() == 5);
			};
			for (int32 k = 0; k < 6; ++k)
			{
				const TArray<AEnemyBase*> Before = Spears();
				for (float T = 0.f; T < SpawnRules::FiveSeconds + 1.f && Spears().Num() == Before.Num(); T += 0.05f)
				{
					RunFor(0.05f);
				}
				RunFor(0.5f); // (the five of a row 0.04 s apart)
				AtFive(Before, *FString::Printf(TEXT("mission 10, five number %d"), k + 1));
			}
			RunFor(8.f);
			TestEqual(TEXT("mission 10: 30 at once"), Spears().Num(), 30);
			for (int32 k = 0; k < 4; ++k)
			{
				Spears()[0]->TakeDamage(1.e7f, FDamageEvent(), nullptr, nullptr);
			}
			RunFor(3.f);
			TestEqual(TEXT("no room for five yet"), Spears().Num(), 26);
			Spears()[0]->TakeDamage(1.e7f, FDamageEvent(), nullptr, nullptr);
			const TArray<AEnemyBase*> Before = Spears();
			RunFor(0.5f);
			AtFive(Before, TEXT("mission 10, the next wave"));

			GM->GoToDay(99);
			TestEqual(TEXT("no mission after the last"), GM->GetDayClock().Day, LevelPlans::MaxLakeDays);
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
