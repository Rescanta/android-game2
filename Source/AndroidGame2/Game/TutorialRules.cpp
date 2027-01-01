#include "Game/TutorialRules.h"

namespace TutorialRules
{
	const FStep& Get(EStep Step)
	{
		static const FStep Steps[NumSteps] = {
			{ EStep::Look, TEXT("LOOK AROUND"), EAction::Looked, 150.f, EButton::Look,
				TEXT("Drag your right thumb over the screen"), TEXT("Move the mouse") },
			{ EStep::Walk, TEXT("WALK"), EAction::Walked, 8.f, EButton::Stick,
				TEXT("Drag the stick with your left thumb"), TEXT("W, A, S, D") },
			{ EStep::Run, TEXT("RUN"), EAction::Ran, 15.f, EButton::Run,
				TEXT("Tap RUN, then walk: twice as fast, as long as the blue ENERGY lasts"), TEXT("Press Shift, then walk: twice as fast, as long as the blue ENERGY lasts") },
			{ EStep::Jump, TEXT("JUMP"), EAction::Jumped, 2.f, EButton::Jump,
				TEXT("Tap JUMP two times. Jumping takes ENERGY too"), TEXT("Press Space two times. Jumping takes ENERGY too") },
			{ EStep::Turn, TEXT("TURN ROUND"), EAction::Turned, 1.f, EButton::Turn,
				TEXT("Tap 180\u00B0: quick, when an enemy is behind you"), TEXT("Press T: quick, when an enemy is behind you") },
			{ EStep::TakeShotgun, TEXT("TAKE A WEAPON"), EAction::Took, 1.f, EButton::Stick,
				TEXT("Walk to the shotgun in the light, then tap TAKE"), TEXT("Walk to the shotgun in the light, then press E") },
			{ EStep::Fire, TEXT("SHOOT"), EAction::HitTarget, 3.f, EButton::Fire,
				TEXT("Put the white cross on a wooden enemy and hold FIRE. Hit all 3"), TEXT("Put the white cross on a wooden enemy and click. Hit all 3") },
			{ EStep::Reload, TEXT("RELOAD"), EAction::Reloaded, 1.f, EButton::Reload,
				TEXT("Tap R: a full magazine before the next fight"), TEXT("Press R: a full magazine before the next fight"), 1.8f },
			{ EStep::TakeSniper, TEXT("TAKE THE SNIPER RIFLE"), EAction::Took, 1.f, EButton::Stick,
				TEXT("Walk to the next light, then tap TAKE"), TEXT("Walk to the next light, then press E") },
			{ EStep::Aim, TEXT("AIM"), EAction::Aimed, 1.f, EButton::Aim,
				TEXT("Tap AIM to look through the scope. Tap it again to stop"), TEXT("Right mouse button: look through the scope. Again to stop") },
			{ EStep::FarTarget, TEXT("HIT THE FAR ONE"), EAction::HitTarget, 1.f, EButton::Fire,
				TEXT("AIM at the wooden enemy far away, then FIRE. In the head hurts much more"), TEXT("Aim at the wooden enemy far away, then click. In the head hurts much more") },
			{ EStep::Swap, TEXT("CHANGE WEAPONS"), EAction::Swapped, 1.f, EButton::Swap,
				TEXT("Tap SWAP: the next of your weapons. You can carry 4"), TEXT("Press Q or 1 - 4. You can carry 4 weapons") },
			{ EStep::Moving, TEXT("MOVING ENEMIES"), EAction::HitTarget, 3.f, EButton::Fire,
				TEXT("Hit all 3 while they move"), TEXT("Hit all 3 while they move") },
			{ EStep::Pause, TEXT("PAUSE"), EAction::Resumed, 1.f, EButton::Pause,
				TEXT("Tap || in the corner: the game stops. Then tap CONTINUE"), TEXT("Press P: the game stops. Then CONTINUE"), 0.6f },
			{ EStep::Sell, TEXT("SHOP: SELL"), EAction::Sold, 1.f, EButton::None,
				TEXT("Open SELL, choose the shotgun and sell it"), TEXT("Open SELL, choose the shotgun and sell it") },
			{ EStep::Buy, TEXT("SHOP: BUY"), EAction::Bought, 1.f, EButton::None,
				TEXT("Open BUY and buy the C4: tap its price"), TEXT("Open BUY and buy the C4: click its price") },
			{ EStep::Upgrade, TEXT("SHOP: UPGRADE"), EAction::Upgraded, 1.f, EButton::None,
				TEXT("Open UPGRADE, choose a weapon and make it better"), TEXT("Open UPGRADE, choose a weapon and make it better") },
			{ EStep::LeaveShop, TEXT("SHOP: DONE"), EAction::LeftShop, 1.f, EButton::None,
				TEXT("Kills earn money for the shop. Now tap START"), TEXT("Kills earn money for the shop. Now click START") },
			{ EStep::ThrowC4, TEXT("THROW C4"), EAction::ThrewC4, 1.f, EButton::Fire,
				TEXT("FIRE throws it. It sticks where it lands, also on enemies"), TEXT("Click to throw it. It sticks where it lands, also on enemies") },
			{ EStep::Detonate, TEXT("BLOW IT UP"), EAction::Detonated, 1.f, EButton::Detonate,
				TEXT("Tap DETONATE. In a real game keep away from it"), TEXT("Press F. In a real game keep away from it"), 2.2f },
			{ EStep::Dash, TEXT("DASH"), EAction::Dashed, 1.f, EButton::Dash,
				TEXT("Tap DASH: a fast jump ahead. Only with the special item DASH"), TEXT("Press C: a fast jump ahead. Only with the special item DASH"), 1.4f },
			{ EStep::Grenade, TEXT("GRENADE"), EAction::ThrewGrenade, 1.f, EButton::Grenade,
				TEXT("Look at the targets and tap GRENADE. Some EXTRAS have this button"), TEXT("Look at the targets and press G. Some EXTRAS have grenades"), 4.f },
		};
		const FStep& S = Steps[FMath::Clamp(int32(Step), 0, NumSteps - 1)];
		checkSlow(Step == EStep::Count || S.Step == Step);
		return S;
	}

	FHint Hint(EStep Step, const FHands& Hands, bool bTouch)
	{
		const FStep& S = Get(Step);
		FHint H{ bTouch ? S.Touch : S.Keys, S.Button };
		auto SwapTo = [&](const TCHAR* What)
		{
			H.Text = FString(bTouch ? TEXT("First tap SWAP until you hold ") : TEXT("First press Q until you hold ")) + What;
			H.Button = EButton::Swap;
		};
		switch (Step)
		{
		case EStep::TakeShotgun:
		case EStep::TakeSniper:
			H.Button = Hands.bNearPickup ? EButton::Take : EButton::Stick;
			break;
		case EStep::Run:
			if (Hands.bRunning)
			{
				H.Button = EButton::Stick;
			}
			break;
		case EStep::Fire:
		case EStep::Reload:
			if (!Hands.bGun)
			{
				SwapTo(TEXT("the gun"));
			}
			break;
		case EStep::Moving:
			if (!Hands.bGun)
			{
				SwapTo(TEXT("a gun"));
			}
			else if (Hands.bAutoFire)
			{
				H.Text += TEXT(". AUTO FIRE is on: aim well and the gun shoots by itself");
			}
			break;
		case EStep::Aim:
		case EStep::FarTarget:
			if (!Hands.bScope)
			{
				SwapTo(TEXT("the sniper rifle"));
			}
			break;
		case EStep::ThrowC4:
			if (!Hands.bC4)
			{
				SwapTo(TEXT("the C4"));
			}
			break;
		default:
			break;
		}
		return H;
	}

	bool FRun::Do(EAction Action, float Amount)
	{
		if (IsOver() || IsStepDone() || Get(Step).Goal != Action)
		{
			return false;
		}
		Progress += Amount;
		if (Progress < Get(Step).Amount - 1e-3f)
		{
			return false;
		}
		Progress = Get(Step).Amount;
		if (IsInShop(Step) && Step != EStep::LeaveShop)
		{
			Step = EStep(uint8(Step) + 1); // (no time passes in the shop)
			Progress = 0.f;
			return true;
		}
		DoneLeft = Step == EStep::LeaveShop ? 0.f : Get(Step).DoneSeconds;
		return true;
	}

	bool FRun::Tick(float DeltaSeconds)
	{
		if (IsOver() || !IsStepDone())
		{
			return false;
		}
		DoneLeft -= DeltaSeconds;
		if (DoneLeft > 0.f)
		{
			return false;
		}
		DoneLeft = -1.f;
		Progress = 0.f;
		Step = EStep(uint8(Step) + 1);
		return true;
	}
}
