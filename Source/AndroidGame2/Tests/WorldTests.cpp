#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "World/LakeWorld.h"

namespace
{
	/** A throwaway game world (IsGameWorld() == true) so ALakeWorld builds itself like in the real game. */
	struct FTestGameWorld
	{
		UWorld* World = nullptr;
		FTestGameWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LakeTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FTestGameWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLakeGroundCollisionTest, "AndroidGame2.Lake.GroundCollision",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLakeGroundCollisionTest::RunTest(const FString& Parameters)
{
	FTestGameWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("Lake world spawned"), Lake))
	{
		return false;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	// Let the physics scene pick up the new bodies, as a few game frames would.
	for (int32 i = 0; i < 3; ++i)
	{
		Test.World->Tick(LEVELTICK_All, 1.f / 30.f);
	}
	const FVector2D Points[] = { T.PlayerSpawnXY(), T.ShorePoint(UE_HALF_PI) + FVector2D(0.f, 15.f), FVector2D(0.f, 0.f) };
	for (const FVector2D& P : Points)
	{
		const FVector Top(P.X * 100.f, P.Y * 100.f, 5000.f);
		const FVector Bottom(P.X * 100.f, P.Y * 100.f, -5000.f);
		const float Expected = Lake->GetGroundZ(FVector2D(Top));

		FHitResult Hit;
		const bool bLine = Test.World->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_WorldStatic);
		TestTrue(FString::Printf(TEXT("Line trace hits the ground at %s"), *P.ToString()), bLine && Cast<UProceduralMeshComponent>(Hit.GetComponent()) != nullptr);
		if (bLine)
		{
			TestNearlyEqual(TEXT("Trace hits at the terrain height"), float(Hit.Location.Z), Expected, 60.f);
		}

		// What the character movement does: sweep a capsule down onto the ground.
		FHitResult Sweep;
		const bool bSweep = Test.World->SweepSingleByChannel(Sweep, Top, Bottom, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f));
		TestTrue(FString::Printf(TEXT("Capsule sweep lands on the ground at %s"), *P.ToString()), bSweep && Sweep.Location.Z > Expected);
	}

	// Phone performance budget: the dense forest is one mesh, not thousands of tree instances.
	TArray<UInstancedStaticMeshComponent*> ISMs;
	Lake->GetComponents(ISMs);
	// Close-up detail (grass, tree/forest-edge detail) is only drawn within ALakeWorld::NearDetailMetres, so it's
	// budgeted separately: it must have a cull distance of at most that.
	int32 Instances = 0;
	int32 NearInstances = 0;
	for (const UInstancedStaticMeshComponent* ISM : ISMs)
	{
		const bool bNearOnly = ISM->InstanceEndCullDistance > 0 && ISM->InstanceEndCullDistance <= ALakeWorld::NearDetailMetres * 100.f + 1.f;
		(bNearOnly ? NearInstances : Instances) += ISM->GetInstanceCount();
	}
	AddInfo(FString::Printf(TEXT("%d instances always drawn, %d close-up only"), Instances, NearInstances));
	TestTrue(TEXT("Instance count stays within the phone budget"), Instances < 5000);
	TestTrue(TEXT("There is close-up grass/detail"), NearInstances > 10000);
	Lake->Destroy();
	return true;
}

#endif
