#pragma once

#include "CoreMinimal.h"

/**
 * Touch-screen FPS controls as plain C++ (no engine objects, so it is unit tested):
 *  - left part of the screen: a floating move stick that appears where the thumb lands,
 *  - anywhere else: drag to look,
 *  - FIRE button (bottom right; dragging on it also aims), JUMP button, RELOAD button.
 * Positions are in viewport pixels, origin top-left.
 */
class ANDROIDGAME2_API FTouchControls
{
public:
	enum class ERole : uint8 { None, Stick, Look, Fire, Jump, Reload };

	void SetViewport(const FVector2D& InSize) { Viewport = InSize; }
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

	// Layout (pixels), also used by the HUD to draw the controls.
	float StickRadius() const { return Viewport.Y * 0.13f; }
	float StickZoneMaxX() const { return Viewport.X * 0.42f; }
	FVector2D FireCenter() const { return FVector2D(Viewport.X - Viewport.Y * 0.2f, Viewport.Y * 0.68f); }
	float FireRadius() const { return Viewport.Y * 0.115f; }
	FVector2D JumpCenter() const { return FVector2D(Viewport.X - Viewport.Y * 0.12f, Viewport.Y * 0.9f); }
	FVector2D ReloadCenter() const { return FVector2D(Viewport.X - Viewport.Y * 0.42f, Viewport.Y * 0.88f); }
	float SmallButtonRadius() const { return Viewport.Y * 0.075f; }
	/** Where the stick base is drawn when the left thumb is not down. */
	FVector2D StickRestCenter() const { return FVector2D(Viewport.Y * 0.26f, Viewport.Y * 0.72f); }

	bool IsStickActive() const;
	FVector2D GetStickBase() const;
	FVector2D GetStickThumb() const;

	/** Degrees of rotation per pixel of drag at 1080 px screen height. */
	float LookSensitivity = 0.16f;

private:
	struct FTouch
	{
		ERole Role = ERole::None;
		FVector2D Start = FVector2D::ZeroVector;
		FVector2D Last = FVector2D::ZeroVector;
	};
	TMap<int32, FTouch> Touches;
	FVector2D Viewport = FVector2D(1920.f, 1080.f);
	FVector2D PendingLook = FVector2D::ZeroVector;
	bool bJumpPending = false;
	bool bReloadPending = false;
};
