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
	// The price differs by country: only what Google Play told is ever shown.
	TestEqual(TEXT("price not known (yet): none on the button"), BuyLabel(FString()), FString(TEXT("UNLOCK EXTRAS")));
	TestEqual(TEXT("the player's own price"), BuyLabel(TEXT("$1.29")), FString(TEXT("UNLOCK EXTRAS  -  $1.29")));
	return true;
}

#endif
