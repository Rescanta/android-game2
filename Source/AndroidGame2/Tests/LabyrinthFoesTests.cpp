#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Ally/AllyFighter.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Game/LabyrinthFoes.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Player/FPSCharacter.h"
#include "World/LabyrinthLayout.h"
#include "World/LabyrinthNav.h"
#include "World/LabyrinthThemes.h"
#include "World/LakeWorld.h"

namespace LabyrinthFoesTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FMazeWorld
	{
		UWorld* World = nullptr;
		ALakeWorld* Lake = nullptr;
		explicit FMazeWorld(int32 Level)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LabyrinthFoesWorld"));
			FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
			Ctx.SetCurrentWorld(World);
			FURL URL;
			URL.AddOption(TEXT("Labyrinth"));
			URL.AddOption(*FString::Printf(TEXT("LabyrinthLevel=%d"), Level));
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->NotifyBeginPlay();
			}
			Lake = World->SpawnActor<ALakeWorld>();
			Tick(3);
		}
		~FMazeWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(int32 Frames = 1)
		{
			for (int32 i = 0; i < Frames; ++i)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
		}
		FVector At(const FVector& M) const { return Lake->GetActorLocation() + M * 100.f; }
		FVector FeetM(const APawn* P) const { return Lake->ToMetres(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight())); }
		/** Somebody for them to go for, who just stands there. */
		AAllyFighter* Victim(const FVector& FloorM)
		{
			AAllyFighter* F = World->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), FTransform(At(FloorM) + FVector(0, 0, 92.f)));
			F->SetActorTickEnabled(false);
			return F;
		}
		AEnemyCreature* Foe(LabyrinthFoes::EFoe Kind, const FVector& FloorM)
		{
			const FTransform T(FRotator::ZeroRotator, At(FloorM));
			AEnemyCreature* E = World->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			E->MakeLabyrinthFoe(Kind);
			const float Up = E->GetKind() == EEnemyKind::Flyer ? FLabyrinthNav::FlyHeightM * 100.f : E->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f;
			E->FinishSpawning(FTransform(FRotator::ZeroRotator, At(FloorM) + FVector(0, 0, Up)));
			return E;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthFoesTest, "AndroidGame2.Labyrinth.Foes", LabyrinthFoesTestsLocal::Flags)
bool FLabyrinthFoesTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthFoes;
	// The user's order: spears, flyers, giants, fire breathers, the red one with the axe.
	const EFoe Order[] = { EFoe::Spear, EFoe::Flyer, EFoe::Giant, EFoe::Fire, EFoe::Axe };
	TestEqual(TEXT("five kinds"), Stages().Num(), NumFoes);
	float Before = 0.f, HealthBefore = 0.f;
	for (int32 i = 0; i < Stages().Num(); ++i)
	{
		const FStage& S = Stages()[i];
		TestTrue(TEXT("in this order"), S.Foe == Order[i]);
		TestTrue(TEXT("later than the last group of the kind before"), S.FromSeconds > Before);
		Before = S.FromSeconds + S.GroupSeconds * (S.Groups.Num() - 1);
		TestTrue(TEXT("somebody comes"), S.Total() > 0);
	}
	TestTrue(TEXT("the last one is the strongest"), Health(EFoe::Axe) > Health(EFoe::Giant) * 2.f && Health(EFoe::Giant) > Health(EFoe::Fire) && Health(EFoe::Fire) > Health(EFoe::Flyer) && Health(EFoe::Flyer) > Health(EFoe::Spear));
	TestEqual(TEXT("one brute with an axe"), Stages().Last().Total(), 1);

	// A play in which everybody is shot 20 s after they came.
	FRun Run;
	TArray<float> Dies[NumFoes];
	int32 Came = 0, News = 0;
	TArray<EFoe> BeatenInOrder;
	for (float T = 0.f; T < 900.f && !Run.IsAllBeaten(); T += 0.1f)
	{
		int32 Alive[NumFoes] = {}, All = 0;
		for (int32 k = 0; k < NumFoes; ++k)
		{
			Dies[k].RemoveAll([&](float At) { return At <= T; });
			All += Alive[k] = Dies[k].Num();
		}
		EFoe New = EFoe::Count;
		if (Run.Tick(0.1f, All, &New))
		{
			TestTrue(TEXT("announced in order"), New == Order[News]);
			++News;
		}
		TestTrue(TEXT("never a crowd"), All + Run.Queue.Num() <= MaxAliveForMore + 4);
		const EFoe Down = Run.TakeBeaten(Alive);
		if (Down != EFoe::Count)
		{
			BeatenInOrder.Add(Down);
		}
		if (Run.Queue.Num() > 0)
		{
			Dies[int32(Run.Queue[0])].Add(T + 20.f);
			Run.Queue.RemoveAt(0);
			++Came;
		}
	}
	TestEqual(TEXT("all of them came"), Came, TotalFoes());
	TestEqual(TEXT("each kind announced once"), News, NumFoes);
	TestTrue(TEXT("every kind beaten"), Run.IsAllBeaten());
	TestEqual(TEXT("... reported once each"), BeatenInOrder.Num(), NumFoes);
	TestEqual(TEXT("nobody is left to come"), Run.ToCome(), 0);
	for (int32 i = 0; i < 6000; ++i)
	{
		Run.Tick(0.1f, 0);
	}
	TestTrue(TEXT("and nobody comes any more: the way out in peace"), Run.IsAllSent() && Run.Queue.Num() == 0);

	// Whoever doesn't shoot isn't buried under them.
	FRun Slow;
	int32 Standing = 0;
	for (int32 i = 0; i < 9000; ++i)
	{
		Slow.Tick(0.1f, Standing);
		Standing += Slow.Queue.Num();
		Slow.Queue.Reset();
	}
	TestTrue(FString::Printf(TEXT("only a few at a time (%d)"), Standing), Standing <= MaxAliveForMore + 4);

	// Out within the first minutes: only spear enemies have come.
	FRun Quick;
	EFoe Next = EFoe::Count;
	TestNearlyEqual(TEXT("the first ones after a while"), Quick.NextKindIn(Next), Stages()[0].FromSeconds, 0.01f);
	for (int32 i = 0; i < 1700; ++i)
	{
		Quick.Tick(0.1f, 0);
		TestTrue(TEXT("only spears"), !Quick.Queue.ContainsByPredicate([](EFoe F) { return F != EFoe::Spear; }));
		Quick.Queue.Reset();
	}
	TestTrue(TEXT("flyers next"), Quick.NextKindIn(Next) > 0.f && Next == EFoe::Flyer);

	// The code that skips time: those who would have come by then don't, the last one always does.
	FRun Skipped;
	Skipped.Skip(5.f * 60.f);
	TestTrue(TEXT("5 minutes: spears and flyers are past"), Skipped.bBeaten[int32(EFoe::Spear)] && Skipped.bBeaten[int32(EFoe::Flyer)] && Skipped.NextKindIn(Next) > 0.f && Next == EFoe::Giant);
	Skipped.Skip(60.f * 60.f);
	TestEqual(TEXT("an hour: the brute is still to come"), Skipped.ToCome(), 1);
	TestTrue(TEXT("... now"), Skipped.Tick(0.1f, 0) && Skipped.Queue.Num() == 1 && Skipped.Queue[0] == EFoe::Axe);

	// Pistol (in hand), shotgun, rifle, knife, and 4-8 grenades at random.
	const FArsenal A = StartingArsenal();
	TestTrue(TEXT("pistol, shotgun, rifle and knife"), A.NumCarried() == 4 && A.Has(EWeapon::Pistol) && A.Has(EWeapon::Shotgun) && A.Has(EWeapon::Rifle) && A.Has(EWeapon::Knife));
	TestEqual(TEXT("pistol in hand"), A.GetCurrent(), EWeapon::Pistol);
	FRandomStream Rng(7);
	TSet<int32> Bags;
	for (int32 i = 0; i < 400; ++i)
	{
		Bags.Add(RollGrenades(Rng));
	}
	TestEqual(TEXT("4, 5, 6, 7 or 8 grenades"), Bags.Num(), 5);
	TestTrue(TEXT("no fewer, no more"), Bags.Contains(4) && Bags.Contains(8));

	// The bullets are enough: each kind's health at most half of what one filling of the guns does.
	float Fire = 0.f;
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = A.GetWeaponInSlot(i);
		const FWeaponSpec& Spec = FWeaponSpec::Get(W);
		if (W == EWeapon::Pistol || W == EWeapon::Shotgun || W == EWeapon::Rifle)
		{
			Fire += A.StateOfSlot(i).TotalAmmo() * Spec.Damage * FMath::Max(1, Spec.Pellets);
		}
	}
	for (const FStage& S : Stages())
	{
		TestTrue(FString::Printf(TEXT("%s: %.0f health against %.0f damage"), Name(S.Foe), S.Total() * Health(S.Foe), Fire), S.Total() * Health(S.Foe) < Fire * 0.5f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthNavTest, "AndroidGame2.Labyrinth.Nav", LabyrinthFoesTestsLocal::Flags)
bool FLabyrinthNavTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	FRandomStream Rng(11);
	for (int32 Level = 1; Level <= NumLevels(); ++Level)
	{
		const FMaze& M = GetMaze(Level);
		FLabyrinthNav Nav;
		Nav.Build(M, !LabyrinthThemes::Get(Level).bRoof);
		const FString Name = FString::Printf(TEXT("level %d: "), Level);

		// Feet anywhere in a cell are in that cell, on the stairs too.
		int32 WrongCell = 0;
		for (int32 i = 0; i < M.Cells.Num(); ++i)
		{
			const FCellCoord C = M.FromIndex(i);
			const ECellRole R = M.Cells[i].Role;
			if (R == ECellRole::Normal || R == ECellRole::Start || R == ECellRole::Exit || R == ECellRole::DropLanding || R == ECellRole::StairLowerA || R == ECellRole::StairUpperB)
			{
				for (const FVector2D& Off : { FVector2D(0, 0), FVector2D(2, 0), FVector2D(-2, 0), FVector2D(0, 2), FVector2D(0, -2) })
				{
					const FVector2D P = M.CellCenterXY(C.X, C.Y) + Off;
					const float Z = M.FloorBelow(P.X, P.Y, FMaze::FloorZ(C.Floor) + (R == ECellRole::StairLowerA ? 1.f : 0.1f));
					WrongCell += Nav.CellOf(FVector(P, Z)) != i;
				}
			}
		}
		TestEqual(Name + TEXT("cells told from feet"), WrongCell, 0);

		// Points walked / flown along the way they are shown: always through openings, and there in the end.
		int32 Ways = 0, Bad = 0, Through = 0;
		for (int32 Try = 0; Try < 60; ++Try)
		{
			const bool bFly = Try % 2 == 1;
			TArray<int32> Near = Nav.CellsAround(M.CellFloorPos(M.StartCell), 0, 1000, true);
			const FVector Goal = Nav.CellFloor(Near[Rng.RandRange(0, Near.Num() - 1)]);
			TArray<int32> From = Nav.CellsAround(Goal, 3, 60, bFly);
			if (From.Num() == 0)
			{
				continue;
			}
			++Ways;
			FVector P = Nav.CellFloor(From[Rng.RandRange(0, From.Num() - 1)]);
			const FVector GoalMid = Goal + FVector(0, 0, 0.9f);
			if (bFly)
			{
				P.Z += FLabyrinthNav::FlyHeightM;
			}
			bool bThere = false;
			for (int32 Step = 0; Step < 6000 && !bThere; ++Step)
			{
				const int32 Cell = Nav.CellOf(P);
				if (bFly)
				{
					FVector Next;
					const FVector To = Nav.NextFlyPoint(P, GoalMid, Next) ? Next : GoalMid;
					P += (To - P).GetClampedToMaxSize(0.2f);
					bThere = FVector::Dist(P, GoalMid) < 1.f || (Nav.IsOpenAbove(P) && P.Z > FMaze::FloorZ(M.Floors - 1) + TopWallHeightM && FVector2D::Distance(FVector2D(P), FVector2D(Goal)) < 7.6f);
				}
				else
				{
					const FVector2D To = Nav.NextPoint(P, Goal, 0.4f);
					const FVector2D XY = FVector2D(P) + (To - FVector2D(P)).GetClampedToMaxSize(0.12f);
					P = FVector(XY, M.FloorBelow(XY.X, XY.Y, P.Z));
					bThere = FVector::Dist(P, Goal) < 1.f;
				}
				const int32 Now = Nav.CellOf(P);
				const bool bOver = bFly && P.Z > FMaze::FloorZ(M.Floors - 1) + TopWallHeightM;
				if (Now != Cell && !bOver)
				{
					TArray<int32> A, B;
					M.GetNeighbors(Cell, A);
					M.GetNeighbors(Now, B);
					if (!(A.Contains(Now) || (bFly && B.Contains(Cell))))
					{
						if (Through++ < 3)
						{
							const FCellCoord C = M.FromIndex(Cell), D = M.FromIndex(Now);
							AddInfo(FString::Printf(TEXT("%s%s from (%d, %d, %d) to (%d, %d, %d) at %s"), *Name, bFly ? TEXT("flyer") : TEXT("walker"), C.X, C.Y, C.Floor, D.X, D.Y, D.Floor, *P.ToCompactString()));
						}
					}
				}
			}
			Bad += !bThere;
			if (!bThere)
			{
				const FCellCoord C = M.FromIndex(Nav.CellOf(P));
				AddInfo(FString::Printf(TEXT("%s%s stopped in (%d, %d, %d) at %s, %d to go to %s"), *Name, bFly ? TEXT("flyer") : TEXT("walker"), C.X, C.Y, C.Floor, *P.ToCompactString(), Nav.Steps(P, Goal, bFly), *Goal.ToCompactString()));
			}
		}
		TestTrue(Name + TEXT("ways tried"), Ways > 20);
		TestEqual(Name + TEXT("never through a wall"), Through, 0);
		TestEqual(Name + TEXT("always there in the end"), Bad, 0);

		// Around the start there is room for them to come from, near enough and not too near.
		TestTrue(Name + TEXT("cells to come from"), Nav.CellsAround(M.CellFloorPos(M.StartCell), 3, LabyrinthFoes::SpawnMaxSteps, false).Num() >= 5);

		// One-way gates and locked doors are walls for them; an opened door isn't.
		TArray<bool> Open;
		Open.Init(false, M.Gates.Num());
		for (int32 i = 0; i < M.Gates.Num(); ++i)
		{
			const FGate& G = M.Gates[i];
			const int32 A = M.Index(G.X, G.Y, G.Floor), B = M.Index(G.X + DirDX[G.Dir], G.Y + DirDY[G.Dir], G.Floor);
			TestTrue(Name + TEXT("not through a gate"), Nav.StepsBetween(A, B, false) != 1 && Nav.StepsBetween(B, A, true) != 1);
			Open[i] = true;
			Nav.SetOpenDoors(Open);
			TestEqual(Name + TEXT("through an open door"), Nav.StepsBetween(A, B, false) == 1, G.IsDoor());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthFoesWalkTest, "AndroidGame2.Labyrinth.FoesFindTheWay", LabyrinthFoesTestsLocal::Flags)
bool FLabyrinthFoesWalkTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	using LabyrinthFoes::EFoe;
	// Real bodies in the real mazes: every kind gets to somebody standing far off, through corridors, up and down stairs and down shafts.
	FRandomStream Rng(5);
	for (const int32 Level : { 1, 2, 5, 6, 8, 9, 11, 12, 13, 16, 18, 19, 35 })
	{
		LabyrinthFoesTestsLocal::FMazeWorld W(Level);
		const FMaze& M = GetMaze(Level);
		const FLabyrinthNav& Nav = W.Lake->GetLabyrinthNav();
		for (int32 k = 0; k < LabyrinthFoes::NumFoes; ++k)
		{
			const EFoe Kind = EFoe(k);
			const bool bFly = Kind == EFoe::Flyer || Kind == EFoe::Fire;
			// Far apart, on another storey if there is one.
			const TArray<FCellCoord> Path = M.FindShortestPath();
			FVector Goal = FVector::ZeroVector;
			TArray<int32> From;
			for (int32 Try = 0; Try < 40 && From.Num() == 0; ++Try)
			{
				const int32 At = Path.Num() * (Try % 10 + 1) / 11;
				const ECellRole R = M.At(Path[At].X, Path[At].Y, Path[At].Floor).Role;
				if (R != ECellRole::Normal && R != ECellRole::DropLanding)
				{
					continue;
				}
				Goal = M.CellFloorPos(Path[At]);
				From = Nav.CellsAround(Goal, 8, 22, bFly);
				if (Try < 30)
				{
					From.RemoveAll([&](int32 C) { return (M.Floors > 1 && M.FromIndex(C).Floor == Path[At].Floor); });
				}
				From.RemoveAll([&](int32 C)
				{
					const float Rad = Kind == EFoe::Giant ? 82.f : Kind == EFoe::Axe ? 80.f : 45.f, Half = Kind == EFoe::Giant ? 200.f : Kind == EFoe::Axe ? 189.f : 90.f;
					return W.World->OverlapBlockingTestByChannel(W.At(Nav.CellFloor(C)) + FVector(0, 0, Half + 8.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Rad, Half));
				});
			}
			if (!TestTrue(FString::Printf(TEXT("level %d: a way for %s"), Level, LabyrinthFoes::Name(Kind)), From.Num() > 0))
			{
				continue;
			}
			AAllyFighter* Victim = W.Victim(Goal);
			const FVector Start = Nav.CellFloor(From[Rng.RandRange(0, From.Num() - 1)]);
			AEnemyCreature* E = W.Foe(Kind, Start);
			const int32 Way = Nav.Steps(Start, Goal, bFly);
			int32 Frames = 0;
			bool bThere = false;
			float Highest = 0.f;
			for (; Frames < 60 * 60 && !bThere; Frames += 3)
			{
				W.Tick(3);
				Highest = FMath::Max(Highest, float(E->GetVelocity().Size()));
				bThere = E->CanSeeTarget() && FVector::Dist(E->GetActorLocation(), Victim->GetActorLocation()) < 700.f;
			}
			const FCellCoord C = M.FromIndex(Nav.CellOf(W.FeetM(E)));
			AddInfo(FString::Printf(TEXT("level %d, %s: %d cells in %.0f s (now in %d %d %d, %d to go, %.1f m/s at most)"), Level, LabyrinthFoes::Name(Kind), Way, Frames / 60.f, C.X, C.Y, C.Floor, E->GetMazeSteps(), Highest / 100.f));
			TestTrue(FString::Printf(TEXT("level %d: %s got there"), Level, LabyrinthFoes::Name(Kind)), bThere);
			TestTrue(TEXT("not a lot slower than its pace"), !bThere || Frames / 60.f < 8.f + Way * 2.2f);
			E->Destroy();
			Victim->Destroy();
			W.Tick(1);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthPatrolTest, "AndroidGame2.Labyrinth.Patrol", LabyrinthFoesTestsLocal::Flags)
bool FLabyrinthPatrolTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthFoesTestsLocal;
	using namespace LabyrinthLayout;
	using LabyrinthFoes::EFoe;
	// Every kind, waiting to see the player: to and fro the whole time, never further than 2 cells from where it was put.
	const int32 Level = 12;
	FMazeWorld W(Level);
	const FMaze& M = GetMaze(Level);
	const FLabyrinthNav& Nav = W.Lake->GetLabyrinthNav();
	const TArray<FCellCoord> Path = M.FindShortestPath();
	for (int32 k = 0; k < LabyrinthFoes::NumFoes; ++k)
	{
		const EFoe Kind = EFoe(k);
		const FVector Home = M.CellFloorPos(Path[Path.Num() * (k + 1) / (LabyrinthFoes::NumFoes + 1)]);
		AEnemyCreature* E = W.Foe(Kind, Home);
		E->WaitToSee();
		const FVector From = E->GetActorLocation();
		float Furthest = 0.f, Walked = 0.f;
		int32 Turns = 0;
		bool bOut = false;
		FVector Last = From;
		for (int32 i = 0; i < 60 * 40; i += 6)
		{
			W.Tick(6);
			const float Off = FVector::Dist2D(From, E->GetActorLocation());
			Furthest = FMath::Max(Furthest, Off);
			Walked += FVector::Dist2D(Last, E->GetActorLocation());
			Last = E->GetActorLocation();
			if (bOut ? Off < 120.f : Off > 350.f)
			{
				bOut = !bOut;
				++Turns;
			}
		}
		const TCHAR* Name = LabyrinthFoes::Name(Kind);
		AddInfo(FString::Printf(TEXT("%s: %.0f m in 40 s, at most %.1f m away, %d times there or back"), Name, Walked / 100.f, Furthest / 100.f, Turns));
		TestTrue(FString::Printf(TEXT("%s still waits"), Name), E->IsWaitingToSee());
		TestTrue(FString::Printf(TEXT("%s stays within 2 cells"), Name), Furthest <= FLabyrinthNav::PatrolCells * CellSizeM * 100.f + 100.f);
		TestTrue(FString::Printf(TEXT("%s keeps pacing to and fro"), Name), Turns >= 3);
		E->Destroy();
		W.Tick(1);
	}
	TestTrue(TEXT("the corridor picked is at most 2 cells long"), Nav.Steps(M.CellFloorPos(Path[8]), Nav.CellFloor(Nav.PatrolCell(M.CellFloorPos(Path[8]), 0.5f)), false) <= FLabyrinthNav::PatrolCells);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLabyrinthPlayTest, "AndroidGame2.Labyrinth.WholePlay", LabyrinthFoesTestsLocal::Flags)
bool FLabyrinthPlayTest::RunTest(const FString& Parameters)
{
	using namespace LabyrinthLayout;
	using LabyrinthFoes::EFoe;
	// The game mode itself: somebody walks the way out back and forth, shooting whoever they see after a while. All 27 appear, always out
	// of sight; they pace about at most 2 cells from there until they see the player and go after them from then on; in the end nobody is left.
	int32 WokeInAll = 0, ChasedInAll = 0; // (of both mazes: in the big one it is luck how many are ever met, 2-7 of 27)
	for (const int32 Level : { 12, 13 })
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LabyrinthPlayWorld"));
		FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
		Ctx.SetCurrentWorld(World);
		World->SetGameInstance(NewObject<UGameInstance>(GEngine));
		World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
		FURL URL;
		URL.AddOption(TEXT("Labyrinth"));
		URL.AddOption(*FString::Printf(TEXT("LabyrinthLevel=%d"), Level));
		World->SetGameMode(URL);
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
		ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
		APlayerController* PC = World->SpawnActor<APlayerController>();
		const FMaze& M = GetMaze(Level);
		const FString Name = FString::Printf(TEXT("level %d: "), Level);
		if (TestTrue(Name + TEXT("game mode"), GM && GM->IsLabyrinth() && PC))
		{
			AFPSCharacter* First = World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform());
			PC->Possess(First);
			GM->StartNewGame(false);
			AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
			if (TestNotNull(Name + TEXT("player"), Player))
			{
				TestTrue(Name + TEXT("pistol, shotgun, rifle, knife"), Player->GetArsenal().Has(EWeapon::Pistol) && Player->GetArsenal().Has(EWeapon::Shotgun) && Player->GetArsenal().Has(EWeapon::Rifle) && Player->GetArsenal().Has(EWeapon::Knife));
				const int32 Bag = Player->GetGrenades();
				TestTrue(Name + TEXT("4-8 grenades and their button"), Bag >= 4 && Bag <= 8 && Player->HasGrenadeButton());
				Player->SetInvincible(1e6f);
				const TArray<FCellCoord> Path = M.FindShortestPath();
				TArray<FVector> Way;
				for (int32 i = 0; i + 4 < Path.Num(); ++i) // (not out of it: that would be saved as a record)
				{
					const FVector A = M.CellFloorPos(Path[i]), B = M.CellFloorPos(Path[i + 1]);
					if (M.At(Path[i].X, Path[i].Y, Path[i].Floor).Role != ECellRole::DropTop)
					{
						for (int32 s = 0; s < 32; ++s) // 4 m/s at 25 frames a second
						{
							const FVector P = FMath::Lerp(A, B, s / 32.f);
							Way.Add(FVector(P.X, P.Y, M.FloorBelow(P.X, P.Y, FMath::Max(A.Z, B.Z) + (Path[i].Floor == Path[i + 1].Floor ? 0.2f : 0.f))));
						}
					}
				}
				struct FWatch
				{
					FVector From = FVector::ZeroVector;
					bool bWoke = false;
				};
				TMap<TWeakObjectPtr<AEnemyBase>, FWatch> Watched;
				int32 Strayed = 0, Paced = 0, Woke = 0, Chased = 0, Asleep = 0, Sought = 0;
				TMap<TWeakObjectPtr<AEnemyBase>, float> SeenFor; // (not by address: a new one can get a dead one's)
				TSet<TWeakObjectPtr<AEnemyBase>> Buried;
				int32 Came = 0, InSight = 0, TooNear = 0, Most = 0, Got = 0, ByGun = 0;
				float Seconds = 0.f;
				constexpr float Dt = 1.f / 25.f;
				for (int32 Frame = 0; Frame < 25 * 60 * 20 && !GM->GetLabyrinthFoes().IsAllBeaten(); ++Frame, Seconds += Dt)
				{
					const int32 Lap = Frame % (2 * Way.Num());
					const FVector Feet = Lake->GetActorLocation() + Way[Lap < Way.Num() ? Lap : 2 * Way.Num() - 1 - Lap] * 100.f;
					Player->SetActorLocation(Feet + FVector(0, 0, Player->GetSimpleCollisionHalfHeight() + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
					++GFrameCounter;
					World->Tick(LEVELTICK_All, Dt);
					int32 Alive = 0;
					for (AEnemyBase* E : TArray<TObjectPtr<AEnemyBase>>(GM->GetEnemies()))
					{
						if (IsValid(E) && E->IsDead() && !Buried.Contains(E))
						{
							Buried.Add(E);
							++ByGun;
						}
						if (!IsValid(E) || E->IsDead())
						{
							continue;
						}
						++Alive;
						if (!SeenFor.Contains(E))
						{
							++Came;
							FHitResult Hit;
							InSight += !World->LineTraceSingleByObjectType(Hit, Player->GetPawnViewLocation(), E->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic));
							TooNear += FVector::Dist(E->GetActorLocation(), Player->GetActorLocation()) < 800.f;
							SeenFor.Add(E, 0.f);
							Watched.Add(E).From = E->GetActorLocation();
							continue;
						}
						FWatch& Watch = Watched.FindOrAdd(E);
						if (E->IsWaitingToSee())
						{
							if (!Watch.bWoke) // (one that has lost the player again stops where it is then)
							{
								++Asleep;
								const float Off = FVector::Dist2D(Watch.From, E->GetActorLocation());
								if (Off > FLabyrinthNav::PatrolCells * CellSizeM * 100.f + 150.f && Strayed++ == 0)
								{
									AddInfo(FString::Printf(TEXT("%s%s went %.1f m from its place, at %s"), *Name, *E->GetName(), Off / 100.f, *E->GetActorLocation().ToCompactString()));
								}
								Paced += Off > 250.f;
							}
						}
						else if (!Watch.bWoke)
						{
							Watch.bWoke = true;
							++Woke;
							// (or because auto fire hit it a moment before its next look round)
							TestTrue(Name + TEXT("it wakes because it sees the player or is hurt"), E->CanSeeTarget() || E->WasHurtByPlayer());
						}
						// Never met for a minute: the player goes and finds it.
						if (!Watch.bWoke && World->GetTimeSeconds() - E->CreationTime > 60.f)
						{
							++Sought;
							E->TakeDamage(1e7f, FDamageEvent(), PC, Player);
							Buried.Add(E);
							continue;
						}
						// Seen for 3 s in all: shot dead.
						float& Seen = SeenFor.FindOrAdd(E);
						Seen += E->CanSeeTarget() ? Dt : 0.f;
						if (Seen > 3.f)
						{
							Chased += FVector::Dist2D(Watch.From, E->GetActorLocation()) > 200.f;
							++Got;
							E->TakeDamage(1e7f, FDamageEvent(), PC, Player);
							Buried.Add(E);
							TestTrue(Name + TEXT("shot dead"), E->IsDead());
						}
					}
					Most = FMath::Max(Most, Alive);
					if (const float Quiet = GM->GetLabyrinthFoes().NextGroupIn(); Alive == 0 && Quiet > 2.f && GM->GetLabyrinthFoes().Queue.Num() == 0)
					{
						GM->SkipLabyrinthTime(Quiet - 1.f); // (nothing happens until then)
					}
				}
				AddInfo(FString::Printf(TEXT("%s%d came, %d shot here and %d by auto fire in %.0f s, %d never met, at most %d at a time; %d saw the player, %d came after them"), *Name, Came, Got, ByGun, Seconds, Sought, Most, Woke, Chased));
				TestTrue(Name + TEXT("they wait"), Asleep > 1000);
				TestEqual(Name + TEXT("nobody leaves his 2 cells before seeing the player"), Strayed, 0);
				TestTrue(FString::Printf(TEXT("%sthey pace about meanwhile (%d of %d frames half a cell or more away)"), *Name, Paced, Asleep), Paced > Asleep / 4);
				WokeInAll += Woke;
				ChasedInAll += Chased;
				TestEqual(Name + TEXT("all of them came"), Came, LabyrinthFoes::TotalFoes());
				TestTrue(Name + TEXT("all beaten"), GM->GetLabyrinthFoes().IsAllBeaten() && GM->GetLabyrinthFoesLeft() == 0);
				TestEqual(Name + TEXT("nobody appeared in sight"), InSight, 0);
				TestEqual(Name + TEXT("nobody appeared too near"), TooNear, 0);
				TestEqual(Name + TEXT("the grenades aren't filled up"), Player->GetGrenades(), Bag);
				TestEqual(Name + TEXT("no money in there"), GM->GetKillPopups().Num(), 0);
			}
		}
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	TestTrue(FString::Printf(TEXT("those who see the player go after them (%d saw, %d came)"), WokeInAll, ChasedInAll), WokeInAll >= 6 && ChasedInAll >= 4);
	return true;
}
#endif
