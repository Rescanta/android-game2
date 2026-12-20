#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Enemy/EnemyNav.h"
#include "World/CastleLayout.h"
#include "World/GrassRing.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

namespace CastleTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FCastleTestWorld
	{
		UWorld* World = nullptr;
		FCastleTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("CastleTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			FURL URL;
			URL.AddOption(TEXT("Castle"));
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
		}
		~FCastleTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleLayoutTest, "AndroidGame2.World.CastleLayout", CastleTestsLocal::Flags)
bool FCastleLayoutTest::RunTest(const FString& Parameters)
{
	using namespace CastleLayout;
	const FLakeTerrain T = FLakeTerrain::MakeCastle();
	TestTrue(TEXT("castle flag set"), T.bCastle);
	TestFalse(TEXT("not survival arena"), T.bArena);
	TestEqual(TEXT("spawn in south courtyard"), T.PlayerSpawnXY(), PlayerSpawnXY());
	TestEqual(TEXT("spawn looks North (+X) toward open valley"), T.PlayerSpawnYawDegrees(), 0.f);

	// Courtyard is flat and walkable; outside crag plunges down into the North valley lake.
	TestEqual(TEXT("courtyard flat at GroundZ"), T.Height(0.f, 0.f), GroundZ);
	TestEqual(TEXT("spawn flat at GroundZ"), T.Height(PlayerSpawnXY().X, PlayerSpawnXY().Y), GroundZ);
	TestTrue(TEXT("spawn is walkable"), T.IsWalkable(PlayerSpawnXY().X, PlayerSpawnXY().Y));
	TestFalse(TEXT("castle never underwater"), T.IsUnderWater(0.f, 0.f));
	TestTrue(TEXT("outside North crag drops deep into valley"), T.Height(90.f, 0.f) < -10.f);
	TestTrue(TEXT("North valley contains a scenic mountain lake"), IsOverValleyLake(125.f, 6.f));
	TestFalse(TEXT("outside cliff is not inside castle"), IsInsideCastle(60.f, 0.f));

	// Every staircase obeys smooth FPS climbing rules (riser <= 0.30 m, slope <= 35 deg).
	const TArray<FStairFlight> Flights = Stairs();
	TestTrue(TEXT("has courtyard, terrace, connector and lookout stairs"), Flights.Num() >= 7);
	for (int32 i = 0; i < Flights.Num(); ++i)
	{
		const FStairFlight& S = Flights[i];
		TestTrue(FString::Printf(TEXT("stair %d riser <= 0.30 m (%.2f m)"), i, S.RiserHeight()), S.RiserHeight() > 0.05f && S.RiserHeight() <= 0.30f);
		TestTrue(FString::Printf(TEXT("stair %d slope <= 35 deg (%.1f deg)"), i, S.SlopeDegrees()), S.SlopeDegrees() > 5.f && S.SlopeDegrees() <= 35.f);
		TestTrue(FString::Printf(TEXT("stair %d wide enough (>= 2.4 m)"), i), S.Width >= 2.4f);
	}

	// Four corner towers, with the two North ones configured as sniper lookouts.
	const TArray<FTower> Towers = CornerTowers();
	TestEqual(TEXT("4 corner towers"), Towers.Num(), 4);
	int32 Lookouts = 0;
	for (const FTower& Tw : Towers)
	{
		Lookouts += Tw.bLookout ? 1 : 0;
	}
	TestEqual(TEXT("2 North sniper lookout towers"), Lookouts, 2);

	// Garden beds are strictly inside the courtyard and clear of the central fountain and spawn.
	TestEqual(TEXT("4 symmetrical garden beds"), GardenBeds().Num(), 4);
	TestFalse(TEXT("spawn not inside a garden bed"), IsGardenBed(PlayerSpawnXY().X, PlayerSpawnXY().Y));
	TestFalse(TEXT("fountain centre not inside a garden bed"), IsGardenBed(FountainCenter().X, FountainCenter().Y));

	// Night fires sit inside the courtyard.
	const TArray<FVector2D> Fires = T.FirePlaces();
	TestEqual(TEXT("two night fire positions"), Fires.Num(), 2);
	for (const FVector2D& F : Fires)
	{
		TestTrue(TEXT("fire inside castle"), IsInsideCastle(F.X, F.Y));
	}

	// Straight navigation inside the courtyard works cleanly (no fake lake obstruction).
	TestEqual(TEXT("straight nav across courtyard"), EnemyNav::NextWaypoint(T, FVector2D(-16.f, 0.f), FVector2D(20.f, 0.f)), FVector2D(20.f, 0.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleWorldBuildTest, "AndroidGame2.World.CastleBuild", CastleTestsLocal::Flags)
bool FCastleWorldBuildTest::RunTest(const FString& Parameters)
{
	CastleTestsLocal::FCastleTestWorld Test;
	ALakeWorld* Castle = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Castle world spawned"), Castle))
	{
		return false;
	}
	TestTrue(TEXT("world built in Castle mode"), Castle->IsCastle());
	TestFalse(TEXT("never reports over water inside castle"), Castle->IsOverWater(FVector2D::ZeroVector));
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}

	// 1. Courtyard floor, North Sky-Terrace, East/West Ramparts, Keep Hall, and NW Sniper Lookout all have solid floors!
	const struct { const TCHAR* Name; FVector2D XY; float ExpectedZ; } Surfaces[] = {
		{ TEXT("Spawn courtyard"), CastleLayout::PlayerSpawnXY(), CastleLayout::GroundZ },
		{ TEXT("Great Hall floor"), FVector2D(-35.f, 0.f), CastleLayout::GroundZ },
		{ TEXT("North Sky-Terrace"), FVector2D(29.f, 0.f), CastleLayout::TerraceZ },
		{ TEXT("West Rampart"), FVector2D(0.f, CastleLayout::WallWestY + 2.f), CastleLayout::RampartZ },
		{ TEXT("East Rampart"), FVector2D(0.f, CastleLayout::WallEastY - 2.f), CastleLayout::RampartZ },
		{ TEXT("Royal Keep Balcony"), FVector2D(-29.f, 0.f), CastleLayout::RampartZ },
		{ TEXT("NW Sniper Lookout"), FVector2D(CastleLayout::WallNorthX, CastleLayout::WallWestY), CastleLayout::GroundZ + CastleLayout::LookoutHeight },
	};
	for (const auto& S : Surfaces)
	{
		FHitResult Hit;
		const FVector From(S.XY.X * 100.f, S.XY.Y * 100.f, (S.ExpectedZ + 2.5f) * 100.f);
		const FVector To(S.XY.X * 100.f, S.XY.Y * 100.f, (S.ExpectedZ - 2.f) * 100.f);
		const bool bHit = Test.World->LineTraceSingleByChannel(Hit, From, To, ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("%s has solid floor"), S.Name), bHit);
		if (bHit)
		{
			TestNearlyEqual(FString::Printf(TEXT("%s floor height"), S.Name), float(Hit.Location.Z), S.ExpectedZ * 100.f, 20.f);
		}
	}

	// 2. Open North Sky-Terrace defense sightline: shooting OUT over the North parapet into the valley sky is NOT blocked
	//    by the invisible safety barrier (ECC_Visibility passes cleanly), while a player capsule trying to jump off IS blocked!
	{
		FHitResult ShotHit;
		const FVector Eye(29.f * 100.f, 0.f, (CastleLayout::TerraceZ + 1.7f) * 100.f);
		const FVector SkyTarget(140.f * 100.f, 0.f, 18.f * 100.f);
		const bool bBlocked = Test.World->LineTraceSingleByChannel(ShotHit, Eye, SkyTarget, ECC_Visibility);
		TestFalse(TEXT("Shots over North Sky-Terrace into valley sky are unobstructed"), bBlocked);

		FHitResult EdgeHit;
		const FVector Inside(31.f * 100.f, 0.f, (CastleLayout::TerraceZ + 3.5f) * 100.f);
		const FVector Outside(38.f * 100.f, 0.f, (CastleLayout::TerraceZ + 3.5f) * 100.f);
		const bool bStopsPlayer = Test.World->SweepSingleByChannel(EdgeHit, Inside, Outside, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestTrue(TEXT("Invisible safety rail stops player falling off North cliff"), bStopsPlayer);
	}

	// 3. Shadow casters & phone performance budget (< 5000 always-drawn instances).
	TestTrue(TEXT("Castle registers architectural shadow casters"), Castle->GetShadowCasters().Num() >= 10);
	int32 Instances = 0;
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Castle->GetComponents(ISMs);
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		if (!ISM->ComponentHasTag(UGrassRingComponent::LayerTag))
		{
			Instances += ISM->GetInstanceCount();
		}
	}
	AddInfo(FString::Printf(TEXT("Castle total static instances: %d"), Instances));
	TestTrue(TEXT("Castle stays well within mobile phone instance budget"), Instances > 100 && Instances < 5000);

	Castle->Destroy();
	return true;
}

#endif
