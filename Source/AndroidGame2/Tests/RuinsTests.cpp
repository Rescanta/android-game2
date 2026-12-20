#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Enemy/EnemyNav.h"
#include "Game/Survival2Rules.h"
#include "GameFramework/WorldSettings.h"
#include "Player/Footsteps.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"
#include "World/RuinsLayout.h"

namespace RuinsTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FRuinsTestWorld
	{
		UWorld* World = nullptr;
		FRuinsTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("RuinsTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			FURL URL;
			URL.AddOption(TEXT("Survival2"));
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
		}
		~FRuinsTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvival2RulesTest, "AndroidGame2.Game.Survival2Rules", RuinsTestsLocal::Flags)
bool FSurvival2RulesTest::RunTest(const FString& Parameters)
{
	using namespace Survival2Rules;
	TestEqual(TEXT("6 spear enemies per wave"), GroupSize, 6);
	TestEqual(TEXT("Starting money is 0 EUR"), StartingEuros, 0);
	const FArsenal Start = StartingArsenal();
	TestEqual(TEXT("Starts holding Handgun (Pistol)"), Start.GetCurrent(), EWeapon::Pistol);
	TestTrue(TEXT("Also carries Knife"), Start.FindSlot(EWeapon::Knife) != INDEX_NONE);
	TestEqual(TEXT("Starting Pistol has full level-0 ammo"), Start.State().TotalAmmo(), FWeaponSpec::Get(EWeapon::Pistol).TotalAmmo);
	// Soft, ear-pleasing Survival 2 arena footsteps synthesize cleanly across all variants.
	for (int32 v = 0; v < Footsteps::Variants; ++v)
	{
		const TArray<int16> Pcm = Footsteps::Synthesize(Footsteps::ESurface::Ruins, v);
		TestTrue(TEXT("Ruins footstep has samples"), Pcm.Num() > 1000);
		int32 Peak = 0;
		for (const int16 Sample : Pcm)
		{
			Peak = FMath::Max(Peak, FMath::Abs(int32(Sample)));
		}
		TestTrue(TEXT("Ruins footstep is audible yet gentle"), Peak > 2000 && Peak < 14000);
	}
	TestTrue(TEXT("Shop opens before Wave 1"), ShopBeforeWave1());
	TestFalse(TEXT("No allies allowed"), AllowsAllies());
	for (int32 w = 1; w <= 10; ++w)
	{
		TestTrue(FString::Printf(TEXT("Shop opens after Wave %d"), w), ShopAfter(w));
	}
	TestNearlyEqual(TEXT("Wave 1 HP scale is 1.0"), HealthScale(1), 1.f, 0.001f);
	TestNearlyEqual(TEXT("Wave 2 HP scale is 1.1"), HealthScale(2), 1.1f, 0.001f);
	TestEqual(TEXT("Wave 2 damage increases by min +1"), Damage(18.f, 2), 19.f);

	FRandomStream Rng(12345);
	const TArray<FVector2D> Spawns = WaveSpawns(FVector2D(5.f, -3.f), Rng);
	TestEqual(TEXT("WaveSpawns returns 6 positions"), Spawns.Num(), 6);
	for (const FVector2D& P : Spawns)
	{
		TestTrue(TEXT("Spawn inside circular ruined pit"), RuinsLayout::IsInsideArena(P.X, P.Y));
		TestTrue(TEXT("Spawn far enough from player"), FVector2D::Distance(P, FVector2D(5.f, -3.f)) >= 15.f);
		TestTrue(TEXT("Spawn clear of cover slabs"), RuinsLayout::IsClearOfCover(P, 1.5f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsLayoutTest, "AndroidGame2.World.RuinsLayout", RuinsTestsLocal::Flags)
bool FRuinsLayoutTest::RunTest(const FString& Parameters)
{
	using namespace RuinsLayout;
	const FLakeTerrain T = FLakeTerrain::MakeRuins();
	TestTrue(TEXT("Ruins flag set"), T.bRuins);
	TestFalse(TEXT("Not Survival 1 arena"), T.bArena);
	TestFalse(TEXT("Not Castle"), T.bCastle);
	TestEqual(TEXT("Spawn at pit centre"), T.PlayerSpawnXY(), PlayerSpawnXY());
	TestNearlyEqual(TEXT("Pit centre floor height"), T.Height(0.f, 0.f), GroundZ, 0.05f);
	TestTrue(TEXT("Pit centre walkable"), T.IsWalkable(0.f, 0.f));
	TestFalse(TEXT("Never underwater"), T.IsUnderWater(0.f, 0.f));
	TestTrue(TEXT("Outer rubble bank rises high around pit"), TerrainHeight(50.f, 0.f) > GroundZ + 5.f);
	TestFalse(TEXT("Outside rubble rim not inside arena"), IsInsideArena(42.f, 0.f));

	// Cover slabs, colonnade pillars, and fractured ring beams.
	const TArray<FCoverSlab> Slabs = CoverSlabs();
	TestEqual(TEXT("8 tactical cover slabs"), Slabs.Num(), 8);
	for (const FCoverSlab& C : Slabs)
	{
		TestTrue(TEXT("Cover slab inside pit"), IsInsideArena(C.XY.X, C.XY.Y));
		TestTrue(TEXT("Cover slab clear of player spawn"), C.XY.Size() >= 14.f);
	}
	TestTrue(TEXT("Inner shattered colonnade ring built"), InnerRingPillars().Num() >= 20);
	TestTrue(TEXT("Outer ruined monoliths built"), OuterRingPillars().Num() >= 12);
	TestTrue(TEXT("Curved broken ring beams span between pillars"), RingBeams().Num() >= 20);

	// Straight navigation inside the circular pit (no fake lake detour).
	TestEqual(TEXT("Straight nav across pit"), EnemyNav::NextWaypoint(T, FVector2D(-20.f, 0.f), FVector2D(20.f, 0.f)), FVector2D(20.f, 0.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsWorldBuildTest, "AndroidGame2.World.RuinsBuild", RuinsTestsLocal::Flags)
bool FRuinsWorldBuildTest::RunTest(const FString& Parameters)
{
	RuinsTestsLocal::FRuinsTestWorld Test;
	ALakeWorld* Ruins = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Ruins world spawned"), Ruins))
	{
		return false;
	}
	TestTrue(TEXT("World built in Ruins (Survival 2) mode"), Ruins->IsRuins());
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}

	// Solid combat pit floor at spawn and mid-ring.
	for (const FVector2D& Pt : { FVector2D(0.f, 0.f), FVector2D(15.f, 10.f), FVector2D(-18.f, -12.f) })
	{
		FHitResult Hit;
		const bool bHit = Test.World->LineTraceSingleByChannel(Hit, FVector(Pt.X * 100.f, Pt.Y * 100.f, 500.f), FVector(Pt.X * 100.f, Pt.Y * 100.f, -500.f), ECC_WorldStatic);
		TestTrue(TEXT("Combat pit has solid floor"), bHit);
		if (bHit)
		{
			TestNearlyEqual(TEXT("Combat pit floor elevation"), float(Hit.Location.Z), RuinsLayout::GroundZ * 100.f, 35.f);
		}
	}

	// Invisible circular boundary stops player leaving pit while shots pass through unobstructed.
	{
		FHitResult EdgeHit;
		const bool bBlocked = Test.World->SweepSingleByChannel(EdgeHit, FVector(32.f * 100.f, 0.f, 200.f), FVector(39.f * 100.f, 0.f, 200.f),
			FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestTrue(TEXT("Circular boundary blocks player leaving pit"), bBlocked);
	}

	TestTrue(TEXT("Ruins registers shadow casters"), Ruins->GetShadowCasters().Num() >= 25);
	int32 Instances = 0;
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Ruins->GetComponents(ISMs);
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		Instances += ISM->GetInstanceCount();
	}
	AddInfo(FString::Printf(TEXT("Survival 2 ruined arena total instances: %d"), Instances));
	TestTrue(TEXT("Ruins stays well within mobile instance budget"), Instances > 100 && Instances < 5000);

	Ruins->Destroy();
	return true;
}

#endif
