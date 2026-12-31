#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/EnemyNav.h"
#include "Enemy/SnakeEnemy.h"
#include "Enemy/SpiderEnemy.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/CastleSurvivalRules.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

namespace EnemyFightTestsLocal
{
	struct FFightWorld
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		FFightWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("EnemyFightTestWorld"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
			Lake = World->SpawnActor<ALakeWorld>();
		}
		~FFightWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		/** Metres < 0: the big brute with the axe; 0: a spear enemy; else a giant this tall. AtM: metres along the yard's grass. */
		AEnemyCreature* Spawn(float Metres, float AtM)
		{
			const FLakeTerrain& T = Lake->GetTerrain();
			const FVector2D P = T.PlayerSpawnXY(), In = T.InlandNormal(P.X, P.Y);
			const FVector2D XY = FVector2D(Lake->GetActorLocation()) + (P + FVector2D(-In.Y, In.X) * AtM) * 100.f;
			const float Scale = Metres < 0.f ? CastleSurvivalRules::BossBrute::Scale : Metres > 0.f ? Metres / 2.f : 1.f;
			const FTransform At(FRotator::ZeroRotator, FVector(XY, Lake->GetGroundZ(XY) + 90.f * Scale + 25.f));
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Metres < 0.f)
			{
				C->MakeCastleBossBrute();
			}
			else if (Metres > 0.f)
			{
				C->SetKind(EEnemyKind::Giant, Metres);
			}
			C->FinishSpawning(At);
			return C;
		}
		void Step()
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigOnesFightTest, "AndroidGame2.Enemy.BigOnesFight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBigOnesFightTest::RunTest(const FString& Parameters)
{
	using namespace EnemyFightTestsLocal;
	FFightWorld Test;
	// Where the weapons really land on the models: in front (the axe to the left), as BigFight says (new models or clips change that).
	for (const float M : { 6.f, -1.f })
	{
		AEnemyCreature* C = Test.Spawn(M, 0.f);
		C->GetModel()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		C->HoldActionForShots(M > 0.f ? uint8(FGiantBrain::EState::Smash) : uint8(FCreatureBrain::EState::Stab), 1.f);
		for (int32 i = 0; i < 40; ++i)
		{
			Test.Step();
		}
		bool bFound = false;
		for (TInlineComponentArray<USceneComponent*> All(C); USceneComponent* W : All)
		{
			if (W->GetAttachParent() == C->GetModel() && W->GetAttachSocketName() == TEXT("RightHand"))
			{
				const FVector L = C->GetActorTransform().InverseTransformPosition(W->GetComponentTransform().TransformPosition(FVector(0, 0, M > 0.f ? 99.f : 66.f)));
				const float Left = FMath::RadiansToDegrees(FMath::Atan2(-L.Y, L.X)), Reach = L.Size2D();
				const float WantLeft = M > 0.f ? 0.f : BigFight::AxeLeftDeg, WantReach = M > 0.f ? BigFight::ClubReachPerScale * C->GetBodyScale() : BigFight::AxeReachCm;
				TestTrue(FString::Printf(TEXT("%s lands %.0f cm away, %.0f deg to the left (BigFight: %.0f, %.0f)"), M > 0.f ? TEXT("club") : TEXT("axe"), Reach, Left, WantReach, WantLeft),
					FMath::Abs(Left - WantLeft) < 6.f && FMath::Abs(Reach - WantReach) < 50.f);
				bFound = true;
			}
		}
		TestTrue(TEXT("holds a weapon"), bFound);
		C->Destroy();
	}

	// The giant's whole swing: straight over his head and down in front of him, never round a side (the user saw that), onto the ground.
	{
		AEnemyCreature* C = Test.Spawn(6.f, 0.f);
		C->GetModel()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		C->GetCharacterMovement()->DisableMovement();
		const float Scale = C->GetBodyScale();
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const bool bUp = Step <= 8;
			const float Part = bUp ? Step / 8.f : (Step - 8) / 16.f;
			C->HoldActionForShots(uint8(bUp ? FGiantBrain::EState::Windup : FGiantBrain::EState::Smash), Part);
			for (int32 i = 0; i < 6; ++i)
			{
				Test.Step();
			}
			for (TInlineComponentArray<USceneComponent*> All(C); USceneComponent* W : All)
			{
				if (W->GetAttachParent() == C->GetModel() && W->GetAttachSocketName() == TEXT("RightHand"))
				{
					const FVector Hand = C->GetActorTransform().InverseTransformPosition(W->GetComponentLocation()) / Scale;
					const FVector Head = C->GetActorTransform().InverseTransformPosition(W->GetComponentTransform().TransformPosition(FVector(0, 0, 99.f))) / Scale;
					const float Floor = Head.Z + C->GetSimpleCollisionHalfHeight() / Scale;
					const FVector Dir = (Head - Hand).GetSafeNormal();
					const FString Line = FString::Printf(TEXT("%s %.2f: hand %.0f %.0f %.0f, club %.0f %.0f, %.0f over the ground, sideways %.2f, tilt %.0f"), bUp ? TEXT("up") : TEXT("down"), Part, Hand.X, Hand.Y, Hand.Z, Head.X, Head.Y, Floor, Dir.Y, FMath::RadiansToDegrees(FMath::Atan2(-Dir.X, Dir.Z)));
					AddInfo(Line);
					if (Step >= 4)
					{
						TestTrue(TEXT("The club swings straight: ") + Line, FMath::Abs(Dir.Y) < 0.3f && FMath::Abs(Head.Y) < 45.f);
					}
					if (Step == 24)
					{
						TestTrue(TEXT("The club lands on the ground right in front of him: ") + Line, FMath::Abs(Head.Y) < 10.f && Floor > -5.f && Floor < 28.f);
					}
				}
			}
		}
		C->Destroy();
	}

	TestNearlyEqual(TEXT("a 10% taller giant hits 10% harder"), BigFight::ClubDamage(5.5f), 1.1f * BigFight::ClubDamage(5.f), 0.01f);

	// Fights between two of them (the first one confused), from 16 m apart: < 0 = the brute with the axe, 0 = a spear enemy.
	const struct { float A, B; } Pairs[] = { { 4.f, 8.f }, { 8.f, 4.f }, { 6.f, 6.f }, { 8.f, 8.f }, { -1.f, 6.f }, { 6.f, -1.f }, { 6.f, 0.f }, { -1.f, 0.f } };
	for (const auto& Pair : Pairs)
	{
		AEnemyCreature* A = Test.Spawn(Pair.A, -8.f);
		AEnemyCreature* B = Test.Spawn(Pair.B, 8.f);
		A->Confuse();
		const float Radii = A->GetSimpleCollisionRadius() + B->GetSimpleCollisionRadius();
		int32 Hits[2] = { 0, 0 }, Swings[2] = { 0, 0 };
		bool bLanding[2] = { false, false };
		FString Apart;
		float Seconds = 0.f, HealthA = 0.f, HealthB = 0.f;
		for (; Seconds < 40.f && !A->IsDead() && !B->IsDead(); Seconds += 1.f / 60.f)
		{
			Test.Step();
			Hits[0] += B->GetHealth() < HealthB ? 1 : 0;
			Hits[1] += A->GetHealth() < HealthA ? 1 : 0;
			HealthA = A->GetHealth();
			HealthB = B->GetHealth();
			for (int32 i = 0; i < 2; ++i)
			{
				const AEnemyCreature* C = i == 0 ? A : B;
				const bool bNow = C->IsBlowLanding();
				if (bNow && !bLanding[i])
				{
					++Swings[i];
					Apart += FString::Printf(TEXT("%.0f "), FVector::Dist2D(A->GetActorLocation(), B->GetActorLocation()));
				}
				bLanding[i] = bNow;
			}
		}
		const FString Name = FString::Printf(TEXT("%.0f against %.0f: %.0f s, hits %d of %d and %d of %d, health %.0f / %.0f and %.0f / %.0f, touching at %.0f, blows at %s"), Pair.A, Pair.B, Seconds,
			Hits[0], Swings[0], Hits[1], Swings[1], HealthA, A->GetMaxHealth(), HealthB, B->GetMaxHealth(), Radii, *Apart);
		AddInfo(Name);
		TestTrue(TEXT("The confused one wins or falls, not a fight without end: ") + Name, A->IsDead() || B->IsDead());
		TestTrue(TEXT("Nearly every blow hits: ") + Name, Hits[0] >= FMath::Max(1, Swings[0] - 2));
		TestTrue(TEXT("Both bleed: ") + Name, (Hits[0] == 0 || B->GetLastBleedTime() > 0.0) && (Hits[1] == 0 || A->GetLastBleedTime() > 0.0));
		A->Destroy();
		B->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBruteOnStoneTest, "AndroidGame2.Enemy.BruteOnStone", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBruteOnStoneTest::RunTest(const FString& Parameters)
{
	using namespace EnemyFightTestsLocal;
	FFightWorld Test;
	// The confused brute with the axe stands on a stone, another enemy on the ground right before him: he used to be near enough to
	// stop walking but, measured down to it, too far away to chop, and stood there for good.
	for (const float Apart : { 2.4f, 3.f, 3.5f })
	{
		for (const float High : { 0.f, 50.f, 100.f })
		{
			AEnemyCreature* Brute = Test.Spawn(-1.f, 0.f);
			AEnemyCreature* Foe = Test.Spawn(0.f, Apart);
			const FVector At = Brute->GetActorLocation();
			const float Ground = Test.Lake->GetGroundZ(FVector2D(At));
			AActor* Stone = Test.World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Stone);
			Box->SetBoxExtent(FVector(90.f, 90.f, 100.f));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Stone->SetRootComponent(Box);
			Box->RegisterComponent();
			Stone->SetActorLocation(FVector(At.X, At.Y, Ground + High - 100.f));
			Brute->SetActorLocation(FVector(At.X, At.Y, Ground + High + Brute->GetSimpleCollisionHalfHeight() + 5.f), false, nullptr, ETeleportType::TeleportPhysics);
			Foe->SetActorLocation(FVector(FVector2D(Foe->GetActorLocation()), Test.Lake->GetGroundZ(FVector2D(Foe->GetActorLocation())) + Foe->GetSimpleCollisionHalfHeight() + 2.f));
			Foe->CustomTimeDilation = 0.f; // (stays where it is)
			Brute->Confuse();
			float Seconds = 0.f;
			for (; Seconds < 8.f && !Foe->IsDead(); Seconds += 1.f / 60.f)
			{
				Test.Step();
			}
			TestTrue(FString::Printf(TEXT("On a stone %.0f cm high he kills an enemy %.1f m away (%.1f s)"), High, Apart, Seconds), Foe->IsDead());
			Brute->Destroy();
			Foe->Destroy();
			Stone->Destroy();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFightInLakeTest, "AndroidGame2.Enemy.FightInTheLake", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFightInLakeTest::RunTest(const FString& Parameters)
{
	using namespace EnemyFightTestsLocal;
	FFightWorld Test;
	const FLakeTerrain& T = Test.Lake->GetTerrain();
	const FVector2D Origin(Test.Lake->GetActorLocation());
	const float Theta = EnemyNav::AngleOf(T, T.PlayerSpawnXY());
	auto Put = [&](TSubclassOf<AEnemyBase> Class, float Metres, float ShoreM) -> AEnemyBase*
	{
		const FVector2D XY = Origin + T.PointAt(Theta, ShoreM) * 100.f;
		const FTransform At(FVector(XY, FMath::Max(Test.Lake->GetGroundZ(XY), Test.Lake->GetWaterZ()) + 60.f * FMath::Max(Metres, 2.f)));
		AEnemyBase* E = Test.World->SpawnActorDeferred<AEnemyBase>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (AEnemyCreature* C = Cast<AEnemyCreature>(E); C && Metres > 0.f)
		{
			C->SetKind(EEnemyKind::Giant, Metres);
		}
		E->FinishSpawning(At);
		return E;
	};
	// A confused one in the middle of the water, 18 m from the shore; the other one, on the bank, goes in after it and fights.
	const struct { TSubclassOf<AEnemyBase> Class; float Metres; const TCHAR* Name; } Kinds[] = {
		{ AEnemyCreature::StaticClass(), 0.f, TEXT("spear enemy") }, { AEnemyCreature::StaticClass(), 4.f, TEXT("4 m giant") },
		{ AEnemyCreature::StaticClass(), 6.f, TEXT("6 m giant") }, { ASnakeEnemy::StaticClass(), 0.f, TEXT("snake") }, { ASpiderEnemy::StaticClass(), 0.f, TEXT("spider") } };
	for (const auto& K : Kinds)
	{
		AEnemyBase* Friend = Put(AEnemyCreature::StaticClass(), 6.f, -18.f);
		Friend->Confuse();
		Friend->GetCharacterMovement()->DisableMovement(); // (stays there)
		Friend->CustomTimeDilation = 0.f;
		Friend->SetActorLocation(FVector(FVector2D(Friend->GetActorLocation()), Test.Lake->GetWaterZ() - FLakeTerrain::LakeFloorDepth * 100.f + Friend->GetSimpleCollisionHalfHeight()));
		AEnemyBase* Foe = Put(K.Class, K.Metres, 14.f);
		const float Full = Friend->GetHealth();
		float HitAt = -1.f, Lowest = 1e9f, Speed = 0.f;
		bool bWaded = false;
		for (int32 i = 0; i < 60 * 40 && (HitAt < 0.f || (K.Metres < 5.f && !bWaded)); ++i) // (the spear is thrown from the bank first)
		{
			Test.Step();
			bWaded |= Foe->IsWading();
			if (Foe->IsWading())
			{
				const float Half = Foe->GetSimpleCollisionHalfHeight();
				Lowest = FMath::Min(Lowest, (Foe->GetActorLocation().Z + Half - Test.Lake->GetWaterZ()) / (2.f * Half));
				Speed = FMath::Max(Speed, float(Foe->GetVelocity().Size2D()));
			}
			HitAt = HitAt < 0.f && Friend->GetHealth() < Full ? i / 60.f : HitAt;
		}
		TestTrue(FString::Printf(TEXT("%s goes into the lake and hits after %.1f s (swam %d, at least %.2f of it over water, up to %.0f cm/s, %.1f m apart)"), K.Name, HitAt, bWaded, Lowest, Speed,
			FVector::Dist2D(Foe->GetActorLocation(), Friend->GetActorLocation()) / 100.f), HitAt > 0.f && bWaded == (K.Metres < 5.f));
		// Out again, once the one to go for is on land.
		Friend->Destroy();
		AEnemyBase* Ashore = Put(AEnemyCreature::StaticClass(), 6.f, 20.f);
		Ashore->Confuse();
		Ashore->CustomTimeDilation = 0.f;
		float OutAt = -1.f;
		FString Path;
		for (int32 i = 0; i < 60 * 40 && OutAt < 0.f; ++i)
		{
			Test.Step();
			const FVector2D P = (FVector2D(Foe->GetActorLocation()) - Origin) / 100.f;
			if (i % 60 == 0)
			{
				Path += FString::Printf(TEXT("%.1f m/%.1f up%s "), T.ShoreDistance(P.X, P.Y), (Foe->GetActorLocation().Z - Foe->GetSimpleCollisionHalfHeight() - Test.Lake->GetWaterZ()) / 100.f, Foe->IsWading() ? TEXT(" swims") : TEXT(""));
			}
			OutAt = !Foe->IsWading() && !T.IsUnderWater(P.X, P.Y) ? i / 60.f : -1.f;
		}
		TestTrue(FString::Printf(TEXT("%s comes out of the lake again after %.1f s: %s"), K.Name, OutAt, *Path), OutAt > 0.f);
		AddInfo(FString::Printf(TEXT("%s goes in: hit at %.1f s, %.2f over water, %.0f cm/s, out at %.1f s"), K.Name, HitAt, Lowest, Speed, OutAt));
		Foe->Destroy();
		Ashore->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerOnPierTest, "AndroidGame2.Enemy.PlayerOnThePier", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPlayerOnPierTest::RunTest(const FString& Parameters)
{
	using namespace EnemyFightTestsLocal;
	FFightWorld Test;
	const FLakeTerrain& T = Test.Lake->GetTerrain();
	const FVector2D Origin(Test.Lake->GetActorLocation());
	const FVector2D Shore = T.ShorePoint(T.YardAngle + FLakeTerrain::PierAngleOffset), In = T.InlandNormal(Shore.X, Shore.Y), Along(In.Y, -In.X);
	APlayerController* PC = Test.World->SpawnActor<APlayerController>();
	AFPSCharacter* Player = Test.World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Test.Lake->GetPlayerSpawnTransform());
	PC->Possess(Player);
	const struct { TSubclassOf<AEnemyBase> Class; float Metres; const TCHAR* Name; } Kinds[] = {
		{ AEnemyCreature::StaticClass(), 0.f, TEXT("spear enemy") }, { AEnemyCreature::StaticClass(), 4.f, TEXT("4 m giant") }, { AEnemyCreature::StaticClass(), 8.f, TEXT("8 m giant") },
		{ AEnemyCreature::StaticClass(), -1.f, TEXT("brute with the axe") }, { ASnakeEnemy::StaticClass(), 0.f, TEXT("snake") }, { ASpiderEnemy::StaticClass(), 0.f, TEXT("spider") } };
	// The player at the very end of the pier and half way; they come from the grass straight behind it and from the shore well beside it.
	for (const auto& K : Kinds)
	{
		for (const float Out : { 14.f, 6.f })
		{
			for (const float Beside : { 0.f, 25.f })
			{
				const float DeckZ = Test.Lake->GetActorLocation().Z + FLakeTerrain::PierDeckZMetres * 100.f;
				const FVector Stand(Origin + (Shore - In * Out) * 100.f, DeckZ + Player->GetSimpleCollisionHalfHeight() + 6.f);
				Player->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
				Player->GetCharacterMovement()->StopMovementImmediately();
				Player->SetHealth(1000.f);
				const FVector2D XY = Origin + (Shore + In * 16.f + Along * Beside) * 100.f;
				const float Scale = K.Metres < 0.f ? CastleSurvivalRules::BossBrute::Scale : FMath::Max(1.f, K.Metres / 2.f);
				const FTransform At(FVector(XY, Test.Lake->GetGroundZ(XY) + 90.f * Scale + 25.f));
				AEnemyBase* E = Test.World->SpawnActorDeferred<AEnemyBase>(K.Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				if (AEnemyCreature* C = Cast<AEnemyCreature>(E))
				{
					if (K.Metres < 0.f)
					{
						C->MakeCastleBossBrute();
					}
					else if (K.Metres > 0.f)
					{
						C->SetKind(EEnemyKind::Giant, K.Metres);
					}
				}
				E->FinishSpawning(At);
				float CloseHit = -1.f, Nearest = 1000.f;
				bool bOnDeck = true;
				for (int32 i = 0; i < 60 * 40 && CloseHit < 0.f; ++i)
				{
					Test.Step();
					const float Apart = FVector::Dist2D(E->GetActorLocation(), Player->GetActorLocation()) / 100.f;
					Nearest = FMath::Min(Nearest, Apart);
					// A blow, not the spear or stone thrown from the bank.
					CloseHit = Apart < 2.f + 2.f * Scale && Player->GetHealth() < Player->GetMaxHealth() ? i / 60.f : CloseHit;
					if (i == 30)
					{
						bOnDeck = Player->GetHealth() > 0.f && Player->GetActorLocation().Z > DeckZ;
					}
					if (CloseHit < 0.f && !Player->IsDead())
					{
						Player->SetHealth(1000.f);
					}
				}
				TestTrue(TEXT("the player stands on the pier unharmed"), bOnDeck);
				const FString What = FString::Printf(TEXT("%s hits the player %.0f m out on the pier (from %.0f m beside it): after %.1f s, nearest %.1f m, wading %d, dead %d"), K.Name, Out, Beside, CloseHit, Nearest, E->IsWading(), Player->IsDead());
				AddInfo(What);
				TestTrue(What, CloseHit > 0.f);
				E->Destroy();
				Player->Revive(Test.Lake->GetPlayerSpawnTransform());
			}
		}
	}
	return true;
}

#endif
