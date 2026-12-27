#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Texture2D.h"
#include "Game/SurvivalMaps.h"

namespace SurvivalMapsTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalMapsTest, "AndroidGame2.Game.SurvivalMaps", SurvivalMapsTestsLocal::Flags)
bool FSurvivalMapsTest::RunTest(const FString& Parameters)
{
	using namespace SurvivalMaps;
	TestEqual(TEXT("three survival maps"), Num, 3);
	TestEqual(TEXT("first card = FOG"), FString(Get(EMap::Fog).Name), FString(TEXT("FOG")));
	TestEqual(TEXT("card 0 -> FOG"), FromIndex(0), EMap::Fog);
	TestEqual(TEXT("card 1 -> RUINS"), FromIndex(1), EMap::Ruins);
	TestEqual(TEXT("card 2 -> GRAND CASTLE"), FromIndex(2), EMap::GrandCastle);
	TestEqual(TEXT("third card = GRAND CASTLE"), FString(Get(EMap::GrandCastle).Name), FString(TEXT("GRAND CASTLE")));
	TestEqual(TEXT("bad index -> FOG"), FromIndex(7), EMap::Fog);
	TestEqual(TEXT("no record yet"), RecordLine(0), FString(TEXT("RECORD: -")));
	TestEqual(TEXT("record"), RecordLine(42), FString(TEXT("RECORD: 42 kills")));
	TestNotEqual(TEXT("pictures differ"), FString(Get(EMap::Fog).Texture), FString(Get(EMap::Ruins).Texture));
	TestNotEqual(TEXT("grand castle picture differs"), FString(Get(EMap::GrandCastle).Texture), FString(Get(EMap::Ruins).Texture));
	// The pictures are real assets (tools/build-previews.sh) in /Game/UI, which is always cooked.
	for (int32 i = 0; i < Num; ++i)
	{
		const TCHAR* Path = Get(EMap(i)).Texture;
		TestNotNull(FString::Printf(TEXT("picture %s exists"), Path), LoadObject<UTexture2D>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	return true;
}

#endif
