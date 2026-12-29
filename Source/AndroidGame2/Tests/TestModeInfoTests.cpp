#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Enemy/EnemyBrains.h"
#include "Enemy/EnemyNav.h"
#include "Game/GameInfo.h"
#include "Game/SurvivalRules.h"
#include "Game/TestRules.h"
#include "World/LakeTerrain.h"

namespace TestModeInfoTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTestRulesTest, "AndroidGame2.Game.TestRules", TestModeInfoTestsLocal::Flags)
bool FTestRulesTest::RunTest(const FString& Parameters)
{
	using namespace TestRules;
	TestEqual(TEXT("all 13 enemy types listed"), NumOptions, 13);

	FTestConfig Cfg;
	TestEqual(TEXT("starts empty"), Cfg.Total(), 0);
	Cfg.Set(0, 5);   // Spear
	Cfg.Set(2, 4);   // Flyer
	Cfg.Set(3, 1);   // Giant
	Cfg.Set(5, 2);   // Brute
	Cfg.Set(7, 3);   // Tree
	Cfg.Adjust(0, -10);
	TestEqual(TEXT("clamps at 0"), Cfg.Get(0), 0);
	Cfg.Set(0, 5);
	Cfg.Set(1, 500); // large count allowed
	TestEqual(TEXT("large count kept"), Cfg.Get(1), 500);
	TestEqual(TEXT("total matches sum"), Cfg.Total(), 515);

	// URL option round-trip.
	const FString Opt = Cfg.ToOptionString();
	const FTestConfig Parsed = FTestConfig::FromOptionString(Opt);
	for (int32 i = 0; i < NumOptions; ++i)
	{
		TestEqual(FString::Printf(TEXT("round-trip option %d"), i), Parsed.Get(i), Cfg.Get(i));
	}

	// Spawns match config strictly: no extra enemies, no flyer passengers, all inside the square & away from player.
	FTestConfig Mix;
	Mix.Set(0, 3); // Spear
	Mix.Set(1, 2); // Archer
	Mix.Set(2, 4); // Flyer
	Mix.Set(3, 1); // Giant
	Mix.Set(4, 2); // Snake
	Mix.Set(5, 1); // Brute
	Mix.Set(6, 2); // Runner
	Mix.Set(7, 1); // Tree
	Mix.Set(8, 1); // Slime
	Mix.Set(9, 1); // Anaconda
	Mix.Set(10, 2); // Mosquito
	Mix.Set(11, 1); // Twisted tree
	FRandomStream Rng(42);
	const TArray<FTestSpawn> Spawns = BuildSpawns(Mix, FVector2D::ZeroVector, 0.f, Rng);
	TestEqual(TEXT("exact total spawned"), Spawns.Num(), Mix.Total());
	for (int32 i = 0; i < NumOptions; ++i)
	{
		int32 Count = 0;
		for (const FTestSpawn& S : Spawns)
		{
			if (S.Kind == Option(i).Kind && S.Variant == Option(i).Variant)
			{
				++Count;
			}
		}
		TestEqual(FString::Printf(TEXT("exact count for %s"), Option(i).Key), Count, Mix.Get(i));
	}
	for (const FTestSpawn& S : Spawns)
	{
		TestTrue(TEXT("spawn inside square"), FMath::Abs(S.XY.X) < ArenaHalfMetres && FMath::Abs(S.XY.Y) < ArenaHalfMetres);
		TestTrue(TEXT("spawn away from player"), S.XY.Size() >= 18.f);
		if (S.Kind == EEnemyKind::Flyer)
		{
			TestTrue(TEXT("flyer has valid flight height"), S.FlyHeightMetres >= SpawnRules::FlyMinHeight && S.FlyHeightMetres <= SpawnRules::FlyMaxHeight);
		}
	}

	// Zero enemies produces zero spawns.
	FTestConfig Empty;
	TestEqual(TEXT("0 enemies -> 0 spawns"), BuildSpawns(Empty, FVector2D::ZeroVector, 0.f, Rng).Num(), 0);

	// Single enemy spawns straight ahead of player.
	FTestConfig One;
	One.Set(3, 1);
	const TArray<FTestSpawn> Single = BuildSpawns(One, FVector2D::ZeroVector, 0.f, Rng);
	TestEqual(TEXT("1 spawn"), Single.Num(), 1);
	TestTrue(TEXT("single spawn ahead (+X)"), Single[0].XY.X > 20.f && FMath::Abs(Single[0].XY.Y) < 1.f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlainSquareTerrainTest, "AndroidGame2.World.PlainSquare", TestModeInfoTestsLocal::Flags)
bool FPlainSquareTerrainTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T = FLakeTerrain::MakePlainArena(TestRules::ArenaHalfMetres);
	TestTrue(TEXT("arena flag set"), T.bArena);
	TestTrue(TEXT("plain arena flag set"), T.bPlainArena);
	TestEqual(TEXT("exact square extents"), T.HalfX, TestRules::ArenaHalfMetres);
	TestEqual(TEXT("exact square extents Y"), T.HalfY, TestRules::ArenaHalfMetres);
	TestEqual(TEXT("spawn at centre"), T.PlayerSpawnXY(), FVector2D::ZeroVector);
	for (const FVector2D P : { FVector2D(0.f, 0.f), FVector2D(50.f, -50.f), FVector2D(-59.f, 59.f) })
	{
		TestEqual(TEXT("flat floor"), T.Height(P.X, P.Y), FLakeTerrain::ArenaGround);
		TestFalse(TEXT("no water"), T.IsUnderWater(P.X, P.Y));
		TestTrue(TEXT("walkable"), T.IsWalkable(P.X, P.Y));
	}
	TestFalse(TEXT("outside square blocked"), T.IsWalkable(TestRules::ArenaHalfMetres + 1.f, 0.f));
	TestTrue(TEXT("no stones"), T.BigStones().IsEmpty());
	TestTrue(TEXT("no fires"), T.FirePlaces().IsEmpty());
	TestEqual(TEXT("straight nav"), EnemyNav::NextWaypoint(T, FVector2D(-40.f, -40.f), FVector2D(40.f, 40.f)), FVector2D(40.f, 40.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGiantRoarTest, "AndroidGame2.Enemy.GiantRoar", TestModeInfoTestsLocal::Flags)
bool FGiantRoarTest::RunTest(const FString& Parameters)
{
	FGiantRoar Roar;
	// Never roars before spotting the player.
	TestFalse(TEXT("silent without sight"), Roar.Tick(5.f, false, 1.f, 0.5f));
	// Roars immediately on first sight.
	TestTrue(TEXT("roars on first sight"), Roar.Tick(0.1f, true, 1.f, 0.5f));
	// Does not overlap immediately even if hurt right away.
	TestFalse(TEXT("respects min gap on hurt"), Roar.Tick(2.f, true, 0.5f, 0.5f));
	// Enraged roar fires once MinGap passes while below 65% HP.
	TestTrue(TEXT("enraged roar at <=65% HP"), Roar.Tick(3.f, true, 0.5f, 0.5f));
	// Enraged roar fires again when dropping below 30% HP after MinGap.
	TestFalse(TEXT("quiet before 30%"), Roar.Tick(5.f, true, 0.4f, 0.5f));
	TestTrue(TEXT("enraged roar at <=30% HP"), Roar.Tick(0.1f, true, 0.25f, 0.5f));

	// Slow fight: keeps roaring periodically many times even without taking damage.
	FGiantRoar Slow;
	TestTrue(TEXT("slow fight initial roar"), Slow.Tick(0.1f, true, 1.f, 0.f)); // NextInterval = MinInterval (10s)
	int32 RepeatRoars = 0;
	for (int32 Sec = 0; Sec < 60; ++Sec)
	{
		if (Slow.Tick(1.f, true, 1.f, 0.f))
		{
			++RepeatRoars;
		}
	}
	TestTrue(TEXT("many roars during a slow 60s fight"), RepeatRoars >= 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameInfoTablesTest, "AndroidGame2.Game.GameInfo", TestModeInfoTestsLocal::Flags)
bool FGameInfoTablesTest::RunTest(const FString& Parameters)
{
	using namespace GameInfo;
	// Table 1: Normal-mode waves match LevelPlans::Make.
	for (int32 L = 1; L <= LevelPlans::MaxLakeDays; ++L)
	{
		const FLevelPlan Plan = LevelPlans::Make(L);
		const FLevelWaveTable Table = WaveTableForLevel(L);
		TestEqual(FString::Printf(TEXT("L%d wave count"), L), Table.Rows.Num(), Plan.Waves.Num());
		TestEqual(FString::Printf(TEXT("L%d total enemies"), L), Table.Totals.Total, Plan.Total());
		TestEqual(FString::Printf(TEXT("L%d spears"), L), Table.Totals.Spear, Plan.CountOf(EEnemyKind::Spear));
		TestEqual(FString::Printf(TEXT("L%d brutes"), L), Table.Totals.Brute, Plan.CountOf(EEnemyKind::Spear, EEnemyVariant::Brute));
		TestEqual(FString::Printf(TEXT("L%d runners"), L), Table.Totals.Runner, Plan.CountOf(EEnemyKind::Spear, EEnemyVariant::Runner));
		TestEqual(FString::Printf(TEXT("L%d trees"), L), Table.Totals.Tree, Plan.CountOf(EEnemyKind::Tree) + Plan.CountOf(EEnemyKind::Sentinel));
	}
	const FLevelWaveTable L1 = WaveTableForLevel(1);
	TestEqual(TEXT("L1 has 4 waves"), L1.Rows.Num(), 4);
	TestEqual(TEXT("L1 wave 1 has 4 spears"), L1.Rows[0].Spear, 4);
	TestEqual(TEXT("L1 wave 2 has 6 spears"), L1.Rows[1].Spear, 6);
	const FLevelWaveTable L9 = WaveTableForLevel(9);
	TestTrue(TEXT("L9: two before wave 1"), L9.Rows[0].WaveNumber < 1 && L9.Rows[1].WaveNumber < 1 && L9.Rows[2].WaveNumber == 1 && L9.Rows.Last().WaveNumber == 4);

	// Table 2: Survival waves match SurvivalRules.
	const TArray<FSurvivalWaveRow> Surv = SurvivalTable(1, 12);
	TestEqual(TEXT("12 survival rows"), Surv.Num(), 12);
	TestEqual(TEXT("wave 1 HP = 100 x 1.5"), Surv[0].Health, 150.f);
	TestEqual(TEXT("wave 1 stab = 18"), Surv[0].StabDamage, 18.f);
	TestEqual(TEXT("wave 1 bash = 10"), Surv[0].BashDamage, 10.f);
	TestTrue(TEXT("wave 2 HP = 110 x 1.5"), FMath::IsNearlyEqual(Surv[1].Health, 165.f, 0.01f));
	TestEqual(TEXT("wave 2 stab = 19"), Surv[1].StabDamage, 19.f);
	TestTrue(TEXT("shop after wave 1"), Surv[0].bShopAfter);
	TestTrue(TEXT("shop after wave 5"), Surv[4].bShopAfter);
	TestTrue(TEXT("shop wave 12"), Surv[11].bShopAfter);

	// Table 3: Gun DPS (only Damage leveled up: x1.1 per level).
	TestTrue(TEXT("has all 14 damaging weapons"), DpsWeapons().Num() == 14);
	TestEqual(TEXT("wall gun has 0 DPS"), SustainedDps(EWeapon::WallGun, 5), 0.f);
	// Pistol: 12 shots x 40 dmg / (11 * 0.22 + 1.2) = 480 / 3.62 = 132.597 DPS
	const float Pistol0 = SustainedDps(EWeapon::Pistol, 0);
	TestTrue(TEXT("pistol Lv0 DPS ~132.6"), FMath::IsNearlyEqual(Pistol0, 480.f / 3.62f, 0.05f));
	TestTrue(TEXT("pistol Lv1 DPS = Lv0 * 1.1"), FMath::IsNearlyEqual(SustainedDps(EWeapon::Pistol, 1), Pistol0 * 1.1f, 0.05f));
	TestTrue(TEXT("pistol Lv5 DPS = Lv0 * 1.1^5"), FMath::IsNearlyEqual(SustainedDps(EWeapon::Pistol, 5), Pistol0 * FMath::Pow(1.1f, 5.f), 0.1f));
	// Knife: 75 / 0.45 = 166.67 DPS
	TestTrue(TEXT("knife Lv0 DPS ~166.7"), FMath::IsNearlyEqual(SustainedDps(EWeapon::Knife, 0), 75.f / 0.45f, 0.05f));
	// Shotgun: 6 * (16 * 9) / (5 * 0.85 + 2.2) = 864 / 6.45 = 133.95 DPS
	TestTrue(TEXT("shotgun Lv0 DPS ~134.0"), FMath::IsNearlyEqual(SustainedDps(EWeapon::Shotgun, 0), 864.f / 6.45f, 0.05f));
	// Blaster (3x damage): 3 * (450 + 270) / (2 * 0.9 + 2.0) = 2160 / 3.8 = 568.42 DPS
	TestTrue(TEXT("blaster Lv0 DPS ~568.4"), FMath::IsNearlyEqual(SustainedDps(EWeapon::Blaster, 0), 2160.f / 3.8f, 0.1f));
	// Rocket: 8000 / 2.2 = 3636.36 DPS
	TestTrue(TEXT("rocket Lv0 DPS ~3636.4"), FMath::IsNearlyEqual(SustainedDps(EWeapon::Rocket, 0), 8000.f / 2.2f, 0.5f));
	return true;
}

#endif
