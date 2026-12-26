#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Enemy/EnemyCreature.h"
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

#endif
