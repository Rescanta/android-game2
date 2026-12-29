#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Game/CastleSurvivalRules.h"
#include "Game/LakeSave.h"
#include "Game/LevelPlan.h"
#include "Game/SurvivalRules.h"

namespace CastleBriefingTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleBriefingTest, "AndroidGame2.Castle.DayBriefing", CastleBriefingTestsLocal::Flags)
bool FCastleBriefingTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;
	// Day 1, swift wave 2: six wave lines, wave 1 = 3 flyers at base health, wave 2 swift.
	const TArray<FBriefingLine> D1 = DayBriefing(1, 2);
	TestTrue(TEXT("a line per wave"), D1.Num() >= WavesPerDay);
	TestTrue(TEXT("wave 1: 3 flyers"), D1[0].Text.StartsWith(TEXT("Wave 1:  3 flyers")));
	TestTrue(TEXT("wave 1 shows small 200 x 1.5 = 300 HP"), D1[0].Text.Contains(TEXT("small wings 300 HP")));
	TestTrue(TEXT("wave 1 shows big 375 x 1.5 = 563 HP"), D1[0].Text.Contains(TEXT("big wings 563 HP")));
	TestTrue(TEXT("wave 2 is swift"), D1[1].Text.Contains(TEXT("SWIFT")) && D1[1].bWarning);
	TestTrue(TEXT("swift health is half"), D1[1].Text.Contains(TEXT("150 HP")));
	// Wave 6 big flyers have 412 HP (>= 400): they can grab, so day 1 ends with the warning.
	TestTrue(TEXT("grab warning on day 1"), D1.Last().Text.Contains(TEXT("GRAB")) && D1.Last().Text.Contains(TEXT("wave 6")));
	// Day 4: the giant line after wave 4, with his health.
	const TArray<FBriefingLine> D4 = DayBriefing(4, 3);
	bool bGiant = false;
	for (const FBriefingLine& L : D4)
	{
		bGiant |= L.Text.Contains(TEXT("GIANT")) && L.Text.Contains(FString::Printf(TEXT("%d HP"), FMath::RoundToInt(GiantHealth() * LevelPlans::EnemyHealthFactor)));
	}
	TestTrue(TEXT("giant on day 4"), bGiant);
	TestTrue(TEXT("day 4 grabs from wave 1"), D4.Last().Text.Contains(TEXT("From wave 1")));
	for (const FBriefingLine& L : DayBriefing(2, 3))
	{
		TestFalse(TEXT("no giant on day 2"), L.Text.Contains(TEXT("GIANT")));
	}
	// The last day: the brute with the axe, only then.
	auto Brute = [](int32 Day) { return DayBriefing(Day, 3).ContainsByPredicate([](const FBriefingLine& L) { return L.bWarning && L.Text.Contains(TEXT("BRUTE WITH THE AXE")); }); };
	TestTrue(TEXT("brute on day 9"), Brute(9));
	TestFalse(TEXT("no brute on day 8"), Brute(8));
	const TArray<FBriefingLine> D9 = DayBriefing(9, 3);
	const int32 BruteLine = D9.IndexOfByPredicate([](const FBriefingLine& L) { return L.Text.Contains(TEXT("BRUTE WITH THE AXE")); });
	TestTrue(TEXT("the brute is listed under wave 6"), BruteLine > 0 && D9[BruteLine - 1].Text.StartsWith(TEXT("Wave 6:")));
	// He comes in the last wave of day 9 once one of its flyers is down, never before.
	for (int32 Wave = 1; Wave <= TotalWaves; ++Wave)
	{
		const int32 Size = WaveCount(Wave);
		TestFalse(FString::Printf(TEXT("wave %d, all alive: no brute"), Wave), BossBruteComes(Wave, Size, Size));
		TestEqual(FString::Printf(TEXT("wave %d, one down"), Wave), BossBruteComes(Wave, Size - 1, Size), Wave == TotalWaves);
	}
	// Health shown matches the flyers spawned (wave 18 = day 3's last).
	TestTrue(TEXT("day 3 wave 6 health"), DayBriefing(3, 1)[5].Text.Contains(FString::Printf(TEXT("big wings %d HP"), FMath::RoundToInt(WaveHealth(true, 18) * LevelPlans::EnemyHealthFactor))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleSavesTest, "AndroidGame2.Castle.Saves", CastleBriefingTestsLocal::Flags)
bool FCastleSavesTest::RunTest(const FString& Parameters)
{
	FLakeSaveEntry C;
	C.Name = TEXT("Tower");
	C.Day = 3;
	C.bCastle = true;
	TestTrue(TEXT("what a castle save says"), C.GetKind() == ESaveKind::Castle && C.Describe().StartsWith(TEXT("Tower")) && C.Describe().Contains(TEXT("Day 3")));
	// Castle saves have their own limit; lake and survival ones keep theirs.
	TArray<FLakeSaveEntry> List;
	for (int32 i = 0; i < 10; ++i)
	{
		FLakeSaveEntry E = C;
		E.Name = FString::Printf(TEXT("C%d"), i);
		List.Add(E);
	}
	for (int32 i = 0; i < 3; ++i)
	{
		FLakeSaveEntry E;
		E.Name = FString::Printf(TEXT("L%d"), i);
		List.Add(E);
	}
	ULakeSaveGame::Trim(List);
	int32 Castle = 0, Lake = 0;
	for (const FLakeSaveEntry& E : List)
	{
		(E.bCastle ? Castle : Lake)++;
	}
	TestEqual(TEXT("newest castle saves kept"), Castle, CastleSurvivalRules::MaxSaves);
	TestEqual(TEXT("lake saves untouched"), Lake, 3);
	TestEqual(TEXT("the newest castle save first"), List[0].Name, FString(TEXT("C0")));

	// Two files: castle games in their own; nothing lost or mixed, also with old castle games still in the lake file.
	const TArray<FLakeSaveEntry> LakeFile = ULakeSaveGame::Only(List, false);
	TArray<FLakeSaveEntry> CastleFile = ULakeSaveGame::Only(List, true);
	TestEqual(TEXT("lake file"), LakeFile.Num(), 3);
	TestEqual(TEXT("castle file"), CastleFile.Num(), CastleSurvivalRules::MaxSaves);
	TestEqual(TEXT("both together"), ULakeSaveGame::Merge(LakeFile, CastleFile).Num(), List.Num());
	TestEqual(TEXT("old file with everything, no castle file yet"), ULakeSaveGame::Merge(List, {}).Num(), List.Num());
	CastleFile.SetNum(1);
	CastleFile[0].Day = 7;
	const TArray<FLakeSaveEntry> Both = ULakeSaveGame::Merge(List, CastleFile);
	TestEqual(TEXT("no doubles"), Both.Num(), List.Num());
	const FLakeSaveEntry* C0 = Both.FindByPredicate([](const FLakeSaveEntry& E) { return E.Name == TEXT("C0"); });
	TestTrue(TEXT("the castle file's one wins"), C0 && C0->Day == 7);
	return true;
}

#endif
