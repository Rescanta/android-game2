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

	// Day 12's order: bow giant -> 5 s after his death the brute -> the crocodile (LastDay.Crocodile). Not on other days.
	FLakeFinale F;
	F.Start(false);
	TestTrue(TEXT("other days end on their waves"), !F.BlocksDayEnd() && !F.Tick(100.f, false));
	F.Start(true);
	TestTrue(TEXT("no brute while the giant lives"), F.BlocksDayEnd() && !F.Tick(1000.f, true));
	float T = 0.f;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWoodsEntryTest, "AndroidGame2.Game.WoodsEntry", BowGiantTestsLocal::Flags)
bool FWoodsEntryTest::RunTest(const FString& Parameters)
{
	const FLakeTerrain T;
	FRandomStream Rng(7);
	const FVector2D Player = T.PlayerSpawnXY();
	const float Yaw = FMath::DegreesToRadians(T.PlayerSpawnYawDegrees());
	int32 InView = 0;
	for (int32 i = 0; i < 60; ++i)
	{
		const bool bNear = i % 2 == 0;
		SpawnRules::FWoodsEntry E;
		if (!TestTrue(TEXT("found"), SpawnRules::ChooseWoodsEntry(T, Player, FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw)), bNear ? 45.f : 110.f, bNear ? 110.f : 330.f, Rng, E)))
		{
			return false;
		}
		TestTrue(TEXT("starts outside, in the fog, still on the ground"), T.DistanceInsideBoundary(E.From.X, E.From.Y) < -3.f && T.DistanceInsideBoundary(E.From.X, E.From.Y) > -FLakeTerrain::FogDepth);
		TestTrue(TEXT("comes out on the grass"), T.IsWalkable(E.Entry.X, E.Entry.Y) && !T.IsNearHut(E.Entry.X, E.Entry.Y));
		const FVector2D To = E.Entry - Player;
		InView += FVector2D::DotProduct(To.GetSafeNormal(), FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw))) > 0.8f ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("mostly where the player looks (%d / 60)"), InView), InView >= 30);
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
	const float Yaw = FMath::DegreesToRadians(T.PlayerSpawnYawDegrees());
	AAllyGunner* Victim = Target(Player);
	for (const bool bBrute : { false, true })
	{
		FRandomStream Rng(bBrute ? 5 : 3);
		SpawnRules::FWoodsEntry E;
		SpawnRules::ChooseWoodsEntry(T, Player, FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw)), bBrute ? 45.f : 110.f, bBrute ? 110.f : 330.f, Rng, E);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCloseWoodsTest, "AndroidGame2.World.SpearsFromWoods", BowGiantTestsLocal::Flags)
bool FCloseWoodsTest::RunTest(const FString& Parameters)
{
	// 4 of every 5, mixed up.
	{
		FRandomStream Rng(11);
		SpawnRules::FWoodsShare Share;
		TSet<int32> Places;
		for (int32 Five = 0; Five < 40; ++Five)
		{
			int32 Woods = 0;
			for (int32 i = 0; i < 5; ++i)
			{
				const bool bWoods = Share.IsWoods(Rng);
				TestEqual(TEXT("asked again before it is on the map: the same"), Share.IsWoods(Rng), bWoods);
				Share.Spawned();
				Woods += bWoods ? 1 : 0;
				if (!bWoods)
				{
					Places.Add(i);
				}
			}
			TestEqual(TEXT("80% out of the woods"), Woods, 4);
		}
		TestEqual(TEXT("mixed up"), Places.Num(), 5);
	}

	BowGiantTestsLocal::FBowTestWorld Test;
	ALakeWorld* Lake = Test.World->SpawnActor<ALakeWorld>();
	if (!TestNotNull(TEXT("lake world"), Lake))
	{
		return false;
	}
	const FVector2D Origin(Lake->GetActorLocation());
	const FLakeTerrain& T = Lake->GetTerrain();
	FRandomStream Rng(21);

	// Wherever the player is on the ring there is a place close by, in the fog where the player can't go.
	int32 Found = 0, Close = 0, Tries = 0;
	FString Without;
	for (int32 i = 0; i < 48; ++i)
	{
		const float Theta = -UE_PI + i * UE_TWO_PI / 48.f;
		const FVector2D Player = i == 0 ? T.PlayerSpawnXY() : T.PointAt(Theta, T.PathOffset(Theta));
		for (int32 k = 0; k < 5; ++k, ++Tries)
		{
			SpawnRules::FWoodsEntry E;
			if (!SpawnRules::ChooseCloseWoodsEntry(T, Player, Rng, E))
			{
				Without += k == 0 ? FString::Printf(TEXT(" %d"), i) : FString();
				TestTrue(TEXT("found at the spawn"), i > 0);
				continue;
			}
			++Found;
			const float D = FVector2D::Distance(E.Entry, Player);
			TestTrue(TEXT("never nearer than 60 m, in the fog or out of it"), FMath::Min(D, FVector2D::Distance(E.From, Player)) >= 60.f);
			Close += D >= SpawnRules::CloseWoodsMin && D <= SpawnRules::CloseWoodsMax ? 1 : 0;
			TestTrue(TEXT("starts in the fog past the invisible wall"), T.DistanceInsideBoundary(E.From.X, E.From.Y) < -3.f);
		}
	}
	TestTrue(FString::Printf(TEXT("found %d / %d, close %d, none at%s"), Found, Tries, Close, *Without), Found >= Tries * 8 / 10 && Close >= Tries * 6 / 10);

	UE_LOG(LogTemp, Display, TEXT("Woods found %d / %d, close %d, none at%s"), Found, Tries, Close, *Without);
	// They really run out through the trees and get to the player.
	AAllyGunner* Victim = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Lake->GetPlayerSpawnTransform());
	Victim->SetCastleAlly(true, 1.e6f);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);
	const EEnemyVariant Variants[] = { EEnemyVariant::Normal, EEnemyVariant::Runner, EEnemyVariant::Brute };
	for (int32 i = 0; i < 15; ++i)
	{
		const float Theta = -UE_PI + i * UE_TWO_PI / 15.f;
		const FVector2D Player = i < 3 ? T.PlayerSpawnXY() : T.PointAt(Theta, T.PathOffset(Theta));
		const FVector2D PlayerCm = Origin + Player * 100.f;
		Victim->SetActorLocation(FVector(PlayerCm, Lake->GetGroundZ(PlayerCm) + 110.f));
		SpawnRules::FWoodsEntry E;
		if (!SpawnRules::ChooseCloseWoodsEntry(T, Player, Rng, E))
		{
			continue;
		}
		const FVector2D From = Origin + E.From * 100.f;
		const FTransform At(FRotator::ZeroRotator, FVector(From, Lake->GetGroundZ(From) + 120.f));
		AEnemyCreature* C = Test.World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		C->SetKind(EEnemyKind::Spear);
		C->SetVariant(Variants[i % 3]);
		C->FinishSpawning(At);
		C->EnterFromWoods(Origin + E.Entry * 100.f);
		const FVector2D Start = FVector2D(C->GetActorLocation() - FVector(Origin, 0.f)) / 100.f;
		TestTrue(TEXT("stands outside at first"), T.DistanceInsideBoundary(Start.X, Start.Y) < -3.f);
		float InAt = -1.f, Came = -1.f;
		for (int32 Frame = 0; Frame < 60 * 40 && Came < 0.f; ++Frame)
		{
			Test.Step();
			InAt = InAt < 0.f && !C->IsEntering() ? Frame / 60.f : InAt;
			Came = FVector::Dist2D(C->GetActorLocation(), Victim->GetActorLocation()) < 350.f ? Frame / 60.f : -1.f;
		}
		const FString What = FString::Printf(TEXT("%d (variant %d): in at %.1f s, at the player (%.0f m) at %.1f s"), i, i % 3, InAt, FVector2D::Distance(E.Entry, Player), Came);
		UE_LOG(LogTemp, Display, TEXT("Woods %s"), *What);
		TestTrue(What, InAt > 0.f && InAt < 6.f && Came > InAt);
		C->Destroy();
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
	// From all round the lake there is a place across it.
	int32 Found = 0;
	for (int32 i = 0; i < 48; ++i)
	{
		const float Theta = -UE_PI + i * UE_TWO_PI / 48.f;
		const FVector2D P = T.PointAt(Theta, T.PathOffset(Theta));
		SpawnRules::FWoodsEntry E;
		if (SpawnRules::ChooseAcrossEntry(T, P, FVector2D(1.f, 0.f), Rng, E))
		{
			++Found;
			TestTrue(TEXT("behind the solid fog"), T.DistanceInsideBoundary(E.From.X, E.From.Y) < -FLakeTerrain::FogDepth);
		}
	}
	TestEqual(TEXT("found everywhere"), Found, 48);

	// Every kind that comes that way gets out of the fog by itself (not put on the grass) and stays in from then on.
	AAllyGunner* Victim = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Lake->GetPlayerSpawnTransform());
	Victim->SetCastleAlly(true, 1.e6f);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);
	const EEnemyKind Kinds[] = { EEnemyKind::Spear, EEnemyKind::Archer, EEnemyKind::Giant, EEnemyKind::Flyer, EEnemyKind::Snake, EEnemyKind::Tree, EEnemyKind::Sentinel, EEnemyKind::Spider, EEnemyKind::Mosquito };
	const FVector2D Player = T.PlayerSpawnXY();
	for (const EEnemyKind Kind : Kinds)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			SpawnRules::FWoodsEntry E;
			if (!TestTrue(TEXT("a place"), SpawnRules::ChooseAcrossEntry(T, Player, FVector2D(1.f, 0.f), Rng, E)))
			{
				continue;
			}
			UClass* Class = Kind == EEnemyKind::Snake ? ASnakeEnemy::StaticClass() : Kind == EEnemyKind::Tree || Kind == EEnemyKind::Sentinel ? ATreeEnemy::StaticClass()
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
			const bool bFlies = Kind == EEnemyKind::Flyer || Kind == EEnemyKind::Mosquito;
			FTransform Final = At;
			Final.AddToTranslation(FVector(0, 0, C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f + (bFlies ? 500.f : 0.f)));
			C->FinishSpawning(Final);
			if (AEnemyCreature* Creature = Cast<AEnemyCreature>(C))
			{
				Creature->EnterFromWoods(Origin + E.Entry * 100.f, false);
			}
			else
			{
				C->EnterFromWoods(Origin + E.Entry * 100.f);
			}
			auto Inside = [&]() { const FVector2D P = (FVector2D(C->GetActorLocation()) - Origin) / 100.f; return T.DistanceInsideBoundary(P.X, P.Y); };
			TestTrue(TEXT("starts in the fog"), Inside() < -FLakeTerrain::FogDepth + 0.5f);
			float InAt = -1.f, MaxStep = 0.f, Least = 100.f;
			for (int32 Frame = 0; Frame < 60 * 18; ++Frame)
			{
				const FVector Before = C->GetActorLocation();
				Test.Step();
				MaxStep = FMath::Max(MaxStep, float(FVector::Dist2D(Before, C->GetActorLocation())));
				InAt = InAt < 0.f && !C->IsEntering() ? Frame / 60.f : InAt;
				Least = InAt >= 0.f ? FMath::Min(Least, Inside()) : Least;
			}
			const FString What = FString::Printf(TEXT("kind %d, %d: in at %.1f s, longest step %.0f cm, then at least %.1f m inside"), int32(Kind), i, InAt, MaxStep, Least);
			UE_LOG(LogTemp, Display, TEXT("Across %s"), *What);
			TestTrue(What, InAt > 0.f && InAt < 10.f && MaxStep < 120.f && Least > 0.f);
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
