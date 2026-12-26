#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/EnemyNav.h"
#include "Enemy/GiantStone.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/SurvivalRules.h"
#include "Player/FPSCharacter.h"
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
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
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
		TestFalse(TEXT("No invisible safety rail above North cliff parapet"), bStopsPlayer);
	}

	// 2b. The mossy boulders in the garden beds are solid (the player walked straight through what stood there before).
	{
		TArray<UBoxComponent*> Boxes;
		Castle->GetComponents(Boxes);
		int32 Boulders = 0, Blocking = 0;
		for (UBoxComponent* B : Boxes)
		{
			if (!B->ComponentHasTag(TEXT("Boulder")))
			{
				continue;
			}
			++Boulders;
			const FVector C = B->GetComponentLocation();
			int32 Stopped = 0;
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const FVector2D Dir = FVector2D(1.f, 0.f).GetRotated(90.f * Side) * 120.f;
				const float Z = CastleLayout::GroundZ * 100.f + 92.f + 50.f; // over the beds' curbs
				FHitResult Hit;
				Stopped += Test.World->SweepSingleByChannel(Hit, FVector(C.X + Dir.X, C.Y + Dir.Y, Z), FVector(C.X, C.Y, Z), FQuat::Identity, ECC_Pawn,
					FCollisionShape::MakeCapsule(34.f, 90.f)) && Hit.GetComponent() == B ? 1 : 0;
			}
			Blocking += Stopped == 4 ? 1 : 0;
		}
		TestEqual(TEXT("4 boulders in each of the 4 garden beds"), Boulders, 16);
		TestEqual(TEXT("... each stops a walking capsule from every side"), Blocking, Boulders);
	}

	// 2c. No floor slab ends in the plane of the curtain wall's face beside the courtyard's stairwells (they flickered).
	for (const float Side : { -1.f, 1.f })
	{
		TArray<FHitResult> Hits;
		const float Z = CastleLayout::GroundZ * 100.f - 15.f;
		Test.World->LineTraceMultiByObjectType(Hits, FVector(1300.f, Side * (CastleLayout::OuterInY * 100.f - 60.f), Z), FVector(1300.f, Side * (CastleLayout::OuterInY * 100.f + 60.f), Z),
			FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects));
		bool bWall = false, bFloor = false;
		for (const FHitResult& Hit : Hits)
		{
			const FString Mat = Hit.GetComponent() ? GetNameSafe(Hit.GetComponent()->GetMaterial(0)) : FString();
			bWall |= Mat.StartsWith(TEXT("MI_CastleStone"));
			bFloor |= Mat.StartsWith(TEXT("M_CastleFloor"));
		}
		TestTrue(TEXT("Wall beside the stairwell"), bWall);
		TestFalse(TEXT("No floor slab inside that wall"), bFloor);
	}

	// 2d. Every staircase flight wears the carved lion limestone (MI_CastleStone) below the steps and MI_CastleSteps on the treads.
	{
		TArray<UProceduralMeshComponent*> PMCs;
		Castle->GetComponents(PMCs);
		int32 FlightsFound = 0, LionBody = 0, StepTreads = 0, StoneSides = 0;
		for (const UProceduralMeshComponent* PMC : PMCs)
		{
			if (!PMC->ComponentHasTag(TEXT("CastleStair")))
			{
				continue;
			}
			++FlightsFound;
			const FString BodyMat = GetNameSafe(PMC->GetMaterial(0));
			const FString TreadMat = GetNameSafe(PMC->GetMaterial(1));
			if (BodyMat.StartsWith(TEXT("MI_CastleStone")))
			{
				++LionBody;
			}
			if (TreadMat.StartsWith(TEXT("MI_CastleSteps")))
			{
				++StepTreads;
			}
			StoneSides += PMC->GetNumSections() > 2 && GetNameSafe(PMC->GetMaterial(2)).StartsWith(TEXT("MI_CastleRailStone")) ? 1 : 0;
		}
		TestEqual(TEXT("Every stair flight built as a CastleStair mesh"), FlightsFound, CastleLayout::Stairs().Num());
		TestEqual(TEXT("Every stair flight uses lion stone below the steps"), LionBody, FlightsFound);
		TestEqual(TEXT("Every stair flight keeps step stone on the treads"), StepTreads, FlightsFound);
		TestEqual(TEXT("The side away from the middle in field stone, on all but the grand stairs in the middle"), StoneSides, FlightsFound - 1);

		// ... and handrails in the same stone: 2 on each courtyard / terrace / south rampart flight, 1 on those along a wall. No gap beside any step.
		int32 Rails = 0;
		for (const UProceduralMeshComponent* PMC : PMCs)
		{
			Rails += PMC->ComponentHasTag(TEXT("CastleHandrail")) && GetNameSafe(PMC->GetMaterial(0)).StartsWith(TEXT("MI_CastleRailStone")) ? 1 : 0;
		}
		TestEqual(TEXT("Handrails in field stone"), Rails, 4 * 2 + 2 * 2 + 6);
		for (const CastleLayout::FStairFlight& S : CastleLayout::Stairs())
		{
			if (S.bLower || S.Width > 10.f || S.StartZ > CastleLayout::TerraceZ + 0.5f)
			{
				continue;
			}
			const FVector2D Dir = (S.EndXY - S.StartXY).GetSafeNormal(), Side(-Dir.Y, Dir.X);
			for (int32 i = 0; i < S.Steps; ++i)
			{
				for (const float LR : { -1.f, 1.f })
				{
					// From above the middle of the step sideways, just over its tread.
					const FVector2D P = S.StartXY + Dir * ((i + 0.5f) * S.TreadDepth());
					const FVector From = Castle->GetActorLocation() + FVector(P, S.StartZ + (i + 1) * S.RiserHeight() + 0.04f) * 100.f;
					FHitResult Hit;
					Test.World->LineTraceSingleByChannel(Hit, From, From + FVector(Side * LR * (S.Width * 0.5f + 0.2f) * 100.f, 0.f), ECC_Visibility);
					// (Beside the lowest step the garden's kerb stands in front of it, beside the top ones the landing.)
					TestTrue(FString::Printf(TEXT("Closed beside step %d / %d at %s"), i + 1, S.Steps, *P.ToString()), Hit.bBlockingHit);
					if (i > 0 && i < S.Steps - 2)
					{
						TestTrue(TEXT("... by the handrail"), Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("CastleHandrail")));
					}
				}
			}
		}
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleSurvivalRulesTest, "AndroidGame2.Game.CastleSurvivalRules", CastleTestsLocal::Flags)
bool FCastleSurvivalRulesTest::RunTest(const FString& Parameters)
{
	using namespace CastleSurvivalRules;

	// 1. Wave counts: 3, 5, 6, 7, 8, and then always 8.
	TestEqual(TEXT("Wave 1 has 3 flyers"), WaveCount(1), 3);
	TestEqual(TEXT("Wave 2 has 5 flyers"), WaveCount(2), 5);
	TestEqual(TEXT("Wave 3 has 6 flyers"), WaveCount(3), 6);
	TestEqual(TEXT("Wave 4 has 7 flyers"), WaveCount(4), 7);
	TestEqual(TEXT("Wave 5 has 8 flyers"), WaveCount(5), 8);
	TestEqual(TEXT("Wave 6 has 8 flyers"), WaveCount(6), 8);
	TestEqual(TEXT("Wave 20 has 8 flyers"), WaveCount(20), 8);

	// 2. Wave timing: 45 s before wave 1, immediate on clear, or after 40 s if <= 3 remain.
	TestFalse(TEXT("Prep 44.9s: wave 1 not yet"), ShouldStartNextWave(0, 44.9f, 0.f, 0));
	TestTrue(TEXT("Prep 45.0s: wave 1 starts"), ShouldStartNextWave(0, 45.0f, 0.f, 0));
	TestTrue(TEXT("Wave cleared (0 remaining): next wave immediately"), ShouldStartNextWave(1, 45.f, 5.f, 0));
	TestFalse(TEXT("39.9s with 2 remaining: waits"), ShouldStartNextWave(1, 45.f, 39.9f, 2));
	TestFalse(TEXT("40.0s with 4 remaining: waits (> 3 left)"), ShouldStartNextWave(1, 45.f, 40.0f, 4));
	TestTrue(TEXT("40.0s with 3 remaining: next wave appears"), ShouldStartNextWave(1, 45.f, 40.0f, 3));
	TestTrue(TEXT("45.0s with 1 remaining: next wave appears"), ShouldStartNextWave(2, 45.f, 45.0f, 1));

	// 3. Big-winged vs small-winged base stats (2.5x normal HP, 2x wings, ~20% more damage, stronger & more durable).
	TestEqual(TEXT("Base health starts at 2.5x normal"), BaseHealthMultiplier, 2.5f);
	TestEqual(TEXT("Small-winged base HP is 200 (80 * 2.5)"), SmallBaseHealth, 200.f);
	TestEqual(TEXT("Big-winged base HP is 375 (150 * 2.5)"), BigBaseHealth, 375.f);
	TestEqual(TEXT("Castle ally health matches player (240 HP)"), AllyHealth, 240.f);
	TestEqual(TEXT("Big wings are twice normal wings"), BigWingScale, 2.f);
	TestEqual(TEXT("Small wings are 1x"), SmallWingScale, 1.f);
	TestNearlyEqual(TEXT("Big-winged flyer deals +20% more damage"), BigBaseDamage / SmallBaseDamage, 1.2f, 0.02f);
	TestTrue(TEXT("Big-winged flyer is noticeably more durable"), BigBaseHealth >= SmallBaseHealth * 1.5f);

	// 4. Scaling once waves are always 8 (wave 5 base, wave 6+ = +10% HP, +1% min +1 dmg).
	TestNearlyEqual(TEXT("Wave 1..5 share base HP"), WaveHealth(true, 1), WaveHealth(true, 5), 0.01f);
	TestNearlyEqual(TEXT("Wave 6 HP is +10% over Wave 5 (big)"), WaveHealth(true, 6), WaveHealth(true, 5) * 1.1f, 0.01f);
	TestNearlyEqual(TEXT("Wave 6 HP is +10% over Wave 5 (small)"), WaveHealth(false, 6), WaveHealth(false, 5) * 1.1f, 0.01f);
	TestNearlyEqual(TEXT("Wave 7 HP compounds +10%"), WaveHealth(true, 7), WaveHealth(true, 5) * 1.21f, 0.01f);
	TestEqual(TEXT("Wave 6 dmg increases by min +1 over Wave 5"), WaveDamage(true, 6), WaveDamage(true, 5) + 1.f);
	TestEqual(TEXT("Wave 6 small dmg increases by min +1"), WaveDamage(false, 6), WaveDamage(false, 5) + 1.f);

	// Verify random mix allows wave 6 (e.g. 2 big + 6 small) to be easier in total HP than wave 5 (6 big + 2 small)!
	const float HardWave5Hp = 6.f * WaveHealth(true, 5) + 2.f * WaveHealth(false, 5);
	const float EasyWave6Hp = 2.f * WaveHealth(true, 6) + 6.f * WaveHealth(false, 6);
	TestTrue(TEXT("A wave with more small-winged flyers can be easier than previous wave"), EasyWave6Hp < HardWave5Hp);

	// 5. Mountain wave spawns: spread randomly left-to-right over the North 3D mountains, mix of big & small wings.
	FRandomStream Rng(4242);
	int32 TotalBig = 0, TotalSmall = 0;
	bool bSawLeft = false, bSawRight = false;
	for (int32 w = 1; w <= 8; ++w)
	{
		const TArray<FCastleFlyerSpawn> Spawns = RollWave(w, Rng);
		TestEqual(FString::Printf(TEXT("RollWave(%d) count"), w), Spawns.Num(), WaveCount(w));
		float MinY = 1e6f, MaxY = -1e6f;
		for (const FCastleFlyerSpawn& S : Spawns)
		{
			TestTrue(TEXT("Spawns behind/over North 3D mountains (X >= 230 m)"), S.PositionM.X >= 230.f);
			TestTrue(TEXT("Spawns high over mountain crests (Z >= 42 m)"), S.PositionM.Z >= 42.f);
			MinY = FMath::Min(MinY, S.PositionM.Y);
			MaxY = FMath::Max(MaxY, S.PositionM.Y);
			bSawLeft |= S.PositionM.Y < -50.f;
			bSawRight |= S.PositionM.Y > 50.f;
			(S.bBigWings ? TotalBig : TotalSmall)++;
		}
		if (w >= 5)
		{
			TestTrue(TEXT("8-flyer wave spans widely left-to-right (>= 140 m spread)"), (MaxY - MinY) >= 140.f);
		}
	}
	TestTrue(TEXT("Waves mix big-winged and small-winged flyers"), TotalBig > 5 && TotalSmall > 5);
	TestTrue(TEXT("Flyers arrive from both left and right sides of the mountain range"), bSawLeft && bSawRight);

	// 6. Mountain approach flight floor clears the 3D peaks and glides down to the Sky-Terrace.
	TestTrue(TEXT("Approach floor over mountains >= 35 m"), MountainApproachFloorZ(240.f) >= 35.f);
	TestTrue(TEXT("Approach floor descends across valley"), MountainApproachFloorZ(140.f) > CastleLayout::TerraceZ && MountainApproachFloorZ(140.f) < 35.f);
	TestEqual(TEXT("Approach floor at castle courtyard is GroundZ"), MountainApproachFloorZ(10.f), CastleLayout::GroundZ);

	// 7. Improved multi-bone big-wing flight animation: upstroke folds elbows more than downstroke, dive sweeps back, banking works.
	const FBigWingFlightPose Upstroke = FBigWingFlightPose::Evaluate(0.0f, FFlyerBrain::EState::Fly, 0.f, 0.f);
	const FBigWingFlightPose Downstroke = FBigWingFlightPose::Evaluate(UE_PI, FFlyerBrain::EState::Fly, 0.f, 0.f);
	const FBigWingFlightPose DivePose = FBigWingFlightPose::Evaluate(0.5f, FFlyerBrain::EState::Dive, 0.5f, 15.f);
	const FBigWingFlightPose SlashPose = FBigWingFlightPose::Evaluate(0.5f, FFlyerBrain::EState::Slash, 0.5f, 0.f);
	TestTrue(TEXT("Upstroke folds elbow more than power downstroke"), Upstroke.ElbowFoldDeg > Downstroke.ElbowFoldDeg + 15.f);
	TestTrue(TEXT("Dive sweeps wings far back and pitches down"), DivePose.ShoulderSweepDeg > 40.f && DivePose.SpinePitchDeg < -35.f);
	TestTrue(TEXT("Slash flares body upright"), SlashPose.SpinePitchDeg > 0.f);
	TestEqual(TEXT("Banking roll reflects turn rate"), DivePose.BodyRollDeg, 15.f);

	// 8. All 15 weapons laid out on courtyard floor, inside castle, clear of obstacles, well spaced.
	const TArray<FWeaponPedestal> Peds = WeaponPedestals();
	TestEqual(TEXT("All 15 normal weapons on floor (no special Lake items)"), Peds.Num(), NumNormalWeapons);
	TSet<EWeapon> SeenWeapons;
	for (int32 i = 0; i < Peds.Num(); ++i)
	{
		const FWeaponPedestal& A = Peds[i];
		TestFalse(TEXT("No duplicate weapon pedestal"), SeenWeapons.Contains(A.Weapon));
		SeenWeapons.Add(A.Weapon);
		TestTrue(TEXT("Pedestal inside castle"), CastleLayout::IsInsideCastle(A.XYMetres.X, A.XYMetres.Y));
		TestFalse(TEXT("Pedestal clear of garden beds"), CastleLayout::IsGardenBed(A.XYMetres.X, A.XYMetres.Y));
		TestTrue(TEXT("Pedestal clear of fountain dais"), FVector2D::Distance(A.XYMetres, CastleLayout::FountainCenter()) > CastleLayout::FountainDaisRadius);
		TestTrue(TEXT("Pedestal clear of player spawn"), FVector2D::Distance(A.XYMetres, CastleLayout::PlayerSpawnXY()) >= 3.f);
		for (int32 j = i + 1; j < Peds.Num(); ++j)
		{
			TestTrue(TEXT("Pedestals spaced >= 3.0 m apart"), FVector2D::Distance(A.XYMetres, Peds[j].XYMetres) >= 3.0f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCastleGameplayTest, "AndroidGame2.World.CastleGameplay", CastleTestsLocal::Flags)
bool FCastleGameplayTest::RunTest(const FString& Parameters)
{
	CastleTestsLocal::FCastleTestWorld Test;
	ALakeWorld* Castle = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Castle world spawned"), Castle))
	{
		return false;
	}
	TestNull(TEXT("No invisible CastleBoundary safety barrier"), Castle->GetCastleBoundary());

	// Spawn a big-winged flyer and a small-winged flyer at wave 6.
	auto SpawnFlyer = [&](bool bBig, const FVector& Loc)
	{
		AEnemyCreature* F = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FRotator::ZeroRotator, Loc));
		F->SetKind(EEnemyKind::Flyer);
		F->MakeCastleFlyer(bBig, 6, 15.f);
		F->FinishSpawning(FTransform(FRotator::ZeroRotator, Loc));
		return F;
	};
	AEnemyCreature* Big = SpawnFlyer(true, FVector(1000.f, -500.f, 800.f));
	AEnemyCreature* Small = SpawnFlyer(false, FVector(1000.f, 500.f, 800.f));
	TestTrue(TEXT("Big flyer flagged big-wings"), Big->IsBigWings());
	TestFalse(TEXT("Small flyer not big-wings"), Small->IsBigWings());
	TestEqual(TEXT("Big flyer has 2x wings"), Big->GetWingScale(), 2.f);
	TestEqual(TEXT("Small flyer has 1x wings"), Small->GetWingScale(), 1.f);
	TestTrue(TEXT("Big flyer has more health than small"), Big->GetMaxHealth() > Small->GetMaxHealth() * 1.5f);
	TestTrue(TEXT("Big flyer deals more claw damage than small"), Big->GetClawDamage() > Small->GetClawDamage() * 1.15f);

	// A swift wave's flyer, made just as the game makes it: big wings, but weaker than a small-winged one.
	FRandomStream SwiftRng(5);
	const CastleSurvivalRules::FCastleFlyerSpawn SwiftSpec = CastleSurvivalRules::RollWave(6, SwiftRng, true)[0];
	const FTransform SwiftAt(FRotator::ZeroRotator, FVector(1000.f, 1500.f, 800.f));
	AEnemyCreature* Swift = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), SwiftAt);
	Swift->SetKind(EEnemyKind::Flyer);
	Swift->MakeCastleFlyer(SwiftSpec, 6);
	Swift->FinishSpawning(SwiftAt);
	TestTrue(TEXT("Swift flyer is swift"), Swift->IsSwiftFlyer());
	TestEqual(TEXT("Swift flyer has 2x wings"), Swift->GetWingScale(), 2.f);
	TestFalse(TEXT("... but doesn't count as a big-winged one (no grabbing)"), Swift->IsBigWings());
	TestNearlyEqual(TEXT("Swift flyer: half the health"), Swift->GetMaxHealth(), Small->GetMaxHealth() * 0.5f, 0.1f);
	TestNearlyEqual(TEXT("Swift flyer: half the damage"), Swift->GetClawDamage(), Small->GetClawDamage() * 0.5f, 0.1f);
	TestEqual(TEXT("Swift flyer: 1.5x speed"), Swift->GetFlySpeedFactor(), 1.5f);

	// Flyer sweeps cleanly over North Sky-Terrace battlements with no invisible barrier.
	Big->SetActorLocation(FVector(38.f * 100.f, 0.f, 8.f * 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	FHitResult FlyHit;
	const bool bMovedIn = Big->SetActorLocation(FVector(29.f * 100.f, 0.f, 8.f * 100.f), true, &FlyHit);
	TestTrue(TEXT("Flyer sweeps cleanly over North Sky-Terrace"), bMovedIn && !FlyHit.bBlockingHit);

	// Player-only kill attribution & Castle allies health matching player (240 HP).
	AAllyFighter* Ally = Test.World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), FVector(-1000.f, -200.f, 200.f), FRotator::ZeroRotator);
	AAllyGunner* Gunner = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), FVector(-1000.f, 200.f, 200.f), FRotator::ZeroRotator);
	AFPSCharacter* Player = Test.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FVector(-1600.f, 0.f, 200.f), FRotator::ZeroRotator);
	if (Ally && Gunner && Player)
	{
		Ally->SetCastleAlly(true, CastleSurvivalRules::AllyHealth);
		Gunner->SetCastleAlly(true, CastleSurvivalRules::AllyHealth);
		TestEqual(TEXT("Castle Fighter ally health matches player"), Ally->GetHealth(), Player->GetMaxHealth());
		TestEqual(TEXT("Castle Fighter ally max health matches player"), Ally->GetMaxHealth(), Player->GetMaxHealth());
		TestEqual(TEXT("Castle Gunner ally health matches player"), Gunner->GetHealth(), Player->GetMaxHealth());
		TestEqual(TEXT("Castle Gunner ally max health matches player"), Gunner->GetMaxHealth(), Player->GetMaxHealth());
		// Falling off the castle below the lowest storey kills the player.
		Player->SetActorLocation(Castle->GetActorLocation() + FVector(45.f, 0.f, CastleLayout::LowZ - 38.f) * 100.f, false, nullptr, ETeleportType::TeleportPhysics);
		Player->Tick(0.05f);
		TestTrue(TEXT("Player dies after falling off the castle"), Player->IsDead() && Player->WasFellOffCastle());
	}
	Small->TakeDamage(9999.f, FDamageEvent(), Ally ? Ally->GetController() : nullptr, Ally);
	TestTrue(TEXT("Small flyer died to ally"), Small->IsDead());
	TestFalse(TEXT("Ally kill does NOT count as player kill"), Small->WasKilledByPlayer());

	Big->TakeDamage(9999.f, FDamageEvent(), Player ? Player->GetController() : nullptr, Player);
	TestTrue(TEXT("Big flyer died to player"), Big->IsDead());
	TestTrue(TEXT("Player kill counts as player kill"), Big->WasKilledByPlayer());

	// The gate: whole, broken, whole again; once broken a giant walks in through it, the Great Hall and out into the court.
	{
		const FVector Origin = Castle->GetActorLocation();
		const FCollisionShape Ball = FCollisionShape::MakeSphere(60.f);
		auto GateBlocked = [&]()
		{
			FHitResult Hit;
			return Test.World->SweepSingleByChannel(Hit, Origin + FVector(-4460.f, 0.f, 200.f), Origin + FVector(-3800.f, 0.f, 200.f), FQuat::Identity, ECC_Pawn, Ball);
		};
		TestTrue(TEXT("gate shut"), GateBlocked() && !Castle->IsCastleGateBroken());
		Castle->BreakCastleGate();
		TestTrue(TEXT("gate broken: the way is open"), !GateBlocked() && Castle->IsCastleGateBroken());
		Castle->SetCastleGateBroken(false);
		TestTrue(TEXT("a new game has it whole again"), GateBlocked());
		Castle->SetCastleGateBroken(true);
		TestFalse(TEXT("a later day starts with it broken"), GateBlocked());

		const float Scale = CastleSurvivalRules::GiantHeightMetres * 100.f / AEnemyCreature::HeightCm;
		const struct { float AllyY; bool bWedged; } Runs[] = { { 1200.f, false }, { -1200.f, false }, { 0.f, false }, { 0.f, true } };
		for (const auto& Run : Runs)
		{
			const float AllyY = Run.AllyY;
			if (Ally)
			{
				Ally->Destroy();
				Ally = nullptr;
			}
			if (Gunner)
			{
				Gunner->Destroy();
			}
			// Someone to go for in the courtyard, tough enough to last.
			Gunner = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Origin + FVector(-1600.f, AllyY, 200.f), FRotator::ZeroRotator);
			Gunner->SetCastleAlly(true, 1.e6f);
			// Wedged: he ran past his turn into the middle portal, against the pier beside it (he used to stay stuck there).
			const FVector2D XY = Run.bWedged ? FVector2D(-28.1f, 2.1f) : CastleSurvivalRules::GiantBrokenGateSpotXY();
			const FVector At = Origin + FVector(XY.X * 100.f, XY.Y * 100.f, CastleLayout::GroundZ * 100.f + 90.f * Scale + 15.f);
			TestFalse(TEXT("the giant's spot beside the gateway is free"), Test.World->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(36.f * Scale, 90.f * Scale)));
			AEnemyCreature* Giant = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FRotator::ZeroRotator, At));
			Giant->SetKind(EEnemyKind::Giant, CastleSurvivalRules::GiantHeightMetres);
			Giant->FinishSpawning(FTransform(FRotator::ZeroRotator, At));
			float InCourtAt = -1.f;
			FString Path;
			for (int32 i = 0; i < 60 * 15 && InCourtAt < 0.f; ++i)
			{
				++GFrameCounter;
				Test.World->Tick(LEVELTICK_All, 1.f / 60.f);
				const FVector P = (Giant->GetActorLocation() - Origin) / 100.f;
				if (i % 30 == 0)
				{
					Path += FString::Printf(TEXT("(%.1f %.1f %.1f) "), P.X, P.Y, P.Z);
				}
				InCourtAt = P.X > CastleLayout::KeepFrontX + 1.f ? i / 60.f : -1.f;
			}
			TestTrue(FString::Printf(TEXT("giant came through the broken gate into the courtyard in %.1f s (ally at y %.0f): %s"), InCourtAt, AllyY, *Path),
				InCourtAt > 0.f && InCourtAt < 8.f);
			Giant->Destroy();
		}

		// Day 9's boss brute comes the same way, bent low under the gate's arch, and stands up straight in the courtyard.
		for (const float AllyY : { 1200.f, -1200.f, 0.f })
		{
			namespace B = CastleSurvivalRules::BossBrute;
			if (Gunner)
			{
				Gunner->Destroy();
			}
			Gunner = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Origin + FVector(-1200.f, AllyY, 200.f), FRotator::ZeroRotator);
			Gunner->SetCastleAlly(true, 1.e6f);
			const FVector2D XY = CastleSurvivalRules::GiantBrokenGateSpotXY();
			const FVector At = Origin + FVector(XY.X * 100.f, XY.Y * 100.f, CastleLayout::GroundZ * 100.f + 90.f * B::Scale + 15.f);
			TestFalse(TEXT("the brute's spot beside the gateway is free"), Test.World->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(36.f * B::Scale, 90.f * B::Scale)));
			AEnemyCreature* Boss = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FRotator::ZeroRotator, At));
			Boss->MakeCastleBossBrute();
			Boss->FinishSpawning(FTransform(FRotator::ZeroRotator, At));
			float InCourtAt = -1.f, UprightAt = -1.f;
			bool bStooped = false;
			FString Path;
			for (int32 i = 0; i < 60 * 25 && UprightAt < 0.f; ++i)
			{
				++GFrameCounter;
				Test.World->Tick(LEVELTICK_All, 1.f / 60.f);
				const FVector P = (Boss->GetActorLocation() - Origin) / 100.f;
				if (i % 30 == 0)
				{
					Path += FString::Printf(TEXT("(%.1f %.1f %.1f) "), P.X, P.Y, P.Z);
				}
				bStooped |= Boss->IsStooping();
				InCourtAt = InCourtAt < 0.f && P.X > CastleLayout::KeepFrontX + 1.f ? i / 60.f : InCourtAt;
				UprightAt = InCourtAt > 0.f && !Boss->IsStooping() && Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() > 89.f * B::Scale ? i / 60.f : -1.f;
			}
			TestTrue(FString::Printf(TEXT("boss brute came in through the gate, stooping, in %.1f s, upright at %.1f s (ally at y %.0f): %s"), InCourtAt, UprightAt, AllyY, *Path),
				bStooped && InCourtAt > 0.f && InCourtAt < 14.f && UprightAt > 0.f);
			Boss->Destroy();
		}

		// No big stones in the castle: a hurt giant rips a rock out of the ground and hits the ally with it from afar.
		if (Gunner)
		{
			Gunner->Destroy();
		}
		Gunner = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Origin + FVector(-1600.f, 1200.f, 200.f), FRotator::ZeroRotator);
		Gunner->SetCastleAlly(true, 1.e6f);
		Gunner->GetCharacterMovement()->DisableMovement(); // (whoever keeps running can dodge it)
		const FVector At = Origin + FVector(-1600.f, -1200.f, CastleLayout::GroundZ * 100.f + 90.f * Scale + 40.f);
		AEnemyCreature* Giant = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FRotator(0.f, 90.f, 0.f), At));
		Giant->SetKind(EEnemyKind::Giant, CastleSurvivalRules::GiantHeightMetres);
		Giant->FinishSpawning(FTransform(FRotator(0.f, 90.f, 0.f), At));
		UGameplayStatics::ApplyDamage(Giant, Giant->GetHealth() * 0.6f, nullptr, nullptr, UDamageType::StaticClass());
		float HeldAt = -1.f, FlewAt = -1.f, HitAt = -1.f, HitFrom = 0.f;
		float StartZ = 0.f;
		FString Flight; // rock > ally, metres
		for (int32 i = 0; i < 60 * 6 && HitAt < 0.f; ++i)
		{
			++GFrameCounter;
			const float Before = Gunner->GetHealth();
			Test.World->Tick(LEVELTICK_All, 1.f / 60.f);
			HeldAt = HeldAt < 0.f && Giant->IsHoldingStone() ? i / 60.f : HeldAt;
			const bool bFlying = bool(TActorIterator<AGiantStone>(Test.World));
			FlewAt = FlewAt < 0.f && bFlying ? i / 60.f : FlewAt;
			if (TActorIterator<AGiantStone> It(Test.World); It && i % 4 == 0)
			{
				StartZ = Flight.IsEmpty() ? (It->GetActorLocation() - Origin).Z / 100.f : StartZ; // from his hands, not his knees
				Flight += FString::Printf(TEXT("(%s > %s) "), *((It->GetActorLocation() - Origin) / 100.f).ToCompactString(), *((Gunner->GetActorLocation() - Origin) / 100.f).ToCompactString());
			}
			if (Gunner->GetHealth() < Before - 1.f)
			{
				HitAt = i / 60.f;
				HitFrom = FVector::Dist2D(Giant->GetActorLocation(), Gunner->GetActorLocation()) / 100.f;
			}
		}
		TestTrue(FString::Printf(TEXT("hurt giant threw a rock: held at %.1f s, flew at %.1f s, hit at %.1f s from %.1f m; %s"), HeldAt, FlewAt, HitAt, HitFrom, *Flight),
			HeldAt >= 0.f && FlewAt > HeldAt && HitAt > FlewAt && HitFrom > 7.f && StartZ > 3.f);
		Giant->Destroy();
	}

	Castle->Destroy();
	return true;
}

#endif
