#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemy/CrocodileEnemy.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/MosquitoEnemy.h"
#include "Enemy/SlimeEnemy.h"
#include "Enemy/SnakeEnemy.h"
#include "Enemy/SpiderEnemy.h"
#include "Enemy/TreeEnemy.h"
#include "Game/GrandSurvivalRules.h"
#include "Game/Rewards.h"
#include "Player/FPSCharacter.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeadshotTest, "AndroidGame2.Enemy.Headshots", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHeadshotTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HeadshotTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	enum class EWho { Spear, Brute, Archer, Flyer, Giant, FireFlyer, BowGiant };
	const TPair<EWho, const TCHAR*> All[] = { { EWho::Spear, TEXT("spear") }, { EWho::Brute, TEXT("axe brute") }, { EWho::Archer, TEXT("archer") }, { EWho::Flyer, TEXT("flyer") },
		{ EWho::Giant, TEXT("giant") }, { EWho::FireFlyer, TEXT("fire breather") }, { EWho::BowGiant, TEXT("giant with bow") } };
	for (const TPair<EWho, const TCHAR*>& Who : All)
	{
		const FTransform T(FVector(0, 0, 1000.f));
		AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		switch (Who.Key)
		{
		case EWho::Brute: C->MakeCastleBossBrute(); break;
		case EWho::Archer: C->SetKind(EEnemyKind::Archer, 6.f); break;
		case EWho::Flyer: C->SetKind(EEnemyKind::Flyer, 6.f); break;
		case EWho::Giant: C->SetKind(EEnemyKind::Giant, 6.f); break;
		case EWho::FireFlyer: C->MakeFireFlyer(42); break;
		case EWho::BowGiant: C->MakeBowGiant(); break;
		default: C->SetKind(EEnemyKind::Spear, 6.f); break;
		}
		C->FinishSpawning(T);
		if (!C->HasActorBegunPlay())
		{
			C->DispatchBeginPlay();
		}
		USkeletalMeshComponent* Model = nullptr;
		for (UActorComponent* X : C->GetComponents())
		{
			USkeletalMeshComponent* M = Cast<USkeletalMeshComponent>(X);
			Model = M && M->GetSkeletalMeshAsset() ? M : Model;
		}
		const FString Name = Model ? Model->GetSkeletalMeshAsset()->GetName().RightChop(3) : FString();
		const FCreatureHead* Head = FCreatureHead::Find(Name);
		if (!TestNotNull(FString::Printf(TEXT("%s: the head of '%s' is known"), Who.Value, *Name), Head))
		{
			C->Destroy();
			continue;
		}

		// The ellipsoid is where the mesh has its head (a model imported anew may need new numbers).
		if (Name != TEXT("Grimwing")) // (its face hangs on the neck: told apart only in the Firewing, the same body)
		{
			USkeletalMesh* Mesh = Model->GetSkeletalMeshAsset();
			FAssetCompilingManager::Get().FinishAllCompilation();
			const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
			FBox Box(ForceInit);
			for (const FSkelMeshSection& Sec : Mesh->GetImportedModel()->LODModels[0].Sections)
			{
				for (const FSoftSkinVertex& V : Sec.SoftVertices)
				{
					float OnHead = 0.f, Sum = 0.f;
					for (int32 k = 0; k < Sec.MaxBoneInfluences; ++k)
					{
						Sum += V.InfluenceWeights[k];
						for (int32 i = Sec.BoneMap[V.InfluenceBones[k]]; i != INDEX_NONE; i = Ref.GetParentIndex(i))
						{
							OnHead += Ref.GetBoneName(i) == Head->Bone ? V.InfluenceWeights[k] : 0.f;
						}
					}
					if (OnHead > Sum * 0.5f)
					{
						Box += FVector(V.Position);
					}
				}
			}
			TestTrue(FString::Printf(TEXT("%s: the head measured in the mesh, middle %s, half %s"), Who.Value, *Box.GetCenter().ToCompactString(), *Box.GetExtent().ToCompactString()),
				Box.IsValid && Box.GetCenter().Equals(Head->Centre, 1.5) && Box.GetExtent().Equals(Head->Radii, 1.5));
		}

		// As modelled, then in the middle of a stride: shots at the head from all round are headshots, at the belly not.
		const float Size = float(Model->GetComponentScale().Z);
		for (const bool bMoving : { false, true })
		{
			if (bMoving)
			{
				Model->TickAnimation(0.27f, false);
				Model->RefreshBoneTransforms();
			}
			const FVector Middle = C->GetHeadCentre();
			const FVector Belly = Model->GetSocketLocation(TEXT("Hips"));
			TestTrue(TEXT("the head is over the hips"), Middle.Z > Belly.Z + 30.f * Size);
			for (int32 k = 0; k < 8; ++k)
			{
				const FVector Dir = FRotator(0.f, k * 45.f, 0.f).Vector();
				const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
				auto IsHeadshot = [&](const FVector& At, bool& bOutHit)
				{
					FHitResult Hit;
					bOutHit = World->LineTraceSingleByChannel(Hit, At - Dir * 3000.f, At + Dir * 3000.f, ECC_Visibility) && Hit.GetActor() == C;
					return bOutHit && C->IsHeadshot(Hit);
				};
				bool bHit = false;
				for (const FVector& Off : { FVector::ZeroVector, FVector(0, 0, 12.f), FVector(0, 0, -12.f), Side * 10.f, Side * -10.f })
				{
					const bool bHead = IsHeadshot(Middle + Off * Size, bHit);
					TestTrue(FString::Printf(TEXT("%s%s from %d deg, %s off the middle of the head: hit %d, headshot %d"), Who.Value, bMoving ? TEXT(" moving") : TEXT(""), k * 45, *Off.ToCompactString(), bHit, bHead), bHead);
				}
				TestFalse(FString::Printf(TEXT("%s%s from %d deg: the belly is no headshot"), Who.Value, bMoving ? TEXT(" moving") : TEXT(""), k * 45), IsHeadshot(Belly, bHit));
				TestTrue(TEXT("... but a hit"), bHit);
			}
		}

		// The player's own gun.
		AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), C->GetHeadCentre() + FVector(1500.f, 0, -66.f), FRotator(0.f, 180.f, 0.f), Params);
		if (!Player->HasActorBegunPlay())
		{
			Player->DispatchBeginPlay();
		}
		UCameraComponent* Camera = Player->FindComponentByClass<UCameraComponent>();
		auto Shoot = [&](const FVector& At)
		{
			Camera->SetWorldRotation((At - Camera->GetComponentLocation()).Rotation());
			const float Before = C->GetHealth();
			Player->FireForShots(EWeapon::Pistol);
			return Before - C->GetHealth();
		};
		const float Body = Shoot(Model->GetSocketLocation(TEXT("Hips")));
		const float Left = C->GetHealth();
		const float OnHead = Shoot(C->GetHeadCentre());
		TestTrue(FString::Printf(TEXT("%s: body shot %.0f, headshot %.0f"), Who.Value, Body, OnHead), Body > 0.f && FMath::IsNearlyEqual(OnHead, FMath::Min(Left, Body * Rewards::HeadshotMultiplier), 0.5f));
		TestEqual(TEXT("HEADSHOT! when it kills"), C->bKilledByHeadshot, C->IsDead());
		Player->Destroy();
		C->Destroy();
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

namespace HeadshotTestsLocal
{
	/** Where the skin of a posed 3D model is: as modelled and in the world. */
	struct FSkinPoint { FVector Bind, World; };
	TArray<FSkinPoint> SkinOf(USkeletalMeshComponent& Model)
	{
		USkeletalMesh* Mesh = Model.GetSkeletalMeshAsset();
		FAssetCompilingManager::Get().FinishAllCompilation();
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		TArray<FTransform> Skin; // bind pose -> world
		for (int32 b = 0; b < Ref.GetNum(); ++b)
		{
			FTransform Bind = FTransform::Identity;
			for (int32 i = b; i != INDEX_NONE; i = Ref.GetParentIndex(i))
			{
				Bind = Bind * Ref.GetRefBonePose()[i];
			}
			Skin.Add(Bind.Inverse() * Model.GetBoneTransform(b));
		}
		TArray<FSkinPoint> Out;
		for (const FSkelMeshSection& Sec : Mesh->GetImportedModel()->LODModels[0].Sections)
		{
			for (const FSoftSkinVertex& V : Sec.SoftVertices)
			{
				FVector P = FVector::ZeroVector;
				double Sum = 0.0;
				for (int32 k = 0; k < Sec.MaxBoneInfluences; ++k)
				{
					P += Skin[Sec.BoneMap[V.InfluenceBones[k]]].TransformPosition(FVector(V.Position)) * V.InfluenceWeights[k];
					Sum += V.InfluenceWeights[k];
				}
				Out.Add({ FVector(V.Position), P / FMath::Max(Sum, 1.0) });
			}
		}
		return Out;
	}

	USkeletalMeshComponent* ModelOf(const AActor& A)
	{
		USkeletalMeshComponent* Model = nullptr;
		for (UActorComponent* X : A.GetComponents())
		{
			USkeletalMeshComponent* M = Cast<USkeletalMeshComponent>(X);
			Model = M && M->GetSkeletalMeshAsset() ? M : Model;
		}
		return Model;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEveryHeadTest, "AndroidGame2.Enemy.EveryHead", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEveryHeadTest::RunTest(const FString& Parameters)
{
	// EVERY enemy of the game: shots at any place of the head one sees, from all round, are headshots.
	using namespace HeadshotTestsLocal;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("EveryHeadWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	const FTransform T(FVector(0, 0, 5000.f));
	auto Make = [&](UClass* Class, TFunctionRef<void(AEnemyBase*)> Setup)
	{
		AEnemyBase* E = World->SpawnActorDeferred<AEnemyBase>(Class, T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Setup(E);
		E->FinishSpawning(T);
		if (!E->HasActorBegunPlay())
		{
			E->DispatchBeginPlay();
		}
		if (USkeletalMeshComponent* Model = ModelOf(*E))
		{
			Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		return E;
	};
	auto Pose = [&](AEnemyBase* E, float Seconds)
	{
		for (float S = 0.f; S < Seconds; S += 0.02f)
		{
			E->Tick(0.02f);
		}
		if (USkeletalMeshComponent* Model = ModelOf(*E))
		{
			Model->TickAnimation(0.02f, false);
			Model->RefreshBoneTransforms();
			Model->UpdateKinematicBonesToAnim(Model->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, false);
		}
	};
	// Fires at the places, level and from a little above and below, from 12 sides (bFront: from the front half only).
	auto Shoot = [&](const TCHAR* Who, AEnemyBase* E, const TArray<FVector>& Head, bool bFront, float Least)
	{
		int32 Shots = 0, Heads = 0, Body = 0, Missed = 0;
		FString Sides;
		const int32 Step = FMath::Max(1, Head.Num() / 150);
		for (const float Pitch : { 0.f, -20.f, 15.f })
		{
			for (int32 k = 0; k < 12; ++k)
			{
				const float Yaw = k * 30.f;
				if (bFront && FMath::Abs(FRotator::NormalizeAxis(Yaw - 180.f)) > 65.f)
				{
					continue;
				}
				const FVector Dir = (E->GetActorRotation().Quaternion() * FRotator(Pitch, Yaw, 0.f).Quaternion()).GetForwardVector();
				int32 N = 0, H = 0;
				for (int32 i = 0; i < Head.Num(); i += Step)
				{
					FHitResult Hit;
					const bool bHit = AEnemyBase::TraceShot(World, Hit, Head[i] - Dir * 3000.f, Head[i] + Dir * 3000.f, FCollisionQueryParams::DefaultQueryParam) && Hit.GetActor() == E;
					const bool bHead = bHit && E->IsHeadshot(Hit);
					++N;
					H += bHead;
					Body += bHit && !bHead;
					Missed += !bHit;
				}
				Shots += N;
				Heads += H;
				Sides += Pitch == 0.f ? FString::Printf(TEXT(" %.0f:%d%%"), Yaw, N ? 100 * H / N : 0) : FString();
			}
		}
		const FString What = FString::Printf(TEXT("%s: %d shots at the head: %.1f%% headshots, %.1f%% on the body, %.1f%% fly through (level, 0 = from behind:%s)"), Who, Shots,
			100.f * Heads / FMath::Max(1, Shots), 100.f * Body / FMath::Max(1, Shots), 100.f * Missed / FMath::Max(1, Shots), *Sides);
		UE_LOG(LogTemp, Display, TEXT("EveryHead %s"), *What);
		TestTrue(What, Shots > 0 && Heads >= Shots * Least);
	};

	// The big 3D ones, in every shape they come in.
	const TPair<const TCHAR*, TFunction<void(AEnemyCreature*)>> Creatures[] = {
		{ TEXT("spear creature"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Spear); } },
		{ TEXT("brute"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Spear); C->SetVariant(EEnemyVariant::Brute); } },
		{ TEXT("runner"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Spear); C->SetVariant(EEnemyVariant::Runner); } },
		{ TEXT("archer"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Archer); } },
		{ TEXT("flyer"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Flyer); } },
		{ TEXT("fire breather"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Flyer); C->MakeFireFlyer(42); } },
		{ TEXT("giant 4 m"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Giant, 4.f); } },
		{ TEXT("giant 8 m"), [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Giant, 8.f); } },
		{ TEXT("bomber"), [](AEnemyCreature* C) { C->MakeGrandFoe(GrandSurvival::EFoe::Bomber, 0.f, 0); } },
		{ TEXT("thief"), [](AEnemyCreature* C) { C->MakeGrandFoe(GrandSurvival::EFoe::Thief, 0.f, 0); } },
		{ TEXT("giant with bow"), [](AEnemyCreature* C) { C->MakeBowGiant(); } },
		{ TEXT("brute with the axe"), [](AEnemyCreature* C) { C->MakeCastleBossBrute(); } } };
	for (const auto& Who : Creatures)
	{
		AEnemyBase* E = Make(AEnemyCreature::StaticClass(), [&](AEnemyBase* A) { Who.Value(CastChecked<AEnemyCreature>(A)); });
		Pose(E, E->GetGrandFoe() == GrandSurvival::EFoe::Thief ? 0.f : 0.4f); // (without its castle the thief is gone at once)
		USkeletalMeshComponent* Model = ModelOf(*E);
		const FCreatureHead* Known = Model ? FCreatureHead::Find(Model->GetSkeletalMeshAsset()->GetName().RightChop(3)) : nullptr;
		if (!TestNotNull(Who.Key, Known))
		{
			continue;
		}
		TArray<FVector> Head;
		for (const FSkinPoint& P : SkinOf(*Model))
		{
			if (((P.Bind - Known->Centre) / Known->Radii).SizeSquared() < 1.0)
			{
				Head.Add(P.World);
			}
		}
		Shoot(Who.Key, E, Head, false, 0.99f);
		E->Destroy();
	}

	// Those built from simple shapes: the corners and sides of every visible piece of the head.
	auto Pieces = [](const AEnemyBase* E, TFunctionRef<bool(const UStaticMeshComponent*)> IsHead)
	{
		TArray<FVector> Out;
		for (UActorComponent* X : E->GetComponents())
		{
			const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(X);
			if (!C || !C->GetStaticMesh() || !C->IsVisible() || !IsHead(C))
			{
				continue;
			}
			const bool bBall = C->GetStaticMesh()->GetName().Contains(TEXT("Sphere"));
			const FBox Box = C->GetStaticMesh()->GetBoundingBox();
			for (int32 i = 0; i < 27; ++i)
			{
				FVector D(i % 3 - 1, (i / 3) % 3 - 1, i / 9 - 1);
				D = bBall ? D.GetSafeNormal() : C->GetStaticMesh()->GetName().Contains(TEXT("Cylinder")) ? D.GetSafeNormal2D() + FVector(0, 0, D.Z) : D;
				Out.Add(C->GetComponentTransform().TransformPosition(Box.GetCenter() + D * Box.GetExtent() * 0.9));
			}
		}
		return Out;
	};
	auto Under = [](const UStaticMeshComponent* C, const USceneComponent* Pivot)
	{
		for (const USceneComponent* P = C; P; P = P->GetAttachParent())
		{
			if (P == Pivot)
			{
				return true;
			}
		}
		return false;
	};
	// (Somebody to go for, or the snakes don't rear up.)
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AFPSCharacter* Victim = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FTransform(T.GetLocation() + FVector(400.f, 0.f, 0.f)));
	PC->Possess(Victim);
	auto Strike = [&](AEnemyBase* E, FSnakeBrain::EState State, float Share)
	{
		FSnakeBrain& Brain = const_cast<FSnakeBrain&>(CastChecked<ASnakeEnemy>(E)->GetBrain());
		Pose(E, 0.04f);
		Brain.State = State;
		Brain.Timer = (State == FSnakeBrain::EState::Coil ? Brain.CoilTime : Brain.LungeTime) * (1.f - Share) + 0.02f;
		Pose(E, 0.02f);
		TestTrue(TEXT("still striking"), Brain.State == State);
	};
	for (const bool bJawOpen : { false, true })
	{
		AEnemyBase* E = Make(ASnakeEnemy::StaticClass(), [](AEnemyBase*) {});
		if (bJawOpen)
		{
			Strike(E, FSnakeBrain::EState::Coil, 0.8f);
		}
		const USceneComponent* Pivot = E->GetHeadHitboxes()[0]->GetAttachParent();
		Shoot(bJawOpen ? TEXT("snake rearing up") : TEXT("snake"), E, Pieces(E, [&](const UStaticMeshComponent* C) { return Under(C, Pivot) && !C->GetStaticMesh()->GetName().Contains(TEXT("Cylinder")); }), false, 0.8f);
		E->Destroy();
	}
	{
		AEnemyBase* E = Make(ACrocodileEnemy::StaticClass(), [](AEnemyBase*) {});
		const USceneComponent* Pivot = E->GetHeadHitboxes()[0]->GetAttachParent();
		Shoot(TEXT("crocodile"), E, Pieces(E, [&](const UStaticMeshComponent* C) { return Under(C, Pivot) && !C->GetStaticMesh()->GetName().Contains(TEXT("Cone")) && C->GetRelativeLocation().X > -20.f; }), false, 0.8f);
		E->Destroy();
		E = Make(ASpiderEnemy::StaticClass(), [](AEnemyBase*) {});
		const USceneComponent* Body = E->GetHeadHitboxes()[0]->GetAttachParent();
		Shoot(TEXT("spider"), E, Pieces(E, [&](const UStaticMeshComponent* C) { return C->GetAttachParent() == Body && !C->GetStaticMesh()->GetName().Contains(TEXT("Cylinder")); }), false, 0.9f);
		E->Destroy();
		E = Make(ATreeEnemy::StaticClass(), [](AEnemyBase*) {});
		const UPrimitiveComponent* Upper = E->GetHeadHitboxes()[0];
		Shoot(TEXT("walking tree"), E, Pieces(E, [&](const UStaticMeshComponent* C) { return C == Upper; }), false, 0.9f);
		E->Destroy();
	}

	// The Meshy ones with simple hitboxes: the skin of the head.
	auto Skin = [&](AEnemyBase* E, TFunctionRef<bool(const FVector&, const FVector&)> IsHead) // (in shares of the model's size, x to its front / side / up; in the world)
	{
		TArray<FVector> Out;
		USkeletalMeshComponent* Model = ModelOf(*E);
		if (!TestNotNull(TEXT("model"), Model))
		{
			return Out;
		}
		const FBox Box = Model->GetSkeletalMeshAsset()->GetImportedBounds().GetBox();
		const float Yaw = Model->GetRelativeRotation().Yaw;
		for (const FSkinPoint& P : SkinOf(*Model))
		{
			const FVector Share = FRotator(0.f, Yaw, 0.f).RotateVector((P.Bind - Box.GetCenter()) / Box.GetSize());
			if (IsHead(FVector(Share.X + 0.5, Share.Y, Share.Z + 0.5), P.Bind))
			{
				Out.Add(P.World);
			}
		}
		return Out;
	};
	{
		AEnemyBase* E = nullptr;
		for (int32 i = 0; i < 6; ++i) // (squashed, stretched in the air, landing...)
		{
			E = Make(ASlimeEnemy::StaticClass(), [](AEnemyBase*) {});
			Pose(E, 0.04f + 0.17f * i);
			Shoot(TEXT("slime"), E, Skin(E, [](const FVector& S, const FVector&) { return S.X > 0.75f && S.Z > 0.45f && S.Z < 0.8f && FMath::Abs(S.Y) < 0.25f; }), true, 0.7f);
			E->Destroy();
		}
		E = Make(AMosquitoEnemy::StaticClass(), [](AEnemyBase*) {});
		Pose(E, 0.04f);
		Shoot(TEXT("mosquito"), E, Skin(E, [&](const FVector& S, const FVector&) { return S.X > 0.7f && S.X < 0.755f && FMath::Abs(S.Y) < 0.06f && S.Z > 0.45f; }), false, 0.85f);
		E->Destroy();
		for (const int32 State : { 0, 1, 2 })
		{
			E = Make(ASnakeEnemy::StaticClass(), [](AEnemyBase* A) { CastChecked<ASnakeEnemy>(A)->MakeAnaconda(); });
			if (State)
			{
				Strike(E, State == 1 ? FSnakeBrain::EState::Coil : FSnakeBrain::EState::Lunge, State == 1 ? 0.85f : 0.4f);
			}
			else
			{
				Pose(E, 0.04f);
			}
			Shoot(TEXT("anaconda"), E, Skin(E, [](const FVector& S, const FVector&) { return 1.f - S.X < 0.055f; }), false, 0.75f);
			E->Destroy();
		}
		E = Make(ATreeEnemy::StaticClass(), [](AEnemyBase* A) { CastChecked<ATreeEnemy>(A)->MakeSentinel(); });
		Pose(E, 0.04f);
		Shoot(TEXT("twisted tree"), E, Skin(E, [](const FVector& S, const FVector&) { return S.Z > 0.6f && S.Z < 0.72f && FMath::Abs(S.Y) < 0.1f; }), false, 0.9f);
		E->Destroy();
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
