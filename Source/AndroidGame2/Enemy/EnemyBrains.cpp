#include "Enemy/EnemyBrains.h"

namespace EnemyBrainsUtil
{
	inline float Progress01(float Timer, float Total)
	{
		return Total > 0.f ? FMath::Clamp(1.f - Timer / Total, 0.f, 1.f) : 0.f;
	}
}

// ------------------------------------------------------------------ archer

FArcherBrain::FOutput FArcherBrain::Update(float DeltaSeconds, const FEnemySense& In)
{
	FOutput Out;
	if (!In.bPlayerAlive)
	{
		State = EState::Idle;
	}
	else if (State == EState::Idle)
	{
		State = EState::Approach; // somebody to go for again
	}
	Timer -= DeltaSeconds;
	switch (State)
	{
	case EState::Idle:
		break;
	case EState::Approach:
		Out.bMove = true;
		if (In.DistanceToPlayer < BashRange)
		{
			State = EState::BashWindup;
			Timer = BashWindup;
		}
		else if (In.bLineOfSight && In.DistanceToPlayer >= ShootMinRange && In.DistanceToPlayer <= ShootMaxRange)
		{
			Out.bMove = false; // stop and shoot
			State = EState::Draw;
			Timer = DrawTime;
		}
		break;
	case EState::Draw:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			Out.bLoose = true;
			State = EState::Nock;
			Timer = NockTime;
		}
		break;
	case EState::Nock:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Approach;
		}
		break;
	case EState::BashWindup:
		Out.bMove = true;
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			Out.bBashHit = In.DistanceToPlayer < BashRange * 1.3f;
			State = EState::BashRecover;
			Timer = BashRecover;
		}
		break;
	case EState::BashRecover:
		Out.bMove = true;
		if (Timer <= 0.f)
		{
			State = EState::Approach;
		}
		break;
	}
	return Out;
}

float FArcherBrain::Progress() const
{
	switch (State)
	{
	case EState::Draw: return EnemyBrainsUtil::Progress01(Timer, DrawTime);
	case EState::Nock: return EnemyBrainsUtil::Progress01(Timer, NockTime);
	case EState::BashWindup: return EnemyBrainsUtil::Progress01(Timer, BashWindup);
	case EState::BashRecover: return EnemyBrainsUtil::Progress01(Timer, BashRecover);
	default: return 0.f;
	}
}

// ------------------------------------------------------------------ giant

bool FGiantStoneThrow::WantsToStart(float HealthFraction, float DistToPlayerCm, bool bSeesPlayer, bool bPlayerAlive) const
{
	return State == EState::None && bPlayerAlive && bSeesPlayer && HasThrowsLeft() && HealthFraction < HealthBelow
		&& DistToPlayerCm >= MinPlayerCm && DistToPlayerCm <= MaxPlayerCm;
}

FGiantStoneThrow::FOutput FGiantStoneThrow::Update(float DeltaSeconds, float DistToStoneCm, float ReachCm, bool bPlayerAlive)
{
	FOutput Out;
	Timer -= DeltaSeconds;
	switch (State)
	{
	case EState::None:
		break;
	case EState::GoToStone:
		if (!bPlayerAlive || Timer <= 0.f || DistToStoneCm < 0.f)
		{
			State = EState::None;
			break;
		}
		if (DistToStoneCm <= ReachCm)
		{
			Out.bPickUp = true;
			State = EState::Lift;
			Timer = LiftTime;
		}
		else
		{
			Out.bMoveToStone = true;
		}
		break;
	case EState::Lift:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Throw;
			Timer = ThrowTime;
		}
		break;
	case EState::Throw:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			Out.bRelease = true;
			++Thrown;
			State = EState::Recover;
			Timer = RecoverTime;
		}
		break;
	case EState::Recover:
		if (Timer <= 0.f)
		{
			State = EState::None;
		}
		break;
	}
	return Out;
}

float FGiantStoneThrow::Progress() const
{
	switch (State)
	{
	case EState::Lift: return 1.f - FMath::Clamp(Timer / LiftTime, 0.f, 1.f);
	case EState::Throw: return 1.f - FMath::Clamp(Timer / ThrowTime, 0.f, 1.f);
	case EState::Recover: return 1.f - FMath::Clamp(Timer / RecoverTime, 0.f, 1.f);
	default: return 0.f;
	}
}

FVector FGiantStoneThrow::LaunchVelocity(const FVector& From, const FVector& Target, float& OutSeconds)
{
	constexpr float Gravity = 980.f;
	const float Dist = FVector::Dist2D(From, Target);
	OutSeconds = FMath::Clamp(Dist / 2200.f, 0.55f, 1.8f);
	FVector V = (Target - From) / OutSeconds;
	V.Z += 0.5f * Gravity * OutSeconds;
	return V;
}

FGiantBrain::FOutput FGiantBrain::Update(float DeltaSeconds, const FEnemySense& In)
{
	FOutput Out;
	if (!In.bPlayerAlive)
	{
		State = EState::Idle;
	}
	else if (State == EState::Idle)
	{
		State = EState::Approach; // somebody to go for again
	}
	Timer -= DeltaSeconds;
	switch (State)
	{
	case EState::Idle:
		break;
	case EState::Approach:
		Out.bMove = true;
		if (In.DistanceToPlayer < Reach * 0.85f)
		{
			State = EState::Windup;
			Timer = WindupTime;
		}
		break;
	case EState::Windup:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Smash;
			Timer = SmashTime;
		}
		break;
	case EState::Smash:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			Out.bSmashHit = In.DistanceToPlayer < Reach;
			State = EState::Recover;
			Timer = RecoverTime;
		}
		break;
	case EState::Recover:
		if (Timer <= 0.f)
		{
			State = EState::Approach;
		}
		break;
	}
	return Out;
}

float FGiantBrain::Progress() const
{
	switch (State)
	{
	case EState::Windup: return EnemyBrainsUtil::Progress01(Timer, WindupTime);
	case EState::Smash: return EnemyBrainsUtil::Progress01(Timer, SmashTime);
	case EState::Recover: return EnemyBrainsUtil::Progress01(Timer, RecoverTime);
	default: return 0.f;
	}
}

bool FGiantRoar::Tick(float DeltaSeconds, bool bLineOfSight, float HealthFraction, float RandomUnit01)
{
	const float Interval = FMath::Lerp(MinInterval, MaxInterval, FMath::Clamp(RandomUnit01, 0.f, 1.f));
	if (!bSpotted)
	{
		if (!bLineOfSight)
		{
			return false;
		}
		bSpotted = true;
		SinceLast = 0.f;
		NextInterval = Interval;
		return true;
	}
	SinceLast += FMath::Max(DeltaSeconds, 0.f);
	// Enraged roars as the giant gets worn down (wait for MinGap so roars never overlap).
	if (SinceLast >= MinGap)
	{
		bool bTriggered = false;
		for (int32 i = 0; i < UE_ARRAY_COUNT(EnrageThresholds); ++i)
		{
			const uint8 Bit = uint8(1u << i);
			if (!(EnrageMask & Bit) && HealthFraction <= EnrageThresholds[i])
			{
				EnrageMask |= Bit;
				bTriggered = true;
			}
		}
		if (bTriggered)
		{
			SinceLast = 0.f;
			NextInterval = Interval;
			return true;
		}
	}
	// Periodic roar so slow fights have many roars.
	if (SinceLast >= NextInterval)
	{
		SinceLast = 0.f;
		NextInterval = Interval;
		return true;
	}
	return false;
}

// ------------------------------------------------------------------ flyer

FFlyerBrain::FOutput FFlyerBrain::Update(float DeltaSeconds, const FEnemySense& In)
{
	FOutput Out;
	Out.HeightCm = FlyHeightCm;
	if (!In.bPlayerAlive)
	{
		State = EState::Idle;
	}
	else if (State == EState::Idle)
	{
		State = EState::Fly; // somebody to go for again
	}
	Timer -= DeltaSeconds;
	switch (State)
	{
	case EState::Idle:
		break;
	case EState::Fly:
		Out.bMove = true;
		if (In.bLineOfSight && In.HorizontalDistance < DiveStartRange)
		{
			State = EState::Dive;
			Timer = MaxDiveTime;
		}
		break;
	case EState::Dive:
		Out.bDive = true;
		Out.bFacePlayer = true;
		if (In.DistanceToPlayer < SlashRange)
		{
			State = EState::Slash;
			Timer = SlashTime;
			Out.bSlashHit = true;
		}
		else if (Timer <= 0.f || (!bClimbsBack && In.HorizontalDistance > LoseRange))
		{
			if (bClimbsBack || In.HorizontalDistance > LoseRange || !In.bLineOfSight)
			{
				// Missed (player dodged or hid): back up and try again.
				State = EState::Climb;
				Timer = ClimbTime;
			}
			else
			{
				Timer = MaxDiveTime; // stays down and keeps after the player
			}
		}
		break;
	case EState::Slash:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			if (bClimbsBack)
			{
				State = EState::Climb;
				Timer = ClimbTime;
			}
			else
			{
				State = EState::Dive; // straight into the next attack, no climb
				Timer = MaxDiveTime;
			}
		}
		break;
	case EState::Climb:
		Out.bMove = true;
		if (Timer <= 0.f)
		{
			State = EState::Fly;
		}
		break;
	}
	return Out;
}

float FFlyerBrain::Progress() const
{
	switch (State)
	{
	case EState::Dive: return EnemyBrainsUtil::Progress01(Timer, MaxDiveTime);
	case EState::Slash: return EnemyBrainsUtil::Progress01(Timer, SlashTime);
	case EState::Climb: return EnemyBrainsUtil::Progress01(Timer, ClimbTime);
	default: return 0.f;
	}
}

void FFlyerBrain::OnHurt()
{
	// Only climbers (highest + lowest of a group) pull up; the others keep diving at the player even when hit.
	if (bClimbsBack && State == EState::Dive)
	{
		State = EState::Climb;
		Timer = ClimbTime;
	}
}

// ------------------------------------------------------------------ snake

FSnakeBrain::FOutput FSnakeBrain::Update(float DeltaSeconds, const FEnemySense& In)
{
	FOutput Out;
	if (!In.bPlayerAlive)
	{
		State = EState::Idle;
	}
	else if (State == EState::Idle)
	{
		State = EState::Approach; // somebody to go for again
	}
	Timer -= DeltaSeconds;
	switch (State)
	{
	case EState::Idle:
		break;
	case EState::Approach:
		Out.bMove = true;
		if (In.bLineOfSight && In.DistanceToPlayer < LungeRange() * 0.9f && In.VerticalDistance <= MaxBiteHeight())
		{
			State = EState::Coil;
			Timer = CoilTime;
		}
		break;
	case EState::Coil:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			State = EState::Lunge;
			Timer = LungeTime;
		}
		break;
	case EState::Lunge:
		Out.bFacePlayer = true;
		if (Timer <= 0.f)
		{
			Out.bBiteHit = In.bLineOfSight && In.DistanceToPlayer < LungeRange() && In.VerticalDistance <= MaxBiteHeight();
			State = EState::Recover;
			Timer = RecoverTime;
		}
		break;
	case EState::Recover:
		if (Timer <= 0.f)
		{
			State = EState::Approach;
		}
		break;
	}
	return Out;
}

float FSnakeBrain::Progress() const
{
	switch (State)
	{
	case EState::Coil: return EnemyBrainsUtil::Progress01(Timer, CoilTime);
	case EState::Lunge: return EnemyBrainsUtil::Progress01(Timer, LungeTime);
	case EState::Recover: return EnemyBrainsUtil::Progress01(Timer, RecoverTime);
	default: return 0.f;
	}
}
