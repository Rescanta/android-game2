#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/BowGiant.h"
#include "Enemy/CrocodileEnemy.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpearProjectile.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Player/Weapons.h"
#include "Player/AllySoldier.h"
#include "Player/AllyRules.h"
#include "Game/Shop.h"
#include "Game/LakeSave.h"
#include "Game/LevelPlan.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "UI/FPSHUD.h"
#include "Player/WallBlock.h"
#include "World/ChickenHut.h"
#include "World/Crocodile.h"
#include "World/HutArchers.h"
#include "World/LakeWorld.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "World/TreeImpostors.h"

namespace LastDayTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastDayWavesTest, "AndroidGame2.LastDay.Waves", LastDayTestsLocal::Flags)
bool FLastDayWavesTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("the day before ends on its waves"), LevelPlans::Make(LevelPlans::MaxLakeDays - 1).bEndless);
	FWaveRun R;
	R.Start(LevelPlans::Make(LevelPlans::MaxLakeDays));
	TestTrue(TEXT("endless"), R.Plan.bEndless);
	for (int32 i = 0; i < 12; ++i)
	{
		TestTrue(TEXT("the next wave comes"), R.Advance(0, 0) && R.Wave == i);
		int32 Spears = 0, Giants = 0;
		for (const FSpawnUnit& U : R.Current()->Units)
		{
			Spears += U.Kind == EEnemyKind::Spear && U.Variant == EEnemyVariant::Normal ? U.Count : 0;
			Giants += U.Kind == EEnemyKind::Giant ? U.Count : 0;
		}
		const bool bGiants = i % 2 == 1;
		TestTrue(FString::Printf(TEXT("wave %d: %d spears, %d giants"), i + 1, Spears, Giants), Spears == (bGiants ? 8 : 10) && Giants == (bGiants ? 2 : 0) && R.Current()->Enemies() == 10);
		TestFalse(TEXT("not while some live"), R.Advance(1, 0));
		for (int32 k = 0; k < 10; ++k)
		{
			TestEqual(TEXT("minimap shows the last 3 of a wave"), R.RevealsEnemies(10 - k, true), k >= 7);
			R.OnKilled();
		}
		TestFalse(TEXT("the waves never win the day"), R.IsComplete(0, true));
	}
	TestEqual(TEXT("all kills counted"), R.Killed, 120);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastDayCrocodileTest, "AndroidGame2.LastDay.Crocodile", LastDayTestsLocal::Flags)
bool FLastDayCrocodileTest::RunTest(const FString& Parameters)
{
	using namespace CrocodileRules;
	// Only after the brute with the axe is dead, once; its death wins the day.
	FLakeFinale F;
	F.Start(true);
	TestFalse(TEXT("not while the bosses live"), F.TickCrocodile(1000.f));
	F.bBowGiantCame = F.bFireCame = F.bBruteCame = true;
	TestFalse(TEXT("not when only the giant is dead"), F.TickCrocodile(1000.f));
	F.OnBruteDead();
	TestTrue(TEXT("the brute's death doesn't win the day yet"), F.BlocksDayEnd() && !F.bWon);
	float After = 0.f;
	while (After < 60.f && !F.TickCrocodile(0.1f))
	{
		After += 0.1f;
	}
	TestTrue(FString::Printf(TEXT("it comes %.1f s after the brute's death"), After), After > 3.f && After < 7.f);
	F.bCrocodileCame = true;
	TestTrue(TEXT("once, and no second brute"), !F.TickCrocodile(100.f) && !F.Tick(100.f, false));
	FLakeFinale Other;
	Other.Start(false);
	TestFalse(TEXT("not on other days"), Other.TickCrocodile(1000.f));

	// Out of the lake, near, never where the player looks.
	const FLakeTerrain T;
	FRandomStream Rng(3);
	int32 Seen = 0, Far = 0, Dry = 0, Tried = 0, NotBehind = 0;
	for (int32 i = 0; i < 400; ++i)
	{
		const FVector2D P = T.PointAt(Rng.FRandRange(-UE_PI, UE_PI), Rng.FRandRange(1.f, 35.f));
		if (!T.IsWalkable(P.X, P.Y))
		{
			continue;
		}
		++Tried;
		const float Yaw = Rng.FRandRange(0.f, UE_TWO_PI);
		const FVector2D Look(FMath::Cos(Yaw), FMath::Sin(Yaw));
		const FVector2D C = ChooseAmbush(T, P, Look, Rng);
		Dry += T.ShoreDistance(C.X, C.Y) >= 0.f ? 1 : 0;
		Far += FVector2D::Distance(C, P) > 65.f ? 1 : 0;
		// Behind them whenever there is any near shore there.
		bool bCould = false;
		for (int32 k = 0; k < 360; ++k)
		{
			const FVector2D S = T.PointAt(UE_TWO_PI * k / 360, -1.5f);
			const float D = FVector2D::Distance(S, P);
			bCould |= D > 8.f && D < 50.f && FVector2D::DotProduct((S - P) / D, Look) < FMath::Cos(FMath::DegreesToRadians(BehindAngleDeg));
		}
		NotBehind += bCould && FVector2D::DotProduct((C - P).GetSafeNormal(), Look) > FMath::Cos(FMath::DegreesToRadians(BehindAngleDeg - 1.f)) ? 1 : 0;
		Seen += FVector2D::DotProduct((C - P).GetSafeNormal(), Look) > FMath::Cos(FMath::DegreesToRadians(50.f)) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d places tried"), Tried), Tried > 200);
	TestEqual(TEXT("always from the water"), Dry, 0);
	TestEqual(TEXT("always near"), Far, 0);
	TestEqual(TEXT("behind the player whenever it can"), NotBehind, 0);
	TestTrue(FString::Printf(TEXT("in front only for %d of %d"), Seen, Tried), Seen * 20 < Tried);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastDayCrocodileHuntTest, "AndroidGame2.LastDay.CrocodileHunt", LastDayTestsLocal::Flags)
bool FLastDayCrocodileHuntTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("CrocodileTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	const FLakeTerrain& T = Lake->GetTerrain();
	const FVector2D Origin(Lake->GetActorLocation());
	FActorSpawnParameters Always;
	Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const float Theta = T.YardAngle + 1.3f;
	auto Put = [&](float ShoreMetres, float Up) { const FVector2D XY = Origin + T.PointAt(Theta, ShoreMetres) * 100.f; return FVector(XY, Lake->GetGroundZ(XY) + Up); };
	// Somebody to hunt: a player who is held where they are (no controller here: found as a target through the ally).
	AAllyFighter* Victim = World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), Put(-3.f, 100.f), FRotator::ZeroRotator, Always);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);
	ACrocodileEnemy* Croc = World->SpawnActor<ACrocodileEnemy>(ACrocodileEnemy::StaticClass(), [&]() { const FVector2D XY = Origin + T.PointAt(Theta + 0.3f, -1.5f) * 100.f; return FVector(XY, Lake->GetGroundZ(XY) + 65.f); }(), FRotator::ZeroRotator, Always);
	auto Steps = [&](int32 N)
	{
		for (int32 i = 0; i < N; ++i)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}
	};
	auto Shore = [&](const AActor* A) { const FVector2D P = (FVector2D(A->GetActorLocation()) - Origin) / 100.f; return T.ShoreDistance(P.X, P.Y); };

	auto Caught = [&](float MaxSeconds, float& Deepest, bool& bSwam)
	{
		Deepest = 1.e6f;
		bSwam = false;
		for (float Time = 0.f; Time < MaxSeconds; Time += 1.f / 60.f)
		{
			Steps(1);
			bSwam |= Croc->IsSwimming();
			Deepest = FMath::Min(Deepest, float(Croc->GetActorLocation().Z) + 55.f - Lake->GetWaterZ()); // top of its capsule
			if (Victim->IsDead())
			{
				return Time;
			}
		}
		return -1.f;
	};
	// A swimmer 20 m out: swum after under water, and bitten.
	float Deepest = 0.f;
	bool bSwam = false;
	const FVector2D Out = Origin + T.PointAt(Theta, -20.f) * 100.f;
	Victim->SetActorLocation(FVector(Out, Lake->GetWaterZ() - 28.f));
	float Took = Caught(25.f, Deepest, bSwam);
	AddInfo(FString::Printf(TEXT("swimmer caught after %.1f s, back %.0f cm from the surface at the deepest, ends %.1f m from the shore"), Took, Deepest, Shore(Croc)));
	TestTrue(TEXT("the swimmer is caught"), Took > 2.f && bSwam);
	TestTrue(TEXT("it came under water"), Deepest < -40.f);

	// And back out of the lake after somebody on the far side of it.
	Victim->Destroy();
	Steps(2);
	const FVector2D Far = Origin + T.PointAt(Theta + 1.2f, 14.f) * 100.f;
	Victim = World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), FVector(Far, Lake->GetGroundZ(Far) + 110.f), FRotator::ZeroRotator, Always);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);
	Took = Caught(60.f, Deepest, bSwam);
	AddInfo(FString::Printf(TEXT("on land caught after %.1f s, %.1f m from the shore"), Took, Shore(Croc)));
	TestTrue(TEXT("climbs out and catches them on land: one bite"), Took > 0.f && !Croc->IsSwimming() && Shore(Croc) > 5.f);

	// It can be beaten.
	const float Full = Croc->GetHealth();
	TestTrue(TEXT("has health"), Full >= CrocodileRules::LandHealth * 0.4f);
	FHitResult Hit;
	const FVector Aim = Croc->GetAimPoint();
	TestTrue(TEXT("shots hit its body"), World->LineTraceSingleByChannel(Hit, Aim + FVector(0, 0, 600.f), Aim, ECC_Visibility) && Hit.GetActor() == Croc);
	Croc->TakeDamage(100.f, FDamageEvent(), nullptr, nullptr);
	TestTrue(TEXT("hurt"), Croc->GetHealth() < Full && !Croc->IsDead());
	Croc->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
	TestTrue(TEXT("dead"), Croc->IsDead());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHutGarrisonTest, "AndroidGame2.LastDay.HutGarrison", LastDayTestsLocal::Flags)
bool FHutGarrisonTest::RunTest(const FString& Parameters)
{
	using namespace HutArcherRules;
	FHutGarrison G;
	G.Start();
	auto Run = [&G](float Seconds, bool bFirst)
	{
		int32 From = INDEX_NONE;
		for (float T = 0.f; T < Seconds; T += 0.1f)
		{
			while (G.Relieve(From) != INDEX_NONE) {}
			const int32 Slot = G.Tick(0.1f);
			if (Slot != INDEX_NONE)
			{
				G.Arrived(Slot, bFirst && G.Num() + 1 < Total);
			}
		}
	};
	Run(1.f, true);
	TestTrue(TEXT("four at the start: two outside, two waiting"), G.Num() == 4 && G.bTaken[0] && G.bTaken[1]);
	Run(30.f, false);
	TestEqual(TEXT("never more"), G.Num(), 4);
	G.bTaken[0] = false;
	int32 From = INDEX_NONE;
	TestTrue(TEXT("one dead: a waiting one takes his place"), G.Relieve(From) == 0 && !IsPost(From) && G.Relieve(From) == INDEX_NONE);
	Run(1.f, false);
	TestEqual(TEXT("a new one takes a while"), G.Num(), 3);
	Run(NewOneAfterSeconds + 0.5f, false);
	TestEqual(TEXT("then there are four again"), G.Num(), 4);
	G.bTaken[0] = G.bTaken[1] = false;
	Run(0.1f, false);
	TestTrue(TEXT("both dead: both waiting ones go out"), G.bTaken[0] && G.bTaken[1]);
	Run(2.f * NewOneAfterSeconds + 0.5f, false);
	TestEqual(TEXT("and two new ones wait"), G.Num(), 4);

	// So many in all (the user's list). Killed one by one, each replaced while there are any; the last two come out as well.
	const int32 Archers[] = { 0, 0, 0, 0, 14, 18, 12, 18, 18, 0, 0, 0, 0, 0 }; // (day 14's have no limit)
	for (int32 Day = 1; Day <= 14; ++Day)
	{
		TestEqual(FString::Printf(TEXT("archers on day %d"), Day), CountOnDay(Day), Archers[Day - 1]);
		TestEqual(FString::Printf(TEXT("the hut on day %d"), Day), IsHutOnDay(Day), (Day >= 5 && Day <= 9) || Day == 14);
	}
	G.Start(18);
	TestEqual(TEXT("18 to kill"), G.Left(), 18);
	Run(1.f, true);
	for (int32 Dead = 0; Dead < 18; ++Dead)
	{
		TestEqual(FString::Printf(TEXT("%d dead: alive"), Dead), G.Num(), FMath::Min(4, 18 - Dead));
		TestEqual(FString::Printf(TEXT("%d dead: left"), Dead), G.Left(), 18 - Dead);
		TestTrue(FString::Printf(TEXT("%d dead: the porch is manned"), Dead), (G.bTaken[0] ? 1 : 0) + (G.bTaken[1] ? 1 : 0) == FMath::Min(2, 18 - Dead));
		G.bTaken[G.bTaken[0] ? 0 : 1] = false;
		Run(NewOneAfterSeconds + 1.f, false);
	}
	Run(60.f, false);
	TestTrue(TEXT("all 18 dead: no more come"), G.Num() == 0 && G.Left() == 0);
	G.Start(0);
	Run(60.f, false);
	TestEqual(TEXT("none on other days"), G.Num(), 0);

	// Their way: through the doorway, never through a wall, inside the room and the porch.
	TArray<FVector2D> Spots = { NewOneAt() };
	for (int32 i = 0; i < Total; ++i)
	{
		Spots.Add(Spot(i));
		Spots.Add(HideSpot(i));
	}
	for (const FVector2D& A : Spots)
	{
		for (const FVector2D& B : Spots)
		{
			FVector2D P = A;
			bool bWall = false;
			for (int32 i = 0; i < 1000 && !P.Equals(B, 0.001f); ++i)
			{
				P = Step(P, B, 0.05f);
				bWall |= P.Y > 2.3f && P.Y < 2.9f && FMath::Abs(P.X - DoorX) > 0.12f;
			}
			TestTrue(TEXT("gets there by the door"), P.Equals(B, 0.01f) && !bWall);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHutArchersTest, "AndroidGame2.LastDay.HutArchers", LastDayTestsLocal::Flags)
bool FHutArchersTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LastDayTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	auto Steps = [&](int32 N, TFunctionRef<void()> Each)
	{
		for (int32 i = 0; i < N; ++i)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 60.f);
			Each();
		}
	};
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	AChickenHut* Hut = Lake ? Lake->GetChickenHut() : nullptr;
	if (!TestTrue(TEXT("the hut is there"), Hut && Hut->HasModel()))
	{
		return false;
	}
	Hut->SetActorTickEnabled(false); // held at its start (porch towards the target) while they shoot
	// Somebody to shoot at: on the shore in front of the hut.
	const FVector2D XY = FVector2D(Lake->GetActorLocation()) + Lake->GetTerrain().HutFrame().ToWorld(4.f, 20.f) * 100.f;
	AAllyFighter* Victim = World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), FVector(XY, Lake->GetGroundZ(XY) + 110.f), FRotator::ZeroRotator);
	Victim->GetCharacterMovement()->DisableMovement();
	Victim->SetActorTickEnabled(false);

	TArray<AEnemyCreature*> A;
	for (int32 Slot = 0; Slot < HutArcherRules::Total; ++Slot)
	{
		const FTransform At(Hut->GetInteriorHideSpot());
		AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		C->SetKind(EEnemyKind::Archer);
		C->FinishSpawning(At);
		C->StationInHut(Hut, Slot, HutArcherRules::NewOneAt());
		A.Add(C);
	}
	auto Local = [&](const AActor* X) { return Hut->GetActorTransform().InverseTransformPosition(X->GetActorLocation()) / 100.f; };
	TSet<const AActor*> Shooters, Landed;
	int32 Stuck = 0;
	auto Watch = [&]()
	{
		for (TActorIterator<ASpearProjectile> It(World); It; ++It)
		{
			Shooters.Add(It->GetInstigator());
			if (It->HasLanded() && !Landed.Contains(*It))
			{
				Landed.Add(*It);
				const FVector L = Local(*It);
				Stuck += Hut->IsInsideHut(It->GetActorLocation()) ? 1 : 0;
				AddInfo(FString::Printf(TEXT("an arrow landed at %s (hut frame), %.1f m from the target"), *L.ToString(), FVector::Dist(It->GetActorLocation(), Victim->GetActorLocation()) / 100.f));
			}
		}
	};
	Steps(60 * 8, Watch);
	TestTrue(TEXT("two at their posts on the porch"), A[0]->IsAtHutPost() && A[1]->IsAtHutPost() && Local(A[0]).Y > 3.5f);
	TestTrue(TEXT("two waiting inside"), Local(A[2]).Y < 2.f && Local(A[3]).Y < 2.f);
	TestTrue(FString::Printf(TEXT("only the two on the porch shoot (%d shooters)"), Shooters.Num()), Shooters.Num() == 2 && Shooters.Contains(A[0]) && Shooters.Contains(A[1]));
	TestTrue(TEXT("their arrows get past the railing"), Stuck == 0 && (Landed.Num() > 0 || Victim->GetHealth() < Victim->GetMaxHealth()));

	// They ride along when it walks off.
	const FVector HutBefore = Hut->GetActorLocation();
	const FVector Before = Local(A[1]);
	Hut->FastForwardTo(25.f);
	Hut->SetActorTickEnabled(true);
	Steps(5, []() {});
	TestTrue(TEXT("the hut walked"), FVector::Dist2D(HutBefore, Hut->GetActorLocation()) > 1000.f);
	TestTrue(TEXT("with them on it"), Local(A[1]).Equals(Before, 0.05f) && A[0]->IsAtHutPost());

	// One dies: a waiting one goes out and shoots.
	A[0]->TakeDamage(1.e6f, FDamageEvent(), nullptr, nullptr);
	A[2]->SetHutSlot(0);
	Steps(60 * 5, []() {});
	TestTrue(TEXT("relieved"), A[0]->IsDead() && A[2]->IsAtHutPost());

	// The day is won: everybody inside.
	A[1]->StartHidingInHut(Hut->GetInteriorHideSpot());
	A[2]->StartHidingInHut(Hut->GetInteriorHideSpot());
	Steps(60 * 5, []() {});
	TestTrue(TEXT("hide inside"), Local(A[1]).Y < 2.f && Local(A[2]).Y < 2.f);

	// Swapped away: an ordinary archer on the ground from then on.
	A[3]->SetActorLocation(FVector(XY + FVector2D(0.f, 500.f), Lake->GetGroundZ(XY) + 200.f), false, nullptr, ETeleportType::TeleportPhysics);
	A[3]->OnTeleported();
	Steps(60, []() {});
	TestTrue(TEXT("on its own feet"), !A[3]->IsStationedInHut() && A[3]->GetAttachParentActor() == nullptr && A[3]->GetCharacterMovement()->IsMovingOnGround());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHutHuntTest, "AndroidGame2.LastDay.HutHunt", LastDayTestsLocal::Flags)
bool FHutHuntTest::RunTest(const FString& Parameters)
{
	using ChickenHutWalk::FHutHunt;
	TestTrue(TEXT("stops well inside the archers' range"), FHutHunt::ComfortMetres < FHutHunt::LeaveMetres && FHutHunt::LeaveMetres * 100.f < HutArcherRules::ShootRangeCm);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HutHuntTestWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	AChickenHut* Hut = Lake ? Lake->GetChickenHut() : nullptr;
	if (!TestTrue(TEXT("the hut is there"), Hut && Hut->HasModel()))
	{
		return false;
	}
	const FLakeTerrain& T = Lake->GetTerrain();
	const FVector2D Origin(Lake->GetActorLocation());
	const TArray<FVector2D> Stones = T.BigStones(), Fires = T.FirePlaces();
	FActorSpawnParameters Always;
	Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), FVector(Origin + T.PlayerSpawnXY() * 100.f, 300.f), FRotator::ZeroRotator, Always);
	auto Put = [&](const FVector2D& XY) { Player->SetActorLocation(FVector(Origin + XY * 100.f, Lake->GetGroundZ(Origin + XY * 100.f) + 95.f)); };
	Hut->SetHunting(true);
	TestTrue(TEXT("has places to go"), Hut->GetHunt().NumPlaces() > 300);
	auto Dist = [&]() { return float(FVector::Dist2D(Hut->GetActorLocation(), Player->GetActorLocation()) / 100.f); };
	auto See = [&]() { return Hut->PostsSeeing(Player, FVector2D::ZeroVector, 0.f, true); };
	float WorstReach = 0.f;
	bool bClear = true;
	// Runs until it has stood with both archers seeing the player for 2 s; the seconds it took (-1: never).
	auto Settle = [&](float MaxSeconds)
	{
		float Good = 0.f;
		for (float Time = 0.f; Time < MaxSeconds; Time += 1.f / 30.f)
		{
			Hut->Tick(1.f / 30.f);
			const FHutHunt& H = Hut->GetHunt();
			const FVector2D P = H.GetPos();
			bClear &= T.IsWalkable(P.X, P.Y) && T.ShoreDistance(P.X, P.Y) > 8.f;
			for (int32 I = 0; I < 2; ++I)
			{
				const FVector2D Foot(Hut->GetGait().Foot(I).Pos);
				WorstReach = FMath::Max(WorstReach, float(FVector2D::Distance(Foot, ChickenHutWalk::FHutGait::Neutral(I, P, H.GetYaw()))));
			}
			Good = H.IsStanding() && See() == 2 ? Good + 1.f / 30.f : 0.f;
			if (Good > 2.f)
			{
				return Time;
			}
		}
		return -1.f;
	};
	const FLakeTerrain::FFrame Yard = T.YardFrame();
	const FVector2D House = FLakeTerrain::HouseLocal();
	struct FSpot { const TCHAR* Name; FVector2D XY; };
	const FSpot Spots[] = {
		{ TEXT("at the start"), T.PlayerSpawnXY() },
		{ TEXT("behind the house"), Yard.ToWorld(House.X, House.Y + FLakeTerrain::HouseDepth + 2.f) },
		{ TEXT("the far end of the yard"), T.PointAt(T.YardAngle, T.ShoreWidth(T.YardAngle) - 2.f) },
		{ TEXT("beside the house"), Yard.ToWorld(House.X - 9.f, House.Y + 4.f) },
		{ TEXT("across the lake"), T.PointAt(T.YardAngle + UE_PI, 20.f) },
		{ TEXT("east"), T.PointAt(0.f, 25.f) },
		{ TEXT("west"), T.PointAt(UE_PI, 25.f) },
	};
	for (const FSpot& S : Spots)
	{
		Put(S.XY);
		const FVector Before = Hut->GetActorLocation();
		const float Took = Settle(240.f);
		AddInfo(FString::Printf(TEXT("%s: %.0f s, walked %.0f m, %.0f m away"), S.Name, Took, FVector::Dist2D(Before, Hut->GetActorLocation()) / 100.f, Dist()));
		TestTrue(FString::Printf(TEXT("%s: both archers can shoot"), S.Name), Took >= 0.f);
		TestTrue(FString::Printf(TEXT("%s: %.0f m away"), S.Name, Dist()), Dist() < FHutHunt::LeaveMetres && Dist() > FHutHunt::NearMetres);
		// Then it doesn't move, nor when the player takes a few steps.
		const FVector Stood = Hut->GetActorLocation();
		for (int32 i = 0; i < 300; ++i)
		{
			Hut->Tick(1.f / 30.f);
		}
		TestTrue(FString::Printf(TEXT("%s: stands still"), S.Name), FVector::Dist2D(Stood, Hut->GetActorLocation()) < 1.f);
	}
	TestTrue(TEXT("always on the meadow"), bClear);
	TestTrue(FString::Printf(TEXT("feet stay under it (%.1f m)"), WorstReach), WorstReach < 5.f);

	// Right under it: walks off to where they can shoot.
	Put(Hut->GetHunt().GetPos());
	TestTrue(TEXT("player under the hut"), Settle(240.f) >= 0.f && Dist() > FHutHunt::NearMetres);

	// Behind a wall-gun wall: comes round it.
	Put(T.PointAt(0.f, 25.f));
	Settle(240.f);
	const FVector Feet = Player->GetActorLocation() - FVector(0, 0, 95.f);
	const FVector ToHut = (Hut->GetActorLocation() - Feet).GetSafeNormal2D();
	float Yaw = 0.f;
	const FVector Base = WallRules::Placement(Feet, Feet + ToHut * 220.f, Yaw);
	AWallBlock* Wall = AWallBlock::Raise(World, FVector(Base.X, Base.Y, Feet.Z), Yaw, 0.f);
	for (int32 i = 0; i < 30; ++i)
	{
		Wall->Tick(1.f / 30.f);
	}
	AddInfo(FString::Printf(TEXT("behind a wall: %d see"), See()));
	TestTrue(TEXT("behind a wall: they can shoot again"), Settle(240.f) >= 0.f);

	// Nowhere to shoot from (in the house): keeps walking about near the player.
	const FVector2D In = Yard.ToWorld(House.X, House.Y + 4.f);
	Player->SetActorLocation(FVector(Origin + In * 100.f, T.HouseBaseZ() * 100.f + 110.f));
	Settle(120.f);
	AddInfo(FString::Printf(TEXT("in the house: %.0f m away, %d see"), Dist(), See()));
	TestTrue(TEXT("in the house: comes near"), Dist() < 130.f);

	// Any other day: its old walk again, from its old place.
	Hut->SetHunting(false);
	TestTrue(TEXT("the old walk"), !Hut->IsHunting() && Hut->IsWalking() && FVector2D::Distance(FVector2D(Hut->GetActorLocation()), Origin + T.HutFrame().Origin * 100.f) < 50.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastDayFireBreathersTest, "AndroidGame2.LastDay.FireBreathers", LastDayTestsLocal::Flags)
bool FLastDayFireBreathersTest::RunTest(const FString& Parameters)
{
	namespace F = CastleSurvivalRules::FireFlyer;
	TestEqual(TEXT("as strong as castle day 7's"), CastleSurvivalRules::DayOfWave(F::LakeWave), 7);
	TestTrue(TEXT("over the trees = still in the fog's thin top"), F::OverTreesM > FLakeTerrain::FogTreeTopMetres && F::OverTreesM < FLakeTerrain::FogTopMetres);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LakeFireWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	const FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	const ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
	TGuardValue<bool> NoAutoFire(FGameSettings::Get().bAutoFire, false);
	const FLakeTerrain& T = Lake->GetTerrain();
	const FVector Origin = Lake->GetActorLocation();
	// The real trees in the fog.
	float Tallest = 0.f;
	for (const UHierarchicalInstancedStaticMeshComponent* Layer : Lake->GetFogTreeLayers())
	{
		for (int32 i = 0; i < Layer->GetInstanceCount(); ++i)
		{
			FTransform At;
			Layer->GetInstanceTransform(i, At, true);
			Tallest = FMath::Max(Tallest, float(Layer->GetStaticMesh()->GetBoundingBox().TransformBy(At).Max.Z - At.GetLocation().Z) / 100.f);
		}
	}
	TestTrue(FString::Printf(TEXT("the tallest tree in the fog: %.1f m"), Tallest), Tallest > 5.f && Tallest <= FLakeTerrain::FogTreeTopMetres);

	auto Tick = [World] { ++GFrameCounter; World->Tick(LEVELTICK_All, 1.f / 30.f); };
	auto Fire = [GM]
	{
		TArray<AEnemyCreature*> Out;
		for (AEnemyBase* E : GM->GetEnemies())
		{
			AEnemyCreature* C = Cast<AEnemyCreature>(E);
			if (IsValid(C) && !C->IsDead() && C->IsFireFlyer())
			{
				Out.Add(C);
			}
		}
		return Out;
	};
	// Wherever they and a tall giant come out, side by side too: the entry point is well inside the wall (they used to be shut out where the edge slants).
	{
		AEnemyCreature* Any = World->SpawnActor<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(FVector(0, 0, 5000.f)));
		float Least = 1000.f;
		for (int32 i = 0; i < 360; ++i)
		{
			const float Theta = UE_TWO_PI * i / 360.f, Edge = T.BoundaryDistance(Theta);
			const FVector2D From = T.PointAt(Theta, Edge + SpawnRules::AcrossStart), Entry = T.PointAt(Theta, Edge - SpawnRules::WoodsEntryInside), In = (Entry - From).GetSafeNormal();
			for (const float Side : { -F::LakeBesideM, 0.f, F::LakeBesideM })
			{
				Any->EnterFromWoods(FVector2D(Origin) + (Entry + FVector2D(-In.Y, In.X) * Side) * 100.f);
				Least = FMath::Min(Least, T.ClearOfBoundary((Any->GetEntryPoint() - FVector2D(Origin)) / 100.f));
			}
		}
		TestTrue(FString::Printf(TEXT("entry points at least %.1f m inside the wall"), Least), Least >= 3.f);
		Any->Destroy();
	}
	GM->StartNewGame(false);
	GM->GoToDay(LevelPlans::MaxLakeDays);
	GM->ContinueFromBriefing();
	CastChecked<AFPSCharacter>(PC->GetPawn())->SetInvincible(1000.f);
	for (int32 i = 0; i < 60; ++i)
	{
		Tick();
	}
	TestEqual(TEXT("none while the giant lives"), Fire().Num(), 0);
	if (!TestTrue(TEXT("the giant with the bow"), GM->GetLakeBowGiant() != nullptr))
	{
		return false;
	}
	const_cast<AEnemyCreature*>(GM->GetLakeBowGiant())->TakeDamage(1.e7f, FDamageEvent(), nullptr, nullptr);
	for (int32 i = 0; i < 30 * 8 && Fire().Num() == 0; ++i)
	{
		Tick();
	}
	TArray<AEnemyCreature*> Two = Fire();
	TestTrue(TEXT("the brute waits (user's wish)"), GM->GetLakeBossBrute() == nullptr);
	if (!TestEqual(TEXT("two after the giant's death"), Two.Num(), 2))
	{
		return false;
	}
	auto Inside = [&](const AActor* A) { const FVector2D P = FVector2D(A->GetActorLocation() - Origin) / 100.f; return T.DistanceInsideBoundary(P.X, P.Y); };
	auto Feet = [&](const AEnemyCreature* A) { return (A->GetActorLocation().Z - A->GetSimpleCollisionHalfHeight() - Lake->GetGroundZ(FVector2D(A->GetActorLocation()))) / 100.f; };
	for (const AEnemyCreature* C : Two)
	{
		TestTrue(TEXT("hidden behind the solid fog at first"), Inside(C) < -FLakeTerrain::FogDepth - 6.f && Feet(C) + 3.f < FLakeTerrain::FogSolidMetres);
		TestTrue(TEXT("extra, like the bosses"), !C->bCountsForLevel);
	}
	float Lowest[2] = { 1000.f, 1000.f }, InAt[2] = { -1.f, -1.f }, Down[2] = { -1.f, -1.f }, Breath[2] = { -1.f, -1.f }, Highest = 0.f;
	bool bShutOut = false;
	for (int32 Frame = 0; Frame < 30 * 60; ++Frame)
	{
		Tick();
		for (int32 i = 0; i < 2; ++i)
		{
			if (!IsValid(Two[i]) || Two[i]->IsDead())
			{
				continue;
			}
			const float Beyond = -Inside(Two[i]), Now = Frame / 30.f;
			if (InAt[i] < 0.f && Beyond < FLakeTerrain::FogTreesDeepTo + 1.7f) // where the trees are
			{
				Lowest[i] = FMath::Min(Lowest[i], Feet(Two[i]));
			}
			if (InAt[i] < 0.f) // (over the fog; later on they may climb over anything in their way)
			{
				Highest = FMath::Max(Highest, Feet(Two[i]));
			}
			bShutOut |= InAt[i] >= 0.f && Beyond > 0.f;
			InAt[i] = InAt[i] < 0.f && !Two[i]->IsEntering() ? Now : InAt[i];
			Down[i] = Down[i] < 0.f && !Two[i]->IsComingOverTrees() ? Now : Down[i];
			Breath[i] = Breath[i] < 0.f && Two[i]->GetFireBreath().IsBreathing() ? Now : Breath[i];
		}
	}
	for (int32 i = 0; i < 2; ++i)
	{
		const FString What = FString::Printf(TEXT("fire breather %d: over the trees at %.1f m or more, in after %.1f s, down after %.1f s, breathes fire after %.1f s, never above %.1f m"),
			i, Lowest[i], InAt[i], Down[i], Breath[i], Highest);
		AddInfo(What);
		TestTrue(What, Lowest[i] >= FLakeTerrain::FogTreeTopMetres && Lowest[i] < 100.f && InAt[i] > 0.f && InAt[i] < 12.f && Down[i] > InAt[i] && Breath[i] > 0.f && Highest < FLakeTerrain::FogTopMetres);
	}
	TestFalse(TEXT("once in, never outside the wall again"), bShutOut);
	// The brute with the axe comes only once both are dead.
	TestTrue(TEXT("no brute while they live"), GM->GetLakeBossBrute() == nullptr);
	auto Kill = [&] { if (TArray<AEnemyCreature*> Left = Fire(); Left.Num() > 0) { Left[0]->TakeDamage(1.e8f, FDamageEvent(), nullptr, nullptr); } };
	Kill();
	for (int32 i = 0; i < 30 * 10; ++i)
	{
		Tick();
	}
	TestTrue(TEXT("none while one lives"), Fire().Num() == 1 && GM->GetLakeBossBrute() == nullptr);
	Kill();
	int32 Frames = 0;
	for (; Frames < 30 * 10 && !GM->GetLakeBossBrute(); ++Frames)
	{
		Tick();
	}
	TestTrue(FString::Printf(TEXT("the brute %.1f s after the last one's death"), Frames / 30.f), GM->GetLakeBossBrute() != nullptr && Frames > 30 * 4);
	TestEqual(TEXT("no more fire breathers"), Fire().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLoadBeforeDayTest, "AndroidGame2.Game.LoadBeforeDay", LastDayTestsLocal::Flags)
bool FLoadBeforeDayTest::RunTest(const FString& Parameters)
{
	// A loaded game stands BEFORE its mission / day, with the shop if there was one then (user's wish).
	for (const TCHAR* Mode : { TEXT(""), TEXT("Castle"), TEXT("Survival") })
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LoadWorld"));
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->SetGameInstance(NewObject<UGameInstance>(GEngine));
		World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
		FURL URL;
		if (*Mode)
		{
			URL.AddOption(Mode);
		}
		World->SetGameMode(URL);
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		ON_SCOPE_EXIT
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		};
		const ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
		ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
		APlayerController* PC = World->SpawnActor<APlayerController>();
		AFPSCharacter* Player = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform());
		PC->Possess(Player);
		AFPSHUD* HUD = World->SpawnActor<AFPSHUD>();
		PC->MyHUD = HUD;
		GM->StartNewGame(false);

		FLakeSaveEntry E;
		E.Health = 200.f;
		E.Money = AllyRules::HirePrice * 2;
		E.bCastle = !FCString::Strcmp(Mode, TEXT("Castle"));
		E.bSurvival = !FCString::Strcmp(Mode, TEXT("Survival"));
		E.FighterHealth = E.GunnerHealth = 100.f;
		E.StoreArsenal(FArsenal::Starting());
		if (E.bCastle)
		{
			for (int32 Day = 1; Day <= CastleSurvivalRules::Days; ++Day)
			{
				E.Day = Day;
				GM->ApplySave(E);
				TestTrue(FString::Printf(TEXT("castle day %d: before it begins"), Day), GM->GetMatchState() == ELakeMatchState::Briefing);
				TestEqual(FString::Printf(TEXT("castle day %d: the shop"), Day), GM->HasShopBeforeDay(), Day == 4 || Day == 6);
				TestEqual(FString::Printf(TEXT("castle day %d: it opens by itself"), Day), HUD->GetScreen() == EMenuScreen::Shop, Day == 4 || Day == 6);
			}
			GM->ContinueFromBriefing();
			TestFalse(TEXT("castle: gone once the day began"), GM->HasShopBeforeDay());
			continue;
		}
		E.Day = 3;
		if (E.bSurvival)
		{
			GM->ApplySave(E);
			TestTrue(TEXT("survival: in the shop before the wave"), GM->IsInStartShop());
			continue;
		}
		E.bShopHealUsed = true;
		GM->ApplySave(E);
		TestTrue(TEXT("mission 3: its briefing, with the shop"), GM->GetMatchState() == ELakeMatchState::Briefing && GM->HasShopBeforeDay());
		TestTrue(TEXT("the shop is open, its button leads to the briefing"), HUD->GetScreen() == EMenuScreen::Shop);
		TestTrue(TEXT("no soldier yet; healed already"), !GM->IsAllyHired() && GM->BuyHeal() != Shop::EResult::Ok);
		TestTrue(TEXT("the soldier can be hired there, once"), GM->HireAlly() == Shop::EResult::Ok && GM->IsAllyHired() && GM->HireAlly() != Shop::EResult::Ok);
		TestNull(TEXT("he comes when it begins"), GM->GetAlly());
		GM->ContinueFromBriefing();
		TestTrue(TEXT("here he is, for this mission only"), IsValid(GM->GetAlly()) && !GM->IsAllyHired() && !GM->HasShopBeforeDay());
		// Saved with the soldier paid for.
		E.bAllyHired = true;
		E.bShopHealUsed = false;
		GM->ApplySave(E);
		TestTrue(TEXT("he was paid for already"), GM->IsAllyHired() && GM->HireAlly() != Shop::EResult::Ok && GM->GetEuros() == E.Money);
		TestTrue(TEXT("healing can be bought"), GM->BuyHeal() == Shop::EResult::Ok);
		GM->ContinueFromBriefing();
		TestTrue(TEXT("he is there"), IsValid(GM->GetAlly()));
	}
	return true;
}

#endif
