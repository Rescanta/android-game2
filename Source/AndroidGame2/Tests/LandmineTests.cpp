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
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/Landmine.h"
#include "Player/SpecialItems.h"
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
	TestTrue(TEXT("five in a mission, or four invisible ones"), MineRules::PerMissionOf(false) == 5 && MineRules::PerMissionOf(true) == 4);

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
	TestTrue(TEXT("older saves have none"), !FLakeSaveEntry().bLandmines && FLakeSaveEntry().GetMinePlaces().Num() == 0);
	FLakeSaveEntry Old;
	Old.MineSpots = { FVector2D(3.f, 4.f) };
	TestTrue(TEXT("places from before the heights were kept"), Old.GetMinePlaces().Num() == 1 && Old.GetMinePlaces()[0] == FVector(3.f, 4.f, MineRules::OnGround));
	SpecialRules::FChoice Ways;
	Ways.Plan = EPlan::OwnDays;
	Ways.Item = EWeapon::Landmines;
	Ways.Way = 1;
	E.StoreSpecialChoice(Ways);
	TestTrue(TEXT("which way is saved"), E.GetSpecialChoice().MinesHidden() && !FLakeSaveEntry().GetSpecialChoice().MinesHidden());
	TestTrue(TEXT("marked before missions 1 to 10"), Ways.PlantsOn(1) && Ways.PlantsOn(10) && !Ways.PlantsOn(11) && !Ways.PlantsOn(12));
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
		// An invisible one: a click when stepped on, and it goes off with the next step.
		FMineWorld W;
		ALandmine* Mine = ALandmine::Lay(W.World, FVector::ZeroVector, EMineKind::Hidden);
		TestTrue(TEXT("nothing to see"), Mine->GetKind() == EMineKind::Hidden && Mine->FindComponentByClass<UStaticMeshComponent>() == nullptr);
		AFPSCharacter* Player = W.Spawn<AFPSCharacter>(300.f, 0.f);
		W.TickMines(1.f);
		TestFalse(TEXT("nobody on it"), Mine->HasClicked());
		W.Stand(Player, 40.f, 0.f);
		W.TickMines(2.f);
		TestTrue(TEXT("on it, standing still: only the click"), Mine->HasClicked() && W.Left() == 1 && !Player->IsDead());
		W.Stand(Player, 40.f, 30.f);
		W.TickMines(1.f);
		TestTrue(TEXT("shifting a little: still nothing"), W.Left() == 1 && !Player->IsDead());
		W.Stand(Player, 40.f, 110.f);
		W.TickMines(0.1f);
		TestTrue(TEXT("the next step: it blows up"), W.Left() == 0 && Player->IsDead() && Player->WasKilledByLandmine());
	}
	{
		// An enemy running over an invisible one: the click is heard first, then it is dead. Shots and blasts set it off too.
		FMineWorld W;
		ALandmine::Lay(W.World, FVector::ZeroVector, EMineKind::Hidden);
		AEnemyCreature* Enemy = W.Creature(EEnemyKind::Spear, 20.f, 0.f);
		W.TickMines();
		W.Stand(Enemy, 200.f, 0.f);
		W.TickMines(0.1f);
		TestFalse(TEXT("not at once"), Enemy->IsDead());
		W.TickMines(0.3f);
		TestTrue(TEXT("a quarter of a second after the click"), Enemy->IsDead() && W.Left() == 0);
		ALandmine::Lay(W.World, FVector(3000.f, 0, 0), EMineKind::Hidden);
		ALandmine::ShotAlong(W.World, FVector(0, 0, 160.f), FVector(6000.f, 0, 60.f));
		W.TickMines(0.2f);
		TestEqual(TEXT("there is no light to shoot at"), W.Left(), 1);
		ALandmine::ShotAlong(W.World, FVector(2000.f, 0, 160.f), FVector(3000.f, 10.f, 0));
		W.TickMines(0.2f);
		TestEqual(TEXT("the ground right there"), W.Left(), 0);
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
		auto Ground = [](const FVector2D& P) { return FVector(P, MineRules::OnGround); };
		TestTrue(TEXT("not in the lake"), GM->MarkMine(Ground(FVector2D::ZeroVector)) == ETap::NoRoom);
		TestTrue(TEXT("not outside the map"), GM->MarkMine(Ground(FVector2D(900.f, 0.f))) == ETap::NoRoom);
		FVector Spot, Where;
		TestTrue(TEXT("at the start: moved off it"), !ALandmine::FindSpot(*Lake, Ground(Start), Spot, Where) || FVector2D::Distance(FVector2D(Spot), Start) >= MineRules::FromStartMetres);
		int32 Trees = 0;
		for (const ALakeWorld::FFellableTree& Tree : Lake->GetFellableTrees())
		{
			const FVector2D Trunk(Lake->ToMetres(Tree.TrunkT.GetLocation()));
			if (T.ClearOfBoundary(Trunk) > 5.f) // (not those in the fog)
			{
				++Trees;
				const bool bRoom = ALandmine::FindSpot(*Lake, Ground(Trunk), Spot, Where);
				const float Off = FVector2D::Distance(FVector2D(Spot), Trunk);
				TestTrue(FString::Printf(TEXT("tree at %.0f, %.0f: a place beside its trunk (%d, %.1f m)"), Trunk.X, Trunk.Y, bRoom, Off), bRoom && Off > 0.4f);
			}
		}
		TestTrue(TEXT("trees on the meadow"), Trees > 20);

		// Round the lake, 12 m from the water.
		auto Shore = [&](int32 i)
		{
			const FVector2D S = T.ShorePoint(T.YardAngle + 0.6f + i * 0.35f);
			return Ground(S + T.InlandNormal(S.X, S.Y) * 12.f);
		};
		auto Mines = [&] { return ALandmine::All(World); };
		AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());

		// VISIBLE ONES. CONTINUE after the briefing: nobody else about, only landmines in the hands, and the places marked are for mission 2.
		GM->ContinueFromBriefing();
		TestTrue(TEXT("marking comes before the mission"), GM->IsPlanting() && !GM->IsMenuVisible());
		TestTrue(TEXT("only landmines"), Player->IsPlanting() && Player->GetArsenal().NumCarried() == 1 && Player->GetArsenal().Has(EWeapon::Landmines));
		TestEqual(TEXT("no enemies"), GM->GetAliveEnemies(), 0);
		UGameplayStatics::ApplyDamage(Player, 50.f, nullptr, nullptr, nullptr);
		TestEqual(TEXT("nothing hurts"), Player->GetHealth(), Player->GetMaxHealth());
		for (int32 i = 0; i < 5; ++i)
		{
			TestTrue(FString::Printf(TEXT("place %d marked"), i + 1), GM->MarkMine(Shore(i)) == ETap::Placed);
		}
		TestTrue(TEXT("no sixth"), GM->MarkMine(Shore(5)) == ETap::AllPlaced);
		const FVector First = GM->GetMineMarks()[0];
		TestTrue(TEXT("once more: taken back"), GM->MarkMine(First + FVector(0.5f, 0.f, 0.f)) == ETap::Removed && GM->GetMineMarks().Num() == 4);
		TestTrue(TEXT("... and marked again"), GM->MarkMine(First) == ETap::Placed);
		TestTrue(TEXT("marks are no mines"), ALandmine::Marks(World).Num() == 5 && Mines().Num() == 0);
		for (const ALandmine* M : ALandmine::Marks(World))
		{
			Player->SetActorLocation(M->GetActorLocation() + FVector(0, 0, 95.f), false, nullptr, ETeleportType::TeleportPhysics);
			ALandmine::ShotAlong(World, M->GetActorLocation() + FVector(-300.f, 0, 50.f), M->GetActorLocation());
			const_cast<ALandmine*>(M)->Tick(0.1f);
		}
		TestTrue(TEXT("stepped on or shot: nothing"), ALandmine::Marks(World).Num() == 5 && !Player->IsDead());
		const FLakeSaveEntry Walking = GM->MakeSave(*Player, TEXT("walking"));
		TestTrue(TEXT("saved while marking: the own weapons, mission 1, no mines in it"), Walking.Day == 1 && Walking.Slots[0] == uint8(EWeapon::Knife) && Walking.MinePlaces.Num() == 0);
		GM->FinishPlanting();
		TestTrue(TEXT("DONE: the mission starts"), GM->GetMatchState() == ELakeMatchState::Playing && !Player->IsPlanting() && GM->GetAliveEnemies() > 0);
		TestTrue(TEXT("own weapons again, at the start"), Player->GetArsenal().Has(EWeapon::Knife) && !Player->GetArsenal().Has(EWeapon::Landmines) && Player->GetArsenal().bLandmines
			&& FVector::Dist2D(Player->GetActorLocation(), Lake->GetPlayerSpawnTransform().GetLocation()) < 50.f);
		TestTrue(TEXT("mission 1: none yet"), Mines().Num() == 0 && ALandmine::Marks(World).Num() == 0);

		// Mission 2: those five; the same places are proposed for mission 3, one is changed.
		GM->GoToDay(2);
		TestTrue(TEXT("none lie there during the briefing"), Mines().Num() == 0 && GM->GetMineMarks().Num() == 5);
		GM->ContinueFromBriefing();
		TestEqual(TEXT("proposed"), ALandmine::Marks(World).Num(), 5);
		TestTrue(TEXT("the first one taken back"), GM->MarkMine(First) == ETap::Removed);
		TestTrue(TEXT("another place"), GM->MarkMine(Shore(8)) == ETap::Placed);
		GM->FinishPlanting();
		TestEqual(TEXT("mission 2: five on the map"), Mines().Num(), 5);
		TestTrue(TEXT("the first one where it was marked before mission 1"), Mines().ContainsByPredicate([&](const ALandmine* M) { return FVector2D::Distance(FVector2D(Lake->ToMetres(M->GetActorLocation())), FVector2D(First)) < 0.1f; }));
		for (const ALandmine* M : Mines())
		{
			const FVector At = M->GetActorLocation();
			TestNearlyEqual(TEXT("on the ground"), float(At.Z), Lake->GetGroundZ(FVector2D(At)), 25.f);
			TestTrue(TEXT("seen"), M->GetKind() == EMineKind::Visible);
		}
		const_cast<ALandmine*>(Mines()[0])->Destroy();
		TestTrue(TEXT("saved in mission 2: as it began"), GM->MakeSave(*Player, TEXT("2")).MinePlaces.Num() == 5);
		GM->GoToDay(3);
		GM->ContinueFromBriefing();
		GM->FinishPlanting();
		TestEqual(TEXT("mission 3: never more than five"), Mines().Num(), 5);
		TestFalse(TEXT("the first one was moved"), Mines().ContainsByPredicate([&](const ALandmine* M) { return FVector2D::Distance(FVector2D(Lake->ToMetres(M->GetActorLocation())), FVector2D(First)) < 0.1f; }));
		GM->GoToDay(11);
		GM->ContinueFromBriefing();
		TestTrue(TEXT("mission 11: nothing to mark any more, five lie there"), !GM->IsPlanting() && GM->GetMatchState() == ELakeMatchState::Playing && Mines().Num() == 5);
		GM->GoToDay(12);
		GM->ContinueFromBriefing();
		TestTrue(TEXT("mission 12: over"), !GM->HasLandmines() && Mines().Num() == 0 && GM->GetMatchState() == ELakeMatchState::Playing);

		// INVISIBLE ONES: 4 a mission, those that didn't go off stay.
		GM->ReplayFromDay1();
		TestTrue(TEXT("over from mission 1: none"), GM->GetMineSpots().Num() == 0 && GM->GetMineMarks().Num() == 0);
		GM->ChooseSpecial(SpecialRules::EPlan::OwnDays, EWeapon::Landmines, 1);
		Player = Cast<AFPSCharacter>(PC->GetPawn());
		for (int32 Day = 1; Day <= 3; ++Day)
		{
			if (Day > 1)
			{
				GM->GoToDay(Day);
			}
			GM->ContinueFromBriefing();
			TestEqual(TEXT("nothing proposed"), GM->GetMineMarks().Num(), 0);
			for (int32 i = 0; i < 4; ++i)
			{
				TestTrue(TEXT("marked"), GM->MarkMine(Shore(i + (Day - 1) * 4)) == ETap::Placed);
			}
			TestTrue(TEXT("no fifth"), GM->MarkMine(Shore(13)) == ETap::AllPlaced);
			GM->FinishPlanting();
			TestEqual(FString::Printf(TEXT("mission %d: invisible mines"), Day), Mines().Num(), Day == 1 ? 0 : Day == 2 ? 4 : 7);
			if (Day == 2)
			{
				TestTrue(TEXT("nothing to see"), Mines()[0]->GetKind() == EMineKind::Hidden && Mines()[0]->FindComponentByClass<UStaticMeshComponent>() == nullptr);
				const_cast<ALandmine*>(Mines()[0])->Destroy(); // one went off
			}
		}
		const FLakeSaveEntry Third = GM->MakeSave(*Player, TEXT("3"));
		TestTrue(TEXT("saved"), Third.MinePlaces.Num() == 7 && Third.SpecialWay == 1);
		GM->ApplySave(Third);
		GM->ContinueFromBriefing();
		TestTrue(TEXT("loaded: marking again"), GM->IsPlanting() && GM->GetMineMarks().Num() == 0);
		GM->ApplySave(Third); // (loaded while marking)
		TestTrue(TEXT("the own weapons are back"), !Player->IsPlanting() && Player->GetArsenal().Has(EWeapon::Knife));
		GM->ContinueFromBriefing();
		GM->FinishPlanting();
		TestEqual(TEXT("... and the seven lie there"), Mines().Num(), 7);

		// Upstairs in the lake castle one lies on that floor, not on the ground below it.
		const FVector2D Castle = T.LakeCastleFrame().Origin;
		int32 Upstairs = 0;
		for (float X = -8.f; X <= 8.f; X += 2.f)
		{
			const FVector2D P = Castle + FVector2D(X, X * 0.5f);
			const float GroundZ = Lake->GetGroundZ(FVector2D(Lake->GetActorLocation()) + P * 100.f);
			const FVector Above(FVector2D(Lake->GetActorLocation()) + P * 100.f, GroundZ + 650.f);
			FHitResult Hit;
			if (World->LineTraceSingleByObjectType(Hit, Above, Above - FVector(0, 0, 350.f), FCollisionObjectQueryParams(ECC_WorldStatic)) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > 0.9f)
			{
				const float Z = Lake->ToMetres(Hit.ImpactPoint).Z;
				Upstairs += ALandmine::FindSpot(*Lake, FVector(P, Z), Spot, Where) && FMath::Abs(Spot.Z - Z) < 0.1f;
			}
		}
		TestTrue(FString::Printf(TEXT("upstairs: %d places"), Upstairs), Upstairs > 0);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
