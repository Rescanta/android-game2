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
	TestTrue(TEXT("day 10 is free"), L.IsOpen(10));
	TestFalse(TEXT("days 11 and 12 are locked"), L.IsOpen(11) || L.IsOpen(12));
	TestFalse(TEXT("extras are locked"), L.AreExtrasPaidFor());
	TestFalse(TEXT("no wait after day 9"), L.BeginWait(9, T0));
	TestEqual(TEXT("the full wait is shown before it begins"), FormatLeft(L.TimeLeft(T0)), FString(TEXT("41 days 00:00:00")));
	TestTrue(TEXT("beating day 10 starts the wait"), L.BeginWait(10, T0));
	TestFalse(TEXT("beating it again doesn't restart it"), L.BeginWait(10, T0 + FTimespan(5, 0, 0, 0)));
	TestEqual(TEXT("one day and a second later"), FormatLeft(L.TimeLeft(T0 + FTimespan(1, 0, 0, 1))), FString(TEXT("39 days 23:59:59")));
	TestFalse(TEXT("a second too early"), L.Update(T0 + WaitTime() - FTimespan(0, 0, 1)));
	TestFalse(TEXT("...still locked"), L.IsOpen(11) || L.AreExtrasPaidFor());
	TestTrue(TEXT("the wait is over"), L.Update(T0 + WaitTime()));
	TestTrue(TEXT("day 11 is open"), L.IsOpen(11));
	TestTrue(TEXT("only one wait: day 12 and extras are open too"), L.IsOpen(12) && L.AreExtrasPaidFor());
	TestFalse(TEXT("no other wait begins"), L.BeginWait(11, T0) || L.BeginWait(12, T0) || L.IsWaiting());

	// The phone's clock turned back: never more than the full wait.
	L = FState();
	L.BeginWait(10, T0);
	TestTrue(TEXT("clock turned back restarts from now"), L.Update(T0 - FTimespan(100, 0, 0, 0)));
	TestTrue(TEXT("...at most the full wait"), L.TimeLeft(T0 - FTimespan(100, 0, 0, 0)) == WaitTime());

	// Paid: everything is open, no wait. A refund locks it again.
	L.bOwned = true;
	TestTrue(TEXT("paid: day 12 and extras are open"), L.IsOpen(12) && L.AreExtrasPaidFor());
	TestFalse(TEXT("paid: no waiting"), L.IsWaiting() || L.BeginWait(12, T0));
	L.bOwned = false;
	TestFalse(TEXT("refunded: locked again"), L.IsOpen(12) || L.AreExtrasPaidFor());

	// Paying works before any day is beaten.
	L = FState();
	L.bOwned = true;
	TestTrue(TEXT("paid at once: extras are open"), L.AreExtrasPaidFor());

	// Google's reviewers: everything open, also when Google Play says "not bought".
	L = FState();
	L.bReviewer = true;
	TestTrue(TEXT("reviewer: all open"), L.IsOpen(12) && L.AreExtrasPaidFor() && !L.BeginWait(10, T0));
	TestEqual(TEXT("a review code's case and spaces don't matter"), HashReviewCode(TEXT("AB 12c")), HashReviewCode(TEXT("ab12c")));
	TestFalse(TEXT("other codes don't work"), IsReviewCode(TEXT("")) || IsReviewCode(TEXT("invincibility10")) || IsReviewCode(ReviewCodeHash));

	// From the save file.
	L = FState::FromSave(false, 3, T0);
	TestTrue(TEXT("a wait begun after day 3 (older version) is dropped"), !L.IsWaiting() && L.IsOpen(10) && !L.IsOpen(11));
	TestTrue(TEXT("a wait begun after day 10 goes on"), FState::FromSave(false, 10, T0).IsWaiting());
	TestTrue(TEXT("a finished wait stays finished"), FState::FromSave(false, AllDays, FDateTime(0)).AreExtrasPaidFor());
	TestTrue(TEXT("a purchase is kept"), FState::FromSave(true, 3, FDateTime(0)).AreExtrasPaidFor());
	TestEqual(TEXT("1 day"), FormatLeft(FTimespan(1, 2, 3, 4)), FString(TEXT("1 day 02:03:04")));
	TestFalse(TEXT("the phone / editor build has no lock"), IsStoreBuild());
	// The price differs by country: only what Google Play told is ever shown.
	TestEqual(TEXT("price not known (yet): none on the button"), BuyLabel(FString()), FString(TEXT("UNLOCK EVERYTHING")));
	TestEqual(TEXT("the player's own price"), BuyLabel(TEXT("$1.29")), FString(TEXT("UNLOCK EVERYTHING  -  $1.29")));
	return true;
}

#endif
