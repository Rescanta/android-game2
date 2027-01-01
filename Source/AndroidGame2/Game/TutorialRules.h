#pragma once

#include "CoreMinimal.h"

/**
 * TUTORIAL (offered by NEW GAME while there is no saved game and no record): one thing after the other, each explained and then done by the
 * player: every button on the screen, taking a weapon, shooting at wooden targets, selling, buying and upgrading in the shop. Plain C++,
 * unit tested (Tests/TutorialTests.cpp); Game/LakeGameModeTutorial.cpp puts it into the plain square, UI/FPSHUDTutorial.cpp shows it.
 */
namespace TutorialRules
{
	/** What the player does: each step waits for one of these. */
	enum class EAction : uint8 { Looked, Walked, Ran, Jumped, Turned, Took, HitTarget, Reloaded, Aimed, Swapped, Resumed, Sold, Bought, Upgraded, LeftShop, ThrewC4, Detonated, Dashed, ThrewGrenade };

	enum class EStep : uint8 { Look, Walk, Run, Jump, Turn, TakeShotgun, Fire, Reload, TakeSniper, Aim, FarTarget, Swap, Moving, Pause, Sell, Buy, Upgrade, LeaveShop, ThrowC4, Detonate, Dash, Grenade, Count };

	/** The button to press now (a ring pulses round it). Menu = one in the shop. */
	enum class EButton : uint8 { None, Stick, Look, Turn, Run, Jump, Take, Fire, Reload, Aim, Swap, Pause, Detonate, Dash, Grenade };

	struct FStep
	{
		EStep Step;
		const TCHAR* Title;
		EAction Goal;
		float Amount;          // how much of it: degrees, metres, times
		EButton Button;
		const TCHAR* Touch;    // what to do, on a touch screen ...
		const TCHAR* Keys;     // ... and with keyboard and mouse
		float DoneSeconds = 1.1f; // how long GOOD! stands there
	};
	constexpr int32 NumSteps = int32(EStep::Count);
	ANDROIDGAME2_API const FStep& Get(EStep Step);
	/** The steps with the shop open (the world stands still there: the next one comes at once). */
	constexpr bool IsInShop(EStep Step) { return Step >= EStep::Sell && Step <= EStep::LeaveShop; }
	/** AUTO FIRE waits until FIRE has been tried, and leaves the targets for the C4 and the grenades alone. */
	constexpr bool AllowsAutoFire(EStep Step) { return Step >= EStep::Moving && Step != EStep::ThrowC4 && Step != EStep::Detonate && Step != EStep::Grenade; }
	/** Money for the shop: enough for everything asked for there. */
	constexpr int32 ShopEuros = 20000;

	/** What the player has in hand and in reach. */
	struct FHands
	{
		bool bNearPickup = false;
		bool bGun = false;     // something with a magazine in hand
		bool bScope = false;   // the sniper rifle in hand
		bool bRunning = false;
		bool bC4 = false;
		bool bAutoFire = false; // the setting
	};
	struct FHint
	{
		FString Text;
		EButton Button = EButton::None;
	};
	/** What to tell the player now: the step's own text, or first to take the right weapon in hand. */
	ANDROIDGAME2_API FHint Hint(EStep Step, const FHands& Hands, bool bTouch);

	/** The tutorial being played. */
	struct ANDROIDGAME2_API FRun
	{
		EStep Step = EStep::Look;
		float Progress = 0.f;
		/** >= 0: the step is done, the next one comes in so many seconds. */
		float DoneLeft = -1.f;

		bool IsOver() const { return Step == EStep::Count; }
		bool IsStepDone() const { return DoneLeft >= 0.f; }
		int32 Number() const { return FMath::Min(int32(Step) + 1, NumSteps); }
		/** The player did something; true = that was it, the step is done. Anything the step didn't ask for counts for nothing. */
		bool Do(EAction Action, float Amount = 1.f);
		/** True when a new step begins (or the tutorial is over). */
		bool Tick(float DeltaSeconds);
	};
}
