#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/MeshyModel.h"
#include "Enemy/MosquitoEnemy.h"
#include "Enemy/SlimeEnemy.h"
#include "Enemy/SnakeEnemy.h"
#include "Enemy/TreeEnemy.h"
#include "Game/LevelPlan.h"
#include "Game/SpawnRules.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace MeshyEnemyTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FWorld
	{
		UWorld* World = nullptr;
		FWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("MeshyEnemyTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
		}
		~FWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	template <typename T>
	T* Spawn(UWorld* W, const FTransform& At, TFunctionRef<void(T*)> Setup)
	{
		T* A = W->SpawnActorDeferred<T>(T::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (A)
		{
			Setup(A);
			A->FinishSpawning(At);
			if (!A->HasActorBegunPlay())
			{
				A->DispatchBeginPlay(); // the throwaway world has no game mode to start play
			}
		}
		return A;
	}

	int32 CountSlimes(UWorld* W, int32 Generation)
	{
		int32 N = 0;
		for (TActorIterator<ASlimeEnemy> It(W); It; ++It)
		{
			N += !It->IsDead() && It->GetGeneration() == Generation ? 1 : 0;
		}
		return N;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeshyEnemyRulesTest, "AndroidGame2.Enemy.MeshyRules", MeshyEnemyTestsLocal::Flags)
bool FMeshyEnemyRulesTest::RunTest(const FString& Parameters)
{
	// The giant's club kills the player in one hit whatever their health; allies only take the base damage.
	for (const float Hp : { 1.f, 240.f, 500.f, 5000.f })
	{
		TestTrue(FString::Printf(TEXT("club one-shots a player with %.0f health"), Hp), AEnemyCreature::ClubHitDamage(55.f, Hp) > Hp);
	}
	TestEqual(TEXT("club on an ally: base damage"), AEnemyCreature::ClubHitDamage(55.f, -1.f), 55.f);

	// Not in any level yet: the level plans never ask for them.
	for (const EEnemyKind K : { EEnemyKind::Slime, EEnemyKind::Anaconda, EEnemyKind::Mosquito, EEnemyKind::Sentinel })
	{
		for (int32 Day = 1; Day <= 12; ++Day)
		{
			TestFalse(FString::Printf(TEXT("%s not on day %d"), SpawnRules::Spec(K).Name, Day), SpawnRules::AppearsOn(K, Day));
		}
		for (int32 Level = 1; Level <= 15; ++Level)
		{
			for (const FWave& W : LevelPlans::Make(Level).Waves)
			{
				for (const FSpawnUnit& U : W.Units)
				{
					TestTrue(FString::Printf(TEXT("level %d has no %s"), Level, SpawnRules::Spec(K).Name), U.Kind != K && U.Passenger != K);
				}
			}
		}
	}

	// Slime: a big one splits into 3 small ones, 120 degrees apart; small ones don't split again.
	TestTrue(TEXT("big slime splits"), SlimeRules::Splits(0));
	TestFalse(TEXT("small slime doesn't split"), SlimeRules::Splits(1));
	TestEqual(TEXT("into 3"), SlimeRules::SplitCount, 3);
	TestTrue(TEXT("small ones are smaller"), SlimeRules::WidthCm(1) < SlimeRules::WidthCm(0) * 0.7f);
	TestTrue(TEXT("small ones are weaker"), SlimeRules::Health(1) < SlimeRules::Health(0) && SlimeRules::BiteDamage(1) < SlimeRules::BiteDamage(0));
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector2D A = SlimeRules::SplitDir(i, 30.f), B = SlimeRules::SplitDir((i + 1) % 3, 30.f);
		TestNearlyEqual(TEXT("split directions 120 degrees apart"), float(FVector2D::DotProduct(A, B)), -0.5f, 0.01f);
	}
	// The hop: on the ground while squashing and landing, up in between (highest half way).
	TestEqual(TEXT("on the ground at the start"), SlimeRules::HopHeight(0.f), 0.f);
	TestEqual(TEXT("squash phase"), SlimeRules::PhaseAt(0.1f), SlimeRules::EPhase::Squash);
	TestEqual(TEXT("air phase"), SlimeRules::PhaseAt(SlimeRules::SquashS + 0.1f), SlimeRules::EPhase::Air);
	TestEqual(TEXT("land phase"), SlimeRules::PhaseAt(SlimeRules::SquashS + SlimeRules::AirS + 0.05f), SlimeRules::EPhase::Land);
	TestNearlyEqual(TEXT("peak half way through the air"), SlimeRules::HopHeight(SlimeRules::SquashS + SlimeRules::AirS * 0.5f), 1.f, 0.001f);
	TestEqual(TEXT("down again when landing"), SlimeRules::HopHeight(SlimeRules::SquashS + SlimeRules::AirS + 0.05f), 0.f);
	TestTrue(TEXT("squashed before the jump"), SlimeRules::Stretch(SlimeRules::SquashS * 0.5f) < 0.8f);
	TestTrue(TEXT("stretched taking off"), SlimeRules::Stretch(SlimeRules::SquashS + SlimeRules::AirS * 0.3f) > 1.1f);
	TestTrue(TEXT("splat on landing"), SlimeRules::Stretch(SlimeRules::SquashS + SlimeRules::AirS + SlimeRules::LandS * 0.5f) < 0.75f);
	TestNearlyEqual(TEXT("cycle repeats"), SlimeRules::HopHeight(SlimeRules::CycleS + SlimeRules::SquashS + SlimeRules::AirS * 0.5f), 1.f, 0.001f);

	// Mosquito wings beat within their range and droop when it is dead.
	for (float T = 0.f; T < 1.f; T += 0.013f)
	{
		TestTrue(TEXT("wing beat in range"), FMath::Abs(MosquitoRules::WingAngle(T, true)) <= MosquitoRules::WingBeatDeg + 0.01f);
	}
	TestTrue(TEXT("wings droop when dead"), MosquitoRules::WingAngle(0.3f, false) < 0.f);
	TestTrue(TEXT("mosquitoes fly low enough to be shot"), MosquitoRules::MaxFlyMetres <= 6.f && MosquitoRules::MinFlyMetres >= 2.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeshyEnemyModelsTest, "AndroidGame2.Enemy.MeshyModels", MeshyEnemyTestsLocal::Flags)
bool FMeshyEnemyModelsTest::RunTest(const FString& Parameters)
{
	using namespace MeshyEnemyTestsLocal;
	// Imported by tools/build-models.sh (rigged from code by tools/art/meshy_rig.py), each with a Root -> Front.
	struct FRig
	{
		const TCHAR* Key;
		TArray<const TCHAR*> Value;
	};
	const FRig Rigs[] = {
		{ TEXT("Slime"), { TEXT("Root"), TEXT("Top"), TEXT("Front") } },
		{ TEXT("Mosquito"), { TEXT("Root"), TEXT("Head"), TEXT("Abdomen"), TEXT("WingL"), TEXT("WingR"), TEXT("Front") } },
		{ TEXT("Anaconda"), { TEXT("Root"), TEXT("B01"), TEXT("B23"), TEXT("Front") } },
		{ TEXT("Sentinel"), { TEXT("Root"), TEXT("Hips"), TEXT("LegL"), TEXT("LegR"), TEXT("Trunk"), TEXT("Crown"), TEXT("BranchL"), TEXT("BranchR"), TEXT("Front") } },
	};
	for (const auto& Rig : Rigs)
	{
		const USkeletalMesh* Mesh = MeshyModel::Load(Rig.Key);
		if (!TestNotNull(FString::Printf(TEXT("SK_%s imported"), Rig.Key), Mesh))
		{
			continue;
		}
		for (const TCHAR* Bone : Rig.Value)
		{
			TestTrue(FString::Printf(TEXT("%s has bone %s"), Rig.Key, Bone), Mesh->GetRefSkeleton().FindBoneIndex(Bone) != INDEX_NONE);
		}
		const FVector Fwd = FRotator(0.f, MeshyModel::ForwardYaw(Mesh), 0.f).RotateVector(MeshyModel::BindLocation(Mesh, TEXT("Front")) - MeshyModel::BindLocation(Mesh, TEXT("Root")));
		TestTrue(FString::Printf(TEXT("%s turned to face +X"), Rig.Key), Fwd.GetSafeNormal2D().X > 0.99f);
	}

	FWorld Test;
	UWorld* W = Test.World;
	const FTransform At(FRotator::ZeroRotator, FVector(0, 0, 400.f));

	// Slime: its model, a face to shoot; killed, a big one bursts into 3 small ones, which don't split again.
	ASlimeEnemy* Slime = Spawn<ASlimeEnemy>(W, At, [](ASlimeEnemy* S) { S->SetGeneration(0); });
	if (TestNotNull(TEXT("slime spawned"), Slime))
	{
		TestEqual(TEXT("slime kind"), Slime->GetKind(), EEnemyKind::Slime);
		TestTrue(TEXT("slime wears the model"), Slime->UsesModel());
		TestEqual(TEXT("big slime health"), Slime->GetHealth(), SlimeRules::Health(0));
		for (int32 i = 0; i < 20; ++i)
		{
			Slime->Tick(0.05f);
		}
		Slime->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
		TestTrue(TEXT("big slime dead"), Slime->IsDead());
		TestEqual(TEXT("3 small slimes burst out"), CountSlimes(W, 1), 3);
		TArray<ASlimeEnemy*> Small;
		for (TActorIterator<ASlimeEnemy> It(W); It; ++It)
		{
			if (It->GetGeneration() == 1)
			{
				Small.Add(*It);
			}
		}
		for (ASlimeEnemy* S : Small)
		{
			TestEqual(TEXT("small slime health"), S->GetHealth(), SlimeRules::Health(1));
			TestFalse(TEXT("small slimes aren't part of a level's count"), S->bCountsForLevel);
			S->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
		}
		TestEqual(TEXT("no more slimes after the small ones die"), CountSlimes(W, 1) + CountSlimes(W, 0), 0);
		int32 All = 0;
		for (TActorIterator<ASlimeEnemy> It(W); It; ++It)
		{
			++All;
		}
		TestEqual(TEXT("small ones didn't split again"), All, 4);
	}

	// Mosquito: flies, its model, falls when killed.
	AMosquitoEnemy* Mosquito = Spawn<AMosquitoEnemy>(W, At, [](AMosquitoEnemy* M) { M->SetFlyHeight(4.f); });
	if (TestNotNull(TEXT("mosquito spawned"), Mosquito))
	{
		TestTrue(TEXT("mosquito wears the model"), Mosquito->UsesModel());
		TestEqual(TEXT("mosquito flies"), Mosquito->GetCharacterMovement()->MovementMode.GetValue(), MOVE_Flying);
		TestNearlyEqual(TEXT("mosquito height"), Mosquito->GetFlyHeightCm(), 400.f, 1.f);
		for (int32 i = 0; i < 10; ++i)
		{
			Mosquito->Tick(0.05f);
		}
		const float Z0 = Mosquito->GetActorLocation().Z;
		Mosquito->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
		TestTrue(TEXT("dead mosquito drops"), Mosquito->IsDead() && Mosquito->IsCorpseFalling());
		for (int32 i = 0; i < 5; ++i)
		{
			Mosquito->Tick(0.1f);
		}
		TestTrue(TEXT("dead mosquito falls"), Mosquito->GetActorLocation().Z < Z0 - 50.f);
	}

	// Anaconda: the snake's brain with the model's bones laid along its body.
	ASnakeEnemy* Anaconda = Spawn<ASnakeEnemy>(W, At, [](ASnakeEnemy* S) { S->MakeAnaconda(); });
	if (TestNotNull(TEXT("anaconda spawned"), Anaconda))
	{
		TestEqual(TEXT("anaconda kind"), Anaconda->GetKind(), EEnemyKind::Anaconda);
		TestTrue(TEXT("anaconda wears the model"), Anaconda->UsesModel());
		TestEqual(TEXT("anaconda bone chain"), Anaconda->NumModelBones(), 24);
		TestNearlyEqual(TEXT("anaconda 16 m"), Anaconda->GetLengthCm(), 1600.f, 1.f);
		TestEqual(TEXT("anaconda bites for 130"), ASnakeEnemy::AnacondaBiteDamage, 130.f);
		TestTrue(TEXT("anaconda keeps its segment hitboxes"), Anaconda->NumSegments() >= 12);
		for (int32 i = 0; i < 10; ++i)
		{
			Anaconda->Tick(0.05f);
		}
	}

	// Twisted tree: the walking tree's brain with the model.
	ATreeEnemy* Tree = Spawn<ATreeEnemy>(W, At, [](ATreeEnemy* T) { T->MakeSentinel(); });
	if (TestNotNull(TEXT("twisted tree spawned"), Tree))
	{
		TestEqual(TEXT("twisted tree kind"), Tree->GetKind(), EEnemyKind::Sentinel);
		TestTrue(TEXT("twisted tree wears the model"), Tree->UsesModel());
		TestEqual(TEXT("twisted tree health"), Tree->GetHealth(), ATreeEnemy::SentinelHealth);
		TestNearlyEqual(TEXT("twisted tree capsule as tall as it"), Tree->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 2.f, ATreeEnemy::SentinelHeightCm, 1.f);
		for (int32 i = 0; i < 10; ++i)
		{
			Tree->Tick(0.05f);
		}
	}

	// The old primitive walking tree stays its own enemy next to the twisted tree.
	ATreeEnemy* OldTree = Spawn<ATreeEnemy>(W, At, [](ATreeEnemy*) {});
	if (TestNotNull(TEXT("walking tree spawned"), OldTree))
	{
		TestEqual(TEXT("walking tree kind"), OldTree->GetKind(), EEnemyKind::Tree);
		TestFalse(TEXT("walking tree keeps its primitive body"), OldTree->UsesModel());
		TestEqual(TEXT("walking tree health"), OldTree->GetHealth(), ATreeEnemy::MaxHealthValue);
	}
	return true;
}

#endif
