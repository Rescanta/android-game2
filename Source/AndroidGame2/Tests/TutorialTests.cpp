#include "Misc/AutomationTest.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/TargetEnemy.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeSave.h"
#include "Game/Shop.h"
#include "Game/TutorialRules.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Player/Explosives.h"
#include "Player/FPSCharacter.h"
#include "Player/WeaponPickup.h"
#include "UI/FPSHUD.h"
#include "World/LakeWorld.h"

namespace TutorialTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorialRulesTest, "AndroidGame2.Tutorial.Rules", TutorialTestsLocal::Flags)
bool FTutorialRulesTest::RunTest(const FString& Parameters)
{
	using namespace TutorialRules;
	TSet<EButton> Shown;
	FRun Run;
	for (int32 i = 0; i < NumSteps; ++i)
	{
		const FStep& S = Get(EStep(i));
		TestTrue(FString::Printf(TEXT("step %d in its place"), i), S.Step == EStep(i) && Run.Step == EStep(i));
		FHands Hands;
		Shown.Add(Hint(S.Step, Hands, true).Button);
		Hands = { true, true, true, false, true, true };
		for (const bool bTouch : { true, false })
		{
			const FHint H = Hint(S.Step, Hands, bTouch);
			TestTrue(FString::Printf(TEXT("%s says what to do"), S.Title), H.Text.Len() > 5 && H.Text.Len() < 125);
			Shown.Add(H.Button);
		}
		// Something else doesn't help; the thing itself does, once there is enough of it.
		TestFalse(TEXT("another thing"), Run.Do(S.Goal == EAction::Looked ? EAction::Jumped : EAction::Looked, 1000.f));
		if (S.Amount > 1.f)
		{
			TestFalse(FString::Printf(TEXT("%s: not enough"), S.Title), Run.Do(S.Goal, S.Amount * 0.4f));
		}
		TestTrue(FString::Printf(TEXT("%s: done"), S.Title), Run.Do(S.Goal, S.Amount));
		if (Run.IsStepDone())
		{
			TestFalse(TEXT("only once"), Run.Do(S.Goal, S.Amount));
			Run.Tick(10.f);
		}
	}
	TestTrue(TEXT("over"), Run.IsOver());
	TestEqual(TEXT("every button on the screen is shown"), Shown.Num(), int32(EButton::Grenade) + 1); // (None too: the shop)
	TestTrue(TEXT("FIRE before AUTO FIRE"), !AllowsAutoFire(EStep::Fire) && !AllowsAutoFire(EStep::FarTarget) && AllowsAutoFire(EStep::Moving));
	TestTrue(TEXT("money enough"), ShopEuros >= Shop::BuyPrice(EWeapon::C4) + Shop::UpgradeCost(EWeapon::Sniper, 0));
	TestTrue(TEXT("wrong weapon: SWAP first"), Hint(EStep::FarTarget, FHands(), true).Button == EButton::Swap && Hint(EStep::ThrowC4, FHands(), true).Button == EButton::Swap);

	// Who is asked: nobody who has a saved game or a record.
	ULakeSaveGame* Saves = NewObject<ULakeSaveGame>();
	TestFalse(TEXT("fresh"), Saves->HasAnySaveOrRecord());
	Saves->BestScore = 100;
	TestTrue(TEXT("a record"), Saves->HasAnySaveOrRecord());
	Saves->BestScore = 0;
	Saves->BestCastleWave = 1;
	TestTrue(TEXT("a castle record"), Saves->HasAnySaveOrRecord());
	Saves->BestCastleWave = 0;
	Saves->Entries.AddDefaulted();
	TestTrue(TEXT("a saved game"), Saves->HasAnySaveOrRecord());
	TestTrue(TEXT("START GAME asks for the difficulty"), AFPSHUD::AsksDifficulty(EMenuButton::TutorialPlay, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorialPlayTest, "AndroidGame2.Tutorial.WholePlay", TutorialTestsLocal::Flags)
bool FTutorialPlayTest::RunTest(const FString& Parameters)
{
	using namespace TutorialRules;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("TutorialWorld"));
	FWorldContext& Ctx = GEngine->CreateNewWorldContext(EWorldType::Game);
	Ctx.SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->GetWorldSettings()->DefaultGameMode = ALakeGameMode::StaticClass();
	FURL URL;
	URL.AddOption(TEXT("Test"));
	URL.AddOption(TEXT("Tutorial"));
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	ALakeWorld* Lake = World->SpawnActor<ALakeWorld>();
	ALakeGameMode* GM = World->GetAuthGameMode<ALakeGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AFPSCharacter* Player = nullptr;
	if (TestTrue(TEXT("tutorial"), GM && GM->IsTutorial() && Lake && Lake->IsPlainArena() && PC))
	{
		PC->SetAsLocalPlayerController(); // (nobody sits at it: else it can't walk)
		PC->Possess(World->SpawnActor<AFPSCharacter>(AFPSCharacter::StaticClass(), Lake->GetPlayerSpawnTransform()));
		GM->StartNewGame(true);
		Player = Cast<AFPSCharacter>(PC->GetPawn());
	}
	if (TestNotNull(TEXT("player"), Player))
	{
		constexpr float Dt = 1.f / 30.f;
		const FRun& Run = GM->GetTutorial();
		FArsenal& A = Player->GetArsenalMutable();
		auto Tick = [&] { ++GFrameCounter; World->Tick(LEVELTICK_All, Dt); };
		auto Targets = [&]
		{
			TArray<ATargetEnemy*> Out;
			for (TActorIterator<ATargetEnemy> It(World); It; ++It)
			{
				if (!It->IsDead())
				{
					Out.Add(*It);
				}
			}
			return Out;
		};
		auto LookAt = [&](const FVector& At)
		{
			PC->SetControlRotation((At - Player->GetPawnViewLocation()).Rotation());
			Player->FindComponentByClass<UCameraComponent>()->SetWorldRotation(PC->GetControlRotation()); // (without a picture nobody turns it)
		};
		auto Hold = [&](EWeapon W) { Player->SelectSlot(A.FindSlot(W)); };
		TestTrue(TEXT("no shop first, begins with looking"), !GM->IsPaused() && !GM->IsInStartShop() && Run.Step == EStep::Look);
		Player->GetCharacterMovement()->bRunPhysicsWithNoController = true;
		int32 Frames = 0, Before = -1, Since = 0;
		bool bFar = false;
		float MaxSlide = 0.f;
		while (!Run.IsOver() && GM->GetMatchState() == ELakeMatchState::Playing && Frames < 30 * 240)
		{
			++Frames;
			const bool bNew = Before != int32(Run.Step);
			Before = int32(Run.Step);
			Since = bNew ? 0 : Since + 1;
			Player->SetFiring(false);
			if (Run.IsStepDone())
			{
				Tick();
				continue;
			}
			switch (Run.Step)
			{
			case EStep::Look: Player->Look(FVector2D(5.f, 0.f)); break;
			case EStep::Walk: Player->Move(FVector2D(0.f, 1.f)); break;
			case EStep::Run:
				if (!Player->IsRunning())
				{
					Player->ToggleRun();
				}
				Player->Move(FVector2D(0.f, 1.f));
				break;
			case EStep::Jump: Frames % 40 == 0 ? Player->StartJump() : Player->StopJump(); break;
			case EStep::Turn: Player->TurnAround(); break;
			case EStep::TakeShotgun:
			case EStep::TakeSniper:
				if (FVector Place; TestTrue(TEXT("it lies somewhere"), GM->GetTutorialPlace(Place)))
				{
					if (bNew)
					{
						TestTrue(TEXT("a short walk away"), FVector::Dist2D(Place, Player->GetActorLocation()) > 400.f && FVector::Dist2D(Place, Player->GetActorLocation()) < 1000.f);
					}
					LookAt(FVector(Place.X, Place.Y, Player->GetPawnViewLocation().Z));
					Player->Move(FVector2D(0.f, 1.f));
					Player->TakePickup();
				}
				break;
			case EStep::Fire:
			case EStep::FarTarget:
			case EStep::Moving:
			{
				const TArray<ATargetEnemy*> Up = Targets();
				if (bNew)
				{
					TestEqual(TEXT("targets"), Up.Num(), Run.Step == EStep::FarTarget ? 1 : 3);
					for (const ATargetEnemy* T : Up)
					{
						TestTrue(TEXT("they move only later"), T->IsSliding() == (Run.Step == EStep::Moving));
						bFar |= FVector::Dist2D(T->GetActorLocation(), Player->GetActorLocation()) > 3500.f;
					}
					Hold(Run.Step == EStep::Fire ? EWeapon::Shotgun : EWeapon::Sniper);
				}
				if (Up.Num() > 0)
				{
					LookAt(Up[0]->GetAimPoint());
					Player->SetAiming(Run.Step != EStep::Fire);
					MaxSlide = FMath::Max(MaxSlide, float(FVector::Dist2D(Up[0]->GetAimPoint(), Up[0]->GetActorLocation())));
					Player->SetFiring(Frames % 3 != 0);
				}
				break;
			}
			case EStep::Reload:
				TestTrue(TEXT("R has something to do"), A.State().Ammo < A.State().MagazineSize && !A.State().IsReloading());
				if (!bNew)
				{
					Player->Reload();
				}
				break;
			case EStep::Aim: Player->SetAiming(true); break;
			case EStep::Swap: Player->SwitchWeapon(); break;
			case EStep::Pause:
				GM->SetPaused(true);
				TestTrue(TEXT("paused"), GM->IsPaused());
				GM->SetPaused(false);
				break;
			case EStep::Sell:
			{
				TestTrue(TEXT("the shop is open"), GM->IsInStartShop() && GM->IsPaused() && GM->GetEuros() == ShopEuros);
				// Tap by tap, always the button in the frame.
				EShopTab Tab = EShopTab::Upgrade;
				int32 Slot = 0, Taps = 0;
				while (IsInShop(Run.Step) && GM->IsInStartShop() && ++Taps < 20)
				{
					int32 Index = 0;
					const EStep Was = Run.Step;
					const EMenuButton B = AFPSHUD::TutorialShopButton(Was, Tab, Slot, A, Index);
					TestTrue(TEXT("may be tapped"), AFPSHUD::TutorialAllows(B, Index, Was, Tab, Slot, A));
					TestFalse(TEXT("nothing else is sold"), AFPSHUD::TutorialAllows(EMenuButton::ShopMaxHealth, 0, Was, Tab, Slot, A) || AFPSHUD::TutorialAllows(EMenuButton::ShopBuy, 0, Was, Tab, Slot, A));
					int32 BoughtIn = 0;
					switch (B)
					{
					case EMenuButton::ShopTab: Tab = EShopTab(Index); break;
					case EMenuButton::ShopSlot: Slot = Index; break;
					case EMenuButton::ShopSell: TestTrue(TEXT("sell"), Shop::Sell(A, Slot, GM->GetEurosMutable()) == Shop::EResult::Ok); GM->TutorialDo(EAction::Sold); break;
					case EMenuButton::ShopBuy: TestTrue(TEXT("buy"), Shop::Buy(A, Shop::BuyList()[Index], GM->GetEurosMutable(), BoughtIn) == Shop::EResult::Ok); GM->TutorialDo(EAction::Bought); break;
					case EMenuButton::ShopUpgrade: TestTrue(TEXT("upgrade"), Shop::Upgrade(A, Slot, EUpgrade(Index), GM->GetEurosMutable()) == Shop::EResult::Ok); GM->TutorialDo(EAction::Upgraded); break;
					case EMenuButton::Back: GM->LeaveStartShop(); break;
					default: AddError(TEXT("no button")); break;
					}
				}
				TestTrue(TEXT("out of the shop with C4 and the sniper rifle"), !GM->IsPaused() && A.Has(EWeapon::C4) && A.Has(EWeapon::Sniper) && !A.Has(EWeapon::Shotgun));
				break;
			}
			case EStep::ThrowC4:
				Hold(EWeapon::C4);
				if (const TArray<ATargetEnemy*> Up = Targets(); Up.Num() > 0)
				{
					LookAt(Up[0]->GetAimPoint());
				}
				Player->SetFiring(!bNew);
				break;
			case EStep::Detonate:
				if (bNew)
				{
					TestEqual(TEXT("they still stand"), Targets().Num(), 3);
				}
				if (Since == 60) // (it has landed)
				{
					Player->DetonateC4();
				}
				break;
			case EStep::Dash: Player->TryDash(); break;
			case EStep::Grenade: Player->ThrowGrenade(); break;
			default: break;
			}
			Tick();
			if (Before == int32(EStep::Detonate) && Run.IsStepDone() && Run.DoneLeft < 1.f)
			{
				TestEqual(TEXT("the C4 took them down"), Targets().Num(), 0);
			}
		}
		TestTrue(FString::Printf(TEXT("played to the end (at %s)"), Run.IsOver() ? TEXT("the end") : Get(Run.Step).Title), Run.IsOver() && GM->GetMatchState() == ELakeMatchState::DayEnd);
		AddInfo(FString::Printf(TEXT("%d frames; at %s, mode %d, speed %.0f"), Frames, *Player->GetActorLocation().ToString(), int32(Player->GetCharacterMovement()->MovementMode), Player->GetVelocity().Size()));
		TestTrue(TEXT("the far one was far"), bFar);
		TestTrue(TEXT("the moving ones moved"), MaxSlide > 100.f);
		TestTrue(TEXT("nothing earned, nobody hurt"), GM->GetScore() == 0 && GM->GetKills() == 0 && Player->GetHealth() >= Player->GetMaxHealth());

		// At the edge of the square what is needed is laid inside it.
		GM->GoToTutorialStep(EStep::Fire);
		Player->SetActorLocation(Lake->GetActorLocation() + FVector(5600.f, 5600.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(FRotator(0.f, 45.f, 0.f));
		GM->GoToTutorialStep(EStep::FarTarget);
		if (const TArray<ATargetEnemy*> Up = Targets(); TestEqual(TEXT("one far target"), Up.Num(), 1))
		{
			const FVector At = Up[0]->GetActorLocation() - Lake->GetActorLocation();
			TestTrue(TEXT("inside the square"), FMath::Max(FMath::Abs(At.X), FMath::Abs(At.Y)) < 5800.f);
		}

		// Trees and a ruin stand about: wherever the player is and looks, all targets are in plain sight (shots would reach them).
		int32 Hidden = 0, Outside = 0, Looked = 0;
		FRandomStream Rng(7);
		for (int32 i = 0; i < 60; ++i)
		{
			const FVector At = Lake->GetActorLocation() + FVector(Rng.FRandRange(-5500.f, 5500.f), Rng.FRandRange(-5500.f, 5500.f), 150.f);
			FHitResult Top;
			if (World->OverlapAnyTestByObjectType(At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(60.f))
				|| World->SweepSingleByObjectType(Top, At + FVector(0.f, 0.f, 2000.f), At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(40.f)))
			{
				continue; // in a tree or wall
			}
			Player->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f));
			for (const EStep Step : { EStep::Fire, EStep::FarTarget, EStep::Moving })
			{
				GM->GoToTutorialStep(Step);
				for (const ATargetEnemy* T : Targets())
				{
					++Looked;
					const FVector From = T->GetActorLocation() - Lake->GetActorLocation();
					Outside += FMath::Max(FMath::Abs(From.X), FMath::Abs(From.Y)) > 5700.f ? 1 : 0;
					FHitResult Hit;
					if (World->LineTraceSingleByObjectType(Hit, Player->GetPawnViewLocation(), T->GetAimPoint(), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(NAME_None, false, T)))
					{
						++Hidden;
						AddInfo(FString::Printf(TEXT("step %d from %s: %s hides the one at %s"), int32(Step), *At.ToCompactString(), *GetNameSafe(Hit.GetComponent()), *From.ToCompactString()));
					}
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%d targets: %d hidden, %d outside"), Looked, Hidden, Outside), Looked > 200 && Hidden == 0 && Outside == 0);
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
