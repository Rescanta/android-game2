#pragma once

#include "CoreMinimal.h"

/**
 * Touch-screen FPS controls as plain C++ (no engine objects, so it is unit tested):
 *  - left part of the screen: a floating move stick that appears where the thumb lands,
 *  - anywhere else: drag to look,
 *  - FIRE button (bottom right; dragging on it also aims), JUMP button below it; above FIRE a close group of buttons:
 *    RUN | R (reload), and under them (DASH |) AIM | SWAP (weapon), AIM exactly over the middle of FIRE; 180 (turn round) above the move stick, and a big TAKE
 *    button (only while a weapon on the ground is in reach).
 * Positions are in viewport pixels, origin top-left.
 */
class ANDROIDGAME2_API FTouchControls
{
public:
	enum class ERole : uint8 { None, Stick, Look, Fire, Jump, Reload, Switch, Aim, Take, Run, Detonate, Turn, Dash, Grenade };

	/** SafeLeft / SafeRight = pixels a camera cutout covers at that edge: the buttons there move inwards by as much. */
	void SetViewport(const FVector2D& InSize, float InSafeLeft = 0.f, float InSafeRight = 0.f)
	{
		Viewport = InSize;
		SafeLeft = InSafeLeft;
		SafeRight = InSafeRight;
	}
	const FVector2D& GetViewport() const { return Viewport; }

	void TouchBegin(int32 Id, const FVector2D& Pos);
	void TouchMove(int32 Id, const FVector2D& Pos);
	void TouchEnd(int32 Id);
	void ReleaseAll();

	/** Move input: X = right, Y = forward, length <= 1. */
	FVector2D GetMove() const;
	/** Look delta in degrees since the last call (X = yaw right, Y = pitch up). */
	FVector2D ConsumeLook();
	bool IsFireHeld() const { return HasRole(ERole::Fire); }
	bool IsJumpHeld() const { return HasRole(ERole::Jump); }
	bool HasRole(ERole Role) const;
	/** True once per jump press. */
	bool ConsumeJump();
	bool ConsumeReload();
	/** True once per SWAP press. */
	bool ConsumeSwitch();
	/** True once per AIM press (it toggles aiming). */
	bool ConsumeAim();
	/** True once per RUN press (it toggles running). */
	bool ConsumeRun();
	/** True once per TAKE press. */
	bool ConsumeTake();
	/** The TAKE button only exists while a pick-up is in reach (set every frame by the controller). */
	void SetTakeAvailable(bool bAvailable) { bTakeAvailable = bAvailable; }
	bool IsTakeAvailable() const { return bTakeAvailable; }
	/** DETONATE only exists while C4 charges are lying around. */
	void SetDetonateAvailable(bool bAvailable) { bDetonateAvailable = bAvailable; }
	bool IsDetonateAvailable() const { return bDetonateAvailable; }
	/** True once per DETONATE press. */
	bool ConsumeDetonate();
	/** GRENADE only exists in multiplayer, while there are any left. */
	void SetGrenadeAvailable(bool bAvailable) { bGrenadeAvailable = bAvailable; }
	/** True once per GRENADE press. */
	bool ConsumeGrenade();
	/** True once per 180 press (turn round). */
	bool ConsumeTurn();
	/** DASH only exists while the player has that special item. */
	void SetDashAvailable(bool bAvailable) { bDashAvailable = bAvailable; }
	bool IsDashAvailable() const { return bDashAvailable; }
	/** True once per DASH press. */
	bool ConsumeDash();

	// Layout (pixels), also used by the HUD to draw the controls.
	float StickRadius() const { return Viewport.Y * 0.13f; }
	float StickZoneMaxX() const { return Viewport.X * 0.42f; }
	FVector2D FireCenter() const { return FVector2D(Viewport.X - SafeRight - Viewport.Y * 0.25f, Viewport.Y * 0.71f); }
	float FireRadius() const { return Viewport.Y * 0.115f; }
	FVector2D JumpCenter() const { return FVector2D(Viewport.X - SafeRight - Viewport.Y * 0.12f, Viewport.Y * 0.9f); }
	/** The group above FIRE is built round AIM: its buttons nearly touch, this far apart centre to centre. */
	float GroupStep() const { return Viewport.Y * 0.16f; }
	/** Exactly over the middle of FIRE (user's wish). */
	FVector2D AimCenter() const { return FVector2D(FireCenter().X, Viewport.Y * 0.467f); }
	/** Right of AIM. */
	FVector2D SwitchCenter() const { return AimCenter() + FVector2D(GroupStep(), 0.f); }
	/** Right above SWAP. */
	FVector2D ReloadCenter() const { return SwitchCenter() - FVector2D(0.f, GroupStep()); }
	/** Right above AIM. */
	FVector2D RunCenter() const { return AimCenter() - FVector2D(0.f, GroupStep()); }
	/** Left of AIM (there is no room right of SWAP). */
	FVector2D DashCenter() const { return AimCenter() - FVector2D(GroupStep(), 0.f); }
	/** Bottom, left of JUMP and FIRE. */
	FVector2D DetonateCenter() const { return FVector2D(Viewport.X - SafeRight - Viewport.Y * 0.425f, Viewport.Y * 0.88f); }
	/** The same place: multiplayer has no C4. */
	FVector2D GrenadeCenter() const { return DetonateCenter(); }
	/** 180 (turn round): above and left of where the move stick rests. */
	FVector2D TurnCenter() const { return FVector2D(SafeLeft + Viewport.Y * 0.11f, Viewport.Y * 0.52f); }
	/** Big TAKE button in the lower middle of the screen. */
	FBox2D TakeRect() const
	{
		const FVector2D C(Viewport.X * 0.5f, Viewport.Y * 0.66f), Half(Viewport.Y * 0.26f, Viewport.Y * 0.1f);
		return FBox2D(C - Half, C + Half);
	}
	float SmallButtonRadius() const { return Viewport.Y * 0.075f; }
	/** Where the stick base is drawn when the left thumb is not down. */
	FVector2D StickRestCenter() const { return FVector2D(SafeLeft + Viewport.Y * 0.26f, Viewport.Y * 0.72f); }

	bool IsStickActive() const;
	FVector2D GetStickBase() const;
	FVector2D GetStickThumb() const;

	/** A look drag step longer than this (px, one frame) is treated as a glitch and ignored. */
	float MaxLookStep() const { return Viewport.Y * 0.35f; }

	/** Degrees of rotation per pixel of drag at 1080 px screen height. */
	float LookSensitivity = 0.16f;

private:
	/** The button of the group above FIRE nearest to Pos (they are close together, so their generous edges overlap), or None. */
	ERole GroupButtonAt(const FVector2D& Pos) const;

	struct FTouch
	{
		ERole Role = ERole::None;
		FVector2D Start = FVector2D::ZeroVector;
		FVector2D Last = FVector2D::ZeroVector;
	};
	TMap<int32, FTouch> Touches;
	FVector2D Viewport = FVector2D(1920.f, 1080.f);
	float SafeLeft = 0.f, SafeRight = 0.f;
	FVector2D PendingLook = FVector2D::ZeroVector;
	bool bJumpPending = false;
	bool bReloadPending = false;
	bool bSwitchPending = false;
	bool bAimPending = false;
	bool bTakePending = false;
	bool bRunPending = false;
	bool bTakeAvailable = false;
	bool bDetonatePending = false;
	bool bDetonateAvailable = false;
	bool bGrenadePending = false;
	bool bGrenadeAvailable = false;
	bool bTurnPending = false;
	bool bDashPending = false;
	bool bDashAvailable = false;
};
