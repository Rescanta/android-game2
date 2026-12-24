#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/UnlockRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnlockChainTest, "AndroidGame2.Game.UnlockChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnlockChainTest::RunTest(const FString& Parameters)
{
	using namespace UnlockRules;
	TestFalse(TEXT("extras locked after 3 Lake days, even paid"), AreExtrasUnlocked(true, 3));
	TestFalse(TEXT("extras locked after 4 Lake days, not paid"), AreExtrasUnlocked(false, 4));
	TestTrue(TEXT("extras open: paid and 4 Lake days"), AreExtrasUnlocked(true, 4));
	TestEqual(TEXT("extras hint"), ExtrasHint(true, 1), FString(TEXT("beat Lake day 4 (1/4)")));
	TestEqual(TEXT("extras hint clamps"), ExtrasHint(false, 7), FString(TEXT("paid content + 4 Lake days (4/4)")));
	TestEqual(TEXT("both missing"), ExtrasNeedBoth(1, TEXT("1 \u20AC")), FString(TEXT("To unlock EXTRAS, both are required: beat Lake day 4 (1/4) and pay 1 \u20AC")));
	TestFalse(TEXT("survival locked at first"), IsSurvivalUnlocked(0));
	TestFalse(TEXT("survival locked after 2 castle days"), IsSurvivalUnlocked(2));
	TestTrue(TEXT("survival opens after 3 castle days"), IsSurvivalUnlocked(3));
	TestEqual(TEXT("survival hint"), SurvivalHint(0), FString(TEXT("beat castle day 3 (0/3)")));
	// Old saves: a level / day only REACHED counts one less as beaten.
	TestEqual(TEXT("old highscore level 5 -> 4 beaten"), LakeLevelsFromOldRecord(5), 4);
	TestEqual(TEXT("no old record"), LakeLevelsFromOldRecord(0), 0);
	TestEqual(TEXT("old castle day 4 -> 3 beaten"), CastleDaysFromOldRecord(4), 3);
	return true;
}

#endif
