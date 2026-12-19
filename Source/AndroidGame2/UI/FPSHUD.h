#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UI/FpsCounter.h"
#include "FPSHUD.generated.h"

enum class EMenuButton : uint8
{
	None,
	NewGame,
	Quit,
	Settings,     // opens the SETTINGS screen
	Back,         // closes it
	Continue,     // pause menu
	Save,         // pause menu (does nothing yet)
	Load,         // pause menu (does nothing yet)
	Exit,         // pause menu: back to the main menu
	SoundToggle,  // settings: sounds on/off
	MusicToggle,  // settings: music on/off
};

/** Everything on screen, drawn with Canvas (no widget assets): game HUD, touch controls and the menu. */
UCLASS()
class ANDROIDGAME2_API AFPSHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Which menu button is at a screen position (None when the menu is hidden). */
	EMenuButton MenuButtonAt(const FVector2D& ScreenPos) const;
	FVector2D GetPrimaryButtonCenter() const;
	/** Settings sliders: set the one under ScreenPos (tap or drag). Returns true if one was hit. */
	bool DragSlider(const FVector2D& ScreenPos);
	/** The || button in the top-left corner while playing. */
	bool IsPauseButtonAt(const FVector2D& ScreenPos) const;
	void SetSettingsOpen(bool bOpen) { bSettingsOpen = bOpen; }
	bool IsSettingsOpen() const { return bSettingsOpen; }

private:
	void DrawGame();
	void DrawTouchControls();
	void DrawMenu();
	void DrawSettings();
	void Slider(const FBox2D& Track, float Value, bool bEnabled);
	void DrawBuildInfo(bool bInMenu);

	void Circle(const FVector2D& Center, float Radius, const FLinearColor& Color, int32 Sides = 40);
	void Ring(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness = 3.f);
	void Text(const FString& S, const FVector2D& Pos, float Scale, const FLinearColor& Color, bool bCentered = true);
	void Button(const FBox2D& Rect, const FString& Label, bool bPrimary);

	bool bMenuVisible = false;
	FBox2D NewGameRect = FBox2D(ForceInit);
	FBox2D QuitRect = FBox2D(ForceInit);
	/** Every menu button drawn this frame (tap targets). */
	TArray<TPair<FBox2D, EMenuButton>> MenuButtons;
	enum class ESlider : uint8 { Sound, Music, Sensitivity, Count };
	FBox2D SliderTracks[int32(ESlider::Count)];
	FBox2D PauseRect = FBox2D(ForceInit);
	bool bSettingsOpen = false;
	float UIScale = 1.f;
	FFpsCounter FpsCounter;
};
