#include "UI/FPSHUD.h"
#include "Game/SurvivalRules.h"
#include "Enemy/EnemyBase.h"
#include "World/LakeWorld.h"

#include "Ally/AllyFighter.h"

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
#include "Player/Explosives.h"
#include "Game/Shop.h"
#include "Game/DayCycle.h"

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

void AFPSHUD::OutlinedText(const FString& S, const FVector2D& Pos, float Scale, const FLinearColor& Color, const FLinearColor& Outline)
{
	UFont* Font = GEngine->GetLargeFont();
	FCanvasTextItem Item(Pos, FText::FromString(S), Font, Color);
	Item.Scale = FVector2D(Scale * UIScale * 2.2f);
	Item.bCentreX = true;
	Item.bCentreY = true;
	Item.bOutlined = true;
	Item.OutlineColor = Outline;
	Canvas->DrawItem(Item);
}

void AFPSHUD::Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness)
{
	FCanvasLineItem L(A, B);
	L.SetColor(Color);
	L.LineThickness = Thickness;
	Canvas->DrawItem(L);
}

void AFPSHUD::AddButton(const FBox2D& Rect, const FString& Label, EMenuButton Which, int32 Index, bool bPrimary, bool bEnabled, float TextScale)
{
	Button(Rect, Label, bPrimary, bEnabled, TextScale);
	if (bEnabled)
	{
		MenuButtons.Add({ Rect, Which, Index });
	}
}

void AFPSHUD::SetScreen(EMenuScreen InScreen)
{
	if (InScreen != Screen && (InScreen == EMenuScreen::Save || InScreen == EMenuScreen::Codes))
	{
		Typed.Reset();
		bShift = InScreen == EMenuScreen::Save; // names start with a capital; codes are typed in lower case
	}
	Screen = InScreen;
}

void AFPSHUD::TypeChar(TCHAR Ch)
{
	if (Typed.Len() >= 24)
	{
		return;
	}
	Typed.AppendChar(bShift ? FChar::ToUpper(Ch) : FChar::ToLower(Ch));
	if (Screen == EMenuScreen::Save && bShift && FChar::IsAlpha(Ch))
	{
		bShift = false; // like a phone keyboard: one capital, then small letters
	}
}

void AFPSHUD::TypeRaw(TCHAR Ch)
{
	if (Typed.Len() < 24)
	{
		Typed.AppendChar(Ch);
	}
}

void AFPSHUD::Backspace()
{
	if (!Typed.IsEmpty())
	{
		Typed.LeftChopInline(1);
	}
}

void AFPSHUD::SetNotice(const FString& InText, bool bGood)
{
	Notice = InText;
	bNoticeGood = bGood;
	NoticeTime = FPlatformTime::Seconds();
}

void AFPSHUD::DrawNotice(float Y)
{
	const double Age = FPlatformTime::Seconds() - NoticeTime;
	if (Notice.IsEmpty() || Age > 4.0)
	{
		return;
	}
	const float A = FMath::Clamp(float(4.0 - Age), 0.f, 1.f);
	Text(Notice, FVector2D(Canvas->ClipX * 0.5f, Y), 1.3f, bNoticeGood ? FLinearColor(0.5f, 1.f, 0.45f, A) : FLinearColor(1.f, 0.4f, 0.3f, A));
}

void AFPSHUD::Button(const FBox2D& Rect, const FString& Label, bool bPrimary, bool bEnabled, float TextScale)
{
	const FLinearColor Fill = !bEnabled ? FLinearColor(0.1f, 0.1f, 0.1f, 0.45f) : bPrimary ? FLinearColor(0.85f, 0.55f, 0.1f, 0.9f) : FLinearColor(0.1f, 0.12f, 0.1f, 0.75f);
	FCanvasTileItem Tile(Rect.Min, Rect.GetSize(), Fill);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
	FCanvasBoxItem Border(Rect.Min, Rect.GetSize());
	Border.SetColor(FLinearColor(1.f, 1.f, 1.f, bEnabled ? 0.8f : 0.3f));
	Border.LineThickness = 3.f;
	Canvas->DrawItem(Border);
	Text(Label, Rect.GetCenter(), TextScale, bEnabled ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f, 0.8f));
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
		Screen = EMenuScreen::None;
	}
	MenuButtons.Reset();
	PauseRect = FBox2D(ForceInit);

	// The game HUD under the menus, except where a menu needs the whole screen (paused, sub-screens).
	const bool bMenuCovers = bMenuVisible && (GM->IsPaused() || Screen != EMenuScreen::None);
	if (GM && GM->GetMatchState() != ELakeMatchState::Menu && !bMenuCovers)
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
	DrawBuildInfo(bMenuVisible && Screen == EMenuScreen::None && GM && GM->GetMatchState() == ELakeMatchState::Menu);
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

	if (bMenuVisible && !bInMenu)
	{
		return; // sub-menus need the space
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
	if (C->IsDead() || (GM && GM->IsDefeat()))
	{
		const bool bDefeat = GM && GM->IsDefeat() && !C->IsDead();
		Text(bDefeat ? TEXT("DEFEAT") : TEXT("YOU DIED"), FVector2D(W * 0.5f, H * 0.2f), 3.f, FLinearColor(0.9f, 0.1f, 0.05f));
		if (GM)
		{
			const FString Why = bDefeat ? FString::Printf(TEXT("%d creatures were still alive when the level ended"), GM->GetDefeatLeft())
				: FString::Printf(TEXT("Level %d   -   creatures defeated: %d"), GM->GetDayClock().Day, GM->GetKills());
			Text(Why, FVector2D(W * 0.5f, H * 0.3f), 1.3f, White);
		}
		if (GM && GM->IsSurvival() && GM->IsNewHighscore())
	{
		OutlinedText(FString::Printf(TEXT("NEW HIGHSCORE: %d KILLS!"), GM->GetKills()), FVector2D(W * 0.5f, H * 0.36f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
	}
	if (C->IsDead() && C->WasEatenByCrocodile())
		{
			Text(TEXT("Eaten by a crocodile"), FVector2D(W * 0.5f, H * 0.36f), 1.3f, FLinearColor(0.55f, 0.85f, 0.3f));
		}
		return;
	}
	if (GM && GM->GetMatchState() == ELakeMatchState::DayEnd)
	{
		return; // the end-of-day menu covers it
	}

	// The ally: a green health bar (and "ALLY") over his head while he is on screen.
	if (const AAllyFighter* Ally = AAllyFighter::Find(GetWorld()); Ally && !C->IsScoped())
	{
		const FVector Head = Ally->GetHeadLocation();
		const FVector OnScreen = Project(Head);
		const float Dist = FVector::Dist(Head, C->GetActorLocation());
		if (OnScreen.Z > 0.f && Dist < 6000.f && OnScreen.X > 0.f && OnScreen.X < W && OnScreen.Y > 0.f && OnScreen.Y < H)
		{
			const FVector2D BarSize(120.f * UIScale, 12.f * UIScale);
			const FVector2D BarPos(OnScreen.X - BarSize.X * 0.5f, OnScreen.Y - BarSize.Y);
			FCanvasTileItem Back(BarPos, BarSize, FLinearColor(0.f, 0.f, 0.f, 0.55f));
			Back.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Back);
			const float Frac = Ally->GetHealth() / Ally->GetMaxHealth();
			FCanvasTileItem Fill(BarPos, FVector2D(BarSize.X * Frac, BarSize.Y), FLinearColor(0.15f, 1.f, 0.25f, 1.f));
			Canvas->DrawItem(Fill);
			Text(FString::Printf(TEXT("ALLY %d"), FMath::CeilToInt(Ally->GetHealth())), FVector2D(OnScreen.X, BarPos.Y - 18.f * UIScale), 0.6f, FLinearColor(0.15f, 1.f, 0.25f, 1.f));
		}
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

	// "+100 €" rising over each creature just killed.
	if (const ALakeGameMode* KillGM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		for (const Rewards::FKillPopup& Popup : KillGM->GetKillPopups())
		{
			const FVector S = Canvas->Project(Popup.Where + FVector(0, 0, Popup.Rise()));
			if (S.Z <= 0.f)
			{
				continue; // behind the camera
			}
			OutlinedText(Popup.Label(), FVector2D(S.X, S.Y), 1.f, FLinearColor(1.f, 0.85f, 0.1f, Popup.Alpha()), FLinearColor(0.f, 0.f, 0.f, 0.8f * Popup.Alpha()));
		}
	}

	// Crosshair + hit marker (twice the original size, easy to see on a phone).
	const float Gap = 14.f * UIScale, Len = 24.f * UIScale;
	const FVector2D Dirs[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	// Friendly fire warning: green while the crosshair is on a creature that isn't an enemy.
	const FLinearColor CrossCol = C->IsAimingAtFriendly() ? FLinearColor(0.15f, 1.f, 0.25f, 1.f) : White;
	for (const FVector2D& D : Dirs)
	{
		if (C->IsScoped())
		{
			break; // the scope has its own cross-hairs
		}
		FCanvasLineItem L(Mid + D * Gap, Mid + D * (Gap + Len));
		L.SetColor(CrossCol);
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

	DrawDamageArrows(C, Mid);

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
	// Ammo: magazine / bullets left besides it; thrown things and rockets just count what is left.
	const bool bCount = Arsenal.GetSpec().IsProjectile();
	const FString Ammo = R.IsMelee() ? FString()
		: R.IsEmpty() ? FString(TEXT("  EMPTY"))
		: R.IsReloading() && !bCount ? FString(TEXT("  RELOADING"))
		: bCount ? FString::Printf(TEXT("  x%d"), R.TotalAmmo())
		: FString::Printf(TEXT("  %d / %d"), R.Ammo, R.Reserve);
	const bool bLow = !R.IsMelee() && (R.IsEmpty() || (!bCount && R.Ammo <= R.MagazineSize / 3));
	Text(FString(Arsenal.GetSpec().Name) + Ammo, FVector2D(W - 270.f * UIScale, 55.f * UIScale), 1.2f, bLow ? Accent : White);
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const bool bCur = Arsenal.GetSlot() == i;
		const FVector2D P(W - (510.f - i * 120.f) * UIScale, 110.f * UIScale);
		FCanvasTileItem Slot(P, FVector2D(110.f, 34.f) * UIScale, bCur ? FLinearColor(0.85f, 0.55f, 0.1f, 0.75f) : FLinearColor(0.f, 0.f, 0.f, 0.4f));
		Slot.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Slot);
		Text(FString::Printf(TEXT("%d %s"), i + 1, FWeaponSpec::Get(Arsenal.GetWeaponInSlot(i)).Name).Left(11), P + FVector2D(55.f, 17.f) * UIScale, 0.55f, bCur ? FLinearColor::White : White);
	}

	if (GM)
	{
		DrawDayInfo(GM);
		// Money (top right, under the weapon slots): 100 EUR per creature.
		Text(FString::Printf(TEXT("%d \u20AC"), GM->GetEuros()), FVector2D(W - 270.f * UIScale, 180.f * UIScale), 1.4f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		Text(FString::Printf(TEXT("Creatures: %d    Defeated: %d"), GM->GetAliveEnemies(), GM->GetKills()), FVector2D(W - 270.f * UIScale, 232.f * UIScale), 0.75f, White);
		if (GM->IsSurvival())
		{
			DrawMinimap(GM, C);
		}
	}
	// Code effects running (under the energy bar).
	{
		float Y = 160.f * UIScale;
		const FLinearColor CodeCol(1.f, 0.85f, 0.2f, 0.95f);
		if (C->IsInvincible())
		{
			Text(FString::Printf(TEXT("INVINCIBLE %s"), *FDayClock::Format(C->GetInvincibleLeft())), FVector2D(150.f * UIScale, Y), 0.85f, CodeCol, false);
			Y += 40.f * UIScale;
		}
		if (C->GetHealthBonusLeft() > 0.f)
		{
			Text(FString::Printf(TEXT("+%.0f HEALTH %s"), C->GetMaxHealth() - C->GetBaseMaxHealth(), *FDayClock::Format(C->GetHealthBonusLeft())), FVector2D(150.f * UIScale, Y), 0.85f, CodeCol, false);
		}
	}
	if (const AWeaponPickup* Pickup = C->GetPickupInReach())
	{
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
		if (!PC || !PC->UsesTouchUI())
		{
			Text(FString::Printf(TEXT("E: TAKE %s"), FWeaponSpec::Get(Pickup->GetWeapon()).Name), FVector2D(W * 0.5f, H * 0.66f), 1.4f, Accent);
		}
	}
	if (const int32 Charges = AExplosive::CountC4(GetWorld()))
	{
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
		if (!PC || !PC->UsesTouchUI())
		{
			Text(FString::Printf(TEXT("F: DETONATE %d C4"), Charges), FVector2D(W * 0.5f, H * 0.74f), 1.2f, FLinearColor(1.f, 0.3f, 0.2f, 1.f));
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

	// DETONATE while C4 charges are lying around.
	if (T.IsDetonateAvailable())
	{
		const bool bDown = T.HasRole(FTouchControls::ERole::Detonate);
		Circle(T.DetonateCenter(), T.SmallButtonRadius(), FLinearColor(0.85f, 0.08f, 0.05f, bDown ? 0.85f : 0.6f));
		Ring(T.DetonateCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.7f));
		Text(TEXT("DETONATE"), T.DetonateCenter(), 0.6f, FLinearColor::White);
	}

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
	const ELakeMatchState State = GM ? GM->GetMatchState() : ELakeMatchState::Menu;
	const bool bDead = State == ELakeMatchState::Dead;
	const bool bDayEnd = State == ELakeMatchState::DayEnd;
	const bool bPaused = GM && GM->IsPaused();

	FCanvasTileItem Dim(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, bDead || bPaused || bDayEnd || Screen != EMenuScreen::None ? 0.6f : 0.25f));
	Dim.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Dim);
	switch (Screen)
	{
	case EMenuScreen::Settings: DrawSettings(); return;
	case EMenuScreen::Shop: DrawShop(); return;
	case EMenuScreen::Load: DrawLoad(); return;
	case EMenuScreen::Save:
		DrawTextEntry(FString::Printf(TEXT("SAVE GAME  -  LEVEL %d"), GM ? (bDayEnd ? GM->GetDayClock().Day + 1 : GM->GetDayClock().Day) : 1),
			TEXT("Type a name for this save"));
		return;
	case EMenuScreen::Codes:
		DrawTextEntry(TEXT("CODES"), TEXT("Type a code"));
		return;
	default:
		break;
	}

	// Buttons: >= 96 px tall at 1080p for thumbs.
	auto Column = [&](float Top, float Height, std::initializer_list<TPair<EMenuButton, const TCHAR*>> Items)
	{
		const FVector2D Size(620.f * UIScale, Height * UIScale);
		const float Gap = 14.f * UIScale;
		float Y = Top;
		bool bFirst = true;
		for (const TPair<EMenuButton, const TCHAR*>& It : Items)
		{
			const FVector2D Pos(W * 0.5f - Size.X * 0.5f, Y);
			const FBox2D R(Pos, Pos + Size);
			AddButton(R, It.Value, It.Key, 0, bFirst);
			if (bFirst)
			{
				NewGameRect = R;
			}
			bFirst = false;
			Y += Size.Y + Gap;
		}
	};
	if (bPaused)
	{
		Text(TEXT("PAUSED"), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
		Column(H * 0.19f, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Save, TEXT("SAVE") }, { EMenuButton::Load, TEXT("LOAD") },
			{ EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Settings, TEXT("SETTINGS") }, { EMenuButton::Exit, TEXT("EXIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd)
	{
		const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
		Text(FString::Printf(TEXT("LEVEL %d BEATEN"), GM->GetDayClock().Day), FVector2D(W * 0.5f, H * 0.08f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
		if (GM->IsNewHighscore())
		{
			OutlinedText(TEXT("NEW HIGHSCORE!"), FVector2D(W * 0.82f, H * 0.08f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
		}
		Text(FString::Printf(TEXT("%d \u20AC     -     %d health     -     %d creatures defeated"), GM->GetEuros(), C ? FMath::CeilToInt(C->GetHealth()) : 0, GM->GetKills()),
			FVector2D(W * 0.5f, H * 0.16f), 1.1f, White);
		Column(H * 0.22f, 96.f, { { EMenuButton::NextDay, TEXT("NEXT LEVEL") }, { EMenuButton::Shop, TEXT("SHOP") }, { EMenuButton::Save, TEXT("SAVE") },
			{ EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Exit, TEXT("EXIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && GM->IsSurvival())
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("PLAY AGAIN") }, { EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Exit, TEXT("MAIN MENU") },
			{ EMenuButton::Quit, TEXT("QUIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead)
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("NEW GAME") }, { EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Settings, TEXT("SETTINGS") },
			{ EMenuButton::Quit, TEXT("QUIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	Text(TEXT("THE LAKE"), FVector2D(W * 0.5f, H * 0.08f), 4.f, FLinearColor(0.95f, 0.92f, 0.8f));
	// The highscore in big letters (highest level beaten, recorded only when a level is beaten).
	const FHighscore Best = GM ? GM->GetHighscore() : FHighscore();
	OutlinedText(Best.IsSet() ? FString::Printf(TEXT("HIGHSCORE: LEVEL %d"), Best.Level) : FString(TEXT("HIGHSCORE: -")),
		FVector2D(W * 0.5f, H * 0.17f), 1.9f, FLinearColor(1.f, 0.85f, 0.15f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
	Text(FString::Printf(TEXT("%s%sSURVIVAL BEST: %d kills"), Best.IsSet() ? *FString::Printf(TEXT("%d creatures defeated"), Best.Kills) : TEXT(""),
			Best.IsSet() ? TEXT("     -     ") : TEXT(""), GM ? GM->GetSurvivalBest() : 0),
		FVector2D(W * 0.5f, H * 0.235f), 1.f, White);
	Column(H * 0.27f, 96.f, { { EMenuButton::NewGame, TEXT("NEW GAME") }, { EMenuButton::Survival, TEXT("SURVIVAL") }, { EMenuButton::Load, TEXT("LOAD") },
		{ EMenuButton::Settings, TEXT("SETTINGS") }, { EMenuButton::Quit, TEXT("QUIT") } });
	DrawNotice(H * 0.92f);
	// How much space the game takes on the phone: red, twice the size of the newest-feature line (1.5),
	// in the free space left of the buttons.
	const FString Size = FBuildInfo::FormatSize(FBuildInfo::InstallSizeBytes());
	if (!Size.IsEmpty())
	{
		const float X = (W * 0.5f - 310.f * UIScale) * 0.5f;
		Text(Size, FVector2D(X, H * 0.5f), 3.f, FLinearColor(1.f, 0.12f, 0.08f, 1.f));
		Text(TEXT("space on phone"), FVector2D(X, H * 0.5f + 95.f * UIScale), 0.8f, White);
	}
	// The cheat codes (typed in CODES, in the pause / day-end menu), white with a thin red outline, right of the
	// buttons: each code twice as big as before, its explanation under it in the same size.
	struct FCodeLine { const TCHAR* Code; const TCHAR* What; };
	static const FCodeLine CodeLines[] = {
		{ TEXT("invincibility10"), TEXT("invincible 10 min (again = off)") },
		{ TEXT("skipTime5"), TEXT("level clock jumps 5 min ahead") },
		{ TEXT("skipTime8"), TEXT("level clock jumps 8 min ahead") },
		{ TEXT("addHealth10<N>"), TEXT("+N health for 10 min") },
		{ TEXT("moneyadd10000"), TEXT("+10000 \u20AC") },
		{ TEXT("skipLevel<N>"), TEXT("jump N levels ahead") },
	};
	const float CodesX = W - (W * 0.5f - 310.f * UIScale) * 0.5f;
	const FLinearColor CodeOutline(0.85f, 0.05f, 0.03f, 0.9f);
	const float CodeScale = 0.9f, LineH = 46.f * UIScale;
	float CodeY = H * 0.17f;
	OutlinedText(TEXT("CODES"), FVector2D(CodesX, CodeY), 1.2f, FLinearColor::White, CodeOutline);
	CodeY += LineH * 1.4f;
	for (const FCodeLine& L : CodeLines)
	{
		OutlinedText(L.Code, FVector2D(CodesX, CodeY), CodeScale, FLinearColor::White, CodeOutline);
		OutlinedText(L.What, FVector2D(CodesX, CodeY + LineH), CodeScale, FLinearColor::White, CodeOutline);
		CodeY += LineH * 2.2f;
	}
}

void AFPSHUD::DrawShop()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
	if (!GM || !C)
	{
		return;
	}
	const FArsenal& Arsenal = C->GetArsenal();
	const float S = UIScale;
	const float X0 = W * 0.5f - 840.f * S, X1 = W * 0.5f + 840.f * S;
	Text(TEXT("SHOP"), FVector2D(W * 0.5f, H * 0.06f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(FString::Printf(TEXT("%d \u20AC"), GM->GetEuros()), FVector2D(X1 - 160.f * S, H * 0.06f), 1.8f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));

	// Tabs.
	const TCHAR* Tabs[] = { TEXT("UPGRADE"), TEXT("SELL"), TEXT("BUY") };
	for (int32 t = 0; t < 3; ++t)
	{
		const FVector2D P(W * 0.5f - 570.f * S + t * 390.f * S, H * 0.12f);
		AddButton(FBox2D(P, P + FVector2D(360.f, 96.f) * S), Tabs[t], EMenuButton::ShopTab, t, int32(ShopTab) == t);
	}
	ShopSlot = FMath::Clamp(ShopSlot, 0, FArsenal::MaxWeapons - 1);
	if (ShopTab != EShopTab::Buy)
	{
		// The 4 carried weapons: pick one.
		const float SlotW = 400.f * S, Gap = 26.f * S;
		for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
		{
			const FVector2D P(X0 + i * (SlotW + Gap) + 25.f * S, H * 0.25f);
			const EWeapon Wp = Arsenal.GetWeaponInSlot(i);
			AddButton(FBox2D(P, P + FVector2D(SlotW, 96.f * S)), Wp == NoWeapon ? FString(TEXT("(empty)")) : FString(FWeaponSpec::Get(Wp).Name),
				EMenuButton::ShopSlot, i, ShopSlot == i, true, 1.2f);
		}
	}
	const EWeapon Sel = Arsenal.GetWeaponInSlot(ShopSlot);
	const float RowH = 96.f * S, RowGap = 16.f * S;
	if (ShopTab == EShopTab::Upgrade)
	{
		if (Sel == NoWeapon)
		{
			Text(TEXT("Empty slot"), FVector2D(W * 0.5f, H * 0.5f), 1.4f, White);
		}
		const FWeaponUpgrades& Levels = Arsenal.GetUpgrades(Sel);
		float Y = H * 0.37f;
		for (int32 u = 0; u < int32(EUpgrade::Count) && Sel != NoWeapon; ++u)
		{
			const EUpgrade Up = EUpgrade(u);
			const bool bHas = Shop::HasUpgrade(Sel, Up);
			const int32 Level = Levels.Get(Up);
			const bool bCapped = Up == EUpgrade::ReloadSpeed || Up == EUpgrade::FireRate;
			const FLinearColor Col = bHas ? White : FLinearColor(0.6f, 0.6f, 0.6f, 0.7f);
			Text(Shop::UpgradeName(Sel, Up), FVector2D(X0 + 30.f * S, Y + RowH * 0.5f - 24.f * S), 1.3f, Col, false);
			Text(bHas ? Shop::UpgradeValueText(Sel, Up, Levels) : FString(TEXT("-")), FVector2D(W * 0.5f - 80.f * S, Y + RowH * 0.5f), 1.3f, Col);
			Text(bHas ? (bCapped ? FString::Printf(TEXT("Lv %d / %d"), Level, Shop::MaxCappedLevel) : FString::Printf(TEXT("Lv %d"), Level)) : FString(),
				FVector2D(W * 0.5f + 210.f * S, Y + RowH * 0.5f), 1.1f, Col);
			const bool bMax = Shop::IsMaxed(Up, Level);
			const int32 Cost = Shop::UpgradeCost(Level);
			const FVector2D P(X1 - 470.f * S, Y);
			const FString Label = !bHas ? FString(TEXT("-")) : bMax ? FString(TEXT("MAX")) : FString::Printf(TEXT("UPGRADE  %d \u20AC"), Cost);
			AddButton(FBox2D(P, P + FVector2D(440.f * S, RowH)), Label, EMenuButton::ShopUpgrade, u, false, bHas && !bMax && GM->GetEuros() >= Cost, 1.2f);
			Y += RowH + RowGap;
		}
	}
	else if (ShopTab == EShopTab::Sell)
	{
		if (Sel == NoWeapon)
		{
			Text(TEXT("Empty slot"), FVector2D(W * 0.5f, H * 0.5f), 1.4f, White);
		}
		else
		{
			const int32 Price = Shop::SellPrice(Sel, Arsenal.GetUpgrades(Sel));
			Text(FString::Printf(TEXT("%s sells for %d \u20AC"), FWeaponSpec::Get(Sel).Name, Price), FVector2D(W * 0.5f, H * 0.45f), 1.6f, White);
			Text(TEXT("Half its price back, plus half of what its upgrades cost (the upgrades go with it)"), FVector2D(W * 0.5f, H * 0.52f), 0.9f,
				FLinearColor(0.8f, 0.8f, 0.8f, 0.9f));
			const FVector2D P(W * 0.5f - 300.f * S, H * 0.6f);
			const bool bCan = Arsenal.NumCarried() > 1;
			AddButton(FBox2D(P, P + FVector2D(600.f * S, 110.f * S)), bCan ? FString::Printf(TEXT("SELL  +%d \u20AC"), Price) : FString(TEXT("LAST WEAPON")),
				EMenuButton::ShopSell, ShopSlot, true, bCan);
		}
	}
	else
	{
		// Two columns; the rows get a little shorter when a column holds more than 5.
		const TArray<EWeapon>& List = Shop::BuyList();
		const bool bFree = Arsenal.FirstEmptySlot() != INDEX_NONE;
		const int32 PerColumn = FMath::Max(1, (List.Num() + 1) / 2);
		const float ColW = (X1 - X0) * 0.5f, BuyW = 330.f * S;
		const float Pitch = FMath::Min(RowH + RowGap * 1.4f, H * 0.52f / PerColumn);
		const float BuyH = FMath::Min(RowH, Pitch - 8.f * S);
		for (int32 i = 0; i < List.Num(); ++i)
		{
			const EWeapon Wp = List[i];
			const FWeaponSpec& Spec = FWeaponSpec::Get(Wp);
			const int32 Price = Shop::BuyPrice(Wp);
			const bool bHave = Arsenal.FindSlot(Wp) != INDEX_NONE;
			const float CX = X0 + (i / PerColumn) * ColW, Y = H * 0.25f + (i % PerColumn) * Pitch;
			Text(Spec.Name, FVector2D(CX + 20.f * S, Y + BuyH * 0.32f), 1.2f, White, false);
			FString Desc;
			if (Wp == EWeapon::Rocket)
			{
				Desc = FString::Printf(TEXT("%d rockets, %.0f damage each"), Spec.TotalAmmo, Spec.BlastDamage);
			}
			else if (Spec.IsThrown())
			{
				Desc = FString::Printf(TEXT("%d of them, %.0f damage, %.0f m blast"), Spec.TotalAmmo, Spec.BlastDamage, Spec.BlastRadiusCm / 100.f);
			}
			else if (Spec.IsMelee())
			{
				Desc = FString::Printf(TEXT("Melee, %.0f damage"), Spec.Damage);
			}
			else if (Wp == EWeapon::Laser)
			{
				Desc = FString::Printf(TEXT("Laser beam, %.0f damage"), Spec.Damage);
			}
			else if (Spec.bBuildsWall)
			{
				Desc = TEXT("Raises a brick wall where it hits");
			}
			else if (Spec.IsCone())
			{
				Desc = FString::Printf(TEXT("Zaps all in a cone, %.0f damage"), Spec.Damage);
			}
			else if (Spec.BlastRadiusCm > 0.f)
			{
				Desc = FString::Printf(TEXT("Explosive shots, %.0f damage"), Spec.BlastDamage);
			}
			else
			{
				Desc = FString::Printf(TEXT("%d bullets, %.0f damage%s"), Spec.TotalAmmo, Spec.Damage, Spec.Pellets > 1 ? TEXT(" per pellet") : TEXT(""));
			}
			Text(Desc, FVector2D(CX + 20.f * S, Y + BuyH * 0.78f), 0.75f, FLinearColor(0.8f, 0.8f, 0.8f, 0.9f), false);
			const FVector2D P(CX + ColW - BuyW - 20.f * S, Y);
			const FString Label = bHave ? FString::Printf(TEXT("REFILL %d \u20AC"), Price) : bFree ? FString::Printf(TEXT("BUY %d \u20AC"), Price) : FString(TEXT("NO SLOT"));
			AddButton(FBox2D(P, P + FVector2D(BuyW, BuyH)), Label, EMenuButton::ShopBuy, i, false, (bHave || bFree) && GM->GetEuros() >= Price, 1.05f);
		}
		if (!bFree)
		{
			Text(TEXT("All 4 slots are full: sell a weapon to make room"), FVector2D(W * 0.5f, H * 0.79f), 0.95f, Accent);
		}
		else if (GM->IsInStartShop())
		{
			Text(TEXT("The pistol and sniper rifle are free: they lie on the ground ahead of you"), FVector2D(W * 0.5f, H * 0.79f), 0.95f, Accent);
		}
	}
	DrawNotice(H * 0.83f);
	const FVector2D Size(560.f * S, 96.f * S);
	const FVector2D P(W * 0.5f - Size.X * 0.5f, H * 0.87f);
	AddButton(FBox2D(P, P + Size), GM->IsInStartShop() ? TEXT("START") : TEXT("BACK"), EMenuButton::Back, 0, true);
	NewGameRect = FBox2D(P, P + Size);
}

void AFPSHUD::DrawTextEntry(const FString& Title, const FString& Hint)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	Text(Title, FVector2D(W * 0.5f, H * 0.07f), 2.2f, FLinearColor(1.f, 0.85f, 0.35f));
	// The text being typed, with a blinking cursor.
	const FVector2D FieldPos(W * 0.5f - 700.f * S, H * 0.14f), FieldSize(1400.f * S, 100.f * S);
	FCanvasTileItem Field(FieldPos, FieldSize, FLinearColor(1.f, 1.f, 1.f, 0.92f));
	Field.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Field);
	const bool bBlink = FMath::Fmod(float(FPlatformTime::Seconds()), 1.f) < 0.55f;
	if (Typed.IsEmpty())
	{
		Text(Hint, FieldPos + FieldSize * 0.5f, 1.2f, FLinearColor(0.45f, 0.45f, 0.45f, 1.f));
	}
	else
	{
		OutlinedText(Typed + (bBlink ? TEXT("|") : TEXT(" ")), FieldPos + FieldSize * 0.5f, 1.6f, FLinearColor(0.05f, 0.05f, 0.05f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.f));
	}

	// On-screen keyboard (the real keyboard works too).
	const TCHAR* Rows[] = { TEXT("1234567890"), TEXT("qwertyuiop"), TEXT("asdfghjkl"), TEXT("zxcvbnm") };
	const float KeyW = 150.f * S, KeyH = 100.f * S, Gap = 10.f * S;
	float Y = H * 0.27f;
	for (int32 r = 0; r < 4; ++r)
	{
		const int32 N = FCString::Strlen(Rows[r]);
		float X = W * 0.5f - (N * KeyW + (N - 1) * Gap) * 0.5f;
		for (int32 k = 0; k < N; ++k)
		{
			const TCHAR Ch = Rows[r][k];
			const TCHAR Shown = bShift ? FChar::ToUpper(Ch) : Ch;
			AddButton(FBox2D(FVector2D(X, Y), FVector2D(X + KeyW, Y + KeyH)), FString::Chr(Shown), EMenuButton::Key, int32(Ch), false, true, 1.5f);
			X += KeyW + Gap;
		}
		Y += KeyH + Gap;
	}
	// Bottom row: shift, space, delete, OK, back.
	struct FWide { const TCHAR* Label; EMenuButton Button; int32 Index; float Width; bool bPrimary; };
	const FWide Bottom[] = {
		{ TEXT("SHIFT"), EMenuButton::KeyShift, 0, 230.f, bShift },
		{ TEXT("SPACE"), EMenuButton::Key, int32(TEXT(' ')), 440.f, false },
		{ TEXT("DELETE"), EMenuButton::KeyBackspace, 0, 260.f, false },
		{ TEXT("OK"), EMenuButton::KeyOk, 0, 230.f, true },
		{ TEXT("BACK"), EMenuButton::Back, 0, 230.f, false },
	};
	float Total = 0.f;
	for (const FWide& B : Bottom)
	{
		Total += B.Width * S + Gap;
	}
	float X = W * 0.5f - (Total - Gap) * 0.5f;
	for (const FWide& B : Bottom)
	{
		const FBox2D R(FVector2D(X, Y), FVector2D(X + B.Width * S, Y + KeyH));
		AddButton(R, B.Label, B.Button, B.Index, B.bPrimary, true, 1.2f);
		if (B.Button == EMenuButton::KeyOk)
		{
			NewGameRect = R;
		}
		X += B.Width * S + Gap;
	}
	DrawNotice(Y + KeyH + 50.f * S);
}

void AFPSHUD::DrawLoad()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	Text(TEXT("LOAD GAME"), FVector2D(W * 0.5f, H * 0.07f), 2.4f, FLinearColor(1.f, 0.85f, 0.35f));
	const TArray<FLakeSaveEntry> Saves = GM ? GM->GetSaves() : TArray<FLakeSaveEntry>();
	if (Saves.Num() == 0)
	{
		Text(TEXT("No saved games yet"), FVector2D(W * 0.5f, H * 0.4f), 1.4f, White);
	}
	float Y = H * 0.15f;
	for (int32 i = 0; i < Saves.Num() && i < ULakeSaveGame::MaxEntries; ++i)
	{
		const FVector2D P(W * 0.5f - 800.f * S, Y);
		AddButton(FBox2D(P, P + FVector2D(1600.f * S, 96.f * S)), Saves[i].Describe(), EMenuButton::LoadEntry, i, i == 0, true, 1.15f);
		Y += 108.f * S;
	}
	DrawNotice(H * 0.82f);
	const FVector2D Size(560.f * S, 96.f * S);
	const FVector2D P(W * 0.5f - Size.X * 0.5f, H * 0.87f);
	AddButton(FBox2D(P, P + Size), TEXT("BACK"), EMenuButton::Back, 0, Saves.Num() == 0);
	NewGameRect = FBox2D(P, P + Size);
}

void AFPSHUD::DrawDayInfo(const ALakeGameMode* GM)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FDayClock& Day = GM->GetDayClock();
	// "Day 1" in big black letters at the top, the 10-minute countdown under it.
	OutlinedText(FString::Printf(TEXT("Level %d"), Day.Day), FVector2D(W * 0.5f, 50.f * UIScale), 2.4f, FLinearColor(0.f, 0.f, 0.f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.55f));
	if (GM->IsSurvival())
	{
		// No clock: the kills so far (the survival highscore) instead.
		OutlinedText(FString::Printf(TEXT("KILLS: %d"), GM->GetKills()), FVector2D(W * 0.5f, 122.f * UIScale), 1.7f, FLinearColor(1.f, 0.85f, 0.15f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		if (GM->IsWaveCleared())
		{
			Text(SurvivalRules::ShopAfter(Day.Day) ? FString::Printf(TEXT("LEVEL %d CLEARED - SHOP!"), Day.Day) : FString::Printf(TEXT("LEVEL %d CLEARED"), Day.Day),
				FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
		return;
	}
	const bool bFinal = Day.IsFinalPhase();
	Text(FDayClock::Format(Day.TimeLeft), FVector2D(W * 0.5f, 118.f * UIScale), 1.6f, bFinal ? FLinearColor(1.f, 0.3f, 0.2f, 1.f) : White);
	if (bFinal && GM->GetMatchState() == ELakeMatchState::Playing)
	{
		const int32 Left = GM->GetAliveEnemies();
		if (Left > 0)
		{
			const float Pulse = 0.75f + 0.25f * FMath::Sin(float(FPlatformTime::Seconds()) * 6.f);
			Text(FString::Printf(TEXT("Kill all %d remaining %s in %s"), Left, Left == 1 ? TEXT("enemy") : TEXT("enemies"), *FDayClock::Format(Day.TimeLeft)),
				FVector2D(W * 0.5f, H * 0.24f), 1.7f, FLinearColor(1.f, 0.15f, 0.1f, Pulse));
		}
		else
		{
			Text(TEXT("ALL ENEMIES KILLED!"), FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
	}
}

void AFPSHUD::DrawDamageArrows(const AFPSCharacter* C, const FVector2D& Mid)
{
	// A red "\/" round the crosshair for every recent hit, on the side it came from (top = in front, right = right...),
	// its point towards the middle.
	const APlayerController* PC = PlayerOwner;
	if (!PC)
	{
		return;
	}
	const float ViewYaw = PC->GetControlRotation().Yaw;
	const float Radius = Canvas->ClipY * 0.2f;
	const float Size = 46.f * UIScale;
	for (const AFPSCharacter::FDamageArrow& A : C->GetDamageArrows())
	{
		const FVector To = A.From - C->GetActorLocation();
		const float Yaw = FMath::DegreesToRadians(FRotator::NormalizeAxis(To.Rotation().Yaw - ViewYaw));
		const FVector2D Out(FMath::Sin(Yaw), -FMath::Cos(Yaw)); // screen direction to the attacker
		const FVector2D Side(-Out.Y, Out.X);
		const FVector2D Tip = Mid + Out * Radius;
		const FLinearColor Red(1.f, 0.05f, 0.02f, FMath::Clamp(A.Fresh * 1.5f, 0.f, 1.f));
		const FVector2D L = Tip + Out * Size + Side * Size * 0.9f, R = Tip + Out * Size - Side * Size * 0.9f;
		Line(L, Tip, Red, 9.f * UIScale);
		Line(R, Tip, Red, 9.f * UIScale);
	}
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
			AddButton(R, bOn ? TEXT("ON") : TEXT("OFF"), Toggle, 0, bOn);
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
	AddButton(BackRect, TEXT("BACK"), EMenuButton::Back, 0, true);
	NewGameRect = BackRect;
}

bool AFPSHUD::DragSlider(const FVector2D& ScreenPos)
{
	if (!bMenuVisible || Screen != EMenuScreen::Settings)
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

EMenuButton AFPSHUD::MenuButtonAt(const FVector2D& ScreenPos, int32* OutIndex) const
{
	if (!bMenuVisible)
	{
		return EMenuButton::None;
	}
	for (const FMenuHit& B : MenuButtons)
	{
		if (B.Rect.IsInsideOrOn(ScreenPos))
		{
			if (OutIndex)
			{
				*OutIndex = B.Index;
			}
			return B.Button;
		}
	}
	return EMenuButton::None;
}

void AFPSHUD::DrawMinimap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !C)
	{
		return;
	}
	// Left side under the health / energy bars, clear of the touch stick at the bottom.
	const float Size = 300.f * UIScale;
	const FVector2D P(30.f * UIScale, 250.f * UIScale);
	const float Half = Lake->GetTerrain().ArenaHalf;
	auto ToMap = [&](const FVector& World)
	{
		const FVector2D M = FVector2D(World - Lake->GetActorLocation()) / 100.f;
		// North (+X) up, east (+Y) right, like looking down at the field.
		return P + FVector2D(0.5f + M.Y / (2.f * Half), 0.5f - M.X / (2.f * Half)) * Size;
	};
	FCanvasTileItem Back(P, FVector2D(Size, Size), FLinearColor(0.05f, 0.12f, 0.05f, 0.6f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	const FLinearColor Edge(1.f, 1.f, 1.f, 0.7f);
	Line(P, P + FVector2D(Size, 0.f), Edge, 2.f);
	Line(P + FVector2D(Size, 0.f), P + FVector2D(Size, Size), Edge, 2.f);
	Line(P + FVector2D(Size, Size), P + FVector2D(0.f, Size), Edge, 2.f);
	Line(P + FVector2D(0.f, Size), P, Edge, 2.f);
	// The creatures blink: shown for a moment every couple of seconds.
	if (SurvivalRules::EnemiesBlinkOn(GetWorld()->GetRealTimeSeconds()))
	{
		for (const AEnemyBase* E : GM->GetEnemies())
		{
			if (IsValid(E) && !E->IsDead())
			{
				Circle(ToMap(E->GetActorLocation()), 7.f * UIScale, FLinearColor(1.f, 0.12f, 0.08f, 1.f), 12);
			}
		}
	}
	// The player: always shown, with a line for where they look.
	const FVector2D Me = ToMap(C->GetActorLocation());
	const FVector Look = C->GetControlRotation().Vector();
	Line(Me, Me + FVector2D(Look.Y, -Look.X).GetSafeNormal() * 22.f * UIScale, FLinearColor(1.f, 1.f, 1.f, 1.f), 3.f);
	Circle(Me, 8.f * UIScale, FLinearColor(0.3f, 1.f, 0.35f, 1.f), 12);
}
