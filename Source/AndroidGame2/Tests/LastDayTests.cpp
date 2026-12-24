#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SpearProjectile.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/LevelPlan.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "World/ChickenHut.h"
#include "World/Crocodile.h"
#include "World/HutArchers.h"
#include "World/LakeWorld.h"

namespace LastDayTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLastDayWavesTest, "AndroidGame2.LastDay.Waves", LastDayTestsLocal::Flags)
bool FLastDayWavesTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("day 11 ends on its waves"), LevelPlans::Make(LevelPlans::MaxLakeDays - 1).bEndless);
	FWaveRun R;
	R.Start(LevelPlans::Make(LevelPlans::MaxLakeDays));
	TestTrue(TEXT("endless"), R.Plan.bEndless);
	for (int32 i = 0; i < 12; ++i)
	{
		TestTrue(TEXT("the next wave comes"), R.Advance(0, true) && R.Wave == i);
		int32 Spears = 0, Giants = 0;
		for (const FSpawnUnit& U : R.Current()->Units)
		{
			Spears += U.Kind == EEnemyKind::Spear && U.Variant == EEnemyVariant::Normal ? U.Count : 0;
			Giants += U.Kind == EEnemyKind::Giant ? U.Count : 0;
		}
		const bool bGiants = i % 2 == 1;
		TestTrue(FString::Printf(TEXT("wave %d: %d spears, %d giants"), i + 1, Spears, Giants), Spears == (bGiants ? 8 : 10) && Giants == (bGiants ? 2 : 0) && R.Current()->Enemies() == 10);
		TestFalse(TEXT("not while some live"), R.Advance(1, true));
		for (int32 k = 0; k < 10; ++k)
		{
			TestEqual(TEXT("minimap shows the last 3 of a wave"), R.RevealsEnemies(), k >= 7);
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
	auto ComesAt = [](float Random01, float GiantDiesAt)
	{
		FAmbush A;
		A.Start(true, Random01);
		float At = -1.f;
		for (int32 i = 0; i < 4000; ++i)
		{
			if (A.Tick(0.1f, i * 0.1f >= GiantDiesAt))
			{
				if (At >= 0.f)
				{
					return -2.f; // twice
				}
				At = i * 0.1f;
			}
		}
		return At;
	};
	for (const float R : { 0.f, 0.3f, 0.7f, 1.f })
	{
		const float At = ComesAt(R, 1.e6f);
		TestTrue(FString::Printf(TEXT("comes once within 3 minutes (%.0f s)"), At), At >= 5.f && At <= 181.f);
	}
	TestTrue(TEXT("different moments"), ComesAt(0.2f, 1.e6f) + 30.f < ComesAt(0.8f, 1.e6f));
	TestTrue(TEXT("at once when the bow giant dies first"), FMath::IsNearlyEqual(ComesAt(0.9f, 40.f), 40.f, 0.3f));
	FAmbush Other;
	Other.Start(false, 0.f);
	TestFalse(TEXT("not on other days"), Other.Tick(1000.f, true));

	// Out of the lake, near, never where the player looks.
	const FLakeTerrain T;
	FRandomStream Rng(3);
	int32 Seen = 0, Far = 0, Dry = 0, Tried = 0;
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
		Seen += FVector2D::DotProduct((C - P).GetSafeNormal(), Look) > FMath::Cos(FMath::DegreesToRadians(50.f)) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d places tried"), Tried), Tried > 200);
	TestEqual(TEXT("always from the water"), Dry, 0);
	TestEqual(TEXT("always near"), Far, 0);
	TestTrue(FString::Printf(TEXT("in front only for %d of %d"), Seen, Tried), Seen * 20 < Tried);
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

	// Days 2-11: 18 in all. Killed one by one, each replaced while there are any; the last two come out as well.
	TestTrue(TEXT("none on day 1, no limit on day 12"), CountOnDay(1) == 0 && CountOnDay(12) == 0);
	for (int32 Day = 2; Day <= 11; ++Day)
	{
		TestEqual(FString::Printf(TEXT("18 on day %d"), Day), CountOnDay(Day), 18);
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

#endif
