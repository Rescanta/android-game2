#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/DayLock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDayLockTest, "AndroidGame2.Game.DayLock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDayLockTest::RunTest(const FString& Parameters)
{
	using namespace DayLock;
	FState L;
	TestFalse(TEXT("extras are locked at first"), L.IsOpen());
	L.bOwned = true;
	TestTrue(TEXT("paid: open"), L.IsOpen());
	L.bOwned = false;
	TestFalse(TEXT("refunded: locked again"), L.IsOpen());
	// Google's reviewers: open, also when Google Play says "not bought".
	L.bReviewer = true;
	TestTrue(TEXT("reviewer: open"), L.IsOpen());
	TestEqual(TEXT("a review code's case and spaces don't matter"), HashReviewCode(TEXT("AB 12c")), HashReviewCode(TEXT("ab12c")));
	TestFalse(TEXT("other codes don't work"), IsReviewCode(TEXT("")) || IsReviewCode(TEXT("invincibility10")) || IsReviewCode(ReviewCodeHash));

	// From the save file.
	TestFalse(TEXT("a new save"), FState::FromSave(false, false, 3).IsOpen());
	TestFalse(TEXT("an older save whose wait wasn't over"), FState::FromSave(false, false, 10).IsOpen());
	TestTrue(TEXT("an older save whose wait was over stays open"), FState::FromSave(false, false, WaitedOut).IsOpen());
	TestTrue(TEXT("a purchase is kept"), FState::FromSave(true, false, 3).IsOpen());
	TestTrue(TEXT("a typed review code is kept"), FState::FromSave(false, true, 3).IsOpen());
	TestFalse(TEXT("the phone / editor build has no lock"), IsStoreBuild());

	// 21 days after mission 4 was beaten EXTRAS opens without paying.
	const FDateTime Start(2026, 12, 28, 10, 0, 0);
	const FTimespan Second = FTimespan::FromSeconds(1), Wait = FTimespan::FromDays(21);
	FState P;
	TestFalse(TEXT("mission 3 starts nothing"), P.BeginWait(3, Start) || P.IsWaiting() || P.Update(Start + Wait * 2));
	TestFalse(TEXT("EXTRAS isn't in the main menu yet"), P.IsShown());
	TestTrue(TEXT("mission 4 starts the wait"), P.BeginWait(4, Start) && P.IsWaiting());
	TestTrue(TEXT("and brings EXTRAS into the main menu"), P.IsShown());
	TestTrue(TEXT("already paid (game installed again) or reviewer: there from the start"),
		FState::FromSave(true, false, 3).IsShown() && FState::FromSave(false, true, 3).IsShown());
	TestFalse(TEXT("still locked"), P.IsOpen());
	TestFalse(TEXT("later missions don't start it again"), P.BeginWait(5, Start + Second));
	TestEqual(TEXT("time left"), P.TimeLeft(Start + Second), Wait - Second);
	TestFalse(TEXT("a second too early"), P.Update(Start + Wait - Second) || P.IsOpen());
	FState Loaded = FState::FromSave(false, false, 3, P.WaitStart);
	TestTrue(TEXT("goes on after a restart of the game"), Loaded.IsWaiting() && Loaded.WaitStart == Start);
	TestTrue(TEXT("over: open"), P.Update(Start + Wait) && P.IsOpen() && P.IsShown() && !P.IsWaiting());
	TestFalse(TEXT("open for good, whatever the clock says"), P.Update(Start) || P.BeginWait(12, Start) || !P.IsOpen());
	TestTrue(TEXT("clock turned back: from now on"), Loaded.Update(Start - Wait) && Loaded.TimeLeft(Start - Wait) == Wait);
	FState Paid;
	Paid.bOwned = true;
	Paid.BeginWait(4, Start);
	TestTrue(TEXT("paid: open while the wait runs"), Paid.IsOpen());
	Paid.bOwned = false;
	TestTrue(TEXT("refunded: the wait goes on"), !Paid.IsOpen() && Paid.Update(Start + Wait) && Paid.IsOpen());
	TestEqual(TEXT("days"), FormatLeft(FTimespan(13, 5, 12, 33)), FString(TEXT("13 days 05:12:33")));
	TestEqual(TEXT("one day, rounded up"), FormatLeft(FTimespan(1, 0, 0, 0) + FTimespan(1)), FString(TEXT("1 day 00:00:01")));
	TestEqual(TEXT("the last day"), FormatLeft(FTimespan(0, 0, 0, 9)), FString(TEXT("00:00:09")));
	// The price differs by country: only what Google Play told is ever shown.
	TestEqual(TEXT("price not known (yet): none on the button"), BuyLabel(FString()), FString(TEXT("UNLOCK EXTRAS")));
	TestEqual(TEXT("the player's own price"), BuyLabel(TEXT("$1.29")), FString(TEXT("UNLOCK EXTRAS  -  $1.29")));
	return true;
}

#endif
