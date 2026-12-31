#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Ally/AllyFighter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Enemy/EnemyCreature.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/Landmine.h"
#include "Player/SpecialItems.h"
#include "UI/LakePlan.h"
#include "World/LakeWorld.h"

namespace LandmineTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** An empty world with a floor at z = 0. */
	struct FMineWorld
	{
		UWorld* World = nullptr;
		FMineWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LandmineTestWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			Box(FVector(0, 0, -50.f), FVector(20000.f, 20000.f, 50.f));
		}
		~FMineWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Box(const FVector& At, const FVector& Half)
		{
			AActor* A = World->SpawnActor<AActor>();
			UBoxComponent* B = NewObject<UBoxComponent>(A);
			A->SetRootComponent(B);
			B->SetBoxExtent(Half);
			B->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			B->RegisterComponent();
			A->SetActorLocation(At);
		}
		template <typename T>
		T* Stand(T* C, float X, float Y, float FeetZ = 2.f)
		{
			C->SetActorLocation(FVector(X, Y, FeetZ + C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
			return C;
		}
		template <typename T>
		T* Spawn(float X, float Y)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			T* C = World->SpawnActor<T>(T::StaticClass(), FVector(X, Y, 200.f), FRotator::ZeroRotator, P);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			return Stand(C, X, Y);
		}
		AEnemyCreature* Creature(EEnemyKind Kind, float X, float Y, float FeetZ = 2.f)
		{
			const FTransform T(FRotator::ZeroRotator, FVector(X, Y, 1000.f));
			AEnemyCreature* C = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			C->SetKind(Kind, 7.f);
			C->FinishSpawning(T);
			if (!C->HasActorBegunPlay())
			{
				C->DispatchBeginPlay();
			}
			return Stand(C, X, Y, FeetZ);
		}
		/** Only the mines' own time goes on: everybody else stays where the test put them. */
		void TickMines(float Seconds = 0.f)
		{
			float T = 0.f;
			do
			{
				for (const ALandmine* M : ALandmine::All(World))
				{
					const_cast<ALandmine*>(M)->Tick(1.f / 30.f);
				}
				T += 1.f / 30.f;
			}
			while (T < Seconds);
		}
		int32 Left() const { return ALandmine::All(World).Num(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLandmineRulesTest, "AndroidGame2.Special.LandmineRules", LandmineTestsLocal::Flags)
bool FLandmineRulesTest::RunTest(const FString& Parameters)
{
	using SpecialRules::EPlan;
	// Chosen: had in missions 1 to 11, whatever half somebody asks for; never lying about.
	for (int32 Day = 1; Day <= SpecialRules::LastDay; ++Day)
	{
		SpecialRules::FChoice C;
		C.Plan = EPlan::OwnDays;
		C.Item = EWeapon::Landmines;
		FArsenal A = FArsenal::Starting();
		A.bLandmines = Day == 12; // (from the mission before)
		const TArray<EWeapon> Ground = SpecialRules::BeginDay(A, C, Day);
		TestEqual(FString::Printf(TEXT("had in mission %d"), Day), A.bLandmines, Day <= 11);
		TestTrue(TEXT("no slot, nothing on the ground"), Ground.Num() == 0 && A.NumCarried() == 1);
		TestTrue(TEXT("weapons can be upgraded"), A.CanUpgrade());
	}
	TestEqual(TEXT("five in a mission"), MineRules::PerMission, 5);

	const FVector Mine(1000.f, 0.f, 0.f);
	TestTrue(TEXT("on it"), MineRules::IsSteppedOn(Mine, FVector(1000.f, 60.f, 5.f), 34.f));
	TestFalse(TEXT("beside it"), MineRules::IsSteppedOn(Mine, FVector(1000.f, 90.f, 5.f), 34.f));
	TestFalse(TEXT("jumping over it"), MineRules::IsSteppedOn(Mine, FVector(1000.f, 0.f, 80.f), 34.f));
	TestTrue(TEXT("shot at the light"), MineRules::IsShot(Mine, FVector(0.f, 0.f, 160.f), FVector(1200.f, 0.f, 30.f)));
	TestTrue(TEXT("shot into the ground right beside"), MineRules::IsShot(Mine, FVector(0.f, 0.f, 160.f), FVector(980.f, 20.f, 0.f)));
	TestFalse(TEXT("the shot ended before it"), MineRules::IsShot(Mine, FVector(0.f, 0.f, 60.f), FVector(900.f, 0.f, 30.f)));
	TestFalse(TEXT("high over it"), MineRules::IsShot(Mine, FVector(0.f, 0.f, 160.f), FVector(5000.f, 0.f, 160.f)));

	// Kept in the save with the places.
	FArsenal A = FArsenal::Starting();
	A.bLandmines = true;
	FLakeSaveEntry E;
	E.StoreArsenal(A);
	FArsenal B;
	E.RestoreArsenal(B);
	TestTrue(TEXT("saved"), B.bLandmines && !B.bInstinct);
	TestTrue(TEXT("older saves have none"), !FLakeSaveEntry().bLandmines && FLakeSaveEntry().MineSpots.Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLandmineBlastTest, "AndroidGame2.Special.LandmineBlast", LandmineTestsLocal::Flags)
bool FLandmineBlastTest::RunTest(const FString& Parameters)
{
	using namespace LandmineTestsLocal;
	{
		// A giant, 7 m tall and tough, steps on it; whoever is near dies with him, far away and behind a wall not.
		FMineWorld W;
		ALandmine::Lay(W.World, FVector::ZeroVector);
		AEnemyCreature* Near = W.Creature(EEnemyKind::Spear, 600.f, 0.f);
		AEnemyCreature* Far = W.Creature(EEnemyKind::Spear, 1100.f, 0.f);
		AEnemyCreature* Flyer = W.Creature(EEnemyKind::Flyer, 0.f, 200.f, 300.f);
		W.Box(FVector(-350.f, 0, 300.f), FVector(20.f, 600.f, 300.f));
		AEnemyCreature* Behind = W.Creature(EEnemyKind::Spear, -500.f, 0.f);
		AFPSCharacter* Player = W.Spawn<AFPSCharacter>(0.f, 1200.f);
		W.TickMines(1.f);
		TestTrue(TEXT("nobody on it: it lies there"), W.Left() == 1 && !Near->IsDead() && !Flyer->IsDead());
		AEnemyCreature* Giant = W.Creature(EEnemyKind::Giant, 0.f, 60.f);
		W.TickMines();
		TestTrue(TEXT("the giant stepped on it: dead"), W.Left() == 0 && Giant->IsDead());
		TestTrue(TEXT("6 m away: dead"), Near->IsDead());
		TestTrue(TEXT("flying low over it: dead"), Flyer->IsDead());
		TestFalse(TEXT("11 m away: alive"), Far->IsDead());
		TestFalse(TEXT("behind a wall: alive"), Behind->IsDead());
		TestFalse(TEXT("player 12 m away: alive"), Player->IsDead());
	}
	{
		// Shot from afar; the one beside it goes off too, the third is too far away.
		FMineWorld W;
		ALandmine::Lay(W.World, FVector::ZeroVector);
		ALandmine::Lay(W.World, FVector(300.f, 0, 0));
		ALandmine::Lay(W.World, FVector(2000.f, 0, 0));
		AEnemyCreature* Enemy = W.Creature(EEnemyKind::Spear, 1000.f, 0.f);
		const FVector Eye(-3000.f, 0, 160.f);
		ALandmine::ShotAlong(W.World, Eye, FVector(3000.f, 0, 160.f));
		W.TickMines(0.5f);
		TestEqual(TEXT("a shot over them does nothing"), W.Left(), 3);
		ALandmine::ShotAlong(W.World, Eye, FVector(5.f, 0, 0));
		W.TickMines();
		TestTrue(TEXT("shot: goes off (the enemy is 10 m from it)"), W.Left() == 2 && !Enemy->IsDead());
		W.TickMines(0.5f);
		TestTrue(TEXT("the one 3 m beside it goes off a moment later"), W.Left() == 1 && Enemy->IsDead());
	}
	{
		// The player steps on one, the ally beside him dies as well.
		FMineWorld W;
		ALandmine::Lay(W.World, FVector::ZeroVector);
		AAllyFighter* Ally = W.Spawn<AAllyFighter>(500.f, 0.f);
		AFPSCharacter* Player = W.Spawn<AFPSCharacter>(30.f, 0.f);
		W.TickMines();
		TestTrue(TEXT("the player: killed by a landmine"), Player->IsDead() && Player->WasKilledByLandmine() && !Player->WasKilledByOwnBlast());
		TestTrue(TEXT("the ally too"), Ally->IsDead());
	}
	{
		// A grenade or rocket right beside it sets it off, one far away doesn't.
		FMineWorld W;
		ALandmine::Lay(W.World, FVector::ZeroVector);
		AFPSCharacter* Player = W.Spawn<AFPSCharacter>(-4000.f, 0.f);
		AExplosive::Blast(W.World, FVector(700.f, 0, 20.f), 800.f, 100.f, Player, nullptr);
		W.TickMines(0.5f);
		TestEqual(TEXT("a blast 7 m away"), W.Left(), 1);
		AExplosive::Blast(W.World, FVector(200.f, 0, 20.f), 800.f, 100.f, Player, nullptr);
		W.TickMines(0.5f);
		TestEqual(TEXT("a blast 2 m away"), W.Left(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLandmineMissionTest, "AndroidGame2.Special.LandmineMissions", LandmineTestsLocal::Flags)
bool FLandmineMissionTest::RunTest(const FString& Parameters)
{
	// The Lake itself, as the game plays it.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LandmineMissionWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	const FURL URL;
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	const ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	if (TestTrue(TEXT("game mode"), Lake && GM && GM->IsLakeCampaign() && PC))
	{
		PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
		const FLakeTerrain& T = Lake->GetTerrain();
		using MineRules::ETap;
		GM->StartNewGame(true);
		GM->ChooseSpecial(SpecialRules::EPlan::FirstHalf, EWeapon::Landmines);
		TestTrue(TEXT("always its own days"), GM->GetSpecialChoice().Plan == SpecialRules::EPlan::OwnDays && GM->HasLandmines());
		GM->LeaveStartShop();

		const FVector2D Start = T.PlayerSpawnXY();
		TestTrue(TEXT("not in the lake"), GM->TapMine(FVector2D::ZeroVector, 1.f) == ETap::NoRoom);
		TestTrue(TEXT("not outside the map"), GM->TapMine(FVector2D(900.f, 0.f), 1.f) == ETap::NoRoom);
		FVector2D Spot;
		FVector Where;
		TestTrue(TEXT("at the start: moved off it"), !ALandmine::FindSpot(*Lake, Start, Spot, Where) || FVector2D::Distance(Spot, Start) >= MineRules::FromStartMetres);
		int32 Trees = 0;
		for (const ALakeWorld::FFellableTree& Tree : Lake->GetFellableTrees())
		{
			const FVector2D Trunk(Lake->ToMetres(Tree.TrunkT.GetLocation()));
			if (T.ClearOfBoundary(Trunk) > 5.f) // (not those in the fog)
			{
				++Trees;
				const bool bRoom = ALandmine::FindSpot(*Lake, Trunk, Spot, Where);
				TestTrue(FString::Printf(TEXT("tree at %.0f, %.0f: a place beside its trunk (%d, %.1f m)"), Trunk.X, Trunk.Y, bRoom, FVector2D::Distance(Spot, Trunk)), bRoom && FVector2D::Distance(Spot, Trunk) > 0.4f);
			}
		}
		TestTrue(TEXT("trees on the meadow"), Trees > 20);

		// Round the lake, 12 m from the water: five of them lie on the ground when the mission starts.
		auto Shore = [&](int32 i)
		{
			const FVector2D S = T.ShorePoint(T.YardAngle + 0.6f + i * 0.7f);
			return S + T.InlandNormal(S.X, S.Y) * 12.f;
		};
		for (int32 i = 0; i < MineRules::PerMission; ++i)
		{
			TestTrue(FString::Printf(TEXT("mine %d placed"), i + 1), GM->TapMine(Shore(i), 1.f) == ETap::Placed);
		}
		TestTrue(TEXT("no sixth"), GM->TapMine(Shore(5), 1.f) == ETap::AllPlaced);
		const FVector2D First = GM->GetMineSpots()[0];
		TestTrue(TEXT("tapped again: taken away"), GM->TapMine(First + FVector2D(0.5f, 0.f), 1.f) == ETap::Removed && GM->GetMineSpots().Num() == 4);
		TestTrue(TEXT("... and placed again"), GM->TapMine(First, 1.f) == ETap::Placed);
		GM->ContinueFromBriefing();
		const TArray<const ALandmine*> Mines = ALandmine::All(World);
		TestEqual(TEXT("mission 1: five on the map"), Mines.Num(), 5);
		for (const ALandmine* M : Mines)
		{
			const FVector At = M->GetActorLocation();
			TestNearlyEqual(TEXT("on the ground"), float(At.Z), Lake->GetGroundZ(FVector2D(At)), 25.f);
		}

		// The next mission proposes the same places, and all five are there again, though one went off.
		const_cast<ALandmine*>(Mines[0])->Destroy();
		const TArray<FVector2D> Before = GM->GetMineSpots();
		GM->GoToDay(11);
		TestTrue(TEXT("mission 11 proposes the same"), GM->HasLandmines() && GM->GetMineSpots() == Before);
		TestEqual(TEXT("none lie there yet"), ALandmine::All(World).Num(), 0);
		GM->ContinueFromBriefing();
		TestEqual(TEXT("mission 11: five"), ALandmine::All(World).Num(), 5);
		GM->GoToDay(12);
		GM->ContinueFromBriefing();
		TestTrue(TEXT("mission 12: over"), !GM->HasLandmines() && ALandmine::All(World).Num() == 0);

		// The map to choose on: the lake is blue, the yard isn't, the fog is grey.
		FIntPoint Size;
		const TArray<FColor> Plan = LakePlan::Paint(T, Size);
		const FBox2D Extent = LakePlan::Extent(T);
		auto ColourAt = [&](const FVector2D& M)
		{
			const int32 Col = FMath::Clamp(int32((M.Y - Extent.Min.Y) / Extent.GetSize().Y * Size.X), 0, Size.X - 1);
			const int32 Row = FMath::Clamp(int32((Extent.Max.X - M.X) / Extent.GetSize().X * Size.Y), 0, Size.Y - 1);
			return Plan[Row * Size.X + Col];
		};
		TestTrue(TEXT("the picture is whole"), Plan.Num() == Size.X * Size.Y && Size.X > 200 && Size.Y > 200);
		TestTrue(TEXT("lake"), ColourAt(FVector2D::ZeroVector).B > ColourAt(FVector2D::ZeroVector).R + 50);
		TestTrue(TEXT("grass"), ColourAt(Shore(0)).G > ColourAt(Shore(0)).B);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
