#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ally/AllyGunner.h"
#include "AssetCompilingManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Player/FPSCharacter.h"
#include "Components/BoxComponent.h"
#include "Game/SpawnRules.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "World/LakeWorld.h"

namespace ArrivalTestsLocal
{
	/** Rewrites Enemy/CreatureShapes.inl from the models: see FCreatureShape. */
	void WriteHitShapes()
	{
		FString Out = TEXT("// Written by the test Enemy.HitShape (-writehitshapes). Never edit by hand.\nnamespace CreatureShapes\n{\n"), List;
		for (const TCHAR* Name : { TEXT("Swampling"), TEXT("Grimwing"), TEXT("Firewing"), TEXT("Titan"), TEXT("BowGiant") })
		{
			USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Models/%s/SK_%s.SK_%s"), Name, Name, Name));
			check(Mesh);
			FAssetCompilingManager::Get().FinishAllCompilation();
			const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
			TArray<FTransform> Bind;
			for (int32 b = 0; b < Ref.GetNum(); ++b)
			{
				const int32 Up = Ref.GetParentIndex(b);
				Bind.Add(Up == INDEX_NONE ? Ref.GetRefBonePose()[b] : Ref.GetRefBonePose()[b] * Bind[Up]);
			}
			const double Apart = Mesh->GetImportedBounds().GetBox().GetSize().Z * FCreatureShape::PointShare;
			TArray<FVector> Taken;
			TArray<FString> BoneNames;
			FString Points;
			int32 N = 0;
			for (const FSkelMeshSection& Sec : Mesh->GetImportedModel()->LODModels[0].Sections)
			{
				const TArray<uint32>& Index = Mesh->GetImportedModel()->LODModels[0].IndexBuffer;
				auto BoneOf = [&](const FSoftSkinVertex& V)
				{
					int32 Best = 0;
					for (int32 k = 1; k < Sec.MaxBoneInfluences; ++k)
					{
						Best = V.InfluenceWeights[k] > V.InfluenceWeights[Best] ? k : Best;
					}
					return int32(Sec.BoneMap[V.InfluenceBones[Best]]);
				};
				for (uint32 t = 0; t < Sec.NumTriangles; ++t)
				{
					const FSoftSkinVertex* V[3];
					for (int32 c = 0; c < 3; ++c)
					{
						V[c] = &Sec.SoftVertices[Index[Sec.BaseIndex + t * 3 + c] - Sec.BaseVertexIndex];
					}
					const FVector A(V[0]->Position), B(V[1]->Position), C(V[2]->Position);
					const int32 Steps = 1 + FMath::CeilToInt(4.0 * FMath::Max3(FVector::Dist(A, B), FVector::Dist(B, C), FVector::Dist(C, A)) / Apart);
					for (int32 u = 0; u <= Steps; ++u)
					{
						for (int32 v = 0; u + v <= Steps; ++v)
						{
							const FVector P = A + (B - A) * (double(u) / Steps) + (C - A) * (double(v) / Steps);
							const int32 Bone = BoneOf(*V[u * 2 > Steps ? 1 : v * 2 > Steps ? 2 : 0]);
							if (Taken.ContainsByPredicate([&](const FVector& Q) { return FVector::DistSquared(P, Q) < Apart * Apart; }))
							{
								continue;
							}
							Taken.Add(P);
							const FVector L = Bind[Bone].InverseTransformPosition(P) * 10.0;
							Points += FString::Printf(TEXT("%s%d,%d,%d,%d,"), N++ % 16 ? TEXT(" ") : TEXT("\n\t\t"), BoneNames.AddUnique(Ref.GetBoneName(Bone).ToString()), FMath::RoundToInt32(L.X), FMath::RoundToInt32(L.Y), FMath::RoundToInt32(L.Z));
						}
					}
				}
			}
			Out += FString::Printf(TEXT("\tconst TCHAR* const %sBones[] = { TEXT(\"%s\") };\n\tconst int16 %sPoints[] = {%s\n\t};\n"), Name, *FString::Join(BoneNames, TEXT("\"), TEXT(\"")), Name, *Points);
			List += FString::Printf(TEXT("\t\t\t{ TEXT(\"%s\"), %.2ff, %.4ff, %sBones, %sPoints },\n"), Name, Apart, Bind.Last().GetScale3D().GetAbsMax(), Name, Name);
			UE_LOG(LogTemp, Display, TEXT("HitShape %s: %d points %.1f cm apart on %d bones, bone scale %.3f"), Name, N, Apart, BoneNames.Num(), Bind.Last().GetScale3D().GetAbsMax());
		}
		Out += TEXT("\n\tTConstArrayView<FCreatureShape> All()\n\t{\n\t\tstatic const FCreatureShape Shapes[] = {\n") + List + TEXT("\t\t};\n\t\treturn Shapes;\n\t}\n}\n");
		FFileHelper::SaveStringToFile(Out, *(FPaths::ProjectDir() / TEXT("Source/AndroidGame2/Enemy/CreatureShapes.inl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FArrivalWorld
	{
		UWorld* World = nullptr;
		FArrivalWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ArrivalTestWorld"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
		}
		~FArrivalWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Step(float Seconds)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, Seconds);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEveryoneArrivesTest, "AndroidGame2.Level.EveryoneArrives", ArrivalTestsLocal::Flags)
bool FEveryoneArrivesTest::RunTest(const FString& Parameters)
{
	// Spear creatures and archers come out of the fog across the lake and must all find their way to somebody standing anywhere on the map:
	// one that gets stuck far away can't be found by the player, and the mission never ends.
	ArrivalTestsLocal::FArrivalWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("lake world"), Lake))
	{
		return false;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	const FVector Origin = Lake->GetActorLocation();
	TArray<TPair<FString, FVector2D>> Places = { { TEXT("start"), T.PlayerSpawnXY() } };
	for (int32 i = 0; i < 8; ++i)
	{
		const float Theta = -UE_PI + (i + 0.5f) * UE_TWO_PI / 8.f;
		Places.Add({ FString::Printf(TEXT("path %d"), i), T.PointAt(Theta, T.PathOffset(Theta)) });
		Places.Add({ FString::Printf(TEXT("edge %d"), i), T.PointAt(Theta, T.BoundaryDistance(Theta) - 3.f) });
	}
	const FVector2D House = FLakeTerrain::HouseLocal();
	Places.Add({ TEXT("in the house"), T.YardFrame().ToWorld(House.X, House.Y) });
	Places.Add({ TEXT("in the lake castle"), T.LakeCastleFrame().ToWorld(0.f, 0.f) });
	if (!FParse::Param(FCommandLine::Get(), TEXT("allplaces")))
	{
		// All places take 4 minutes: by default only the start, a few round the lake and the lake castle.
		const TPair<FString, FVector2D> Castle = Places.Last();
		TArray<TPair<FString, FVector2D>> Some;
		for (int32 i = 0; i < Places.Num() - 1; i += 5)
		{
			Some.Add(Places[i]);
		}
		Some.Add(Castle);
		Places = Some;
	}
	AAllyGunner* Victim = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Lake->GetPlayerSpawnTransform());
	Victim->SetCastleAlly(true, 1.e6f);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);
	FRandomStream Rng(77);
	constexpr float Dt = 1.f / 30.f;
	constexpr int32 Count = 16;
	for (const TPair<FString, FVector2D>& Place : Places)
	{
		const FVector2D At = FVector2D(Origin) + Place.Value * 100.f;
		Victim->SetActorLocation(FVector(At, Lake->GetGroundZ(At) + Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f));
		TArray<AEnemyCreature*> Coming;
		int32 Spawned = 0;
		float LastAt = 0.f, Time = 0.f;
		for (; Time < 200.f && (Spawned < Count || Coming.Num() > 0); Time += Dt)
		{
			SpawnRules::FWoodsEntry E;
			if (Spawned < Count && Time >= Spawned * 0.4f && SpawnRules::ChooseAcrossEntry(T, Rng, E))
			{
				const FVector2D From = FVector2D(Origin) + E.From * 100.f;
				FTransform Start(FVector(E.Entry - E.From, 0.f).Rotation(), FVector(From, Lake->GetGroundZ(From)));
				AEnemyCreature* C = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), Start, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
				C->SetKind(Spawned % 4 == 3 ? EEnemyKind::Archer : EEnemyKind::Spear, 5.f);
				Start.AddToTranslation(FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f));
				C->FinishSpawning(Start);
				C->EnterFromWoods(FVector2D(Origin) + E.Entry * 100.f);
				Coming.Add(C);
				++Spawned;
			}
			Test.Step(Dt);
			Coming.RemoveAll([&](AEnemyCreature* C)
			{
				const float D = FVector::Dist2D(C->GetActorLocation(), Victim->GetActorLocation());
				if (D > (C->GetKind() == EEnemyKind::Archer ? 4200.f : 700.f))
				{
					return false;
				}
				C->Destroy();
				LastAt = Time;
				return true;
			});
		}
		FString Lost;
		for (AEnemyCreature* C : Coming)
		{
			const FVector P = (C->GetActorLocation() - Origin) / 100.f;
			const FVector2D L = T.LakeCastleFrame().ToLocal(FVector2D(P)), Y = T.YardFrame().ToLocal(FVector2D(P));
			Lost += FString::Printf(TEXT(" [%s (%.1f, %.1f, %.1f), %.0f m away, castle (%.1f, %.1f), yard (%.1f, %.1f), speed %.0f, entering %d]"), C->GetKind() == EEnemyKind::Archer ? TEXT("archer") : TEXT("spear"), P.X, P.Y, P.Z,
				FVector::Dist2D(C->GetActorLocation(), Victim->GetActorLocation()) / 100.f, L.X, L.Y, Y.X, Y.Y, C->GetVelocity().Size2D(), C->IsEntering());
			C->Destroy();
		}
		const FString What = FString::Printf(TEXT("%s (%.0f, %.0f): the last arrived after %.0f s, %d never%s"), *Place.Key, Place.Value.X, Place.Value.Y, LastAt, Coming.Num(), *Lost);
		UE_LOG(LogTemp, Display, TEXT("Arrival %s"), *What);
		TestEqual(What, Coming.Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAutoFireCrowdTest, "AndroidGame2.Weapons.AutoFireInACrowd", ArrivalTestsLocal::Flags)
bool FAutoFireCrowdTest::RunTest(const FString& Parameters)
{
	// Auto fire sees the one in the crosshair, though another one presses against the player's side or a wall is at their shoulder.
	ArrivalTestsLocal::FArrivalWorld Test;
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector At(0, 0, 5000.f);
	AFPSCharacter* P = Test.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), At, FRotator::ZeroRotator, SP);
	P->GetCharacterMovement()->DisableMovement();
	P->GetArsenalMutable().SetSlot(0, EWeapon::Pistol);
	P->SelectSlot(0);
	auto Spear = [&](const FVector& Where)
	{
		AEnemyCreature* C = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Where), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		C->SetKind(EEnemyKind::Spear);
		C->FinishSpawning(FTransform(Where));
		C->GetCharacterMovement()->DisableMovement();
		if (!C->HasActorBegunPlay())
		{
			C->DispatchBeginPlay();
		}
		C->SetActorTickEnabled(false);
		return C;
	};
	TestFalse(TEXT("nobody there"), P->IsAimingAtEnemy(3000.f));
	AEnemyCreature* Ahead = Spear(At + FVector(400.f, 0, 0));
	Test.Step(1.f / 30.f);
	TestTrue(TEXT("one in the crosshair"), P->IsAimingAtEnemy(3000.f));
	AEnemyCreature* Beside = Spear(At + FVector(0.f, 72.f, 0));
	Test.Step(1.f / 30.f);
	TestTrue(TEXT("with another one at the player's side"), P->IsAimingAtEnemy(3000.f));
	Ahead->SetActorLocation(At + FVector(0, 3000.f, 0));
	Test.Step(1.f / 30.f);
	TestFalse(TEXT("only the one at the side: not at that one"), P->IsAimingAtEnemy(3000.f));
	Beside->Destroy();
	Ahead->SetActorLocation(At + FVector(400.f, 0, 0));
	auto Wall = [&](const FVector& Where)
	{
		AActor* A = Test.World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(A);
		A->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(100.f, 5.f, 200.f));
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		A->SetActorLocation(Where);
		return A;
	};
	AActor* Shoulder = Wall(At + FVector(0, 25.f, 0));
	Test.Step(1.f / 30.f);
	TestTrue(TEXT("with a wall at the shoulder"), P->IsAimingAtEnemy(3000.f));
	Shoulder->SetActorLocationAndRotation(At + FVector(200.f, 0, 0), FRotator(0, 90.f, 0));
	Test.Step(1.f / 30.f);
	TestFalse(TEXT("not through a wall"), P->IsAimingAtEnemy(3000.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitShapeTest, "AndroidGame2.Enemy.HitShape", ArrivalTestsLocal::Flags)
bool FHitShapeTest::RunTest(const FString& Parameters)
{
	// Where bullets hit a creature against where its body really is (every triangle of the model in the pose it stands in).
	if (FParse::Param(FCommandLine::Get(), TEXT("writehitshapes")))
	{
		ArrivalTestsLocal::WriteHitShapes(); // (compiled in by the next build)
		return true;
	}
	ArrivalTestsLocal::FArrivalWorld Test;
	const EEnemyKind Kinds[] = { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Flyer, EEnemyKind::Giant, EEnemyKind::Flyer, EEnemyKind::Giant };
	for (int32 Who = 0; Who < UE_ARRAY_COUNT(Kinds); ++Who)
	{
		const EEnemyKind Kind = Kinds[Who];
		const FString Name = Who == 4 ? TEXT("Fire breather") : Who == 5 ? TEXT("Giant with bow") : SpawnRules::Spec(Kind).Name;
		const FTransform T(FVector(0, 0, 5000.f));
		AEnemyCreature* C = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Who == 4)
		{
			C->MakeFireFlyer(42);
		}
		else if (Who == 5)
		{
			C->MakeBowGiant();
		}
		else
		{
			C->SetKind(Kind, 5.f);
		}
		C->FinishSpawning(T);
		C->GetCharacterMovement()->DisableMovement();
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
		if (!TestTrue(TEXT("model"), Model && Model->GetSkeletalMeshAsset()))
		{
			continue;
		}
		for (int32 i = 0; i < 20; ++i)
		{
			Test.Step(1.f / 30.f);
		}
		Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Model->RefreshBoneTransforms();
		Model->UpdateKinematicBonesToAnim(Model->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, false);
		FAssetCompilingManager::Get().FinishAllCompilation();
		USkeletalMesh* Mesh = Model->GetSkeletalMeshAsset();
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		TArray<FTransform> Skin; // bind pose -> world
		for (int32 b = 0; b < Ref.GetNum(); ++b)
		{
			FTransform Bind = FTransform::Identity;
			for (int32 i = b; i != INDEX_NONE; i = Ref.GetParentIndex(i))
			{
				Bind = Bind * Ref.GetRefBonePose()[i];
			}
			Skin.Add(Bind.Inverse() * Model->GetBoneTransform(b));
		}
		const FSkeletalMeshLODModel& Lod = Mesh->GetImportedModel()->LODModels[0];
		TArray<FVector> Verts;
		for (const FSkelMeshSection& Sec : Lod.Sections)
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
				Verts.Add(P / FMath::Max(Sum, 1.0));
			}
		}
		const FBox Box = FBox(Verts).ExpandBy(60.f);
		// The model's own picture on a grid of 2 cm (seen along X / Y), then its distance to the nearest filled cell.
		for (const bool bSide : { false, true })
		{
			const double Cell = Kind == EEnemyKind::Giant ? 5.0 : 2.5;
			auto Flat = [&](const FVector& P) { return FVector2D(bSide ? P.X - Box.Min.X : P.Y - Box.Min.Y, P.Z - Box.Min.Z) / Cell; };
			const FVector2D Size = Flat(Box.Max);
			const int32 W = FMath::CeilToInt(Size.X) + 1, H = FMath::CeilToInt(Size.Y) + 1;
			TArray<uint8> Filled;
			Filled.SetNumZeroed(W * H);
			for (int32 i = 0; i + 2 < Lod.IndexBuffer.Num(); i += 3)
			{
				const FVector2D A = Flat(Verts[Lod.IndexBuffer[i]]), B = Flat(Verts[Lod.IndexBuffer[i + 1]]), D = Flat(Verts[Lod.IndexBuffer[i + 2]]);
				const int32 N = 1 + FMath::CeilToInt(2.0 * FMath::Max3(FVector2D::Distance(A, B), FVector2D::Distance(B, D), FVector2D::Distance(D, A)));
				for (int32 u = 0; u <= N; ++u)
				{
					for (int32 v = 0; u + v <= N; ++v)
					{
						const FVector2D P = A + (B - A) * (double(u) / N) + (D - A) * (double(v) / N);
						Filled[FMath::Clamp(int32(P.Y), 0, H - 1) * W + FMath::Clamp(int32(P.X), 0, W - 1)] = 1;
					}
				}
			}
			int32 Body = 0, BodyMissed = 0, Air = 0, FarAir = 0;
			double Worst = 0.0;
			TMap<FName, FVector2D> Which;
			for (int32 y = 0; y < H; ++y)
			{
				for (int32 x = 0; x < W; ++x)
				{
					const double Across = (x + 0.5) * Cell, Z = Box.Min.Z + (y + 0.5) * Cell;
					const FVector From = bSide ? FVector(Box.Min.X + Across, Box.Max.Y + 500.0, Z) : FVector(Box.Max.X + 500.0, Box.Min.Y + Across, Z);
					const FVector To = bSide ? FVector(From.X, Box.Min.Y - 500.0, Z) : FVector(Box.Min.X - 500.0, From.Y, Z);
					FHitResult Hit;
					const bool bHit = AEnemyBase::TraceShot(Test.World, Hit, From, To, FCollisionQueryParams::DefaultQueryParam) && Hit.GetActor() == C && Hit.GetComponent() == Model;
					if (Filled[y * W + x])
					{
						++Body;
						BodyMissed += !bHit;
						continue;
					}
					if (!bHit)
					{
						continue;
					}
					double Best = 1.e9;
					const int32 R = FMath::CeilToInt(60.0 / Cell);
					for (int32 j = FMath::Max(0, y - R); j <= FMath::Min(H - 1, y + R); ++j)
					{
						for (int32 i = FMath::Max(0, x - R); i <= FMath::Min(W - 1, x + R); ++i)
						{
							Best = Filled[j * W + i] ? FMath::Min(Best, FMath::Sqrt(double((i - x) * (i - x) + (j - y) * (j - y))) * Cell) : Best;
						}
					}
					++Air;
					FarAir += Best > 8.0;
					Worst = FMath::Max(Worst, Best);
					FVector2D& Of = Which.FindOrAdd(Hit.GetComponent() == Model ? Hit.BoneName : FName(*Hit.GetComponent()->GetName()));
					Of.X += 1.0;
					Of.Y = FMath::Max(Of.Y, Best);
				}
			}
			FString Parts;
			for (const TPair<FName, FVector2D>& P : Which)
			{
				Parts += FString::Printf(TEXT(" %s %d (%.0f cm)"), *P.Key.ToString(), int32(P.Value.X), P.Value.Y);
			}
			UE_LOG(LogTemp, Display, TEXT("HitShape %s %s: body %d cells, %d of them not hit; %d cells of air hit (%d more than 8 cm off, worst %.0f cm):%s"), *Name, bSide ? TEXT("side") : TEXT("front"), Body, BodyMissed, Air, FarAir, Worst, *Parts);
			// (The outer wings have no rough hitboxes: some shots through their thin skin go on.)
			const double Room = 1.6 * FCreatureShape::PointShare * Model->Bounds.GetBox().GetSize().Z;
			TestTrue(FString::Printf(TEXT("%s: %d of %d cells of the body not hit"), *Name, BodyMissed, Body), BodyMissed < Body * (Kind == EEnemyKind::Flyer ? 0.1 : 0.02));
			TestTrue(FString::Printf(TEXT("%s: a shot %.0f cm beside it hits (allowed %.0f)"), *Name, Worst, Room), Worst < Room);
		}
		C->Destroy();
	}
	return true;
}

#endif
