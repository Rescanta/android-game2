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
#include "Enemy/SnakeMotion.h"
#include "Enemy/TreeEnemy.h"
#include "Player/FPSCharacter.h"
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

	// In no level but the user's list: 20 twisted trees on mission 6, a golden anaconda there and two on mission 12.
	for (const EEnemyKind K : { EEnemyKind::Slime, EEnemyKind::Anaconda, EEnemyKind::Mosquito, EEnemyKind::Sentinel })
	{
		for (int32 Level = 1; Level <= LevelPlans::MaxLakeDays; ++Level)
		{
			const int32 Want = K == EEnemyKind::Sentinel ? (Level == 6 ? 20 : 0) : K == EEnemyKind::Anaconda ? (Level == 6 ? 1 : Level == 12 ? 2 : 0) : 0;
			TestEqual(FString::Printf(TEXT("level %d: %s"), Level, SpawnRules::Spec(K).Name), LevelPlans::Make(Level).CountOf(K), Want);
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

	// Mosquito wings beat within their range, droop when dead, and latch/drain deals 10 sting + 25/s blood suck.
	for (float T = 0.f; T < 1.f; T += 0.013f)
	{
		TestTrue(TEXT("wing beat in range"), FMath::Abs(MosquitoRules::WingAngle(T, true)) <= MosquitoRules::WingBeatDeg + 0.01f);
	}
	TestTrue(TEXT("wings droop when dead"), MosquitoRules::WingAngle(0.3f, false) < 0.f);
	TestTrue(TEXT("mosquitoes fly low enough to be shot"), MosquitoRules::MaxFlyMetres <= 6.f && MosquitoRules::MinFlyMetres >= 2.f);
	TestEqual(TEXT("mosquito initial sting 10 HP"), MosquitoRules::InitialStingDamage, 10.f);
	TestEqual(TEXT("mosquito drain 25 HP/s"), MosquitoRules::DrainPerSecond, 25.f);
	{
		MosquitoRules::FMosquitoDrain Drain;
		float Total1s = 0.f;
		for (int32 i = 0; i < 20; ++i)
		{
			Total1s += Drain.Tick(0.05f);
		}
		TestNearlyEqual(TEXT("mosquito drains 25 HP in 1 second"), Total1s, 25.f, 0.01f);
		float Total2s = Total1s;
		for (int32 i = 0; i < 20; ++i)
		{
			Total2s += Drain.Tick(0.05f);
		}
		TestNearlyEqual(TEXT("mosquito drains 50 HP in 2 seconds"), Total2s, 50.f, 0.01f);
	}

	// Anaconda serpentine motion: head stays steady, mid-body sweeps wide S-curves, neck rears high, U-turn never flips.
	TestNearlyEqual(TEXT("head tip has no lateral whip"), SnakeMotion::LateralEnvelope(0.f), 0.f, 0.001f);
	TestTrue(TEXT("mid-body has full S-wave envelope"), SnakeMotion::LateralEnvelope(0.45f) > 0.95f);
	TestTrue(TEXT("tail tapers wave"), SnakeMotion::LateralEnvelope(1.f) < 0.6f);
	{
		float MaxAbs = 0.f;
		for (int32 i = 0; i <= 40; ++i)
		{
			MaxAbs = FMath::Max(MaxAbs, FMath::Abs(SnakeMotion::LateralWaveCm(i / 40.f, 1600.f, 0.f, 1.f)));
		}
		TestTrue(TEXT("16 m anaconda sweeps > 90 cm S-curves"), MaxAbs > 90.f);
		TestEqual(TEXT("dead anaconda stops waving"), SnakeMotion::LateralWaveCm(0.4f, 1600.f, 1.f, 0.f), 0.f);
		TestTrue(TEXT("rearing neck lifts head high"), SnakeMotion::NeckLiftCm(0.f, 44.f, 165.f, 0.f) > 190.f);
		TestNearlyEqual(TEXT("rear body stays grounded"), SnakeMotion::NeckLiftCm(0.5f, 44.f, 165.f, 0.f), 0.f, 0.01f);

		// 180-degree U-turn spine: cumulative orientation must keep belly down (+Z up), never twist upside-down.
		TArray<FVector> UTurn;
		for (int32 i = 0; i < 20; ++i)
		{
			const float Ang = UE_PI * float(i) / 19.f;
			UTurn.Add(FVector(-FMath::Sin(Ang) * 300.f, (1.f - FMath::Cos(Ang)) * 300.f, 0.f));
		}
		TArray<FQuat> Deltas;
		SnakeMotion::SolveBoneRotations(UTurn, Deltas, 0.f);
		TestEqual(TEXT("delta per bone"), Deltas.Num(), UTurn.Num());
		FQuat Cum = FQuat::Identity;
		for (int32 i = 0; i < Deltas.Num(); ++i)
		{
			Cum = (Cum * Deltas[i]).GetNormalized();
			const FVector Up = Cum.RotateVector(FVector::UpVector);
			TestTrue(FString::Printf(TEXT("bone %d stays belly-down through U-turn"), i), Up.Z > 0.9f);
		}
	}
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
		{ TEXT("Anaconda"), { TEXT("Root"), TEXT("B01"), TEXT("B35"), TEXT("Front") } },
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

	// Mosquito: flies, its model, latches onto player (-10 sting, -25/s drain, follows player), unlatches & falls when killed.
	AMosquitoEnemy* Mosquito = Spawn<AMosquitoEnemy>(W, At, [](AMosquitoEnemy* M) { M->SetFlyHeight(4.f); });
	AFPSCharacter* Victim = Spawn<AFPSCharacter>(W, FTransform(FRotator::ZeroRotator, FVector(120.f, 0.f, 400.f)), [](AFPSCharacter*) {});
	if (TestNotNull(TEXT("mosquito spawned"), Mosquito) && TestNotNull(TEXT("victim spawned"), Victim))
	{
		TestTrue(TEXT("mosquito wears the model"), Mosquito->UsesModel());
		TestEqual(TEXT("mosquito flies"), Mosquito->GetCharacterMovement()->MovementMode.GetValue(), MOVE_Flying);
		TestNearlyEqual(TEXT("mosquito height"), Mosquito->GetFlyHeightCm(), 400.f, 1.f);
		for (int32 i = 0; i < 10; ++i)
		{
			Mosquito->Tick(0.05f);
		}
		const float Hp0 = Victim->GetHealth();
		Mosquito->LatchOnto(Victim);
		TestTrue(TEXT("mosquito latched onto victim"), Mosquito->IsLatched());
		TestNearlyEqual(TEXT("initial sting deals 10 HP"), Hp0 - Victim->GetHealth(), MosquitoRules::InitialStingDamage, 0.1f);
		// Move the player far away: the mosquito stays glued to them and drains 25 HP over 1 second.
		const FVector MovedPos(620.f, 300.f, 400.f);
		Victim->SetActorLocation(MovedPos);
		for (int32 i = 0; i < 20; ++i)
		{
			Mosquito->Tick(0.05f);
		}
		TestTrue(TEXT("mosquito stays glued to moving victim"), FVector::Dist2D(Mosquito->GetActorLocation(), MovedPos) < MosquitoRules::LatchDistanceCm + 10.f);
		TestNearlyEqual(TEXT("1 s latched drains 25 HP (+10 sting = 35 total)"), Hp0 - Victim->GetHealth(), 35.f, 0.2f);
		// Non-lethal hit does not shake it off.
		Mosquito->TakeDamage(10.f, FDamageEvent(), nullptr, nullptr);
		TestTrue(TEXT("mosquito stays latched until killed"), Mosquito->IsLatched());
		// Killing it detaches and drops the corpse.
		const float Z0 = Mosquito->GetActorLocation().Z;
		Mosquito->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
		Mosquito->Tick(0.05f);
		TestFalse(TEXT("dead mosquito unlatches"), Mosquito->IsLatched());
		TestTrue(TEXT("dead mosquito drops"), Mosquito->IsDead() && Mosquito->IsCorpseFalling());
		for (int32 i = 0; i < 5; ++i)
		{
			Mosquito->Tick(0.1f);
		}
		TestTrue(TEXT("dead mosquito falls"), Mosquito->GetActorLocation().Z < Z0 - 50.f);
	}

	// Anaconda: the snake's brain with the 36-bone model laid along its serpentine body, thicker cross-section, and roar.
	ASnakeEnemy* Anaconda = Spawn<ASnakeEnemy>(W, At, [](ASnakeEnemy* S) { S->MakeAnaconda(); });
	if (TestNotNull(TEXT("anaconda spawned"), Anaconda))
	{
		TestEqual(TEXT("anaconda kind"), Anaconda->GetKind(), EEnemyKind::Anaconda);
		TestTrue(TEXT("anaconda wears the model"), Anaconda->UsesModel());
		TestEqual(TEXT("anaconda bone chain"), Anaconda->NumModelBones(), 36);
		TestNearlyEqual(TEXT("anaconda 16 m"), Anaconda->GetLengthCm(), 1600.f, 1.f);
		TestTrue(TEXT("anaconda thickened radius"), ASnakeEnemy::AnacondaRadius(1600.f) > 70.f);
		TestTrue(TEXT("thick capsule stays well inside lunge reach"),
			Anaconda->GetCapsuleComponent()->GetScaledCapsuleRadius() + 34.f < Anaconda->GetBrain().LungeRange() * 0.5f);
		TestEqual(TEXT("anaconda bites for 130"), ASnakeEnemy::AnacondaBiteDamage, 130.f);
		TestTrue(TEXT("anaconda keeps its segment hitboxes"), Anaconda->NumSegments() >= 12);
		APlayerController* PC = W->SpawnActor<APlayerController>();
		if (PC && Victim)
		{
			PC->Possess(Victim);
		}
		for (int32 i = 0; i < 10; ++i)
		{
			Anaconda->Tick(0.05f);
		}
		TestTrue(TEXT("anaconda roars on spotting the player"), Anaconda->GetAnacondaRoar().bSpotted);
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
