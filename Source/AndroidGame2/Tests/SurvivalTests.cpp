#include "Misc/AutomationTest.h"
#include "Enemy/EnemyNav.h"
#include "Game/LakeSave.h"
#include "Game/SurvivalRules.h"
#include "World/LakeTerrain.h"

namespace SurvivalTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalRulesTest, "AndroidGame2.Game.SurvivalRules", SurvivalTestsLocal::Flags)
bool FSurvivalRulesTest::RunTest(const FString& Parameters)
{
	using namespace SurvivalRules;
	TestEqual(TEXT("groups of 6"), GroupSize, 6);
	TestEqual(TEXT("level 1 health x1"), HealthScale(1), 1.f);
	TestTrue(TEXT("level 2 health +10%"), FMath::IsNearlyEqual(HealthScale(2), 1.1f, 1e-4f));
	TestTrue(TEXT("level 3 health +10% again"), FMath::IsNearlyEqual(HealthScale(3), 1.21f, 1e-4f));
	TestEqual(TEXT("level 1 damage as is"), Damage(18.f, 1), 18.f);
	TestEqual(TEXT("small damage: at least +1 per level"), Damage(18.f, 2), 19.f);
	TestEqual(TEXT("+1 again"), Damage(18.f, 3), 20.f);
	TestTrue(TEXT("big damage: +1%"), FMath::IsNearlyEqual(Damage(300.f, 2), 303.f, 1e-3f));
	TestFalse(TEXT("no shop after level 5"), ShopAfter(5));
	TestTrue(TEXT("shop after level 6"), ShopAfter(6));
	TestTrue(TEXT("shop after level 12"), ShopAfter(12));
	TestFalse(TEXT("no shop after level 7"), ShopAfter(7));

	// Fog: 20 m in the middle, less towards the edge; nothing left (< 2%) at that distance.
	TestEqual(TEXT("20 m in the middle"), VisibleMetres(FVector2D::ZeroVector), 20.f);
	TestTrue(TEXT("thicker further out"), VisibleMetres(FVector2D(40.f, 0.f)) < VisibleMetres(FVector2D(10.f, 0.f)));
	TestEqual(TEXT("thickest at the edge"), VisibleMetres(FVector2D(0.f, -ArenaHalfMetres)), VisibleEdgeMetres);
	for (const float V : { VisibleCentreMetres, VisibleEdgeMetres })
	{
		const float FogCm = V * 100.f - FogStartCm(V);
		const float Left = FMath::Exp2(-FogDensity(V) / 1000.f * FogCm);
		TestTrue(TEXT("nothing seen at the view distance"), Left < 0.02f);
		const float Half = FMath::Exp2(-FogDensity(V) / 1000.f * FMath::Max(V * 50.f - FogStartCm(V), 0.f));
		TestTrue(TEXT("still something seen at half of it"), Half > 0.05f);
	}

	// Groups: 6 together, away from the player, inside the field.
	FRandomStream Rng(5);
	for (const FVector2D Player : { FVector2D::ZeroVector, FVector2D(55.f, -55.f), FVector2D(-58.f, 10.f) })
	{
		for (int32 Try = 0; Try < 20; ++Try)
		{
			const TArray<FVector2D> Spots = GroupSpawn(Player, Rng);
			TestEqual(TEXT("6 spots"), Spots.Num(), 6);
			for (const FVector2D& P : Spots)
			{
				TestTrue(TEXT("inside the field"), FMath::Abs(P.X) < ArenaHalfMetres && FMath::Abs(P.Y) < ArenaHalfMetres);
				TestTrue(TEXT("not on top of the player"), FVector2D::Distance(P, Player) > 12.f);
				TestTrue(TEXT("close to the group"), FVector2D::Distance(P, Spots[0]) < 6.f);
			}
		}
	}

	// Minimap: the creatures blink (on for a moment every 2 s).
	TestTrue(TEXT("blink on"), EnemiesBlinkOn(0.1f) && EnemiesBlinkOn(2.3f));
	TestFalse(TEXT("blink off"), EnemiesBlinkOn(1.f) || EnemiesBlinkOn(3.5f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalFieldTest, "AndroidGame2.World.SurvivalField", SurvivalTestsLocal::Flags)
bool FSurvivalFieldTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T = FLakeTerrain::MakeArena(SurvivalRules::ArenaHalfMetres);
	TestTrue(TEXT("arena"), T.bArena);
	TestEqual(TEXT("spawn in the middle"), T.PlayerSpawnXY(), FVector2D::ZeroVector);
	for (const FVector2D P : { FVector2D(0.f, 0.f), FVector2D(30.f, -20.f), FVector2D(-59.f, 59.f) })
	{
		TestEqual(TEXT("flat"), T.Height(P.X, P.Y), FLakeTerrain::ArenaGround);
		TestFalse(TEXT("no water"), T.IsUnderWater(P.X, P.Y));
		TestTrue(TEXT("walkable"), T.IsWalkable(P.X, P.Y));
		TestEqual(TEXT("grass"), T.SurfaceWeights(P.X, P.Y), FLinearColor(0.f, 0.f, 0.f, 0.f));
	}
	TestFalse(TEXT("outside the square"), T.IsWalkable(61.f, 0.f));
	TestTrue(TEXT("no stones"), T.BigStones().IsEmpty());
	TestTrue(TEXT("no fires"), T.FirePlaces().IsEmpty());
	// Creatures run straight at the player (no lake to go round).
	TestEqual(TEXT("straight line"), EnemyNav::NextWaypoint(T, FVector2D(-50.f, -50.f), FVector2D(50.f, 50.f)), FVector2D(50.f, 50.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalSavesTest, "AndroidGame2.Game.SurvivalSaves", SurvivalTestsLocal::Flags)
bool FSurvivalSavesTest::RunTest(const FString& Parameters)
{
	// Newest first: 4 survival saves and 14 lake saves mixed; 2 survival + 12 lake stay, the newest of each.
	TArray<FLakeSaveEntry> List;
	for (int32 i = 0; i < 18; ++i)
	{
		FLakeSaveEntry E;
		E.Name = FString::Printf(TEXT("s%d"), i);
		E.bSurvival = i % 4 == 1;
		List.Add(E);
	}
	ULakeSaveGame::Trim(List);
	int32 Survival = 0, Lake = 0;
	for (const FLakeSaveEntry& E : List)
	{
		(E.bSurvival ? Survival : Lake)++;
	}
	TestEqual(TEXT("two survival saves"), Survival, SurvivalRules::MaxSaves);
	TestEqual(TEXT("lake saves"), Lake, ULakeSaveGame::MaxEntries);
	TestTrue(TEXT("the newest survival kept"), List.ContainsByPredicate([](const FLakeSaveEntry& E) { return E.Name == TEXT("s1"); })
		&& List.ContainsByPredicate([](const FLakeSaveEntry& E) { return E.Name == TEXT("s5"); }));
	TestFalse(TEXT("the oldest survival gone"), List.ContainsByPredicate([](const FLakeSaveEntry& E) { return E.Name == TEXT("s9"); }));
	FLakeSaveEntry S;
	S.Name = TEXT("Run");
	S.bSurvival = true;
	TestTrue(TEXT("survival saves say so"), S.Describe().StartsWith(TEXT("SURVIVAL")));
	return true;
}
