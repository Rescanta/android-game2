#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UI/FpsCounter.h"
#include "FPSHUD.generated.h"

enum class EMenuButton : uint8
{
	None,
	NewGame,
	Quit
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
	FVector2D GetPrimaryButtonCenter() const { return NewGameRect.GetCenter(); }

private:
	void DrawGame();
	void DrawTouchControls();
	void DrawMenu();
	void DrawBuildInfo(bool bInMenu);

	void Circle(const FVector2D& Center, float Radius, const FLinearColor& Color, int32 Sides = 40);
	void Ring(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness = 3.f);
	void Text(const FString& S, const FVector2D& Pos, float Scale, const FLinearColor& Color, bool bCentered = true);
	void Button(const FBox2D& Rect, const FString& Label, bool bPrimary);

	bool bMenuVisible = false;
	FBox2D NewGameRect = FBox2D(ForceInit);
	FBox2D QuitRect = FBox2D(ForceInit);
	float UIScale = 1.f;
	FFpsCounter FpsCounter;
};
