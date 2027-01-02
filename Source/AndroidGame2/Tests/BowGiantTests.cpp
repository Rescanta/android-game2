#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyGunner.h"
#include "Audio/SoundSynth.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Enemy/BowGiant.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/MosquitoEnemy.h"
#include "Enemy/SpiderEnemy.h"
#include "Enemy/TreeEnemy.h"
#include "Enemy/SnakeEnemy.h"
#include "Enemy/SpearProjectile.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/SpawnRules.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WallBlock.h"
#include "Player/Weapons.h"
#include "World/FallenTree.h"
#include "World/LakeWorld.h"

namespace BowGiantTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FBowTestWorld
	{
		UWorld* World = nullptr;
		FBowTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BowGiantTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
		}
		~FBowTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Step()
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowGiantBrainTest, "AndroidGame2.Enemy.BowGiantBrain", BowGiantTestsLocal::Flags)
bool FBowGiantBrainTest::RunTest(const FString& Parameters)
{
	using EState = FBowGiantBrain::EState;
	TestEqual(TEXT("5x a 6 m giant's health"), BowGiantRules::Health(), SpawnRules::GiantHealth(6.f) * 5.f);
	TestTrue(TEXT("5 drumsticks, 20% each"), BowGiantRules::Drumsticks == 5 && FMath::IsNearlyEqual(BowGiantRules::HealPerDrumstick, 0.2f));
	TestEqual(TEXT("arrows stay 30 s"), BowGiantRules::ArrowStaysSeconds, 30.f);
	// The arrow's flat range covers the whole map corner to corner.
	TestTrue(TEXT("shoots across the whole map"), FMath::Square(BowGiantRules::ArrowSpeedCmS / 100.f) / 9.8f > 823.f);
	TestTrue(TEXT("the ground shakes near an arrow, not far off"), BowGiantRules::LandingShake(1.f) > 0.5f && BowGiantRules::LandingShake(10.f) > 0.2f && BowGiantRules::LandingShake(20.f) == 0.f);

	auto Shot = [&](float Distance, EState Draw)
	{
		FBowGiantBrain B;
		FEnemySense In;
		In.DistanceToPlayer = Distance;
		In.bLineOfSight = true;
		In.bPlayerAlive = true;
		bool bDrew = false;
		for (int32 i = 0; i < 60 * 12; ++i)
		{
			const FBowGiantBrain::FOutput Out = B.Update(1.f / 60.f, In, 1.f);
			bDrew |= B.State == Draw;
			if (Out.bRelease)
			{
				return bDrew;
			}
		}
		return false;
	};
	TestTrue(TEXT("short shot up close"), Shot(2000.f, EState::DrawNear));
	TestTrue(TEXT("long shot far away"), Shot(25000.f, EState::DrawFar));

	// Hurt below 60%: eats, one drumstick at a time, five in all.
	FBowGiantBrain B;
	FEnemySense In;
	In.DistanceToPlayer = 5000.f;
	In.bLineOfSight = true;
	In.bPlayerAlive = true;
	int32 Ate = 0;
	for (int32 i = 0; i < 60 * 180; ++i)
	{
		Ate += B.Update(1.f / 60.f, In, 0.3f).bAte ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("ate %d drumsticks"), Ate), Ate == 5 && B.Drumsticks == 0);
	// Nothing to eat while he is well.
	FBowGiantBrain Well;
	for (int32 i = 0; i < 60 * 30; ++i)
	{
		TestFalse(TEXT("doesn't eat while well"), Well.Update(1.f / 60.f, In, 0.9f).bAte);
	}

	// Day 14's order: bow giant -> 5 s after his death the fire breathers -> 5 s after the last one's the brute -> the crocodile (LastDay.Crocodile). Not on other days.
	FLakeFinale F;
	F.Start(false);
	TestTrue(TEXT("other days end on their waves"), !F.BlocksDayEnd() && !F.TickFire(100.f, false) && !F.Tick(100.f, false));
	F.Start(true);
	TestTrue(TEXT("nobody else while the giant lives"), F.BlocksDayEnd() && !F.TickFire(1000.f, true) && !F.Tick(1000.f, false));
	float T = 0.f;
	while (T < 60.f && !F.TickFire(0.1f, false))
	{
		T += 0.1f;
	}
	TestTrue(FString::Printf(TEXT("the fire breathers come %.1f s after"), T), T > 4.f && T < 7.f);
	TestFalse(TEXT("no brute before they were there"), F.Tick(1000.f, false));
	F.OnFireCame();
	TestTrue(TEXT("the fire breathers once, no brute while one lives"), !F.TickFire(1000.f, false) && !F.Tick(1000.f, true));
	T = 0.f;
	while (T < 60.f && !F.Tick(0.1f, false))
	{
		T += 0.1f;
	}
	TestTrue(FString::Printf(TEXT("the brute comes %.1f s after"), T), T > 4.f && T < 7.f);
	F.bBruteCame = true;
	TestTrue(TEXT("once"), !F.Tick(10.f, false) && F.BlocksDayEnd());
	F.OnBruteDead();
	TestTrue(TEXT("the crocodile is still to come"), F.BlocksDayEnd() && !F.Tick(10.f, false));
	F.bWon = true;
	TestFalse(TEXT("won"), F.BlocksDayEnd());

	const TArray<int16> Twang = SoundSynth::BowShot();
	TestTrue(TEXT("bow sound audible"), SoundSynth::Peak(Twang) > 8000);

	// The boss brute's leap blow: under him or under the axe, not behind or far aside.
	namespace R = CastleSurvivalRules::BossBrute;
	TestTrue(TEXT("he leaps at them, not over them"), R::LeapDistance(250.f) < 130.f && R::LeapDistance(1000.f) == R::JumpDistanceCm
		&& R::LeapHits(FVector2D(250.f - R::LeapDistance(250.f), 0.f), FVector2D(1.f, 0.f)));
	TestTrue(TEXT("the chop: under it, not behind or beside him or out of reach"), R::ChopHits(FVector2D(300.f, 0.f), FVector2D(1.f, 0.f)) && R::ChopHits(FVector2D(0.f, 138.f), FVector2D(1.f, 0.f))
		&& !R::ChopHits(FVector2D(-140.f, 0.f), FVector2D(1.f, 0.f)) && !R::ChopHits(FVector2D(250.f, 200.f), FVector2D(1.f, 0.f)) && !R::ChopHits(FVector2D(450.f, 0.f), FVector2D(1.f, 0.f)));
	TestTrue(TEXT("axe lands ahead"), R::LeapHits(FVector2D(400.f, 0.f), FVector2D(1.f, 0.f)));
	TestFalse(TEXT("far aside is safe"), R::LeapHits(FVector2D(0.f, 420.f), FVector2D(1.f, 0.f)));
	TestTrue(TEXT("leap progress runs 0 to 1"), R::LeapProgress(0.f, 767.f, 0.f) == 0.f && FMath::IsNearlyEqual(R::LeapProgress(0.78f, 0.f, 300.f), 0.5f, 0.02f)
		&& R::LeapProgress(1.56f, -767.f, 0.f) > 0.97f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowGiantLakeTest, "AndroidGame2.World.BowGiantAndTrees", BowGiantTestsLocal::Flags)
bool FBowGiantLakeTest::RunTest(const FString& Parameters)
{
	BowGiantTestsLocal::FBowTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("lake world"), Lake))
	{
		return false;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FLakeTerrain& T = Lake->GetTerrain();
	TestNotNull(TEXT("boundary exposed"), Lake->GetBoundary());
	TestTrue(FString::Printf(TEXT("%d trees can be felled"), Lake->GetFellableTrees().Num()), Lake->GetFellableTrees().Num() > 30);

	auto Blocked = [&](const FVector& Foot)
	{
		FHitResult Hit;
		return Test.World->SweepSingleByChannel(Hit, Foot + FVector(-300.f, 0.f, 150.f), Foot + FVector(300.f, 0.f, 150.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(20.f));
	};
	auto Spawn = [&](const FVector2D& XYm, float Scale, TFunctionRef<void(AEnemyCreature*)> Make)
	{
		const FVector2D XY = FVector2D(Origin) + XYm * 100.f;
		const FTransform At(FRotator::ZeroRotator, FVector(XY, Lake->GetGroundZ(XY) + 90.f * Scale + 25.f));
		AEnemyCreature* C = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Make(C);
		C->FinishSpawning(At);
		return C;
	};
	auto Target = [&](const FVector2D& XYm)
	{
		const FVector2D XY = FVector2D(Origin) + XYm * 100.f;
		FActorSpawnParameters Always; // one of the yard's boulders may lie right there
		Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AAllyGunner* G = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), FVector(XY, Lake->GetGroundZ(XY) + 110.f), FRotator::ZeroRotator, Always);
		G->SetCastleAlly(true, 1.e6f);
		G->GetCharacterMovement()->DisableMovement();
		return G;
	};

	// A tree falls with one blow: the trunk no longer blocks, a copy topples; a new day has it back.
	{
		int32 Tree = INDEX_NONE;
		for (int32 i = 0; i < Lake->GetFellableTrees().Num() && Tree == INDEX_NONE; ++i)
		{
			Tree = Blocked(Lake->GetFellableTrees()[i].MeshT.GetLocation()) ? i : INDEX_NONE;
		}
		if (TestTrue(TEXT("a tree that blocks the way"), Tree != INDEX_NONE))
		{
			const ALakeWorld::FFellableTree Info = Lake->GetFellableTrees()[Tree];
			const FVector Foot = Info.MeshT.GetLocation();
			TestEqual(TEXT("found by its trunk"), Lake->FindTree(Info.Trunk.Get(), Foot + FVector(20.f, 0.f, 100.f)), Tree);
			TestTrue(TEXT("falls"), Lake->FellTree(Tree, FVector(1.f, 0.f, 0.f)));
			TestFalse(TEXT("only once"), Lake->FellTree(Tree, FVector(1.f, 0.f, 0.f)));
			TestFalse(TEXT("the way is free"), Blocked(Foot));
			TActorIterator<AFallenTree> It(Test.World);
			TestTrue(TEXT("it topples"), bool(It));
			for (int32 i = 0; i < 120; ++i)
			{
				Test.Step();
			}
			TestTrue(TEXT("and lies there"), It && It->GetTilt() > 75.f);
			Lake->RestoreTrees();
			TestTrue(TEXT("stands again on a new day"), Blocked(Foot) && Lake->FindTree(Info.Trunk.Get(), Foot) == Tree);
		}
	}

	// Giants cut their way: a tree in the way goes down with one blow, a wall-gun wall with three.
	{
		int32 Best = INDEX_NONE;
		FVector2D From = FVector2D::ZeroVector, To = FVector2D::ZeroVector;
		for (int32 i = 0; i < Lake->GetFellableTrees().Num() && Best == INDEX_NONE; ++i)
		{
			const FVector2D P = FVector2D(Lake->GetFellableTrees()[i].TrunkT.GetLocation() - Origin) / 100.f;
			const FVector2D In = T.InlandNormal(P.X, P.Y), Along(-In.Y, In.X);
			From = P - Along * 7.f;
			To = P + Along * 9.f;
			FHitResult Hit;
			const FVector A(FVector2D(Origin) + From * 100.f, Lake->GetGroundZ(FVector2D(Origin) + From * 100.f) + 300.f);
			const FVector B(FVector2D(Origin) + To * 100.f, Lake->GetGroundZ(FVector2D(Origin) + To * 100.f) + 300.f);
			if (T.DistanceInsideBoundary(P.X, P.Y) > 6.f && T.IsWalkable(From.X, From.Y) && T.IsWalkable(To.X, To.Y) && !T.IsNearHut(P.X, P.Y, 15.f)
				&& Test.World->SweepSingleByChannel(Hit, A, B, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f)) && Lake->FindTree(Hit.GetComponent(), Hit.ImpactPoint) == i)
			{
				Best = i;
			}
		}
		if (TestTrue(TEXT("a tree to walk into"), Best != INDEX_NONE))
		{
			AAllyGunner* G = Target(To);
			AEnemyCreature* Giant = Spawn(From, 5.f / 1.8f, [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Giant, 5.f); });
			float FelledAt = -1.f;
			for (int32 i = 0; i < 60 * 10 && FelledAt < 0.f; ++i)
			{
				Test.Step();
				FelledAt = Lake->GetFellableTrees()[Best].bFelled ? i / 60.f : -1.f;
			}
			TestTrue(FString::Printf(TEXT("the giant felled the tree in his way at %.1f s"), FelledAt), FelledAt > 0.f);
			Giant->Destroy();
			G->Destroy();
			Lake->RestoreTrees();
		}
	}
	{
		// On the open grass by the spawn: giant, wall 6 m ahead, someone behind it.
		const FVector2D P = T.PlayerSpawnXY();
		const FVector2D In = T.InlandNormal(P.X, P.Y), Along(-In.Y, In.X);
		AAllyGunner* G = Target(P + Along * 12.f);
		const FVector2D WallXY = FVector2D(Origin) + (P + Along * 5.f) * 100.f;
		AWallBlock* Wall = AWallBlock::Raise(Test.World, FVector(WallXY, Lake->GetGroundZ(WallXY)), FVector(In, 0.f).Rotation().Yaw, 0.f, 1400.f);
		for (int32 i = 0; i < 90; ++i)
		{
			Test.Step(); // it rises first
		}
		AEnemyCreature* Giant = Spawn(P - Along * 2.f, 5.f / 1.8f, [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Giant, 5.f); });
		int32 MaxStrikes = 0;
		float DownAt = -1.f;
		FString Path;
		for (int32 i = 0; i < 60 * 20 && DownAt < 0.f; ++i)
		{
			Test.Step();
			if (IsValid(Wall))
			{
				MaxStrikes = FMath::Max(MaxStrikes, Wall->GetStrikes());
			}
			if (i % 30 == 0)
			{
				const FVector2D L = (FVector2D(Giant->GetActorLocation() - Origin) / 100.f - P);
				Path += FString::Printf(TEXT("(%.1f %.1f) "), FVector2D::DotProduct(L, Along), FVector2D::DotProduct(L, In));
			}
			DownAt = !IsValid(Wall) || Wall->IsCrumbling() ? i / 60.f : -1.f;
		}
		TestTrue(FString::Printf(TEXT("the giant broke the wall with %d blows at %.1f s (he is %.1f m from it): %s"), MaxStrikes, DownAt,
			FVector2D::Distance(FVector2D(Giant->GetActorLocation()), WallXY) / 100.f, *Path), MaxStrikes == 3 && DownAt > 0.f);
		Giant->Destroy();
		G->Destroy();
		// One arrow of the giant with the bow brings a whole wall down.
		AWallBlock* Fresh = AWallBlock::Raise(Test.World, FVector(WallXY, Lake->GetGroundZ(WallXY)), FVector(In, 0.f).Rotation().Yaw, 0.f, 1400.f);
		for (int32 i = 0; i < 90; ++i)
		{
			Test.Step();
		}
		const FVector From = FVector(WallXY - Along * 1200.f, Lake->GetGroundZ(WallXY) + 150.f);
		const FVector Speed = FVector(Along, 0.f) * BowGiantRules::ArrowSpeedCmS;
		TestFalse(TEXT("the new wall stands"), Fresh->IsCrumbling());
		ASpearProjectile* Arrow = Test.World->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), From, Speed.Rotation());
		Arrow->LaunchGiantArrow(Speed, nullptr);
		for (int32 i = 0; i < 30 && IsValid(Fresh) && !Fresh->IsCrumbling(); ++i)
		{
			Test.Step();
		}
		TestTrue(TEXT("one arrow brings the wall down"), !IsValid(Fresh) || Fresh->IsCrumbling());
		if (IsValid(Arrow))
		{
			Arrow->Destroy(); // out of the way of the boss's own arrows below
		}
	}

	// The giant with the bow and the brute walk out of the woods, through the invisible wall, onto the grass.
	const FVector2D Player = T.PlayerSpawnXY();
	AAllyGunner* Victim = Target(Player);
	// Nobody roars before he is out of the fog: an ordinary giant, then the two bosses below.
	auto FirstRoar = [&](AEnemyCreature* C, float Seconds)
	{
		for (int32 i = 0; i < 60 * Seconds && C->NumRoars() == 0; ++i)
		{
			Test.Step();
		}
		const FVector P = (C->GetActorLocation() - Origin) / 100.f;
		const float Inside = T.DistanceInsideBoundary(P.X, P.Y);
		TestTrue(FString::Printf(TEXT("first roar (%d) %.1f m inside, out of the fog"), C->NumRoars(), Inside), C->NumRoars() == 1 && !C->IsEntering() && Inside > 2.f);
	};
	for (const int32 Who : { 0, 1, 2 })
	{
		FRandomStream Rng(5);
		SpawnRules::FWoodsEntry E;
		SpawnRules::ChooseAcrossEntry(T, Rng, E);
		AEnemyCreature* C = Spawn(E.From, Who == 2 ? CastleSurvivalRules::BossBrute::Scale : 6.f / 1.8f, [&](AEnemyCreature* G)
		{
			if (Who == 0) { G->SetKind(EEnemyKind::Giant, 6.f); } else if (Who == 1) { G->MakeBowGiant(); } else { G->MakeCastleBossBrute(); }
		});
		C->EnterFromWoods(FVector2D(Origin) + E.Entry * 100.f);
		if (Who > 0)
		{
			C->RoarOnArrival();
		}
		FirstRoar(C, 40.f);
		C->Destroy();
	}
	for (const bool bBrute : { false, true })
	{
		FRandomStream Rng(bBrute ? 5 : 3);
		SpawnRules::FWoodsEntry E;
		SpawnRules::ChooseAcrossEntry(T, Rng, E);
		AEnemyCreature* Boss = Spawn(E.From, bBrute ? CastleSurvivalRules::BossBrute::Scale : 6.f / 1.8f, [&](AEnemyCreature* C) { if (bBrute) { C->MakeCastleBossBrute(); } else { C->MakeBowGiant(); } });
		Boss->EnterFromWoods(FVector2D(Origin) + E.Entry * 100.f);
		float InAt = -1.f, ShotAt = -1.f;
		const float Before = Victim->GetHealth();
		FString Name = bBrute ? TEXT("brute") : TEXT("bow giant");
		TestTrue(Name + TEXT(" hidden outside at first"), Boss->IsEntering());
		if (!bBrute)
		{
			TestTrue(TEXT("has his own model"), Boss->IsBowGiant() && Boss->UsesModel() && Boss->GetModel()->GetSkeletalMeshAsset()->GetName().Contains(TEXT("BowGiant")));
			TestEqual(TEXT("5x health"), Boss->GetMaxHealth(), BowGiantRules::Health());
		}
		int32 Landed = 0;
		for (int32 i = 0; i < 60 * (bBrute ? 8 : 25); ++i)
		{
			Test.Step();
			const FVector2D P = FVector2D(Boss->GetActorLocation() - Origin) / 100.f;
			InAt = InAt < 0.f && !Boss->IsEntering() && T.DistanceInsideBoundary(P.X, P.Y) > 1.f ? i / 60.f : InAt;
			for (TActorIterator<ASpearProjectile> It(Test.World); It; ++It)
			{
				ShotAt = ShotAt < 0.f ? i / 60.f : ShotAt;
				if (!bBrute && It->HasLanded())
				{
					Landed = 1;
					TestTrue(FString::Printf(TEXT("a landed arrow stays 30 s (%.2f)"), It->GetLifeSpan()), It->GetLifeSpan() > 5.f && It->GetLifeSpan() <= 30.01f);
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s out of the woods at %.1f s (entry %.0f m away)"), *Name, InAt, FVector2D::Distance(E.Entry, Player)), InAt > 0.f && InAt < 6.f);
		if (!bBrute)
		{
			TestTrue(FString::Printf(TEXT("shot at %.1f s; arrow landed %d or hit (%.0f)"), ShotAt, Landed, Before - Victim->GetHealth()), ShotAt > InAt && (Landed > 0 || Victim->GetHealth() < Before));
			UGameplayStatics::ApplyDamage(Boss, Boss->GetMaxHealth() * 0.7f, nullptr, nullptr, UDamageType::StaticClass());
			const float Hurt = Boss->GetHealth();
			for (int32 i = 0; i < 60 * 14; ++i)
			{
				Test.Step();
			}
			TestTrue(FString::Printf(TEXT("ate a drumstick: %.0f -> %.0f, %d left"), Hurt, Boss->GetHealth(), Boss->GetBowBrain().Drumsticks),
				FMath::IsNearlyEqual(Boss->GetHealth() - Hurt, Boss->GetMaxHealth() * 0.2f, 1.f) && Boss->GetBowBrain().Drumsticks == 4);
			UGameplayStatics::ApplyDamage(Boss, Boss->GetMaxHealth() * 10.f, nullptr, nullptr, UDamageType::StaticClass());
			TestTrue(TEXT("dies"), Boss->IsDead());
			Test.Step();
		}
		Boss->Destroy();
	}

	// Confused (the confusion gun): his arrows go for the other enemies and never hurt the player's side.
	{
		for (TActorIterator<ASpearProjectile> It(Test.World); It; ++It)
		{
			It->Destroy();
		}
		const FVector2D In = T.InlandNormal(Player.X, Player.Y), Along(-In.Y, In.X);
		AEnemyCreature* Boss = Spawn(Player - Along * 8.f, 6.f / 1.8f, [](AEnemyCreature* C) { C->MakeBowGiant(); });
		AEnemyCreature* Prey = Spawn(Player + Along * 14.f, 4.f / 1.8f, [](AEnemyCreature* C) { C->SetKind(EEnemyKind::Giant, 4.f); });
		Boss->Confuse();
		const float Before = Victim->GetHealth(), PreyBefore = Prey->GetHealth();
		for (int32 i = 0; i < 60 * 12 && Prey->GetHealth() >= PreyBefore; ++i)
		{
			Test.Step();
			Prey->SetActorLocation(FVector(FVector2D(Origin) + (Player + Along * 14.f) * 100.f, Prey->GetActorLocation().Z));
		}
		TestTrue(FString::Printf(TEXT("a confused bow giant shoots the other enemies (%.0f -> %.0f)"), PreyBefore, Prey->GetHealth()), Prey->GetHealth() < PreyBefore);
		TestTrue(TEXT("... with full ally damage x the confusion factor, not to the player's side"), Victim->GetHealth() >= Before - 200.f);
		TestTrue(TEXT("can be swapped once out of the woods"), Boss->CanBeSwapped());
		Boss->EnterFromWoods(FVector2D(Origin));
		TestFalse(TEXT("not while he is in the woods"), Boss->CanBeSwapped());
		Boss->Destroy();
		Prey->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAcrossFogTest, "AndroidGame2.World.AcrossFromFog", BowGiantTestsLocal::Flags)
bool FAcrossFogTest::RunTest(const FString& Parameters)
{
	BowGiantTestsLocal::FBowTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("lake world"), Lake))
	{
		return false;
	}
	const FVector2D Origin(Lake->GetActorLocation());
	const FLakeTerrain& T = Lake->GetTerrain();
	FRandomStream Rng(33);
	// Always across the lake from the starting point, many different places, and so deep in the fog that even a player standing right at
	// it there sees nothing of the biggest ones (8 m giants, half as wide).
	TSet<int32> Places;
	const FVector2D Start = T.PlayerSpawnXY();
	for (int32 i = 0; i < 200; ++i)
	{
		SpawnRules::FWoodsEntry E;
		if (TestTrue(TEXT("a place"), SpawnRules::ChooseAcrossEntry(T, Rng, E)))
		{
			TestTrue(TEXT("well behind the solid fog"), T.DistanceInsideBoundary(E.From.X, E.From.Y) < -(FLakeTerrain::FogDepth + 6.f));
			TestTrue(TEXT("across the lake from the start"), FVector2D::Distance(E.Entry, Start) > SpawnRules::MinDistance);
			Places.Add(FMath::RoundToInt(E.From.X / 5.f) * 1000 + FMath::RoundToInt(E.From.Y / 5.f));
		}
	}
	TestTrue(FString::Printf(TEXT("many places (%d)"), Places.Num()), Places.Num() >= 8);
	TestTrue(TEXT("flyers start below the top of the fog"), SpawnRules::FlyStartMaxHeight + 5.f < FLakeTerrain::FogSolidMetres);
	// Mission 10's five places: across the lake too, well apart from each other.
	const TArray<SpawnRules::FWoodsEntry> Five = SpawnRules::FiveAcross(T);
	TestEqual(TEXT("five places"), Five.Num(), SpawnRules::FivePlaces);
	for (int32 i = 0; i < Five.Num(); ++i)
	{
		TestTrue(TEXT("well behind the solid fog"), T.DistanceInsideBoundary(Five[i].From.X, Five[i].From.Y) < -(FLakeTerrain::FogDepth + 6.f));
		TestTrue(TEXT("across the lake from the start"), FVector2D::Distance(Five[i].Entry, Start) > SpawnRules::MinDistance);
		const float Apart = i > 0 ? FVector2D::Distance(Five[i].Entry, Five[i - 1].Entry) : 100.f;
		TestTrue(FString::Printf(TEXT("place %d (%.0f, %.0f): %.0f m from the last"), i, Five[i].Entry.X, Five[i].Entry.Y, Apart), Apart > 12.f);
	}
	// Day 6's trees: 20 at a time, all round the map, wherever the player stands.
	for (int32 i = 0; i < 12; ++i)
	{
		const float Theta = -UE_PI + i * UE_TWO_PI / 12.f;
		const FVector2D P = i == 0 ? T.PlayerSpawnXY() : T.PointAt(Theta, T.PathOffset(Theta));
		TSet<int32> Eighths;
		for (int32 k = 0; k < 20; ++k)
		{
			SpawnRules::FWoodsEntry E;
			if (TestTrue(TEXT("a place for every tree"), SpawnRules::ChooseAroundEntry(T, P, i * 20 + k, E)))
			{
				TestTrue(TEXT("behind the solid fog, not at the player"), T.DistanceInsideBoundary(E.From.X, E.From.Y) < -FLakeTerrain::FogDepth && FVector2D::Distance(E.Entry, P) >= SpawnRules::AroundMinDistance);
				float At = 0.f;
				T.ShoreDistance(E.Entry.X, E.Entry.Y, &At);
				Eighths.Add(FMath::FloorToInt((At + UE_PI) / UE_TWO_PI * 7.999f));
			}
		}
		TestTrue(FString::Printf(TEXT("from all sides (%d of 8)"), Eighths.Num()), Eighths.Num() >= 7);
	}

	// Missions 9, 12, 13: 4 of 5 from the fog near the player, the rest across the lake from them, wherever they stand on the grass.
	for (int32 i = 0; i < 25; ++i)
	{
		const float Theta = -UE_PI + i / 2 * UE_TWO_PI / 12.f;
		const FVector2D P = i == 24 ? T.PlayerSpawnXY() : T.PointAt(Theta, i % 2 ? T.PathOffset(Theta) : T.BoundaryDistance(Theta) - 5.f);
		if (T.IsNearLakeCastle(P.X, P.Y, 15.f))
		{
			continue; // (inside its walls they come from across the lake)
		}
		SpawnRules::FCloseShare Share;
		int32 Close = 0, Turn = 0;
		float Nearest = 1.e6f;
		for (int32 k = 0; k < 360; ++k)
		{
			Nearest = FMath::Min(Nearest, float(FVector2D::Distance(T.PointAt(k * UE_TWO_PI / 360.f, T.BoundaryDistance(k * UE_TWO_PI / 360.f) - SpawnRules::WoodsEntryInside), P)));
		}
		for (int32 k = 0; k < 20; ++k)
		{
			const ESpawnFrom From = Share.Next(Rng);
			SpawnRules::FWoodsEntry E;
			if (TestTrue(TEXT("a place"), SpawnRules::ChooseEntry(T, P, From, Turn, Rng, E)))
			{
				const float Dist = FVector2D::Distance(E.Entry, P);
				TestTrue(TEXT("well behind the solid fog"), T.DistanceInsideBoundary(E.From.X, E.From.Y) < -FLakeTerrain::FogDepth);
				TestTrue(FString::Printf(TEXT("place %d: %.0f m away"), i, Dist), From == ESpawnFrom::PlayerClose ? Dist >= SpawnRules::CloseMin : Dist > SpawnRules::MinDistance);
				Close += From == ESpawnFrom::PlayerClose && Dist < SpawnRules::CloseGiveUp ? 1 : 0;
			}
		}
		// The nearest fog of all (mission 9's runners).
		SpawnRules::FWoodsEntry N;
		const bool bNear = SpawnRules::ChooseCloseEntry(T, P, true, Rng, N);
		const float Dist = bNear ? FVector2D::Distance(N.Entry, P) : -1.f;
		AddInfo(FString::Printf(TEXT("place %d: %d of 20 close, the nearest fog %.0f m, the runner's %.0f m"), i, Close, Nearest, Dist));
		TestTrue(FString::Printf(TEXT("place %d: 80%% close (%d of 20)"), i, Close), Close == 16);
		TestTrue(FString::Printf(TEXT("place %d: the runner's %.0f m (nearest %.0f)"), i, Dist, Nearest), Dist >= SpawnRules::AroundMinDistance && Dist < FMath::Max(Nearest, SpawnRules::AroundMinDistance) + 25.f);
	}

	// Every kind that comes that way gets out of the fog by itself (not put on the grass) and stays in from then on.
	AAllyGunner* Victim = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Lake->GetPlayerSpawnTransform());
	Victim->SetCastleAlly(true, 1.e6f);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);
	const EEnemyKind Kinds[] = { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Giant, EEnemyKind::Flyer, EEnemyKind::Snake, EEnemyKind::Tree, EEnemyKind::Sentinel, EEnemyKind::Spider, EEnemyKind::Mosquito, EEnemyKind::Anaconda };
	const FVector2D Player = T.PlayerSpawnXY();
	for (const EEnemyKind Kind : Kinds)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			SpawnRules::FWoodsEntry E;
			if (!TestTrue(TEXT("a place"), SpawnRules::ChooseAcrossEntry(T, Rng, E)))
			{
				continue;
			}
			UClass* Class = Kind == EEnemyKind::Snake || Kind == EEnemyKind::Anaconda ? ASnakeEnemy::StaticClass() : Kind == EEnemyKind::Tree || Kind == EEnemyKind::Sentinel ? ATreeEnemy::StaticClass()
				: Kind == EEnemyKind::Spider ? ASpiderEnemy::StaticClass() : Kind == EEnemyKind::Mosquito ? AMosquitoEnemy::StaticClass() : AEnemyCreature::StaticClass();
			const FVector2D From = Origin + E.From * 100.f;
			const float GroundZ = Lake->GetGroundZ(From);
			const FTransform At(FVector(E.Entry - E.From, 0.f).Rotation(), FVector(From, GroundZ));
			AEnemyBase* C = Test.World->SpawnActorDeferred<AEnemyBase>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
			if (AEnemyCreature* Creature = Cast<AEnemyCreature>(C))
			{
				Creature->SetKind(Kind, 4.f + i * 1.3f);
			}
			if (Kind == EEnemyKind::Sentinel)
			{
				CastChecked<ATreeEnemy>(C)->MakeSentinel();
			}
			if (Kind == EEnemyKind::Anaconda)
			{
				CastChecked<ASnakeEnemy>(C)->MakeAnaconda();
			}
			const bool bFlies = Kind == EEnemyKind::Flyer || Kind == EEnemyKind::Mosquito;
			FTransform Final = At;
			Final.AddToTranslation(FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f + (bFlies ? 500.f : 0.f)));
			C->FinishSpawning(Final);
			C->EnterFromWoods(Origin + E.Entry * 100.f);
			auto Inside = [&]() { const FVector2D P = (FVector2D(C->GetActorLocation()) - Origin) / 100.f; return T.DistanceInsideBoundary(P.X, P.Y); };
			TestTrue(TEXT("starts in the fog"), Inside() < -FLakeTerrain::FogDepth + 0.5f);
			float InAt = -1.f, MaxStep = 0.f, Least = 100.f;
			for (int32 Frame = 0; Frame < 60 * 24; ++Frame)
			{
				const FVector Before = C->GetActorLocation();
				Test.Step();
				MaxStep = FMath::Max(MaxStep, float(FVector::Dist2D(Before, C->GetActorLocation())));
				InAt = InAt < 0.f && !C->IsEntering() ? Frame / 60.f : InAt;
				Least = InAt >= 0.f ? FMath::Min(Least, Inside()) : Least;
			}
			const FString What = FString::Printf(TEXT("kind %d, %d: in at %.1f s, longest step %.0f cm, then at least %.1f m inside"), int32(Kind), i, InAt, MaxStep, Least);
			UE_LOG(LogTemp, Display, TEXT("Across %s"), *What);
			TestTrue(What, InAt > 0.f && InAt < 15.f && MaxStep < 120.f && Least > 0.f);
			C->Destroy();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossBruteAxeTest, "AndroidGame2.Enemy.BossBruteAxe", BowGiantTestsLocal::Flags)
bool FBossBruteAxeTest::RunTest(const FString& Parameters)
{
	namespace B = CastleSurvivalRules::BossBrute;
	BowGiantTestsLocal::FBowTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("lake world"), Lake))
	{
		return false;
	}
	const FVector2D Origin(Lake->GetActorLocation());
	const FVector2D P = Lake->GetTerrain().PlayerSpawnXY();
	const FVector2D In = Lake->GetTerrain().InlandNormal(P.X, P.Y), Along(-In.Y, In.X);
	auto Ground = [&](const FVector2D& XYm) { const FVector2D XY = Origin + XYm * 100.f; return FVector(XY, Lake->GetGroundZ(XY)); };
	auto Boss = [&](const FVector& Feet, const FVector2D& Facing)
	{
		const FTransform At(FVector(Facing, 0.f).Rotation(), Feet + FVector(0, 0, 90.f * B::Scale + 5.f));
		AEnemyCreature* C = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		C->MakeCastleBossBrute();
		C->FinishSpawning(At);
		return C;
	};
	auto Ally = [&](const FVector2D& XYm, float Health)
	{
		AAllyGunner* G = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Ground(XYm) + FVector(0, 0, 95.f), FRotator::ZeroRotator);
		G->SetCastleAlly(true, Health);
		G->SetActorTickEnabled(false); // stands there
		return G;
	};

	// Too close for the axe (touching him, behind him, against a wall, under his feet): one blow, and it kills all the same.
	enum class ECase { Front, Behind, Wall, OnHead, Reach };
	for (const ECase Case : { ECase::Front, ECase::Behind, ECase::Wall, ECase::OnHead, ECase::Reach })
	{
		const TCHAR* Name = Case == ECase::Front ? TEXT("touching him") : Case == ECase::Behind ? TEXT("at his back") : Case == ECase::Wall ? TEXT("against a wall")
			: Case == ECase::OnHead ? TEXT("he stands on their head") : TEXT("where the axe lands");
		AWallBlock* Wall = nullptr;
		if (Case == ECase::Wall)
		{
			Wall = AWallBlock::Raise(Test.World, Ground(P + Along * 2.2f), FVector(In, 0.f).Rotation().Yaw, 0.f, 1400.f);
			for (int32 i = 0; i < 90; ++i)
			{
				Test.Step();
			}
		}
		AAllyGunner* G = Ally(P + Along * (Case == ECase::OnHead ? 0.f : Case == ECase::Reach ? 2.6f : 1.42f), 1020.f);
		AEnemyCreature* C = Boss(Ground(P) + FVector(0, 0, Case == ECase::OnHead ? 195.f : 0.f), Case == ECase::Behind ? -Along : Along);
		float DeadAt = -1.f, HitFrom = 0.f;
		int32 Blows = 0;
		FString Path;
		for (int32 i = 0; i < 60 * 5 && DeadAt < 0.f; ++i)
		{
			const float Before = G->GetHealth();
			Test.Step();
			Blows += G->GetHealth() < Before ? 1 : 0;
			const FVector D = G->GetActorLocation() - C->GetActorLocation();
			if (i % 15 == 0)
			{
				Path += FString::Printf(TEXT("(%.1f, %.1f up) "), D.Size2D() / 100.f, -D.Z / 100.f);
			}
			if (G->IsDead())
			{
				DeadAt = i / 60.f;
				HitFrom = D.Size2D();
			}
		}
		TestTrue(FString::Printf(TEXT("%s: dead at %.2f s, %d blow(s), struck %.0f cm from him: %s"), Name, DeadAt, Blows, HitFrom, *Path),
			DeadAt > 0.f && DeadAt < (Case == ECase::OnHead ? 4.f : 2.5f) && Blows == 1);
		if (Case == ECase::Front || Case == ECase::Behind)
		{
			TestTrue(FString::Printf(TEXT("%s: pushed out to where the axe lands (%.0f cm)"), Name, HitFrom), FMath::Abs(HitFrom - B::AxeReachCm) < 50.f);
		}
		C->Destroy();
		G->Destroy();
		if (Wall)
		{
			Wall->Destroy();
		}
	}

	// Shot at all the time he comes on exactly as fast as when he is left alone.
	float Walked[2] = { 0.f, 0.f };
	for (int32 Shot = 0; Shot < 2; ++Shot)
	{
		AAllyGunner* G = Ally(P + Along * 34.f, 1.e6f);
		AEnemyCreature* C = Boss(Ground(P), Along);
		TestEqual(TEXT("his health"), C->GetHealth(), 150000.f);
		const FVector From = C->GetActorLocation();
		for (int32 i = 0; i < 120; ++i)
		{
			if (Shot)
			{
				UGameplayStatics::ApplyDamage(C, 50.f, nullptr, nullptr, UDamageType::StaticClass());
			}
			Test.Step();
		}
		Walked[Shot] = FVector::Dist2D(C->GetActorLocation(), From);
		C->Destroy();
		G->Destroy();
	}
	TestTrue(FString::Printf(TEXT("doesn't slow down under fire: %.0f cm, %.0f cm when shot"), Walked[0], Walked[1]), Walked[0] > 800.f && Walked[1] > Walked[0] * 0.97f);
	return true;
}

#endif
