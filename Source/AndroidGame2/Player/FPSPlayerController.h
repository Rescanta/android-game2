#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Player/TouchControls.h"
#include "FPSPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/**
 * Input for keyboard+mouse, gamepad (Enhanced Input, created in code: no input assets needed) and touch
 * (FTouchControls, polled every frame). In the menu, a tap/click is forwarded to the HUD's buttons.
 */
UCLASS()
class ANDROIDGAME2_API AFPSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AFPSPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	/** While a name / code is being typed, the real keyboard types into it. */
	/** The phone's own keyboard was closed with OK: the text is submitted in the next tick (not from its callback). */
	void SubmitTypedSoon(const FString& Text);
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual bool InputTouch(const FTouchId TouchId, const ETouchType::Type Type, const FVector2D& TouchLocation, const float Force,
		const uint64 Timestamp) override;

	FTouchControls& GetTouch() { return Touch; }
	/** Show the on-screen touch controls (phones, or -touchui on desktop). */
	bool UsesTouchUI() const { return bTouchUI; }
	/** Menu mode: cursor visible, game input ignored, taps go to the HUD buttons. */
	void SetMenuMode(bool bMenu);

private:
	void OnMove(const FInputActionValue& Value);
	void OnLookMouse(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void OnJumpStarted();
	void OnJumpCompleted();
	void OnRun();
	void OnFireStarted();
	void OnFireCompleted();
	void OnReload();
	void OnSwitchWeapon();
	void OnAimStarted();
	void OnAimCompleted();
	void OnTake();
	void OnSelectWeapon(int32 Slot);
	void OnClick();
	void PollTouches();
	void HandleMenuTap(const FVector2D& ScreenPos);
	/** RATE: opens the game's page in Google Play; bFromPrompt = on the screen after a mission (it closes then). */
	void HandleRate(class AFPSHUD& HUD, bool bFromPrompt);

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookMouseAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookStickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RunAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FireAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ReloadAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SwitchAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> AimAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TakeAction;
	UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> SlotActions;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ClickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PauseAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DetonateAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> GrenadeAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DashAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TurnAction;
	void OnTurn();
	void OnPause();
	void OnDetonate();
	void OnGrenade();
	void OnDash();
	/** OK on the on-screen keyboard: save under the typed name, or try the typed code. */
	void SubmitTyped();
	/** Multiplayer over the internet, joining phone: opens the host's map once connected, leaves it when the line is dead. */
	void TickInternet();
	/** Multiplayer, JOIN GAME: looks for the games open to anyone. */
	void BrowseGames(bool bInternet);
	TOptional<FString> PhoneText;
	/** SURVIVAL MULTIPLAYER, the joined phone (no game mode here): its menu taps, the menu mode, the record. */
	void HandleClientMenuTap(const FVector2D& ScreenPos);
	void TickNetClient();
	void TickBot();
	/** The joined phone leaves (EXIT / MAIN MENU): back to its own main menu. */
	void LeaveNetGame();
	bool bMultiBestRecorded = false;
	int32 LoggedLevel = 0;
	/** Joined phone in CASTLE DEFENCE: the wave its weapons were laid out for. */
	int32 LaidForWave = -1;
	bool bBotArmed = false;
	bool bBotSkipped = false;
	float BotTime = 0.f;
	float BotPartnerTime = 0.f;
	float BotOverTime = 0.f;
	int32 BotShots = 0;

	FTouchControls Touch;
	bool bTouchDown[10] = {};
	bool bSliderTouch[10] = {}; // fingers put down on a slider
	bool bSpinTouch[10] = {};   // fingers put down on the Create a Character 3D preview
	float SpinLastX[10] = {};
	bool bMouseSlider = false;
	bool bMouseSpin = false;
	float MouseSpinLastX = 0.f;
	bool bPauseTouch[10] = {}; // fingers that pressed the pause button
	/** Presses seen per finger slot (InputTouch) and the count PollTouches last handled: a finger lifted and another
	 *  put down in the same frame reuses the slot, which polling alone would read as one huge drag (camera jump). */
	uint32 TouchBegins[10] = {};
	uint32 TouchBeginsSeen[10] = {};
	/** Where each finger slot was last put down: a tap that begins and ends within one frame is never seen as down. */
	FVector2D TouchBeganAt[10] = {};
	bool bTouchUI = false;
	bool bMenu = true;
	bool bMouseFire = false;
	bool bTouchFire = false;
	bool bTouchJump = false;
	FVector2D StickLook = FVector2D::ZeroVector;
	FVector2D KeyMove = FVector2D::ZeroVector;
};
