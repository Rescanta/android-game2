// The tutorial on screen (rules and texts: Game/TutorialRules): what to do now, a ring round the button for it, its shop, its menus.
#include "UI/FPSHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Game/EnemyPointer.h"
#include "Game/GameSettings.h"
#include "Game/LakeGameMode.h"
#include "Game/Shop.h"
#include "Player/FPSCharacter.h"
#include "Player/FPSPlayerController.h"

namespace
{
	const FLinearColor TutorialGold(1.f, 0.88f, 0.35f, 1.f), TutorialDark(0.f, 0.f, 0.f, 0.88f), TutorialGreen(0.4f, 1.f, 0.4f, 1.f), TutorialYellow(1.f, 0.85f, 0.05f, 1.f);

	/** 0..1..0, a little faster than once a second (also while the world is paused). */
	float TutorialPulse()
	{
		return 0.5f + 0.5f * FMath::Sin(float(FMath::Fmod(FPlatformTime::Seconds(), 60.0 * UE_DOUBLE_PI)) * 7.f);
	}
}

EMenuButton AFPSHUD::TutorialShopButton(TutorialRules::EStep Step, EShopTab Tab, int32 Slot, const FArsenal& Arsenal, int32& OutIndex)
{
	using TutorialRules::EStep;
	auto Need = [&](EMenuButton Button, int32 Index) { OutIndex = Index; return Button; };
	OutIndex = 0;
	switch (Step)
	{
	case EStep::Sell:
		return Tab != EShopTab::Sell ? Need(EMenuButton::ShopTab, int32(EShopTab::Sell))
			: Arsenal.GetWeaponInSlot(Slot) != EWeapon::Shotgun ? Need(EMenuButton::ShopSlot, FMath::Max(0, Arsenal.FindSlot(EWeapon::Shotgun))) : Need(EMenuButton::ShopSell, Slot);
	case EStep::Buy:
		return Tab != EShopTab::Buy ? Need(EMenuButton::ShopTab, int32(EShopTab::Buy)) : Need(EMenuButton::ShopBuy, Shop::BuyList().Find(EWeapon::C4));
	case EStep::Upgrade:
		return Tab != EShopTab::Upgrade ? Need(EMenuButton::ShopTab, int32(EShopTab::Upgrade))
			: Arsenal.GetWeaponInSlot(Slot) == NoWeapon ? Need(EMenuButton::ShopSlot, FMath::Max(0, Arsenal.FindSlot(EWeapon::Sniper))) : Need(EMenuButton::ShopUpgrade, int32(EUpgrade::Damage));
	case EStep::LeaveShop:
		return Need(EMenuButton::Back, 0);
	default:
		return EMenuButton::None;
	}
}

bool AFPSHUD::TutorialAllows(EMenuButton Tapped, int32 Index, TutorialRules::EStep Step, EShopTab Tab, int32 Slot, const FArsenal& Arsenal)
{
	if (Tapped == EMenuButton::ShopTab || Tapped == EMenuButton::ShopSlot || Tapped == EMenuButton::TutorialPlay)
	{
		return true;
	}
	int32 Wanted = 0;
	const EMenuButton Button = TutorialShopButton(Step, Tab, Slot, Arsenal, Wanted);
	return Tapped == Button && (Index == Wanted || Button == EMenuButton::ShopUpgrade); // (any upgrade)
}

void AFPSHUD::TutorialButtons(float Top, std::initializer_list<TPair<EMenuButton, const TCHAR*>> Items)
{
	const FVector2D Size(760.f * UIScale, 110.f * UIScale);
	bool bFirst = true;
	float Y = Top;
	for (const TPair<EMenuButton, const TCHAR*>& It : Items)
	{
		const FVector2D P(Canvas->ClipX * 0.5f - Size.X * 0.5f, Y);
		const FBox2D R(P, P + Size);
		AddButton(R, It.Value, It.Key, 0, bFirst);
		if (bFirst)
		{
			NewGameRect = R;
		}
		bFirst = false;
		Y += Size.Y + 18.f * UIScale;
	}
}

void AFPSHUD::DrawTutorialAsk()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	Text(TEXT("TUTORIAL"), FVector2D(W * 0.5f, H * 0.14f), 3.f, TutorialGold);
	Text(TEXT("Your first game! Do you want to learn how to play?"), FVector2D(W * 0.5f, H * 0.27f), 1.5f, FLinearColor::White);
	Text(TEXT("Every button, the weapons and the shop, with wooden targets. About 3 minutes."), FVector2D(W * 0.5f, H * 0.34f), 1.1f, FLinearColor::White);
	TutorialButtons(H * 0.44f, { { EMenuButton::TutorialStart, TEXT("YES, SHOW ME") }, { EMenuButton::TutorialNo, TEXT("NO, START THE GAME") }, { EMenuButton::Back, TEXT("BACK") } });
	Text(TEXT("You can also start it later: INFO in the main menu"), FVector2D(W * 0.5f, H * 0.85f), 0.95f, FLinearColor(0.85f, 0.85f, 0.85f, 1.f));
}

void AFPSHUD::DrawTutorialPause()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	Text(TEXT("PAUSED"), FVector2D(W * 0.5f, H * 0.1f), 3.f, FLinearColor(0.95f, 0.92f, 0.8f));
	if (GM && GM->GetTutorial().Step == TutorialRules::EStep::Pause)
	{
		Text(TEXT("In a real game you can also save it here. Now tap CONTINUE"), FVector2D(W * 0.5f, H * 0.19f), 1.2f, TutorialGold);
	}
	TutorialButtons(H * 0.26f, { { EMenuButton::Continue, TEXT("CONTINUE") }, { EMenuButton::Settings, TEXT("SETTINGS") },
		{ EMenuButton::TutorialPlay, TEXT("SKIP TUTORIAL: START GAME") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
}

void AFPSHUD::DrawTutorialEnd()
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	Text(TEXT("WELL DONE!"), FVector2D(W * 0.5f, H * 0.12f), 3.4f, TutorialGreen);
	Text(TEXT("You know every button now."), FVector2D(W * 0.5f, H * 0.25f), 1.5f, FLinearColor::White);
	Text(TEXT("In the real game the enemies come for you: shoot them before they are close, and stay out of the lake!"), FVector2D(W * 0.5f, H * 0.32f), 1.1f, FLinearColor::White);
	TutorialButtons(H * 0.44f, { { EMenuButton::TutorialPlay, TEXT("START GAME") }, { EMenuButton::TutorialStart, TEXT("TUTORIAL AGAIN") }, { EMenuButton::Exit, TEXT("MAIN MENU") } });
}

void AFPSHUD::DrawTutorial(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	using namespace TutorialRules;
	const FRun& Run = GM->GetTutorial();
	AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
	if (Run.IsOver() || !PC)
	{
		return;
	}
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const bool bTouch = PC->UsesTouchUI();
	const FStep& Step = Get(Run.Step);
	const FArsenal& Arsenal = C->GetArsenal();
	const FWeaponSpec& Held = Arsenal.GetSpec();
	FHands Hands;
	Hands.bNearPickup = C->GetPickupInReach() != nullptr;
	Hands.bGun = Arsenal.GetCurrent() != NoWeapon && !Arsenal.State().IsMelee() && !Held.IsThrown();
	Hands.bScope = Held.bScope;
	Hands.bRunning = C->IsRunning();
	Hands.bC4 = Arsenal.GetCurrent() == EWeapon::C4;
	Hands.bAutoFire = FGameSettings::Get().bAutoFire;
	const FHint Now = Hint(Run.Step, Hands, bTouch);

	// What to do: top middle, on a dark plate.
	const float PlateW = FMath::Min(1000.f * UIScale, W - 2.f * 530.f * UIScale);
	FCanvasTileItem Plate(FVector2D(W * 0.5f - PlateW * 0.5f, 10.f * UIScale), FVector2D(PlateW, 232.f * UIScale), FLinearColor(0.f, 0.f, 0.f, 0.5f));
	Plate.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Plate);
	Text(FString::Printf(TEXT("TUTORIAL  %d / %d"), Run.Number(), NumSteps), FVector2D(W * 0.5f, 30.f * UIScale), 0.75f, FLinearColor(0.85f, 0.85f, 0.85f, 1.f));
	OutlinedText(Step.Title, FVector2D(W * 0.5f, 78.f * UIScale), 1.9f, TutorialGold, TutorialDark);
	if (Run.IsStepDone())
	{
		OutlinedText(TEXT("GOOD!"), FVector2D(W * 0.5f, 165.f * UIScale), 2.2f, TutorialGreen, TutorialDark);
		return;
	}
	WrappedText(Now.Text, FVector2D(W * 0.5f, 136.f * UIScale), 1.05f, FLinearColor::White, PlateW - 40.f * UIScale);
	if (Step.Amount > 1.f)
	{
		// How far it is done.
		const float BarW = PlateW * 0.6f, Share = FMath::Clamp(Run.Progress / Step.Amount, 0.f, 1.f);
		const FVector2D At(W * 0.5f - BarW * 0.5f, 224.f * UIScale);
		FCanvasTileItem Back(At, FVector2D(BarW, 10.f * UIScale), FLinearColor(1.f, 1.f, 1.f, 0.25f));
		Back.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Back);
		FCanvasTileItem Fill(At, FVector2D(BarW * Share, 10.f * UIScale), TutorialGreen);
		Canvas->DrawItem(Fill);
	}

	// Where to go / to shoot: an arrow while it isn't in front.
	const FVector Me = C->GetActorLocation();
	if (FVector Place; GM->GetTutorialPlace(Place) && !C->IsScoped() && !Hands.bNearPickup)
	{
		const FVector2D Dir = EnemyPointer::ScreenDirection(Me, Place, PC->GetControlRotation().Yaw);
		const bool bTake = Step.Goal == EAction::Took;
		if (bTake || -Dir.Y < 0.85f)
		{
			const FVector2D Mid(W * 0.5f, 340.f * UIScale);
			BigArrow(Mid, Dir, FLinearColor(1.f, 0.03f, 0.02f, 1.f));
			OutlinedText(FString::Printf(TEXT("%s: %d m"), bTake ? TEXT("weapon") : TEXT("target"), FMath::RoundToInt32(FVector::Dist(Me, Place) / 100.0)), Mid + FVector2D(0.f, 106.f * UIScale), 1.3f, FLinearColor::White, TutorialDark);
		}
	}

	// The button for it: a yellow ring that swells, or the thumb moving as it should.
	const float Pulse = TutorialPulse();
	auto RingRound = [&](const FVector2D& At, float Radius)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			Ring(At, Radius * (1.12f + 0.22f * Pulse) + i * 3.f * UIScale, TutorialYellow, 5.f * UIScale, 40);
		}
	};
	if (Now.Button == EButton::Pause && PauseRect.bIsValid)
	{
		RingRound(PauseRect.GetCenter(), PauseRect.GetSize().X * 0.66f);
	}
	if (!bTouch)
	{
		return;
	}
	const FTouchControls& T = PC->GetTouch();
	const float Small = T.SmallButtonRadius(), ThumbR = H * 0.045f;
	const float Swing = FMath::Sin(float(FMath::Fmod(FPlatformTime::Seconds(), 60.0 * UE_DOUBLE_PI)) * 2.5f);
	switch (Now.Button)
	{
	case EButton::Stick:
		RingRound(T.GetStickBase(), T.StickRadius() * 0.95f);
		if (!T.IsStickActive())
		{
			DrawThumb(T.StickRestCenter() - FVector2D(0.f, (0.5f + 0.5f * Swing) * T.StickRadius() * 0.7f), FVector2D(-0.75f, 1.f), ThumbR);
		}
		break;
	case EButton::Look:
	{
		const FVector2D At(W * 0.56f, H * 0.6f);
		DrawThumb(At + FVector2D(Swing * H * 0.11f, 0.f), FVector2D(0.75f, 1.f), ThumbR);
		BigArrow(At + FVector2D(H * 0.25f, 0.f), FVector2D(1.f, 0.f), TutorialYellow, 0.7f);
		BigArrow(At - FVector2D(H * 0.25f, 0.f), FVector2D(-1.f, 0.f), TutorialYellow, 0.7f);
		break;
	}
	case EButton::Take:
	{
		const FBox2D R = T.TakeRect().ExpandBy((10.f + 12.f * Pulse) * UIScale);
		FCanvasBoxItem Box(R.Min, R.GetSize());
		Box.SetColor(TutorialYellow);
		Box.LineThickness = 8.f * UIScale;
		Canvas->DrawItem(Box);
		break;
	}
	case EButton::Fire: RingRound(T.FireCenter(), T.FireRadius()); break;
	case EButton::Jump: RingRound(T.JumpCenter(), Small); break;
	case EButton::Run: RingRound(T.RunCenter(), Small); break;
	case EButton::Turn: RingRound(T.TurnCenter(), Small); break;
	case EButton::Reload: RingRound(T.ReloadCenter(), Small); break;
	case EButton::Aim: RingRound(T.AimCenter(), Small); break;
	case EButton::Swap: RingRound(T.SwitchCenter(), Small); break;
	case EButton::Dash: RingRound(T.DashCenter(), Small); break;
	case EButton::Detonate: RingRound(T.DetonateCenter(), Small); break;
	case EButton::Grenade: RingRound(T.GrenadeCenter(), Small); break;
	default: break;
	}
}

void AFPSHUD::DrawTutorialShop(const ALakeGameMode* GM, const AFPSCharacter* C)
{
	using namespace TutorialRules;
	const FRun& Run = GM->GetTutorial();
	if (Run.IsOver() || !IsInShop(Run.Step) || !GM->IsInStartShop())
	{
		return;
	}
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = UIScale;
	const AFPSPlayerController* PC = Cast<AFPSPlayerController>(PlayerOwner);
	if (ShopTab == EShopTab::Buy)
	{
		// The bright shelf is right behind the text there.
		FCanvasTileItem Dark(FVector2D(W * 0.5f - 400.f * S, 124.f * S), FVector2D(800.f, 40.f) * S, FLinearColor(0.f, 0.f, 0.f, 0.8f));
		Dark.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Dark);
	}
	OutlinedText(FString::Printf(TEXT("TUTORIAL %d / %d:  %s"), Run.Number(), NumSteps, *Hint(Run.Step, FHands(), PC && PC->UsesTouchUI()).Text),
		FVector2D(W * 0.5f, (ShopTab == EShopTab::Buy ? 144.f : 190.f) * S), ShopTab == EShopTab::Buy ? 0.95f : 1.15f, TutorialGold, TutorialDark);
	int32 Index = 0;
	const EMenuButton Wanted = TutorialShopButton(Run.Step, ShopTab, ShopSlot, C->GetArsenal(), Index);
	for (const FMenuHit& Hit : MenuButtons)
	{
		if (Hit.Button == Wanted && Hit.Index == Index)
		{
			const FBox2D R = Hit.Rect.ExpandBy((4.f + 8.f * TutorialPulse()) * S);
			FCanvasBoxItem Box(R.Min, R.GetSize());
			Box.SetColor(TutorialYellow);
			Box.LineThickness = 8.f * S;
			Canvas->DrawItem(Box);
			break;
		}
	}
	const FVector2D P(W * 0.5f - 840.f * S, H * 0.87f);
	AddButton(FBox2D(P, P + FVector2D(400.f, 96.f) * S), TEXT("SKIP TUTORIAL"), EMenuButton::TutorialPlay, 0, false, true, 1.2f);
}
