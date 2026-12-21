#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "World/ChickenHut.h"
#include "World/ChickenHutRules.h"
#include "World/Fireplace.h"
#include "World/LakeTerrain.h"
#include "World/LakeWorld.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutRulesTest, "AndroidGame2.ChickenHut.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutRulesTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	// The legs reach the ground: toe bottoms at 0 (a little into it is fine).
	TestTrue(TEXT("Toes on the ground"), FMath::Abs(FootGroundZ()) < 0.05f);
	// Legs 2-3x as long as in the picture (~5.4 m there for this cabin): hip at 12 m.
	TestTrue(TEXT("Long legs"), HipHeight >= 10.8f && HipHeight <= 16.2f);
	// The stair: every step low enough for the player (MaxStepHeight 45 cm), the last level with the porch, not too
	// steep to walk (WalkableFloorAngle 50 deg).
	const float Rise = StepTopZ(0);
	TestTrue(TEXT("Steps the player can climb"), Rise < 0.4f);
	TestNearlyEqual(TEXT("Last step level with the porch"), StepTopZ(StairSteps - 1), FloorHeight, 0.001f);
	const float Tread = (StairFootX - StairTopX) / StairSteps;
	TestTrue(TEXT("Stair not too steep"), FMath::RadiansToDegrees(FMath::Atan2(Rise, Tread)) < 45.f);
	// Doorway wide enough for the player (capsule radius 34 cm).
	TestTrue(TEXT("Door wide enough"), DoorX1 - DoorX0 > 0.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutPlaceTest, "AndroidGame2.ChickenHut.Placement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutPlaceTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	const FLakeTerrain T;
	TestTrue(TEXT("Lake map has the hut"), T.HasHut());
	TestFalse(TEXT("Survival field has no hut"), FLakeTerrain::MakeArena(60.f).HasHut());
	TestFalse(TEXT("Castle has no hut"), FLakeTerrain::MakeCastle().HasHut());
	const FLakeTerrain::FFrame F = T.HutFrame();
	// Its front faces the lake.
	const FVector2D Front = F.ToWorld(0.f, 10.f);
	TestTrue(TEXT("Front towards the lake"), T.ShoreDistance(Front.X, Front.Y) < T.ShoreDistance(F.Origin.X, F.Origin.Y));
	// The whole cleared area (cabin, legs, stair) is on walkable dry land, clear of the boundary, and flat.
	const float Flat = T.Height(F.Origin.X, F.Origin.Y);
	bool bAllGood = true;
	for (float X = ClearX0; X <= ClearX1; X += 1.f)
	{
		for (float Y = ClearY0; Y <= ClearY1; Y += 1.f)
		{
			const FVector2D P = F.ToWorld(X, Y);
			const bool bOk = T.IsWalkable(P.X, P.Y) && T.ShoreDistance(P.X, P.Y) > 4.f && T.DistanceInsideBoundary(P.X, P.Y) > 3.f
				&& FMath::Abs(T.Height(P.X, P.Y) - Flat) < 0.01f && T.IsNearHut(P.X, P.Y, 0.01f);
			if (!bOk && bAllGood)
			{
				AddError(FString::Printf(TEXT("Hut ground not clear/flat at local (%.0f, %.0f): walkable %d, shore %.1f m, boundary %.1f m, height %.2f vs %.2f, near %d"),
					X, Y, T.IsWalkable(P.X, P.Y), T.ShoreDistance(P.X, P.Y), T.DistanceInsideBoundary(P.X, P.Y), T.Height(P.X, P.Y), Flat, T.IsNearHut(P.X, P.Y, 0.01f)));
			}
			bAllGood &= bOk;
		}
	}
	// Smooth edge: the flattening fades out (no cliff) and is gone past the margin.
	const FVector2D Edge = F.ToWorld(ClearX1 + FlattenMargin * 0.5f, 0.f);
	const FVector2D Outside = F.ToWorld(ClearX1 + FlattenMargin + 3.f, 0.f);
	TestTrue(TEXT("Gentle slope at the edge"), FMath::Abs(T.Height(Edge.X, Edge.Y) - Flat) < 1.5f);
	TestFalse(TEXT("Not near the hut far away"), T.IsNearHut(Outside.X, Outside.Y));
	// Nothing else stands there: big stones, the fires, the yard, the spawn.
	for (const FVector2D& S : T.BigStones())
	{
		TestFalse(TEXT("No big stone at the hut"), T.IsNearHut(S.X, S.Y, 3.f));
	}
	for (const FVector2D& Fire : T.FirePlaces())
	{
		TestFalse(TEXT("No fire at the hut"), T.IsNearHut(Fire.X, Fire.Y, 5.f));
	}
	const FVector2D Spawn = T.PlayerSpawnXY();
	TestTrue(TEXT("Far from the spawn"), FVector2D::Distance(Spawn, F.Origin) > 80.f);
	return true;
}

namespace
{
	struct FHutTestWorld
	{
		UWorld* World = nullptr;
		FHutTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HutTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FHutTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChickenHutWalkableTest, "AndroidGame2.ChickenHut.Walkable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FChickenHutWalkableTest::RunTest(const FString& Parameters)
{
	using namespace ChickenHutRules;
	FHutTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	AChickenHut* Hut = nullptr;
	for (TActorIterator<AChickenHut> It(Test.World); It; ++It)
	{
		Hut = *It;
	}
	if (!TestNotNull(TEXT("The hut stands on the Lake map"), Hut) || !TestTrue(TEXT("Hut model imported (tools/build-hut.sh)"), Hut->HasModel()))
	{
		return false;
	}
	const FLakeTerrain::FFrame F = Lake->GetTerrain().HutFrame();
	const FVector Base = Hut->GetActorLocation();
	auto At = [&](float X, float Y, float Z)
	{
		const FVector2D P = F.ToWorld(X, Y) * 100.f + FVector2D(Lake->GetActorLocation());
		return FVector(P.X, P.Y, Base.Z + Z * 100.f);
	};
	// Let the physics scene pick up the new bodies, as a few game frames would.
	FHitResult Probe;
	for (int32 i = 0; i < 300; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
		if (Test.World->LineTraceSingleByChannel(Probe, At(-0.5f, 0.f, 40.f), At(-0.5f, 0.f, -2.f), ECC_Visibility) && Probe.GetActor() == Hut)
		{
			break;
		}
		FPlatformProcess::Sleep(0.01f);
	}
	TestTrue(TEXT("The hut collides"), Probe.GetActor() == Hut);
	// What the character movement does: sweep the player's capsule down and see where it stands.
	auto StandZ = [&](float X, float Y, float FromZ, float& OutZ)
	{
		FHitResult Hit;
		const FCollisionShape Capsule = FCollisionShape::MakeCapsule(34.f, 90.f);
		const bool bHit = Test.World->SweepSingleByChannel(Hit, At(X, Y, FromZ), At(X, Y, -2.f), FQuat::Identity, ECC_Pawn, Capsule);
		OutZ = bHit ? float((Hit.Location.Z - 90.f - Base.Z) / 100.f) : -99.f;
		return bHit && Hit.bBlockingHit && Hit.ImpactNormal.Z > FMath::Cos(FMath::DegreesToRadians(50.f));
	};
	float Z = 0.f;
	// Inside: a capsule dropped from under the roof stands on the floor (walls and roof around it).
	TestTrue(TEXT("Floor inside"), StandZ(-0.5f, 0.f, FloorHeight + 2.f, Z) && FMath::Abs(Z - FloorHeight) < 0.1f);
	AddInfo(FString::Printf(TEXT("Inside floor at %.2f m"), Z));
	// The porch in front of the door and the doorway itself.
	TestTrue(TEXT("Porch"), StandZ((DoorX0 + DoorX1) * 0.5f, 3.6f, FloorHeight + 2.f, Z) && FMath::Abs(Z - FloorHeight) < 0.1f);
	// Up the stair: a few steps on the way, each one where it should be.
	const float Tread = (StairFootX - StairTopX) / StairSteps;
	const float MidY = (StairY0 + StairY1) * 0.5f;
	for (const int32 K : { 0, 10, 28, 45, StairSteps - 2 })
	{
		const float X = StairFootX - (K + 0.5f) * Tread;
		const bool bOn = StandZ(X, MidY, StepTopZ(K) + 2.5f, Z);
		TestTrue(FString::Printf(TEXT("Stand on step %d (at %.2f m, expected about %.2f)"), K, Z, StepTopZ(K)), bOn && FMath::Abs(Z - StepTopZ(K)) < 0.3f);
	}
	// The doorway is open: a capsule fits through at head height (a sweep from the porch into the room hits nothing).
	{
		FHitResult Hit;
		const FVector From = At((DoorX0 + DoorX1) * 0.5f, 3.4f, FloorHeight + 0.95f);
		const FVector To = At((DoorX0 + DoorX1) * 0.5f, 1.2f, FloorHeight + 0.95f);
		const bool bBlocked = Test.World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f));
		TestFalse(FString::Printf(TEXT("Doorway open (hit %s)"), *GetNameSafe(Hit.GetComponent())), bBlocked);
	}
	// And the walls block: a capsule walking out through the back wall stops.
	{
		FHitResult Hit;
		const bool bBlocked = Test.World->SweepSingleByChannel(Hit, At(0.f, 0.f, FloorHeight + 1.f), At(0.f, -5.f, FloorHeight + 1.f), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(34.f, 88.f));
		TestTrue(TEXT("Back wall blocks"), bBlocked);
	}
	return true;
}

#endif
