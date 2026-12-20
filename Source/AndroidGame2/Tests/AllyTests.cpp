#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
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

#include "Ally/AllyLook.h"
#include "Engine/SkeletalMesh.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAllyLookTest, "AndroidGame2.Ally.Look", AllyTestsLocal::Flags)
bool FAllyLookTest::RunTest(const FString& Parameters)
{
	// The Meshy allies hardly take the sun's light; their colour is self-lit, dimmed at night like the unlit grass.
	TestTrue(TEXT("little of the colour is sunlit"), AllyLook::LitShare <= 0.2f);
	TestTrue(TEXT("no shiny highlight"), AllyLook::Roughness >= 1.f);
	const float DayLight = AllyLook::GlowFor(1.f) * AllyLook::LitShare;
	TestTrue(TEXT("by day the self-light gives most of the colour, not overbright"), DayLight > 0.6f && DayLight <= 1.f);
	TestTrue(TEXT("dark at night"), AllyLook::GlowFor(0.07f) < AllyLook::GlowFor(1.f) * 0.1f);
	// The machine gunner is the user's Meshy model (tools/build-models.sh).
	TestNotNull(TEXT("SK_Gunner imported"), LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Models/Gunner/SK_Gunner.SK_Gunner")));
	TestNotNull(TEXT("MI_Gunner imported"), LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Models/Gunner/MI_Gunner.MI_Gunner")));
	return true;
}

#include "Ally/FighterRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFighterIdleTest, "AndroidGame2.Ally.FighterIdle", AllyTestsLocal::Flags)
bool FFighterIdleTest::RunTest(const FString& Parameters)
{
	// Standing about he is never frozen: he breathes, glances round and now and then turns to look elsewhere.
	FFighterIdle I;
	int32 Turns = 0;
	float MinHead = 0.f, MaxHead = 0.f, MinBreath = 0.f, MaxBreath = 0.f;
	for (float T = 0.f; T < 60.f; T += 0.05f)
	{
		I.Tick(0.05f, true);
		const float Turn = I.TakeTurn();
		if (Turn != 0.f)
		{
			++Turns;
			TestTrue(TEXT("turns are moderate"), FMath::Abs(Turn) <= FFighterIdle::MaxBodyTurn);
		}
		MinHead = FMath::Min(MinHead, I.HeadYaw);
		MaxHead = FMath::Max(MaxHead, I.HeadYaw);
		MinBreath = FMath::Min(MinBreath, I.Breath());
		MaxBreath = FMath::Max(MaxBreath, I.Breath());
	}
	TestTrue(TEXT("turns round a few times a minute"), Turns >= 2 && Turns <= 10);
	TestTrue(TEXT("glances with the head"), MaxHead - MinHead > 15.f && FMath::Abs(MinHead) <= FFighterIdle::MaxHeadYaw && MaxHead <= FFighterIdle::MaxHeadYaw);
	TestTrue(TEXT("breathes"), MaxBreath > 0.9f && MinBreath < -0.9f);
	I.Tick(0.05f, false);
	TestEqual(TEXT("no turns while busy"), I.TakeTurn(), 0.f);
	return true;
}

#endif
