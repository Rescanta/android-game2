#include "Player/FPSPlayerController.h"
#include "Enemy/EnemyCreature.h"
#include "Net/InternetPlay.h"
#include "Net/WifiPlay.h"
#include "Store/RateApp.h"
#include "Store/StoreBilling.h"
#include "Game/LabyrinthRules.h"
#include "Game/SurvivalMaps.h"

#include "Audio/CustomMusicPicker.h"
#include "Audio/GameAudio.h"
#include "Game/GameSettings.h"
#include "World/LakeWorld.h"
#include "World/ShopRoom.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeGameState.h"
#include "Game/MultiRules.h"
#include "EngineUtils.h"
#include "Enemy/EnemyBase.h"
#include "Misc/ConfigCacheIni.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Misc/CommandLine.h"
#include "Player/FPSCharacter.h"
#include "UI/FPSHUD.h"
#include "UI/PhoneKeyboard.h"
#include "InputKeyEventArgs.h"
#include "Game/Shop.h"
#include "Player/Explosives.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(Outer, Name);
		A->ValueType = Type;
		return A;
	}

	template <typename TModifier>
	TModifier* AddModifier(UInputMappingContext* Ctx, FEnhancedActionKeyMapping& Mapping)
	{
		TModifier* Mod = NewObject<TModifier>(Ctx);
		Mapping.Modifiers.Add(Mod);
		return Mod;
	}
}

AFPSPlayerController::AFPSPlayerController()
{
	bEnableTouchEvents = true;
	// PlayerTick reads the touches (PollTouches); without a full tick while paused, the pause / end-of-day / codes
	// menus could not be tapped on the phone (a mouse click goes through an input action and still worked).
	bShouldPerformFullTickWhenPaused = true;
	PlayerCameraManagerClass = AFPSCameraManager::StaticClass(); // goes into the shop's room while the shop is open
}

void AFPSPlayerController::BeginPlay()
{
	Super::BeginPlay();
	bTouchUI = PLATFORM_ANDROID || PLATFORM_IOS || FParse::Param(FCommandLine::Get(), TEXT("touchui"));
	if (IsLocalController())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			Sub->AddMappingContext(Mapping, 0);
		}
	}
	SetMenuMode(bMenu);
}

void AFPSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	Mapping = NewObject<UInputMappingContext>(this, TEXT("FPSMapping"));
	MoveAction = MakeAction(this, TEXT("Move"), EInputActionValueType::Axis2D);
	LookMouseAction = MakeAction(this, TEXT("LookMouse"), EInputActionValueType::Axis2D);
	LookStickAction = MakeAction(this, TEXT("LookStick"), EInputActionValueType::Axis2D);
	JumpAction = MakeAction(this, TEXT("Jump"), EInputActionValueType::Boolean);
	FireAction = MakeAction(this, TEXT("Fire"), EInputActionValueType::Boolean);
	ReloadAction = MakeAction(this, TEXT("Reload"), EInputActionValueType::Boolean);
	SwitchAction = MakeAction(this, TEXT("SwitchWeapon"), EInputActionValueType::Boolean);
	AimAction = MakeAction(this, TEXT("Aim"), EInputActionValueType::Boolean);
	TakeAction = MakeAction(this, TEXT("Take"), EInputActionValueType::Boolean);
	RunAction = MakeAction(this, TEXT("Run"), EInputActionValueType::Boolean);
	ClickAction = MakeAction(this, TEXT("Click"), EInputActionValueType::Boolean);
	PauseAction = MakeAction(this, TEXT("Pause"), EInputActionValueType::Boolean);
	DetonateAction = MakeAction(this, TEXT("Detonate"), EInputActionValueType::Boolean);
	GrenadeAction = MakeAction(this, TEXT("Grenade"), EInputActionValueType::Boolean);
	DashAction = MakeAction(this, TEXT("Dash"), EInputActionValueType::Boolean);
	TurnAction = MakeAction(this, TEXT("TurnAround"), EInputActionValueType::Boolean);
	ClickAction->bTriggerWhenPaused = true; // menus work while the game is paused
	PauseAction->bTriggerWhenPaused = true;

	// WASD -> Axis2D (X = right, Y = forward).
	AddModifier<UInputModifierSwizzleAxis>(Mapping, Mapping->MapKey(MoveAction, EKeys::W));
	{
		FEnhancedActionKeyMapping& S = Mapping->MapKey(MoveAction, EKeys::S);
		AddModifier<UInputModifierSwizzleAxis>(Mapping, S);
		AddModifier<UInputModifierNegate>(Mapping, S);
	}
	AddModifier<UInputModifierNegate>(Mapping, Mapping->MapKey(MoveAction, EKeys::A));
	Mapping->MapKey(MoveAction, EKeys::D);
	AddModifier<UInputModifierDeadZone>(Mapping, Mapping->MapKey(MoveAction, EKeys::Gamepad_Left2D));

	Mapping->MapKey(LookMouseAction, EKeys::Mouse2D);
	AddModifier<UInputModifierDeadZone>(Mapping, Mapping->MapKey(LookStickAction, EKeys::Gamepad_Right2D));

	Mapping->MapKey(JumpAction, EKeys::SpaceBar);
	Mapping->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
	Mapping->MapKey(FireAction, EKeys::LeftMouseButton);
	Mapping->MapKey(FireAction, EKeys::Gamepad_RightTrigger);
	Mapping->MapKey(ReloadAction, EKeys::R);
	Mapping->MapKey(ReloadAction, EKeys::Gamepad_FaceButton_Left);
	// Weapons: Q / mouse wheel / gamepad Y cycle; 1-4 pick directly.
	Mapping->MapKey(SwitchAction, EKeys::Q);
	Mapping->MapKey(SwitchAction, EKeys::MouseScrollDown);
	Mapping->MapKey(SwitchAction, EKeys::MouseScrollUp);
	Mapping->MapKey(SwitchAction, EKeys::Gamepad_FaceButton_Top);
	// Aim: hold right mouse / left trigger. Take a weapon off the ground: E / gamepad B.
	Mapping->MapKey(AimAction, EKeys::RightMouseButton);
	Mapping->MapKey(AimAction, EKeys::Gamepad_LeftTrigger);
	Mapping->MapKey(TakeAction, EKeys::E);
	Mapping->MapKey(TakeAction, EKeys::Gamepad_FaceButton_Right);
	// Run on/off: Shift / left stick click.
	Mapping->MapKey(RunAction, EKeys::LeftShift);
	Mapping->MapKey(RunAction, EKeys::Gamepad_LeftThumbstick);
	const FKey SlotKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	SlotActions.Reset();
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		UInputAction* A = MakeAction(this, *FString::Printf(TEXT("Weapon%d"), i + 1), EInputActionValueType::Boolean);
		Mapping->MapKey(A, SlotKeys[i]);
		SlotActions.Add(A);
	}
	Mapping->MapKey(ClickAction, EKeys::LeftMouseButton);
	Mapping->MapKey(ClickAction, EKeys::Gamepad_Special_Right);
	Mapping->MapKey(ClickAction, EKeys::Enter);
	Mapping->MapKey(DetonateAction, EKeys::F);
	Mapping->MapKey(DetonateAction, EKeys::Gamepad_FaceButton_Top);
	Mapping->MapKey(GrenadeAction, EKeys::G);
	Mapping->MapKey(GrenadeAction, EKeys::Gamepad_LeftShoulder);
	Mapping->MapKey(DashAction, EKeys::C);
	Mapping->MapKey(DashAction, EKeys::Gamepad_RightShoulder);
	Mapping->MapKey(TurnAction, EKeys::T);
	Mapping->MapKey(TurnAction, EKeys::Gamepad_RightThumbstick);
	Mapping->MapKey(PauseAction, EKeys::Escape);
	Mapping->MapKey(PauseAction, EKeys::P);
	Mapping->MapKey(PauseAction, EKeys::Gamepad_Special_Left);

	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EIC)
	{
		return;
	}
	EIC->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AFPSPlayerController::OnMove);
	EIC->BindAction(MoveAction, ETriggerEvent::Completed, this, &AFPSPlayerController::OnMove);
	EIC->BindAction(LookMouseAction, ETriggerEvent::Triggered, this, &AFPSPlayerController::OnLookMouse);
	EIC->BindAction(LookStickAction, ETriggerEvent::Triggered, this, &AFPSPlayerController::OnLookStick);
	EIC->BindAction(LookStickAction, ETriggerEvent::Completed, this, &AFPSPlayerController::OnLookStick);
	EIC->BindAction(JumpAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnJumpStarted);
	EIC->BindAction(JumpAction, ETriggerEvent::Completed, this, &AFPSPlayerController::OnJumpCompleted);
	EIC->BindAction(FireAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnFireStarted);
	EIC->BindAction(FireAction, ETriggerEvent::Completed, this, &AFPSPlayerController::OnFireCompleted);
	EIC->BindAction(ReloadAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnReload);
	EIC->BindAction(SwitchAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnSwitchWeapon);
	EIC->BindAction(AimAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnAimStarted);
	EIC->BindAction(AimAction, ETriggerEvent::Completed, this, &AFPSPlayerController::OnAimCompleted);
	EIC->BindAction(TakeAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnTake);
	EIC->BindAction(PauseAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnPause);
	EIC->BindAction(DetonateAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnDetonate);
	EIC->BindAction(GrenadeAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnGrenade);
	EIC->BindAction(RunAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnRun);
	EIC->BindAction(DashAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnDash);
	EIC->BindAction(TurnAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnTurn);
	for (int32 i = 0; i < SlotActions.Num(); ++i)
	{
		EIC->BindAction(SlotActions[i], ETriggerEvent::Started, this, &AFPSPlayerController::OnSelectWeapon, i);
	}
	EIC->BindAction(ClickAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnClick);
}

void AFPSPlayerController::SetMenuMode(bool bInMenu)
{
	bMenu = bInMenu;
	bMouseFire = bTouchFire = false;
	Touch.ReleaseAll();
	SetShowMouseCursor(bMenu && !bTouchUI);
	if (bMenu)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void AFPSPlayerController::OnMove(const FInputActionValue& Value)
{
	KeyMove = Value.Get<FVector2D>();
}

void AFPSPlayerController::OnLookMouse(const FInputActionValue& Value)
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		const FVector2D V = Value.Get<FVector2D>();
		C->Look(FVector2D(V.X, V.Y) * 0.12f * FGameSettings::Get().Sensitivity);
	}
}

void AFPSPlayerController::OnLookStick(const FInputActionValue& Value)
{
	StickLook = Value.Get<FVector2D>();
}

void AFPSPlayerController::OnJumpStarted()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->StartJump();
	}
}

void AFPSPlayerController::OnJumpCompleted()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>())
	{
		C->StopJump();
	}
}

void AFPSPlayerController::OnRun()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->ToggleRun();
	}
}

void AFPSPlayerController::OnDash()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->TryDash();
	}
}

void AFPSPlayerController::OnTurn()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->TurnAround();
	}
}

void AFPSPlayerController::OnFireStarted()
{
	bMouseFire = !bMenu;
}

void AFPSPlayerController::OnFireCompleted()
{
	bMouseFire = false;
}

void AFPSPlayerController::OnReload()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->Reload();
	}
}

void AFPSPlayerController::OnSwitchWeapon()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->SwitchWeapon();
	}
}

void AFPSPlayerController::OnSelectWeapon(int32 Slot)
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->SelectSlot(Slot);
	}
}

void AFPSPlayerController::OnAimStarted()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->SetAiming(true);
	}
}

void AFPSPlayerController::OnAimCompleted()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>())
	{
		C->SetAiming(false);
	}
}

void AFPSPlayerController::OnTake()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->TakePickup();
	}
}

void AFPSPlayerController::OnClick()
{
	if (!bMenu)
	{
		return;
	}
	float X = 0.f, Y = 0.f;
	if (GetMousePosition(X, Y))
	{
		const AFPSHUD* MouseHUD = GetHUD<AFPSHUD>();
		bMouseSlider = MouseHUD && MouseHUD->IsSliderAt(FVector2D(X, Y));
		bMouseSpin = MouseHUD && MouseHUD->IsCharacterSpinAt(FVector2D(X, Y));
		MouseSpinLastX = X;
		HandleMenuTap(FVector2D(X, Y));
	}
	else if (AFPSHUD* HUD = GetHUD<AFPSHUD>())
	{
		HandleMenuTap(HUD->GetPrimaryButtonCenter()); // gamepad / Enter: press the main button
	}
}

void AFPSPlayerController::HandleRate(AFPSHUD& HUD, bool bFromPrompt)
{
	if (RateApp::OpenStorePage())
	{
		RateApp::SetAnswer(RateApp::EAnswer::Done); // (the game never learns whether stars were given: one visit is enough)
		if (bFromPrompt)
		{
			HUD.SetScreen(EMenuScreen::None);
		}
	}
	else
	{
		HUD.SetNotice(TEXT("Could not open Google Play"), false);
	}
}

void AFPSPlayerController::HandleMenuTap(const FVector2D& ScreenPos)
{
	AFPSHUD* HUD = GetHUD<AFPSHUD>();
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (HUD && !GM && GetNetMode() == NM_Client)
	{
		HandleClientMenuTap(ScreenPos);
		return;
	}
	if (!HUD || !GM)
	{
		return;
	}
	FGameSettings& Settings = FGameSettings::Get();
	AFPSCharacter* C = GetPawn<AFPSCharacter>();
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	auto Report = [&](Shop::EResult R, AGameAudio::EShopSound Sound, const FString& Done)
	{
		if (R == Shop::EResult::Ok)
		{
			if (Audio)
			{
				Audio->PlayShop(Sound);
			}
			if (C)
			{
				C->WeaponsChanged();
			}
			HUD->SetNotice(Done, true);
		}
		else
		{
			HUD->SetNotice(Shop::ResultText(R), false);
		}
	};
	int32 Index = 0;
	EMenuButton Tapped = HUD->MenuButtonAt(ScreenPos, &Index);
	if (Tapped == EMenuButton::NewGame && GM->GetMatchState() == ELakeMatchState::Menu && ALakeGameMode::ShouldOfferTutorial())
	{
		HUD->SetScreen(EMenuScreen::TutorialAsk); // nobody has played here yet
		return;
	}
	if (Tapped == EMenuButton::TutorialNo)
	{
		HUD->SetScreen(EMenuScreen::None);
		Tapped = EMenuButton::NewGame;
	}
	if (GM->IsTutorial() && GM->IsInStartShop() && HUD->GetScreen() == EMenuScreen::Shop && C && Tapped != EMenuButton::None
		&& !AFPSHUD::TutorialAllows(Tapped, Index, GM->GetTutorial().Step, HUD->ShopTab, HUD->ShopSlot, C->GetArsenal()))
	{
		HUD->SetNotice(TEXT("Tap the button in the yellow frame"), false);
		return;
	}
	if (Tapped == EMenuButton::DifficultyStart)
	{
		Settings.Save();
		Tapped = HUD->TakeDifficultyStart(Index); // now the button that wanted a new game
	}
	else if (AFPSHUD::AsksDifficulty(Tapped, GM->HasDifficulty()))
	{
		HUD->AskDifficulty(Tapped, Index);
		return;
	}
	switch (Tapped)
	{
	case EMenuButton::NewGame:
		GM->StartNewGame();
		break;
	case EMenuButton::TutorialStart:
		HUD->SetScreen(EMenuScreen::None);
		GM->StartTutorial();
		break;
	case EMenuButton::TutorialPlay:
		GM->LeaveTutorial();
		break;
	case EMenuButton::SurvivalMaps:
		HUD->SetScreen(EMenuScreen::SurvivalMaps); // (its maps may still be locked)
		break;
	case EMenuButton::Extras:
		if (GM->AreExtrasUnlocked())
		{
			HUD->SetScreen(EMenuScreen::Extras);
		}
		else
		{
			GM->ShowExtrasLocked(); // store version: paid content
		}
		break;
	case EMenuButton::ContinueLake:
		if (!GM->ContinueLake())
		{
			HUD->SetNotice(TEXT("Could not load that game"), false);
		}
		break;
	case EMenuButton::Multi:
		HUD->JoinError.Reset();
		HUD->SetScreen(EMenuScreen::Multi);
		break;
	case EMenuButton::MultiCharacter:
		HUD->OpenCharacterCreator();
		break;
	case EMenuButton::MultiMaps:
		HUD->JoinError.Reset();
		HUD->bHostInternet = Index == 1;
		HUD->SetScreen(EMenuScreen::MultiMaps);
		break;
	case EMenuButton::MultiHost:
		if (!MultiRules::IsOpen(MultiRules::FromIndex(Index), GM->IsSurvivalUnlocked())) // (locked cards aren't tappable; guarded here too)
		{
			break;
		}
		if (MultiRules::FromIndex(Index) == MultiRules::EMap::Labyrinth)
		{
			HUD->bLabyrinthForTwo = true; // which one?
			HUD->SetScreen(EMenuScreen::LabyrinthLevels);
			break;
		}
		HUD->SetScreen(EMenuScreen::None);
		GM->StartMultiHost(MultiRules::FromIndex(Index), HUD->bHostInternet, HUD->bHostPublic);
		break;
	case EMenuButton::MultiPublic:
		HUD->bHostPublic = Index == 1;
		break;
	case EMenuButton::MultiJoin: // the list of games open to anyone
		HUD->JoinError.Reset();
		HUD->bHostInternet = Index == 1;
		HUD->SetNotice(FString(), true);
		HUD->SetScreen(EMenuScreen::OpenGames);
		BrowseGames(HUD->bHostInternet);
		break;
	case EMenuButton::JoinOpen:
	{
		const TArray<FOpenGame>& Games = HUD->bHostInternet ? FInternetPlay::Get().GetGames() : FWifiPlay::Get().GetGames();
		if (Games.IsValidIndex(Index))
		{
			const FString Key = Games[Index].Key;
			HUD->bHostInternet ? FInternetPlay::Get().JoinGame(Key) : FWifiPlay::Get().JoinGame(Key);
		}
		break;
	}
	case EMenuButton::JoinByCode:
		FInternetPlay::Get().Stop();
		FWifiPlay::Get().Stop();
		HUD->SetScreen(EMenuScreen::JoinCode);
		HUD->GetTyped().Reset();
		break;
	case EMenuButton::Survival:
	{
		if (!MultiRules::IsOpen(MultiRules::EMap(SurvivalMaps::FromIndex(Index)), GM->IsSurvivalUnlocked())) // (locked cards aren't tappable; guarded here too)
		{
			break;
		}
		HUD->SetScreen(EMenuScreen::None);
		switch (SurvivalMaps::FromIndex(Index))
		{
		case SurvivalMaps::EMap::Ruins:       GM->StartSurvival2(); break;
		case SurvivalMaps::EMap::GrandCastle: GM->StartGrandCastle(); break;
		case SurvivalMaps::EMap::BigCastle:   GM->StartBigCastle(); break;
		case SurvivalMaps::EMap::Nothingness: GM->StartSurvival(true); break;
		default:                              GM->StartSurvival(); break;
		}
		break;
	}
	case EMenuButton::CastleSurvival:
		if (GM->AreExtrasUnlocked())
		{
			HUD->SetScreen(EMenuScreen::None);
			GM->StartCastleSurvival();
		}
		break;
	case EMenuButton::Labyrinth:
		if (GM->AreExtrasUnlocked())
		{
			HUD->bLabyrinthForTwo = false;
			HUD->SetScreen(EMenuScreen::LabyrinthLevels);
		}
		break;
	case EMenuButton::LabyrinthPage:
		HUD->LabyrinthPage = Index;
		break;
	case EMenuButton::LabyrinthLevel:
		if (!LabyrinthRules::IsImplemented(Index))
		{
			HUD->SetNotice(FString::Printf(TEXT("Labyrinth %d is not built yet"), Index), false);
		}
		else if (HUD->bLabyrinthForTwo || GM->IsMulti())
		{
			if (GM->IsLabyrinthLevelOpen(Index))
			{
				HUD->SetScreen(EMenuScreen::None);
				GM->StartMultiHost(MultiRules::EMap::Labyrinth, HUD->bHostInternet, HUD->bHostPublic, LabyrinthRules::MazeOf(Index));
			}
			else
			{
				HUD->SetNotice(TEXT("Still locked on this phone"), false);
			}
		}
		else if (GM->IsLabyrinthLevelOpen(Index))
		{
			HUD->SetScreen(EMenuScreen::None);
			GM->StartLabyrinthLevel(Index);
		}
		else if (GM->StartLockedLabyrinthLevel(Index))
		{
			HUD->SetScreen(EMenuScreen::None);
		}
		else if (HUD->LabyrinthTaps.Tap())
		{
			HUD->SetNotice(FString());
			HUD->SetScreen(EMenuScreen::LabyrinthCode);
		}
		else
		{
			HUD->SetNotice(LabyrinthRules::LockedPlayedToday, false);
		}
		break;
	case EMenuButton::TestMode:
		if (GM->IsTest())
		{
			HUD->TestConfig = GM->GetTestConfig();
		}
		HUD->SetScreen(EMenuScreen::TestSetup);
		break;
	case EMenuButton::TestMinus10:
		HUD->TestConfig.Adjust(Index, -10);
		break;
	case EMenuButton::TestMinus:
		HUD->TestConfig.Adjust(Index, -1);
		break;
	case EMenuButton::TestPlus:
		HUD->TestConfig.Adjust(Index, 1);
		break;
	case EMenuButton::TestPlus10:
		HUD->TestConfig.Adjust(Index, 10);
		break;
	case EMenuButton::TestEditCount:
		HUD->TestEditIndex = Index;
		HUD->SetScreen(EMenuScreen::TestCount);
		break;
	case EMenuButton::TestClear:
		HUD->TestConfig.Clear();
		break;
	case EMenuButton::TestStart:
		HUD->SetScreen(EMenuScreen::None);
		GM->StartTest(HUD->TestConfig);
		break;
	case EMenuButton::Info:
		HUD->SetScreen(EMenuScreen::Info);
		break;
	case EMenuButton::InfoTab:
		HUD->InfoTab = EInfoTab(FMath::Clamp(Index, 0, 2));
		break;
	case EMenuButton::InfoLevel:
		HUD->InfoLevel = Index;
		HUD->InfoWavesPage = 0;
		break;
	case EMenuButton::InfoPrev:
		if (HUD->InfoTab == EInfoTab::Waves)
		{
			HUD->InfoWavesPage = FMath::Max(0, HUD->InfoWavesPage - 1);
		}
		else if (HUD->InfoTab == EInfoTab::Survival)
		{
			HUD->InfoSurvivalStart = FMath::Max(1, HUD->InfoSurvivalStart - 10);
		}
		else
		{
			HUD->InfoDpsStartLevel = FMath::Max(0, HUD->InfoDpsStartLevel - 5);
		}
		break;
	case EMenuButton::InfoNext:
		if (HUD->InfoTab == EInfoTab::Waves)
		{
			++HUD->InfoWavesPage;
		}
		else if (HUD->InfoTab == EInfoTab::Survival)
		{
			HUD->InfoSurvivalStart = FMath::Min(991, HUD->InfoSurvivalStart + 10);
		}
		else
		{
			HUD->InfoDpsStartLevel = FMath::Min(95, HUD->InfoDpsStartLevel + 5);
		}
		break;
	case EMenuButton::Quit:
		ConsoleCommand(TEXT("quit"));
		break;
	case EMenuButton::Settings:
		HUD->SetScreen(EMenuScreen::Settings);
		break;
	case EMenuButton::SpecialItem:
		HUD->bSpecialNone = Index >= SpecialRules::NumItems;
		HUD->SpecialPicked = HUD->bSpecialNone ? NoWeapon : SpecialRules::Item(Index);
		HUD->SpecialWay = 0;
		break;
	case EMenuButton::SpecialWay:
		HUD->SpecialWay = Index;
		break;
	case EMenuButton::PhoneKeyboard:
		PhoneKeyboard::Open(this, HUD->GetScreen() == EMenuScreen::Save ? TEXT("Type a name for this save") : TEXT("Type a code"), HUD->GetTyped());
		break;
	case EMenuButton::SpecialPlan:
		GM->ChooseSpecial(SpecialRules::EPlan(Index), HUD->SpecialPicked, HUD->SpecialWay);
		break;
	case EMenuButton::Back:
		if (HUD->GetScreen() == EMenuScreen::Difficulty)
		{
			HUD->LeaveDifficulty();
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::SpecialChoice)
		{
			HUD->SpecialPicked = NoWeapon;
			HUD->bSpecialNone = false;
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::TestCount)
		{
			HUD->SetScreen(EMenuScreen::TestSetup);
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::LabyrinthCode)
		{
			HUD->SetScreen(EMenuScreen::LabyrinthLevels);
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::JoinCode)
		{
			HUD->SetScreen(EMenuScreen::OpenGames);
			BrowseGames(HUD->bHostInternet); // (also ends a join that is still trying)
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::OpenGames)
		{
			FInternetPlay::Get().Stop();
			FWifiPlay::Get().Stop();
			HUD->SetScreen(EMenuScreen::Multi);
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::MultiMaps || HUD->GetScreen() == EMenuScreen::CharacterCreator)
		{
			HUD->SetScreen(EMenuScreen::Multi);
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::Multi || HUD->GetScreen() == EMenuScreen::SurvivalMaps)
		{
			HUD->SetScreen(EMenuScreen::Extras);
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::LabyrinthLevels && HUD->bLabyrinthForTwo)
		{
			HUD->bLabyrinthForTwo = false;
			HUD->SetScreen(EMenuScreen::MultiMaps);
			break;
		}
		if (HUD->GetScreen() == EMenuScreen::LabyrinthLevels && GM->GetMatchState() == ELakeMatchState::Menu)
		{
			HUD->SetScreen(EMenuScreen::Extras); // (from a game's pause / end menu: back to that)
			break;
		}
		Settings.Save();
		HUD->SetScreen(EMenuScreen::None);
		if (GM->IsInStartShop())
		{
			GM->LeaveStartShop(); // START: on to the level 1 briefing
		}
		break;
	case EMenuButton::BriefingContinue:
		GM->ContinueFromBriefing();
		break;
	case EMenuButton::Rate:
		HandleRate(*HUD, Index == 1);
		break;
	case EMenuButton::RateAnswer:
		RateApp::SetAnswer(RateApp::EAnswer(Index));
		HUD->SetScreen(EMenuScreen::None);
		break;
	case EMenuButton::HireAlly:
	{
		const Shop::EResult R = GM->HireAlly();
		Report(R, AGameAudio::EShopSound::Buy, GM->IsInStartShop() || GM->HasShopBeforeDay() ? TEXT("The soldier joins you for this mission") : TEXT("The soldier joins you for the next mission"));
		break;
	}
	case EMenuButton::ShopHeal:
		Report(GM->BuyHeal(), AGameAudio::EShopSound::Upgrade, TEXT("Healed +40%"));
		break;
	case EMenuButton::ShopMaxHealth:
	{
		const Shop::EResult R = GM->BuyMaxHealth();
		Report(R, AGameAudio::EShopSound::Upgrade, C ? FString::Printf(TEXT("Max health: %.0f"), C->GetBaseMaxHealth()) : FString());
		break;
	}
	case EMenuButton::ShopCastleMap:
		Report(GM->BuyCastleMap(), AGameAudio::EShopSound::Buy, TEXT("Castle map bought"));
		break;
	case EMenuButton::ShopMagazine:
		if (C)
		{
			const EWeapon W = C->GetArsenal().GetWeaponInSlot(HUD->ShopSlot);
			const Shop::EResult R = Shop::BuyMagazine(C->GetArsenalMutable(), HUD->ShopSlot, GM->GetEurosMutable());
			Report(R, AGameAudio::EShopSound::Buy, FString::Printf(TEXT("%s: one more magazine"), FWeaponSpec::Get(W).Name));
		}
		break;
	case EMenuButton::Continue:
		GM->SetPaused(false);
		break;
	case EMenuButton::Save:
		HUD->SetScreen(EMenuScreen::Save);
		break;
	case EMenuButton::Load:
		HUD->LoadTab = int32(GM->GetSaveKind());
		HUD->SetScreen(EMenuScreen::Load);
		break;
	case EMenuButton::Codes:
		HUD->SetScreen(EMenuScreen::Codes);
		break;
	case EMenuButton::Shop:
		HUD->SetScreen(EMenuScreen::Shop);
		break;
	case EMenuButton::NextDay:
		GM->NextDay();
		break;
	case EMenuButton::BuyFullGame:
		HUD->SetNotice(StoreBilling::Buy() ? TEXT("Opening Google Play...") : TEXT("Google Play is not available now. Try again later."), true);
		break;
	case EMenuButton::Privacy:
		HUD->SetScreen(EMenuScreen::Privacy);
		break;
	case EMenuButton::ReplayDay1:
		GM->ReplayFromDay1();
		break;
	case EMenuButton::Exit:
		GM->ExitToMainMenu();
		break;
	case EMenuButton::LoadTab:
		HUD->LoadTab = FMath::Clamp(Index, 0, int32(ESaveKind::Count) - 1);
		break;
	case EMenuButton::LoadEntry:
		HUD->SetScreen(EMenuScreen::None);
		if (!GM->LoadGame(Index))
		{
			HUD->SetNotice(TEXT("Could not load that game"), false);
		}
		break;
	case EMenuButton::ShopTab:
		HUD->ShopTab = EShopTab(FMath::Clamp(Index, 0, 2));
		break;
	case EMenuButton::ShopSlot:
		HUD->ShopSlot = Index;
		break;
	case EMenuButton::ShopUpgrade:
		if (C)
		{
			const EWeapon W = C->GetArsenal().GetWeaponInSlot(HUD->ShopSlot);
			const EUpgrade U = EUpgrade(FMath::Clamp(Index, 0, int32(EUpgrade::Count) - 1));
			const Shop::EResult R = Shop::Upgrade(C->GetArsenalMutable(), HUD->ShopSlot, U, GM->GetEurosMutable(), GM->IsDamageCapped());
			Report(R, AGameAudio::EShopSound::Upgrade, FString::Printf(TEXT("%s: %s upgraded"), FWeaponSpec::Get(W).Name, Shop::UpgradeName(W, U)));
			if (R == Shop::EResult::Ok)
			{
				GM->TutorialDo(TutorialRules::EAction::Upgraded);
			}
		}
		break;
	case EMenuButton::ShopSell:
		if (C)
		{
			const EWeapon W = C->GetArsenal().GetWeaponInSlot(HUD->ShopSlot);
			const int32 Before = GM->GetEuros();
			const Shop::EResult R = Shop::Sell(C->GetArsenalMutable(), HUD->ShopSlot, GM->GetEurosMutable());
			Report(R, AGameAudio::EShopSound::Sell, FString::Printf(TEXT("Sold %s for %d \u20AC"), FWeaponSpec::Get(W).Name, GM->GetEuros() - Before));
			if (R == Shop::EResult::Ok)
			{
				GM->TutorialDo(TutorialRules::EAction::Sold);
			}
		}
		break;
	case EMenuButton::ShopBuy:
		if (C && Shop::BuyList().IsValidIndex(Index))
		{
			const EWeapon W = Shop::BuyList()[Index];
			int32 Slot = INDEX_NONE;
			const bool bRefill = C->GetArsenal().FindSlot(W) != INDEX_NONE;
			const Shop::EResult R = Shop::Buy(C->GetArsenalMutable(), W, GM->GetEurosMutable(), Slot);
			Report(R, AGameAudio::EShopSound::Buy, bRefill ? FString::Printf(TEXT("%s refilled"), FWeaponSpec::Get(W).Name)
				: FString::Printf(TEXT("Bought %s (slot %d)"), FWeaponSpec::Get(W).Name, Slot + 1));
			if (R == Shop::EResult::Ok)
			{
				GM->TutorialDo(TutorialRules::EAction::Bought);
			}
		}
		break;
	case EMenuButton::Key:
		HUD->TypeChar(TCHAR(Index));
		break;
	case EMenuButton::KeyBackspace:
		HUD->Backspace();
		break;
	case EMenuButton::KeyShift:
		HUD->ToggleShift();
		break;
	case EMenuButton::KeyOk:
		SubmitTyped();
		break;
	case EMenuButton::SoundToggle:
		Settings.bSounds = !Settings.bSounds;
		Settings.Save();
		break;
	case EMenuButton::DifficultyDefault:
		Index == 1 ? Settings.ResetMoney() : Settings.ResetDifficulty();
		Settings.Save();
		break;
	case EMenuButton::RelayToggle:
		Settings.bRelay = !Settings.bRelay;
		Settings.Save();
		break;
	case EMenuButton::AutoFireToggle:
		Settings.bAutoFire = !Settings.bAutoFire;
		Settings.Save();
		break;
	case EMenuButton::GrassQuality:
		Settings.Grass = EGrassQuality(Index);
		Settings.Clamp();
		Settings.Save();
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->ApplyGrassQuality();
		}
		break;
	case EMenuButton::Resolution:
		Settings.Resolution = EResolution(Index);
		Settings.Clamp();
		Settings.Save();
		break;
	case EMenuButton::AdaptiveToggle:
		Settings.bAdaptive = !Settings.bAdaptive;
		Settings.Save();
		break;
	case EMenuButton::EnemyQuality:
		Settings.Enemies = EGraphicsQuality(Index);
		Settings.Clamp();
		Settings.Save();
		break;
	case EMenuButton::TreeQuality:
		Settings.Trees = EGraphicsQuality(Index);
		Settings.Clamp();
		Settings.Save();
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->ApplyTreeQuality();
		}
		break;
	case EMenuButton::SettingsTab:
		HUD->SettingsTab = ESettingsTab(FMath::Clamp(Index, 0, int32(ESettingsTab::Multiplayer)));
		break;
	case EMenuButton::ShadowQuality:
		Settings.Shadows = EShadowQuality(Index);
		Settings.Clamp();
		Settings.Save();
		Settings.ApplyGraphicsCVars();
		break;
	case EMenuButton::PostQuality:
		Settings.Post = EPostQuality(Index);
		Settings.Clamp();
		Settings.Save();
		Settings.ApplyGraphicsCVars();
		break;
	case EMenuButton::MusicToggle:
		Settings.bMusic = !Settings.bMusic;
		Settings.Save();
		if (Audio)
		{
			Audio->ApplyMusicVolume();
		}
		break;
	case EMenuButton::AddCustomMusic:
		if (CustomMusicPicker::LaunchPicker())
		{
			HUD->SetNotice(TEXT("Choose an audio file..."), true);
		}
		break;
	case EMenuButton::RemoveCustomMusic:
		if (Audio)
		{
			Audio->RemoveCustomMusic();
		}
		else
		{
			const FString OldPath = Settings.CustomMusicPath;
			Settings.ClearCustomMusic();
			Settings.Save();
			CustomMusicPicker::DeleteCustomMusicFile(OldPath);
		}
		HUD->SetNotice(TEXT("Custom music removed"), true);
		break;
	default:
		if (HUD->GetScreen() == EMenuScreen::CharacterCreator && HUD->HandleCharacterButton(Tapped, Index))
		{
			break;
		}
		HUD->DragSlider(ScreenPos);
		break;
	}
}

void AFPSPlayerController::BrowseGames(bool bInternet)
{
	FInternetPlay::Get().Stop();
	FWifiPlay::Get().Stop();
	if (bInternet)
	{
		FInternetPlay::Get().Browse();
	}
	else
	{
		FWifiPlay::Get().Browse();
	}
}

void AFPSPlayerController::TickInternet()
{
	FInternetPlay& Internet = FInternetPlay::Get();
#if !UE_BUILD_SHIPPING
	// Test hook: -internetjoin=CODE joins by itself (two games on one PC: -internetnewid too, the host -internetcode=CODE).
	static bool bTried = false;
	FString TestCode;
	if (!bTried && GetNetMode() == NM_Standalone && FParse::Value(FCommandLine::Get(), TEXT("internetjoin="), TestCode))
	{
		bTried = true;
		Internet.Join(TestCode);
	}
	// -wifijoin=CODE the same on the Wi-Fi (host: -wificode=CODE); -netbrowse=internet / wifi: into the first game open to anyone.
	FString Browse;
	if (!bTried && GetNetMode() == NM_Standalone && FParse::Value(FCommandLine::Get(), TEXT("wifijoin="), TestCode))
	{
		bTried = true;
		FWifiPlay::Get().Join(TestCode);
	}
	else if (!bTried && GetNetMode() == NM_Standalone && FParse::Value(FCommandLine::Get(), TEXT("joinaddress="), TestCode)) // (straight to the door, without a code)
	{
		bTried = true;
		ALakeGameMode::JoinMulti(this, TestCode);
		return;
	}
	else if (GetNetMode() == NM_Standalone && FParse::Value(FCommandLine::Get(), TEXT("netbrowse="), Browse))
	{
		const bool bOver = Browse == TEXT("internet");
		if (!bTried)
		{
			bTried = true;
			BrowseGames(bOver);
		}
		const TArray<FOpenGame>& Games = bOver ? Internet.GetGames() : FWifiPlay::Get().GetGames();
		if (Games.Num() > 0 && (bOver ? Internet.GetState() == FInternetPlay::EState::Browsing : FWifiPlay::Get().GetState() == FWifiPlay::EState::Browsing))
		{
			const FOpenGame G = Games[0];
			UE_LOG(LogTemp, Display, TEXT("Open games: %d, the first: %s, %s, %s"), Games.Num(), *G.ToText(), *G.About(), G.IsSameVersion() ? TEXT("same version") : TEXT("OTHER VERSION"));
			bOver ? Internet.JoinGame(G.Key) : FWifiPlay::Get().JoinGame(G.Key);
		}
	}
#endif
	// Thrown out or turned away: back on the MULTIPLAYER screen, which says why.
	if (AFPSHUD* HUD = GetNetMode() == NM_Standalone && !ALakeGameMode::JoinError.IsEmpty() ? GetHUD<AFPSHUD>() : nullptr)
	{
		const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		if (GM && GM->GetMatchState() == ELakeMatchState::Menu && HUD->GetScreen() != EMenuScreen::Multi)
		{
			HUD->SetScreen(EMenuScreen::Multi);
			HUD->JoinError = ALakeGameMode::JoinError;
			ALakeGameMode::JoinError.Reset();
		}
	}
	FString Address, Code;
	if (GetNetMode() == NM_Standalone && FWifiPlay::Get().TakeJoinAddress(Address, Code))
	{
		ALakeGameMode::JoinMulti(this, Address, Code);
		return;
	}
	if (GetNetMode() == NM_Standalone && Internet.TakeJoinAddress(Address))
	{
		ALakeGameMode::JoinMulti(this, Address);
	}
	else if (GetNetMode() == NM_Client && Internet.TakeLost())
	{
		ConsoleCommand(TEXT("disconnect")); // back to the main menu now, not after Unreal's own minute of waiting
	}
}

void AFPSPlayerController::SubmitTypedSoon(const FString& Text)
{
	PhoneText = Text;
}

void AFPSPlayerController::SubmitTyped()
{
	AFPSHUD* HUD = GetHUD<AFPSHUD>();
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (HUD && HUD->GetScreen() == EMenuScreen::JoinCode)
	{
		if (HUD->bHostInternet)
		{
			FInternetPlay::Get().Join(HUD->GetTyped()); // (TickInternet opens the map once the phones are connected)
		}
		else
		{
			FWifiPlay::Get().Join(HUD->GetTyped());
		}
		return;
	}
	if (!HUD || !GM)
	{
		return;
	}
	const FString Typed = HUD->GetTyped().TrimStartAndEnd();
	if (HUD->GetScreen() == EMenuScreen::Save)
	{
		const bool bOk = GM->SaveGame(Typed);
		HUD->SetScreen(EMenuScreen::None);
		HUD->SetNotice(bOk ? FString::Printf(TEXT("Saved \"%s\""), Typed.IsEmpty() ? TEXT("game") : *Typed) : FString(TEXT("Could not save")), bOk);
	}
	else if (HUD->GetScreen() == EMenuScreen::TestCount)
	{
		if (!Typed.IsEmpty())
		{
			HUD->TestConfig.Set(HUD->TestEditIndex, FCString::Atoi(*Typed));
		}
		HUD->SetScreen(EMenuScreen::TestSetup);
	}
	else if (HUD->GetScreen() == EMenuScreen::LabyrinthCode)
	{
		if (Typed.IsEmpty())
		{
			return;
		}
		const bool bOk = GM->ApplyLabyrinthCode(Typed);
		HUD->GetTyped().Reset();
		HUD->SetNotice(bOk ? TEXT("All labyrinths are unlocked") : TEXT("Unknown code"), bOk);
		if (bOk)
		{
			HUD->SetScreen(EMenuScreen::LabyrinthLevels);
		}
	}
	else if (HUD->GetScreen() == EMenuScreen::Codes)
	{
		if (Typed.IsEmpty())
		{
			return;
		}
		const FString Result = GM->ApplyCode(Typed);
		HUD->SetNotice(Result, Result != TEXT("Unknown code"));
		HUD->GetTyped().Reset();
		if (!GM->IsMenuVisible())
		{
			HUD->SetScreen(EMenuScreen::None); // skipDay: the new day is already running
		}
	}
}

bool AFPSPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	AFPSHUD* HUD = GetHUD<AFPSHUD>();
	if (!bMenu || !HUD || !HUD->IsTyping() || Params.Key.IsMouseButton() || Params.Key.IsGamepadKey() || Params.Key.IsTouch())
	{
		return Super::InputKey(Params);
	}
	// Typing: every keyboard key goes to the text (and nothing else: P must not pause, Enter must not click).
	if (Params.Event == IE_Pressed || Params.Event == IE_Repeat)
	{
		const FKey& K = Params.Key;
		const FString Name = K.GetFName().ToString();
		if (K == EKeys::BackSpace)
		{
			HUD->Backspace();
		}
		else if (K == EKeys::Enter)
		{
			SubmitTyped();
		}
		else if (K == EKeys::Escape)
		{
			HUD->SetScreen(HUD->GetScreen() == EMenuScreen::TestCount ? EMenuScreen::TestSetup
				: HUD->GetScreen() == EMenuScreen::LabyrinthCode ? EMenuScreen::LabyrinthLevels : EMenuScreen::None);
		}
		else if (K == EKeys::SpaceBar)
		{
			HUD->TypeRaw(TEXT(' '));
		}
		else if (K == EKeys::Period || K == EKeys::Decimal)
		{
			HUD->TypeRaw(TEXT('.'));
		}
		else if (Name.Len() == 1 && FChar::IsAlpha(Name[0]))
		{
			const bool bShiftHeld = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
			HUD->TypeRaw(bShiftHeld ? FChar::ToUpper(Name[0]) : FChar::ToLower(Name[0]));
		}
		else
		{
			static const TCHAR* Digits[] = { TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine") };
			for (int32 d = 0; d < 10; ++d)
			{
				if (Name == Digits[d] || Name == FString(TEXT("NumPad")) + Digits[d])
				{
					HUD->TypeRaw(TCHAR('0' + d));
					break;
				}
			}
		}
	}
	return true;
}

bool AFPSPlayerController::InputTouch(const FTouchId TouchId, const ETouchType::Type Type, const FVector2D& TouchLocation, const float Force,
	const uint64 Timestamp)
{
	const int32 Index = int32(TouchId.GetIndex());
	if (Type == ETouchType::Began && Index >= 0 && Index < UE_ARRAY_COUNT(TouchBegins))
	{
		++TouchBegins[Index];
		TouchBeganAt[Index] = TouchLocation;
	}
	return Super::InputTouch(TouchId, Type, TouchLocation, Force, Timestamp);
}

void AFPSPlayerController::PollTouches()
{
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		const AFPSHUD* HUD = GetHUD<AFPSHUD>();
		Touch.SetViewport(Size, HUD ? HUD->GetSafeLeft() : 0.f, HUD ? HUD->GetSafeRight() : 0.f);
	}
	for (int32 i = 0; i < 10; ++i)
	{
		float X = 0.f, Y = 0.f;
		bool bDown = false;
		GetInputTouchState(ETouchIndex::Type(i), X, Y, bDown);
		// Lifted and pressed again (another finger) since the last poll: end the old touch, start a new one.
		const bool bNewPress = TouchBegins[i] != TouchBeginsSeen[i];
		TouchBeginsSeen[i] = TouchBegins[i];
		// A quick tap, already over again: still a press (it used to be lost). Taken as down now, lifted at the end.
		const bool bTapOver = bNewPress && !bDown;
		const FVector2D Pos = bTapOver ? TouchBeganAt[i] : FVector2D(X, Y);
		bDown |= bTapOver;
		if (bDown && bTouchDown[i] && bNewPress)
		{
			Touch.TouchEnd(i);
			bTouchDown[i] = false;
			bPauseTouch[i] = false;
		}
		if (bDown && !bTouchDown[i])
		{
			AFPSHUD* HUD = GetHUD<AFPSHUD>();
			bSliderTouch[i] = bMenu && HUD && HUD->IsSliderAt(Pos);
			bSpinTouch[i] = bMenu && HUD && HUD->IsCharacterSpinAt(Pos);
			SpinLastX[i] = Pos.X;
			if (bMenu)
			{
				HandleMenuTap(Pos);
			}
			else if (HUD && HUD->IsPauseButtonAt(Pos))
			{
				bPauseTouch[i] = true; // this finger pressed ||: not a stick / look touch
				OnPause();
			}
			else
			{
				Touch.TouchBegin(i, Pos);
			}
		}
		else if (bDown)
		{
			if (bMenu)
			{
				// Only a finger that was put down on one: the tap that opened this screen is still down where a slider is now.
				if (AFPSHUD* HUD = GetHUD<AFPSHUD>(); HUD && bSliderTouch[i])
				{
					HUD->DragSlider(Pos); // dragging a settings slider
				}
				else if (HUD && bSpinTouch[i])
				{
					HUD->DragCharacterSpin(Pos.X - SpinLastX[i]);
					SpinLastX[i] = Pos.X;
				}
			}
			else if (!bPauseTouch[i])
			{
				Touch.TouchMove(i, Pos);
			}
		}
		else if (bTouchDown[i])
		{
			Touch.TouchEnd(i);
		}
		if (bTapOver)
		{
			Touch.TouchEnd(i); // (its button press stays pending)
			bDown = false;
		}
		bTouchDown[i] = bDown;
		if (!bDown)
		{
			bPauseTouch[i] = false;
			bSpinTouch[i] = false;
		}
	}
}

void AFPSPlayerController::OnPause()
{
	if (GetNetMode() == NM_Client)
	{
		if (AFPSHUD* HUD = GetHUD<AFPSHUD>(); HUD && !HUD->IsTyping())
		{
			HUD->SetScreen(EMenuScreen::None);
			HUD->bClientMenu = !HUD->bClientMenu;
			FGameSettings::Get().Save();
		}
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		AFPSHUD* HUD = GetHUD<AFPSHUD>();
		if (HUD && HUD->IsTyping())
		{
			return; // P is a letter while typing
		}
		if (HUD && HUD->GetScreen() == EMenuScreen::Difficulty)
		{
			HUD->LeaveDifficulty(); // like BACK
			return;
		}
		if (GM->IsChoosingSpecial())
		{
			if (HUD)
			{
				HUD->SpecialPicked = NoWeapon; // back to the list; the choice itself can't be skipped
				HUD->bSpecialNone = false;
			}
			return;
		}
		if (GM->IsTutorial() && GM->IsInStartShop() && GM->GetTutorial().Step != TutorialRules::EStep::LeaveShop)
		{
			return; // the shop first (SKIP TUTORIAL is there)
		}
		if (GM->IsInStartShop())
		{
			if (HUD)
			{
				HUD->SetScreen(EMenuScreen::None);
			}
			GM->LeaveStartShop(); // like START
			return;
		}
		if (GM->IsPaused())
		{
			if (HUD)
			{
				HUD->SetScreen(EMenuScreen::None);
			}
			FGameSettings::Get().Save();
		}
		GM->SetPaused(!GM->IsPaused());
	}
}

void AFPSPlayerController::OnGrenade()
{
	if (AFPSCharacter* C = GetPawn<AFPSCharacter>(); C && !bMenu)
	{
		C->ThrowGrenade();
	}
}

void AFPSPlayerController::OnDetonate()
{
	AFPSCharacter* C = GetPawn<AFPSCharacter>();
	if (!C || bMenu)
	{
		return;
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); GM && GM->IsPlanting())
	{
		GM->FinishPlanting(); // the same button is DONE then
		return;
	}
	C->DetonateC4();
}

void AFPSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	FGameSettings::Get().ApplyResolution(float(FApp::GetDeltaTime()));
	if (PhoneText.IsSet())
	{
		const FString Text = PhoneText.GetValue();
		PhoneText.Reset();
		if (AFPSHUD* HUD = GetHUD<AFPSHUD>(); HUD && HUD->IsTyping())
		{
			HUD->GetTyped().Reset();
			for (const TCHAR Ch : Text)
			{
				HUD->TypeRaw(Ch); // (keeps to the longest text allowed)
			}
			SubmitTyped();
		}
	}
	if (GetNetMode() == NM_Client)
	{
		TickNetClient();
	}
	TickInternet();
	static const bool bBot = FParse::Param(FCommandLine::Get(), TEXT("mpbot"));
	const ALakeGameMode* BotMode = bBot ? GetWorld()->GetAuthGameMode<ALakeGameMode>() : nullptr;
	if (bBot && (!bMenu || (BotMode && BotMode->GetMatchState() == ELakeMatchState::Dead)))
	{
		TickBot();
	}
	PollTouches();
	// Mouse: drag the settings sliders or spin the 3D character with the left button held.
	float MX = 0.f, MY = 0.f;
	const bool bMouseDown = IsInputKeyDown(EKeys::LeftMouseButton);
	bMouseSlider &= bMouseDown;
	bMouseSpin &= bMouseDown;
	if (bMenu && (bMouseSlider || bMouseSpin) && GetMousePosition(MX, MY))
	{
		if (AFPSHUD* HUD = GetHUD<AFPSHUD>())
		{
			if (bMouseSlider)
			{
				HUD->DragSlider(FVector2D(MX, MY));
			}
			if (bMouseSpin)
			{
				HUD->DragCharacterSpin(MX - MouseSpinLastX);
				MouseSpinLastX = MX;
			}
		}
	}

	AFPSCharacter* C = GetPawn<AFPSCharacter>();
	if (!C || bMenu)
	{
		return;
	}
	const FVector2D Move = (KeyMove + Touch.GetMove()).GetClampedToMaxSize(1.f);
	C->Move(Move);
	C->Look((Touch.ConsumeLook() + StickLook * 160.f * DeltaTime) * FGameSettings::Get().Sensitivity);
	// Touch jump: every press counts, however short (held = swim up in the lake).
	const bool bJumpHeld = Touch.IsJumpHeld();
	if (Touch.ConsumeJump())
	{
		C->StartJump();
	}
	else if (!bJumpHeld && bTouchJump)
	{
		C->StopJump();
	}
	bTouchJump = bJumpHeld;
	if (Touch.ConsumeReload())
	{
		C->Reload();
	}
	if (Touch.ConsumeSwitch())
	{
		C->SwitchWeapon();
	}
	if (Touch.ConsumeAim())
	{
		C->ToggleAim();
	}
	if (Touch.ConsumeRun())
	{
		C->ToggleRun();
	}
	if (Touch.ConsumeTurn())
	{
		C->TurnAround();
	}
	Touch.SetDashAvailable(C->GetArsenal().bDash);
	if (Touch.ConsumeDash())
	{
		C->TryDash();
	}
	Touch.SetGrenadeAvailable(C->GetGrenades() > 0 && !C->IsDead());
	if (Touch.ConsumeGrenade())
	{
		C->ThrowGrenade();
	}
	const ALakeGameMode* TutorialMode = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bGrenadeLesson = TutorialMode && TutorialMode->IsTutorial() && TutorialMode->GetTutorial().Step == TutorialRules::EStep::Grenade; // (the same place on the screen)
	Touch.SetDetonateAvailable((C->IsPlanting() || AExplosive::CountC4(GetWorld()) > 0) && !bGrenadeLesson);
	if (Touch.ConsumeDetonate())
	{
		OnDetonate();
	}
	Touch.SetTakeAvailable(C->GetPickupInReach() != nullptr);
	if (Touch.ConsumeTake())
	{
		C->TakePickup();
	}
	bTouchFire = Touch.IsFireHeld();
	C->SetFiring(bMouseFire || bTouchFire);
}

// ------------------------------------------------------------------ survival multiplayer: the joined phone

void AFPSPlayerController::TickNetClient()
{
	AFPSHUD* HUD = GetHUD<AFPSHUD>();
	const ALakeGameState* GS = ALakeGameState::Get(GetWorld());
	const bool bOver = GS && (GS->bGameOver || GS->bVictory);
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const MultiRules::EMap Map = Lake ? Lake->GetMultiMap() : MultiRules::EMap::Nothingness;
	if (Lake && PlayerCameraManager)
	{
		Lake->UpdateArenaFog(PlayerCameraManager->GetCameraLocation()); // FOG: as thick as where this player stands
	}
	if (Lake && GS && Lake->IsLabyrinth())
	{
		Lake->ShowLabyrinth(GS->LabyrinthKeys, GS->LabyrinthOpen, GetWorld()->GetDeltaSeconds());
	}
	if (Lake && GS && Lake->IsCastle())
	{
		if (Lake->IsCastleGateBroken() != GS->bCastleGateBroken)
		{
			Lake->SetCastleGateBroken(GS->bCastleGateBroken);
		}
		// Every phone has its own weapons on the courtyard's floor: full again with every wave, as on the host.
		if (const int32 Wave = GS->Level * 1000 + GS->CastleWave; GS->Level > 0 && Wave != LaidForWave && Lake->HasActorBegunPlay())
		{
			LaidForWave = Wave;
			ALakeGameMode::LayCastlePickups(GetWorld());
		}
	}
	// The menu (pause / game over) or the game: no game mode here to switch it.
	const bool bWantMenu = !GetPawn() || bOver || (HUD && (HUD->bClientMenu || HUD->GetScreen() != EMenuScreen::None));
	if (bWantMenu != bMenu)
	{
		SetMenuMode(bWantMenu);
	}
	// (log, read headless / with tools/phone-logs.sh)
	if (GS && GS->Level != LoggedLevel)
	{
		LoggedLevel = GS->Level;
		const AFPSCharacter* C = GetPawn<AFPSCharacter>();
		UE_LOG(LogTemp, Log, TEXT("Multiplayer client: wave %d, kills %d, health %.0f, %s %d / %d, %d creatures here"), GS->Level, GS->Kills,
			C ? C->GetHealth() : -1.f, C ? FWeaponSpec::Get(C->GetArsenal().GetCurrent()).Name : TEXT("-"), C ? C->GetRifle().Ammo : 0,
			C ? C->GetRifle().Reserve : 0, [this] { int32 N = 0; for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It) { N += It->IsDead() ? 0 : 1; } return N; }());
	}
	// Game over: the kills of both, as this phone's multiplayer record too.
	if (bOver && !bMultiBestRecorded && GS)
	{
		bMultiBestRecorded = true;
		if (Map == MultiRules::EMap::Labyrinth)
		{
			if (GS->bVictory && GS->EscapeSeconds > 0.f)
			{
				ALakeGameMode::RecordJoinedEscape(GS->Level, GS->EscapeSeconds);
			}
		}
		else if (Map == MultiRules::EMap::CastleDefence)
		{
			const int32 Day = GS->Level + (GS->bVictory ? 1 : 0);
			if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate(); Saves && Day > Saves->BestMultiCastleDay)
			{
				Saves->BestMultiCastleDay = Day;
				Saves->Write();
			}
		}
		else if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate(); Saves && Saves->OfferMultiKills(Map, GS->Kills))
		{
			Saves->Write();
		}
	}
}

void AFPSPlayerController::TickBot()
{
	// Test hook (-mpbot, headless multiplayer check): turn to the nearest creature and keep firing the pistol. Run
	// offscreen, it also takes a few screenshots (Saved/Screenshots/mp_*.png) of what this phone shows.
	BotTime += GetWorld()->GetDeltaSeconds();
	if (int32(BotTime / 5.f) > int32((BotTime - GetWorld()->GetDeltaSeconds()) / 5.f))
	{
		// (where this phone sees everybody, every 5 s: both logs must tell the same)
		FString Line;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			const AEnemyBase* E = Cast<AEnemyBase>(*It);
			const AFPSCharacter* P = Cast<AFPSCharacter>(*It);
			if (E || P)
			{
				Line += FString::Printf(TEXT(" | %s %s %.0f"), P ? (P->IsLocallyControlled() ? TEXT("ME") : TEXT("PARTNER")) : E->IsDead() ? TEXT("dead") : TEXT("enemy"), *It->GetActorLocation().ToCompactString(), P ? P->GetHealth() : E->GetHealth()) + (It->ActorHasTag(AEnemyCreature::GrabbedTag()) ? TEXT(" CARRIED") : TEXT(""));
			}
			else
			{
				Line += FString::Printf(TEXT(" | %s %s"), *GetNameSafe(*It), *It->GetActorLocation().ToCompactString());
			}
		}
		const ALakeGameState* GS = ALakeGameState::Get(GetWorld());
		UE_LOG(LogTemp, Log, TEXT("Multiplayer bot %.0f s: %s / %s / %s / %s / %s%s"), BotTime, GS ? *GS->Board.Title : TEXT("-"), GS ? *GS->Board.Line : TEXT("-"), GS ? *GS->Board.Small : TEXT("-"),
			GS ? *GS->Board.News : TEXT("-"), GS ? *GS->Board.Message : TEXT("-"), *Line.Left(900));
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); GM && GM->GetMatchState() == ELakeMatchState::Dead)
	{
		// Both down: the host presses PLAY AGAIN after 4 s.
		BotOverTime += GetWorld()->GetDeltaSeconds();
		if (BotOverTime > 4.f)
		{
			BotOverTime = -1000.f;
			UE_LOG(LogTemp, Log, TEXT("Multiplayer bot: PLAY AGAIN"));
			GM->StartNewGame(true);
		}
		return;
	}
	if (int32 Day = 0; !bBotSkipped && FParse::Value(FCommandLine::Get(), TEXT("mpday="), Day))
	{
		// Castle Defence, the host with -mpday=N: straight on to that day once the siege has begun.
		ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
		if (GM && GM->IsCastle() && !GM->IsWaitingForPlayer())
		{
			bBotSkipped = true;
			GM->GoToDay(Day);
		}
	}
	static const bool bLookPartner = FParse::Param(FCommandLine::Get(), TEXT("mpbotpartner"));
	if (!bLookPartner)
	{
		float FirstShot = 10.f;
		FParse::Value(FCommandLine::Get(), TEXT("mpshotsat="), FirstShot);
		for (int32 i = 0; i < 3; ++i)
		{
			const float At = FirstShot + i * 6.f;
			if (BotShots == i && BotTime >= At)
			{
				++BotShots;
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Screenshots/mp_%s_%d.png"), GetNetMode() == NM_Client ? TEXT("client") : TEXT("host"), i), true, false);
			}
		}
	}
	{
		if (AFPSCharacter* C = GetPawn<AFPSCharacter>())
		{
			// Optional test flag (-mpbotpartner): once the partner has joined and replicated their look, face each other
			// cleanly for shot 0 (so both sides' offscreen captures clearly show the partner's created character & weapon),
			// then resume normal combat for shots 1 and 2.
			if (bLookPartner)
			{
				AFPSCharacter* Partner = nullptr;
				for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
				{
					if (*It != C && !It->IsDead())
					{
						Partner = *It;
						break;
					}
				}
				if (Partner && Partner->HasReplicatedCharacterLook())
				{
					BotPartnerTime += GetWorld()->GetDeltaSeconds();
					for (int32 i = 0; i < 3; ++i)
					{
						const float At = (i == 0) ? 2.5f : (5.5f + i * 4.0f);
						if (BotShots == i && BotPartnerTime >= At)
						{
							++BotShots;
							FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Screenshots/mp_%s_%d.png"), GetNetMode() == NM_Client ? TEXT("client") : TEXT("host"), i), true, false);
						}
					}
					if (BotPartnerTime < 4.5f)
					{
						C->SelectSlot(GetNetMode() == NM_Client ? 2 : 0); // client holds Shotgun, host holds Pistol
						SetControlRotation((Partner->GetActorLocation() + FVector(0.f, 0.f, 6.f) - C->GetPawnViewLocation()).Rotation());
						bMouseFire = false;
						return;
					}
				}
				else
				{
					bMouseFire = false;
					return;
				}
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("mpidle")))
			{
				// -mpidle on both: nothing hurts the host and the joined phone just stands there, to be caught, thrown off and brought back.
				if (GetNetMode() == NM_Client)
				{
					return;
				}
				C->SetInvincible(60.f);
			}
			// Also a grenade every 4 s and the wall gun's wall once, on both sides.
			if (int32(BotTime / 4.f) > int32((BotTime - GetWorld()->GetDeltaSeconds()) / 4.f) && C->ThrowGrenade())
			{
				UE_LOG(LogTemp, Log, TEXT("Multiplayer bot: threw a grenade, %d left"), C->GetGrenades());
			}
			const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
			if (!Lake || !Lake->IsCastle())
			{
				C->SelectSlot(FMath::Fmod(BotTime, 12.f) > 9.f && FMath::Fmod(BotTime, 12.f) < 10.5f ? 3 : 0);
			}
			if (Lake && Lake->IsCastle())
			{
				// Castle Defence: a rocket launcher and the shock gun too, by turns with the pistol.
				if (!bBotArmed && BotTime > 2.f)
				{
					bBotArmed = true;
					C->GetArsenalMutable().SetSlot(2, EWeapon::Rocket);
					C->GetArsenalMutable().SetSlot(3, EWeapon::Blaster);
					C->WeaponsChanged();
				}
				const int32 Turn = int32(BotTime / 4.f) % 4;
				C->SelectSlot(bBotArmed && Turn == 1 ? 2 : bBotArmed && Turn == 3 ? 3 : 0);
			}
			else if (Lake && Lake->IsLabyrinth() && BotTime > 40.f)
			{
				// Labyrinth: straight to the exit, the joined phone 15 s after the host.
				const ALakeGameState* GS = ALakeGameState::Get(GetWorld());
				if (!bBotArmed && GS && !GS->bWaiting && BotTime > (GetNetMode() == NM_Client ? 55.f : 40.f))
				{
					bBotArmed = true;
					const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(GS->Level));
					C->PlaceAt(Lake->GetActorLocation() + Maze.ExitPositionMetres() * 100.f + FVector(0, 0, C->GetSimpleCollisionHalfHeight() + 5.f));
					UE_LOG(LogTemp, Log, TEXT("Multiplayer bot: at the exit"));
				}
			}
			const AEnemyBase* Best = nullptr;
			for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
			{
				if (!It->IsDead() && (!Best || FVector::DistSquared(It->GetActorLocation(), C->GetActorLocation()) < FVector::DistSquared(Best->GetActorLocation(), C->GetActorLocation())))
				{
					Best = *It;
				}
			}
			if (Best)
			{
				SetControlRotation((Best->GetAimPoint() + FVector(0, 0, 20.f) - C->GetPawnViewLocation()).Rotation());
			}
			bMouseFire = Best != nullptr;
		}
	}
}

void AFPSPlayerController::LeaveNetGame()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true);
}

void AFPSPlayerController::HandleClientMenuTap(const FVector2D& ScreenPos)
{
	AFPSHUD* HUD = GetHUD<AFPSHUD>();
	if (!HUD)
	{
		return;
	}
	FGameSettings& Settings = FGameSettings::Get();
	int32 Index = 0;
	switch (HUD->MenuButtonAt(ScreenPos, &Index))
	{
	case EMenuButton::Continue:
		HUD->bClientMenu = false;
		break;
	case EMenuButton::Rate:
		HandleRate(*HUD, false);
		break;
	case EMenuButton::Settings:
		HUD->SetScreen(EMenuScreen::Settings);
		break;
	case EMenuButton::Back:
		Settings.Save();
		HUD->SetScreen(EMenuScreen::None);
		break;
	case EMenuButton::Exit:
		LeaveNetGame();
		break;
	case EMenuButton::Quit:
		ConsoleCommand(TEXT("quit"));
		break;
	case EMenuButton::SoundToggle:
		Settings.bSounds = !Settings.bSounds;
		Settings.Save();
		break;
	case EMenuButton::MusicToggle:
		Settings.bMusic = !Settings.bMusic;
		Settings.Save();
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->ApplyMusicVolume();
		}
		break;
	case EMenuButton::RelayToggle:
		Settings.bRelay = !Settings.bRelay;
		Settings.Save();
		break;
	case EMenuButton::AutoFireToggle:
		Settings.bAutoFire = !Settings.bAutoFire;
		Settings.Save();
		break;
	case EMenuButton::GrassQuality:
		Settings.Grass = EGrassQuality(Index);
		Settings.Clamp();
		Settings.Save();
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->ApplyGrassQuality();
		}
		break;
	case EMenuButton::Resolution:
		Settings.Resolution = EResolution(Index);
		Settings.Clamp();
		Settings.Save();
		break;
	case EMenuButton::AdaptiveToggle:
		Settings.bAdaptive = !Settings.bAdaptive;
		Settings.Save();
		break;
	case EMenuButton::EnemyQuality:
		Settings.Enemies = EGraphicsQuality(Index);
		Settings.Clamp();
		Settings.Save();
		break;
	case EMenuButton::TreeQuality:
		Settings.Trees = EGraphicsQuality(Index);
		Settings.Clamp();
		Settings.Save();
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->ApplyTreeQuality();
		}
		break;
	case EMenuButton::SettingsTab:
		HUD->SettingsTab = ESettingsTab(FMath::Clamp(Index, 0, int32(ESettingsTab::Multiplayer)));
		break;
	case EMenuButton::ShadowQuality:
		Settings.Shadows = EShadowQuality(Index);
		Settings.Clamp();
		Settings.Save();
		Settings.ApplyGraphicsCVars();
		break;
	case EMenuButton::PostQuality:
		Settings.Post = EPostQuality(Index);
		Settings.Clamp();
		Settings.Save();
		Settings.ApplyGraphicsCVars();
		break;
	case EMenuButton::AddCustomMusic:
		if (CustomMusicPicker::LaunchPicker())
		{
			HUD->SetNotice(TEXT("Choose an audio file..."), true);
		}
		break;
	case EMenuButton::RemoveCustomMusic:
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->RemoveCustomMusic();
		}
		else
		{
			const FString OldPath = Settings.CustomMusicPath;
			Settings.ClearCustomMusic();
			Settings.Save();
			CustomMusicPicker::DeleteCustomMusicFile(OldPath);
		}
		HUD->SetNotice(TEXT("Custom music removed"), true);
		break;
	default:
		HUD->DragSlider(ScreenPos);
		break;
	}
}
