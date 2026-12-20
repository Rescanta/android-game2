#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ally/FighterRules.h"
#include "World/LakeTerrain.h"

namespace
{
	constexpr EAutomationTestFlags FighterTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFighterRulesTest, "AndroidGame2.Fighter.Rules", FighterTestFlags)
bool FFighterRulesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("1020 health"), FighterRules::MaxHealth, 1020.f);
	TestFalse(TEXT("Not on day 1"), FighterRules::PresentOnDay(1));
	TestFalse(TEXT("Not on level 3"), FighterRules::PresentOnDay(3));
	TestTrue(TEXT("Level 4 only (the old day 3)"), FighterRules::PresentOnDay(4) && !FighterRules::PresentOnDay(5));
	TestFalse(TEXT("Friendly fire never hurts him"), FighterRules::AcceptsDamage(false));
	TestTrue(TEXT("Enemies do"), FighterRules::AcceptsDamage(true));

	// He starts on dry, walkable grass across the lake from the player.
	const FLakeTerrain T;
	const FVector2D P = FighterRules::SpawnXY(T), Player = T.PlayerSpawnXY();
	TestTrue(TEXT("Spawn on walkable land"), T.IsWalkable(P.X, P.Y) && !T.IsUnderWater(P.X, P.Y));
	TestTrue(TEXT("Across the lake (far from the player's spawn)"), FVector2D::Distance(P, Player) > 120.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFighterBrainTest, "AndroidGame2.Fighter.Brain", FighterTestFlags)
bool FFighterBrainTest::RunTest(const FString& Parameters)
{
	FFighterBrain B;
	FFighterBrain::FInput In;
	// No enemy: follow the player (run when far, stand when close).
	In.DistanceToPlayer = 3000.f;
	FFighterBrain::FOutput Out = B.Update(0.1f, In);
	TestTrue(TEXT("Runs to a far player"), Out.bMoveToPlayer && Out.Speed == FighterRules::RunSpeed);
	In.DistanceToPlayer = 300.f;
	Out = B.Update(0.1f, In);
	TestFalse(TEXT("Stands next to the player"), Out.bMoveToPlayer || Out.bMoveToEnemy);

	// A visible enemy in shotgun range: fire, then wait for the next shot.
	In.bHasEnemy = true;
	In.bEnemyVisible = true;
	In.DistanceToEnemy = 1200.f;
	Out = B.Update(0.1f, In);
	TestTrue(TEXT("Shoots"), Out.bFire && Out.bFaceEnemy);
	Out = B.Update(0.1f, In);
	TestFalse(TEXT("Shotgun reloads between shots"), Out.bFire);
	Out = B.Update(FighterRules::ShotInterval, In);
	TestTrue(TEXT("Shoots again after the interval"), Out.bFire);

	// Up close: the axe, landing once partway through the swing.
	In.DistanceToEnemy = 150.f;
	Out = B.Update(0.1f, In);
	TestTrue(TEXT("Axe swing starts"), Out.bSwingStart && B.State == FFighterBrain::EState::Melee);
	int32 Hits = 0;
	bool bFired = false;
	for (float T = 0.f; T < FighterRules::AxeSwingTime + 0.05f; T += 0.05f)
	{
		Out = B.Update(0.05f, In);
		Hits += Out.bSwingHit;
		bFired |= Out.bFire;
	}
	TestEqual(TEXT("The axe lands once per swing"), Hits, 1);
	TestFalse(TEXT("No shotgun while swinging"), bFired);

	In.bAlive = false;
	Out = B.Update(0.1f, In);
	TestTrue(TEXT("Dead: does nothing"), B.State == FFighterBrain::EState::Dead && !Out.bFire && !Out.bMoveToPlayer);
	return true;
}

#endif
