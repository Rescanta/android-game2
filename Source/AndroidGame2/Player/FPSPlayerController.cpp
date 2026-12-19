#include "Player/FPSPlayerController.h"

#include "Audio/GameAudio.h"
#include "Game/GameSettings.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Game/LakeGameMode.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Misc/CommandLine.h"
#include "Player/FPSCharacter.h"
#include "UI/FPSHUD.h"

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
	EIC->BindAction(RunAction, ETriggerEvent::Started, this, &AFPSPlayerController::OnRun);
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
		HandleMenuTap(FVector2D(X, Y));
	}
	else if (AFPSHUD* HUD = GetHUD<AFPSHUD>())
	{
		HandleMenuTap(HUD->GetPrimaryButtonCenter()); // gamepad / Enter: press the main button
	}
}

void AFPSPlayerController::HandleMenuTap(const FVector2D& ScreenPos)
{
	AFPSHUD* HUD = GetHUD<AFPSHUD>();
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (!HUD || !GM)
	{
		return;
	}
	FGameSettings& Settings = FGameSettings::Get();
	switch (HUD->MenuButtonAt(ScreenPos))
	{
	case EMenuButton::NewGame:
		GM->StartNewGame();
		break;
	case EMenuButton::Quit:
		ConsoleCommand(TEXT("quit"));
		break;
	case EMenuButton::Settings:
		HUD->SetSettingsOpen(true);
		break;
	case EMenuButton::Back:
		Settings.Save();
		HUD->SetSettingsOpen(false);
		break;
	case EMenuButton::Continue:
		GM->SetPaused(false);
		break;
	case EMenuButton::Save:
	case EMenuButton::Load:
		break; // not there yet
	case EMenuButton::Exit:
		GM->ExitToMainMenu();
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
	default:
		HUD->DragSlider(ScreenPos);
		break;
	}
}

void AFPSPlayerController::PollTouches()
{
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		Touch.SetViewport(Size);
	}
	for (int32 i = 0; i < 10; ++i)
	{
		float X = 0.f, Y = 0.f;
		bool bDown = false;
		GetInputTouchState(ETouchIndex::Type(i), X, Y, bDown);
		const FVector2D Pos(X, Y);
		if (bDown && !bTouchDown[i])
		{
			AFPSHUD* HUD = GetHUD<AFPSHUD>();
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
				if (AFPSHUD* HUD = GetHUD<AFPSHUD>())
				{
					HUD->DragSlider(Pos); // dragging a settings slider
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
		bTouchDown[i] = bDown;
		if (!bDown)
		{
			bPauseTouch[i] = false;
		}
	}
}

void AFPSPlayerController::OnPause()
{
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		if (GM->IsPaused())
		{
			if (AFPSHUD* HUD = GetHUD<AFPSHUD>())
			{
				HUD->SetSettingsOpen(false);
			}
			FGameSettings::Get().Save();
		}
		GM->SetPaused(!GM->IsPaused());
	}
}

void AFPSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	PollTouches();
	// Mouse: drag the settings sliders with the left button held.
	float MX = 0.f, MY = 0.f;
	if (bMenu && IsInputKeyDown(EKeys::LeftMouseButton) && GetMousePosition(MX, MY))
	{
		if (AFPSHUD* HUD = GetHUD<AFPSHUD>())
		{
			HUD->DragSlider(FVector2D(MX, MY));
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
	// Touch jump: pressed while the finger is on the button (held = swim up in the lake).
	const bool bJumpHeld = Touch.IsJumpHeld();
	Touch.ConsumeJump();
	if (bJumpHeld && !bTouchJump)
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
	Touch.SetTakeAvailable(C->GetPickupInReach() != nullptr);
	if (Touch.ConsumeTake())
	{
		C->TakePickup();
	}
	bTouchFire = Touch.IsFireHeld();
	C->SetFiring(bMouseFire || bTouchFire);
}
