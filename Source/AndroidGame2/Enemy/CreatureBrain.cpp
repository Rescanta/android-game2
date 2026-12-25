#include "Enemy/CreatureBrain.h"

FCreatureBrain::FOutput FCreatureBrain::Update(float DeltaSeconds, const FInput& In)
{
	FOutput Out;
	if (!In.bPlayerAlive)
	{
		State = EState::Idle;
	}
	else if (State == EState::Idle)
	{
		// A living target again (multiplayer: the other player, once the one it was after fell).
		State = bHasThrowSpear ? EState::Approach : EState::Chase;
	}
	Timer -= DeltaSeconds;
	bAlerted |= In.bPlayerAlive && In.bLineOfSight && In.DistanceToPlayer <= AlertSightRange;
	// Moves in every active state: it attacks on the run.
	Out.bMove = State != EState::Idle;

	switch (State)
	{
	case EState::Idle:
		break;

	case EState::Approach:
		if (!bHasThrowSpear)
		{
			State = EState::Chase;
		}
		else if (In.bLineOfSight && In.DistanceToPlayer <= ThrowMaxRange && In.DistanceToPlayer >= ThrowMinRange)
		{
			State = EState::ThrowWindup;
			Timer = ThrowWindup;
		}
		else if (In.DistanceToPlayer < ThrowMinRange)
		{
			// Too close to throw: keep the spear for stabbing and draw nothing.
			bHasThrowSpear = false;
			State = EState::Chase;
		}
		break;

	case EState::ThrowWindup:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			Out.bReleaseThrow = true;
			bHasThrowSpear = false;
			State = EState::Drawing;
			Timer = DrawTime;
		}
		break;

	case EState::Drawing:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Chase;
		}
		break;

	case EState::Chase:
		if (In.DistanceToPlayer < StabRange)
		{
			State = EState::StabWindup;
			Timer = StabWindup;
		}
		break;

	case EState::StabWindup:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Stab;
			Timer = StabTime;
			Out.bStabHit = In.DistanceToPlayer < StabRange * 1.3f;
		}
		break;

	case EState::Stab:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Recover;
			Timer = RecoverTime;
		}
		break;

	case EState::Recover:
		if (Timer <= 0.f)
		{
			State = EState::Chase;
		}
		break;
	}
	return Out;
}

void FCreatureBrain::OnHurt()
{
	Alert();
	if (State == EState::ThrowWindup || State == EState::StabWindup)
	{
		Timer += 0.25f;
	}
}

float FCreatureBrain::StateTime(EState S) const
{
	switch (S)
	{
	case EState::ThrowWindup: return ThrowWindup;
	case EState::Drawing: return DrawTime;
	case EState::StabWindup: return StabWindup;
	case EState::Stab: return StabTime;
	case EState::Recover: return RecoverTime;
	default: return 0.f;
	}
}

float FCreatureBrain::Progress() const
{
	float Total = 1.f;
	switch (State)
	{
	case EState::ThrowWindup: Total = ThrowWindup; break;
	case EState::Drawing: Total = DrawTime; break;
	case EState::StabWindup: Total = StabWindup; break;
	case EState::Stab: Total = StabTime; break;
	case EState::Recover: Total = RecoverTime; break;
	default: return 0.f;
	}
	return FMath::Clamp(1.f - Timer / Total, 0.f, 1.f);
}
