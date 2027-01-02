#include "UI/FPSHUD.h"
#include "Net/InternetPlay.h"
#include "Net/WifiPlay.h"
#include "Net/InternetRules.h"
#include "Player/Landmine.h"
#include "UI/PhoneKeyboard.h"
#include "Enemy/EnemyCreature.h"
#include "World/LabyrinthLayout.h"
#include "World/LabyrinthThemes.h"
#include "World/CastleLayout.h"
#include "World/CastleNav.h"
#include "World/RuinsLayout.h"
#include "World/BigCastleLayout.h"
#include "World/CastleSupply.h"
#include "World/GrandCastleLayout.h"
#include "Game/GameInfo.h"
#include "Game/SurvivalRules.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/LabyrinthRules.h"
#include "Game/SurvivalMaps.h"
#include "Game/UnlockRules.h"
#include "Game/DayLock.h"
#include "Engine/Texture2D.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyCreature.h"
#include "World/LakeWorld.h"

#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Player/AllySoldier.h"
#include "Player/AllyRules.h"
#include "Enemy/EnemyBase.h"
#include "World/LakeWorld.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Audio/CustomMusicPicker.h"
#include "Audio/GameAudio.h"
#include "Audio/MusicRules.h"
#include "Game/BuildInfo.h"
#include "Game/EnemyPointer.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/LakeGameState.h"
#include "Game/MultiRules.h"
#include "EngineUtils.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "Misc/App.h"
#include "RenderUtils.h"
#include "Game/LakeShotDirector.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"
#include "Player/WeaponPickup.h"
#include "Player/Explosives.h"
#include "Game/Shop.h"
#include "World/ShopRoom.h"
#include "World/ShopRoomRules.h"
#include "Game/DayCycle.h"

namespace
{
	const FLinearColor White(1.f, 1.f, 1.f, 0.9f);
	const FLinearColor Shadow(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor Accent(1.f, 0.78f, 0.25f, 1.f);

	/** The weapon's name for the little slot boxes (~9 letters fit). */
	const TCHAR* SlotName(EWeapon Weapon)
	{
		switch (Weapon)
		{
		case EWeapon::EndlessBlaster: return TEXT("BLASTER");
		case EWeapon::EndlessWallGun: return TEXT("WALL GUN");
		case EWeapon::EndlessSniper: return TEXT("SNIPER");
		case EWeapon::EndlessRifle: return TEXT("RIFLE");
		case EWeapon::DarkLaser: return TEXT("D. LASER");
		case EWeapon::DeathKnife: return TEXT("D. KNIFE");
		case EWeapon::Headhunter: return TEXT("HEADHUNT");
		case EWeapon::Thighs: return TEXT("CHICKEN");
		default: return FWeaponSpec::Get(Weapon).Name;
		}
	}
}

void AFPSHUD::Circle(const FVector2D& Center, float Radius, const FLinearColor& Color, int32 Sides)
{
	FCanvasNGonItem Item(Center, FVector2D(Radius, Radius), Sides, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AFPSHUD::Ring(const FVector2D& Center, float Radius, const FLinearColor& Color, float Thickness, int32 Sides)
{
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

void AFPSHUD::Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color)
{
	FCanvasTriangleItem T(A, B, C, GWhiteTexture);
	T.SetColor(Color);
	T.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(T);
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
	if (InScreen != Screen && (InScreen == EMenuScreen::Save || InScreen == EMenuScreen::Codes || InScreen == EMenuScreen::TestCount || InScreen == EMenuScreen::LabyrinthCode))
	{
		Typed.Reset();
		bShift = InScreen == EMenuScreen::Save; // names start with a capital; codes are typed in lower case
	}
	LabyrinthTaps.Taps = 0;
	LabyrinthPage = -1;
	Screen = InScreen;
}

void AFPSHUD::TypeChar(TCHAR Ch)
{
	if (Screen == EMenuScreen::TestCount)
	{
		if (FChar::IsDigit(Ch) && Typed.Len() < 4)
		{
			Typed.AppendChar(Ch);
		}
		return;
	}
	if (Typed.Len() >= MaxTyped || (Screen == EMenuScreen::JoinCode && (!FChar::IsDigit(Ch) || Typed.Len() >= InternetRules::CodeDigits)))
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
	if (Screen == EMenuScreen::TestCount)
	{
		if (FChar::IsDigit(Ch) && Typed.Len() < 4)
		{
			Typed.AppendChar(Ch);
		}
		return;
	}
	if (Screen == EMenuScreen::JoinCode)
	{
		TypeChar(Ch);
		return;
	}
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

void AFPSHUD::DrawNotice(float Y, float X)
{
	const double Age = FPlatformTime::Seconds() - NoticeTime;
	if (Notice.IsEmpty() || Age > 4.0)
	{
		return;
	}
	const float A = FMath::Clamp(float(4.0 - Age), 0.f, 1.f);
	Text(Notice, FVector2D(X < 0.f ? Canvas->ClipX * 0.5f : X, Y), 1.3f, bNoticeGood ? FLinearColor(0.5f, 1.f, 0.45f, A) : FLinearColor(1.f, 0.4f, 0.3f, A));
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

namespace
{
	/**
	 * Draws on the whole screen while alive. On phones with a camera cutout the engine shrinks and MOVES the HUD's canvas
	 * into the safe area (UCanvas::ApplySafeZoneTransform), but touches come in whole-screen pixels: every button was
	 * drawn beside the place that reacts, the crosshair beside the real aim, and the dark menu background left a strip
	 * uncovered. So that transform is undone here; what stands at the edges keeps clear of the cutout by SafeLeft / SafeRight.
	 */
	struct FFullScreenCanvas
	{
		FFullScreenCanvas(UCanvas& InCanvas, float& OutLeft, float& OutRight)
			: C(InCanvas), SizeX(C.SizeX), SizeY(C.SizeY), ClipX(C.ClipX), ClipY(C.ClipY)
		{
			OutLeft = OutRight = 0.f;
			bOn = C.Canvas && C.SceneView && (C.SafeZonePadX || C.SafeZonePadY || C.SafeZonePadEX || C.SafeZonePadEY);
			if (!bOn)
			{
				return;
			}
			const FIntRect View = C.SceneView->UnscaledViewRect;
			// (As a share of the screen: the padding may still be in pixels of the resolution before a change.)
			const float Scale = View.Width() / float(FMath::Max(C.CachedDisplayWidth, 1));
			OutLeft = C.SafeZonePadX * Scale;
			OutRight = C.SafeZonePadEX * Scale;
			C.Canvas->PushAbsoluteTransform(FTranslationMatrix(FVector(View.Min.X, View.Min.Y, 0.f)));
			C.SizeX = View.Width();
			C.SizeY = View.Height();
			C.ClipX = C.SizeX;
			C.ClipY = C.SizeY;
		}
		~FFullScreenCanvas()
		{
			if (bOn)
			{
				C.Canvas->PopTransform();
				C.SizeX = SizeX;
				C.SizeY = SizeY;
				C.ClipX = ClipX;
				C.ClipY = ClipY;
			}
		}
		UCanvas& C;
		const int32 SizeX, SizeY;
		const float ClipX, ClipY;
		bool bOn = false;
	};
}

void AFPSHUD::DrawHUD()
{
	Super::DrawHUD();
	FpsCounter.Tick(FApp::GetDeltaTime());
	if (!Canvas || ALakeShotDirector::IsHudHidden())
	{
		return;
	}
	const FFullScreenCanvas FullScreen(*Canvas, SafeLeft, SafeRight);
	UIScale = Canvas->ClipY / 1080.f;
	if (ALakeGameMode* StoreGM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		StoreGM->TickStore();
	}
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (const ALakeGameState* GS = ALakeGameState::Get(GetWorld()); !GM && GS && GS->bMulti)
	{
		// SURVIVAL MULTIPLAYER on the joined phone: no game mode here, the host's state comes in ALakeGameState.
		bMenuVisible = bClientMenu || GS->bGameOver || GS->bVictory || Screen != EMenuScreen::None;
		MenuButtons.Reset();
		PauseRect = FBox2D(ForceInit);
		if (!bClientMenu && Screen == EMenuScreen::None)
		{
			DrawGame();
		}
		if (bMenuVisible)
		{
			DrawMenu();
		}
		else
		{
			DrawTouchControls();
		}
		DrawBuildInfo(false);
		return;
	}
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
	else if (GM && (GM->GetMatchState() == ELakeMatchState::Playing || GM->IsPlanting()))
	{
		DrawTouchControls();
		if (const AFPSCharacter* Learner = GM->IsTutorial() ? Cast<AFPSCharacter>(GetOwningPawn()) : nullptr)
		{
			DrawTutorial(GM, Learner);
		}
	}
	DrawBuildInfo(bMenuVisible && Screen == EMenuScreen::None && GM && GM->GetMatchState() == ELakeMatchState::Menu);
}

void AFPSHUD::DrawBuildInfo(bool bInMenu)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FLinearColor Dim(1.f, 1.f, 1.f, 0.65f);
	if (DayLock::IsStoreBuild())
	{
		return; // players of the store version don't need the FPS, build and feature lines
	}

	// FPS (top-left, under the health bar). Green >= 50, yellow >= 30, red below.
	const float Fps = FpsCounter.Get();
	if (Fps > 0.f)
	{
		const FLinearColor FpsCol = Fps >= 50.f ? FLinearColor(0.5f, 1.f, 0.5f, 0.85f)
			: Fps >= 30.f ? FLinearColor(1.f, 0.85f, 0.3f, 0.85f) : FLinearColor(1.f, 0.35f, 0.25f, 0.9f);
		Text(FString::Printf(TEXT("%.0f FPS"), Fps), FVector2D(SafeLeft + 150.f * UIScale, 112.f * UIScale), 0.95f, FpsCol, false);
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

void AFPSHUD::DrawPauseButton()
{
	const FVector2D P(SafeLeft + 22.f * UIScale, 22.f * UIScale), S(104.f * UIScale, 104.f * UIScale);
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
	// A landmine under the feet: the whole view is fire for a moment.
	if (const float Blast = C->GetBlastFlash(); Blast > 0.f)
	{
		FCanvasTileItem Fire(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(1.f, 0.35f + 0.5f * Blast, 0.05f + 0.5f * Blast * Blast, 0.9f * Blast));
		Fire.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Fire);
	}
	const ALakeGameState* GS = ALakeGameState::Get(GetWorld());
	const bool bMultiGame = GM ? GM->IsMulti() : (GS && GS->bMulti);
	if (const ALakeWorld* Map = ALakeWorld::Find(GetWorld()); C->IsDead() && bMultiGame && GS && Map && MultiRules::HasOwnRules(Map->GetMultiMap()))
	{
		if (GM ? GM->GetMatchState() != ELakeMatchState::Playing : GS->bGameOver || GS->bVictory)
		{
			return; // (the end screen says it all)
		}
		Text(TEXT("YOU DIED"), FVector2D(W * 0.5f, H * 0.5f), 3.f, FLinearColor(0.9f, 0.1f, 0.05f));
		Text(!Map->IsLabyrinth() ? FString(TEXT("Your partner fights on: you come back at the next wave"))
			: FString::Printf(TEXT("You are back beside your partner in %d s, if they stay alive"), GS->ReturnIn), FVector2D(W * 0.5f, H * 0.6f), 1.2f, FLinearColor(0.6f, 0.85f, 1.f));
		DrawMultiInfo(GM, C);
		if (!bMenuVisible)
		{
			DrawPauseButton();
		}
		return;
	}
	if (C->IsDead())
	{
		Text(TEXT("YOU DIED"), FVector2D(W * 0.5f, H * 0.16f), 3.f, FLinearColor(0.9f, 0.1f, 0.05f));
		if (bMultiGame)
		{
			const bool bOver = GM ? GM->GetMatchState() == ELakeMatchState::Dead : (GS && GS->bGameOver);
			const int32 Level = GM ? GM->GetDayClock().Day : (GS ? GS->Level : 1);
			const int32 Kills = GM ? GM->GetKills() : (GS ? GS->Kills : 0);
			const int32 Best = GS ? GS->BestKills : 0;
			Text(FString::Printf(TEXT("Wave %d   -   kills together: %d   -   record: %d"), Level, Kills, FMath::Max(Best, Kills)), FVector2D(W * 0.5f, H * 0.25f), 1.3f, White);
			Text(bOver ? FString(TEXT("GAME OVER - both of you fell")) : FString(TEXT("Your partner fights on: you come back at the next wave")),
				FVector2D(W * 0.5f, H * 0.32f), 1.2f, bOver ? FLinearColor(1.f, 0.4f, 0.3f) : FLinearColor(0.6f, 0.85f, 1.f));
			if (!bOver)
			{
				DrawMultiInfo(GM, C);
				if (!bMenuVisible)
				{
					DrawPauseButton(); // (stays while waiting to come back: LEAVE / END GAME is in there)
				}
			}
			return;
		}
		if (GM)
		{
			if (GM->IsCastle())
			{
				Text(FString::Printf(TEXT("Day %d   -   wave %d   -   Kills: %d"), GM->GetCastleDay(), GM->GetCastleWave(), GM->GetKills()),
					FVector2D(W * 0.5f, H * 0.25f), 1.4f, White);
				Text(GM->GetCastleRecordLine(), FVector2D(W * 0.5f, H * 0.32f), 1.2f, FLinearColor(1.f, 0.85f, 0.35f));
				return;
			}
			if (GM->IsBigCastle())
			{
				Text(FString::Printf(TEXT("Wave %d   -   Kills: %d"), GM->GetDayClock().Day, GM->GetKills()), FVector2D(W * 0.5f, H * 0.25f), 1.4f, White);
				Text(BigCastleRules::RecordLine(GM->GetBigCastleBest()), FVector2D(W * 0.5f, H * 0.32f), 1.2f, FLinearColor(1.f, 0.85f, 0.35f));
				if (GM->IsNewHighscore())
				{
					OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.5f, H * 0.075f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
				}
				return;
			}
			if (GM->IsGrandCastle())
			{
				// The score big, then how it came about, then the record.
				namespace G = GrandSurvival;
				const G::FRun& Run = GM->GetGrandRun();
				const G::FRecord& Best = GM->GetGrandBest();
				const FLinearColor Gold(1.f, 0.86f, 0.38f, 1.f), Dark(0.f, 0.f, 0.f, 0.88f);
				OutlinedText(TEXT("SCORE  ") + G::Points(Run.Score), FVector2D(W * 0.5f, H * 0.255f), 2.5f, Gold, Dark);
				Text(FString::Printf(TEXT("%s survived   -   up to %s   -   %d killed, %d by headshot   -   best chain %d"), *G::Clock(int32(Run.Seconds)),
					*FString(G::Floor(Run.HighestFloor).Name).ToLower(), Run.Kills, Run.Headshots, Run.BestChain), FVector2D(W * 0.5f, H * 0.325f), 1.05f, White);
				if (GM->IsGrandRecord())
				{
					OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.5f, H * 0.075f), 1.8f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
				}
				else
				{
					Text(GM->IsGrandCheated() ? FString(TEXT("Played with codes: doesn't count for the record")) : Best.Score > 0
						? FString::Printf(TEXT("Record: %s   (%s, floor %d)"), *G::Points(Best.Score), *G::Clock(Best.Seconds), Best.Floor) : FString(), FVector2D(W * 0.5f, H * 0.375f), 1.f, Gold);
				}
				return;
			}
			if (GM->IsSurvival2())
			{
				Text(FString::Printf(TEXT("Wave %d   -   Kills: %d   -   Record: %d"), GM->GetDayClock().Day, GM->GetKills(), GM->GetSurvival2Best()),
					FVector2D(W * 0.5f, H * 0.25f), 1.35f, White);
				if (GM->IsNewHighscore())
				{
					OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.5f, H * 0.075f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
				}
				return;
			}
			if (GM->IsTest())
			{
				Text(FString::Printf(TEXT("Test mode   -   creatures defeated: %d"), GM->GetKills()),
					FVector2D(W * 0.5f, H * 0.25f), 1.3f, White);
			}
			else if (GM->IsSurvival())
			{
				Text(FString::Printf(TEXT("Wave %d   -   Kills: %d   -   Record: %d"), GM->GetDayClock().Day, GM->GetKills(), GM->GetSurvivalBest()),
					FVector2D(W * 0.5f, H * 0.25f), 1.3f, White);
				if (GM->IsNewHighscore())
				{
					OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.5f, H * 0.075f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
				}
			}
			else if (GM->IsLabyrinth())
			{
				Text(FString::Printf(TEXT("Labyrinth %d   -   %s   -   enemies defeated: %d"), GM->GetLabyrinthLevel(), *FRunStats::FormatExact(GM->GetLabyrinthElapsed()), GM->GetKills()),
					FVector2D(W * 0.5f, H * 0.25f), 1.3f, White);
			}
			else
			{
				Text(FString::Printf(TEXT("Mission %d   -   creatures defeated: %d"), GM->GetDayClock().Day, GM->GetKills()),
					FVector2D(W * 0.5f, H * 0.25f), 1.3f, White);
			}
		}
		if (C->WasEatenByCrocodile())
		{
			Text(TEXT("Eaten by a crocodile"), FVector2D(W * 0.5f, H * 0.32f), 1.3f, FLinearColor(0.55f, 0.85f, 0.3f));
		}
		else if (C->WasKilledByLandmine())
		{
			Text(TEXT("Blown up by a landmine"), FVector2D(W * 0.5f, H * 0.32f), 1.3f, FLinearColor(1.f, 0.45f, 0.15f));
		}
		else if (C->WasThrownOffCastle())
		{
			Text(TEXT("Thrown off the castle"), FVector2D(W * 0.5f, H * 0.32f), 1.3f, FLinearColor(1.f, 0.55f, 0.2f));
		}
		else if (C->WasFellOffCastle())
		{
			Text(TEXT("Fell off the castle"), FVector2D(W * 0.5f, H * 0.32f), 1.3f, FLinearColor(1.f, 0.55f, 0.2f));
		}
		else if (C->WasKilledByOwnBlast())
		{
			Text(TEXT("Blown up by your own explosive"), FVector2D(W * 0.5f, H * 0.32f), 1.3f, FLinearColor(1.f, 0.45f, 0.15f));
		}
		else if (C->WasShotByAlly())
		{
			Text(TEXT("Shot by your own soldier"), FVector2D(W * 0.5f, H * 0.32f), 1.3f, FLinearColor(0.4f, 0.6f, 1.f));
		}
		return;
	}
	if (GM && (GM->GetMatchState() == ELakeMatchState::DayEnd || GM->GetMatchState() == ELakeMatchState::Briefing))
	{
		return; // the end-of-day / briefing screen covers it
	}

	// The allies: a health bar (and a name) over their heads while they are on screen.
	if (!C->IsScoped())
	{
		const FLinearColor Green(0.15f, 1.f, 0.25f, 1.f);
		if (const AAllyFighter* Ally = AAllyFighter::Find(GetWorld()))
		{
			DrawAllyBar(Ally->GetHeadLocation(), Ally->GetHealth(), Ally->GetMaxHealth(), TEXT("ALLY"), Green);
		}
		if (const AAllyGunner* Gunner = AAllyGunner::Find(GetWorld()); Gunner && !Gunner->IsDead())
		{
			DrawAllyBar(Gunner->GetHeadLocation(), Gunner->GetHealth(), Gunner->GetMaxHealth(), TEXT("GUNNER"), Green);
		}
		if (const AAllySoldier* Soldier = AAllySoldier::Find(GetWorld()); Soldier && !Soldier->IsDead() && !Soldier->HasTurned())
		{
			DrawAllyBar(Soldier->GetActorLocation() + FVector(0, 0, 130.f), Soldier->GetHealth(), AllyRules::MaxHealth, TEXT("SOLDIER"), FLinearColor(0.4f, 0.7f, 1.f, 1.f));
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
			if (Popup.Euros > 0)
			{
				OutlinedText(Popup.Label(), FVector2D(S.X, S.Y), 1.f, FLinearColor(1.f, 0.85f, 0.1f, Popup.Alpha()), FLinearColor(0.f, 0.f, 0.f, 0.8f * Popup.Alpha()));
			}
			if (Popup.Health > 0)
			{
				OutlinedText(FString::Printf(TEXT("+%d HEALTH"), Popup.Health), FVector2D(S.X, S.Y + 34.f * UIScale), 0.85f, FLinearColor(0.45f, 1.f, 0.35f, Popup.Alpha()), FLinearColor(0.f, 0.f, 0.f, 0.8f * Popup.Alpha()));
			}
			if (Popup.bHeadshot)
			{
				OutlinedText(Rewards::FKillPopup::HeadshotLabel(), FVector2D(S.X, S.Y - 38.f * UIScale), 1.3f, FLinearColor(1.f, 0.15f, 0.1f, Popup.Alpha()), FLinearColor(0.f, 0.f, 0.f, 0.8f * Popup.Alpha()));
			}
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
	if (GM)
	{
		DrawMinimap(GM, C);
	}
	else if (bMultiGame && !C->IsScoped())
	{
		DrawMultiMinimap(nullptr, C);
	}

	// Pause button || in the very corner.
	if (((GM && (GM->GetMatchState() == ELakeMatchState::Playing || GM->IsPlanting())) || (!GM && bMultiGame)) && !bMenuVisible)
	{
		DrawPauseButton();
	}

	// Health bar (top-left, right of the pause button; bottom-left belongs to the touch stick).
	const FVector2D BarPos(SafeLeft + 150.f * UIScale, 36.f * UIScale);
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
	const EWeapon Held = Arsenal.GetCurrent();
	const bool bCount = Arsenal.GetSpec().IsProjectile() || Held == EWeapon::Thighs || Held == EWeapon::SwapGun || Held == EWeapon::Confusion || Held == EWeapon::Barrels;
	// The multiplayer pistol never runs out: only its magazine is shown ("12"), no total. The same for a gun with an
	// endless reserve; one that never reloads shows no number at all.
	const bool bUnlimited = C->IsEndless(Held) || R.bEndlessReserve;
	const FString Ammo = R.IsMelee() || R.bEndlessMagazine ? FString()
		: R.IsEmpty() ? FString(TEXT("  EMPTY"))
		: R.IsReloading() && !bCount ? FString(TEXT("  RELOADING"))
		: bCount ? FString::Printf(TEXT("  x%d"), R.TotalAmmo())
		: TEXT("  ") + MultiRules::AmmoText(R, bUnlimited);
	const bool bLow = !R.IsMelee() && !R.bEndlessMagazine && (R.IsEmpty() || (!bCount && R.Ammo <= R.MagazineSize / 3));
	Text(FString(Arsenal.GetSpec().Name) + Ammo, FVector2D(W - SafeRight - 270.f * UIScale, 55.f * UIScale), 1.2f, bLow ? Accent : White);
	if (Arsenal.GetCurrent() == EWeapon::Blaster)
	{
		// Blaster heat: fills with shots fired without stopping; full = it smokes and can't fire for a while.
		const FBlasterHeat& Heat = C->GetBlasterHeat();
		const FVector2D HPos(W - SafeRight - 510.f * UIScale, 150.f * UIScale), HSize(470.f * UIScale, 14.f * UIScale);
		FCanvasTileItem HBack(HPos, HSize, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		HBack.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(HBack);
		const FLinearColor HCol = Heat.IsSmoking() ? FLinearColor(0.55f, 0.55f, 0.55f) : FMath::Lerp(FLinearColor(1.f, 0.85f, 0.2f), FLinearColor(1.f, 0.15f, 0.05f), Heat.Heat);
		FCanvasTileItem HFill(HPos, FVector2D(HSize.X * Heat.Heat, HSize.Y), HCol);
		Canvas->DrawItem(HFill);
		Text(Heat.IsSmoking() ? FString::Printf(TEXT("SMOKING %ds"), FMath::CeilToInt(Heat.SmokeLeft)) : FString(TEXT("HEAT")),
			HPos + FVector2D(-70.f * UIScale, HSize.Y * 0.5f), 0.6f, Heat.IsSmoking() ? Accent : White);
	}
	if (C->IsOutOfAmmo())
	{
		OutlinedText(TEXT("NO AMMO"), FVector2D(W * 0.5f, H * 0.5f), 4.5f, FLinearColor(1.f, 0.05f, 0.03f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
	}
	else if (R.IsReloading() && !Arsenal.GetSpec().IsThrown() && !C->IsDead())
	{
		// Not big, red letters 60% see-through (the user's wish), under the crosshair so the enemy stays in sight; the green bar is full when the gun can fire again.
		// (Not for grenades and the like: taking out the next one lasts half a second.)
		FCanvasTextItem Word(FVector2D(W * 0.5f, H * 0.6f), FText::FromString(TEXT("RELOADING")), GEngine->GetLargeFont(), FLinearColor(1.f, 0.02f, 0.01f, 0.4f));
		Word.Scale = FVector2D(1.5f * UIScale * 2.2f);
		Word.bCentreX = Word.bCentreY = true;
		Word.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Word); // (no shadow or outline: it would show through the letters)
		const FVector2D BSize(300.f * UIScale, 16.f * UIScale), BPos(W * 0.5f - BSize.X * 0.5f, H * 0.6f + 36.f * UIScale);
		FCanvasTileItem BBack(BPos, BSize, FLinearColor(0.f, 0.f, 0.f, 0.6f));
		BBack.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(BBack);
		FCanvasTileItem BFill(BPos, FVector2D(BSize.X * R.ReloadShare(), BSize.Y), FLinearColor(0.05f, 0.85f, 0.1f));
		Canvas->DrawItem(BFill);
		FCanvasBoxItem BEdge(BPos, BSize);
		BEdge.SetColor(White);
		BEdge.LineThickness = FMath::Max(1.f, 2.f * UIScale);
		Canvas->DrawItem(BEdge);
	}
	if (Held == EWeapon::Headhunter)
	{
		Text(FString::Printf(TEXT("damage %.0f  (+%d)"), Arsenal.Damage(), Arsenal.HeadhunterBonus), FVector2D(W - SafeRight - 270.f * UIScale, 92.f * UIScale), 0.6f, White);
	}
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const bool bCur = Arsenal.GetSlot() == i;
		const FVector2D P(W - SafeRight - (510.f - i * 120.f) * UIScale, 110.f * UIScale);
		FCanvasTileItem Slot(P, FVector2D(110.f, 34.f) * UIScale, bCur ? FLinearColor(0.85f, 0.55f, 0.1f, 0.75f) : FLinearColor(0.f, 0.f, 0.f, 0.4f));
		Slot.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Slot);
		Text(FString::Printf(TEXT("%d %s"), i + 1, SlotName(Arsenal.GetWeaponInSlot(i))).Left(11), P + FVector2D(55.f, 17.f) * UIScale, 0.55f, bCur ? FLinearColor::White : White);
	}

	if (bMultiGame)
	{
		DrawMultiInfo(GM, C);
	}
	if (GM)
	{
		if (GM->IsPlanting())
		{
			DrawPlanting(GM, C);
		}
		else
		{
			DrawDayInfo(GM);
			DrawEnemyPointer(GM, C);
		}
		// Money & score (top right, under the weapon slots): hidden in multiplayer, the labyrinth and the Grand Castle (no shop).
		if (!GM->IsMulti() && !GM->IsLabyrinth() && !GM->IsGrandCastle() && !GM->IsTutorial() && !GM->IsNothingness())
		{
			Text(FString::Printf(TEXT("%d \u20AC"), GM->GetEuros()), FVector2D(W - SafeRight - 270.f * UIScale, 180.f * UIScale), 1.4f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
			Text(FString::Printf(TEXT("Score: %d    Defeated: %d"), GM->GetScore(), GM->GetKills()), FVector2D(W - SafeRight - 270.f * UIScale, 232.f * UIScale), 0.75f, White);
		}
	}
	// Code effects running (under the energy bar).
	{
		float Y = 160.f * UIScale;
		const FLinearColor CodeCol(1.f, 0.85f, 0.2f, 0.95f);
		if (C->IsInvincible() && !(GM && GM->IsTutorial())) // (nobody is told there)
		{
			Text(FString::Printf(TEXT("INVINCIBLE %s"), *FDayClock::Format(C->GetInvincibleLeft())), FVector2D(SafeLeft + 150.f * UIScale, Y), 0.85f, CodeCol, false);
			Y += 40.f * UIScale;
		}
		if (C->GetHealthBonusLeft() > 0.f)
		{
			Text(FString::Printf(TEXT("+%.0f HEALTH %s"), C->GetMaxHealth() - C->GetBaseMaxHealth(), *FDayClock::Format(C->GetHealthBonusLeft())), FVector2D(SafeLeft + 150.f * UIScale, Y), 0.85f, CodeCol, false);
		}
	}
	if (const AWeaponPickup* Pickup = C->GetPickupInReach())
	{
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
		if (!PC || !PC->UsesTouchUI())
		{
			Text(C->IsPickupBlocked() ? FString(TEXT("The chicken stays: hold another weapon to swap")) : FString::Printf(TEXT("E: TAKE %s"), FWeaponSpec::Get(Pickup->GetWeapon()).Name), FVector2D(W * 0.5f, H * 0.66f), 1.4f, Accent);
		}
	}
	if (C->GetGrenades() > 0)
	{
		const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
		if (!PC || !PC->UsesTouchUI())
		{
			Text(FString::Printf(TEXT("G: GRENADE (%d)"), C->GetGrenades()), FVector2D(W * 0.9f, H * 0.6f), 1.f, White);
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
	// What FIRE does now with the special items that are no guns.
	if (Held == EWeapon::Thighs && !C->IsDead())
	{
		const bool bFullHealth = C->GetHealth() >= C->GetMaxHealth();
		const FString Hint = R.Ammo <= 0 ? FString(TEXT("All eaten: 5 more next mission")) : bFullHealth ? FString(TEXT("Health is full"))
			: C->IsEating() ? FString(TEXT("Eating...")) : FString(TEXT("Hold FIRE to eat"));
		Text(Hint, FVector2D(W * 0.5f, H * 0.6f), 1.1f, White);
		if (C->GetThighEaten() > 0.f)
		{
			const FVector2D EatSize(360.f * UIScale, 16.f * UIScale), EatAt(W * 0.5f - EatSize.X * 0.5f, H * 0.6f + 34.f * UIScale);
			FCanvasTileItem EatBack(EatAt, EatSize, FLinearColor(0.f, 0.f, 0.f, 0.5f));
			EatBack.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(EatBack);
			FCanvasTileItem EatFill(EatAt, FVector2D(EatSize.X * C->GetThighEaten(), EatSize.Y), FLinearColor(1.f, 0.65f, 0.2f));
			Canvas->DrawItem(EatFill);
		}
	}
	else if (Held == EWeapon::Barrels && !C->IsDead())
	{
		if (C->HadNoRoom())
		{
			OutlinedText(TEXT("NO ROOM HERE"), FVector2D(W * 0.5f, H * 0.6f), 1.8f, FLinearColor(1.f, 0.05f, 0.03f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		}
		else
		{
			Text(R.Ammo <= 0 ? FString::Printf(TEXT("All used: %d more next mission"), BarrelRules::PerDayOf(GM && GM->GetSpecialChoice().BarrelsStay())) : FString(TEXT("FIRE: put down a barrel")), FVector2D(W * 0.5f, H * 0.6f), 1.1f, White);
		}
	}
	else if (C->IsWired())
	{
		Text(TEXT("FIRE: let go"), FVector2D(W * 0.5f, H * 0.6f), 1.1f, White);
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
	T.SetViewport(FVector2D(Canvas->ClipX, Canvas->ClipY), SafeLeft, SafeRight);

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

	// DASH (special item): blue when ready, else the seconds left.
	if (C && T.IsDashAvailable())
	{
		const DashRules::FDash& D = C->GetDash();
		Circle(T.DashCenter(), T.SmallButtonRadius(), D.CanStart() ? FLinearColor(0.1f, 0.55f, 1.f, 0.6f) : FLinearColor(0.f, 0.f, 0.f, 0.28f));
		Ring(T.DashCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, D.CanStart() ? 0.7f : 0.35f));
		Text(D.CanStart() ? FString(TEXT("DASH")) : FString::Printf(TEXT("%d"), FMath::CeilToInt(D.Cooldown)), T.DashCenter(), 0.9f, White);
	}

	// 180: turn round on the spot.
	Circle(T.TurnCenter(), T.SmallButtonRadius(), FLinearColor(0.f, 0.f, 0.f, T.HasRole(FTouchControls::ERole::Turn) ? 0.45f : 0.28f));
	Ring(T.TurnCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, 0.55f));
	Text(TEXT("180°"), T.TurnCenter() - FVector2D(0.f, 10.f * UIScale), 0.85f, White);
	{
		// A curved arrow under the label.
		const FVector2D TC = T.TurnCenter() + FVector2D(0.f, 6.f * UIScale);
		const float Rr = T.SmallButtonRadius() * 0.55f;
		FVector2D Prev = TC + FVector2D(-Rr, 0.f);
		for (int32 i = 1; i <= 10; ++i)
		{
			const float A = UE_PI * (1.f - i / 10.f);
			const FVector2D P = TC + FVector2D(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr * 0.6f);
			Line(Prev, P, White, 3.f * UIScale);
			Prev = P;
		}
		Triangle(Prev + FVector2D(-9.f, -6.f) * UIScale, Prev + FVector2D(9.f, -6.f) * UIScale, Prev + FVector2D(0.f, -18.f) * UIScale, White);
	}

	// GRENADE (multiplayer, labyrinth): how many are left; grey when none.
	if (C && C->HasGrenadeButton())
	{
		const int32 N = C->GetGrenades();
		const bool bDown = T.HasRole(FTouchControls::ERole::Grenade);
		Circle(T.GrenadeCenter(), T.SmallButtonRadius(), N > 0 ? FLinearColor(0.15f, 0.5f, 0.12f, bDown ? 0.85f : 0.6f) : FLinearColor(0.f, 0.f, 0.f, 0.28f));
		Ring(T.GrenadeCenter(), T.SmallButtonRadius(), FLinearColor(1.f, 1.f, 1.f, N > 0 ? 0.7f : 0.35f));
		Text(TEXT("GRENADE"), T.GrenadeCenter() - FVector2D(0.f, 14.f * UIScale), 0.6f, White);
		Text(FString::Printf(TEXT("%d"), N), T.GrenadeCenter() + FVector2D(0.f, 18.f * UIScale), 1.f, White);
	}

	// DETONATE while C4 charges are lying around.
	if (T.IsDetonateAvailable())
	{
		const bool bDown = T.HasRole(FTouchControls::ERole::Detonate);
		const bool bDone = C && C->IsPlanting(); // all places marked: the mission may start
		const float Radius = T.SmallButtonRadius() * (bDone ? 1.15f : 1.f);
		Circle(T.DetonateCenter(), Radius, bDone ? FLinearColor(0.05f, 0.6f, 0.1f, bDown ? 0.95f : 0.75f) : FLinearColor(0.85f, 0.08f, 0.05f, bDown ? 0.85f : 0.6f));
		Ring(T.DetonateCenter(), Radius, FLinearColor(1.f, 1.f, 1.f, 0.7f));
		Text(bDone ? TEXT("DONE") : TEXT("DETONATE"), T.DetonateCenter(), bDone ? 1.1f : 0.6f, FLinearColor::White);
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
		const bool bBlocked = C->IsPickupBlocked();
		Text(bBlocked ? TEXT("SWAP FIRST") : TEXT("TAKE"), R.GetCenter() - FVector2D(0.f, R.GetSize().Y * 0.17f), bBlocked ? 1.4f : 2.2f, FLinearColor::White);
		Text(bBlocked ? TEXT("the chicken stays with you") : FWeaponSpec::Get(Pickup->GetWeapon()).Name, R.GetCenter() + FVector2D(0.f, R.GetSize().Y * 0.28f), 0.9f, FLinearColor::White);
	}
}

void AFPSHUD::DrawMenu()
{
	for (FBox2D& Track : SliderTracks)
	{
		Track.Init(); // only what this screen draws can be dragged
	}
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const ELakeMatchState State = GM ? GM->GetMatchState() : ELakeMatchState::Menu;
	const bool bDead = State == ELakeMatchState::Dead;
	const bool bDayEnd = State == ELakeMatchState::DayEnd;
	const bool bPaused = GM && GM->IsPaused();

	const bool bBriefing = State == ELakeMatchState::Briefing;
	const bool bStudio3D = Screen == EMenuScreen::Shop || Screen == EMenuScreen::CharacterCreator;
	FCanvasTileItem Dim(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, bStudio3D ? 0.f : bDead || bPaused || bDayEnd || bBriefing || Screen != EMenuScreen::None ? 0.6f : 0.25f));
	Dim.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Dim);
	switch (Screen)
	{
	case EMenuScreen::Settings: DrawSettings(); return;
	case EMenuScreen::Shop: DrawShop(); return;
	case EMenuScreen::CharacterCreator: DrawCharacterCreator(); return;
	case EMenuScreen::Load: DrawLoad(); return;
	case EMenuScreen::Save:
		DrawTextEntry(FString::Printf(TEXT("SAVE GAME  -  %s %d"), GM && GM->IsSurvival() ? TEXT("WAVE") : GM && GM->IsCastle() ? TEXT("DAY") : TEXT("MISSION"), GM ? (bDayEnd ? GM->GetDayClock().Day + 1 : GM->GetDayClock().Day) : 1),
			TEXT("Type a name for this save"));
		return;
	case EMenuScreen::Codes:
		DrawTextEntry(DayLock::IsStoreBuild() && GM && !GM->IsReviewer() ? TEXT("REVIEW CODE") : TEXT("CODES"), TEXT("Type a code"));
		return;
	case EMenuScreen::TestSetup: DrawTestSetup(); return;
	case EMenuScreen::TestCount: DrawTestCount(); return;
	case EMenuScreen::Info: DrawInfo(); return;
	case EMenuScreen::Multi: DrawMultiScreen(); return;
	case EMenuScreen::MultiMaps: DrawMultiMaps(); return;
	case EMenuScreen::OpenGames: DrawOpenGames(); return;
	case EMenuScreen::JoinCode:
	{
		DrawTextEntry(TEXT("JOIN A PRIVATE GAME"), TEXT("The code on the host's screen"));
		const bool bFailed = bHostInternet ? FInternetPlay::Get().GetState() == FInternetPlay::EState::Failed : FWifiPlay::Get().GetState() == FWifiPlay::EState::Failed;
		Text(bHostInternet ? FInternetPlay::Get().GetStatus() : FWifiPlay::Get().GetStatus(), FVector2D(W * 0.5f, H * 0.95f), 1.3f, bFailed ? FLinearColor(1.f, 0.4f, 0.3f, 1.f) : FLinearColor(0.5f, 1.f, 0.45f, 1.f));
		return;
	}
	case EMenuScreen::Extras: DrawExtras(); return;
	case EMenuScreen::LabyrinthLevels: DrawLabyrinthLevels(); return;
	case EMenuScreen::LabyrinthCode: DrawTextEntry(TEXT("SECRET CODE"), TEXT("Type a code")); return;
	case EMenuScreen::SpecialChoice: DrawSpecialChoice(); return;
	case EMenuScreen::HowToPlay: DrawHowToPlay(); return;
	case EMenuScreen::TutorialAsk: DrawTutorialAsk(); return;
	case EMenuScreen::Difficulty: DrawDifficulty(); return;
	case EMenuScreen::SurvivalMaps: DrawSurvivalMaps(); return;
	case EMenuScreen::ExtrasLocked: DrawExtrasLocked(); return;
	case EMenuScreen::Privacy: DrawPrivacy(); return;
	case EMenuScreen::RateApp: DrawRateApp(); return;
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
			if (It.Key == EMenuButton::Codes && (GM ? !GM->AreCodesAllowed() : DayLock::IsStoreBuild()))
			{
				continue; // no cheat codes in the store version
			}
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
	auto SplitRow = [&](float Y, float Height, EMenuButton LeftBtn, const TCHAR* LeftLabel, EMenuButton RightBtn, const TCHAR* RightLabel, float LeftScale = 1.5f, float RightScale = 1.5f,
		bool bLeftOn = true, bool bRightOn = true)
	{
		const float Gap = 14.f * UIScale;
		const float HalfW = (620.f * UIScale - Gap) * 0.5f;
		const float X0 = W * 0.5f - 310.f * UIScale;
		const float Hpx = Height * UIScale;
		AddButton(FBox2D(FVector2D(X0, Y), FVector2D(X0 + HalfW, Y + Hpx)), LeftLabel, LeftBtn, 0, false, bLeftOn, LeftScale);
		AddButton(FBox2D(FVector2D(X0 + HalfW + Gap, Y), FVector2D(X0 + 620.f * UIScale, Y + Hpx)), RightLabel, RightBtn, 0, false, bRightOn, RightScale);
	};
	if (const ALakeGameState* GS = ALakeGameState::Get(GetWorld()); GS && GS->bMulti && (GS->bGameOver || GS->bVictory))
	{
		const ALakeWorld* Map = ALakeWorld::Find(GetWorld());
		if (Map && MultiRules::HasOwnRules(Map->GetMultiMap()) && (!GM || bDead || bDayEnd))
		{
			// CASTLE DEFENCE / LABYRINTH for two: the end, the same on both phones; only the host can go on.
			const bool bMaze = Map->IsLabyrinth();
			Text(!GS->bVictory ? TEXT("GAME OVER") : bMaze ? TEXT("ESCAPED TOGETHER!") : TEXT("VICTORY!"), FVector2D(W * 0.5f, H * 0.14f), 3.4f,
				GS->bVictory ? FLinearColor(1.f, 0.85f, 0.2f) : FLinearColor(0.9f, 0.1f, 0.05f));
			OutlinedText(GS->Board.Result, FVector2D(W * 0.5f, H * 0.27f), 1.5f, FLinearColor::White, FLinearColor(0.f, 0.f, 0.f, 0.9f));
			if (!GM)
			{
				Text(TEXT("The host can start the next game: join it again from the main menu"), FVector2D(W * 0.5f, H * 0.35f), 0.9f, White);
				Column(H * 0.44f, 96.f, { { EMenuButton::Exit, TEXT("MAIN MENU") }, { EMenuButton::Quit, TEXT("QUIT") } });
			}
			else
			{
				const FVector2D Size(620.f * UIScale, 96.f * UIScale);
				FVector2D P(W * 0.5f - Size.X * 0.5f, H * 0.42f);
				auto Row = [&](const FString& Label, EMenuButton Which, int32 Index, bool bPrimary)
				{
					const FBox2D R(P, P + Size);
					AddButton(R, Label, Which, Index, bPrimary);
					NewGameRect = bPrimary ? R : NewGameRect;
					P.Y += 110.f * UIScale;
				};
				const int32 Next = GM->GetLabyrinthLevel() + 1;
				const bool bNext = bMaze && GS->bVictory && Next <= LabyrinthRules::TotalLevels && GM->IsLabyrinthLevelOpen(Next);
				if (bNext)
				{
					Row(FString::Printf(TEXT("NEXT: LABYRINTH %d"), Next), EMenuButton::LabyrinthLevel, Next, true);
				}
				Row(TEXT("PLAY AGAIN"), EMenuButton::NewGame, 0, !bNext);
				Row(TEXT("MAIN MENU"), EMenuButton::Exit, 0, false);
			}
			DrawNotice(H * 0.93f);
			return;
		}
	}
	if (const ALakeGameState* GS = ALakeGameState::Get(GetWorld()); !GM && GS && GS->bMulti)
	{
		// The joined phone: its pause menu (the game goes on) or the game-over screen.
		if (GS->bGameOver)
		{
			Text(TEXT("GAME OVER"), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(0.9f, 0.1f, 0.05f));
			Text(FString::Printf(TEXT("Wave %d   -   kills together: %d"), GS->Level, GS->Kills), FVector2D(W * 0.5f, H * 0.2f), 1.4f, White);
			Text(TEXT("The host can start another game: join it again from the main menu"), FVector2D(W * 0.5f, H * 0.27f), 0.9f, White);
			Column(H * 0.42f, 96.f, { { EMenuButton::Exit, TEXT("MAIN MENU") }, { EMenuButton::Quit, TEXT("QUIT") } });
		}
		else
		{
			Text(TEXT("MENU"), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
			Text(TEXT("The game goes on while this is open"), FVector2D(W * 0.5f, H * 0.17f), 0.9f, White);
			Column(H * 0.24f, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Settings, TEXT("SETTINGS") }, { EMenuButton::Exit, TEXT("LEAVE GAME") } });
		}
		DrawNotice(H * 0.93f);
		return;
	}
	if (bPaused && GM && GM->IsMulti())
	{
		Text(TEXT("MENU"), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
		Text(TEXT("The game goes on while this is open"), FVector2D(W * 0.5f, H * 0.17f), 0.9f, White);
		Column(H * 0.24f, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Settings, TEXT("SETTINGS") }, { EMenuButton::Exit, TEXT("END GAME") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (GM && GM->IsTutorial())
	{
		bDayEnd ? DrawTutorialEnd() : DrawTutorialPause();
		DrawNotice(H * 0.93f);
		return;
	}
	if (bPaused)
	{
		Text(TEXT("PAUSED"), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
		const float Step = (100.f + 14.f) * UIScale;
		const float Top = H * 0.19f;
		if (GM && GM->IsLabyrinth())
		{
			// Labyrinth pause menu: restart level, level grid, settings, main menu.
			const FVector2D Size(620.f * UIScale, 100.f * UIScale);
			const float X0 = W * 0.5f - Size.X * 0.5f;
			AddButton(FBox2D(FVector2D(X0, Top), FVector2D(X0 + Size.X, Top + Size.Y)), TEXT("CONTINUE"), EMenuButton::Continue, 0, true);
			NewGameRect = FBox2D(FVector2D(X0, Top), FVector2D(X0 + Size.X, Top + Size.Y));
			AddButton(FBox2D(FVector2D(X0, Top + Step), FVector2D(X0 + Size.X, Top + Step + Size.Y)), TEXT("RESTART LEVEL"), EMenuButton::LabyrinthLevel, GM->GetLabyrinthLevel(), false);
			AddButton(FBox2D(FVector2D(X0, Top + 2.f * Step), FVector2D(X0 + Size.X, Top + 2.f * Step + Size.Y)), TEXT("LEVELS"), EMenuButton::Labyrinth, 0, false);
			AddButton(FBox2D(FVector2D(X0, Top + 3.f * Step), FVector2D(X0 + Size.X, Top + 3.f * Step + Size.Y)), TEXT("SETTINGS"), EMenuButton::Settings, 0, false);
			float Y = Top + 4.f * Step;
			if (GM->AreCodesAllowed())
			{
				AddButton(FBox2D(FVector2D(X0, Y), FVector2D(X0 + Size.X, Y + Size.Y)), TEXT("CODES"), EMenuButton::Codes, 0, false);
				Y += Step;
			}
			AddButton(FBox2D(FVector2D(X0, Y), FVector2D(X0 + Size.X, Y + Size.Y)), TEXT("MAIN MENU"), EMenuButton::Exit, 0, false);
			DrawNotice(H * 0.93f);
			return;
		}
		if (GM && GM->IsCastle())
		{
			// Castle Defence: LOAD here (SAVE only between days, on the DAY N SURVIVED screen).
			Column(Top, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Codes, TEXT("CODES") } });
			SplitRow(Top + 3.f * Step, 100.f, EMenuButton::Settings, TEXT("SETTINGS"), EMenuButton::Info, TEXT("INFO"));
			const FVector2D Size(620.f * UIScale, 100.f * UIScale);
			const FVector2D Pos(W * 0.5f - Size.X * 0.5f, Top + 4.f * Step);
			AddButton(FBox2D(Pos, Pos + Size), TEXT("EXIT"), EMenuButton::Exit, 0, false);
			DrawNotice(H * 0.93f);
			return;
		}
		if (GM && GM->IsGrandCastle())
		{
			// The Grand Castle's survival: no shop, no saves. What lies in the halls is told here (the colours of the map's dots).
			Column(Top, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Codes, TEXT("CODES") } });
			SplitRow(Top + 2.f * Step, 100.f, EMenuButton::Settings, TEXT("SETTINGS"), EMenuButton::Info, TEXT("INFO"));
			const FVector2D Size(620.f * UIScale, 100.f * UIScale);
			const FVector2D Pos(W * 0.5f - Size.X * 0.5f, Top + 3.f * Step);
			{
				using GrandSurvival::ESupply;
				static const TPair<ESupply, const TCHAR*> Legend[] = {
					{ ESupply::Ammo, TEXT("AMMO for every gun you carry") }, { ESupply::Weapon, TEXT("GUNS, better ones higher up") }, { ESupply::Food, TEXT("FOOD: +80 health") },
					{ ESupply::Grenades, TEXT("GRENADES") }, { ESupply::Gold, TEXT("GOLD: points") }, { ESupply::Fury, TEXT("FURY: x2 damage for 20 s") } };
				const float LegendTop = Pos.Y + 145.f * UIScale, Wide = 560.f * UIScale;
				Text(TEXT("On the map, always in the same places:"), FVector2D(W * 0.5f, LegendTop), 0.85f, White);
				Text(FString::Printf(TEXT("Every floor up: more points for everything, more danger.   HEADSHOT kill: +50%% points and +%.0f health.   Kills in a row: up to x2."), GrandSurvival::HeadshotHealth), FVector2D(W * 0.5f, LegendTop + 150.f * UIScale), 0.8f, FLinearColor(1.f, 0.86f, 0.38f));
				for (int32 i = 0; i < UE_ARRAY_COUNT(Legend); ++i)
				{
					const FVector2D At(W * 0.5f + (float(i % 3) - 1.5f) * Wide + 20.f * UIScale, LegendTop + (50.f + 46.f * (i / 3)) * UIScale);
					Circle(At, 11.f * UIScale, FLinearColor::Black, 14);
					Circle(At, 9.f * UIScale, ACastleSupply::Colour(Legend[i].Key), 14);
					Text(Legend[i].Value, At + FVector2D(24.f, -14.f) * UIScale, 0.8f, White, false);
				}
			}
			AddButton(FBox2D(Pos, Pos + Size), TEXT("EXIT"), EMenuButton::Exit, 0, false);
			DrawNotice(H * 0.93f);
			return;
		}
		if (GM && (GM->IsSurvival2() || GM->IsBigCastle()))
		{
			// Survival 2 & Big Castle: clean pause menu (no save/load).
			Column(Top, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Codes, TEXT("CODES") } });
			SplitRow(Top + 2.f * Step, 100.f, EMenuButton::Settings, TEXT("SETTINGS"), EMenuButton::Info, TEXT("INFO"));
			const FVector2D Size(620.f * UIScale, 100.f * UIScale);
			const FVector2D Pos(W * 0.5f - Size.X * 0.5f, Top + 3.f * Step);
			AddButton(FBox2D(Pos, Pos + Size), TEXT("EXIT"), EMenuButton::Exit, 0, false);
			DrawNotice(H * 0.93f);
			return;
		}
		if (GM && GM->IsTest())
		{
			Column(Top, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Shop, TEXT("SHOP") },
				{ EMenuButton::TestMode, TEXT("CHOOSE ENEMIES") }, { EMenuButton::Codes, TEXT("CODES") } });
		}
		else
		{
			Column(Top, 100.f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Save, TEXT("SAVE") },
				{ EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Codes, TEXT("CODES") } });
		}
		SplitRow(Top + 4.f * Step, 100.f, EMenuButton::Settings, TEXT("SETTINGS"), EMenuButton::Info, TEXT("INFO"));
		{
			const FVector2D Size(620.f * UIScale, 100.f * UIScale);
			const FVector2D Pos(W * 0.5f - Size.X * 0.5f, Top + 5.f * Step);
			AddButton(FBox2D(Pos, Pos + Size), TEXT("EXIT"), EMenuButton::Exit, 0, false);
		}
		DrawNotice(H * 0.93f);
		return;
	}
	if (bBriefing)
	{
		DrawBriefing(GM);
		return;
	}
	if (bDayEnd && GM && GM->IsLabyrinth())
	{
		const FLinearColor Dark(0.f, 0.f, 0.f, 0.9f), Gold(1.f, 0.85f, 0.2f);
		const int32 Lvl = GM->GetLabyrinthLevel();
		Text(TEXT("ESCAPED!"), FVector2D(W * 0.5f, H * 0.10f), 3.6f, Gold);
		Text(FString::Printf(TEXT("LABYRINTH %d  -  %s"), Lvl, *LabyrinthRules::LevelTitle(Lvl)), FVector2D(W * 0.5f, H * 0.19f), 1.15f, White);
		OutlinedText(TEXT("TIME: ") + FRunStats::FormatExact(GM->GetLabyrinthElapsed()), FVector2D(W * 0.5f, H * 0.29f), 3.2f, Gold, Dark);
		if (GM->IsLabyrinthNewBest())
		{
			OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.5f, H * 0.37f), 1.45f, FLinearColor(0.45f, 1.f, 0.35f, 1.f), Dark);
		}
		else if (const double Best = GM->GetLabyrinthBestTime(Lvl); Best > 0.0)
		{
			OutlinedText(TEXT("RECORD: ") + FRunStats::FormatExact(Best), FVector2D(W * 0.5f, H * 0.37f), 1.2f, White, Dark);
		}
		if (GM->HasOpenedLabyrinthLevel())
		{
			OutlinedText(Lvl < LabyrinthRules::TotalLevels ? FString::Printf(TEXT("LABYRINTHS %d AND %d UNLOCKED"), Lvl, Lvl + 1) : FString::Printf(TEXT("LABYRINTH %d UNLOCKED"), Lvl),
				FVector2D(W * 0.5f, H * 0.425f), 1.1f, FLinearColor(0.6f, 0.9f, 1.f), Dark);
		}
		const FVector2D Size(620.f * UIScale, 96.f * UIScale);
		const float X0 = W * 0.5f - Size.X * 0.5f;
		const float Gap = 14.f * UIScale;
		float Y = H * (GM->HasOpenedLabyrinthLevel() ? 0.47f : 0.45f);
		bool bPrimary = true;
		if (LabyrinthRules::IsImplemented(Lvl + 1))
		{
			const FBox2D R(FVector2D(X0, Y), FVector2D(X0 + Size.X, Y + Size.Y));
			AddButton(R, TEXT("NEXT LEVEL"), EMenuButton::NextDay, 0, true);
			NewGameRect = R;
			bPrimary = false;
			Y += Size.Y + Gap;
		}
		{
			const FBox2D R(FVector2D(X0, Y), FVector2D(X0 + Size.X, Y + Size.Y));
			AddButton(R, TEXT("PLAY AGAIN"), EMenuButton::LabyrinthLevel, Lvl, bPrimary);
			if (bPrimary) { NewGameRect = R; }
			Y += Size.Y + Gap;
		}
		AddButton(FBox2D(FVector2D(X0, Y), FVector2D(X0 + Size.X, Y + Size.Y)), TEXT("LEVELS"), EMenuButton::Labyrinth, 0, false);
		Y += Size.Y + Gap;
		AddButton(FBox2D(FVector2D(X0, Y), FVector2D(X0 + Size.X, Y + Size.Y)), TEXT("MAIN MENU"), EMenuButton::Exit, 0, false);
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd && GM && GM->IsTest())
	{
		const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
		Text(TEXT("TEST COMPLETE"), FVector2D(W * 0.5f, H * 0.08f), 2.6f, FLinearColor(0.45f, 1.f, 0.35f));
		Text(FString::Printf(TEXT("%d enemies defeated   -   %d health"), GM->GetTestKilled(), C ? FMath::CeilToInt(C->GetHealth()) : 0),
			FVector2D(W * 0.5f, H * 0.16f), 1.15f, White);
		Column(H * 0.24f, 96.f, { { EMenuButton::NextDay, TEXT("TEST AGAIN") }, { EMenuButton::TestMode, TEXT("CHOOSE ENEMIES") },
			{ EMenuButton::Shop, TEXT("SHOP") }, { EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd && GM && GM->IsCastle() && GM->IsCastleVictory())
	{
		// Day 9 cleared: the castle stands. The end of this mode: its time, and only a fresh game from here.
		const FRunStats& Run = GM->GetRunStats();
		const bool bWhole = Run.IsWhole(CastleSurvivalRules::Days);
		const FLinearColor Dark(0.f, 0.f, 0.f, 0.9f), Gold(1.f, 0.85f, 0.2f);
		Text(TEXT("VICTORY!"), FVector2D(W * 0.5f, H * 0.10f), 3.6f, Gold);
		Text(TEXT("The castle stands: all 9 days defended"), FVector2D(W * 0.5f, H * 0.19f), 1.2f, White);
		const double Counted = Run.CountedSeconds();
		OutlinedText(TEXT("TIME PLAYED: ") + (Counted > 0.0 ? FRunStats::FormatExact(Counted) : FString(TEXT("-"))), FVector2D(W * 0.5f, H * 0.28f), 3.6f, Gold, Dark);
		if (!bWhole)
		{
			Text(TEXT("(only the days that were played and timed)"), FVector2D(W * 0.5f, H * 0.345f), 0.85f, White);
		}
		OutlinedText(FString::Printf(TEXT("KILLS: %d   |   %d \u20AC"), GM->GetKills(), GM->GetEuros()), FVector2D(W * 0.5f, H * 0.40f), 1.9f, White, Dark);
		Column(H * 0.50f, 96.f, { { EMenuButton::NewGame, TEXT("PLAY AGAIN") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd && GM && GM->IsLakeVictory())
	{
		// Lake Day 14 cleared: campaign victory + New Game+ save & replay from Day 1 with all gear & money.
		Text(TEXT("VICTORY!"), FVector2D(W * 0.5f, H * 0.07f), 3.4f, FLinearColor(1.f, 0.85f, 0.2f));
		Text(FString::Printf(TEXT("The Lake is safe: all %d missions done!"), LevelPlans::MaxLakeDays), FVector2D(W * 0.5f, H * 0.145f), 1.1f, White);
		const FRunStats& Run = GM->GetRunStats();
		const FLinearColor Dark(0.f, 0.f, 0.f, 0.9f), Gold(1.f, 0.85f, 0.2f);
		// The time, the biggest line; then every day's own.
		const double Counted = Run.CountedSeconds();
		OutlinedText(TEXT("TIME PLAYED: ") + (Counted > 0.0 ? FRunStats::FormatExact(Counted) : FString(TEXT("-"))), FVector2D(W * 0.5f, H * 0.225f), 3.6f, Gold, Dark);
		if (!Run.IsKnown())
		{
			Text(TEXT("(without the missions played before the game counted time)"), FVector2D(W * 0.5f, H * 0.285f), 0.85f, White);
		}
		const int32 PerRow = LevelPlans::MaxLakeDays / 2;
		const float CellW = FMath::Min(300.f * UIScale, W * 0.94f / PerRow);
		for (int32 Day = 1; Day <= LevelPlans::MaxLakeDays; ++Day)
		{
			const FVector2D At(W * 0.5f + ((Day - 1) % PerRow - (PerRow - 1) * 0.5f) * CellW, H * ((Day - 1) / PerRow == 0 ? 0.335f : 0.425f));
			const double Seconds = Run.SecondsOfDay(Day);
			Text(FString::Printf(TEXT("MISSION %d"), Day), At, 0.9f, White);
			OutlinedText(Seconds > 0.0 ? FRunStats::FormatExact(Seconds) : FString(TEXT("-")), At + FVector2D(0.f, H * 0.036f), 1.3f, Gold, Dark);
		}
		OutlinedText(FString::Printf(TEXT("KILLS: %d   |   BY HEADSHOT: %s   |   %d \u20AC"), GM->GetKills(),
			Run.IsKnown() ? *FString::FromInt(Run.Headshots) : TEXT("not counted"), GM->GetEuros()), FVector2D(W * 0.5f, H * 0.53f), 1.7f, White, Dark);
		Column(H * 0.59f, 92.f, { { EMenuButton::ReplayDay1, TEXT("MISSION 1 (KEEP GEAR)") }, { EMenuButton::Save, TEXT("SAVE") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd && GM && GM->IsCastle())
	{
		const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
		Text(FString::Printf(TEXT("DAY %d SURVIVED"), GM->GetCastleDay()), FVector2D(W * 0.5f, H * 0.08f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
		Text(FString::Printf(TEXT("%d \u20AC   -   Kills: %d   -   %d health"), GM->GetEuros(), GM->GetKills(), C ? FMath::CeilToInt(C->GetHealth()) : 0),
			FVector2D(W * 0.5f, H * 0.16f), 1.05f, White);
		Text(FString::Printf(TEXT("SAVE now to start again from day %d later"), FMath::Min(GM->GetCastleDay() + 1, CastleSurvivalRules::Days)),
			FVector2D(W * 0.5f, H * 0.205f), 0.85f, FLinearColor(0.8f, 0.9f, 1.f, 0.95f));
		if (GM->CanCastleShop())
		{
			Column(H * 0.24f, 96.f, { { EMenuButton::NextDay, TEXT("NEXT DAY") }, { EMenuButton::Shop, TEXT("SHOP") }, { EMenuButton::Save, TEXT("SAVE") },
				{ EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
		}
		else
		{
			Column(H * 0.24f, 96.f, { { EMenuButton::NextDay, TEXT("NEXT DAY") }, { EMenuButton::Save, TEXT("SAVE") },
				{ EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
		}
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd && GM && (GM->IsSurvival2() || GM->IsBigCastle()))
	{
		const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
		Text(FString::Printf(TEXT("WAVE %d CLEARED"), GM->GetDayClock().Day), FVector2D(W * 0.5f, H * 0.08f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
		if (GM->IsNewHighscore())
		{
			OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.82f, H * 0.08f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
		}
		const FString Record = GM->IsBigCastle() ? BigCastleRules::RecordLine(GM->GetBigCastleBest()) : FString::Printf(TEXT("Record: %d"), GM->GetSurvival2Best());
		Text(FString::Printf(TEXT("%d \u20AC   -   Kills: %d   -   %s   -   %d health (+40%% healed)"), GM->GetEuros(), GM->GetKills(),
			*Record, C ? FMath::CeilToInt(C->GetHealth()) : 0), FVector2D(W * 0.5f, H * 0.16f), 1.05f, White);
		Column(H * 0.24f, 96.f, { { EMenuButton::NextDay, TEXT("NEXT WAVE") }, { EMenuButton::Shop, TEXT("SHOP") },
			{ EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDayEnd)
	{
		const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
		Text((GM->IsSurvival() ? FString::Printf(TEXT("WAVE %d CLEARED"), GM->GetDayClock().Day) : FString::Printf(TEXT("MISSION %d COMPLETE"), GM->GetDayClock().Day)), FVector2D(W * 0.5f, H * 0.08f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
		if (GM->IsSurvival() && GM->IsNewHighscore())
		{
			OutlinedText(TEXT("NEW RECORD!"), FVector2D(W * 0.82f, H * 0.08f), 1.4f, FLinearColor(1.f, 0.15f, 0.1f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.8f));
		}
		Text(FString::Printf(TEXT("%d \u20AC   -   %d health (+%d%% healed)   -   %d creatures defeated"), GM->GetEuros(),
			C ? FMath::CeilToInt(C->GetHealth()) : 0, GM->IsSurvival() ? FMath::RoundToInt(SurvivalRules::HealAfterWave * 100.f) : 40, GM->GetKills()), FVector2D(W * 0.5f, H * 0.16f), 1.05f, White);
		Column(H * 0.24f, 96.f, { { EMenuButton::NextDay, GM->IsSurvival() ? TEXT("NEXT WAVE") : TEXT("NEXT MISSION") }, { EMenuButton::Shop, TEXT("SHOP") }, { EMenuButton::Save, TEXT("SAVE") },
			{ EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Codes, TEXT("CODES") }, { EMenuButton::Exit, TEXT("EXIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && GM->IsLabyrinth())
	{
		// (PLAY AGAIN goes by the rules of the level grid: a locked level only once a day.)
		const FVector2D Size(620.f * UIScale, 96.f * UIScale);
		const float X0 = W * 0.5f - Size.X * 0.5f, Step = 110.f * UIScale, Top = H * 0.42f;
		const TPair<const TCHAR*, EMenuButton> Rows[] = { { TEXT("PLAY AGAIN"), EMenuButton::LabyrinthLevel }, { TEXT("LEVELS"), EMenuButton::Labyrinth }, { TEXT("MAIN MENU"), EMenuButton::Exit } };
		for (int32 i = 0; i < 3; ++i)
		{
			const FBox2D R(FVector2D(X0, Top + i * Step), FVector2D(X0 + Size.X, Top + i * Step + Size.Y));
			AddButton(R, Rows[i].Key, Rows[i].Value, i == 0 ? GM->GetLabyrinthLevel() : 0, i == 0);
			if (i == 0)
			{
				NewGameRect = R;
			}
		}
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && GM->IsTest())
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("TRY AGAIN") }, { EMenuButton::TestMode, TEXT("CHOOSE ENEMIES") },
			{ EMenuButton::Exit, TEXT("MAIN MENU") }, { EMenuButton::Quit, TEXT("QUIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && GM->IsCastle())
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("PLAY AGAIN") }, { EMenuButton::Load, TEXT("LOAD") }, { EMenuButton::Exit, TEXT("MAIN MENU") },
			{ EMenuButton::Quit, TEXT("QUIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && GM->IsGrandCastle())
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("PLAY AGAIN") }, { EMenuButton::Exit, TEXT("MAIN MENU") },
			{ EMenuButton::Quit, TEXT("QUIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && (GM->IsSurvival2() || GM->IsBigCastle()))
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("PLAY AGAIN") }, { EMenuButton::Exit, TEXT("MAIN MENU") },
			{ EMenuButton::Quit, TEXT("QUIT") } });
		DrawNotice(H * 0.93f);
		return;
	}
	if (bDead && GM && GM->IsMulti())
	{
		Column(H * 0.42f, 96.f, { { EMenuButton::NewGame, TEXT("PLAY AGAIN") }, { EMenuButton::Exit, TEXT("MAIN MENU") }, { EMenuButton::Quit, TEXT("QUIT") } });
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
	if (!bTriedLoadGameLogo)
	{
		bTriedLoadGameLogo = true;
		GameLogoTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/T_GameLogo.T_GameLogo"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (GameLogoTex && GameLogoTex->GetResource())
	{
		const float LogoH = H * 0.19f;
		const float LogoW = LogoH * (float(GameLogoTex->GetSizeX()) / FMath::Max(1.f, float(GameLogoTex->GetSizeY())));
		FCanvasTileItem LogoTile(FVector2D(W * 0.5f - LogoW * 0.5f, H * 0.015f), GameLogoTex->GetResource(), FVector2D(LogoW, LogoH), FLinearColor::White);
		LogoTile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(LogoTile);
	}
	else
	{
		Text(TEXT("GUNS & MONSTERS"), FVector2D(W * 0.5f, H * 0.085f), 3.6f, FLinearColor(0.92f, 0.12f, 0.10f, 1.f));
	}
	{
		// The Lake is the main game: NEW GAME | CONTINUE (its newest save); every other mode is in EXTRAS.
		const float Top = H * 0.225f;
		const float RowH = 96.f;
		const float Gap = 10.f * UIScale;
		const float Step = RowH * UIScale + Gap;
		const float HalfW = (620.f * UIScale - Gap) * 0.5f;
		const float X0 = W * 0.5f - 310.f * UIScale;
		const FString Last = GM ? GM->GetContinueLabel() : FString();
		const bool bCanContinue = !Last.IsEmpty();
		const FBox2D Left(FVector2D(X0, Top), FVector2D(X0 + HalfW, Top + RowH * UIScale));
		const FBox2D Right(FVector2D(X0 + HalfW + Gap, Top), FVector2D(X0 + 620.f * UIScale, Top + RowH * UIScale));
		AddButton(Left, TEXT("NEW GAME"), EMenuButton::NewGame, 0, !bCanContinue);
		AddButton(Right, TEXT("CONTINUE"), EMenuButton::ContinueLake, 0, bCanContinue, bCanContinue);
		Text(bCanContinue ? Last : FString(TEXT("no saved game yet")), FVector2D(Right.GetCenter().X, Top + RowH * UIScale * 0.84f), 0.68f, White);
		NewGameRect = bCanContinue ? Right : Left;
		const bool bExtras = !GM || GM->AreExtrasShown();
		if (bExtras)
		{
			SplitRow(Top + Step, RowH, EMenuButton::Extras, TEXT("EXTRAS"), EMenuButton::Load, TEXT("LOAD"));
		}
		else // store version before mission 4 is beaten: no EXTRAS yet
		{
			AddButton(FBox2D(FVector2D(X0, Top + Step), FVector2D(X0 + 620.f * UIScale, Top + Step + RowH * UIScale)), TEXT("LOAD"), EMenuButton::Load);
		}
		if (GM && bExtras)
		{
			// (Store version, locked: tapping it shows the lock screen.)
			const FString Hint = GM->AreExtrasUnlocked() ? FString(TEXT("Labyrinth, Castle Defence, Survival"))
				: GM->GetExtrasLock().IsWaiting() ? TEXT("free in ") + DayLock::FormatLeft(GM->GetExtrasLock().TimeLeft(FDateTime::UtcNow()))
				: FString(TEXT("paid content"));
			Text(Hint, FVector2D(Left.GetCenter().X, Top + Step + RowH * UIScale * 0.84f),
				0.62f, FLinearColor(1.f, 0.8f, 0.35f, 1.f));
		}
		SplitRow(Top + 2.f * Step, RowH, EMenuButton::TestMode, TEXT("TEST"), EMenuButton::Info, TEXT("INFO"));
		SplitRow(Top + 3.f * Step, RowH, EMenuButton::Settings, TEXT("SETTINGS"), EMenuButton::Quit, TEXT("QUIT"));
		if (DayLock::IsStoreBuild()) // Google wants the policy in the app
		{
			AddButton(FBox2D(FVector2D(X0, Top + 4.f * Step), FVector2D(X0 + 620.f * UIScale, Top + 4.f * Step + RowH * UIScale)), TEXT("PRIVACY"), EMenuButton::Privacy);
		}
	}
	DrawNotice(H * 0.92f);
	if (DayLock::IsStoreBuild())
	{
		return; // only the buttons in the Google Play version
	}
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
		{ TEXT("skipTime5"), TEXT("the sun jumps 5 min ahead") },
		{ TEXT("skipTime8"), TEXT("the sun jumps 8 min ahead") },
		{ TEXT("addHealth10<N>"), TEXT("+N health for 10 min") },
		{ TEXT("moneyadd10000"), TEXT("+10000 \u20AC") },
		{ TEXT("skipDay<N>"), TEXT("N missions / days / levels ahead") },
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

void AFPSHUD::DrawExtrasLocked()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	if (!GM)
	{
		return;
	}
	const DayLock::FState& Lock = GM->GetExtrasLock();
	const FLinearColor Gold(1.f, 0.85f, 0.35f);
	Text(TEXT("EXTRAS ARE LOCKED"), FVector2D(W * 0.5f, H * 0.13f), 3.f, Gold);
	Text(TEXT("All missions at the Lake are free."), FVector2D(W * 0.5f, H * 0.24f), 1.2f, White);
	Text(TEXT("You get four more game modes:"), FVector2D(W * 0.5f, H * 0.33f), 1.2f, White);
	Text(TEXT("Labyrinth, Castle Defence, Survival and Multiplayer"), FVector2D(W * 0.5f, H * 0.395f), 1.5f, Gold);
	const FVector2D Size(900.f * S, 130.f * S);
	const FVector2D Pos(W * 0.5f - Size.X * 0.5f, H * 0.48f);
	const FBox2D Buy(Pos, Pos + Size);
	AddButton(Buy, DayLock::BuyLabel(GM->GetFullGamePrice()), EMenuButton::BuyFullGame, 0, true);
	NewGameRect = Buy;
	Text(Lock.IsWaiting() ? TEXT("No more waiting: pay once, yours for good.") : TEXT("Pay once, yours for good."), FVector2D(W * 0.5f, H * 0.645f), 1.05f, White);
	Text(Lock.IsWaiting() ? TEXT("Or free in ") + DayLock::FormatLeft(Lock.TimeLeft(FDateTime::UtcNow()))
		: FString::Printf(TEXT("Or free %d days after you beat mission %d at the Lake."), DayLock::WaitDays, DayLock::WaitMission),
		FVector2D(W * 0.5f, H * 0.715f), 1.3f, Gold);
	const FVector2D BackPos(W * 0.5f - 220.f * S, H * 0.78f);
	AddButton(FBox2D(BackPos, BackPos + FVector2D(440.f * S, 96.f * S)), TEXT("BACK"), EMenuButton::Back);
	DrawNotice(H * 0.93f);
}

void AFPSHUD::DrawPrivacy()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	Text(TEXT("PRIVACY"), FVector2D(W * 0.5f, H * 0.1f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
	static const TCHAR* Lines[] = {
		TEXT("We do not collect, keep or sell any personal data."),
		TEXT("No ads, no accounts, no tracking."),
		TEXT("Your saves, records and settings stay on this phone."),
		TEXT("Music you add in SETTINGS is copied into the game's own folder on this phone."),
		TEXT("MULTIPLAYER on the same Wi-Fi connects two phones directly. Nothing goes to a server."),
		TEXT("MULTIPLAYER over the INTERNET uses Epic Online Services: they see your IP address and a random id of this phone."),
		TEXT("A game you host for ANYONE shows others its map and wave, nothing about you."),
		TEXT("Payments are handled by Google Play. The game only learns if you own the full game."),
		TEXT("Uninstall the game or clear its data to delete everything it stored."),
	};
	float Y = H * 0.2f;
	for (const TCHAR* L : Lines)
	{
		Text(L, FVector2D(W * 0.5f, Y), 1.15f, White);
		Y += H * 0.056f;
	}
	const FVector2D Size(620.f * UIScale, 96.f * UIScale);
	const FVector2D Pos(W * 0.5f - Size.X * 0.5f, H * 0.72f);
	AddButton(FBox2D(Pos, Pos + Size), TEXT("BACK"), EMenuButton::Back, 0, true);
	// For Google's app reviewers, who must see the paid parts without paying (DayLock::IsReviewCode).
	const FVector2D CodePos = Pos + FVector2D(0.f, Size.Y + 14.f * UIScale);
	AddButton(FBox2D(CodePos, CodePos + Size), TEXT("REVIEW CODE"), EMenuButton::Codes);
}

void AFPSHUD::DrawExtras()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const float S = UIScale;
	Text(TEXT("EXTRAS"), FVector2D(W * 0.5f, H * 0.12f), 2.6f, FLinearColor(0.95f, 0.92f, 0.8f));
	const FVector2D Size(760.f * S, 130.f * S);
	const float X = W * 0.5f - Size.X * 0.5f, Step = Size.Y + 20.f * S;
	const float Y = H * 0.22f;
	const FLinearColor Gold(1.f, 0.85f, 0.35f);
	auto Mode = [&](int32 Row, const TCHAR* Name, EMenuButton Which, const FString& Hint)
	{
		const FVector2D Pos(X, Y + Row * Step);
		AddButton(FBox2D(Pos, Pos + Size), Name, Which, 0, Row == 0, true, 1.8f);
		Text(Hint, FVector2D(W * 0.5f, Pos.Y + Size.Y * 0.84f), 0.85f, Gold);
	};
	const int32 Beaten = GM ? GM->GetLabyrinthLevelsBeaten() : 0;
	auto Records = [GM](MultiRules::EMap Map) { return GM ? GM->GetRecordLine(Map, false) + TEXT("    |    ") + GM->GetRecordLine(Map, true) : FString(); };
	Mode(0, TEXT("LABYRINTH"), EMenuButton::Labyrinth, Beaten > 0 ? Records(MultiRules::EMap::Labyrinth)
		: FString(TEXT("no minimap  -  escape the maze")));
	Mode(1, TEXT("CASTLE DEFENCE"), EMenuButton::CastleSurvival, Records(MultiRules::EMap::CastleDefence));
	Mode(2, TEXT("SURVIVAL"), EMenuButton::SurvivalMaps, FString(TEXT("five maps")));
	Mode(3, TEXT("MULTIPLAYER"), EMenuButton::Multi, FString(TEXT("two phones:  survival, castle defence, labyrinth")));
	NewGameRect = FBox2D(FVector2D(X, Y), FVector2D(X, Y) + Size);
	AddButton(FBox2D(FVector2D(X, Y + 4.f * Step), FVector2D(X, Y + 4.f * Step) + FVector2D(Size.X, 100.f * S)), TEXT("BACK"), EMenuButton::Back, 0, false);
	DrawNotice(H * 0.92f);
}

void AFPSHUD::DrawLabyrinthLevels()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bLockedToday = GM && GM->CanPlayLockedLabyrinth() && !bLabyrinthForTwo;

	Text(bLabyrinthForTwo ? TEXT("HOST A LABYRINTH FOR TWO") : TEXT("LABYRINTH"), FVector2D(W * 0.5f, H * 0.06f), bLabyrinthForTwo ? 2.1f : 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(TEXT("Choose any labyrinth you have reached  -  escape without a minimap"), FVector2D(W * 0.5f, H * 0.12f), 1.0f, White);
	// The scores (how hard each labyrinth is) of those beaten, out of all.
	auto Number = [](int32 N) { return N < 1000 ? FString::FromInt(N) : FString::Printf(TEXT("%d,%03d"), N / 1000, N % 1000); };
	Text(FString::Printf(TEXT("TOTAL SCORE:  %s / %s"), *Number(GM ? GM->GetLabyrinthScore() : 0), *Number(LabyrinthRules::MaxScore())),
		FVector2D(W * 0.5f, H * 0.175f), 1.45f, FLinearColor(0.55f, 1.f, 0.5f));

	const int32 Cols = LabyrinthRules::GridCols;
	const int32 Rows = LabyrinthRules::GridRows;
	const float GapX = 22.f * S;
	const float GapY = 20.f * S;
	const float CellW = FMath::Min(250.f * S, (W * 0.84f - (Cols - 1) * GapX) / float(Cols));
	const float CellH = 148.f * S;
	const float TotalW = Cols * CellW + (Cols - 1) * GapX;
	const float X0 = W * 0.5f - TotalW * 0.5f;
	const float Y0 = H * 0.22f;

	const int32 Page = FMath::Clamp(LabyrinthPage >= 0 ? LabyrinthPage : GM ? GM->GetLabyrinthPage() : 0, 0, LabyrinthRules::NumPages - 1);
	const int32 First = Page * LabyrinthRules::PageSize;
	const int32 OnPage = FMath::Min(LabyrinthRules::PageSize, LabyrinthRules::TotalLevels - First);
	for (int32 i = 0; i < OnPage; ++i)
	{
		const int32 Level = First + i + 1;
		const int32 Col = i % Cols;
		const int32 Row = i / Cols;
		// (The last row, if it isn't full, in the middle.)
		const int32 InRow = FMath::Min(Cols, OnPage - Row * Cols);
		const FVector2D Pos(X0 + (Col + (Cols - InRow) * 0.5f) * (CellW + GapX), Y0 + Row * (CellH + GapY));
		const FBox2D Rect(Pos, Pos + FVector2D(CellW, CellH));

		const bool bUnlocked = GM ? GM->IsLabyrinthLevelOpen(Level) : Level == 1;
		const bool bImplemented = LabyrinthRules::IsImplemented(Level);
		const bool bPlayable = bUnlocked && bImplemented;
		const double Best = GM ? GM->GetLabyrinthBestTime(Level) : 0.0;
		const double ForTwo = GM ? GM->GetLabyrinthTimeForTwo(Level) : 0.0;
		const bool bBeaten = Best > 0.0 || ForTwo > 0.0;

		const FLinearColor Fill = bPlayable
			? (bBeaten ? FLinearColor(0.14f, 0.32f, 0.16f, 0.86f) : FLinearColor(0.76f, 0.48f, 0.10f, 0.90f))
			: (bUnlocked ? FLinearColor(0.14f, 0.20f, 0.28f, 0.72f) : FLinearColor(0.08f, 0.09f, 0.10f, 0.55f));
		FCanvasTileItem Tile(Rect.Min, Rect.GetSize(), Fill);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);

		FCanvasBoxItem Border(Rect.Min, Rect.GetSize());
		Border.SetColor(bPlayable ? FLinearColor(1.f, 0.92f, 0.65f, 0.95f) : (bUnlocked ? FLinearColor(0.65f, 0.8f, 1.f, 0.65f) : FLinearColor(1.f, 1.f, 1.f, bLockedToday ? 0.55f : 0.22f)));
		Border.LineThickness = bPlayable ? 3.5f : 2.f;
		Canvas->DrawItem(Border);

		const FLinearColor NumCol = bPlayable ? FLinearColor::White : (bUnlocked ? FLinearColor(0.85f, 0.92f, 1.f, 0.9f) : FLinearColor(0.65f, 0.65f, 0.68f, 0.88f));
		if (bBeaten)
		{
			// The records: alone and by two.
			auto Time = [](double Seconds) { return Seconds > 0.0 ? FRunStats::FormatExact(Seconds) : FString(TEXT("-")); };
			Text(FString::FromInt(Level), FVector2D(Rect.GetCenter().X, Rect.Min.Y + CellH * 0.2f), 1.6f, NumCol);
			Text(TEXT("1 PLAYER: ") + Time(Best), FVector2D(Rect.GetCenter().X, Rect.Min.Y + CellH * 0.42f), 0.72f, FLinearColor(0.55f, 1.f, 0.5f, 1.f));
			Text(TEXT("2 PLAYERS: ") + Time(ForTwo), FVector2D(Rect.GetCenter().X, Rect.Min.Y + CellH * 0.59f), 0.72f, FLinearColor(0.6f, 0.85f, 1.f, 1.f));
		}
		else
		{
			Text(FString::FromInt(Level), FVector2D(Rect.GetCenter().X, Rect.Min.Y + CellH * 0.25f), 1.8f, NumCol);
			const FString Sub = bPlayable ? FString(TEXT("PLAY"))
				: bUnlocked ? FString(TEXT("COMING SOON"))
				: FString(TEXT("LOCKED"));
			const FLinearColor SubCol = bPlayable ? FLinearColor(1.f, 0.95f, 0.75f, 1.f)
				: bUnlocked ? FLinearColor(0.7f, 0.85f, 1.f, 0.9f)
				: FLinearColor(0.68f, 0.68f, 0.72f, 0.85f);
			Text(Sub, FVector2D(Rect.GetCenter().X, Rect.Min.Y + CellH * 0.56f), 0.75f, SubCol);
		}
		Text(TEXT("SCORE ") + Number(LabyrinthRules::LevelScores[Level - 1]), FVector2D(Rect.GetCenter().X, Rect.Min.Y + CellH * 0.82f), 0.9f,
			bBeaten ? FLinearColor(0.55f, 1.f, 0.5f) : FLinearColor(1.f, 0.88f, 0.45f));

		// (Locked ones too: one a day may be played, and a second tap says so.)
		MenuButtons.Add({ Rect, EMenuButton::LabyrinthLevel, Level });
		if (i == 0)
		{
			NewGameRect = Rect;
		}
	}

	const FVector2D BackSize(620.f * S, 96.f * S);
	const FVector2D BackPos(W * 0.5f - BackSize.X * 0.5f, Y0 + Rows * CellH + (Rows - 1) * GapY + 34.f * S);
	AddButton(FBox2D(BackPos, BackPos + BackSize), TEXT("BACK"), EMenuButton::Back, 0, false);
	// The other pages, beside it: the levels one gets to.
	for (const int32 Side : { -1, 1 })
	{
		const int32 To = Page + Side;
		if (To < 0 || To >= LabyrinthRules::NumPages)
		{
			continue;
		}
		const int32 From = To * LabyrinthRules::PageSize + 1, Last = FMath::Min(From + LabyrinthRules::PageSize - 1, LabyrinthRules::TotalLevels);
		const FVector2D Size(300.f * S, BackSize.Y);
		const FVector2D Pos(Side < 0 ? BackPos.X - Size.X - 24.f * S : BackPos.X + BackSize.X + 24.f * S, BackPos.Y);
		AddButton(FBox2D(Pos, Pos + Size), Side < 0 ? FString::Printf(TEXT("<  %d - %d"), From, Last) : FString::Printf(TEXT("%d - %d  >"), From, Last), EMenuButton::LabyrinthPage, To, false);
	}
	if (bLabyrinthForTwo)
	{
		Text(TEXT("The labyrinths this phone has unlocked can be played together"), FVector2D(W * 0.5f, BackPos.Y + BackSize.Y + 44.f * S), 0.95f, FLinearColor(0.6f, 0.9f, 1.f));
	}
	if (bLabyrinthForTwo || (GM && GM->AreAllLabyrinthLevelsOpen()))
	{
		DrawNotice(H * 0.94f);
		return; // no locked ones left to talk about
	}
	Text(bLockedToday ? TEXT("Once a day you can play a locked labyrinth: beat it, and it and the next one are unlocked")
		: TEXT("Today's locked labyrinth has been played  -  the next one tomorrow"),
		FVector2D(W * 0.5f, BackPos.Y + BackSize.Y + 44.f * S), 0.95f, bLockedToday ? FLinearColor(0.6f, 1.f, 0.55f) : FLinearColor(0.75f, 0.75f, 0.78f));
	DrawNotice(H * 0.94f);
}

float AFPSHUD::WrappedText(const FString& S, const FVector2D& TopCentre, float Scale, const FLinearColor& Color, float MaxWidth)
{
	const UFont* Font = GEngine->GetLargeFont();
	const float K = Scale * UIScale * 2.2f; // (as in Text)
	const float LineH = Font->GetMaxCharHeight() * K * 1.05f;
	TArray<FString> Words;
	S.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	float Y = TopCentre.Y;
	auto Flush = [&]()
	{
		if (!Line.IsEmpty())
		{
			Text(Line, FVector2D(TopCentre.X, Y + LineH * 0.5f), Scale, Color);
			Y += LineH;
			Line.Reset();
		}
	};
	for (const FString& Word : Words)
	{
		const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		if (!Line.IsEmpty() && Font->GetStringSize(*Longer) * K > MaxWidth)
		{
			Flush();
			Line = Word;
		}
		else
		{
			Line = Longer;
		}
	}
	Flush();
	return Y;
}

void AFPSHUD::DrawSpecialSign(int32 Index, const FVector2D& Centre, float Radius)
{
	const FLinearColor Blue(0.1f, 0.35f, 1.f, 1.f), Red(0.85f, 0.03f, 0.02f, 1.f), Ink(0.005f, 0.005f, 0.005f, 1.f);
	const float R = Radius;
	const EWeapon Item = Index < SpecialRules::NumItems ? SpecialRules::Item(Index) : NoWeapon;
	const bool bDark = Item == EWeapon::DarkLaser; // the dark laser: red on black
	Circle(Centre, R, Item == NoWeapon ? Red : Blue, 48);
	Circle(Centre, R * 0.92f, bDark ? Ink : FLinearColor::White, 48);
	if (Item == NoWeapon)
	{
		// NONE: the "forbidden" sign.
		const FVector2D D(R * 0.64f, R * 0.64f);
		Line(Centre - D, Centre + D, Red, R * 0.16f);
		return;
	}
	if (SpecialPictograms.Num() != SpecialRules::NumItems)
	{
		SpecialPictograms.Reset();
		for (const EWeapon W : SpecialRules::Items)
		{
			SpecialPictograms.Add(FWeaponPictogram::Make(this, W));
		}
	}
	const bool bEndless = Item == EWeapon::EndlessBlaster || Item == EWeapon::EndlessWallGun || Item == EWeapon::EndlessSniper || Item == EWeapon::EndlessRifle;
	const bool bMark = bEndless || Item == EWeapon::DeathKnife || Item == EWeapon::Headhunter || Item == EWeapon::Instinct || Item == EWeapon::Barrels;
	const bool bMine = Item == EWeapon::Landmines; // lies low, its blast over it
	const FWeaponPictogram& Pic = SpecialPictograms[Index];
	// As big as fits into the round plate; a little higher when a mark stands under it.
	const FVector2D Middle = Centre - FVector2D(0.f, bMark ? R * 0.2f : bMine ? R * -0.42f : 0.f);
	const float Fit = R * (bMark ? 1.5f : bMine ? 1.4f : 1.66f) / FMath::Max(float(Pic.Size.Size()), 0.1f);
	const FLinearColor Paint = (bDark ? Red : Ink).CopyWithNewOpacity(1.f);
	TArray<FCanvasUVTri> Tris;
	for (const TArray<FVector2D>& Shape : Pic.Shapes)
	{
		for (int32 i = 2; i < Shape.Num(); ++i)
		{
			FCanvasUVTri T;
			T.V0_Pos = Middle + Shape[0] * Fit;
			T.V1_Pos = Middle + Shape[i - 1] * Fit;
			T.V2_Pos = Middle + Shape[i] * Fit;
			T.V0_Color = T.V1_Color = T.V2_Color = Paint;
			Tris.Add(T);
		}
	}
	if (Tris.Num() > 0)
	{
		FCanvasTriangleItem Picture(Tris, GWhiteTexture);
		Canvas->DrawItem(Picture);
	}
	const FVector2D Mark = Centre + FVector2D(0.f, R * 0.52f);
	if (bEndless)
	{
		// The sign for "endless".
		FVector2D Last;
		for (int32 i = 0; i <= 40; ++i)
		{
			const float A = UE_TWO_PI * i / 40.f, K = R * 0.34f / (1.f + FMath::Square(FMath::Sin(A)));
			const FVector2D P = Mark + FVector2D(K * FMath::Cos(A), K * FMath::Sin(A) * FMath::Cos(A) * 1.35f);
			if (i > 0)
			{
				Line(Last, P, Blue, R * 0.065f);
			}
			Last = P;
		}
	}
	else if (Item == EWeapon::DeathKnife)
	{
		// A skull.
		Circle(Mark - FVector2D(0.f, R * 0.05f), R * 0.21f, Ink, 24);
		FCanvasTileItem Jaw(Mark + FVector2D(-R * 0.11f, R * 0.08f), FVector2D(R * 0.22f, R * 0.17f), Ink);
		Canvas->DrawItem(Jaw);
		for (const float Side : { -1.f, 1.f })
		{
			Circle(Mark + FVector2D(Side * R * 0.085f, -R * 0.03f), R * 0.058f, Red, 12);
			Line(Mark + FVector2D(Side * R * 0.035f, R * 0.17f), Mark + FVector2D(Side * R * 0.035f, R * 0.25f), FLinearColor::White, R * 0.02f);
		}
	}
	else if (bMine)
	{
		// The blast: long and short tongues of fire fanning up from the mine.
		const FVector2D From = Centre + FVector2D(0.f, R * 0.14f);
		for (const float Layer : { 1.f, 0.55f })
		{
			for (int32 i = 0; i < 7; ++i)
			{
				const float A = FMath::DegreesToRadians(-72.f + 24.f * i), Long = R * (i % 2 ? 0.95f : 0.7f) * Layer * (1.f - 0.18f * FMath::Abs(FMath::Sin(A)));
				const FVector2D Dir(FMath::Sin(A), -FMath::Cos(A)), Side(-Dir.Y, Dir.X);
				Triangle(From + Dir * Long, From + Side * R * 0.15f * Layer, From - Side * R * 0.15f * Layer, Layer == 1.f ? Red : FLinearColor(1.f, 0.6f, 0.05f, 1.f));
			}
		}
	}
	else if (Item == EWeapon::Instinct)
	{
		// The map: a round one with enemies on it.
		Ring(Mark, R * 0.29f, Blue, R * 0.05f, 28);
		Circle(Mark, R * 0.06f, Blue, 12);
		for (const FVector2D& D : { FVector2D(0.12f, -0.12f), FVector2D(-0.15f, -0.03f), FVector2D(0.05f, 0.16f) })
		{
			Circle(Mark + D * R, R * 0.048f, Red, 12);
		}
	}
	else if (Item == EWeapon::Barrels)
	{
		// A bang: a red star with a yellow heart.
		for (int32 i = 0; i < 8; ++i)
		{
			const float A = UE_TWO_PI * i / 8.f, Long = R * (i % 2 ? 0.2f : 0.31f);
			Line(Mark, Mark + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Long, Red, R * 0.09f);
		}
		Circle(Mark, R * 0.13f, Red, 16);
		Circle(Mark, R * 0.075f, FLinearColor(1.f, 0.7f, 0.05f), 12);
	}
	else if (Item == EWeapon::Headhunter)
	{
		// A head in the crosshair.
		Circle(Mark - FVector2D(0.f, R * 0.03f), R * 0.11f, Ink, 20);
		Ring(Mark - FVector2D(0.f, R * 0.03f), R * 0.21f, Red, R * 0.04f, 28);
		for (const FVector2D& D : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
		{
			Line(Mark - FVector2D(0.f, R * 0.03f) + D * R * 0.14f, Mark - FVector2D(0.f, R * 0.03f) + D * R * 0.29f, Red, R * 0.04f);
		}
	}
}

void AFPSHUD::DrawSpecialChoice()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const FLinearColor Gold(1.f, 0.85f, 0.35f), Soft(0.88f, 0.88f, 0.88f, 0.95f);
	const FString AllAtEnd = FString::Printf(TEXT("%d missions without any, then %d of them (not INSTINCT, not LANDMINES) lie on the ground near you in mission %d."),
		SpecialRules::LastDay - 1, SpecialRules::NumGroundItems, SpecialRules::LastDay);
	if (SpecialPicked == NoWeapon && !bSpecialNone)
	{
		// Pictograms with a one-word name: what an item does is told once it is tapped.
		Text(TEXT("CHOOSE ONE"), FVector2D(W * 0.5f, H * 0.085f), 2.8f, Gold);
		constexpr int32 Columns = 9, Rows = (SpecialRules::NumItems + Columns) / Columns;
		const float Gap = 18.f * S;
		const float Top = H * 0.18f;
		const float CardW = FMath::Min((W - 120.f * S - Gap * (Columns - 1)) / Columns, 320.f * S);
		const float CardH = FMath::Min(CardW * 1.15f, (H * 0.95f - Top - Gap * (Rows - 1)) / Rows);
		const float X0 = W * 0.5f - (CardW * Columns + Gap * (Columns - 1)) * 0.5f;
		const float Y0 = Top + (H * 0.95f - Top - CardH * Rows - Gap * (Rows - 1)) * 0.5f;
		for (int32 i = 0; i <= SpecialRules::NumItems; ++i)
		{
			const FVector2D P(X0 + (i % Columns) * (CardW + Gap), Y0 + (i / Columns) * (CardH + Gap));
			const FBox2D Card(P, P + FVector2D(CardW, CardH));
			AddButton(Card, FString(), EMenuButton::SpecialItem, i, false);
			const float NameH = 58.f * S;
			DrawSpecialSign(i, FVector2D(Card.GetCenter().X, P.Y + (CardH - NameH) * 0.5f + 4.f * S), FMath::Min(CardW * 0.44f, (CardH - NameH) * 0.46f));
			Text(SpecialRules::ShortName(i < SpecialRules::NumItems ? SpecialRules::Item(i) : NoWeapon),
				FVector2D(Card.GetCenter().X, Card.Max.Y - NameH * 0.5f - 2.f * S), 1.05f, FLinearColor::White);
			if (i == 0)
			{
				NewGameRect = Card;
			}
		}
		return;
	}
	// The second step: which days, or really none.
	int32 Picked = 0;
	while (Picked < SpecialRules::NumItems && (bSpecialNone || SpecialRules::Item(Picked) != SpecialPicked))
	{
		++Picked;
	}
	DrawSpecialSign(Picked, FVector2D(W * 0.5f, 135.f * S), 115.f * S);
	Text(bSpecialNone ? TEXT("NO SPECIAL ITEM") : FWeaponSpec::Get(SpecialPicked).Name, FVector2D(W * 0.5f, H * 0.275f), 2.2f, Gold);
	WrappedText(bSpecialNone ? AllAtEnd : FString(SpecialRules::Describe(SpecialPicked, SpecialWay)), FVector2D(W * 0.5f, H * 0.32f), 1.2f, Soft, 1400.f * S);
	const bool bWays = !bSpecialNone && SpecialRules::HasWays(SpecialPicked);
	const FVector2D Size(760.f * S, (bWays ? 130.f : 190.f) * S);
	const float Y = H * (bWays ? 0.655f : 0.52f);
	for (int32 i = 0; bWays && i < 2; ++i)
	{
		// Which of the two ways: the lit one is taken with the button below.
		const FVector2D P(W * 0.5f + (i ? 20.f * S : -20.f * S - Size.X), H * 0.465f);
		AddButton(FBox2D(P, P + FVector2D(Size.X, 110.f * S)), SpecialRules::WayName(SpecialPicked, i), EMenuButton::SpecialWay, i, SpecialWay == i, true, 1.5f);
	}
	if (bSpecialNone)
	{
		const FVector2D P(W * 0.5f - Size.X * 0.5f, Y);
		NewGameRect = FBox2D(P, P + Size);
		AddButton(NewGameRect, TEXT("YES, TAKE NONE"), EMenuButton::SpecialPlan, int32(SpecialRules::EPlan::None), true);
	}
	else if (SpecialRules::HasOwnDays(SpecialPicked) && SpecialPicked != EWeapon::Instinct)
	{
		const FVector2D P(W * 0.5f - Size.X * 0.5f, Y);
		NewGameRect = FBox2D(P, P + Size);
		AddButton(NewGameRect, FString::Printf(TEXT("TAKE IT: MINES IN MISSIONS 2 - %d"), SpecialRules::LastOwnDay(SpecialPicked)), EMenuButton::SpecialPlan, int32(SpecialRules::EPlan::OwnDays), true, true, 1.6f);
		Text(TEXT("gone after that"), FVector2D(W * 0.5f, Y + Size.Y + 24.f * S), 0.95f, Soft);
	}
	else if (SpecialRules::HasOwnDays(SpecialPicked))
	{
		// Its price must be read before it is taken.
		OutlinedText(TEXT("BUT: YOU CAN'T UPGRADE ANY WEAPON, ALL GAME!"), FVector2D(W * 0.5f, H * 0.43f), 1.7f, FLinearColor(1.f, 0.25f, 0.15f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		if (const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn()))
		{
			// Only in a new round with the gear kept: a new game has no upgrades yet.
			FArsenal Copy = C->GetArsenal();
			int32 Money = 0;
			if (Shop::RefundUpgrades(Copy, Money) > 0)
			{
				Text(TEXT("Upgrades you already have are taken off and paid back."), FVector2D(W * 0.5f, H * 0.485f), 0.95f, Soft);
			}
		}
		const FVector2D P(W * 0.5f - Size.X * 0.5f, Y);
		NewGameRect = FBox2D(P, P + Size);
		AddButton(NewGameRect, FString::Printf(TEXT("ALL %d MISSIONS"), SpecialRules::LastDay), EMenuButton::SpecialPlan, int32(SpecialRules::EPlan::OwnDays), true, true, 2.f);
	}
	else
	{
		Text(TEXT("When do you want it?"), FVector2D(W * 0.5f, H * (bWays ? 0.615f : 0.475f)), bWays ? 1.3f : 1.5f, FLinearColor::White);
		const FVector2D A(W * 0.5f - Size.X - 20.f * S, Y), B(W * 0.5f + 20.f * S, Y);
		NewGameRect = FBox2D(A, A + Size);
		AddButton(NewGameRect, FString::Printf(TEXT("First %d missions"), SpecialRules::HalfDays), EMenuButton::SpecialPlan, int32(SpecialRules::EPlan::FirstHalf), true, true, 2.f);
		AddButton(FBox2D(B, B + Size), FString::Printf(TEXT("Last %d missions"), SpecialRules::LastDay - SpecialRules::HalfDays), EMenuButton::SpecialPlan, int32(SpecialRules::EPlan::LastHalf), true, true, 2.f);
		Text(bWays && SpecialWay ? TEXT("no new ones after that") : TEXT("gone after that"), FVector2D(A.X + Size.X * 0.5f, Y + Size.Y + 30.f * S), 0.95f, Soft);
		Text(TEXT("not before that"), FVector2D(B.X + Size.X * 0.5f, Y + Size.Y + 30.f * S), 0.95f, Soft);
	}
	const FVector2D BackSize(420.f * S, 110.f * S);
	const FVector2D BP(W * 0.5f - BackSize.X * 0.5f, H * (bWays ? 0.855f : 0.82f));
	AddButton(FBox2D(BP, BP + BackSize), TEXT("BACK"), EMenuButton::Back, 0, false);
}

void AFPSHUD::DrawThumb(const FVector2D& Tip, const FVector2D& Along, float Radius)
{
	const FVector2D Dir = Along.GetSafeNormal(), Side(-Dir.Y, Dir.X);
	const FVector2D Pad = Tip + Dir * Radius * 0.55f; // the middle of the round end: the touching point is just inside the tip
	auto Shape = [&](float R, const FLinearColor& Color)
	{
		// Slightly wider towards the hand, round at both ends.
		const FVector2D Base = Pad + Dir * Radius * 3.4f;
		const float RBase = R * 1.15f;
		Circle(Pad, R, Color, 40);
		Circle(Base, RBase, Color, 40);
		Triangle(Pad + Side * R, Pad - Side * R, Base + Side * RBase, Color);
		Triangle(Pad - Side * R, Base - Side * RBase, Base + Side * RBase, Color);
	};
	Shape(Radius + 5.f * UIScale, FLinearColor(0.05f, 0.03f, 0.02f, 1.f));
	Shape(Radius, FLinearColor(0.82f, 0.5f, 0.32f, 1.f));
	// The nail.
	const FVector2D N0 = Pad - Dir * Radius * 0.25f, N1 = Pad + Dir * Radius * 0.4f;
	const float NR = Radius * 0.55f;
	const FLinearColor Nail(1.f, 0.78f, 0.66f, 1.f);
	Circle(N0, NR, Nail, 32);
	Circle(N1, NR, Nail, 32);
	Triangle(N0 + Side * NR, N0 - Side * NR, N1 + Side * NR, Nail);
	Triangle(N0 - Side * NR, N1 - Side * NR, N1 + Side * NR, Nail);
}

void AFPSHUD::DrawBullet(const FVector2D& Centre, float Height)
{
	const float R = Height * 0.17f, Top = Centre.Y - Height * 0.5f, Neck = Centre.Y - Height * 0.08f, Bottom = Centre.Y + Height * 0.5f;
	auto Box = [&](float X0, float Y0, float X1, float Y1, const FLinearColor& Color)
	{
		FCanvasTileItem Tile(FVector2D(X0, Y0), FVector2D(X1 - X0, Y1 - Y0), Color);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};
	// The copper tip: a pointed arch, in slices.
	const FLinearColor Copper(0.75f, 0.27f, 0.1f, 1.f);
	constexpr int32 Slices = 12;
	for (int32 i = 0; i < Slices; ++i)
	{
		const float T0 = i / float(Slices), T1 = (i + 1) / float(Slices);
		const float W0 = R * 0.9f * FMath::Sqrt(T0 * (2.f - T0)), W1 = R * 0.9f * FMath::Sqrt(T1 * (2.f - T1));
		const float Y0 = FMath::Lerp(Top, Neck, T0), Y1 = FMath::Lerp(Top, Neck, T1);
		Triangle(FVector2D(Centre.X - W0, Y0), FVector2D(Centre.X + W0, Y0), FVector2D(Centre.X + W1, Y1), Copper);
		Triangle(FVector2D(Centre.X - W0, Y0), FVector2D(Centre.X + W1, Y1), FVector2D(Centre.X - W1, Y1), Copper);
	}
	// The brass case with its shine, groove and rim.
	Box(Centre.X - R, Neck, Centre.X + R, Bottom, FLinearColor(0.85f, 0.58f, 0.12f, 1.f));
	Box(Centre.X - R * 0.6f, Neck, Centre.X - R * 0.25f, Bottom, FLinearColor(1.f, 0.88f, 0.5f, 1.f));
	Box(Centre.X - R, Bottom - Height * 0.1f, Centre.X + R, Bottom - Height * 0.06f, FLinearColor(0.3f, 0.18f, 0.03f, 1.f));
	Box(Centre.X - R * 1.12f, Bottom - Height * 0.06f, Centre.X + R * 1.12f, Bottom, FLinearColor(0.85f, 0.58f, 0.12f, 1.f));
}

void AFPSHUD::DrawHowToPlay()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FLinearColor Gold(1.f, 0.85f, 0.35f), Arrow(1.f, 1.f, 1.f, 0.9f);
	// The stick and FIRE are drawn exactly where they are in the game.
	FTouchControls T;
	T.SetViewport(FVector2D(W, H), SafeLeft, SafeRight);
	auto ArrowTo = [&](const FVector2D& From, const FVector2D& Dir, float Length)
	{
		const FVector2D End = From + Dir * Length, Side(-Dir.Y, Dir.X);
		const float S = 20.f * UIScale;
		Line(From, End, Arrow, 8.f * UIScale);
		Triangle(End + Side * S, End - Side * S, End + Dir * S * 1.4f, Arrow);
	};
	auto Caption = [&](float X, const TCHAR* Title, const TCHAR* Line1)
	{
		Text(Title, FVector2D(X, H * 0.44f), 1.6f, Gold);
		Text(Line1, FVector2D(X, H * 0.5f), 1.15f, White);
	};
	// Darker than the other menus: the signs over the guns by the spawn stand right behind this.
	FCanvasTileItem Dark(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, 0.75f));
	Dark.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Dark);
	Text(TEXT("HOW TO PLAY"), FVector2D(W * 0.5f, H * 0.07f), 2.6f, Gold);

	// AUTO FIRE: what it does, and its switch.
	const FGameSettings& S = FGameSettings::Get();
	Text(TEXT("AUTO FIRE shoots by itself when you aim at an enemy that is not too far away"), FVector2D(W * 0.5f, H * 0.165f), 1.25f, White);
	const FVector2D AutoSize(560.f * UIScale, 100.f * UIScale), AutoPos(W * 0.5f - AutoSize.X * 0.5f, H * 0.205f);
	AddButton(FBox2D(AutoPos, AutoPos + AutoSize), S.bAutoFire ? TEXT("AUTO FIRE: ON") : TEXT("AUTO FIRE: OFF"), EMenuButton::AutoFireToggle, 0, S.bAutoFire, true, 1.4f);
	Text(TEXT("tap to turn it on or off (later: in SETTINGS)"), FVector2D(W * 0.5f, H * 0.33f), 1.f, White);

	// The thumbs move a little (the world is paused: real time).
	const float Swing = FMath::Sin(float(FMath::Fmod(FPlatformTime::Seconds(), 60.0 * UE_DOUBLE_PI)) * 2.f);
	const float ThumbR = H * 0.045f;

	// Left thumb: walk.
	const FVector2D Stick = T.StickRestCenter();
	const float R = T.StickRadius();
	Caption(Stick.X + 20.f * UIScale, TEXT("WALK"), TEXT("left thumb: drag"));
	Circle(Stick, R, FLinearColor(0.f, 0.f, 0.f, 0.35f));
	Ring(Stick, R, FLinearColor(1.f, 1.f, 1.f, 0.6f));
	for (const FVector2D& Dir : { FVector2D(0, -1), FVector2D(0, 1), FVector2D(-1, 0), FVector2D(1, 0) })
	{
		ArrowTo(Stick + Dir * R * 0.5f, Dir, R * 0.22f);
	}
	DrawThumb(Stick + FVector2D(0.f, Swing * R * 0.25f), FVector2D(-0.75f, 1.f), ThumbR);

	// Right thumb: look around.
	const FVector2D Look(W * 0.6f, H * 0.66f);
	Caption(Look.X, TEXT("LOOK AROUND"), TEXT("right thumb: drag"));
	ArrowTo(Look - FVector2D(R * 0.75f, 0.f), FVector2D(-1, 0), R * 0.4f);
	ArrowTo(Look + FVector2D(R * 0.75f, 0.f), FVector2D(1, 0), R * 0.4f);
	DrawThumb(Look + FVector2D(Swing * R * 0.45f, 0.f), FVector2D(0.75f, 1.f), ThumbR);

	// The bullet: shoot.
	const FVector2D Fire = T.FireCenter();
	Caption(Fire.X, TEXT("SHOOT"), TEXT("hold FIRE"));
	Circle(Fire, T.FireRadius(), FLinearColor(0.6f, 0.1f, 0.05f, 0.75f));
	Ring(Fire, T.FireRadius(), FLinearColor(1.f, 1.f, 1.f, 0.8f));
	DrawBullet(Fire, T.FireRadius() * 1.5f);

	// Below where the briefing's CONTINUE was, so that a double tap there doesn't skip this screen.
	const FVector2D Size(520.f * UIScale, 100.f * UIScale), P(W * 0.5f - Size.X * 0.5f, H * 0.89f);
	NewGameRect = FBox2D(P, P + Size);
	AddButton(NewGameRect, TEXT("START"), EMenuButton::BriefingContinue, 0, true, true, 1.8f);
}

void AFPSHUD::DrawSurvivalMaps()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const float S = UIScale;
	Text(TEXT("SURVIVAL"), FVector2D(W * 0.5f, H * 0.07f), 2.6f, FLinearColor(0.95f, 0.92f, 0.8f));
	// The maps open with 3 castle days beaten (UnlockRules); MULTIPLAYER is open as soon as EXTRAS is.
	const bool bOpen = GM && GM->IsSurvivalUnlocked();
	const FLinearColor HintColor(1.f, 0.75f, 0.3f, 1.f);
	Text(bOpen ? FString(TEXT("Choose a map")) : TEXT("NOTHINGNESS is open. The other maps: ") + UnlockRules::SurvivalHint(GM ? GM->GetCastleDaysBeaten() : 0),
		FVector2D(W * 0.5f, H * 0.135f), 1.1f, bOpen ? FLinearColor(1.f, 1.f, 1.f, 0.85f) : HintColor);
	// Three maps in the first row, the others under them: 16:9 picture with the records (alone, by two) on it, the name underneath.
	const float Gap = 22.f * S;
	constexpr int32 InRow = 3;
	const float CardW = FMath::Min(410.f * S, (W - SafeLeft - SafeRight - 4.f * Gap) / float(InRow));
	const float CardH = CardW * 9.f / 16.f + 82.f * S;
	float Y = H * 0.175f;
	for (int32 First = 0; First < SurvivalMaps::Num; First += InRow)
	{
		const int32 Cards = FMath::Min(InRow, SurvivalMaps::Num - First);
		const float X0 = W * 0.5f - (CardW * Cards + Gap * (Cards - 1)) * 0.5f;
		for (int32 i = First; i < First + Cards; ++i)
		{
			const SurvivalMaps::FInfo& Info = SurvivalMaps::Get(SurvivalMaps::EMap(i));
			const MultiRules::EMap Map = MultiRules::EMap(i); // (the same maps in the same order)
			const FVector2D P(X0 + (i - First) * (CardW + Gap), Y);
			DrawMapCard(FBox2D(P, P + FVector2D(CardW, CardH)), Info.Texture, Info.Name, GM ? GM->GetRecordLine(Map, false) : FString(), MultiRules::IsOpen(Map, bOpen),
				EMenuButton::Survival, i, 1.35f, 0.95f, GM ? GM->GetRecordLine(Map, true) : FString());
		}
		Y += CardH + Gap;
	}
	// MULTIPLAYER (with the most kills of two on any map) and BACK side by side.
	const FVector2D Multi(800.f * S, 112.f * S), Back(360.f * S, 112.f * S);
	const FVector2D P(W * 0.5f - (Multi.X + Gap + Back.X) * 0.5f, FMath::Min(Y + 4.f * S, H - Multi.Y - 10.f * S));
	AddButton(FBox2D(P, P + Multi), TEXT("MULTIPLAYER"), EMenuButton::Multi, 0, false, true, 1.7f);
	const int32 MultiBest = GM ? GM->GetMultiBest() : 0;
	Text(MultiBest > 0 ? FString::Printf(TEXT("two phones   -   best on any map: %d kills"), MultiBest) : FString(TEXT("two phones")), FVector2D(P.X + Multi.X * 0.5f, P.Y + 94.f * S), 0.8f, White);
	const FVector2D BackPos(P.X + Multi.X + Gap, P.Y);
	AddButton(FBox2D(BackPos, BackPos + Back), TEXT("BACK"), EMenuButton::Back, 0, false);
}

void AFPSHUD::DrawMapCard(const FBox2D& Card, const TCHAR* Texture, const FString& Name, const FString& Line, bool bOpen, EMenuButton Which, int32 Index, float NameScale, float LineScale, const FString& Line2)
{
	const float S = UIScale;
	const float CardW = Card.GetSize().X, PicH = CardW * 9.f / 16.f;
	if (bOpen)
	{
		MenuButtons.Add({ Card, Which, Index });
	}
	FCanvasTileItem Back(Card.Min, Card.GetSize(), FLinearColor(0.08f, 0.09f, 0.08f, 0.85f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	TObjectPtr<UTexture2D>* Loaded = MapPictures.Find(Texture);
	if (!Loaded)
	{
		Loaded = &MapPictures.Add(Texture, LoadObject<UTexture2D>(nullptr, Texture, nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	const FVector2D PicPos = Card.Min + FVector2D(12.f, 12.f) * S;
	const FVector2D PicSize(CardW - 24.f * S, PicH - 24.f * S);
	if (UTexture2D* Pic = *Loaded; Pic && Pic->GetResource())
	{
		FCanvasTileItem Tile(PicPos, Pic->GetResource(), PicSize, bOpen ? FLinearColor::White : FLinearColor(0.3f, 0.3f, 0.3f, 1.f));
		Tile.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Tile);
	}
	else
	{
		FCanvasTileItem Tile(PicPos, PicSize, FLinearColor(0.25f, 0.27f, 0.28f, 1.f));
		Canvas->DrawItem(Tile);
	}
	Text(Name, FVector2D(Card.GetCenter().X, Card.Min.Y + PicH + 40.f * S), NameScale, bOpen ? FLinearColor(1.f, 0.85f, 0.35f) : FLinearColor(0.6f, 0.6f, 0.6f, 1.f));
	FCanvasTileItem Strip(PicPos, FVector2D(PicSize.X, (Line2.IsEmpty() ? 64.f : 92.f) * S), FLinearColor(0.f, 0.f, 0.f, 0.58f));
	Strip.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Strip);
	OutlinedText(Line, PicPos + FVector2D(PicSize.X * 0.5f, (Line2.IsEmpty() ? 32.f : 26.f) * S), LineScale, FLinearColor::White, FLinearColor(0.f, 0.f, 0.f, 0.9f));
	if (!Line2.IsEmpty())
	{
		OutlinedText(Line2, PicPos + FVector2D(PicSize.X * 0.5f, 66.f * S), LineScale, FLinearColor(0.6f, 0.85f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
	}
	FCanvasBoxItem Border(Card.Min, Card.GetSize());
	Border.SetColor(FLinearColor(1.f, 1.f, 1.f, 0.8f));
	Border.LineThickness = 3.f;
	Canvas->DrawItem(Border);
}

void AFPSHUD::DrawMultiMaps()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = UIScale;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const bool bSurvivalOpen = GM && GM->IsSurvivalUnlocked();
	Text(TEXT("HOST GAME"), FVector2D(W * 0.5f, H * 0.055f), 2.2f, FLinearColor(0.95f, 0.92f, 0.8f));
	Text(bSurvivalOpen ? FString(TEXT("Who can join? Then tap a map to start")) : TEXT("Survival maps locked: ") + UnlockRules::SurvivalHint(GM ? GM->GetCastleDaysBeaten() : 0),
		FVector2D(W * 0.5f, H * 0.118f), 1.f, bSurvivalOpen ? FLinearColor(1.f, 1.f, 1.f, 0.85f) : FLinearColor(1.f, 0.75f, 0.3f, 1.f));
	// Who can join.
	const FVector2D Who(620.f * S, 80.f * S);
	const float WhoY = H * 0.145f;
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bAnyone = i == 0;
		const FVector2D P(W * 0.5f + (bAnyone ? -Who.X - 10.f * S : 10.f * S), WhoY);
		AddButton(FBox2D(P, P + Who), bAnyone ? TEXT("ANYONE CAN JOIN") : TEXT("PRIVATE"), EMenuButton::MultiPublic, bAnyone ? 1 : 0, bHostPublic == bAnyone, true, 1.3f);
	}
	const TCHAR* const Where = bHostInternet ? TEXT("internet") : TEXT("same Wi-Fi");
	Text(bHostPublic ? FString::Printf(TEXT("Your game is in the list of everybody who presses JOIN GAME (%s)"), Where) : FString(TEXT("Nobody sees your game: you get a code, only who types it can join")),
		FVector2D(W * 0.5f, WhoY + Who.Y + 26.f * S), 0.95f, FLinearColor(0.5f, 1.f, 0.45f, 1.f));
	// The two whole game modes and the plain square in the first row, the survival maps under them.
	using MultiRules::EMap;
	static const TArray<EMap> CardRows[] = { { EMap::CastleDefence, EMap::Labyrinth, EMap::Nothingness }, { EMap::Fog, EMap::Ruins, EMap::GrandCastle, EMap::BigCastle } };
	const float Gap = 22.f * S;
	const float CardW = FMath::Min(390.f * S, (W - SafeLeft - SafeRight - 5.f * Gap) / 4.f);
	const float CardH = CardW * 9.f / 16.f + 82.f * S;
	float Y = H * 0.272f;
	for (const TArray<EMap>& Row : CardRows)
	{
		const float X0 = W * 0.5f - (CardW * Row.Num() + Gap * (Row.Num() - 1)) * 0.5f;
		for (int32 i = 0; i < Row.Num(); ++i)
		{
			const MultiRules::FMapInfo& Info = MultiRules::Get(Row[i]);
			const FVector2D P(X0 + i * (CardW + Gap), Y);
			DrawMapCard(FBox2D(P, P + FVector2D(CardW, CardH)), Info.Texture, Info.Name, GM ? GM->GetRecordLine(Row[i], false) : FString(), MultiRules::IsOpen(Row[i], bSurvivalOpen),
				EMenuButton::MultiHost, int32(Row[i]), 1.2f, 0.95f, GM ? GM->GetRecordLine(Row[i], true) : FString());
		}
		Y += CardH + Gap;
	}
	const FVector2D Size(420.f * S, 96.f * S);
	const FVector2D P(W * 0.5f - Size.X * 0.5f, FMath::Min(Y + 6.f * S, H - 104.f * S));
	AddButton(FBox2D(P, P + Size), TEXT("BACK"), EMenuButton::Back, 0, false);
	NewGameRect = FBox2D(P, P + Size);
}

void AFPSHUD::PriceButton(const FBox2D& Rect, const FString& Label, EMenuButton Which, int32 Index, bool bAffordable, float TextScale, const FBox2D* Hit)
{
	const FLinearColor Outline = bAffordable ? FLinearColor(0.05f, 0.85f, 0.1f, 1.f) : FLinearColor(0.95f, 0.04f, 0.03f, 1.f);
	FCanvasTileItem Tile(Rect.Min, Rect.GetSize(), FLinearColor(0.02f, 0.02f, 0.02f, 0.85f));
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
	FCanvasBoxItem Border(Rect.Min, Rect.GetSize());
	Border.SetColor(Outline);
	Border.LineThickness = FMath::Max(3.f, 6.f * UIScale);
	Canvas->DrawItem(Border);
	// White numbers with only a fine, faint coloured outline (the user's choice; the normal outline looked thick).
	auto Number = [&](const FVector2D& Off, const FLinearColor& Colour)
	{
		FCanvasTextItem Item(Rect.GetCenter() + Off * 1.2f * UIScale, FText::FromString(Label), GEngine->GetLargeFont(), Colour);
		Item.Scale = FVector2D(TextScale * UIScale * 2.2f);
		Item.bCentreX = Item.bCentreY = true;
		Canvas->DrawItem(Item);
	};
	for (const FVector2D& Off : { FVector2D(-1, 0), FVector2D(1, 0), FVector2D(0, -1), FVector2D(0, 1) })
	{
		Number(Off, Outline.CopyWithNewOpacity(0.3f));
	}
	Number(FVector2D::ZeroVector, FLinearColor::White);
	MenuButtons.Add({ Hit ? *Hit : Rect, Which, Index });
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
	AShopRoom* Room = AShopRoom::Find(GetWorld());
	if (!Room || !Room->IsDrawable())
	{
		// Never the map or the sky behind the shop, even while the phone is still getting the room ready.
		FCanvasTileItem Back(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.02f, 0.016f, 0.013f, 1.f));
		Back.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Back);
	}
	if (Room)
	{
		// On the shelves: too expensive now = black, white and grey.
		for (int32 i = 0; i < Shop::BuyList().Num(); ++i)
		{
			const int32 Carried = Arsenal.FindSlot(Shop::BuyList()[i]);
			Room->SetAffordable(i, GM->GetEuros() >= (Carried != INDEX_NONE ? Shop::RefillPrice(Arsenal, Carried) : Shop::BuyPrice(Shop::BuyList()[i])));
		}
	}
	if (ShopTab != EShopTab::Buy)
	{
		// Lists of numbers over the shelves: darker behind them.
		FCanvasTileItem Dim(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, 0.78f));
		Dim.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Dim);
	}
	Text(TEXT("SHOP"), FVector2D(X0 + 110.f * S, 72.f * S), 2.4f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(FString::Printf(TEXT("%d \u20AC"), GM->GetEuros()), FVector2D(X1 - 100.f * S, 72.f * S), 1.7f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));

	// Tabs.
	const TCHAR* Tabs[] = { TEXT("UPGRADE"), TEXT("SELL"), TEXT("BUY") };
	for (int32 t = 0; t < 3; ++t)
	{
		const FVector2D P(W * 0.5f - 570.f * S + t * 390.f * S, 24.f * S);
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
			const bool bHas = Shop::HasUpgrade(Arsenal, Sel, Up);
			if (!bHas && Shop::HasUpgrade(Sel, Up))
			{
				continue; // BIG CASTLE: no more damage for any weapon, so there is no row for it
			}
			const int32 Level = Levels.Get(Up);
			const bool bCapped = Shop::HasMaxLevel(Sel, Up, GM->IsDamageCapped());
			const FLinearColor Col = bHas ? White : FLinearColor(0.6f, 0.6f, 0.6f, 0.7f);
			Text(Shop::UpgradeName(Sel, Up), FVector2D(X0 + 30.f * S, Y + RowH * 0.5f - 24.f * S), 1.3f, Col, false);
			Text(bHas ? Shop::UpgradeValueText(Sel, Up, Levels) : FString(TEXT("-")), FVector2D(W * 0.5f - 80.f * S, Y + RowH * 0.5f), 1.3f, Col);
			Text(bHas ? (bCapped ? FString::Printf(TEXT("Lv %d / %d"), Level, Shop::MaxCappedLevel) : FString::Printf(TEXT("Lv %d"), Level)) : FString(),
				FVector2D(W * 0.5f + 210.f * S, Y + RowH * 0.5f), 1.1f, Col);
			const bool bMax = bCapped && Level >= Shop::MaxCappedLevel;
			const int32 Cost = Shop::UpgradeCost(Sel, Level);
			const FVector2D P(X1 - 470.f * S, Y);
			const FString Label = !bHas ? FString(TEXT("-")) : bMax ? FString(TEXT("MAX")) : FString::Printf(TEXT("UPGRADE  %d \u20AC"), Cost);
			const FBox2D R(P, P + FVector2D(440.f * S, RowH));
			if (bHas && !Arsenal.CanUpgrade())
			{
				AddButton(R, TEXT("NO UPGRADES"), EMenuButton::ShopUpgrade, u, false, false, 1.2f); // the price of INSTINCT
			}
			else if (bHas && !bMax)
			{
				PriceButton(R, Label, EMenuButton::ShopUpgrade, u, GM->GetEuros() >= Cost, 1.2f);
			}
			else
			{
				AddButton(R, Label, EMenuButton::ShopUpgrade, u, false, false, 1.2f);
			}
			Y += RowH + RowGap;
		}
		// Magazines (pistol, shotgun, sniper rifle): bought one at a time.
		if (const int32 MagPrice = Shop::MagazinePrice(Sel))
		{
			const FRifleState& St = Arsenal.StateOfSlot(ShopSlot);
			Text(Sel == EWeapon::WallGun ? FString(TEXT("AMMO (1 wall)")) : FString::Printf(TEXT("MAGAZINE (%d bullets)"), St.MagazineSize), FVector2D(X0 + 30.f * S, Y + RowH * 0.5f - 24.f * S), 1.3f, White, false);
			Text(FString::Printf(TEXT("%d / %d"), St.TotalAmmo(), St.MaxTotal), FVector2D(W * 0.5f - 80.f * S, Y + RowH * 0.5f), 1.3f, White);
			const bool bFull = St.TotalAmmo() >= St.MaxTotal;
			const FVector2D P(X1 - 470.f * S, Y);
			const FBox2D R(P, P + FVector2D(440.f * S, RowH));
			if (bFull)
			{
				AddButton(R, TEXT("FULL"), EMenuButton::ShopMagazine, ShopSlot, false, false, 1.2f);
			}
			else
			{
				PriceButton(R, FString::Printf(TEXT("BUY  %d \u20AC"), MagPrice), EMenuButton::ShopMagazine, ShopSlot, GM->GetEuros() >= MagPrice, 1.2f);
			}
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
			const bool bBound = FArsenal::IsBoundItem(Sel);
			const bool bCan = !bBound && Arsenal.NumWeapons() > 1;
			AddButton(FBox2D(P, P + FVector2D(600.f * S, 110.f * S)), bCan ? FString::Printf(TEXT("SELL  +%d \u20AC"), Price) : FString(bBound ? TEXT("CAN'T BE SOLD") : TEXT("LAST WEAPON")),
				EMenuButton::ShopSell, ShopSlot, true, bCan);
		}
	}
	else
	{
		// The weapons themselves turn on the shelves of the shop's room (AShopRoom); here their names and prices, on the
		// shelves' front boards. The room is laid out by the same ShopRoomRules.
		const TArray<EWeapon>& List = Shop::BuyList();
		const bool bFree = Arsenal.FirstEmptySlot() != INDEX_NONE;
		const float ScreenW = W / S;
		const float WideW = ShopRoomRules::GridWidth(ScreenW) * S, BuyX0 = W * 0.5f - WideW * 0.5f;
		const float BuyH = RowH;
		for (int32 i = 0; i < List.Num(); ++i)
		{
			const EWeapon Wp = List[i];
			const FWeaponSpec& Spec = FWeaponSpec::Get(Wp);
			const int32 Carried = Arsenal.FindSlot(Wp);
			const bool bHave = Carried != INDEX_NONE;
			const int32 Price = bHave ? Shop::RefillPrice(Arsenal, Carried) : Shop::BuyPrice(Wp); // carried: only the missing ammo
			const FRifleState& Ammo = Arsenal.StateOfSlot(FMath::Max(0, Carried));
			const bool bFull = bHave && !Spec.IsMelee() && Ammo.TotalAmmo() >= Ammo.MaxTotal;
			const bool bAffordable = GM->GetEuros() >= Price;
			const FBox2D Cell = ShopRoomRules::Cell(i, List.Num(), ScreenW);
			const float CX = Cell.GetCenter().X * S, Y = Cell.Min.Y * S, CellW = Cell.GetSize().X * S;
			Text(Spec.Name, FVector2D(CX, Y + (ShopRoomRules::ShelfY + 21.f) * S), 0.95f, bAffordable ? White : FLinearColor(0.62f, 0.62f, 0.62f, 1.f));
			FString Desc;
			if (Spec.IsMelee())
			{
				Desc = FString::Printf(TEXT("%.0f damage"), Spec.Damage);
			}
			else if (Spec.bBuildsWall)
			{
				Desc = bHave ? FString::Printf(TEXT("%d / %d walls"), Ammo.TotalAmmo(), Ammo.MaxTotal) : FString(TEXT("raises a wall"));
			}
			else if (bHave && !bFull)
			{
				Desc = FString::Printf(TEXT("%d / %d %s"), Ammo.TotalAmmo(), Ammo.MaxTotal, Spec.IsProjectile() ? TEXT("left") : TEXT("bullets"));
			}
			else if (Spec.IsThrown() || Spec.BlastRadiusCm > 0.f)
			{
				Desc = FString::Printf(TEXT("%d x %.0f blast"), Spec.TotalAmmo, Spec.BlastDamage);
			}
			else if (Spec.Pellets > 1)
			{
				Desc = FString::Printf(TEXT("%d x %d x %.0f dmg"), Spec.TotalAmmo, Spec.Pellets, Spec.Damage);
			}
			else
			{
				Desc = FString::Printf(TEXT("%d x %.0f damage"), Spec.TotalAmmo, Spec.Damage);
			}
			Text(Desc, FVector2D(CX, Y + (ShopRoomRules::ShelfY + 52.f) * S), 0.68f, FLinearColor(0.8f, 0.8f, 0.8f, 0.95f));
			const FBox2D Plate(FVector2D(CX - CellW * 0.5f + 7.f * S, Y + ShopRoomRules::PlateY * S),
				FVector2D(CX + CellW * 0.5f - 7.f * S, Y + (ShopRoomRules::PlateY + ShopRoomRules::PlateHeight) * S));
			// The whole front board under the weapon reacts, not only the price on it.
			const FBox2D Hit(FVector2D(Plate.Min.X, Y + ShopRoomRules::ShelfY * S), Plate.Max);
			if (bHave && Shop::IsOneOnly(Wp))
			{
				AddButton(Plate, TEXT("OWNED"), EMenuButton::ShopBuy, i, false, false, 0.95f);
				continue;
			}
			if (bFull) // nothing to buy: what it holds instead of a price
			{
				AddButton(Plate, FString(), EMenuButton::ShopBuy, i, false, false, 0.8f);
				Text(FString::Printf(TEXT("%d / %d%s"), Ammo.TotalAmmo(), Ammo.MaxTotal, Spec.IsProjectile() ? TEXT("") : TEXT(" bullets")),
					Plate.GetCenter(), 0.85f, White);
				continue;
			}
			PriceButton(Plate, (bHave ? FString(TEXT("REFILL ")) : FString()) + FString::Printf(TEXT("%d \u20AC"), Price), EMenuButton::ShopBuy, i, bAffordable, bHave ? 0.8f : 1.1f, &Hit);
		}
		// Extras row under the weapons, from the left: HEAL and MAX HEALTH (every mode), then the SOLDIER (one day; he can
		// turn on you; not in Test, Castle Defence or Survival 2) or, in Castle Defence, the CASTLE MAP.
		{
			const float Y = (ShopRoomRules::GridTop + ShopRoomRules::Rows * ShopRoomRules::RowHeight + 24.f) * S;
			const FLinearColor Grey(0.8f, 0.8f, 0.8f, 0.9f), Red(1.f, 0.45f, 0.45f, 1.f), Blue(0.4f, 0.7f, 1.f, 1.f);
			struct FExtra { const TCHAR* Name; FLinearColor Color; FString What; const TCHAR* Gone; int32 Price; EMenuButton Which; float TextW = 0.f; };
			TArray<FExtra, TInlineAllocator<3>> Extras;
			const int32 HealHp = FMath::RoundToInt(Shop::HealAmount(C->GetHealth(), C->GetMaxHealth()));
			Extras.Add({ TEXT("HEAL"), Red, FString::Printf(TEXT("+40%% (+%d), once per shop"), HealHp),
				GM->IsShopHealUsed() ? TEXT("USED") : HealHp <= 0 ? TEXT("FULL") : nullptr, Shop::HealPrice, EMenuButton::ShopHeal });
			const int32 HealthLevel = C->GetMaxHealthLevel();
			Extras.Add({ TEXT("MAX HEALTH"), Red, FString::Printf(TEXT("+10%%: %.0f > %.0f"), C->GetBaseMaxHealth(), Shop::MaxHealthWith(AFPSCharacter::BaseMaxHealth, HealthLevel + 1)),
				nullptr, Shop::MaxHealthCost(HealthLevel), EMenuButton::ShopMaxHealth });
			if (GM->IsCastle())
			{
				Extras.Add({ TEXT("CASTLE MAP"), Blue, TEXT("Minimap with every flyer"), GM->HasCastleMap() ? TEXT("OWNED") : nullptr, Shop::CastleMapPrice, EMenuButton::ShopCastleMap });
			}
			else if (!GM->IsTest() && !GM->IsSurvival2() && !GM->IsGrandCastle() && !GM->IsBigCastle())
			{
				Extras.Add({ TEXT("SOLDIER ALLY"), Blue, TEXT("One mission; may turn on you"), GM->IsAllyHired() ? TEXT("HIRED") : nullptr, AllyRules::HirePrice, EMenuButton::HireAlly });
			}
			// One plate for each: what it is, and right of it its button (user's wish). The free width is shared out between them.
			const float PriceW = 215.f * S, Pad = 14.f * S;
			float Used = 0.f;
			for (FExtra& E : Extras)
			{
				float NameW = 0.f, WhatW = 0.f, TextH = 0.f;
				Canvas->TextSize(GEngine->GetLargeFont(), E.Name, NameW, TextH, 1.2f * S * 2.2f, 1.2f * S * 2.2f);
				Canvas->TextSize(GEngine->GetLargeFont(), E.What, WhatW, TextH, 0.7f * S * 2.2f, 0.7f * S * 2.2f);
				E.TextW = FMath::Max(NameW, WhatW);
				Used += Pad + E.TextW + Pad + PriceW + 8.f * S;
			}
			const float Gap = Extras.Num() > 1 ? FMath::Clamp((WideW - Used) / (Extras.Num() - 1), 8.f * S, 60.f * S) : 0.f;
			float X = W * 0.5f - (Used + Gap * (Extras.Num() - 1)) * 0.5f;
			for (const FExtra& E : Extras)
			{
				const float ButtonX = X + Pad + E.TextW + Pad, Right = ButtonX + PriceW + 8.f * S;
				FCanvasTileItem Plate(FVector2D(X, Y - 8.f * S), FVector2D(Right - X, BuyH + 16.f * S), FLinearColor(0.f, 0.f, 0.f, 0.55f));
				Plate.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Plate);
				const FBox2D R(FVector2D(ButtonX, Y), FVector2D(ButtonX + PriceW, Y + BuyH));
				if (E.Gone)
				{
					AddButton(R, E.Gone, E.Which, 0, false, false, 1.05f);
				}
				else
				{
					PriceButton(R, FString::Printf(TEXT("%d \u20AC"), E.Price), E.Which, 0, GM->GetEuros() >= E.Price, 1.1f);
				}
				Text(E.Name, FVector2D(X + Pad, Y + 2.f * S), 1.2f, E.Color, false);
				Text(E.What, FVector2D(X + Pad, Y + BuyH * 0.6f), 0.7f, Grey, false);
				X = Right + Gap;
			}
		}
		const FString Hint = !bFree ? FString(TEXT("All 4 slots are full: sell a weapon to make room"))
			: (GM->IsInStartShop() && !GM->IsSurvival() && !GM->IsSurvival2() && !GM->IsGrandCastle() && !GM->IsTest()) ? FString(TEXT("The shotgun and sniper rifle are free: they lie on the ground ahead of you")) : FString();
		if (!Hint.IsEmpty())
		{
			Text(Hint, FVector2D(W * 0.5f, 141.f * S), 0.8f, Accent);
		}
	}
	DrawNotice(ShopTab == EShopTab::Buy ? 906.f * S : H * 0.83f);
	if ((GM->IsSurvival2() || GM->IsBigCastle() || GM->IsCastle()) && GM->GetMatchState() == ELakeMatchState::DayEnd && !GM->IsCastleVictory())
	{
		// Survival 2 between waves / Castle Defence between days: jump straight into the next wave from the shop, or open the wave menu.
		const float Gap = 20.f * S;
		const float MenuW = 280.f * S, NextW = 540.f * S, BtnH = 96.f * S;
		const float BX0 = W * 0.5f - (MenuW + Gap + NextW) * 0.5f;
		const float BY = H * 0.87f;
		AddButton(FBox2D(FVector2D(BX0, BY), FVector2D(BX0 + MenuW, BY + BtnH)), TEXT("MENU"), EMenuButton::Back, 0, false);
		const FBox2D NextRect(FVector2D(BX0 + MenuW + Gap, BY), FVector2D(BX0 + MenuW + Gap + NextW, BY + BtnH));
		AddButton(NextRect, GM->IsCastle() ? TEXT("NEXT DAY") : TEXT("NEXT WAVE"), EMenuButton::NextDay, 0, true);
		NewGameRect = NextRect;
		return;
	}
	const FVector2D Size(560.f * S, 96.f * S);
	const FVector2D P(W * 0.5f - Size.X * 0.5f, H * 0.87f);
	AddButton(FBox2D(P, P + Size), GM->IsInStartShop() ? TEXT("START") : GM->HasShopBeforeDay() ? TEXT("CONTINUE") : TEXT("BACK"), EMenuButton::Back, 0, true);
	NewGameRect = FBox2D(P, P + Size);
	if (GM->IsTutorial())
	{
		DrawTutorialShop(GM, C);
	}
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

	// On-screen keyboard (the real keyboard works too). A code only needs digits: a keypad.
	const bool bCode = Screen == EMenuScreen::JoinCode;
	const TCHAR* Letters[] = { TEXT("1234567890"), TEXT("qwertyuiop"), TEXT("asdfghjkl"), TEXT("zxcvbnm") };
	const TCHAR* Keypad[] = { TEXT("123"), TEXT("456"), TEXT("789"), TEXT("0") };
	const TCHAR* const* Rows = bCode ? Keypad : Letters;
	const float KeyW = (bCode ? 200.f : 150.f) * S, KeyH = (bCode ? 96.f : 100.f) * S, Gap = 10.f * S;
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
	const bool bPhoneKeys = !bCode && PhoneKeyboard::IsShown();
	struct FWide { const TCHAR* Label; EMenuButton Button; int32 Index; float Width; bool bPrimary; };
	const FWide Bottom[] = {
		{ TEXT("SHIFT"), EMenuButton::KeyShift, 0, 230.f, bShift },
		{ TEXT("SPACE"), EMenuButton::Key, int32(TEXT(' ')), bPhoneKeys ? 270.f : 440.f, false },
		{ TEXT("DELETE"), EMenuButton::KeyBackspace, 0, 260.f, false },
		{ TEXT("OK"), EMenuButton::KeyOk, 0, 230.f, true },
		{ TEXT("BACK"), EMenuButton::Back, 0, 230.f, false },
		{ TEXT("MY KEYBOARD"), EMenuButton::PhoneKeyboard, 0, bPhoneKeys ? 400.f : 0.f, false },
	};
	float Total = 0.f;
	for (const FWide& B : Bottom)
	{
		if (B.Width <= 0.f || (bCode && (B.Button == EMenuButton::KeyShift || B.Button == EMenuButton::Key)))
		{
			continue; // no shift / space in a code
		}
		Total += B.Width * S + Gap;
	}
	float X = W * 0.5f - (Total - Gap) * 0.5f;
	for (const FWide& B : Bottom)
	{
		if (B.Width <= 0.f || (bCode && (B.Button == EMenuButton::KeyShift || B.Button == EMenuButton::Key)))
		{
			continue;
		}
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
	// Each map has its own saved games. In a game only those of its map are offered; the main menu, where no map is
	// chosen yet, has a tab for each.
	static const TCHAR* Tabs[] = { TEXT("LAKE"), TEXT("CASTLE DEFENCE"), TEXT("SURVIVAL") };
	const bool bInGame = GM && GM->GetMatchState() != ELakeMatchState::Menu;
	if (bInGame)
	{
		LoadTab = int32(GM->GetSaveKind());
		Text(Tabs[LoadTab], FVector2D(W * 0.5f, H * 0.16f), 1.6f, White);
	}
	const float TabW = 480.f * S, TabGap = 20.f * S;
	for (int32 t = 0; t < 3 && !bInGame; ++t)
	{
		const FVector2D P(W * 0.5f - 1.5f * TabW - TabGap + t * (TabW + TabGap), H * 0.13f);
		AddButton(FBox2D(P, P + FVector2D(TabW, 96.f * S)), Tabs[t], EMenuButton::LoadTab, t, LoadTab == t, true, 1.2f);
	}
	// Two columns of six, newest first.
	constexpr int32 Rows = 6;
	const float RowW = 860.f * S, ColGap = 20.f * S, Top = H * 0.13f + 120.f * S;
	TArray<int32> Shown;
	for (int32 i = 0; i < Saves.Num(); ++i)
	{
		if (int32(Saves[i].GetKind()) == LoadTab && Shown.Num() < ULakeSaveGame::MaxEntries)
		{
			Shown.Add(i);
		}
	}
	const bool bTwoColumns = Shown.Num() > Rows;
	for (int32 n = 0; n < Shown.Num(); ++n)
	{
		const float X = bTwoColumns ? W * 0.5f + (n < Rows ? -RowW - ColGap * 0.5f : ColGap * 0.5f) : W * 0.5f - RowW * 0.5f;
		const FVector2D P(X, Top + (n % Rows) * 104.f * S);
		AddButton(FBox2D(P, P + FVector2D(RowW, 96.f * S)), Saves[Shown[n]].Describe(), EMenuButton::LoadEntry, Shown[n], n == 0, true, 1.f);
	}
	if (Shown.Num() == 0)
	{
		Text(TEXT("No saved games here yet"), FVector2D(W * 0.5f, H * 0.45f), 1.4f, White);
	}
	DrawNotice(H * 0.85f);
	const FVector2D Size(560.f * S, 96.f * S);
	const FVector2D P(W * 0.5f - Size.X * 0.5f, H * 0.89f);
	AddButton(FBox2D(P, P + Size), TEXT("BACK"), EMenuButton::Back, 0, Shown.Num() == 0);
	NewGameRect = FBox2D(P, P + Size);
}

void AFPSHUD::DrawDayInfo(const ALakeGameMode* GM)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (GM->IsMultiCastle() || GM->IsMultiLabyrinth())
	{
		return; // (DrawMultiBoard: the same on both phones)
	}
	if (GM->IsBossVictoryBanner())
	{
		OutlinedText(TEXT("VICTORY!"), FVector2D(W * 0.5f, H * 0.26f), 4.2f, FLinearColor(1.f, 0.88f, 0.18f, 1.f), FLinearColor(0.15f, 0.05f, 0.f, 0.95f));
	}
	const FDayClock& Day = GM->GetDayClock();
	const FWaveRun& Waves = GM->GetWaves();
	if (GM->IsLabyrinth())
	{
		const FLinearColor Gold(1.f, 0.88f, 0.35f, 1.f), Dark(0.f, 0.f, 0.f, 0.88f);
		OutlinedText(FString::Printf(TEXT("LABYRINTH %d"), GM->GetLabyrinthLevel()),
			FVector2D(W * 0.5f, 44.f * UIScale), 1.85f, Gold, Dark);
		OutlinedText(FRunStats::FormatExact(GM->GetLabyrinthElapsed()),
			FVector2D(W * 0.5f, 104.f * UIScale), 1.35f, FLinearColor::White, Dark);
		if (const double Rec = GM->GetLabyrinthBestTime(GM->GetLabyrinthLevel()); Rec > 0.0)
		{
			OutlinedText(TEXT("RECORD: ") + FRunStats::FormatExact(Rec),
				FVector2D(W * 0.5f, 150.f * UIScale), 0.85f, Gold, Dark);
		}
		// Its enemies: how many are still to be killed, and which kind comes next.
		if (!GM->IsLabyrinthEscaped())
		{
			const LabyrinthFoes::FRun& Foes = GM->GetLabyrinthFoes();
			const int32 Left = GM->GetLabyrinthFoesLeft();
			LabyrinthFoes::EFoe Next = LabyrinthFoes::EFoe::Count;
			const float In = Foes.NextKindIn(Next);
			FString Line = Left > 0 ? FString::Printf(TEXT("ENEMIES LEFT: %d"), Left) : FString(TEXT("ALL ENEMIES DEFEATED"));
			if (In > 0.f)
			{
				const int32 Seconds = FMath::CeilToInt(In);
				Line += FString::Printf(TEXT("   |   %s IN %d:%02d"), LabyrinthFoes::Name(Next), Seconds / 60, Seconds % 60);
			}
			else if (In == 0.f)
			{
				Line += FString::Printf(TEXT("   |   NEXT: %s"), LabyrinthFoes::Name(Next));
			}
			OutlinedText(Line, FVector2D(W * 0.5f, 190.f * UIScale), 0.95f, Left > 0 ? FLinearColor(1.f, 0.5f, 0.4f, 1.f) : FLinearColor(0.45f, 1.f, 0.35f, 1.f), Dark);
			if (!GM->GetLabyrinthNews().IsEmpty())
			{
				const float Scale = FMath::Min(2.1f, 2.1f * 46.f / FMath::Max(1, GM->GetLabyrinthNews().Len()));
				OutlinedText(GM->GetLabyrinthNews(), FVector2D(W * 0.5f, H * 0.33f), Scale, GM->IsLabyrinthNewsGood() ? FLinearColor(0.45f, 1.f, 0.35f, 1.f) : FLinearColor(1.f, 0.25f, 0.15f, 1.f), Dark);
			}
		}
		// The level's name while one sets off.
		if (GM->GetLabyrinthElapsed() < 4.0 && GM->GetLabyrinthNews().IsEmpty())
		{
			OutlinedText(LabyrinthRules::LevelTitle(GM->GetLabyrinthLevel()), FVector2D(W * 0.5f, H * 0.3f), 2.2f, Gold, Dark);
		}
		// The keys of this level: filled in once taken.
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsLabyrinth())
		{
			DrawLabyrinthKeys(GM->GetLabyrinthLevel(), uint32(Lake->GetLabyrinthRun().Held));
		}
		if (!GM->GetLabyrinthMessage().IsEmpty() && !GM->IsLabyrinthEscaped())
		{
			const int32 Key = GM->GetLabyrinthMessageKey();
			OutlinedText(GM->GetLabyrinthMessage(), FVector2D(W * 0.5f, H * 0.42f), 1.9f, Key >= 0 ? FLinearColor::LerpUsingHSV(LabyrinthThemes::KeyColor(Key), FLinearColor::White, 0.25f) : FLinearColor::White, Dark);
		}
		if (GM->IsLabyrinthEscaped())
		{
			OutlinedText(TEXT("ESCAPED!"), FVector2D(W * 0.5f, H * 0.25f), 3.4f, Gold, Dark);
		}
		DrawBowGiantBar(GM);
		return;
	}
	if (GM->IsCastle())
	{
		const int32 CDay = GM->GetCastleDay();
		const bool bPrep = GM->IsCastlePrep();
		const FString Line1 = bPrep
			? FString::Printf(TEXT("DAY %d BEGINS IN %ds   |   KILLS: %d"), CDay, FMath::CeilToInt(GM->GetCastlePrepLeft()), GM->GetKills())
			: FString::Printf(TEXT("DAY %d  -  WAVE %d / %d   |   KILLS: %d"), CDay, GM->GetCastleWaveInDay(), CastleSurvivalRules::WavesPerDay, GM->GetKills());
		// Smaller on squarer screens (16:9 and below), where it would run into the health number.
		const float Line1Scale = 1.9f * FMath::Clamp(W / FMath::Max(1.f, H) / 2.15f, 0.55f, 1.f);
		OutlinedText(Line1, FVector2D(W * 0.5f, 44.f * UIScale), Line1Scale, FLinearColor(1.f, 0.90f, 0.35f, 1.f), FLinearColor(0.06f, 0.10f, 0.22f, 0.92f));
		const FString Line2 = FString::Printf(TEXT("DAY %d OF %d"), CDay, CastleSurvivalRules::Days);
		OutlinedText(Line2, FVector2D(W * 0.5f, 102.f * UIScale), 1.05f, FLinearColor(0.96f, 0.96f, 0.94f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.88f));
		if (GM->IsCastleSwiftWave())
		{
			OutlinedText(TEXT("SWIFT WAVE: fast but fragile flyers!"), FVector2D(W * 0.5f, 148.f * UIScale), 0.95f, FLinearColor(0.4f, 1.f, 1.f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.85f));
		}
		const int32 Wave = bPrep ? 0 : GM->GetCastleWave();
		if (Wave == 0)
		{
			OutlinedText(TEXT("Pick up weapons from the courtyard floor"), FVector2D(W * 0.5f, 148.f * UIScale), 0.85f, FLinearColor(0.75f, 0.95f, 1.f, 0.95f), FLinearColor(0.f, 0.f, 0.f, 0.8f));
		}
		return;
	}
	if (GM->IsBigCastle())
	{
		FString Room = TEXT("BIG CASTLE  -  FLOOR 1");
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			if (const APawn* P = GetOwningPawn())
			{
				const FVector Local = Lake->ToMetres(P->GetActorLocation());
				Room = BigCastleLayout::RoomLabelAt(Local);
			}
		}
		OutlinedText(FString::Printf(TEXT("WAVE %d   |   KILLS: %d"), Day.Day, GM->GetKills()), FVector2D(W * 0.5f, 40.f * UIScale), 1.75f, FLinearColor(1.f, 0.78f, 0.34f, 1.f), FLinearColor(0.05f, 0.04f, 0.04f, 0.92f));
		OutlinedText(BigCastleRules::RecordLine(GM->GetBigCastleBest()), FVector2D(W * 0.5f, 94.f * UIScale), 1.0f, FLinearColor(0.95f, 0.95f, 0.95f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.88f));
		OutlinedText(Room, FVector2D(W * 0.5f, 134.f * UIScale), 0.85f, FLinearColor(0.92f, 0.88f, 0.80f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.88f));
		if (GM->IsWaveCleared())
		{
			Text(FString::Printf(TEXT("WAVE %d CLEARED - SHOP!"), Day.Day), FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
		return;
	}
	if (GM->IsGrandCastle())
	{
		DrawGrandInfo(GM);
		return;
	}
	if (GM->IsSurvival2())
	{
		OutlinedText(FString::Printf(TEXT("WAVE %d   |   KILLS: %d"), Day.Day, GM->GetKills()),
			FVector2D(W * 0.5f, 44.f * UIScale), 1.9f, FLinearColor(1.f, 0.88f, 0.25f, 1.f), FLinearColor(0.06f, 0.07f, 0.09f, 0.92f));
		OutlinedText(FString::Printf(TEXT("RECORD: %d KILLS"), GM->GetSurvival2Best()),
			FVector2D(W * 0.5f, 102.f * UIScale), 1.05f, FLinearColor(0.95f, 0.95f, 0.95f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.88f));
		if (GM->IsWaveCleared())
		{
			Text(FString::Printf(TEXT("WAVE %d CLEARED - SHOP!"), Day.Day), FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
		return;
	}
	if (GM->IsTutorial())
	{
		return; // DrawTutorial
	}
	if (GM->IsTest())
	{
		OutlinedText(TEXT("TEST"), FVector2D(W * 0.5f, 50.f * UIScale), 2.4f, FLinearColor(0.f, 0.f, 0.f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.55f));
		const int32 Total = GM->GetTestTotal();
		if (Total > 0)
		{
			Text(FString::Printf(TEXT("Killed %d / %d"), FMath::Min(GM->GetTestKilled(), Total), Total), FVector2D(W * 0.5f, 112.f * UIScale), 1.4f, White);
		}
		else
		{
			Text(TEXT("0 enemies"), FVector2D(W * 0.5f, 112.f * UIScale), 1.2f, White);
		}
		if (GM->GetAllKilledTime() >= 0.f)
		{
			Text(TEXT("ALL ENEMIES KILLED!"), FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
		return;
	}
	// "Mission 1" in big black letters at the top, how many of its enemies are killed under it (no timer).
	OutlinedText(FString::Printf(TEXT("%s %d"), GM->IsSurvival() ? TEXT("Wave") : TEXT("Mission"), Day.Day), FVector2D(W * 0.5f, 50.f * UIScale), 2.4f, FLinearColor(0.f, 0.f, 0.f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.55f));
	if (GM->IsSurvival())
	{
		// No clock: the kills so far (the survival highscore) instead.
		OutlinedText(FString::Printf(TEXT("KILLS: %d"), GM->GetKills()), FVector2D(W * 0.5f, 122.f * UIScale), 1.7f, FLinearColor(1.f, 0.85f, 0.15f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		if (GM->IsWaveCleared())
		{
			Text(SurvivalRules::ShopAfter(Day.Day) && !GM->IsMulti() && !GM->IsNothingness() ? FString::Printf(TEXT("WAVE %d CLEARED - SHOP!"), Day.Day) : FString::Printf(TEXT("WAVE %d CLEARED"), Day.Day),
				FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
		return;
	}
	const bool bEndless = Waves.Plan.bEndless; // the last day's waves go on until its main enemy is dead: nothing to count down
	Text(bEndless ? FString::Printf(TEXT("Killed %d"), Waves.Killed) : FString::Printf(TEXT("Killed %d / %d"), FMath::Min(Waves.Killed, Waves.Total()), Waves.Total()),
		FVector2D(W * 0.5f, 112.f * UIScale), 1.4f, White);
	if (bEndless && Waves.Current())
	{
		Text(FString::Printf(TEXT("Wave %d"), Waves.Wave + 1), FVector2D(W * 0.5f, 158.f * UIScale), 0.85f, FLinearColor(1.f, 1.f, 1.f, 0.75f));
	}
	else if (Waves.WaveNumber() > 0)
	{
		Text(FString::Printf(TEXT("Wave %d / %d"), Waves.WaveNumber(), Waves.Plan.NumWaves()), FVector2D(W * 0.5f, 158.f * UIScale), 0.85f, FLinearColor(1.f, 1.f, 1.f, 0.75f));
	}
	// The day's enemies outside the waves.
	TArray<FString> Extras;
	if (const int32 HutLeft = GM->GetHutArchersLeft())
	{
		Extras.Add(FString::Printf(TEXT("Archers in the hut on legs: %d left"), HutLeft));
	}
	if (Extras.Num() > 0)
	{
		Text(FString::Join(Extras, TEXT("  -  ")), FVector2D(W * 0.5f, 194.f * UIScale), 0.85f, FLinearColor(1.f, 0.85f, 0.35f, 1.f));
	}
	DrawBowGiantBar(GM);
	if (const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn()); C && C->GetRage().Percent() > 0 && GM->GetAllKilledTime() < 0.f)
	{
		// Rage: the extra damage now, big and white with a thin red edge.
		const FString Extra = FString::Printf(TEXT("+%d%%"), C->GetRage().Percent());
		const FVector2D At(W * 0.5f, 322.f * UIScale);
		auto Round = [&](float Away, const FLinearColor& Color)
		{
			for (int32 i = 0; i < 8; ++i)
			{
				const float A = UE_TWO_PI * i / 8.f;
				OutlinedText(Extra, At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Away * UIScale, 3.6f, Color, Color.CopyWithNewOpacity(0.f));
			}
		};
		Round(4.5f, FLinearColor(0.9f, 0.02f, 0.01f, 1.f));
		Round(1.8f, FLinearColor::White); // bold: the font's thin strokes would drown in the red
	}
	if (GM->GetAllKilledTime() >= 0.f && !GM->IsBossVictoryBanner())
	{
		Text(TEXT("ALL ENEMIES KILLED!"), FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
	}
}

void AFPSHUD::DrawGrandInfo(const ALakeGameMode* GM)
{
	namespace G = GrandSurvival;
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = UIScale;
	const G::FRun& Run = GM->GetGrandRun();
	const G::FFloor& Floor = G::Floor(Run.FloorIndex);
	const FLinearColor Gold(1.f, 0.86f, 0.38f, 1.f), Dark(0.f, 0.f, 0.f, 0.88f);
	auto Bar = [&](const FVector2D& Centre, const FVector2D& Size, float Share, const FLinearColor& Color)
	{
		const FVector2D P = Centre - Size * 0.5f, Border(3.f * S, 3.f * S);
		FCanvasTileItem Back(P - Border, Size + Border * 2.f, FLinearColor(0.f, 0.f, 0.f, 0.7f));
		Back.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Back);
		FCanvasTileItem Fill(P, FVector2D(Size.X * FMath::Clamp(Share, 0.f, 1.f), Size.Y), Color);
		Fill.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Fill);
	};
	// The score, the biggest thing up there; what the floor makes of every point, and the time.
	OutlinedText(G::Points(Run.Score), FVector2D(W * 0.5f, 46.f * S), 2.3f, Gold, Dark);
	OutlinedText(FString::Printf(TEXT("%s   POINTS x%d   |   %s"), Floor.Name, Floor.Multiplier, *G::Clock(int32(Run.Seconds))), FVector2D(W * 0.5f, 104.f * S), 1.05f, FLinearColor::White, Dark);
	// The chain: how much more the next kill is worth, and how long there is for it.
	if (Run.Chain >= 1)
	{
		const float Next = G::ChainFactor(Run.Chain + 1);
		OutlinedText(FString::Printf(TEXT("CHAIN %d   next kill x%.1f"), Run.Chain, Next), FVector2D(W * 0.5f, 146.f * S), 0.95f, FLinearColor(1.f, 0.62f, 0.2f, 1.f), Dark);
		Bar(FVector2D(W * 0.5f, 174.f * S), FVector2D(260.f, 9.f) * S, Run.ChainLeft / G::ChainSeconds, FLinearColor(1.f, 0.55f, 0.1f, 0.95f));
	}
	else if (GM->GetGrandBest().Score > 0)
	{
		OutlinedText(TEXT("RECORD: ") + G::Points(GM->GetGrandBest().Score), FVector2D(W * 0.5f, 146.f * S), 0.85f, Gold, Dark);
	}
	const AFPSCharacter* C = Cast<AFPSCharacter>(GetOwningPawn());
	if (C && C->GetFuryLeft() > 0.f)
	{
		const FLinearColor Red(1.f, 0.2f, 0.1f, 1.f);
		OutlinedText(FString::Printf(TEXT("FURY: DAMAGE x%d"), FMath::RoundToInt(G::FuryFactor)), FVector2D(W * 0.5f, H * 0.855f), 1.3f, Red, Dark);
		Bar(FVector2D(W * 0.5f, H * 0.855f + 34.f * S), FVector2D(300.f, 12.f) * S, C->GetFuryLeft() / G::FurySeconds, Red);
	}
	if (!GM->GetGrandNews().IsEmpty())
	{
		// (Between what stands under the map and the crosshair.)
		const float Scale = FMath::Min(1.8f, 1.8f * 50.f / FMath::Max(1, GM->GetGrandNews().Len()));
		OutlinedText(GM->GetGrandNews(), FVector2D(W * 0.5f, FMath::Max(H * 0.385f, 412.f * S)), Scale, GM->IsGrandNewsGood() ? FLinearColor(0.45f, 1.f, 0.35f, 1.f) : FLinearColor(1.f, 0.25f, 0.15f, 1.f), Dark);
	}
	if (!GM->GetGrandTaken().IsEmpty())
	{
		OutlinedText(GM->GetGrandTaken(), FVector2D(W * 0.5f, H * 0.76f), 1.25f, FLinearColor(0.75f, 0.95f, 1.f, 1.f), Dark);
	}
	DrawBowGiantBar(GM);
}

void AFPSHUD::DrawBowGiantBar(const ALakeGameMode* GM)
{
	const AEnemyCreature* Giant = GM->GetLakeBowGiant();
	const AEnemyCreature* Axe = GM->IsLabyrinth() ? GM->GetLabyrinthBrute() : GM->GetGrandBoss();
	const AEnemyBase* Boss = Giant ? static_cast<const AEnemyBase*>(Giant) : Axe ? static_cast<const AEnemyBase*>(Axe) : GM->GetLakeCrocodile(); // (only ever one)
	if (!Boss)
	{
		return;
	}
	// Under the day / killed / wave lines, in the top middle.
	// (In a labyrinth under the line of enemies left, and under the keys where there are any.)
	const float Top = !GM->IsLabyrinth() ? (Axe ? 226.f : 203.f) : LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(GM->GetLabyrinthLevel())).Keys.Num() > 0 ? 306.f : 238.f;
	DrawBossBar(*Boss, Giant ? TEXT("Giant with bow") : Axe ? TEXT("Red brute with the axe") : TEXT("Crocodile"), Top, Giant ? Giant->GetBowBrain().Drumsticks : 0);
}

void AFPSHUD::DrawLabyrinthKeys(int32 Level, uint32 Held)
{
	const int32 NumKeys = LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(Level)).Keys.Num();
	if (NumKeys <= 0)
	{
		return;
	}
	const float Size = 52.f * UIScale, Gap = 18.f * UIScale, KeyY = 222.f * UIScale;
	const float KeyX = Canvas->ClipX * 0.5f - (NumKeys * Size + (NumKeys - 1) * Gap) * 0.5f;
	for (int32 i = 0; i < NumKeys; ++i)
	{
		const FVector2D P(KeyX + i * (Size + Gap), KeyY);
		const bool bHeld = (Held >> i) & 1;
		FLinearColor C = LabyrinthThemes::KeyColor(i);
		C.A = bHeld ? 1.f : 0.16f;
		FCanvasTileItem Fill(P, FVector2D(Size, Size), C);
		Fill.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Fill);
		FCanvasBoxItem Box(P, FVector2D(Size, Size));
		Box.SetColor(bHeld ? FLinearColor::White : FLinearColor(C.R, C.G, C.B, 0.8f));
		Box.LineThickness = 3.f;
		Canvas->DrawItem(Box);
	}
	Text(TEXT("KEYS"), FVector2D(KeyX - 62.f * UIScale, KeyY + Size * 0.5f), 0.8f, FLinearColor::White);
}

void AFPSHUD::DrawBossBar(const AEnemyBase& Boss, const FString& Name, float Top, int32 Drumsticks)
{
	const float W = Canvas->ClipX, S = UIScale;
	OutlinedText(Name, FVector2D(W * 0.5f, Top * S), 1.1f, FLinearColor(1.f, 0.86f, 0.55f, 1.f), FLinearColor(0.12f, 0.03f, 0.f, 0.95f));
	const FVector2D Size(460.f * S, 24.f * S);
	const FVector2D P(W * 0.5f - Size.X * 0.5f, (Top + 25.f) * S);
	const float Border = 3.f * S;
	auto Bar = [&](const FVector2D& At, const FVector2D& Extent, const FLinearColor& Color)
	{
		FCanvasTileItem Tile(At, Extent, Color);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};
	Bar(P - FVector2D(Border, Border), Size + FVector2D(Border, Border) * 2.f, FLinearColor(0.f, 0.f, 0.f, 0.75f));
	const float Frac = FMath::Clamp(Boss.GetHealth() / FMath::Max(Boss.GetMaxHealth(), 1.f), 0.f, 1.f);
	Bar(P, FVector2D(Size.X * Frac, Size.Y), FLinearColor(0.78f, 0.07f, 0.04f, 1.f));
	Bar(P, FVector2D(Size.X * Frac, Size.Y * 0.35f), FLinearColor(1.f, 0.4f, 0.3f, 0.5f));
	// The drumsticks he still has: a brown blob of meat on a white bone each, right of the bar.
	for (int32 i = 0; i < Drumsticks; ++i)
	{
		const FVector2D C(P.X + Size.X + (26.f + 27.f * i) * S, P.Y + Size.Y * 0.5f);
		const FVector2D Knob = C + FVector2D(7.f, 10.f) * S;
		Triangle(C + FVector2D(-3.f, 3.f) * S, C + FVector2D(3.f, -3.f) * S, Knob + FVector2D(2.f, 0.f) * S, White);
		Circle(Knob, 3.5f * S, White, 10);
		Circle(C - FVector2D(2.f, 4.f) * S, 9.f * S, FLinearColor(0.f, 0.f, 0.f, 0.7f), 14);
		Circle(C - FVector2D(2.f, 4.f) * S, 7.5f * S, FLinearColor(0.62f, 0.27f, 0.07f, 1.f), 14);
	}
}

void AFPSHUD::DrawBriefing(const ALakeGameMode* GM)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	// CONTINUE; after a load the SHOP too, side by side.
	auto BriefingButtons = [&](float Top)
	{
		const FVector2D Size(620.f * UIScale, 110.f * UIScale);
		const bool bShop = GM->HasShopBeforeDay();
		const float ShopW = 400.f * UIScale, Gap = 24.f * UIScale;
		FVector2D P(W * 0.5f - (Size.X + (bShop ? ShopW + Gap : 0.f)) * 0.5f, Top);
		if (bShop)
		{
			AddButton(FBox2D(P, P + FVector2D(ShopW, Size.Y)), TEXT("SHOP"), EMenuButton::Shop, 0, false, true, 1.8f);
			P.X += ShopW + Gap;
		}
		AddButton(FBox2D(P, P + Size), TEXT("CONTINUE"), EMenuButton::BriefingContinue, 0, true, true, 1.8f);
		NewGameRect = FBox2D(P, P + Size);
	};
	if (GM->IsCastle())
	{
		// Castle Defence: every wave of the day with its flyers' health (and the giant / grab warnings in red).
		const int32 Day = GM->GetCastleDay();
		Text(FString::Printf(TEXT("DAY %d OF THE SIEGE"), Day), FVector2D(W * 0.5f, H * 0.08f), 2.6f, FLinearColor(1.f, 0.85f, 0.35f));
		Text(TEXT("Flying enemies coming over the mountains today:"), FVector2D(W * 0.5f, H * 0.16f), 1.15f, White);
		const TArray<CastleSurvivalRules::FBriefingLine> Lines = CastleSurvivalRules::DayBriefing(Day, GM->GetCastleSwiftWaveInDay(), FGameSettings::Get().EnemyCountScale());
		float Y = H * 0.23f;
		const float Step = FMath::Min(62.f * UIScale, H * 0.47f / FMath::Max(1, Lines.Num()));
		for (const CastleSurvivalRules::FBriefingLine& L : Lines)
		{
			OutlinedText(L.Text, FVector2D(W * 0.5f, Y), 0.95f, L.bWarning ? FLinearColor(1.f, 0.45f, 0.35f, 1.f) : FLinearColor::White,
				FLinearColor(0.f, 0.f, 0.f, 0.9f));
			Y += Step;
		}
		FString Extra = FString::Printf(TEXT("%.0f s of calm first to pick up weapons  -  big or small wings is random for each flyer"),
			CastleSurvivalRules::DayPrepSeconds);
		if (CastleSurvivalRules::ShopAfterDay(Day))
		{
			Extra += TEXT("  -  the SHOP opens after this day");
		}
		Text(Extra, FVector2D(W * 0.5f, H * 0.73f), 0.8f, FLinearColor(0.85f, 0.85f, 0.85f, 0.95f));
		BriefingButtons(H * 0.79f);
		return;
	}
	const FLevelPlan& Plan = GM->GetWaves().Plan;
	Text(FString::Printf(TEXT("MISSION %d"), Plan.Level), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(Plan.Level >= LevelPlans::MaxLakeDays ? TEXT("The last mission. Kill:") : TEXT("To complete this mission, kill:"), FVector2D(W * 0.5f, H * 0.2f), 1.3f, White);
	TArray<FString> Lines = Plan.ObjectiveLines();
	if (Plan.bEndless)
	{
		// One line per wave of the round.
		Lines.Reset();
		for (const FWave& Wave : Plan.Waves)
		{
			FLevelPlan One;
			One.Waves.Add(Wave);
			Lines.Add((Lines.Num() ? TEXT("then ") : TEXT("")) + FString::Join(One.ObjectiveLines(), TEXT(" + ")));
		}
		Lines.Add(TEXT("... again and again, + archers in the hut on legs"));
	}
	float Y = H * 0.28f;
	const float Step = FMath::Min(70.f * UIScale, H * (Plan.Level >= LevelPlans::MaxLakeDays ? 0.28f : Plan.HutArchers > 0 ? 0.32f : 0.34f) / FMath::Max(1, Lines.Num()));
	for (const FString& L : Lines)
	{
		OutlinedText(L, FVector2D(W * 0.5f, Y), Lines.Num() > 5 ? 1.2f : 1.6f, FLinearColor::White, FLinearColor(0.75f, 0.05f, 0.03f, 0.9f));
		Y += Step;
	}
	if (Plan.Level >= LevelPlans::MaxLakeDays)
	{
		// The last day's bosses, who come on top of the waves.
		OutlinedText(FString::Printf(TEXT("+ the GIANT WITH BOW: %d HP, one arrow kills, shoots across the whole map"), FMath::RoundToInt(BowGiantRules::Health() * LevelPlans::LakeHealthFactor)),
			FVector2D(W * 0.5f, H * 0.575f), 0.95f, FLinearColor(1.f, 0.45f, 0.35f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		const FString Brute = FString::Printf(TEXT("then %d FIRE BREATHERS: %d HP each, and once they are dead the BRUTE WITH THE AXE: %d HP, one blow kills"), CastleSurvivalRules::FireFlyer::LakeCount,
			FMath::RoundToInt(CastleSurvivalRules::FireFlyer::Health(CastleSurvivalRules::FireFlyer::LakeWave) * LevelPlans::LakeHealthFactor),
			FMath::RoundToInt(CastleSurvivalRules::BossBrute::Health * LevelPlans::LakeHealthFactor));
		OutlinedText(Brute,
			FVector2D(W * 0.5f, H * 0.617f), 0.95f, FLinearColor(1.f, 0.45f, 0.35f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
	}
	FString Extra = FString::Printf(TEXT("%d enemies in all, in %d waves: %s"), Plan.Total(), Plan.NumWaves(), *Plan.NextWaveText());
	if (Plan.bEndless)
	{
		Extra = TEXT("The waves and the archers keep coming until the brute with the axe is dead  -  then beware of the lake behind you: its crocodile is the last enemy");
	}
	if (const float Calm = Plan.Waves[0].Delay; Calm > 0.f)
	{
		Extra += FString::Printf(TEXT("  -  %.0f s of calm first"), Calm);
	}
	if (Plan.HutArchers > 0)
	{
		OutlinedText(FString::Printf(TEXT("OBJECTIVE: defeat all %d archers in the hut on chicken legs, across the lake"), Plan.HutArchers), FVector2D(W * 0.5f, H * 0.618f), 1.1f,
			FLinearColor(1.f, 0.85f, 0.35f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
	}
	Text(Extra, FVector2D(W * 0.5f, H * 0.66f), 0.85f, FLinearColor(0.85f, 0.85f, 0.85f, 0.95f));
	if (GM->GetAllies().GunnerHelps(Plan.Level))
	{
		const bool bFallen = GM->HasGunnerFallen();
		Text(bFallen ? TEXT("Your machine gunner has fallen: he only comes back in a new game from mission 1")
			: TEXT("A machine gunner ally covers your back the whole mission (this mission only)"),
			FVector2D(W * 0.5f, H * 0.71f), 0.85f, bFallen ? FLinearColor(1.f, 0.4f, 0.3f, 1.f) : FLinearColor(0.15f, 1.f, 0.25f, 1.f));
	}
	else if (Plan.bFighter)
	{
		Text(TEXT("An ally fighter waits for you across the lake (this mission only)"), FVector2D(W * 0.5f, H * 0.71f), 0.85f, FLinearColor(0.15f, 1.f, 0.25f, 1.f));
	}
	BriefingButtons(H * 0.78f);
}

void AFPSHUD::DrawAllyBar(const FVector& Head, float Health, float MaxHealth, const FString& Label, const FLinearColor& Color)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FVector OnScreen = Project(Head);
	const APawn* Pawn = GetOwningPawn();
	const float Dist = Pawn ? FVector::Dist(Head, Pawn->GetActorLocation()) : 0.f;
	if (OnScreen.Z <= 0.f || Dist > 6000.f || OnScreen.X < 0.f || OnScreen.X > W || OnScreen.Y < 0.f || OnScreen.Y > H)
	{
		return;
	}
	const FVector2D BarSize(120.f * UIScale, 12.f * UIScale);
	const FVector2D BarPos(OnScreen.X - BarSize.X * 0.5f, OnScreen.Y - BarSize.Y);
	FCanvasTileItem Back(BarPos, BarSize, FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	const float Frac = FMath::Clamp(Health / FMath::Max(MaxHealth, 1.f), 0.f, 1.f);
	FCanvasTileItem Fill(BarPos, FVector2D(BarSize.X * Frac, BarSize.Y), Color);
	Canvas->DrawItem(Fill);
	Text(FString::Printf(TEXT("%s %d"), *Label, FMath::CeilToInt(Health)), FVector2D(OnScreen.X, BarPos.Y - 18.f * UIScale), 0.6f, Color);
}

void AFPSHUD::DrawPlayerOnMap(const FVector2D& Me, const FVector2D& Fwd, float DotSize)
{
	const FVector2D Side(-Fwd.Y, Fwd.X);
	auto At = [&](float Along, float Across) { return Me + (Fwd * Along + Side * Across) * UIScale; };
	// What lies in front of them: a see-through cone.
	constexpr int32 Slices = 8;
	constexpr float ConeLength = 58.f, ConeHalfAngle = 0.5f;
	for (int32 i = 0; i < Slices; ++i)
	{
		const float A0 = ConeHalfAngle * (2.f * i / Slices - 1.f), A1 = ConeHalfAngle * (2.f * (i + 1) / Slices - 1.f);
		Triangle(Me, At(FMath::Cos(A0) * ConeLength, FMath::Sin(A0) * ConeLength), At(FMath::Cos(A1) * ConeLength, FMath::Sin(A1) * ConeLength), FLinearColor(0.45f, 0.85f, 1.f, 0.32f));
	}
	// One shape: the circle, round at the back, drawn out into a beak in front (its sides touch the circle smoothly).
	auto Drop = [&](float Radius, const FLinearColor& Color)
	{
		constexpr float Beak = 2.2f; // the beak's tip, in radii from the middle
		const float Along = Radius / Beak, Across = Radius * FMath::Sqrt(1.f - 1.f / (Beak * Beak));
		Triangle(At(Radius * Beak, 0.f), At(Along, Across), At(Along, -Across), Color);
		Circle(Me, Radius * UIScale, Color, 24);
	};
	Drop(DotSize + 2.f, FLinearColor(1.f, 1.f, 1.f, 1.f));
	Drop(DotSize, FLinearColor(0.1f, 0.35f, 1.f, 1.f));
}

void AFPSHUD::DrawMinimap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || C->IsScoped() || GM->IsTutorial()) // (the tutorial's text stands there)
	{
		return;
	}
	if (GM->IsMulti())
	{
		DrawMultiMinimap(GM, C);
		return;
	}
	if (GM->IsLabyrinth())
	{
		return; // Labyrinth mode intentionally has no minimap
	}
	if (GM->IsCastle())
	{
		if (GM->HasCastleMap())
		{
			DrawCastleMap(GM, C);
		}
		return;
	}
	if (GM->IsBigCastle())
	{
		DrawBigCastleMap(GM, C);
		return;
	}
	if (GM->IsGrandCastle())
	{
		DrawGrandCastleMap(GM, C);
		return;
	}
	if (GM->IsSurvival2())
	{
		DrawSurvival2Map(GM, C);
		return;
	}
	if (GM->IsSurvival() || GM->IsTest())
	{
		DrawSurvivalMap(GM, C);
		return;
	}
	// The whole walkable map, north (+X) up: the lake, the player as a big blue dot with a pointer the way they face,
	// the allies green, and the enemies of the wave as red dots once 3 or fewer are left (FWaveRun::RevealsEnemies).
	// Day 1's opening wave is shown from the start. No map at all while there is no enemy to show on it.
	// With the special item instinct: always there, with every enemy, counted for the level or not.
	const bool bInstinct = C->GetArsenal().bInstinct;
	TArray<const AEnemyBase*> Bosses = GM->GetLakeFireFlyers();
	for (const AEnemyBase* Boss : { static_cast<const AEnemyBase*>(GM->GetLakeBowGiant()), static_cast<const AEnemyBase*>(GM->GetLakeBossBrute()), GM->GetLakeCrocodile() })
	{
		if (Boss)
		{
			Bosses.Add(Boss);
		}
	}
	TArray<const AEnemyBase*> Dots;
	if (bInstinct || GM->RevealsEnemies())
	{
		for (const AEnemyBase* E : GM->GetEnemies())
		{
			if (IsValid(E) && !E->IsDead() && (E->bCountsForLevel || bInstinct) && !Bosses.Contains(E))
			{
				Dots.Add(E);
			}
		}
	}
	// The landmines: visible ones, or the places being marked for the next mission. Never the invisible ones (user's wish).
	TArray<const ALandmine*> Mines = GM->IsPlanting() ? ALandmine::Marks(GetWorld()) : ALandmine::All(GetWorld());
	Mines.RemoveAll([](const ALandmine* M) { return M->GetKind() == EMineKind::Hidden; });
	if (Dots.Num() == 0 && Bosses.Num() == 0 && Mines.Num() == 0 && !bInstinct && !GM->IsPlanting())
	{
		return;
	}
	const float W = Canvas->ClipX;
	const float R = 100.f * UIScale;
	const FVector2D Centre(W * 0.5f - 380.f * UIScale, 215.f * UIScale);
	const FLakeTerrain& T = Lake->GetTerrain();
	const float ShowMetres = 200.f;
	const FVector Origin = Lake->GetActorLocation();
	auto ToMap = [&](const FVector& World)
	{
		const FVector2D M = FVector2D(World - Origin) / 100.f / ShowMetres * R;
		FVector2D P(M.Y, -M.X);
		if (P.Size() > R * 0.96f)
		{
			P = P.GetSafeNormal() * R * 0.96f; // off the map: pinned to the edge
		}
		return Centre + P;
	};
	Circle(Centre, R, FLinearColor(0.12f, 0.3f, 0.1f, 0.6f), 48);
	const int32 N = 48;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D A = T.ShorePoint(UE_TWO_PI * i / N), B = T.ShorePoint(UE_TWO_PI * (i + 1) / N);
		Triangle(Centre, Centre + FVector2D(A.Y, -A.X) / ShowMetres * R, Centre + FVector2D(B.Y, -B.X) / ShowMetres * R, FLinearColor(0.2f, 0.45f, 0.9f, 0.75f));
	}
	Ring(Centre, R, FLinearColor(1.f, 1.f, 1.f, 0.7f), 3.f, 36);
	Text(TEXT("N"), Centre + FVector2D(0.f, -R - 16.f * UIScale), 0.6f, White);
	for (const ALandmine* Mine : Mines)
	{
		const FVector2D P = ToMap(Mine->GetActorLocation());
		Circle(P, 5.5f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.85f), 12);
		Circle(P, 4.f * UIScale, FLinearColor(1.f, 0.85f, 0.05f, 1.f), 12);
	}
	// Allies.
	const FLinearColor Green(0.15f, 1.f, 0.25f, 1.f);
	if (const AAllyFighter* F = AAllyFighter::Find(GetWorld()))
	{
		Circle(ToMap(F->GetActorLocation()), 5.f * UIScale, Green, 12);
	}
	if (const AAllyGunner* G = AAllyGunner::Find(GetWorld()); G && !G->IsDead())
	{
		Circle(ToMap(G->GetActorLocation()), 5.f * UIScale, Green, 12);
	}
	if (const AAllySoldier* Sd = AAllySoldier::Find(GetWorld()); Sd && !Sd->IsDead())
	{
		Circle(ToMap(Sd->GetActorLocation()), 5.f * UIScale, Sd->HasTurned() ? FLinearColor(1.f, 0.1f, 0.05f, 1.f) : Green, 12);
	}
	// Enemies.
	for (const AEnemyBase* E : Dots)
	{
		const FVector2D P = ToMap(E->GetActorLocation());
		Circle(P, 7.f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.8f), 12);
		Circle(P, 5.5f * UIScale, FLinearColor(1.f, 0.08f, 0.05f, 1.f), 12);
	}
	// Day 14's bosses always, bigger.
	for (const AEnemyBase* Boss : Bosses)
	{
		if (Boss)
		{
			const FVector2D P = ToMap(Boss->GetActorLocation());
			Circle(P, 10.f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.85f), 16);
			Circle(P, 8.f * UIScale, FLinearColor(1.f, 0.35f, 0.02f, 1.f), 16);
		}
	}
	// The player: big blue dot and a pointer the way they look.
	const FVector2D Me = ToMap(C->GetActorLocation());
	const float Yaw = FMath::DegreesToRadians(PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : C->GetActorRotation().Yaw);
	const FVector2D Fwd(FMath::Sin(Yaw), -FMath::Cos(Yaw));
	DrawPlayerOnMap(Me, Fwd, 10.f);
}

void AFPSHUD::BigArrow(const FVector2D& Mid, const FVector2D& Dir, const FLinearColor& Color, float Size)
{
	const FVector2D Side(-Dir.Y, Dir.X);
	// A dark, slightly bigger arrow behind the coloured one = its edge. Grow in pixels at 1080p.
	auto Arrow = [&](float Grow, const FLinearColor& Fill)
	{
		auto At = [&](float Along, float Across) { return Mid + (Dir * Along + Side * Across) * UIScale * Size; };
		const float Half = 13.f + Grow, Tail = -73.f - Grow, Neck = 3.f - Grow;
		Triangle(At(78.f + Grow * 1.8f, 0.f), At(Neck, 40.f + Grow * 1.8f), At(Neck, -40.f - Grow * 1.8f), Fill);
		Triangle(At(Neck, Half), At(Tail, Half), At(Tail, -Half), Fill);
		Triangle(At(Neck, Half), At(Tail, -Half), At(Neck, -Half), Fill);
	};
	Arrow(5.f, FLinearColor(0.f, 0.f, 0.f, 1.f));
	Arrow(0.f, Color);
}

void AFPSHUD::DrawEnemyPointer(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	if (!PlayerOwner || C->IsScoped() || !EnemyPointer::IsShown(GM->IsLakeCampaign(), GM->GetDayClock().Day, GM->HasPlayerKilledToday()))
	{
		return;
	}
	TArray<FVector> Places;
	for (const AEnemyBase* E : GM->GetEnemies())
	{
		if (IsValid(E) && !E->IsDead())
		{
			Places.Add(E->GetActorLocation());
		}
	}
	const FVector Me = C->GetActorLocation();
	const int32 Best = EnemyPointer::Closest(Me, Places);
	if (Best == INDEX_NONE)
	{
		return;
	}
	// Under the wave line; to the right of it while the rage item's big "+N%" stands there.
	const FVector2D Mid(Canvas->ClipX * 0.5f + (C->GetRage().Percent() > 0 ? 340.f * UIScale : 0.f), 268.f * UIScale);
	const FVector2D Dir = EnemyPointer::ScreenDirection(Me, Places[Best], PlayerOwner->GetControlRotation().Yaw);
	BigArrow(Mid, Dir, FLinearColor(1.f, 0.03f, 0.02f, 1.f));
	OutlinedText(EnemyPointer::Label(Me, Places[Best]), Mid + FVector2D(0.f, 106.f * UIScale), 1.4f, FLinearColor::White, FLinearColor(0.f, 0.f, 0.f, 0.9f));
}

void AFPSHUD::DrawDamageArrows(const AFPSCharacter* C, const FVector2D& Mid)
{
	// For every recent hit, a thick red crescent round the crosshair on the side the attacker is (top = in front,
	// bottom = behind, left / right), thickest in the middle, with an arrow-head pointing out at the attacker. Turns
	// with the view while it fades, so it keeps pointing at where the hit came from.
	const APlayerController* PC = PlayerOwner;
	if (!PC)
	{
		return;
	}
	const float ViewYaw = PC->GetControlRotation().Yaw;
	const float Radius = Canvas->ClipY * 0.27f;
	const float Thick = 22.f * UIScale;
	const float HalfSpan = FMath::DegreesToRadians(26.f);
	const int32 Steps = 14;
	for (const AFPSCharacter::FDamageArrow& A : C->GetDamageArrows())
	{
		const FVector To = A.From - C->GetActorLocation();
		const float Yaw = FMath::DegreesToRadians(FRotator::NormalizeAxis(To.Rotation().Yaw - ViewYaw));
		const float Alpha = FMath::Clamp(A.Fresh * 1.6f, 0.f, 0.95f);
		const FLinearColor Red(1.f, 0.06f, 0.02f, Alpha), Dark(0.25f, 0.f, 0.f, Alpha * 0.6f);
		auto Dir = [](float Angle) { return FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)); };
		for (int32 i = 0; i < Steps; ++i)
		{
			const float T0 = float(i) / Steps, T1 = float(i + 1) / Steps;
			const float A0 = Yaw - HalfSpan + 2.f * HalfSpan * T0, A1 = Yaw - HalfSpan + 2.f * HalfSpan * T1;
			// Thickest in the middle, tapering to a point at both ends.
			const float W0 = Thick * FMath::Sin(UE_PI * T0), W1 = Thick * FMath::Sin(UE_PI * T1);
			const FVector2D I0 = Mid + Dir(A0) * Radius, I1 = Mid + Dir(A1) * Radius;
			const FVector2D O0 = Mid + Dir(A0) * (Radius + W0), O1 = Mid + Dir(A1) * (Radius + W1);
			const FVector2D D0 = Mid + Dir(A0) * (Radius - 3.f * UIScale), D1 = Mid + Dir(A1) * (Radius - 3.f * UIScale);
			Triangle(D0, D1, I1, Dark);
			Triangle(D0, I1, I0, Dark);
			Triangle(I0, I1, O1, Red);
			Triangle(I0, O1, O0, Red);
		}
		const FVector2D Out = Dir(Yaw), Side(-Out.Y, Out.X);
		const FVector2D Base = Mid + Out * (Radius + Thick + 4.f * UIScale);
		Triangle(Base + Side * 16.f * UIScale, Base - Side * 16.f * UIScale, Base + Out * 22.f * UIScale, Red);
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

bool AFPSHUD::AsksDifficulty(EMenuButton Button, bool bModeHasDifficulty)
{
	switch (Button)
	{
	case EMenuButton::NewGame: // (also PLAY AGAIN / TRY AGAIN, in every mode)
		return bModeHasDifficulty;
	case EMenuButton::CastleSurvival:
	case EMenuButton::ReplayDay1:
	case EMenuButton::TutorialPlay:
		return true;
	default:
		return false;
	}
}

void AFPSHUD::AskDifficulty(EMenuButton Start, int32 Index)
{
	DifficultyFor = Start;
	DifficultyForIndex = Index;
	DifficultyFrom = Screen;
	DifficultyBefore = FGameSettings::Get().Difficulty;
	EnemyCountBefore = FGameSettings::Get().EnemyCount;
	MoneyBefore = FGameSettings::Get().MoneyGain;
	SetScreen(EMenuScreen::Difficulty);
}

void AFPSHUD::LeaveDifficulty()
{
	FGameSettings::Get().Difficulty = DifficultyBefore;
	FGameSettings::Get().EnemyCount = EnemyCountBefore;
	FGameSettings::Get().MoneyGain = MoneyBefore;
	FGameSettings::Get().Save();
	SetScreen(DifficultyFrom);
}

EMenuButton AFPSHUD::TakeDifficultyStart(int32& OutIndex)
{
	OutIndex = DifficultyForIndex;
	const EMenuButton Start = DifficultyFor;
	DifficultyFor = EMenuButton::None;
	SetScreen(EMenuScreen::None);
	return Start;
}

void AFPSHUD::DrawDifficulty()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const FGameSettings& Settings = FGameSettings::Get();
	const FLinearColor Hard(1.f, 0.45f, 0.35f, 1.f), Easy(0.45f, 0.95f, 0.55f, 1.f);
	// The main menu's sky and lake are bright behind the small text.
	FCanvasTileItem Dim(FVector2D::ZeroVector, FVector2D(W, H), FLinearColor(0.f, 0.f, 0.f, 0.45f));
	Dim.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Dim);
	Text(TEXT("DIFFICULTY"), FVector2D(W * 0.5f, H * 0.075f), 2.4f, FLinearColor(0.95f, 0.92f, 0.8f));
	Text(TEXT("Choose now: it can't be changed during the game"), FVector2D(W * 0.5f, H * 0.145f), 1.05f, White);
	auto Row = [&](float Y, ESlider Which, const FString& Label, const FLinearColor& Color, const TCHAR* Min, const TCHAR* Max, float Pos)
	{
		Text(Label, FVector2D(W * 0.5f, Y - 82.f * S), 1.7f, Color);
		const FBox2D Track(FVector2D(W * 0.5f - 450.f * S, Y - 11.f * S), FVector2D(W * 0.5f + 450.f * S, Y + 11.f * S));
		SliderTracks[int32(Which)] = Track;
		Text(Min, FVector2D(Track.Min.X - 90.f * S, Y), 1.3f, White);
		Text(Max, FVector2D(Track.Max.X + 90.f * S, Y), 1.3f, White);
		Slider(Track, Pos, true);
	};
	// Numbers, never a % (user's wish).
	const bool bMore = Settings.EnemyCount > 0.05f;
	Row(H * 0.295f, ESlider::EnemyCount, TEXT("ENEMY COUNT:  ") + Settings.EnemyCountLabel(), bMore ? Hard : White, TEXT("0.0"), TEXT("2.0"), Settings.EnemyCountToSlider());
	WrappedText(TEXT("WARNING: with more enemies the game may be impossible to play, and it can slow down (lag)."),
		FVector2D(W * 0.5f, H * 0.295f + 52.f * S), 1.05f, bMore ? FLinearColor(1.f, 0.3f, 0.2f, 1.f) : FLinearColor(1.f, 0.8f, 0.35f, 1.f), 1250.f * S);
	const float Y = H * 0.55f;
	Row(Y, ESlider::Difficulty, TEXT("ENEMY HEALTH AND DAMAGE:  ") + Settings.DifficultyLabel(), Settings.Difficulty > 0.05f ? Hard : Settings.Difficulty < -0.05f ? Easy : White,
		TEXT("-2.0"), TEXT("+2.0"), Settings.DifficultyToSlider());
	Line(FVector2D(W * 0.5f, Y - 20.f * S), FVector2D(W * 0.5f, Y + 20.f * S), FLinearColor(1.f, 1.f, 1.f, 0.85f), 2.5f * S);
	// Money per kill, a third to twice as much (user's wish): less is the harder game.
	const float MY = H * 0.745f;
	Row(MY, ESlider::MoneyGain, TEXT("MONEY GAINED:  ") + Settings.MoneyLabel(), Settings.MoneyGain > 0.05f ? Easy : Settings.MoneyGain < -0.05f ? Hard : White,
		TEXT("-2.0"), TEXT("+1.0"), Settings.MoneyToSlider());
	const float Zero = W * 0.5f - 450.f * S + 900.f * S * -FGameSettings::MinMoneyGain / (FGameSettings::MaxMoneyGain - FGameSettings::MinMoneyGain);
	Line(FVector2D(Zero, MY - 20.f * S), FVector2D(Zero, MY + 20.f * S), FLinearColor(1.f, 1.f, 1.f, 0.85f), 2.5f * S);
	// 0.0 is hard to hit with a finger: a button for it beside each slider (lit while it is the default).
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector2D DP(W * 0.5f + 620.f * S, (i ? MY : Y) - 42.f * S);
		AddButton(FBox2D(DP, DP + FVector2D(240.f, 84.f) * S), TEXT("DEFAULT"), EMenuButton::DifficultyDefault, i, i ? Settings.IsDefaultMoney() : Settings.IsDefaultDifficulty(), true, 1.2f);
	}
	const FVector2D Size(440.f * S, 110.f * S);
	const float BY = H * 0.845f, Gap = 20.f * S;
	const FBox2D BackRect(FVector2D(W * 0.5f - Gap * 0.5f - Size.X, BY), FVector2D(W * 0.5f - Gap * 0.5f, BY + Size.Y));
	const FBox2D StartRect(FVector2D(W * 0.5f + Gap * 0.5f, BY), FVector2D(W * 0.5f + Gap * 0.5f + Size.X, BY + Size.Y));
	AddButton(BackRect, TEXT("BACK"), EMenuButton::Back, 0, false);
	AddButton(StartRect, TEXT("START"), EMenuButton::DifficultyStart, 0, true);
	NewGameRect = StartRect;
}

void AFPSHUD::DrawSettings()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FGameSettings& S = FGameSettings::Get();
	Text(TEXT("SETTINGS"), FVector2D(W * 0.5f, H * 0.052f), 2.15f, FLinearColor(0.95f, 0.92f, 0.8f));
	const float LabelX = W * 0.5f - 640.f * UIScale;
	const FVector2D ToggleSize(190.f * UIScale, 80.f * UIScale);
	const float TrackX0 = W * 0.5f - 120.f * UIScale, TrackX1 = W * 0.5f + 430.f * UIScale;
	const float TrackH = 22.f * UIScale;
	const float StartX = W * 0.5f - 360.f * UIScale;
	const float RightEnd = TrackX1 + 190.f * UIScale;
	const float TotalW = RightEnd - StartX;

	// Three tabs: GENERAL (audio, sensitivity, auto-fire), GRAPHICS (all live FPS / visual switches) and MULTIPLAYER (relay).
	{
		const float TabY = H * 0.132f;
		const float TabW = 360.f * UIScale;
		const float TabH = 72.f * UIScale;
		const float TabGap = 24.f * UIScale;
		const float TabX0 = W * 0.5f - TabW * 1.5f - TabGap;
		AddButton(FBox2D(FVector2D(TabX0, TabY - TabH * 0.5f), FVector2D(TabX0 + TabW, TabY + TabH * 0.5f)),
			TEXT("GENERAL"), EMenuButton::SettingsTab, int32(ESettingsTab::General), SettingsTab == ESettingsTab::General, true, 1.45f);
		const float TabX1 = TabX0 + TabW + TabGap, TabX2 = TabX1 + TabW + TabGap;
		AddButton(FBox2D(FVector2D(TabX2, TabY - TabH * 0.5f), FVector2D(TabX2 + TabW, TabY + TabH * 0.5f)),
			TEXT("MULTIPLAYER"), EMenuButton::SettingsTab, int32(ESettingsTab::Multiplayer), SettingsTab == ESettingsTab::Multiplayer, true, 1.45f);
		AddButton(FBox2D(FVector2D(TabX1, TabY - TabH * 0.5f), FVector2D(TabX1 + TabW, TabY + TabH * 0.5f)),
			TEXT("GRAPHICS"), EMenuButton::SettingsTab, int32(ESettingsTab::Graphics), SettingsTab == ESettingsTab::Graphics, true, 1.45f);
	}

	if (SettingsTab == ESettingsTab::General)
	{
		auto Row = [&](float Y, const TCHAR* Label, ESlider Which, float Value, const FString& ValueText, bool bEnabled, EMenuButton Toggle, bool bOn)
		{
			Text(Label, FVector2D(LabelX, Y - 24.f * UIScale), 1.45f, White, false);
			if (Toggle != EMenuButton::None)
			{
				const FVector2D P(StartX, Y - ToggleSize.Y * 0.5f);
				AddButton(FBox2D(P, P + ToggleSize), bOn ? TEXT("ON") : TEXT("OFF"), Toggle, 0, bOn);
			}
			const FBox2D Track(FVector2D(TrackX0, Y - TrackH * 0.5f), FVector2D(TrackX1, Y + TrackH * 0.5f));
			SliderTracks[int32(Which)] = Track;
			Slider(Track, Value, bEnabled);
			Text(ValueText, FVector2D(TrackX1 + 110.f * UIScale, Y), 1.45f, bEnabled ? White : FLinearColor(0.7f, 0.7f, 0.7f, 1.f));
		};
		Row(H * 0.255f, TEXT("SOUNDS"), ESlider::Sound, S.SoundVolume, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S.SoundVolume * 100.f)), S.bSounds, EMenuButton::SoundToggle, S.bSounds);
		Row(H * 0.365f, TEXT("MUSIC"), ESlider::Music, S.MusicVolume, FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S.MusicVolume * 100.f)), S.bMusic, EMenuButton::MusicToggle, S.bMusic);
		{
			// Custom music: ADD MUSIC button + active filename + X button to remove it.
			const float Y = H * 0.475f;
			const float BtnH = 82.f * UIScale;
			const bool bPicking = CustomMusicPicker::IsPicking();
			Text(TEXT("CUSTOM"), FVector2D(LabelX, Y - 24.f * UIScale), 1.45f, White, false);
			const float AddW = 240.f * UIScale;
			const FBox2D AddRect(FVector2D(StartX, Y - BtnH * 0.5f), FVector2D(StartX + AddW, Y + BtnH * 0.5f));
			AddButton(AddRect, bPicking ? TEXT("LOADING...") : TEXT("ADD MUSIC"), EMenuButton::AddCustomMusic, 0, !S.HasCustomMusic(), !bPicking, 1.3f);

			const float InfoX = StartX + AddW + 20.f * UIScale;
			if (S.HasCustomMusic())
			{
				const float RemoveW = 96.f * UIScale;
				const FBox2D RemoveRect(FVector2D(RightEnd - RemoveW, Y - BtnH * 0.5f), FVector2D(RightEnd, Y + BtnH * 0.5f));
				const FBox2D ChipRect(FVector2D(InfoX, Y - BtnH * 0.5f), FVector2D(RemoveRect.Min.X - 10.f * UIScale, Y + BtnH * 0.5f));

				FCanvasTileItem ChipBg(ChipRect.Min, ChipRect.GetSize(), FLinearColor(0.10f, 0.14f, 0.20f, 0.85f));
				ChipBg.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(ChipBg);
				const FString Label = MusicRules::FormatDisplayName(S.CustomMusicName, 24);
				Text(Label, FVector2D(ChipRect.Min.X + 20.f * UIScale, Y - 18.f * UIScale), 1.25f, FLinearColor(0.98f, 0.88f, 0.45f, 1.f), false);

				// Bold red X button to remove custom music and restore built-in music.
				FCanvasTileItem XBg(RemoveRect.Min, RemoveRect.GetSize(), FLinearColor(0.72f, 0.16f, 0.14f, 0.94f));
				XBg.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(XBg);
				const FLinearColor Border(1.f, 0.85f, 0.85f, 0.85f);
				Line(RemoveRect.Min, FVector2D(RemoveRect.Max.X, RemoveRect.Min.Y), Border, 2.f * UIScale);
				Line(FVector2D(RemoveRect.Max.X, RemoveRect.Min.Y), RemoveRect.Max, Border, 2.f * UIScale);
				Line(RemoveRect.Max, FVector2D(RemoveRect.Min.X, RemoveRect.Max.Y), Border, 2.f * UIScale);
				Line(FVector2D(RemoveRect.Min.X, RemoveRect.Max.Y), RemoveRect.Min, Border, 2.f * UIScale);
				Text(TEXT("X"), RemoveRect.GetCenter(), 1.9f, White, true);
				MenuButtons.Add({ RemoveRect, EMenuButton::RemoveCustomMusic, 0 });
			}
			else
			{
				Text(TEXT("Built-in music (tap ADD MUSIC to use your own)"),
					FVector2D(InfoX, Y - 18.f * UIScale), 1.15f, FLinearColor(0.82f, 0.82f, 0.82f, 1.f), false);
			}
		}
		Row(H * 0.585f, TEXT("SENSITIVITY"), ESlider::Sensitivity, S.SensitivityToSlider(), S.SensitivityLabel(), true, EMenuButton::None, true);
		{
			// Auto fire: no slider, the toggle and what it means.
			const float Y = H * 0.695f;
			Text(TEXT("AUTO FIRE"), FVector2D(LabelX, Y - 24.f * UIScale), 1.45f, White, false);
			const FVector2D P(StartX, Y - ToggleSize.Y * 0.5f);
			AddButton(FBox2D(P, P + ToggleSize), S.bAutoFire ? TEXT("ON") : TEXT("OFF"), EMenuButton::AutoFireToggle, 0, S.bAutoFire);
			Text(S.bAutoFire ? TEXT("fires by itself when the aim is on an enemy") : TEXT("fires only when you press FIRE"),
				FVector2D(TrackX0, Y - 18.f * UIScale), 1.15f, White, false);
		}
		{
			const float Y = H * 0.795f;
			Text(TEXT("RATING"), FVector2D(LabelX, Y - 24.f * UIScale), 1.45f, White, false);
			const FVector2D P(StartX, Y - ToggleSize.Y * 0.5f);
			AddButton(FBox2D(P, P + FVector2D(480.f * UIScale, ToggleSize.Y)), TEXT("RATE ON GOOGLE PLAY"), EMenuButton::Rate, 0, false, true, 1.3f);
		}
	}
	else if (SettingsTab == ESettingsTab::Multiplayer)
	{
		const float Y = H * 0.265f;
		Text(TEXT("RELAY"), FVector2D(LabelX, Y - 24.f * UIScale), 1.45f, White, false);
		const FVector2D P(StartX, Y - ToggleSize.Y * 0.5f);
		AddButton(FBox2D(P, P + ToggleSize), S.bRelay ? TEXT("ON") : TEXT("OFF"), EMenuButton::RelayToggle, 0, S.bRelay);
		Text(S.bRelay ? TEXT("strangers can't see your IP address") : TEXT("direct connection: a bit faster, if the other player's is off too"),
			FVector2D(TrackX0, Y - 18.f * UIScale), 1.15f, S.bRelay ? FLinearColor(0.5f, 1.f, 0.45f, 1.f) : FLinearColor(1.f, 0.7f, 0.3f, 1.f), false);
		static const TCHAR* Why[] = {
			TEXT("For internet games that ANYONE can join. Playing over the relay can be a little slower."),
			TEXT("If you turn it off:"),
			TEXT("- A stranger could see roughly which city or region you are in, and your internet provider."),
			TEXT("- An angry player with some technical skill could flood your connection and knock you offline"),
			TEXT("   for a while. That's rare, and it happens mostly in competitive games."),
			TEXT("The relay is used if either of the two players has it on."),
			TEXT("Private games (with a code) connect directly whenever they can. Wi-Fi games never use it."),
		};
		float LineY = H * 0.37f;
		for (const TCHAR* L : Why)
		{
			Text(L, FVector2D(LabelX, LineY), 1.15f, White, false);
			LineY += H * 0.062f;
		}
	}
	else
	{
		const float Gap = 14.f * UIScale;
		const float BtnH = 78.f * UIScale;
		auto RowY = [&](int32 RowIdx) { return H * (0.232f + RowIdx * 0.095f); };

		// 0: Grass quality (HIGH / MEDIUM / LOW / LOWEST / OFF)
		{
			const float Y = RowY(0);
			Text(TEXT("GRASS"), FVector2D(LabelX, Y - 22.f * UIScale), 1.4f, White, false);
			const EGrassQuality Order[] = { EGrassQuality::High, EGrassQuality::Medium, EGrassQuality::Low, EGrassQuality::Lowest, EGrassQuality::Off };
			const float BtnW = (TotalW - 4.f * Gap) / 5.f;
			for (int32 i = 0; i < 5; ++i)
			{
				const EGrassQuality Q = Order[i];
				const FVector2D P(StartX + i * (BtnW + Gap), Y - BtnH * 0.5f);
				AddButton(FBox2D(P, P + FVector2D(BtnW, BtnH)), FGameSettings::GrassLabel(Q), EMenuButton::GrassQuality, int32(Q), S.Grass == Q, true, 1.25f);
			}
		}

		// 1-2: Enemies (LOW / MEDIUM / HIGHEST) & Trees (LOW / MEDIUM / HIGHER / HIGHEST)
		{
			using EQ = EGraphicsQuality;
			auto QualityRow = [&](float Y, const TCHAR* Label, EMenuButton Which, EGraphicsQuality Current, std::initializer_list<EGraphicsQuality> Choices)
			{
				const TArray<EGraphicsQuality> Order(Choices);
				const float BtnW = (TotalW - (Order.Num() - 1) * Gap) / Order.Num();
				Text(Label, FVector2D(LabelX, Y - 22.f * UIScale), 1.4f, White, false);
				for (int32 i = 0; i < Order.Num(); ++i)
				{
					const EGraphicsQuality Q = Order[i];
					const FVector2D P(StartX + i * (BtnW + Gap), Y - BtnH * 0.5f);
					AddButton(FBox2D(P, P + FVector2D(BtnW, BtnH)), FGameSettings::GraphicsLabel(Q), Which, int32(Q), Current == Q, true, 1.3f);
				}
			};
			QualityRow(RowY(1), TEXT("ENEMIES"), EMenuButton::EnemyQuality, S.Enemies, { EQ::Low, EQ::Medium, EQ::Highest });
			QualityRow(RowY(2), TEXT("TREES"), EMenuButton::TreeQuality, S.Trees, { EQ::Low, EQ::Medium, EQ::Higher, EQ::Highest });
		}

		// 3: Shadows (OFF / LOW / HIGH)
		{
			const float Y = RowY(3);
			Text(TEXT("SHADOWS"), FVector2D(LabelX, Y - 22.f * UIScale), 1.4f, White, false);
			const float BtnW = (TotalW - 2.f * Gap) / 3.f;
			for (int32 i = 0; i < int32(EShadowQuality::Count); ++i)
			{
				const EShadowQuality Q = EShadowQuality(i);
				const FVector2D P(StartX + i * (BtnW + Gap), Y - BtnH * 0.5f);
				AddButton(FBox2D(P, P + FVector2D(BtnW, BtnH)), FGameSettings::ShadowLabel(Q), EMenuButton::ShadowQuality, i, S.Shadows == Q, true, 1.3f);
			}
		}

		// 4: Post / texture filtering (FAST / HIGH)
		{
			const float Y = RowY(4);
			Text(TEXT("FILTERING"), FVector2D(LabelX, Y - 22.f * UIScale), 1.4f, White, false);
			const float BtnW = (TotalW - Gap) * 0.5f;
			for (int32 i = 0; i < int32(EPostQuality::Count); ++i)
			{
				const EPostQuality Q = EPostQuality(i);
				const FVector2D P(StartX + i * (BtnW + Gap), Y - BtnH * 0.5f);
				AddButton(FBox2D(P, P + FVector2D(BtnW, BtnH)), FGameSettings::PostLabel(Q), EMenuButton::PostQuality, i, S.Post == Q, true, 1.3f);
			}
		}

		// 5: Resolution (360p / 504p / 720p / 1080p / every pixel the screen has)
		{
			const float Y = RowY(5);
			Text(TEXT("RESOLUTION"), FVector2D(LabelX, Y - 22.f * UIScale), 1.4f, White, false);
			const TConstArrayView<EResolution> Order = FGameSettings::ResolutionOrder();
			const float BtnW = (TotalW - (Order.Num() - 1) * Gap) / Order.Num();
			for (int32 i = 0; i < Order.Num(); ++i)
			{
				const FVector2D P(StartX + i * (BtnW + Gap), Y - BtnH * 0.5f);
				AddButton(FBox2D(P, P + FVector2D(BtnW, BtnH)), FGameSettings::ResolutionLabel(Order[i], FGameSettings::ScreenPixels()), EMenuButton::Resolution, int32(Order[i]), S.Resolution == Order[i], true, 1.25f);
			}
		}

		// 6: Adaptive: the resolution above is the most it uses.
		{
			const float Y = RowY(6);
			Text(TEXT("ADAPTIVE"), FVector2D(LabelX, Y - 22.f * UIScale), 1.4f, White, false);
			const FVector2D P(StartX, Y - BtnH * 0.5f);
			AddButton(FBox2D(P, P + FVector2D(ToggleSize.X, BtnH)), S.bAdaptive ? TEXT("ON") : TEXT("OFF"), EMenuButton::AdaptiveToggle, 0, S.bAdaptive);
			Text(S.bAdaptive ? TEXT("lower resolution only while the game is slow") : TEXT("always the resolution above"),
				FVector2D(TrackX0, Y - 18.f * UIScale), 1.15f, White, false);
		}
	}

	const FVector2D Size(620.f * UIScale, 84.f * UIScale);
	const FVector2D Pos(W * 0.5f - Size.X * 0.5f, H * 0.862f);
	const FBox2D BackRect(Pos, Pos + Size);
	AddButton(BackRect, TEXT("BACK"), EMenuButton::Back, 0, true);
	NewGameRect = BackRect;
	DrawNotice(H * 0.982f);
}

FBox2D AFPSHUD::SliderGrab(int32 i) const
{
	// Generous area round the thin track without overlapping neighboring rows.
	const FBox2D& T = SliderTracks[i];
	return T.bIsValid ? FBox2D(T.Min - FVector2D(40.f, 46.f) * UIScale, T.Max + FVector2D(40.f, 46.f) * UIScale) : FBox2D(ForceInit);
}

bool AFPSHUD::IsSliderAt(const FVector2D& ScreenPos) const
{
	if (bMenuVisible && Screen == EMenuScreen::CharacterCreator && FCharacterPageLayout::PaletteIndexAt(CharacterPaletteRect, ScreenPos) != INDEX_NONE)
	{
		return true; // (a finger can be dragged over the colours)
	}
	for (int32 i = 0; i < int32(ESlider::Count); ++i)
	{
		if (SliderTracks[i].bIsValid && SliderGrab(i).IsInsideOrOn(ScreenPos))
		{
			return bMenuVisible;
		}
	}
	return false;
}

bool AFPSHUD::DragSlider(const FVector2D& ScreenPos)
{
	if (!bMenuVisible)
	{
		return false;
	}
	if (PickCharacterColor(ScreenPos))
	{
		return true;
	}
	FGameSettings& S = FGameSettings::Get();
	for (int32 i = 0; i < int32(ESlider::Count); ++i)
	{
		const FBox2D& T = SliderTracks[i];
		if (!T.bIsValid)
		{
			continue;
		}
		const FBox2D Grab = SliderGrab(i);
		if (!Grab.IsInsideOrOn(ScreenPos))
		{
			continue;
		}
		const float V = FMath::Clamp((ScreenPos.X - T.Min.X) / FMath::Max(T.GetSize().X, 1.f), 0.f, 1.f);
		switch (ESlider(i))
		{
		case ESlider::Sound: S.SoundVolume = V; break;
		case ESlider::Music: S.MusicVolume = V; break;
		case ESlider::Difficulty: S.SetDifficultyFromSlider(V); break;
		case ESlider::EnemyCount: S.SetEnemyCountFromSlider(V); break;
		case ESlider::MoneyGain: S.SetMoneyFromSlider(V); break;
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

void AFPSHUD::DrawMultiMinimap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (Lake && Lake->IsBigCastle())
	{
		DrawBigCastleMap(GM, C);
	}
	else if (Lake && Lake->IsGrandCastle())
	{
		DrawGrandCastleMap(GM, C);
	}
	else if (Lake && Lake->IsRuins())
	{
		DrawSurvival2Map(GM, C);
	}
	else if (Lake && Lake->IsCastle())
	{
		DrawCastleMap(GM, C);
	}
	else if (Lake && Lake->IsLabyrinth())
	{
		// (no map in there, also for two)
	}
	else
	{
		DrawSurvivalMap(GM, C);
	}
}

void AFPSHUD::DrawSurvivalMap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !C)
	{
		return;
	}
	// Where the lake's round minimap is (top, left of centre), as a square: the field is square.
	const float Size = 200.f * UIScale;
	const FVector2D P(Canvas->ClipX * 0.5f - 380.f * UIScale - Size * 0.5f, 215.f * UIScale - Size * 0.5f);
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
	// The creatures blink in survival; in test mode they stay visible so every enemy is easy to track. (GM is null on
	// the joined multiplayer phone: its copies of the creatures are on the map.)
	if ((GM && GM->IsTest()) || SurvivalRules::EnemiesBlinkOn(GetWorld()->GetRealTimeSeconds()))
	{
		for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead())
			{
				Circle(ToMap(It->GetActorLocation()), 7.f * UIScale, FLinearColor(1.f, 0.12f, 0.08f, 1.f), 12);
			}
		}
	}
	// Multiplayer: the partner, orange like their shirt.
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != C && !It->IsDead())
		{
			Circle(ToMap(It->GetActorLocation()), 8.f * UIScale, FLinearColor(1.f, 0.45f, 0.05f, 1.f), 12);
		}
	}
	// The player: always shown.
	const FVector2D Me = ToMap(C->GetActorLocation());
	const float Yaw = FMath::DegreesToRadians(C->GetControlRotation().Yaw);
	DrawPlayerOnMap(Me, FVector2D(FMath::Sin(Yaw), -FMath::Cos(Yaw)), 8.5f);
}

void AFPSHUD::DrawSurvival2Map(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !C)
	{
		return;
	}
	// Circular ruined colosseum pit minimap at the standard top-left-of-centre minimap slot.
	const float R = 100.f * UIScale;
	const FVector2D Centre(Canvas->ClipX * 0.5f - 380.f * UIScale, 215.f * UIScale);
	const float ArenaR = RuinsLayout::ArenaRadius;
	auto ToMapXY = [&](const FVector2D& Metres)
	{
		FVector2D P(Metres.Y / ArenaR * R, -Metres.X / ArenaR * R);
		if (P.Size() > R * 0.94f)
		{
			P = P.GetSafeNormal() * R * 0.94f;
		}
		return Centre + P;
	};
	Circle(Centre, R, FLinearColor(0.16f, 0.17f, 0.19f, 0.72f), 48);
	Ring(Centre, R, FLinearColor(0.75f, 0.78f, 0.82f, 0.85f), 3.f);
	// Cover slabs inside the pit.
	for (const RuinsLayout::FCoverSlab& S : RuinsLayout::CoverSlabs())
	{
		Circle(ToMapXY(S.XY), 4.5f * UIScale, FLinearColor(0.46f, 0.48f, 0.52f, 0.9f), 8);
	}
	// Living spear enemies in bright red.
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It) // (GM is null on the joined multiplayer phone)
	{
		if (const AEnemyBase* E = *It; !E->IsDead())
		{
			const FVector2D Ep = ToMapXY(FVector2D(E->GetActorLocation() - Lake->GetActorLocation()) / 100.f);
			Circle(Ep, 7.f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.85f), 12);
			Circle(Ep, 5.5f * UIScale, FLinearColor(1.f, 0.12f, 0.08f, 1.f), 12);
		}
	}
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != C && !It->IsDead())
		{
			Circle(ToMapXY(FVector2D(It->GetActorLocation() - Lake->GetActorLocation()) / 100.f), 8.f * UIScale, FLinearColor(1.f, 0.45f, 0.05f, 1.f), 12); // multiplayer: the partner
		}
	}
	// Player blue arrow + dot.
	const FVector2D Me = ToMapXY(FVector2D(C->GetActorLocation() - Lake->GetActorLocation()) / 100.f);
	const float Yaw = FMath::DegreesToRadians(PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : C->GetActorRotation().Yaw);
	const FVector2D Fwd(FMath::Sin(Yaw), -FMath::Cos(Yaw));
	DrawPlayerOnMap(Me, Fwd, 8.5f);
}

void AFPSHUD::DrawBigCastleMap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !C)
	{
		return;
	}
	// Architectural 2D floorplan of Floor 1 (all 4 quarters = 14,400 m^2 + 4 Bastion Towers) at top-left-of-centre.
	const float MapW = 220.f * UIScale;
	const float MapH = 200.f * UIScale;
	const FVector2D TopLeft(Canvas->ClipX * 0.5f - 415.f * UIScale - MapW * 0.5f, 222.f * UIScale - MapH * 0.5f);
	// Full Floor 1 master frame: X in [-74, +74], Y in [-64, +64] (+Y North up!).
	constexpr float MinXM = -74.f, MaxXM = 74.f, MinYM = -64.f, MaxYM = 64.f;
	auto ToMap = [&](const FVector2D& M)
	{
		const float NX = (M.X - MinXM) / (MaxXM - MinXM);
		const float NY = 1.f - (M.Y - MinYM) / (MaxYM - MinYM);
		return TopLeft + FVector2D(FMath::Clamp(NX, 0.f, 1.f) * MapW, FMath::Clamp(NY, 0.f, 1.f) * MapH);
	};
	auto Rect = [&](float X0, float X1, float Y0, float Y1, const FLinearColor& Col)
	{
		const FVector2D A = ToMap(FVector2D(X0, Y1));
		const FVector2D B = ToMap(FVector2D(X1, Y0));
		FCanvasTileItem Tile(A, FVector2D(FMath::Max(1.5f, B.X - A.X), FMath::Max(1.5f, B.Y - A.Y)), Col);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};

	// Dark parchment/slate backing & subtle gold-stone frame.
	FCanvasTileItem Bg(TopLeft, FVector2D(MapW, MapH), FLinearColor(0.06f, 0.06f, 0.08f, 0.82f));
	Bg.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Bg);

	const FVector LocalM = Lake->ToMetres(C->GetActorLocation());
	const bool bFloor2 = (LocalM.Z >= 5.2f);

	if (bFloor2)
	{
		// Complete Floor 2 architectural plan: full 120 x 120 m Floor 2 (14,400 m^2) + all 4 Upper Corner Bastion Watchtowers!
		Rect(BigCastleLayout::MinX, BigCastleLayout::MaxX, BigCastleLayout::MinY, BigCastleLayout::Q3MaxY, FLinearColor(0.27f, 0.25f, 0.22f, 0.90f));
		Circle(ToMap(BigCastleLayout::SWBastionCenter()), 9.f * UIScale, FLinearColor(0.27f, 0.25f, 0.22f, 0.92f), 14);
		Circle(ToMap(BigCastleLayout::SEBastionCenter()), 9.f * UIScale, FLinearColor(0.27f, 0.25f, 0.22f, 0.92f), 14);
		Circle(ToMap(BigCastleLayout::NWBastionCenter()), 9.f * UIScale, FLinearColor(0.27f, 0.25f, 0.22f, 0.92f), 14);
		Circle(ToMap(BigCastleLayout::NEBastionCenter()), 9.f * UIScale, FLinearColor(0.27f, 0.25f, 0.22f, 0.92f), 14);
		// Floor 2 landmarks: 2-storey open Cloister sky well (Q3) + Upper Crown Dais (Q3)!
		Rect(-50.5f, -32.5f, 25.0f, 35.0f, FLinearColor(0.09f, 0.14f, 0.24f, 0.92f));
		Rect(-24.0f, -11.0f, 53.5f, 58.5f, FLinearColor(0.46f, 0.32f, 0.16f, 0.90f));
		// All 4 open stairwell wells down to Floor 1 in warm amber (Q1, Q2, Q3 & Q4)!
		Rect(-16.0f, -9.8f, -35.5f, -33.3f, FLinearColor(0.85f, 0.62f, 0.18f, 0.95f));
		Rect(6.0f, 12.2f, -35.5f, -33.3f, FLinearColor(0.85f, 0.62f, 0.18f, 0.95f));
		Rect(-28.0f, -21.8f, 40.5f, 42.7f, FLinearColor(0.85f, 0.62f, 0.18f, 0.95f));
		Rect(6.0f, 12.2f, 40.5f, 42.7f, FLinearColor(0.85f, 0.62f, 0.18f, 0.95f));
		for (const FBox2D& WBox : BigCastleLayout::WallFootprints2D(2))
		{
			Rect(float(WBox.Min.X), float(WBox.Max.X), float(WBox.Min.Y), float(WBox.Max.Y), FLinearColor(0.82f, 0.78f, 0.68f, 0.96f));
		}
	}
	else
	{
		// Walkable interior stone floorplate: Full 120 x 120 m Floor 1 (Q1+Q2+Q3+Q4) + 4 Corner Bastion Towers!
		Rect(BigCastleLayout::MinX, BigCastleLayout::MaxX, BigCastleLayout::MinY, BigCastleLayout::Q3MaxY, FLinearColor(0.24f, 0.22f, 0.20f, 0.85f));
		Circle(ToMap(BigCastleLayout::SWBastionCenter()), 9.f * UIScale, FLinearColor(0.24f, 0.22f, 0.20f, 0.88f), 14);
		Circle(ToMap(BigCastleLayout::SEBastionCenter()), 9.f * UIScale, FLinearColor(0.24f, 0.22f, 0.20f, 0.88f), 14);
		Circle(ToMap(BigCastleLayout::NWBastionCenter()), 9.f * UIScale, FLinearColor(0.24f, 0.22f, 0.20f, 0.88f), 14);
		Circle(ToMap(BigCastleLayout::NEBastionCenter()), 9.f * UIScale, FLinearColor(0.24f, 0.22f, 0.20f, 0.88f), 14);

		// Landmark highlights: Lower Granary Vault (Q1), Cistern water & bridges (Q2), Council dais (Q2), Cloister sky well (Q3), Throne dais (Q3), Sunken Undercroft (Q4), Forge (Q4).
		Rect(-58.5f, -30.5f, -35.5f, -15.5f, FLinearColor(0.16f, 0.16f, 0.21f, 0.88f));
		Rect(5.0f, 25.0f, -54.0f, -41.0f, FLinearColor(0.08f, 0.26f, 0.34f, 0.90f));
		Rect(12.7f, 17.3f, -54.0f, -41.0f, FLinearColor(0.26f, 0.24f, 0.22f, 0.95f));
		Rect(5.0f, 25.0f, -49.5f, -45.5f, FLinearColor(0.26f, 0.24f, 0.22f, 0.95f));
		Rect(53.0f, 58.5f, -32.0f, -19.0f, FLinearColor(0.42f, 0.34f, 0.18f, 0.88f));
		Rect(-50.5f, -32.5f, 25.0f, 35.0f, FLinearColor(0.09f, 0.14f, 0.24f, 0.92f)); // Q3 open midnight cloister sky well
		Rect(-24.0f, -11.0f, 53.5f, 58.5f, FLinearColor(0.46f, 0.32f, 0.16f, 0.90f)); // Q3 Sovereign Throne dais
		Rect(0.0f, 32.0f, 20.5f, 39.5f, FLinearColor(0.15f, 0.15f, 0.20f, 0.88f));    // Q4 Sunken Grand Undercroft
		Rect(12.2f, 17.8f, 8.2f, 11.8f, FLinearColor(0.55f, 0.24f, 0.10f, 0.92f));   // Q4 Central Forge Furnace

		// Solid castle walls (leaving clear gaps at every walkable Gothic doorway!).
		for (const FBox2D& WBox : BigCastleLayout::WallFootprints2D(1))
		{
			Rect(float(WBox.Min.X), float(WBox.Max.X), float(WBox.Min.Y), float(WBox.Max.Y), FLinearColor(0.76f, 0.72f, 0.64f, 0.95f));
		}
		// Warm glowing amber dots for Floor 2 switchback staircases.
		for (const BigCastleLayout::FStairFlight& St : BigCastleLayout::Stairs())
		{
			if (St.bHandrails)
			{
				Circle(ToMap((St.StartXY + St.EndXY) * 0.5f), 3.0f * UIScale, FLinearColor(1.f, 0.76f, 0.24f, 0.95f), 8);
			}
		}
	}

	// Border + Floor label.
	FCanvasBoxItem Frame(TopLeft, FVector2D(MapW, MapH));
	Frame.SetColor(FLinearColor(0.78f, 0.66f, 0.42f, 0.85f));
	Frame.LineThickness = 2.5f;
	Canvas->DrawItem(Frame);
	Text(bFloor2 ? TEXT("FLOOR 2 (4/4)  -  14,400 m^2") : TEXT("FLOOR 1 (4/4)  |  FLOOR 2 (4/4)"),
		TopLeft + FVector2D(MapW * 0.5f, MapH + 14.f * UIScale), 0.68f, FLinearColor(0.9f, 0.82f, 0.65f, 0.92f));

	// The enemies: red dots that blink once every 3 s (user's wish); those on the other floor are only rings. Multiplayer's partner: orange.
	// (GM is null on the joined multiplayer phone.)
	if (BigCastleRules::BlinkOn(GetWorld()->GetRealTimeSeconds()))
	{
		const FLinearColor Red(1.f, 0.12f, 0.08f, 1.f);
		for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
		{
			if (It->IsDead())
			{
				continue;
			}
			const FVector At = Lake->ToMetres(It->GetActorLocation());
			const FVector2D P = ToMap(FVector2D(At));
			if ((At.Z >= 5.2f) == bFloor2)
			{
				Circle(P, 6.f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.85f), 12);
				Circle(P, 4.8f * UIScale, Red, 12);
			}
			else
			{
				Ring(P, 4.8f * UIScale, Red, 2.f);
			}
		}
	}
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != C && !It->IsDead())
		{
			Circle(ToMap(FVector2D(Lake->ToMetres(It->GetActorLocation()))), 6.f * UIScale, FLinearColor(1.f, 0.45f, 0.05f, 1.f), 12);
		}
	}

	// Player position + facing arrow (+Y North up, +X East right!).
	const FVector2D Me = ToMap(FVector2D(LocalM.X, LocalM.Y));
	const float Yaw = FMath::DegreesToRadians(PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : C->GetActorRotation().Yaw);
	const FVector2D Fwd(FMath::Cos(Yaw), -FMath::Sin(Yaw));
	DrawPlayerOnMap(Me, Fwd, 6.2f);
}

void AFPSHUD::DrawGrandCastleMap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	using namespace GrandCastleLayout;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !C)
	{
		return;
	}
	const float Size = 200.f * UIScale;
	const FVector2D P(Canvas->ClipX * 0.5f - 380.f * UIScale - Size * 0.5f, 128.f * UIScale);
	const float FullSpan = MaxX - MinX; // full 128 m x 128 m First Floor (all 4 quarters, 36 halls!)
	auto ToMapXY = [&](float X, float Y)
	{
		const float NX = (Y - MinY) / FullSpan;
		const float NY = 1.f - (X - MinX) / FullSpan;
		return P + FVector2D(NX, NY) * Size;
	};
	auto Rect = [&](float X0, float X1, float Y0, float Y1, const FLinearColor& Col)
	{
		const FVector2D A = ToMapXY(X1, Y0);
		const FVector2D B = ToMapXY(X0, Y1);
		FCanvasTileItem Tile(A, B - A, Col);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};

	FCanvasTileItem Back(P, FVector2D(Size, Size), FLinearColor(0.06f, 0.05f, 0.05f, 0.80f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);

	const FVector PlayerM = Lake->ToMetres(C->GetActorLocation());
	const int32 ActiveFloor = FloorIndexAtZ(float(PlayerM.Z));
	const int32 CurrentRoom = RoomAt(float(PlayerM.X), float(PlayerM.Y), float(PlayerM.Z));

	if (ActiveFloor == RoofFloorIndex)
	{
		// Open-air Grand Castle Rooftop battlement floor plan: full courtyard, 4 corner watch-bastions & central Sky Sanctuary!
		Rect(BandMin[0], BandMax[GridN - 1], BandMin[0], BandMax[GridN - 1], FLinearColor(0.29f, 0.31f, 0.33f, 0.88f));
		for (const float SX : { -1.f, 1.f })
		{
			for (const float SY : { -1.f, 1.f })
			{
				const float X0 = (SX < 0.f) ? BandMin[0] : 52.6f, X1 = (SX < 0.f) ? -52.6f : BandMax[GridN - 1];
				const float Y0 = (SY < 0.f) ? BandMin[0] : 52.6f, Y1 = (SY < 0.f) ? -52.6f : BandMax[GridN - 1];
				Rect(X0, X1, Y0, Y1, FLinearColor(0.42f, 0.39f, 0.34f, 0.94f));
			}
		}
		Circle(ToMapXY(0.f, 0.f), (10.0f / (MaxX - MinX)) * Size, FLinearColor(0.54f, 0.45f, 0.30f, 0.92f), 16);
		Circle(ToMapXY(0.f, 0.f), (2.4f / (MaxX - MinX)) * Size, FLinearColor(0.98f, 0.84f, 0.34f, 0.98f), 12);
	}
	else
	{
		// All 36 built halls on the active floor (tinted subtly by quarter; current hall highlighted warmly)
		for (const FRoomSpec& R : Rooms())
		{
			if (R.Floor != ActiveFloor) { continue; }
			const bool bHere = (R.Id == CurrentRoom);
			const FLinearColor BaseCol = (R.Quarter == 1) ? FLinearColor(0.25f, 0.22f, 0.19f, 0.84f)
				: (R.Quarter == 2) ? FLinearColor(0.23f, 0.21f, 0.24f, 0.84f)
				: (R.Quarter == 3) ? FLinearColor(0.26f, 0.21f, 0.18f, 0.84f)
				: FLinearColor(0.22f, 0.24f, 0.21f, 0.84f);
			Rect(R.X0, R.X1, R.Y0, R.Y1, bHere ? FLinearColor(0.50f, 0.39f, 0.24f, 0.95f) : BaseCol);
		}
		// Arched interior doorways on the active floor
		for (const FDoorway& D : Doorways())
		{
			if (D.Floor != ActiveFloor) { continue; }
			if (D.bAlongX) { Rect(D.SpanMin, D.SpanMax, D.WallMin, D.WallMax, FLinearColor(0.38f, 0.32f, 0.24f, 0.92f)); }
			else           { Rect(D.WallMin, D.WallMax, D.SpanMin, D.SpanMax, FLinearColor(0.38f, 0.32f, 0.24f, 0.92f)); }
		}
	}
	// Grand staircases on the active floor (bright gold = open switchback; dark well = opening down to lower storey!)
	for (const FGrandStairSpec& St : GrandStairs())
	{
		const float LoX = FMath::Min(St.StartX, St.EndX), HiX = FMath::Max(St.StartX, St.EndX);
		if (St.Floor == ActiveFloor)
		{
			const FLinearColor FlightCol = St.bOpenToNextFloor ? FLinearColor(0.95f, 0.78f, 0.22f, 0.96f) : FLinearColor(0.72f, 0.54f, 0.24f, 0.85f);
			const FLinearColor LandCol = St.bOpenToNextFloor ? FLinearColor(1.0f, 0.86f, 0.32f, 0.98f) : FLinearColor(0.84f, 0.66f, 0.28f, 0.90f);
			Rect(LoX, HiX, St.Y0, St.Y1, FlightCol);
			if (St.bOpenToNextFloor)
			{
				Rect(LoX, HiX, St.UpperY0, St.UpperY1, FLinearColor(1.0f, 0.88f, 0.36f, 0.98f));
			}
			Rect(St.LandX0, St.LandX1, St.LandY0, St.LandY1, LandCol);
		}
		else if (St.bOpenToNextFloor && St.Floor + 1 == ActiveFloor)
		{
			// Open stairwell well leading down to the floor below (including Floor 5 wells on the Rooftop!)
			Rect(St.HoleX0, St.HoleX1, St.HoleY0, St.HoleY1, FLinearColor(0.10f, 0.08f, 0.07f, 0.92f));
			Rect(LoX, HiX, St.UpperY0, St.UpperY1, FLinearColor(0.95f, 0.78f, 0.22f, 0.96f));
		}
	}
	// Standing braziers (or the 24 watch-braziers of the roof) as tiny warm fire pips; not in the survival, where dots mean things to take
	const bool bSurvival = GM && GM->IsGrandCastle();
	if (bSurvival)
	{
	}
	else if (ActiveFloor == RoofFloorIndex)
	{
		for (const FVector2D& B : RoofBraziers())
		{
			Circle(ToMapXY(float(B.X), float(B.Y)), 2.2f * UIScale, FLinearColor(1.f, 0.60f, 0.12f, 0.98f), 8);
		}
	}
	else
	{
		for (const FBrazierSpec& Br : Braziers())
		{
			if (Room(Br.RoomId).Floor != ActiveFloor) { continue; }
			Circle(ToMapXY(float(Br.PosM.X), float(Br.PosM.Y)), 1.9f * UIScale, FLinearColor(1.f, 0.60f, 0.12f, 0.95f), 8);
		}
	}

	// Complete square fortress perimeter outline
	const FLinearColor Edge(0.88f, 0.84f, 0.74f, 0.90f);
	Line(P, P + FVector2D(Size, 0.f), Edge, 2.5f);
	Line(P + FVector2D(Size, 0.f), P + FVector2D(Size, Size), Edge, 2.5f);
	Line(P + FVector2D(Size, Size), P + FVector2D(0.f, Size), Edge, 2.5f);
	Line(P + FVector2D(0.f, Size), P, Edge, 2.5f);

	// What lies on this floor: a big dot in its colour while it is there, a small dark one until it is back.
	if (bSurvival)
	{
		auto Thing = [&](const FVector& At, GrandSurvival::ESupply Kind, bool bThere)
		{
			if (FloorIndexAtZ(float(At.Z)) == ActiveFloor)
			{
				const FVector2D M = ToMapXY(float(At.X), float(At.Y));
				Circle(M, (bThere ? 5.6f : 3.4f) * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.9f), 12);
				Circle(M, (bThere ? 4.4f : 2.4f) * UIScale, ACastleSupply::Colour(Kind) * (bThere ? FLinearColor::White : FLinearColor(0.45f, 0.45f, 0.45f, 1.f)), 12);
			}
		};
		for (const ALakeGameMode::FGrandSupply& Lying : GM->GetGrandSupplies())
		{
			Thing(Lying.Feet, Lying.Spec.Kind, Lying.Spec.Kind == GrandSurvival::ESupply::Weapon ? Lying.Gun.IsValid() : Lying.Actor.IsValid() && Lying.Actor->IsThere());
		}
		for (const TWeakObjectPtr<ACastleSupply>& Left : GM->GetGrandDrops())
		{
			if (Left.IsValid())
			{
				Thing(Lake->ToMetres(Left->GetActorLocation()), Left->GetKind(), true);
			}
		}
	}
	// The creatures (red; the golden thief golden) of this floor, and multiplayer's partner (orange).
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			const FVector E = Lake->ToMetres(It->GetActorLocation());
			if (bSurvival && FloorIndexAtZ(float(E.Z) - 1.f) != ActiveFloor)
			{
				continue;
			}
			if (It->GetGrandFoe() == GrandSurvival::EFoe::Thief)
			{
				Circle(ToMapXY(float(E.X), float(E.Y)), 8.f * UIScale, FLinearColor::White, 12);
				Circle(ToMapXY(float(E.X), float(E.Y)), 6.5f * UIScale, FLinearColor(1.f, 0.72f, 0.05f, 1.f), 12);
				continue;
			}
			Circle(ToMapXY(float(E.X), float(E.Y)), 6.f * UIScale, FLinearColor(1.f, 0.12f, 0.08f, 1.f), 12);
		}
	}
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != C && !It->IsDead())
		{
			const FVector E = Lake->ToMetres(It->GetActorLocation());
			Circle(ToMapXY(float(E.X), float(E.Y)), 7.f * UIScale, FLinearColor(1.f, 0.45f, 0.05f, 1.f), 12);
		}
	}

	// Player blue dot + directional arrow
	const FVector2D Me = ToMapXY(float(PlayerM.X), float(PlayerM.Y));
	const float Yaw = FMath::DegreesToRadians(PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : C->GetActorRotation().Yaw);
	const FVector2D Fwd(FMath::Sin(Yaw), -FMath::Cos(Yaw));
	DrawPlayerOnMap(Me, Fwd, 7.0f);

	// The floor and the hall (on the roof: which part of it).
	OutlinedText(GrandSurvival::Floor(ActiveFloor).Name, P + FVector2D(Size * 0.5f, Size + 18.f * UIScale), 0.72f, FLinearColor(1.f, 0.88f, 0.48f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
	const FString Place = ActiveFloor == RoofFloorIndex ? FString(RoofZoneName(float(PlayerM.X), float(PlayerM.Y))) : CurrentRoom != INDEX_NONE ? FString(Room(CurrentRoom).Name) : FString();
	if (!Place.IsEmpty())
	{
		OutlinedText(Place.ToUpper(), P + FVector2D(Size * 0.5f, Size + 44.f * UIScale), 0.6f, FLinearColor(0.96f, 0.92f, 0.84f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.88f));
	}
}

void AFPSHUD::DrawCastleMap(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !C)
	{
		return;
	}
	const float Size = 204.f * UIScale;
	const FVector2D P(Canvas->ClipX * 0.5f - 380.f * UIScale - Size * 0.5f, 215.f * UIScale - Size * 0.5f);
	// The whole castle, from the ward's south towers to the North terrace; only the storey the player is on is drawn.
	constexpr float HalfM = 68.f, MidXM = -31.f;
	const float HalfHeightCm = C->GetSimpleCollisionHalfHeight();
	const CastleNav::EStorey Storey = CastleNav::StoreyOf(CastleNav::ZoneAt(Lake->ToMetres(C->GetActorLocation() - FVector(0.f, 0.f, HalfHeightCm))));
	auto ToMapXY = [&](const FVector2D& Metres)
	{
		// North (+X) up, East (+Y) right.
		return P + FVector2D(0.5f + Metres.Y / (2.f * HalfM), 0.5f - (Metres.X - MidXM) / (2.f * HalfM)) * Size;
	};
	auto Rect = [&](float X0, float X1, float Y0, float Y1, const FLinearColor& Col)
	{
		const FVector2D A = ToMapXY(FVector2D(X1, Y0)); // top-left (max X, min Y)
		const FVector2D B = ToMapXY(FVector2D(X0, Y1)); // bottom-right (min X, max Y)
		FCanvasTileItem Tile(A, B - A, Col);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};
	// Translucent alpine-valley backing + cyan North open-sky defense indicator band.
	FCanvasTileItem Back(P, FVector2D(Size, Size), FLinearColor(0.08f, 0.16f, 0.12f, 0.62f));
	Back.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Back);
	Rect(CastleLayout::WallNorthX, MidXM + HalfM, -HalfM, HalfM, FLinearColor(0.20f, 0.52f, 0.88f, 0.35f));

	const FLinearColor Stone(0.68f, 0.62f, 0.50f, 0.82f), Hall(0.18f, 0.32f, 0.56f, 0.92f), Rock(0.16f, 0.15f, 0.14f, 0.85f);
	const FLinearColor Lawn(0.18f, 0.52f, 0.18f, 0.85f), YardStone(0.42f, 0.37f, 0.30f, 0.9f);
	if (Storey == CastleNav::EStorey::Top)
	{
		// Castle courtyard flagstones, North Sky-Terrace, South Royal Keep, the roof terrace south of it.
		Rect(CastleLayout::WallSouthX, CastleLayout::TerraceInnerX, CastleLayout::WallWestY, CastleLayout::WallEastY, Stone);
		Rect(CastleLayout::TerraceInnerX, CastleLayout::TerraceOuterX, -CastleLayout::TerraceHalfY, CastleLayout::TerraceHalfY, FLinearColor(0.84f, 0.78f, 0.65f, 0.88f));
		Rect(CastleLayout::WardSouthX, CastleLayout::WallSouthX, -CastleLayout::OuterOutY, CastleLayout::OuterOutY, FLinearColor(0.60f, 0.55f, 0.46f, 0.82f));
		Rect(CastleLayout::KeepBackX, CastleLayout::KeepFrontX, -CastleLayout::KeepHalfY, CastleLayout::KeepHalfY, Hall);
		for (const CastleLayout::FGardenBed& Bed : CastleLayout::GardenBeds())
		{
			Rect(Bed.X0, Bed.X1, Bed.Y0, Bed.Y1, Lawn);
		}
		Circle(ToMapXY(CastleLayout::FountainCenter()), CastleLayout::FountainBasinRadius / (2.f * HalfM) * Size, FLinearColor(0.2f, 0.72f, 0.95f, 0.95f), 16);
	}
	else
	{
		// The rooms of this storey, solid rock under the courtyard.
		const bool bMid = Storey == CastleNav::EStorey::Mid;
		Rect(CastleLayout::WardSouthX, CastleLayout::WallNorthX, -CastleLayout::OuterOutY, CastleLayout::OuterOutY, Rock);
		Rect(CastleLayout::WardInX, bMid ? CastleLayout::MidNorthX : CastleLayout::LowCoreX, -CastleLayout::OuterInY, CastleLayout::OuterInY, Stone);
		if (bMid)
		{
			Rect(CastleLayout::MidCoreX, CastleLayout::MidNorthX, -CastleLayout::MidCoreHalfY, CastleLayout::MidCoreHalfY, Rock);
		}
		for (int32 i = 0; i <= CastleLayout::PartOpenings().Num(); ++i)
		{
			// The wall between the hall and the ward, with its doorways.
			const TArray<CastleLayout::FOpening> Doors = CastleLayout::PartOpenings();
			const float Y0 = i == 0 ? -CastleLayout::OuterInY : Doors[i - 1].Y + Doors[i - 1].Width * 0.5f;
			const float Y1 = i == Doors.Num() ? CastleLayout::OuterInY : Doors[i].Y - Doors[i].Width * 0.5f;
			Rect(CastleLayout::PartX0, CastleLayout::PartX1, Y0, Y1, Rock);
		}
	}
	// The closed yard (deep below the roofs) with its lawns and well.
	Rect(CastleLayout::YardX0, CastleLayout::YardX1, -CastleLayout::YardHalfY, CastleLayout::YardHalfY, YardStone);
	for (const CastleLayout::FGardenBed& Bed : CastleLayout::YardBeds())
	{
		Rect(Bed.X0, Bed.X1, Bed.Y0, Bed.Y1, Lawn);
	}
	Circle(ToMapXY(CastleLayout::YardWell()), 1.8f / (2.f * HalfM) * Size, FLinearColor(0.2f, 0.72f, 0.95f, 0.95f), 10);

	// Corner towers (royal blue spires).
	TArray<CastleLayout::FTower> Towers = CastleLayout::CornerTowers();
	Towers.Append(CastleLayout::WardTowers());
	for (const CastleLayout::FTower& T : Towers)
	{
		Circle(ToMapXY(T.Center), T.Radius / (2.f * HalfM) * Size, FLinearColor(0.16f, 0.34f, 0.68f, 0.95f), 16);
	}

	// Crisp border frame + "N" sky-front marker.
	const FLinearColor Edge(1.f, 0.94f, 0.78f, 0.8f);
	Line(P, P + FVector2D(Size, 0.f), Edge, 2.f);
	Line(P + FVector2D(Size, 0.f), P + FVector2D(Size, Size), Edge, 2.f);
	Line(P + FVector2D(Size, Size), P + FVector2D(0.f, Size), Edge, 2.f);
	Line(P + FVector2D(0.f, Size), P, Edge, 2.f);
	Text(TEXT("N"), P + FVector2D(Size * 0.5f, -14.f * UIScale), 0.6f, White);
	Text(FString::Printf(TEXT("FLOOR %d / 3"), Storey == CastleNav::EStorey::Top ? 3 : Storey == CastleNav::EStorey::Mid ? 2 : 1), P + FVector2D(Size * 0.5f, Size + 16.f * UIScale), 0.6f, White);

	// Clamped map point helper (incoming mountain flyers pin cleanly to the North/side edges so you see where they arrive from!).
	auto ToMapClamped = [&](const FVector& WorldPos)
	{
		const FVector2D M = FVector2D(WorldPos - Lake->GetActorLocation()) / 100.f;
		const float Lim = HalfM * 0.94f;
		return ToMapXY(FVector2D(FMath::Clamp(M.X, MidXM - Lim, MidXM + Lim), FMath::Clamp(M.Y, -Lim, Lim)));
	};

	// Living allies (Shotgun Fighter & Machine Gunner) in bright green.
	const FLinearColor Green(0.15f, 1.f, 0.25f, 1.f);
	if (const AAllyFighter* F = AAllyFighter::Find(GetWorld()); F && !F->IsDead())
	{
		Circle(ToMapClamped(F->GetActorLocation()), 5.5f * UIScale, Green, 12);
	}
	if (const AAllyGunner* G = AAllyGunner::Find(GetWorld()); G && !G->IsDead())
	{
		Circle(ToMapClamped(G->GetActorLocation()), 5.5f * UIScale, Green, 12);
	}

	// The other player of two.
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != C && !It->IsDead())
		{
			Circle(ToMapClamped(It->GetActorLocation()), 6.5f * UIScale, FLinearColor(1.f, 0.45f, 0.05f, 1.f), 12);
		}
	}

	// Living flying enemies (big-winged flyers shown slightly larger so you can spot heavy threats).
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It) // (a joined phone has no game mode to ask)
	{
		const AEnemyBase* E = *It;
		if (IsValid(E) && !E->IsDead())
		{
			const AEnemyCreature* Cr = Cast<AEnemyCreature>(E);
			const bool bBig = Cr && Cr->IsBigWings();
			const FVector2D Ep = ToMapClamped(E->GetActorLocation());
			const float Rad = (bBig ? 6.8f : 4.8f) * UIScale;
			Circle(Ep, Rad + 1.5f * UIScale, FLinearColor(0.f, 0.f, 0.f, 0.85f), 12);
			Circle(Ep, Rad, bBig ? FLinearColor(1.f, 0.22f, 0.05f, 1.f) : FLinearColor(1.f, 0.08f, 0.12f, 1.f), 12);
		}
	}

	// Player arrow + big blue dot.
	const FVector2D Me = ToMapClamped(C->GetActorLocation());
	const float Yaw = FMath::DegreesToRadians(PlayerOwner ? PlayerOwner->GetControlRotation().Yaw : C->GetActorRotation().Yaw);
	const FVector2D Fwd(FMath::Sin(Yaw), -FMath::Cos(Yaw));
	DrawPlayerOnMap(Me, Fwd, 8.5f);
}

void AFPSHUD::DrawTestSetup()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	Text(TEXT("TEST MODE"), FVector2D(W * 0.5f, H * 0.055f), 2.4f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(FString::Printf(TEXT("Map: NOTHINGNESS   -   Choose enemies and counts   (Total: %d)"), TestConfig.Total()),
		FVector2D(W * 0.5f, H * 0.118f), 1.05f, White);

	const float X0 = W * 0.5f - 880.f * S;
	const float ColGap = 50.f * S;
	const float ColW = (1760.f * S - ColGap) * 0.5f;
	// Two columns of 6 rows (12 enemy kinds); rows as tall as a tap target.
	constexpr int32 RowsPerCol = (TestRules::NumOptions + 1) / 2;
	const float RowH = 96.f * S;
	const float RowGap = 8.f * S;
	const float BtnW = 96.f * S;
	const float NumW = 116.f * S;
	const float BtnGap = 6.f * S;
	const float ControlsW = 4.f * BtnW + NumW + 4.f * BtnGap;

	for (int32 i = 0; i < TestRules::NumOptions; ++i)
	{
		const int32 Col = i / RowsPerCol;
		const int32 Row = i % RowsPerCol;
		const float CX = X0 + Col * (ColW + ColGap);
		const float Y = H * 0.16f + Row * (RowH + RowGap);
		const int32 Count = TestConfig.Get(i);

		FCanvasTileItem RowBg(FVector2D(CX, Y), FVector2D(ColW, RowH),
			Count > 0 ? FLinearColor(0.22f, 0.18f, 0.06f, 0.55f) : FLinearColor(0.06f, 0.07f, 0.08f, 0.48f));
		RowBg.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(RowBg);

		Text(TestRules::Option(i).Label, FVector2D(CX + 18.f * S, Y + RowH * 0.5f - 20.f * S), 1.05f,
			Count > 0 ? Accent : White, false);

		float BX = CX + ColW - ControlsW - 8.f * S;
		const float BY = Y + 2.f * S;
		const float BH = RowH - 4.f * S;
		AddButton(FBox2D(FVector2D(BX, BY), FVector2D(BX + BtnW, BY + BH)), TEXT("-10"), EMenuButton::TestMinus10, i, false, Count > 0, 1.05f);
		BX += BtnW + BtnGap;
		AddButton(FBox2D(FVector2D(BX, BY), FVector2D(BX + BtnW, BY + BH)), TEXT("-"), EMenuButton::TestMinus, i, false, Count > 0, 1.5f);
		BX += BtnW + BtnGap;
		AddButton(FBox2D(FVector2D(BX, BY), FVector2D(BX + NumW, BY + BH)), FString::FromInt(Count), EMenuButton::TestEditCount, i, Count > 0, true, 1.35f);
		BX += NumW + BtnGap;
		AddButton(FBox2D(FVector2D(BX, BY), FVector2D(BX + BtnW, BY + BH)), TEXT("+"), EMenuButton::TestPlus, i, false, Count < TestRules::MaxCount, 1.5f);
		BX += BtnW + BtnGap;
		AddButton(FBox2D(FVector2D(BX, BY), FVector2D(BX + BtnW, BY + BH)), TEXT("+10"), EMenuButton::TestPlus10, i, false, Count < TestRules::MaxCount, 1.05f);
	}

	Text(TEXT("Tap any number box to type a custom count (0 - 9999)"), FVector2D(W * 0.5f, H * 0.775f), 0.9f, FLinearColor(0.85f, 0.85f, 0.85f, 0.9f));

	const float BotY = H * 0.835f;
	const float BotH = 100.f * S;
	const float Gap = 26.f * S;
	const float BackW = 360.f * S, ClearW = 360.f * S, StartW = 540.f * S;
	float BX = W * 0.5f - (BackW + ClearW + StartW + 2.f * Gap) * 0.5f;
	AddButton(FBox2D(FVector2D(BX, BotY), FVector2D(BX + BackW, BotY + BotH)), TEXT("BACK"), EMenuButton::Back, 0, false);
	BX += BackW + Gap;
	AddButton(FBox2D(FVector2D(BX, BotY), FVector2D(BX + ClearW, BotY + BotH)), TEXT("CLEAR ALL"), EMenuButton::TestClear, 0, false, TestConfig.Total() > 0, 1.35f);
	BX += ClearW + Gap;
	const FBox2D StartRect(FVector2D(BX, BotY), FVector2D(BX + StartW, BotY + BotH));
	AddButton(StartRect, TEXT("START"), EMenuButton::TestStart, 0, true);
	NewGameRect = StartRect;
	DrawNotice(H * 0.96f);
}

void AFPSHUD::DrawTestCount()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	const TestRules::FEnemyOption& Opt = TestRules::Option(TestEditIndex);
	Text(FString::Printf(TEXT("COUNT: %s"), Opt.Label), FVector2D(W * 0.5f, H * 0.08f), 2.2f, FLinearColor(1.f, 0.85f, 0.35f));

	const FVector2D FieldPos(W * 0.5f - 480.f * S, H * 0.16f), FieldSize(960.f * S, 104.f * S);
	FCanvasTileItem Field(FieldPos, FieldSize, FLinearColor(1.f, 1.f, 1.f, 0.92f));
	Field.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Field);
	const bool bBlink = FMath::Fmod(float(FPlatformTime::Seconds()), 1.f) < 0.55f;
	if (Typed.IsEmpty())
	{
		Text(FString::Printf(TEXT("Type count (current: %d)"), TestConfig.Get(TestEditIndex)),
			FieldPos + FieldSize * 0.5f, 1.2f, FLinearColor(0.45f, 0.45f, 0.45f, 1.f));
	}
	else
	{
		OutlinedText(Typed + (bBlink ? TEXT("|") : TEXT(" ")), FieldPos + FieldSize * 0.5f, 1.8f,
			FLinearColor(0.05f, 0.05f, 0.05f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.f));
	}

	const TCHAR* Rows[] = { TEXT("12345"), TEXT("67890") };
	const float KeyW = 180.f * S, KeyH = 114.f * S, Gap = 14.f * S;
	float Y = H * 0.31f;
	for (int32 r = 0; r < 2; ++r)
	{
		float X = W * 0.5f - (5.f * KeyW + 4.f * Gap) * 0.5f;
		for (int32 k = 0; k < 5; ++k)
		{
			const TCHAR Ch = Rows[r][k];
			AddButton(FBox2D(FVector2D(X, Y), FVector2D(X + KeyW, Y + KeyH)), FString::Chr(Ch), EMenuButton::Key, int32(Ch), false, true, 1.8f);
			X += KeyW + Gap;
		}
		Y += KeyH + Gap;
	}
	Y += 16.f * S;
	const float ActW = 300.f * S;
	float X = W * 0.5f - (3.f * ActW + 2.f * Gap) * 0.5f;
	AddButton(FBox2D(FVector2D(X, Y), FVector2D(X + ActW, Y + KeyH)), TEXT("DELETE"), EMenuButton::KeyBackspace, 0, false, true, 1.35f);
	X += ActW + Gap;
	const FBox2D OkRect(FVector2D(X, Y), FVector2D(X + ActW, Y + KeyH));
	AddButton(OkRect, TEXT("OK"), EMenuButton::KeyOk, 0, true, true, 1.5f);
	NewGameRect = OkRect;
	X += ActW + Gap;
	AddButton(FBox2D(FVector2D(X, Y), FVector2D(X + ActW, Y + KeyH)), TEXT("BACK"), EMenuButton::Back, 0, false, true, 1.35f);
}

void AFPSHUD::DrawInfo()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	Text(TEXT("INFO"), FVector2D(W * 0.5f, H * 0.045f), 2.2f, FLinearColor(1.f, 0.85f, 0.35f));

	// 3 tabs for the 3 tables.
	const TCHAR* Tabs[] = { TEXT("WAVES"), TEXT("SURVIVAL"), TEXT("GUN DPS") };
	for (int32 t = 0; t < 3; ++t)
	{
		const FVector2D P(W * 0.5f - 570.f * S + t * 390.f * S, H * 0.088f);
		AddButton(FBox2D(P, P + FVector2D(360.f, 96.f) * S), Tabs[t], EMenuButton::InfoTab, t, int32(InfoTab) == t, true, 1.4f);
	}
	if (const ALakeGameMode* InfoMode = GetWorld()->GetAuthGameMode<ALakeGameMode>(); InfoMode && InfoMode->GetMatchState() == ELakeMatchState::Menu)
	{
		const FVector2D P(W * 0.5f + 620.f * S, H * 0.088f);
		AddButton(FBox2D(P, P + FVector2D(290.f, 96.f) * S), TEXT("TUTORIAL"), EMenuButton::TutorialStart, 0, false, true, 1.3f);
	}

	const float X0 = W * 0.5f - 860.f * S;
	const float TableW = 1720.f * S;
	auto DrawRowBg = [&](float Y, float RowH, const FLinearColor& Col)
	{
		FCanvasTileItem Tile(FVector2D(X0, Y), FVector2D(TableW, RowH), Col);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	};
	auto FmtNum = [](float V) -> FString
	{
		return FMath::Abs(V - FMath::RoundToFloat(V)) < 0.05f ? FString::Printf(TEXT("%d"), FMath::RoundToInt(V)) : FString::Printf(TEXT("%.1f"), V);
	};
	const FLinearColor HeaderBg(0.18f, 0.14f, 0.05f, 0.82f);
	const FLinearColor EvenBg(0.06f, 0.07f, 0.08f, 0.58f);
	const FLinearColor OddBg(0.11f, 0.12f, 0.14f, 0.58f);
	const FLinearColor DimCell(0.65f, 0.65f, 0.65f, 0.55f);

	bool bShowPaging = false;
	bool bCanPrev = false;
	bool bCanNext = false;
	FString PrevLabel = TEXT("< PREV");
	FString NextLabel = TEXT("NEXT >");

	if (InfoTab == EInfoTab::Waves)
	{
		InfoLevel = FMath::Clamp(InfoLevel, 1, LevelPlans::MaxLakeDays);
		// Level selector buttons.
		const float LBtnGap = 12.f * S;
		const float NBtn = float(LevelPlans::MaxLakeDays);
		const float LBtnW = (TableW - (NBtn - 1.f) * LBtnGap) / NBtn;
		const float LBtnY = H * 0.19f;
		const float LBtnH = 96.f * S;
		for (int32 L = 1; L <= LevelPlans::MaxLakeDays; ++L)
		{
			const float LX = X0 + (L - 1) * (LBtnW + LBtnGap);
			AddButton(FBox2D(FVector2D(LX, LBtnY), FVector2D(LX + LBtnW, LBtnY + LBtnH)), FString::Printf(TEXT("M%d"), L), EMenuButton::InfoLevel, L, InfoLevel == L, true, 1.3f);
		}

		const GameInfo::FLevelWaveTable Table = GameInfo::WaveTableForLevel(InfoLevel, FGameSettings::Get().EnemyCountScale());
		constexpr int32 PerPage = 8;
		const int32 NumPages = FMath::Max(1, (Table.Rows.Num() + PerPage - 1) / PerPage);
		InfoWavesPage = FMath::Clamp(InfoWavesPage, 0, NumPages - 1);
		bShowPaging = NumPages > 1;
		bCanPrev = InfoWavesPage > 0;
		bCanNext = InfoWavesPage + 1 < NumPages;

		const FString NoteLine = NumPages > 1
			? FString::Printf(TEXT("%s   (Page %d/%d)"), *Table.Note, InfoWavesPage + 1, NumPages)
			: Table.Note;
		Text(NoteLine, FVector2D(W * 0.5f, H * 0.302f), 0.78f, White);

		// Columns: WAVE, SPEAR, ARCH, FLYER, GIANT, SNAKE, BRUTE, RUN, TREE, TOTAL.
		const float ColW[] = { 325.f, 155.f, 155.f, 155.f, 155.f, 155.f, 155.f, 155.f, 155.f, 155.f };
		const TCHAR* Headers[] = { TEXT("WAVE"), TEXT("SPEAR"), TEXT("ARCHER"), TEXT("FLYER"), TEXT("GIANT"), TEXT("SNAKE"), TEXT("BRUTE"), TEXT("RUNNER"), TEXT("TREE"), TEXT("TOTAL") };
		float ColCenter[10];
		float CX = X0;
		for (int32 c = 0; c < 10; ++c)
		{
			ColCenter[c] = CX + ColW[c] * S * 0.5f;
			CX += ColW[c] * S;
		}
		float Y = H * 0.33f;
		const float HeadH = 44.f * S;
		DrawRowBg(Y, HeadH, HeaderBg);
		for (int32 c = 0; c < 10; ++c)
		{
			Text(Headers[c], FVector2D(ColCenter[c], Y + HeadH * 0.5f), 0.78f, Accent);
		}
		Y += HeadH + 2.f * S;

		auto DrawWaveRow = [&](const FString& Label, const GameInfo::FWaveInfoRow& R, float RowH, const FLinearColor& Bg, const FLinearColor& LabelCol)
		{
			DrawRowBg(Y, RowH, Bg);
			const float CY = Y + RowH * 0.5f;
			Text(Label, FVector2D(ColCenter[0], CY), 0.82f, LabelCol);
			const int32 Vals[9] = { R.Spear, R.Archer, R.Flyer, R.Giant, R.Snake, R.Brute, R.Runner, R.Tree, R.Total };
			for (int32 k = 0; k < 9; ++k)
			{
				const bool bTotal = k == 8;
				Text(Vals[k] > 0 ? FString::FromInt(Vals[k]) : FString(TEXT("-")),
					FVector2D(ColCenter[k + 1], CY), 0.85f, Vals[k] > 0 ? (bTotal ? Accent : FLinearColor::White) : DimCell);
			}
			Y += RowH + 2.f * S;
		};

		const float RowH = 50.f * S;
		const int32 StartIdx = InfoWavesPage * PerPage;
		const int32 EndIdx = FMath::Min(Table.Rows.Num(), StartIdx + PerPage);
		for (int32 i = StartIdx; i < EndIdx; ++i)
		{
			const GameInfo::FWaveInfoRow& R = Table.Rows[i];
			const FString Lbl = R.WaveNumber > 0 ? FString::Printf(TEXT("Wave %d"), R.WaveNumber) : FString(TEXT("Before wave 1"));
			DrawWaveRow(Lbl, R, RowH, (i - StartIdx) % 2 == 0 ? EvenBg : OddBg, FLinearColor::White);
		}
		Y += 4.f * S;
		DrawWaveRow(TEXT("TOTAL"), Table.Totals, 48.f * S, HeaderBg, Accent);
	}
	else if (InfoTab == EInfoTab::Survival)
	{
		InfoSurvivalStart = FMath::Max(1, InfoSurvivalStart);
		bShowPaging = true;
		bCanPrev = InfoSurvivalStart > 1;
		bCanNext = InfoSurvivalStart < 991;
		PrevLabel = TEXT("< -10 WAVES");
		NextLabel = TEXT("+10 WAVES >");

		Text(TEXT("6 melee spear creatures / wave   |   HP x1.1 / wave   |   DMG +1% (min +1) / wave   |   Shop every 6 waves"),
			FVector2D(W * 0.5f, H * 0.205f), 0.8f, White);

		const float ColW[] = { 240.f, 240.f, 340.f, 310.f, 310.f, 280.f };
		const TCHAR* Headers[] = { TEXT("WAVE"), TEXT("ENEMIES"), TEXT("HEALTH"), TEXT("STAB DMG"), TEXT("BASH DMG"), TEXT("SHOP") };
		float ColCenter[6];
		float CX = X0;
		for (int32 c = 0; c < 6; ++c)
		{
			ColCenter[c] = CX + ColW[c] * S * 0.5f;
			CX += ColW[c] * S;
		}
		float Y = H * 0.24f;
		const float HeadH = 48.f * S;
		DrawRowBg(Y, HeadH, HeaderBg);
		for (int32 c = 0; c < 6; ++c)
		{
			Text(Headers[c], FVector2D(ColCenter[c], Y + HeadH * 0.5f), 0.9f, Accent);
		}
		Y += HeadH + 3.f * S;

		const TArray<GameInfo::FSurvivalWaveRow> Rows = GameInfo::SurvivalTable(InfoSurvivalStart, 10);
		const float RowH = 56.f * S;
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			const GameInfo::FSurvivalWaveRow& R = Rows[i];
			const FLinearColor Bg = R.bShopAfter ? FLinearColor(0.24f, 0.2f, 0.05f, 0.65f) : (i % 2 == 0 ? EvenBg : OddBg);
			DrawRowBg(Y, RowH, Bg);
			const float CY = Y + RowH * 0.5f;
			Text(FString::Printf(TEXT("Wave %d"), R.Wave), FVector2D(ColCenter[0], CY), 0.95f, R.bShopAfter ? Accent : FLinearColor::White);
			Text(FString::FromInt(R.Enemies), FVector2D(ColCenter[1], CY), 0.95f, White);
			Text(FString::Printf(TEXT("%d HP"), FMath::RoundToInt(R.Health)), FVector2D(ColCenter[2], CY), 0.95f, FLinearColor(0.55f, 1.f, 0.5f, 1.f));
			Text(FmtNum(R.StabDamage), FVector2D(ColCenter[3], CY), 0.95f, FLinearColor(1.f, 0.48f, 0.38f, 1.f));
			Text(FmtNum(R.BashDamage), FVector2D(ColCenter[4], CY), 0.95f, FLinearColor(1.f, 0.72f, 0.45f, 1.f));
			Text(R.bShopAfter ? TEXT("SHOP AFTER") : TEXT("-"), FVector2D(ColCenter[5], CY), 0.85f, R.bShopAfter ? Accent : DimCell);
			Y += RowH + 3.f * S;
		}
	}
	else
	{
		InfoDpsStartLevel = FMath::Max(0, InfoDpsStartLevel);
		constexpr int32 NumCols = 8;
		bShowPaging = true;
		bCanPrev = InfoDpsStartLevel > 0;
		bCanNext = InfoDpsStartLevel < 95;
		PrevLabel = TEXT("< -5 LV");
		NextLabel = TEXT("+5 LV >");

		Text(TEXT("Sustained DPS (with reload) when ONLY Damage is leveled up  (x1.1 per level)"),
			FVector2D(W * 0.5f, H * 0.205f), 0.82f, White);

		const float NameW = 320.f;
		const float ValW = (1720.f - NameW) / float(NumCols);
		float Y = H * 0.238f;
		const float HeadH = 44.f * S;
		DrawRowBg(Y, HeadH, HeaderBg);
		Text(TEXT("WEAPON"), FVector2D(X0 + NameW * 0.5f * S, Y + HeadH * 0.5f), 0.85f, Accent);
		for (int32 c = 0; c < NumCols; ++c)
		{
			const float CX = X0 + (NameW + (c + 0.5f) * ValW) * S;
			Text(FString::Printf(TEXT("Lv %d"), InfoDpsStartLevel + c), FVector2D(CX, Y + HeadH * 0.5f), 0.85f, Accent);
		}
		Y += HeadH + 2.f * S;

		const TArray<EWeapon>& Weapons = GameInfo::DpsWeapons();
		const float RowH = FMath::Min(45.f * S, (H * 0.868f - Y) / Weapons.Num() - 2.f * S); // all of them above the buttons
		for (int32 i = 0; i < Weapons.Num(); ++i)
		{
			const EWeapon Wp = Weapons[i];
			DrawRowBg(Y, RowH, i % 2 == 0 ? EvenBg : OddBg);
			const float CY = Y + RowH * 0.5f;
			Text(FWeaponSpec::Get(Wp).Name, FVector2D(X0 + 18.f * S, CY - 16.f * S), 0.8f, FLinearColor::White, false);
			for (int32 c = 0; c < NumCols; ++c)
			{
				const float CX = X0 + (NameW + (c + 0.5f) * ValW) * S;
				const float Dps = GameInfo::SustainedDps(Wp, InfoDpsStartLevel + c);
				Text(FString::Printf(TEXT("%d"), FMath::RoundToInt(Dps)), FVector2D(CX, CY), 0.82f,
					c == 0 ? White : FLinearColor(0.75f, 0.96f, 0.72f, 1.f));
			}
			Y += RowH + 2.f * S;
		}
	}

	// Bottom bar: optional PREV/NEXT + BACK.
	const float BotY = H * 0.875f;
	const float BotH = 96.f * S;
	const float BackW = 460.f * S;
	const FBox2D BackRect(FVector2D(W * 0.5f - BackW * 0.5f, BotY), FVector2D(W * 0.5f + BackW * 0.5f, BotY + BotH));
	AddButton(BackRect, TEXT("BACK"), EMenuButton::Back, 0, true);
	NewGameRect = BackRect;
	if (bShowPaging)
	{
		const float NavW = 340.f * S;
		AddButton(FBox2D(FVector2D(X0, BotY), FVector2D(X0 + NavW, BotY + BotH)), PrevLabel, EMenuButton::InfoPrev, 0, false, bCanPrev, 1.25f);
		AddButton(FBox2D(FVector2D(X0 + TableW - NavW, BotY), FVector2D(X0 + TableW, BotY + BotH)), NextLabel, EMenuButton::InfoNext, 0, false, bCanNext, 1.25f);
	}
}

// ------------------------------------------------------------------ survival multiplayer

void AFPSHUD::DrawOpenGames()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = UIScale;
	const FInternetPlay& Internet = FInternetPlay::Get();
	const FWifiPlay& Wifi = FWifiPlay::Get();
	TArray<FOpenGame> Games = bHostInternet ? Internet.GetGames() : Wifi.GetGames();
#if !UE_BUILD_SHIPPING
	if (bShotGames)
	{
		for (int32 i = 0; i < 5; ++i)
		{
			FOpenGame& G = Games.AddDefaulted_GetRef();
			G.Map = MultiRules::EMap(i);
			G.Wave = i * 3;
			G.Version = i == 3 ? FString(TEXT("old")) : FOpenGame::OwnVersion();
		}
	}
#endif
	Text(bHostInternet ? TEXT("GAMES YOU CAN JOIN: INTERNET") : TEXT("GAMES YOU CAN JOIN: SAME WI-FI"), FVector2D(W * 0.5f, H * 0.08f), 2.2f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(TEXT("Tap one to play there. Private games aren't shown: they need their code."), FVector2D(W * 0.5f, H * 0.155f), 1.05f, White);
	// Two columns of four, a small picture of the map in each.
	constexpr int32 Rows = 4, MaxShown = Rows * 2;
	const int32 Num = FMath::Min(Games.Num(), MaxShown);
	const FVector2D Size(FMath::Min(880.f * S, (W - SafeLeft - SafeRight) * 0.5f - 30.f * S), 132.f * S);
	const float Top = H * 0.2f, Gap = 14.f * S;
	const bool bBusy = bHostInternet ? Internet.GetState() == FInternetPlay::EState::Connecting || Internet.GetState() == FInternetPlay::EState::Joined : Wifi.GetState() == FWifiPlay::EState::Found;
	for (int32 i = 0; i < Num; ++i)
	{
		const FOpenGame& G = Games[i];
		const MultiRules::FMapInfo& Info = MultiRules::Get(G.Map);
		const FVector2D P(Num > Rows ? W * 0.5f + (i < Rows ? -Size.X - Gap * 0.5f : Gap * 0.5f) : W * 0.5f - Size.X * 0.5f, Top + (i % Rows) * (Size.Y + Gap));
		AddButton(FBox2D(P, P + Size), FString(), EMenuButton::JoinOpen, i, false, !bBusy);
		TObjectPtr<UTexture2D>* Loaded = MapPictures.Find(Info.Texture);
		if (!Loaded)
		{
			Loaded = &MapPictures.Add(Info.Texture, LoadObject<UTexture2D>(nullptr, Info.Texture, nullptr, LOAD_NoWarn | LOAD_Quiet));
		}
		const float PicH = Size.Y - 16.f * S, PicW = PicH * 16.f / 9.f;
		if (UTexture2D* Pic = *Loaded; Pic && Pic->GetResource())
		{
			FCanvasTileItem Tile(P + FVector2D(8.f, 8.f) * S, Pic->GetResource(), FVector2D(PicW, PicH), FLinearColor::White);
			Tile.BlendMode = SE_BLEND_Opaque;
			Canvas->DrawItem(Tile);
		}
		const float TextX = P.X + PicW + 34.f * S;
		Text(Info.Name, FVector2D(TextX, P.Y + 14.f * S), 1.45f, FLinearColor(1.f, 0.85f, 0.35f), false);
		Text(G.About(), FVector2D(TextX, P.Y + 62.f * S), 1.f, White, false);
		if (!G.IsSameVersion())
		{
			Text(TEXT("another version of the game: may not work"), FVector2D(TextX, P.Y + 94.f * S), 0.8f, FLinearColor(1.f, 0.6f, 0.3f, 1.f), false);
		}
		Text(TEXT("JOIN"), FVector2D(P.X + Size.X - 80.f * S, P.Y + Size.Y * 0.5f), 1.5f, FLinearColor(0.5f, 1.f, 0.45f, 1.f));
	}
	FString Line = bHostInternet ? Internet.GetStatus() : Wifi.GetStatus();
	const bool bFailed = bHostInternet ? Internet.GetState() == FInternetPlay::EState::Failed : Wifi.GetState() == FWifiPlay::EState::Failed;
	if (Num == 0 && Line.IsEmpty())
	{
		Line = TEXT("No open games right now. The list looks again by itself; or press BACK and HOST one.");
	}
	else if (Games.Num() > MaxShown && Line.IsEmpty())
	{
		Line = FString::Printf(TEXT("and %d more"), Games.Num() - MaxShown);
	}
	Text(Line, FVector2D(W * 0.5f, Num == 0 ? H * 0.42f : H * 0.805f), 1.3f, bFailed ? FLinearColor(1.f, 0.4f, 0.3f, 1.f) : FLinearColor(0.5f, 1.f, 0.45f, 1.f));
	const FVector2D Button(560.f * S, 100.f * S);
	const float Y = H * 0.85f;
	AddButton(FBox2D(FVector2D(W * 0.5f - Button.X - 10.f * S, Y), FVector2D(W * 0.5f - 10.f * S, Y + Button.Y)), TEXT("TYPE A CODE"), EMenuButton::JoinByCode, 0, true);
	AddButton(FBox2D(FVector2D(W * 0.5f + 10.f * S, Y), FVector2D(W * 0.5f + Button.X + 10.f * S, Y + Button.Y)), bFailed ? TEXT("TRY AGAIN") : TEXT("BACK"), bFailed ? EMenuButton::MultiJoin : EMenuButton::Back, bHostInternet ? 1 : 0, false);
	if (bFailed)
	{
		const FVector2D P(W * 0.5f + Button.X + 30.f * S, Y);
		AddButton(FBox2D(P, P + FVector2D(260.f * S, Button.Y)), TEXT("BACK"), EMenuButton::Back);
	}
}

void AFPSHUD::DrawMultiScreen()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = UIScale;
	Text(TEXT("MULTIPLAYER"), FVector2D(W * 0.5f, H * 0.08f), 2.4f, FLinearColor(1.f, 0.85f, 0.35f));
	Text(TEXT("Two phones: one HOSTS, the other JOINS. Both need the same version of the game."), FVector2D(W * 0.5f, H * 0.16f), 1.f, White);
	Text(TEXT("The host chooses: CASTLE DEFENCE, a LABYRINTH, or one of the survival maps. Nobody can hurt the other."), FVector2D(W * 0.5f, H * 0.21f), 0.85f, White);
	Text(TEXT("No shop, no saves. A fallen player comes back after a while; when both are down, it is over."), FVector2D(W * 0.5f, H * 0.25f), 0.85f, White);
	const FInternetPlay& Internet = FInternetPlay::Get();
	const bool bInternet = FInternetPlay::IsAvailable();
	const FVector2D Size(620.f * S, 100.f * S);
	const float Gap = 14.f * S;
	const float Top = H * 0.42f;
	// Two columns: INTERNET (only in builds that have Epic's values) and SAME WI-FI.
	auto Column = [&](float X, const TCHAR* Name, const FString& Line, int32 Which, bool bPrimary)
	{
		OutlinedText(Name, FVector2D(X, H * 0.315f), 1.6f, FLinearColor(0.45f, 1.f, 0.35f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		Text(Line, FVector2D(X, H * 0.37f), 0.95f, White);
		const FBox2D Host(FVector2D(X - Size.X * 0.5f, Top), FVector2D(X + Size.X * 0.5f, Top + Size.Y));
		AddButton(Host, TEXT("HOST GAME"), EMenuButton::MultiMaps, Which, bPrimary);
		const float Y = Top + Size.Y + Gap;
		AddButton(FBox2D(FVector2D(X - Size.X * 0.5f, Y), FVector2D(X + Size.X * 0.5f, Y + Size.Y)), TEXT("JOIN GAME"), EMenuButton::MultiJoin, Which, false);
		if (bPrimary)
		{
			NewGameRect = Host;
		}
	};
	const float Off = bInternet ? 340.f * S : 0.f;
	if (bInternet)
	{
		Column(W * 0.5f - Off, TEXT("INTERNET"), TEXT("Play with anyone, or with a friend by code"), 1, true);
	}
	Column(W * 0.5f + Off, TEXT("SAME WI-FI"), TEXT("Both phones on one Wi-Fi, no internet needed"), 0, !bInternet);
	const float Y = Top + 2.f * (Size.Y + Gap) + Gap;
	if (bInternet)
	{
		const float LX = W * 0.5f - Off;
		const float RX = W * 0.5f + Off;
		AddButton(FBox2D(FVector2D(LX - Size.X * 0.5f, Y), FVector2D(LX + Size.X * 0.5f, Y + Size.Y)), TEXT("CHARACTER"), EMenuButton::MultiCharacter, 0, false);
		AddButton(FBox2D(FVector2D(RX - Size.X * 0.5f, Y), FVector2D(RX + Size.X * 0.5f, Y + Size.Y)), TEXT("BACK"), EMenuButton::Back, 0, false);
	}
	else
	{
		AddButton(FBox2D(FVector2D(W * 0.5f - Size.X * 0.5f, Y), FVector2D(W * 0.5f - Gap * 0.5f, Y + Size.Y)), TEXT("CHARACTER"), EMenuButton::MultiCharacter, 0, false);
		AddButton(FBox2D(FVector2D(W * 0.5f + Gap * 0.5f, Y), FVector2D(W * 0.5f + Size.X * 0.5f, Y + Size.Y)), TEXT("BACK"), EMenuButton::Back, 0, false);
	}
	if (const FString& Why = JoinError.IsEmpty() ? Internet.GetError() : JoinError; !Why.IsEmpty())
	{
		Text(Why, FVector2D(W * 0.5f, H * 0.84f), 1.2f, FLinearColor(1.f, 0.4f, 0.3f, 1.f));
	}
	DrawNotice(H * 0.9f);
}

void AFPSHUD::DrawMultiBoard(const ALakeGameState& GS)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const FMultiBoard& B = GS.Board;
	if (GS.bVictory || GS.bGameOver)
	{
		return; // (the end screen)
	}
	const ALakeWorld* Map = ALakeWorld::Find(GetWorld());
	const bool bMaze = Map && Map->IsLabyrinth();
	const FLinearColor Gold(1.f, 0.88f, 0.35f, 1.f), Dark(0.f, 0.f, 0.f, 0.88f), Good(0.45f, 1.f, 0.35f, 1.f), Bad(1.f, 0.25f, 0.15f, 1.f);
	OutlinedText(B.Title, FVector2D(W * 0.5f, 44.f * UIScale), 1.85f * FMath::Clamp(W / FMath::Max(1.f, H) / 2.15f, 0.6f, 1.f), Gold, Dark);
	OutlinedText(B.Line, FVector2D(W * 0.5f, 104.f * UIScale), 1.3f, FLinearColor::White, Dark);
	OutlinedText(B.Small, FVector2D(W * (bMaze ? 0.5f : 0.53f), 156.f * UIScale), 0.95f, FLinearColor(0.75f, 0.95f, 1.f, 1.f), Dark);
	if (bMaze)
	{
		DrawLabyrinthKeys(GS.Level, GS.LabyrinthKeys);
	}
	if (!B.News.IsEmpty())
	{
		OutlinedText(B.News, FVector2D(W * 0.5f, H * 0.3f), FMath::Min(2.4f, 2.4f * 40.f / FMath::Max(1, B.News.Len())), B.bNewsGood ? Good : Bad, Dark);
	}
	if (!B.Message.IsEmpty())
	{
		OutlinedText(B.Message, FVector2D(W * 0.5f, H * 0.42f), FMath::Min(1.9f, 1.9f * 44.f / FMath::Max(1, B.Message.Len())),
			B.MessageKey >= 0 ? FLinearColor::LerpUsingHSV(LabyrinthThemes::KeyColor(B.MessageKey), FLinearColor::White, 0.25f) : FLinearColor::White, Dark);
	}
	if (GS.Boss && !GS.Boss->IsDead())
	{
		DrawBossBar(*GS.Boss, TEXT("Red brute with the axe"), bMaze && LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(GS.Level)).Keys.Num() > 0 ? 306.f : 210.f);
	}
}

void AFPSHUD::DrawMultiInfo(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameState* GS = ALakeGameState::Get(GetWorld());
	const int32 Level = GM ? GM->GetDayClock().Day : (GS ? GS->Level : 1);
	const int32 Kills = GM ? GM->GetKills() : (GS ? GS->Kills : 0);
	const bool bWaiting = GM ? GM->IsWaitingForPlayer() : (GS && GS->bWaiting);
	const int32 Players = GM ? const_cast<ALakeGameMode*>(GM)->GetNumPlayers() : (GS ? GS->Players : 2);
	const ALakeWorld* Map = ALakeWorld::Find(GetWorld());
	const bool bOwnRules = Map && MultiRules::HasOwnRules(Map->GetMultiMap());
	if (bOwnRules && GS)
	{
		DrawMultiBoard(*GS);
	}
	else if (!GM && !C->IsDead())
	{
		// The host's HUD draws these in DrawDayInfo.
		OutlinedText(FString::Printf(TEXT("Wave %d"), Level), FVector2D(W * 0.5f, 50.f * UIScale), 2.4f, FLinearColor(0.f, 0.f, 0.f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.55f));
		OutlinedText(FString::Printf(TEXT("KILLS: %d"), Kills), FVector2D(W * 0.5f, 122.f * UIScale), 1.7f, FLinearColor(1.f, 0.85f, 0.15f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		if (GS && GS->bWaveCleared)
		{
			Text(FString::Printf(TEXT("WAVE %d CLEARED"), Level), FVector2D(W * 0.5f, H * 0.24f), 2.f, FLinearColor(0.45f, 1.f, 0.35f, 1.f));
		}
	}
	if (bWaiting)
	{
		if (Players < MultiRules::MaxPlayers)
		{
			const bool bInternet = GM && GM->IsInternetGame(), bPublic = GM && GM->IsPublicGame();
			const FInternetPlay& Internet = FInternetPlay::Get();
			const FWifiPlay& Wifi = FWifiPlay::Get();
			const bool bFailed = bInternet ? Internet.GetState() == FInternetPlay::EState::Failed : Wifi.GetState() == FWifiPlay::EState::Failed;
			const bool bOpen = bInternet ? Internet.GetState() == FInternetPlay::EState::Hosting : Wifi.GetState() == FWifiPlay::EState::Hosting;
			OutlinedText(TEXT("WAITING FOR PLAYER 2"), FVector2D(W * 0.5f, H * 0.4f), 2.f, FLinearColor(1.f, 0.85f, 0.2f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
			OutlinedText(FString::Printf(TEXT("%s on the other phone: MULTIPLAYER > %s > JOIN GAME, then %s"), bPublic ? TEXT("Open to anyone,") : TEXT("Private,"), bInternet ? TEXT("INTERNET") : TEXT("SAME WI-FI"),
				bPublic ? TEXT("tap this game") : TEXT("TYPE A CODE")), FVector2D(W * 0.5f, H * 0.47f), 1.1f, FLinearColor::White, FLinearColor(0.f, 0.f, 0.f, 0.9f));
			OutlinedText(bInternet ? Internet.GetStatus() : Wifi.GetStatus(), FVector2D(W * 0.5f, H * 0.56f), bOpen && !bPublic ? 3.f : 1.5f, bFailed ? FLinearColor(1.f, 0.4f, 0.3f, 1.f)
				: FLinearColor(0.45f, 1.f, 0.35f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		}
		else
		{
			OutlinedText(TEXT("GET READY!"), FVector2D(W * 0.5f, H * 0.4f), 2.f, FLinearColor(1.f, 0.85f, 0.2f, 1.f), FLinearColor(0.f, 0.f, 0.f, 0.9f));
		}
	}
	else if (Players < MultiRules::MaxPlayers && GM && !GM->HasTrailerPartner())
	{
		Text(TEXT("Player 2 left: you fight on alone") + (GM->IsPublicGame() ? FString(TEXT("   (somebody else can still join)")) : TEXT("   (to come back: code ") + InternetRules::Shown(GM->IsInternetGame() ? FInternetPlay::Get().GetCode() : FWifiPlay::Get().GetCode()) + TEXT(")")), FVector2D(W * 0.5f, H * 0.2f), 0.9f, FLinearColor(1.f, 0.6f, 0.3f, 1.f));
	}
	// The partner: a health bar over their head, and their state under the energy bar.
	for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
	{
		const AFPSCharacter* Other = *It;
		if (Other == C)
		{
			continue;
		}
		const FLinearColor Orange(1.f, 0.45f, 0.05f, 1.f);
		if (!Other->IsDead() && !C->IsScoped())
		{
			DrawAllyBar(Other->GetActorLocation() + FVector(0, 0, 115.f), Other->GetHealth(), Other->GetMaxHealth(), TEXT("PARTNER"), Orange);
		}
		Text(Other->IsDead() && bOwnRules && Map->IsLabyrinth() ? FString::Printf(TEXT("PARTNER DOWN: back in %d s"), GS ? GS->ReturnIn : 0)
			: Other->IsDead() ? FString(TEXT("PARTNER DOWN: back next wave")) : FString::Printf(TEXT("PARTNER %d"), FMath::CeilToInt(Other->GetHealth())),
			FVector2D(SafeLeft + 150.f * UIScale, 240.f * UIScale), 0.85f, Other->IsDead() ? FLinearColor(1.f, 0.3f, 0.2f, 1.f) : Orange, false);
	}
}
