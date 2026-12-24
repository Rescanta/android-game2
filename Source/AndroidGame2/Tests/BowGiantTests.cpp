#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyGunner.h"
#include "Audio/SoundSynth.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Enemy/BowGiant.h"
#include "Enemy/EnemyCreature.h"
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

	// Day 12's order: bow giant -> 5 s after his death the brute -> his death wins. Not on other days.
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
	F.bWon = true;
	TestFalse(TEXT("won"), F.BlocksDayEnd());

	const TArray<int16> Twang = SoundSynth::BowShot();
	TestTrue(TEXT("bow sound audible"), SoundSynth::Peak(Twang) > 8000);

	// The boss brute's leap blow: under him or under the axe, not behind or far aside.
	namespace R = CastleSurvivalRules::BossBrute;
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
		AAllyGunner* G = Test.World->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), FVector(XY, Lake->GetGroundZ(XY) + 110.f), FRotator::ZeroRotator);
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

#endif
