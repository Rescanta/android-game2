#include "UI/FPSHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Game/BuildInfo.h"
#include "Game/LakeGameMode.h"
#include "Misc/App.h"
#include "Game/LakeShotDirector.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"

namespace
{
	const FLinearColor White(1.f, 1.f, 1.f, 0.9f);
	const FLinearColor Shadow(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor Accent(1.f, 0.78f, 0.25f, 1.f);
}

void AFPSHUD::Circle(const FVector2D& Center, float Radius, const FLinearColor& Color, int32 Sides)
{
	FCanvasNGonItem Item(Center, FVector2D(Radius, Radius), Sides, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AFPSHUD::Ring(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness)
{
	const int32 Sides = 48;
	for (int32 i = 0; i < Sides; ++i)
	{
		const float A0 = UE_TWO_PI * i / Sides, A1 = UE_TWO_PI * (i + 1) / Sides;
		FCanvasLineItem Line(Center + FVector2D(FMath::Cos(A0), FMath::Sin(A0)) * Radius, Center + FVector2D(FMath::Cos(A1), FMath::Sin(A1)) * Radius);
		Line.SetColor(Color);
		Line.LineThickness = Thickness;
		Canvas->DrawItem(Line);
	}
}

void AFPSHUD::Text(const FString& S, const FVector2D& Pos, float Scale, const FLinearColor& Color, bool bCentered)
{
	UFont* Font = GEngine->GetLargeFont();
	FCanvasTextItem Item(Pos, FText::FromString(S), Font, Color);
	Item.Scale = FVector2D(Scale * UIScale * 2.2f); // engine large font is ~20 px; make it readable on a phone
	Item.bCentreX = bCentered;
	Item.bCentreY = bCentered;
	Item.EnableShadow(Shadow);
	Canvas->DrawItem(Item);
}

void AFPSHUD::Button(const FBox2D& Rect, const FString& Label, bool bPrimary)
{
	const FLinearColor Fill = bPrimary ? FLinearColor(0.85f, 0.55f, 0.1f, 0.9f) : FLinearColor(0.1f, 0.12f, 0.1f, 0.75f);
	FCanvasTileItem Tile(Rect.Min, Rect.GetSize(), Fill);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
	FCanvasBoxItem Border(Rect.Min, Rect.GetSize());
	Border.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.8f));
	Border.LineThickness = 3.f;
	Canvas->DrawItem(Border);
	Text(Label, Rect.GetCenter(), 1.6f, FLinearColor::White);
}

void AFPSHUD::DrawHUD()
{
	Super::DrawHUD();
	FpsCounter.Tick(FApp::GetDeltaTime());
	if (!Canvas || ALakeShotDirector::IsHudHidden())
	{
		return;
	}
	UIScale = Canvas->ClipY / 1080.f;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	bMenuVisible = GM && GM->IsMenuVisible();

	if (GM && GM->GetMatchState() != ELakeMatchState::Menu)
	{
		DrawGame();
	}
	if (bMenuVisible)
	{
		DrawMenu();
	}
	else if (GM && GM->GetMatchState() == ELakeMatchState::Playing)
	{
		DrawTouchControls();
	}
	DrawBuildInfo(bMenuVisible);
}

void AFPSHUD::DrawBuildInfo(bool bInMenu)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FLinearColor Dim(1.f, 1.f, 1.f, 0.65f);

	// FPS (top-left, under the health bar). Green >= 50, yellow >= 30, red below.
	const float Fps = FpsCounter.Get();
	if (Fps > 0.f)
	{
		const FLinearColor FpsCol = Fps >= 50.f ? FLinearColor(0.5f, 1.f, 0.5f, 0.85f)
			: Fps >= 30.f ? FLinearColor(1.f, 0.85f, 0.3f, 0.85f) : FLinearColor(1.f, 0.35f, 0.25f, 0.9f);
		Text(FString::Printf(TEXT("%.0f FPS"), Fps), FVector2D(40.f * UIScale, 84.f * UIScale), 0.95f, FpsCol, false);
	}

	if (!bInMenu)
	{
		// One small line at the bottom centre (between the stick and the fire button).
		Text(FBuildInfo::HudLine(100), FVector2D(W * 0.5f, H - 22.f * UIScale), 0.75f, Dim);
		return;
	}
	// Menu: the build plus the latest features, newest first, under the buttons.
	const TArray<FString>& Features = FBuildInfo::Features();
	float Y = H * 0.83f;
	Text(TEXT("Build ") + FBuildInfo::VersionTag() + TEXT("   -   latest:"), FVector2D(W * 0.5f, Y), 0.8f, Dim);
	for (int32 i = 0; i < Features.Num(); ++i)
	{
		Y += 44.f * UIScale;
		Text(FBuildInfo::Shorten(Features[i], 110), FVector2D(W * 0.5f, Y), i == 0 ? 0.95f : 0.75f, i == 0 ? Accent : Dim);
	}
}

void AFPSHUD::DrawGame()
{
	const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (!C)
	{
		return;
	}
	// Damage flash.
	if (C->GetHurtFlash() > 0.f)
	{
		FCanvasTileItem Flash(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.7f, 0.f, 0.f, 0.35f * C->GetHurtFlash()));
		Flash.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Flash);
	}
	if (C->IsDead())
	{
		Text(TEXT("YOU DIED"), FVector2D(W * 0.5f, H * 0.3f), 3.f, FLinearColor(0.9f, 0.1f, 0.05f));
		if (GM)
		{
			Text(FString::Printf(TEXT("Creatures defeated: %d"), GM->GetKills()), FVector2D(W * 0.5f, H * 0.4f), 1.4f, White);
		}
		return;
	}

	// Crosshair + hit marker.
	const FVector2D Mid(W * 0.5f, H * 0.5f);
	const float Gap = 7.f * UIScale, Len = 12.f * UIScale;
	const FVector2D Dirs[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	for (const FVector2D& D : Dirs)
	{
		FCanvasLineItem L(Mid + D * Gap, Mid + D * (Gap + Len));
		L.SetColor(White);
		L.LineThickness = 2.f;
		Canvas->DrawItem(L);
	}
	if (C->GetHitMarker() > 0.f)
	{
		const FLinearColor HitCol(1.f, 0.2f, 0.1f, C->GetHitMarker());
		for (const FVector2D& D : { FVector2D(1, 1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(-1, -1) })
		{
			FCanvasLineItem L(Mid + D * Gap, Mid + D * (Gap + Len));
			L.SetColor(HitCol);
			L.LineThickness = 3.f;
			Canvas->DrawItem(L);
		}
	}

	// Health bar (top-left; bottom-left belongs to the touch stick).
	const FVector2D BarPos(40.f * UIScale, 36.f * UIScale);
	const FVector2D BarSize(360.f * UIScale, 26.f * UIScale);
	const float Frac = C->GetHealth() / FMath::Max(C->GetMaxHealth(), 1.f);
	FCanvasTileItem Back(BarPos, BarSize, FLinearColor(0.f, 0.f, 0.f, 0.5f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	FCanvasTileItem Fill(BarPos, FVector2D(BarSize.X * Frac, BarSize.Y), FLinearColor::LerpUsingHSV(FLinearColor(0.85f, 0.1f, 0.05f), FLinearColor(0.2f, 0.85f, 0.25f), Frac));
	Canvas->DrawItem(Fill);
	Text(FString::Printf(TEXT("%d"), FMath::CeilToInt(C->GetHealth())), BarPos + FVector2D(BarSize.X + 60.f * UIScale, BarSize.Y * 0.5f), 1.1f, White);

	// Ammo (top-right).
	const FRifleState& R = C->GetRifle();
	const FString Ammo = R.IsReloading() ? FString(TEXT("RELOADING")) : FString::Printf(TEXT("%d / %d"), R.Ammo, R.MagazineSize);
	Text(Ammo, FVector2D(W - 200.f * UIScale, 55.f * UIScale), 1.4f, R.Ammo <= 5 ? Accent : White);

	if (GM)
	{
		Text(FString::Printf(TEXT("Creatures: %d    Defeated: %d"), GM->GetAliveEnemies(), GM->GetKills()), FVector2D(W * 0.5f, 40.f * UIScale), 1.1f, White);
	}
	if (C->IsSwimming())
	{
		Text(TEXT("swimming"), FVector2D(W * 0.5f, H - 80.f * UIScale), 0.9f, FLinearColor(0.6f, 0.85f, 1.f, 0.8f));
	}
}

void AFPSHUD::DrawTouchControls()
{
	AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
	if (!PC || !PC->UsesTouchUI())
	{
		return;
	}
	FTouchControls& T = PC->GetTouch();
	T.SetViewport(FVector2D(Canvas->ClipX, Canvas->ClipY));

	// Move stick (floating: drawn at rest position until the thumb lands).
	const FVector2D Base = T.GetStickBase();
	Circle(Base, T.StickRadius(), FLinearColor(0.f, 0.f, 0.f, 0.22f));
	Ring(Base, T.StickRadius(), FLinearColor(1.f, 1.f, 1.f, 0.35f));
	Circle(T.GetStickThumb(), T.StickRadius() * 0.42f, FLinearColor(1.f, 1.f, 1.f, T.IsStickActive() ? 0.55f : 0.3f));

	// Fire (big), jump, reload.
	const bool bFire = T.IsFireHeld();
	Circle(T.FireCenter(), T.FireRadius(), bFire ? FLinearColor(0.9f, 0.25f, 0.1f, 0.6f) : FLinearColor(0.6f, 0.1f, 0.05f, 0.4f));
	Ring(T.FireCenter(), T.FireRadius(), FLinearColor(1.f, 1.f, 1.f, 0.6f));
	Text(TEXT("FIRE"), T.FireCenter(), 1.3f, White);

	Circle(T.JumpCenter(), T.SmallButtonRadius(), FLinearColor(0.f, 0.f, 0.f, T.IsJumpHeld() ? 0.45f : 0.28f));
	Ring(T.JumpCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.5f));
	Text(TEXT("JUMP"), T.JumpCenter(), 0.9f, White);

	Circle(T.ReloadCenter(), T.SmallButtonRadius(), FLinearColor(0.f, 0.f, 0.f, 0.28f));
	Ring(T.ReloadCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.5f));
	Text(TEXT("R"), T.ReloadCenter(), 1.1f, White);
}

void AFPSHUD::DrawMenu()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bDead = GM && GM->GetMatchState() == ELakeMatchState::Dead;

	FCanvasTileItem Dim(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, bDead ? 0.5f : 0.25f));
	Dim.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Dim);

	if (!bDead)
	{
		Text(TEXT("THE LAKE"), FVector2D(W * 0.5f, H * 0.24f), 4.f, FLinearColor(0.95f, 0.92f, 0.8f));
		Text(TEXT("Spear creatures lurk in the forest across the water"), FVector2D(W * 0.5f, H * 0.35f), 1.1f, White);
	}

	// Buttons: >= 96 px tall at 1080p for thumbs.
	const FVector2D Size(620.f * UIScale, 140.f * UIScale);
	const FVector2D NewGamePos(W * 0.5f - Size.X * 0.5f, H * 0.5f);
	NewGameRect = FBox2D(NewGamePos, NewGamePos + Size);
	const FVector2D QuitPos(W * 0.5f - Size.X * 0.5f, H * 0.5f + Size.Y + 30.f * UIScale);
	QuitRect = FBox2D(QuitPos, QuitPos + Size);
	Button(NewGameRect, TEXT("NEW GAME"), true);
	Button(QuitRect, TEXT("QUIT"), false);
}

EMenuButton AFPSHUD::MenuButtonAt(const FVector2D& ScreenPos) const
{
	if (!bMenuVisible)
	{
		return EMenuButton::None;
	}
	if (NewGameRect.bIsValid && NewGameRect.IsInsideOrOn(ScreenPos))
	{
		return EMenuButton::NewGame;
	}
	if (QuitRect.bIsValid && QuitRect.IsInsideOrOn(ScreenPos))
	{
		return EMenuButton::Quit;
	}
	return EMenuButton::None;
}
