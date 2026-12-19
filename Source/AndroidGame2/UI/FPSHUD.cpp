#include "UI/FPSHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Audio/GameAudio.h"
#include "Game/BuildInfo.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Misc/App.h"
#include "RenderUtils.h"
#include "Game/LakeShotDirector.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"
#include "Player/WeaponPickup.h"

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
	if (!bMenuVisible)
	{
		bSettingsOpen = false;
	}
	MenuButtons.Reset();
	PauseRect = FBox2D(ForceInit);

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
	DrawBuildInfo(bMenuVisible && !bSettingsOpen && !(GM && GM->IsPaused()));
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
		Text(FString::Printf(TEXT("%.0f FPS"), Fps), FVector2D(150.f * UIScale, 112.f * UIScale), 0.95f, FpsCol, false);
	}

	if (!bInMenu)
	{
		// One small line at the bottom centre (between the stick and the fire button).
		Text(FBuildInfo::HudLine(100), FVector2D(W * 0.5f, H - 22.f * UIScale), 0.75f, Dim);
		return;
	}
	// Menu: the build plus the latest features, newest first, under the buttons.
	const TArray<FString>& Features = FBuildInfo::Features();
	float Y = H * 0.8f;
	Text(TEXT("Build ") + FBuildInfo::VersionTag() + TEXT("   -   latest:"), FVector2D(W * 0.5f, Y), 0.8f, Dim);
	const FLinearColor Newest(1.f, 0.12f, 0.08f, 1.f);
	for (int32 i = 0; i < Features.Num(); ++i)
	{
		// The newest feature in red, twice the size of the older ones.
		Y += (i <= 1 ? 62.f : 44.f) * UIScale;
		Text(FBuildInfo::Shorten(Features[i], i == 0 ? 55 : 110), FVector2D(W * 0.5f, Y), i == 0 ? 1.5f : 0.75f, i == 0 ? Newest : Dim);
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

	// Sniper scope: black all round a round view, with fine cross-hairs.
	const FVector2D Mid(W * 0.5f, H * 0.5f);
	if (C->IsScoped())
	{
		const float Rad = H * 0.46f;
		const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
		FCanvasTileItem L(FVector2D::ZeroVector, FVector2D(Mid.X - Rad, H), Black), Rt(FVector2D(Mid.X + Rad, 0.f), FVector2D(W - Mid.X - Rad, H), Black);
		Canvas->DrawItem(L);
		Canvas->DrawItem(Rt);
		// Corners of the square round the circle: an annulus from the circle outwards, as quads.
		const int32 Sides = 48;
		for (int32 i = 0; i < Sides; ++i)
		{
			const FVector2D D0(FMath::Cos(UE_TWO_PI * i / Sides), FMath::Sin(UE_TWO_PI * i / Sides));
			const FVector2D D1(FMath::Cos(UE_TWO_PI * (i + 1) / Sides), FMath::Sin(UE_TWO_PI * (i + 1) / Sides));
			const FVector2D A = Mid + D0 * Rad, B = Mid + D1 * Rad, Af = Mid + D0 * Rad * 2.f, Bf = Mid + D1 * Rad * 2.f;
			FCanvasTriangleItem T1(A, B, Bf, GWhiteTexture), T2(A, Bf, Af, GWhiteTexture);
			T1.SetColor(Black);
			T2.SetColor(Black);
			Canvas->DrawItem(T1);
			Canvas->DrawItem(T2);
		}
		for (const FVector2D& D : { FVector2D(1, 0), FVector2D(0, 1) })
		{
			FCanvasLineItem Line(Mid - D * Rad, Mid + D * Rad);
			Line.SetColor(FLinearColor(0.f, 0.f, 0.f, 0.85f));
			Line.LineThickness = 2.f;
			Canvas->DrawItem(Line);
		}
		Circle(Mid, 6.f * UIScale, FLinearColor(1.f, 0.1f, 0.05f, 0.9f), 12);
	}

	// Crosshair + hit marker (twice the original size, easy to see on a phone).
	const float Gap = 14.f * UIScale, Len = 24.f * UIScale;
	const FVector2D Dirs[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	for (const FVector2D& D : Dirs)
	{
		if (C->IsScoped())
		{
			break; // the scope has its own cross-hairs
		}
		FCanvasLineItem L(Mid + D * Gap, Mid + D * (Gap + Len));
		L.SetColor(White);
		L.LineThickness = 4.f;
		Canvas->DrawItem(L);
	}
	if (C->GetHitMarker() > 0.f)
	{
		const FLinearColor HitCol(1.f, 0.2f, 0.1f, C->GetHitMarker());
		for (const FVector2D& D : { FVector2D(1, 1), FVector2D(-1, 1), FVector2D(1, -1), FVector2D(-1, -1) })
		{
			FCanvasLineItem L(Mid + D * Gap, Mid + D * (Gap + Len));
			L.SetColor(HitCol);
			L.LineThickness = 6.f;
			Canvas->DrawItem(L);
		}
	}

	// Pause button || in the very corner.
	if (GM && GM->GetMatchState() == ELakeMatchState::Playing && !bMenuVisible)
	{
		const FVector2D P(22.f * UIScale, 22.f * UIScale), S(104.f * UIScale, 104.f * UIScale);
		PauseRect = FBox2D(P, P + S);
		FCanvasTileItem Back(P, S, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		Back.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Back);
		for (int32 i = 0; i < 2; ++i)
		{
			FCanvasTileItem Bar(P + FVector2D((30.f + i * 28.f) * UIScale, 24.f * UIScale), FVector2D(16.f, 56.f) * UIScale, FLinearColor(1.f, 1.f, 1.f, 0.9f));
			Bar.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Bar);
		}
	}

	// Health bar (top-left, right of the pause button; bottom-left belongs to the touch stick).
	const FVector2D BarPos(150.f * UIScale, 36.f * UIScale);
	const FVector2D BarSize(360.f * UIScale, 26.f * UIScale);
	const float Frac = C->GetHealth() / FMath::Max(C->GetMaxHealth(), 1.f);
	FCanvasTileItem Back(BarPos, BarSize, FLinearColor(0.f, 0.f, 0.f, 0.5f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	FCanvasTileItem Fill(BarPos, FVector2D(BarSize.X * Frac, BarSize.Y), FLinearColor::LerpUsingHSV(FLinearColor(0.85f, 0.1f, 0.05f), FLinearColor(0.2f, 0.85f, 0.25f), Frac));
	Canvas->DrawItem(Fill);
	Text(FString::Printf(TEXT("%d"), FMath::CeilToInt(C->GetHealth())), BarPos + FVector2D(BarSize.X + 60.f * UIScale, BarSize.Y * 0.5f), 1.1f, White);
	// Energy bar under it (running / high jumps); brighter while running.
	{
		const FStamina& St = C->GetStamina();
		const FVector2D EPos(BarPos.X, BarPos.Y + BarSize.Y + 10.f * UIScale);
		const FVector2D ESize(BarSize.X, 16.f * UIScale);
		FCanvasTileItem EBack(EPos, ESize, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		EBack.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(EBack);
		const FLinearColor ECol = St.Energy < FStamina::JumpCost ? FLinearColor(0.6f, 0.45f, 0.2f)
			: St.bRunning ? FLinearColor(1.f, 0.9f, 0.2f) : FLinearColor(0.25f, 0.7f, 1.f);
		FCanvasTileItem EFill(EPos, FVector2D(ESize.X * St.Energy, ESize.Y), ECol);
		Canvas->DrawItem(EFill);
		Text(TEXT("ENERGY"), EPos + FVector2D(ESize.X + 60.f * UIScale, ESize.Y * 0.5f), 0.6f, White);
	}

	// Weapon + ammo (top-right), with the 4 weapon slots under it (the one in hand highlighted).
	const FArsenal& Arsenal = C->GetArsenal();
	const FRifleState& R = Arsenal.State();
	const FString Ammo = R.IsMelee() ? FString()
		: R.IsReloading() ? FString(TEXT("  RELOADING")) : FString::Printf(TEXT("  %d / %d"), R.Ammo, R.MagazineSize);
	Text(FString(Arsenal.GetSpec().Name) + Ammo, FVector2D(W - 260.f * UIScale, 55.f * UIScale), 1.3f, (!R.IsMelee() && R.Ammo <= R.MagazineSize / 3) ? Accent : White);
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const bool bCur = Arsenal.GetSlot() == i;
		const FVector2D P(W - (510.f - i * 120.f) * UIScale, 110.f * UIScale);
		FCanvasTileItem Slot(P, FVector2D(110.f, 34.f) * UIScale, bCur ? FLinearColor(0.85f, 0.55f, 0.1f, 0.75f) : FLinearColor(0.f, 0.f, 0.f, 0.4f));
		Slot.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Slot);
		Text(FString::Printf(TEXT("%d %s"), i + 1, FWeaponSpec::Get(Arsenal.GetWeaponInSlot(i)).Name).Left(10), P + FVector2D(55.f, 17.f) * UIScale, 0.6f, bCur ? FLinearColor::White : White);
	}

	if (GM)
	{
		Text(FString::Printf(TEXT("Creatures: %d    Defeated: %d"), GM->GetAliveEnemies(), GM->GetKills()), FVector2D(W * 0.5f, 40.f * UIScale), 1.1f, White);
		// Money: $100 per creature.
		Text(FString::Printf(TEXT("$ %d"), GM->GetDollars()), FVector2D(W * 0.5f, 92.f * UIScale), 1.4f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
	}
	if (const AWeaponPickup* Pickup = C->GetPickupInReach())
	{
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
		if (!PC || !PC->UsesTouchUI())
		{
			Text(FString::Printf(TEXT("E: TAKE %s"), FWeaponSpec::Get(Pickup->GetWeapon()).Name), FVector2D(W * 0.5f, H * 0.66f), 1.4f, Accent);
		}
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

	Circle(T.SwitchCenter(), T.SmallButtonRadius(), FLinearColor(0.85f, 0.55f, 0.1f, T.HasRole(FTouchControls::ERole::Switch) ? 0.6f : 0.35f));
	Ring(T.SwitchCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.55f));
	Text(TEXT("SWAP"), T.SwitchCenter(), 0.85f, White);

	const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
	const bool bAiming = C && C->IsAiming();
	Circle(T.AimCenter(), T.SmallButtonRadius(), bAiming ? FLinearColor(0.2f, 0.6f, 0.95f, 0.6f) : FLinearColor(0.f, 0.f, 0.f, 0.28f));
	Ring(T.AimCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.55f));
	Text(TEXT("AIM"), T.AimCenter(), 0.9f, White);

	// RUN toggle (lit while running).
	const bool bRunning = C && C->IsRunning();
	Circle(T.RunCenter(), T.SmallButtonRadius(), bRunning ? FLinearColor(1.f, 0.8f, 0.1f, 0.6f) : FLinearColor(0.f, 0.f, 0.f, 0.28f));
	Ring(T.RunCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.55f));
	Text(TEXT("RUN"), T.RunCenter(), 0.9f, White);

	// Big TAKE button while a weapon on the ground is in reach.
	if (const AWeaponPickup* Pickup = C ? C->GetPickupInReach() : nullptr)
	{
		const FBox2D R = T.TakeRect();
		const bool bDown = T.HasRole(FTouchControls::ERole::Take);
		FCanvasTileItem Tile(R.Min, R.GetSize(), bDown ? FLinearColor(1.f, 0.7f, 0.15f, 0.9f) : FLinearColor(0.85f, 0.55f, 0.1f, 0.8f));
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
		FCanvasBoxItem Border(R.Min, R.GetSize());
		Border.SetColor(FLinearColor::White);
		Border.LineThickness = 4.f;
		Canvas->DrawItem(Border);
		Text(TEXT("TAKE"), R.GetCenter() - FVector2D(0.f, R.GetSize().Y * 0.17f), 2.2f, FLinearColor::White);
		Text(FWeaponSpec::Get(Pickup->GetWeapon()).Name, R.GetCenter() + FVector2D(0.f, R.GetSize().Y * 0.28f), 0.9f, FLinearColor::White);
	}
}

void AFPSHUD::DrawMenu()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bDead = GM && GM->GetMatchState() == ELakeMatchState::Dead;
	const bool bPaused = GM && GM->IsPaused();

	FCanvasTileItem Dim(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, bDead || bPaused || bSettingsOpen ? 0.55f : 0.25f));
	Dim.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Dim);
	if (bSettingsOpen)
	{
		DrawSettings();
		return;
	}

	// Buttons: >= 96 px tall at 1080p for thumbs.
	const FVector2D Size(620.f * UIScale, 112.f * UIScale);
	const float Gap = 22.f * UIScale;
	auto Column = [&](float Top, std::initializer_list<TPair<EMenuButton, const TCHAR*>> Items)
	{
		float Y = Top;
		bool bFirst = true;
		for (const TPair<EMenuButton, const TCHAR*>& It : Items)
		{
			const FVector2D Pos(W * 0.5f - Size.X * 0.5f, Y);
			const FBox2D R(Pos, Pos + Size);
			Button(R, It.Value, bFirst);
			MenuButtons.Add({ R, It.Key });
			if (It.Key == EMenuButton::NewGame || It.Key == EMenuButton::Continue)
			{
				NewGameRect = R;
			}
			bFirst = false;
			Y += Size.Y + Gap;
		}
	};
	if (bPaused)
	{
		Text(TEXT("PAUSED"), FVector2D(W * 0.5f, H * 0.13f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
		Column(H * 0.22f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Save, TEXT("SAVE") }, { EMenuButton::Load, TEXT("LOAD") },
			{ EMenuButton::Settings, TEXT("SETTINGS") }, { EMenuButton::Exit, TEXT("EXIT") } });
		return;
	}
	if (!bDead)
	{
		Text(TEXT("THE LAKE"), FVector2D(W * 0.5f, H * 0.2f), 4.f, FLinearColor(0.95f, 0.92f, 0.8f));
		Text(TEXT("Spear creatures lurk in the forest across the water"), FVector2D(W * 0.5f, H * 0.31f), 1.1f, White);
	}
	Column(H * 0.4f, { { EMenuButton::NewGame, TEXT("NEW GAME") }, { EMenuButton::Settings, TEXT("SETTINGS") }, { EMenuButton::Quit, TEXT("QUIT") } });
}

void AFPSHUD::Slider(const FBox2D& Track, float Value, bool bEnabled)
{
	const FVector2D Size = Track.GetSize();
	FCanvasTileItem Back(Track.Min, Size, FLinearColor(1.f, 1.f, 1.f, 0.25f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	const FLinearColor On = bEnabled ? FLinearColor(0.95f, 0.6f, 0.12f, 0.95f) : FLinearColor(0.5f, 0.5f, 0.5f, 0.7f);
	FCanvasTileItem Fill(Track.Min, FVector2D(Size.X * FMath::Clamp(Value, 0.f, 1.f), Size.Y), On);
	Fill.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Fill);
	// Knob: a big circle easy to grab with a thumb.
	Circle(FVector2D(Track.Min.X + Size.X * FMath::Clamp(Value, 0.f, 1.f), Track.GetCenter().Y), 30.f * UIScale, bEnabled ? FLinearColor::White : FLinearColor(0.7f, 0.7f, 0.7f, 1.f));
}

void AFPSHUD::DrawSettings()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FGameSettings& S = FGameSettings::Get();
	Text(TEXT("SETTINGS"), FVector2D(W * 0.5f, H * 0.12f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
	const float LabelX = W * 0.5f - 640.f * UIScale;
	const FVector2D ToggleSize(190.f * UIScale, 104.f * UIScale);
	const float TrackX0 = W * 0.5f - 120.f * UIScale, TrackX1 = W * 0.5f + 430.f * UIScale;
	const float TrackH = 22.f * UIScale;
	auto Row = [&](float Y, const TCHAR* Label, ESlider Which, float Value, const FString& ValueText, bool bEnabled, EMenuButton Toggle, bool bOn)
	{
		Text(Label, FVector2D(LabelX, Y - 26.f * UIScale), 1.5f, White, false);
		if (Toggle != EMenuButton::None)
		{
			const FVector2D P(W * 0.5f - 360.f * UIScale, Y - ToggleSize.Y * 0.5f);
			const FBox2D R(P, P + ToggleSize);
			Button(R, bOn ? TEXT("ON") : TEXT("OFF"), bOn);
			MenuButtons.Add({ R, Toggle });
		}
		const FBox2D Track(FVector2D(TrackX0, Y - TrackH * 0.5f), FVector2D(TrackX1, Y + TrackH * 0.5f));
		SliderTracks[int32(Which)] = Track;
		Slider(Track, Value, bEnabled);
		Text(ValueText, FVector2D(TrackX1 + 110.f * UIScale, Y), 1.5f, bEnabled ? White : FLinearColor(0.7f, 0.7f, 0.7f, 1.f));
	};
	Row(H * 0.3f, TEXT("SOUNDS"), ESlider::Sound, S.SoundVolume, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S.SoundVolume * 100.f)), S.bSounds, EMenuButton::SoundToggle, S.bSounds);
	Row(H * 0.45f, TEXT("MUSIC"), ESlider::Music, S.MusicVolume, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S.MusicVolume * 100.f)), S.bMusic, EMenuButton::MusicToggle, S.bMusic);
	Row(H * 0.6f, TEXT("SENSITIVITY"), ESlider::Sensitivity, S.SensitivityToSlider(), S.SensitivityLabel(), true, EMenuButton::None, true);

	const FVector2D Size(620.f * UIScale, 112.f * UIScale);
	const FVector2D Pos(W * 0.5f - Size.X * 0.5f, H * 0.74f);
	const FBox2D BackRect(Pos, Pos + Size);
	Button(BackRect, TEXT("BACK"), true);
	MenuButtons.Add({ BackRect, EMenuButton::Back });
	NewGameRect = BackRect;
}

bool AFPSHUD::DragSlider(const FVector2D& ScreenPos)
{
	if (!bMenuVisible || !bSettingsOpen)
	{
		return false;
	}
	FGameSettings& S = FGameSettings::Get();
	for (int32 i = 0; i < int32(ESlider::Count); ++i)
	{
		const FBox2D& T = SliderTracks[i];
		if (!T.bIsValid)
		{
			continue;
		}
		// Generous grab area: the whole row height round the thin track, and a bit past the ends.
		const FBox2D Grab(T.Min - FVector2D(40.f, 60.f) * UIScale, T.Max + FVector2D(40.f, 60.f) * UIScale);
		if (!Grab.IsInsideOrOn(ScreenPos))
		{
			continue;
		}
		const float V = FMath::Clamp((ScreenPos.X - T.Min.X) / FMath::Max(T.GetSize().X, 1.f), 0.f, 1.f);
		switch (ESlider(i))
		{
		case ESlider::Sound: S.SoundVolume = V; break;
		case ESlider::Music: S.MusicVolume = V; break;
		default: S.SetSensitivityFromSlider(V); break;
		}
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->ApplyMusicVolume();
		}
		return true;
	}
	return false;
}

bool AFPSHUD::IsPauseButtonAt(const FVector2D& ScreenPos) const
{
	// A little bigger than drawn, so a thumb in the corner always gets it.
	return PauseRect.bIsValid && PauseRect.ExpandBy(20.f * UIScale).IsInsideOrOn(ScreenPos);
}

FVector2D AFPSHUD::GetPrimaryButtonCenter() const
{
	return NewGameRect.GetCenter();
}

EMenuButton AFPSHUD::MenuButtonAt(const FVector2D& ScreenPos) const
{
	if (!bMenuVisible)
	{
		return EMenuButton::None;
	}
	for (const TPair<FBox2D, EMenuButton>& B : MenuButtons)
	{
		if (B.Key.IsInsideOrOn(ScreenPos))
		{
			return B.Value;
		}
	}
	return EMenuButton::None;
}
