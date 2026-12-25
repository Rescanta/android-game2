#include "Player/TouchControls.h"

FTouchControls::ERole FTouchControls::GroupButtonAt(const FVector2D& Pos) const
{
	ERole Best = ERole::None;
	double BestDistance = SmallButtonRadius() * 1.3f;
	auto Try = [&](ERole Role, const FVector2D& Center)
	{
		const double Distance = FVector2D::Distance(Pos, Center);
		if (Distance < BestDistance)
		{
			Best = Role;
			BestDistance = Distance;
		}
	};
	Try(ERole::Switch, SwitchCenter());
	Try(ERole::Aim, AimCenter());
	Try(ERole::Reload, ReloadCenter());
	Try(ERole::Run, RunCenter());
	if (bDashAvailable)
	{
		Try(ERole::Dash, DashCenter());
	}
	return Best;
}

void FTouchControls::TouchBegin(int32 Id, const FVector2D& Pos)
{
	FTouch T;
	T.Start = Pos;
	T.Last = Pos;
	// Buttons first (generous hit areas: 1.25x the drawn radius), then the stick zone, then look.
	if (bDetonateAvailable && FVector2D::Distance(Pos, DetonateCenter()) <= SmallButtonRadius() * 1.15f)
	{
		T.Role = ERole::Detonate;
		bDetonatePending = true;
	}
	else if (bGrenadeAvailable && FVector2D::Distance(Pos, GrenadeCenter()) <= SmallButtonRadius() * 1.3f)
	{
		T.Role = ERole::Grenade;
		bGrenadePending = true;
	}
	else if (bTakeAvailable && TakeRect().ExpandBy(Viewport.Y * 0.02f).IsInsideOrOn(Pos))
	{
		T.Role = ERole::Take;
		bTakePending = true;
	}
	// (JUMP before FIRE, whose generous edge would otherwise take the top of it; never inside FIRE's drawn circle.)
	else if (FVector2D::Distance(Pos, JumpCenter()) < SmallButtonRadius() * 1.5f)
	{
		T.Role = ERole::Jump;
		bJumpPending = true;
	}
	else if (FVector2D::Distance(Pos, FireCenter()) < FireRadius() * 1.25f)
	{
		T.Role = ERole::Fire;
	}
	else if (const ERole Group = GroupButtonAt(Pos); Group != ERole::None)
	{
		T.Role = Group;
		bSwitchPending |= Group == ERole::Switch;
		bAimPending |= Group == ERole::Aim;
		bReloadPending |= Group == ERole::Reload;
		bRunPending |= Group == ERole::Run;
		bDashPending |= Group == ERole::Dash;
	}
	else if (FVector2D::Distance(Pos, TurnCenter()) < SmallButtonRadius() * 1.15f)
	{
		T.Role = ERole::Turn;
		bTurnPending = true;
	}
	else if (Pos.X < StickZoneMaxX() && !IsStickActive())
	{
		T.Role = ERole::Stick;
	}
	else
	{
		T.Role = ERole::Look;
	}
	Touches.Add(Id, T);
}

void FTouchControls::TouchMove(int32 Id, const FVector2D& Pos)
{
	FTouch* T = Touches.Find(Id);
	if (!T)
	{
		return;
	}
	const FVector2D Delta = Pos - T->Last;
	if ((T->Role == ERole::Look || T->Role == ERole::Fire) && Delta.Size() <= MaxLookStep())
	{
		// (A longer step in one frame is a glitch - e.g. a finger slot taken over by another finger -
		// not a real drag: skip it rather than whip the camera round.)
		const float Scale = LookSensitivity * 1080.f / FMath::Max(Viewport.Y, 1.f);
		PendingLook += FVector2D(Delta.X * Scale, -Delta.Y * Scale);
	}
	T->Last = Pos;
}

void FTouchControls::TouchEnd(int32 Id)
{
	Touches.Remove(Id);
}

void FTouchControls::ReleaseAll()
{
	Touches.Reset();
	bJumpPending = false;
	PendingLook = FVector2D::ZeroVector;
}

bool FTouchControls::IsStickActive() const
{
	for (const TPair<int32, FTouch>& Pair : Touches)
	{
		if (Pair.Value.Role == ERole::Stick)
		{
			return true;
		}
	}
	return false;
}

FVector2D FTouchControls::GetStickBase() const
{
	for (const TPair<int32, FTouch>& Pair : Touches)
	{
		if (Pair.Value.Role == ERole::Stick)
		{
			return Pair.Value.Start;
		}
	}
	return StickRestCenter();
}

FVector2D FTouchControls::GetStickThumb() const
{
	for (const TPair<int32, FTouch>& Pair : Touches)
	{
		if (Pair.Value.Role == ERole::Stick)
		{
			const FVector2D Off = Pair.Value.Last - Pair.Value.Start;
			return Pair.Value.Start + Off.GetClampedToMaxSize(StickRadius());
		}
	}
	return StickRestCenter();
}

FVector2D FTouchControls::GetMove() const
{
	for (const TPair<int32, FTouch>& Pair : Touches)
	{
		if (Pair.Value.Role == ERole::Stick)
		{
			const FVector2D Off = (Pair.Value.Last - Pair.Value.Start) / StickRadius();
			FVector2D Move(Off.X, -Off.Y); // screen up = forward
			const float Len = Move.Size();
			if (Len < 0.12f)
			{
				return FVector2D::ZeroVector; // dead zone
			}
			return Move.GetClampedToMaxSize(1.f);
		}
	}
	return FVector2D::ZeroVector;
}

FVector2D FTouchControls::ConsumeLook()
{
	const FVector2D Out = PendingLook;
	PendingLook = FVector2D::ZeroVector;
	return Out;
}

bool FTouchControls::HasRole(ERole Role) const
{
	for (const TPair<int32, FTouch>& Pair : Touches)
	{
		if (Pair.Value.Role == Role)
		{
			return true;
		}
	}
	return false;
}

bool FTouchControls::ConsumeJump()
{
	const bool b = bJumpPending;
	bJumpPending = false;
	return b;
}

bool FTouchControls::ConsumeReload()
{
	const bool b = bReloadPending;
	bReloadPending = false;
	return b;
}

bool FTouchControls::ConsumeSwitch()
{
	const bool b = bSwitchPending;
	bSwitchPending = false;
	return b;
}

bool FTouchControls::ConsumeAim()
{
	const bool b = bAimPending;
	bAimPending = false;
	return b;
}

bool FTouchControls::ConsumeRun()
{
	const bool b = bRunPending;
	bRunPending = false;
	return b;
}

bool FTouchControls::ConsumeTake()
{
	const bool b = bTakePending;
	bTakePending = false;
	return b;
}

bool FTouchControls::ConsumeDetonate()
{
	const bool b = bDetonatePending;
	bDetonatePending = false;
	return b;
}

bool FTouchControls::ConsumeGrenade()
{
	const bool b = bGrenadePending;
	bGrenadePending = false;
	return b;
}

bool FTouchControls::ConsumeDash()
{
	const bool b = bDashPending;
	bDashPending = false;
	return b;
}

bool FTouchControls::ConsumeTurn()
{
	const bool b = bTurnPending;
	bTurnPending = false;
	return b;
}
