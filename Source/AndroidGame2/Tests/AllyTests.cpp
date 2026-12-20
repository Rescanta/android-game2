#include "Misc/AutomationTest.h"
#include "Engine/DamageEvents.h"
#include "Game/Friendly.h"
#include "Player/AllyRules.h"
#include "Player/AllySoldier.h"

namespace AllyTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAllyRulesTest, "AndroidGame2.Ally.Rules", AllyTestsLocal::Flags)
bool FAllyRulesTest::RunTest(const FString& Parameters)
{
	using namespace AllyRules;
	// Stands behind and to the right of the player (UE: X forward, Y right).
	const FVector2D Spot = FollowSpot(FVector2D(10.f, 20.f), FVector2D(1.f, 0.f));
	TestTrue(TEXT("follow spot behind + right"), Spot.Equals(FVector2D(7.5f, 22.5f), 0.01f));

	TestFalse(TEXT("standing, 5 m away: stays"), KeepsMoving(false, 5.f));
	TestTrue(TEXT("standing, 7 m away: sets off"), KeepsMoving(false, 7.f));
	TestTrue(TEXT("walking, 5 m away: keeps going"), KeepsMoving(true, 5.f));
	TestFalse(TEXT("walking, 3 m away: stops"), KeepsMoving(true, 3.f));
	TestEqual(TEXT("walks near"), Speed(8.f), WalkCmS);
	TestEqual(TEXT("runs when far behind"), Speed(20.f), RunCmS);
	TestTrue(TEXT("catches up from 70 m"), ShouldCatchUp(70.f, false));
	TestTrue(TEXT("catches up out of the lake"), ShouldCatchUp(5.f, true));
	TestFalse(TEXT("not from 30 m on dry land"), ShouldCatchUp(30.f, false));

	TestEqual(TEXT("nobody: no target"), PickTarget({}, INDEX_NONE), int32(INDEX_NONE));
	TestEqual(TEXT("nearest visible"), PickTarget({ { 30.f, true }, { 10.f, false }, { 20.f, true } }, INDEX_NONE), 2);
	TestEqual(TEXT("out of range: none"), PickTarget({ { 60.f, true } }, INDEX_NONE), int32(INDEX_NONE));
	TestEqual(TEXT("keeps his target unless another is clearly nearer"), PickTarget({ { 22.f, true }, { 20.f, true } }, 0), 0);
	TestEqual(TEXT("switches to a much nearer one"), PickTarget({ { 30.f, true }, { 10.f, true } }, 0), 1);
	TestEqual(TEXT("drops a target he can't see"), PickTarget({ { 20.f, false }, { 25.f, true } }, 0), 1);
	TestTrue(TEXT("a spear creature (100) falls to 3 shots"), 3.f * Damage >= 100.f && 2.f * Damage < 100.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAllySoldierTest, "AndroidGame2.Ally.Soldier", AllyTestsLocal::Flags)
bool FAllySoldierTest::RunTest(const FString& Parameters)
{
	const AAllySoldier* Ally = GetDefault<AAllySoldier>();
	TestTrue(TEXT("tagged friendly (green crosshair)"), Friendly::IsFriendly(Ally));
	TestEqual(TEXT("no friendly-fire guard: the player can hurt him"), const_cast<AAllySoldier*>(Ally)->TakeDamage(50.f, FDamageEvent(), nullptr, nullptr), 50.f);
	return true;
}
