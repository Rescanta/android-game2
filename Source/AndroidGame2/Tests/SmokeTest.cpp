#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Placeholder so tools/test.sh has something to run; replace with real game logic tests.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAndroidGame2SmokeTest, "AndroidGame2.Smoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAndroidGame2SmokeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Arithmetic still works"), 1 + 1, 2);
	return true;
}

#endif
