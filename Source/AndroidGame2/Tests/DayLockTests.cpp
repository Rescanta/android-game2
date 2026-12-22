#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/DayLock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDayLockTest, "AndroidGame2.Game.DayLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDayLockTest::RunTest(const FString& Parameters)
{
	using namespace DayLock;
	const FDateTime T0(2027, 1, 1, 12, 0, 0);
	FState L;
	TestTrue(TEXT("day 3 is free"), L.IsOpen(3));
	TestFalse(TEXT("day 4 is locked"), L.IsOpen(4));
	TestFalse(TEXT("no wait after day 2"), L.BeginWait(2, T0));
	TestEqual(TEXT("the full wait is shown before it begins"), FormatLeft(L.TimeLeft(T0)), FString(TEXT("41 days 00:00:00")));
	TestTrue(TEXT("beating day 3 starts the wait"), L.BeginWait(3, T0));
	TestFalse(TEXT("beating it again doesn't restart it"), L.BeginWait(3, T0 + FTimespan(5, 0, 0, 0)));
	TestEqual(TEXT("one day and a second later"), FormatLeft(L.TimeLeft(T0 + FTimespan(1, 0, 0, 1))), FString(TEXT("39 days 23:59:59")));
	TestFalse(TEXT("a second too early"), L.Update(T0 + WaitTime() - FTimespan(0, 0, 1)));
	TestFalse(TEXT("...still locked"), L.IsOpen(4));
	TestTrue(TEXT("the wait is over"), L.Update(T0 + WaitTime()));
	TestTrue(TEXT("day 4 is open"), L.IsOpen(4));
	TestTrue(TEXT("only one wait: all later days are open too"), L.IsOpen(5) && L.IsOpen(60));
	TestFalse(TEXT("no other wait begins"), L.BeginWait(4, T0) || L.BeginWait(30, T0) || L.IsWaiting());

	// The phone's clock turned back: never more than the full wait.
	L = FState();
	L.BeginWait(3, T0);
	TestTrue(TEXT("clock turned back restarts from now"), L.Update(T0 - FTimespan(100, 0, 0, 0)));
	TestTrue(TEXT("...at most the full wait"), L.TimeLeft(T0 - FTimespan(100, 0, 0, 0)) == WaitTime());

	// Paid: everything is open, no wait. A refund locks it again.
	L.bOwned = true;
	TestTrue(TEXT("paid: day 12 is open"), L.IsOpen(12));
	TestFalse(TEXT("paid: no waiting"), L.IsWaiting() || L.BeginWait(12, T0));
	L.bOwned = false;
	TestFalse(TEXT("refunded: locked again"), L.IsOpen(12));
	TestEqual(TEXT("1 day"), FormatLeft(FTimespan(1, 2, 3, 4)), FString(TEXT("1 day 02:03:04")));
	TestFalse(TEXT("the phone / editor build has no lock"), IsStoreBuild());
	return true;
}

#endif
