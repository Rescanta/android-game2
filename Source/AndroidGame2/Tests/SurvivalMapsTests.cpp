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
	TestEqual(TEXT("five survival maps (FOG, RUINS, GRAND CASTLE, BIG CASTLE, NOTHINGNESS)"), Num, 5);
	TestEqual(TEXT("first card = FOG"), FString(Get(EMap::Fog).Name), FString(TEXT("FOG")));
	TestEqual(TEXT("second card = RUINS"), FString(Get(EMap::Ruins).Name), FString(TEXT("RUINS")));
	TestEqual(TEXT("third card = GRAND CASTLE"), FString(Get(EMap::GrandCastle).Name), FString(TEXT("GRAND CASTLE")));
	TestEqual(TEXT("fourth card = BIG CASTLE"), FString(Get(EMap::BigCastle).Name), FString(TEXT("BIG CASTLE")));
	TestEqual(TEXT("card 0 -> FOG"), FromIndex(0), EMap::Fog);
	TestEqual(TEXT("card 1 -> RUINS"), FromIndex(1), EMap::Ruins);
	TestEqual(TEXT("card 2 -> GRAND CASTLE"), FromIndex(2), EMap::GrandCastle);
	TestTrue(TEXT("FOG, RUINS and the GRAND CASTLE have enemies"), HasEnemies(EMap::Fog) && HasEnemies(EMap::Ruins) && HasEnemies(EMap::GrandCastle));
	TestFalse(TEXT("BIG CASTLE says it has none yet"), HasEnemies(EMap::BigCastle));
	TestEqual(TEXT("card 3 -> BIG CASTLE"), FromIndex(3), EMap::BigCastle);
	TestEqual(TEXT("card 4 -> NOTHINGNESS"), FromIndex(4), EMap::Nothingness);
	TestTrue(TEXT("NOTHINGNESS has enemies"), HasEnemies(EMap::Nothingness));
	TestEqual(TEXT("bad index -> FOG"), FromIndex(7), EMap::Fog);
	TestEqual(TEXT("no record yet"), RecordLine(0), FString(TEXT("RECORD: -")));
	TestEqual(TEXT("record"), RecordLine(42), FString(TEXT("RECORD: 42 kills")));
	TestNotEqual(TEXT("FOG and RUINS pictures differ"), FString(Get(EMap::Fog).Texture), FString(Get(EMap::Ruins).Texture));
	TestNotEqual(TEXT("GRAND CASTLE picture differs"), FString(Get(EMap::GrandCastle).Texture), FString(Get(EMap::Ruins).Texture));
	TestNotEqual(TEXT("BIG CASTLE picture differs from FOG"), FString(Get(EMap::BigCastle).Texture), FString(Get(EMap::Fog).Texture));
	// All card textures exist in already-cooked content (BIG CASTLE reuses T_LakeCastleStone, 0 extra image MB).
	for (int32 i = 0; i < Num; ++i)
	{
		const TCHAR* Path = Get(EMap(i)).Texture;
		TestNotNull(FString::Printf(TEXT("picture %s exists"), Path), LoadObject<UTexture2D>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	return true;
}

#endif
