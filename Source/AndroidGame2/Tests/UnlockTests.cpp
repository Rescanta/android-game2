#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/UnlockRules.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUnlockChainTest, "AndroidGame2.Game.UnlockChain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUnlockChainTest::RunTest(const FString& Parameters)
{
	using namespace UnlockRules;
	TestFalse(TEXT("castle locked at first"), IsCastleUnlocked(0));
	TestFalse(TEXT("castle locked after 3 Lake days"), IsCastleUnlocked(3));
	TestTrue(TEXT("castle opens after 4 Lake days"), IsCastleUnlocked(4));
	TestTrue(TEXT("stays open"), IsCastleUnlocked(9));
	TestFalse(TEXT("extras locked after 3 Lake days"), AreExtrasUnlocked(3));
	TestTrue(TEXT("extras open after 4 Lake days"), AreExtrasUnlocked(4));
	TestFalse(TEXT("survival locked at first"), IsSurvivalUnlocked(0));
	TestFalse(TEXT("survival locked after 2 castle days"), IsSurvivalUnlocked(2));
	TestTrue(TEXT("survival opens after 3 castle days"), IsSurvivalUnlocked(3));
	TestEqual(TEXT("castle hint"), CastleHint(1), FString(TEXT("beat Lake day 4 (1/4)")));
	TestEqual(TEXT("castle hint clamps"), CastleHint(7), FString(TEXT("beat Lake day 4 (4/4)")));
	TestEqual(TEXT("survival hint"), SurvivalHint(0), FString(TEXT("beat castle day 3 (0/3)")));
	// Old saves: a level / day only REACHED counts one less as beaten.
	TestEqual(TEXT("old highscore level 5 -> 4 beaten"), LakeLevelsFromOldRecord(5), 4);
	TestEqual(TEXT("no old record"), LakeLevelsFromOldRecord(0), 0);
	TestEqual(TEXT("old castle day 4 -> 3 beaten"), CastleDaysFromOldRecord(4), 3);
	return true;
}

#endif
