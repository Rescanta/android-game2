#include "Ally/FighterRules.h"

#include "World/LakeTerrain.h"

FVector2D FighterRules::SpawnXY(const FLakeTerrain& Terrain)
{
	const FVector2D Player = Terrain.PlayerSpawnXY();
	float Theta = 0.f;
	Terrain.ShoreDistance(Player.X, Player.Y, &Theta);
	const float Across = Theta + UE_PI;
	const FVector2D Shore = Terrain.ShorePoint(Across);
	// On the grass a few metres up from the water (the forest stays >= 30 m back).
	for (float Inland = 12.f; Inland > 2.f; Inland -= 2.f)
	{
		const FVector2D P = Shore + Terrain.InlandNormal(Shore.X, Shore.Y) * Inland;
		if (Terrain.IsWalkable(P.X, P.Y) && !Terrain.IsUnderWater(P.X, P.Y))
		{
			return P;
		}
	}
	return Shore;
}

FFighterBrain::FOutput FFighterBrain::Update(float DeltaSeconds, const FInput& In)
{
	FOutput Out;
	ShotCooldown = FMath::Max(0.f, ShotCooldown - DeltaSeconds);
	if (!In.bAlive)
	{
		State = EState::Dead;
		SwingLeft = 0.f;
		return Out;
	}
	using namespace FighterRules;
	// An axe swing in progress plays out (standing, facing the enemy).
	if (SwingLeft > 0.f)
	{
		const float Before = SwingProgress();
		SwingLeft = FMath::Max(0.f, SwingLeft - DeltaSeconds);
		const float After = SwingLeft > 0.f ? SwingProgress() : 1.f;
		Out.bSwingHit = Before < AxeHitFraction && After >= AxeHitFraction;
		Out.bFaceEnemy = In.bHasEnemy;
		State = EState::Melee;
		return Out;
	}
	if (In.bHasEnemy && In.DistanceToEnemy <= AxeRange)
	{
		State = EState::Melee;
		SwingLeft = AxeSwingTime;
		Out.bSwingStart = true;
		Out.bFaceEnemy = true;
		return Out;
	}
	if (In.bHasEnemy && In.bEnemyVisible && In.DistanceToEnemy <= ShotgunRange && In.bHasAmmo)
	{
		State = EState::Fight;
		Out.bFaceEnemy = true;
		if (ShotCooldown <= 0.f)
		{
			Out.bFire = true;
			ShotCooldown = ShotInterval;
		}
		// Keep up with the player while shooting; close in on an enemy at the edge of the shotgun's reach.
		if (In.DistanceToPlayer > FollowFar * 1.5f)
		{
			Out.bMoveToPlayer = true;
			Out.Speed = RunSpeed;
		}
		else if (In.DistanceToEnemy > ShotgunRange * 0.6f)
		{
			Out.bMoveToEnemy = true;
			Out.Speed = WalkSpeed;
		}
		return Out;
	}
	if (In.bHasEnemy && In.DistanceToPlayer < LeashCm)
	{
		// Can't see it (or out of reach): go after it, but not far from the player.
		State = EState::Fight;
		Out.bMoveToEnemy = true;
		Out.Speed = RunSpeed;
		return Out;
	}
	State = EState::Follow;
	if (In.DistanceToPlayer > FollowFar)
	{
		Out.bMoveToPlayer = true;
		Out.Speed = RunSpeed;
	}
	else if (In.DistanceToPlayer > FollowNear)
	{
		Out.bMoveToPlayer = true;
		Out.Speed = WalkSpeed;
	}
	return Out;
}

void FFighterIdle::Tick(float DeltaSeconds, bool bIdle)
{
	Time += DeltaSeconds;
	if (!bIdle)
	{
		NextLook = FMath::Max(NextLook, 1.5f);
		HeadTarget = 0.f;
	}
	else if ((NextLook -= DeltaSeconds) <= 0.f)
	{
		NextLook = Rng.FRandRange(MinLookGap, MaxLookGap);
		// Mostly a glance with the head; now and then he turns round to look elsewhere.
		if (Rng.FRand() < 0.35f)
		{
			TurnRequest = Rng.FRandRange(25.f, MaxBodyTurn) * (Rng.FRand() < 0.5f ? -1.f : 1.f);
			HeadTarget = 0.f;
		}
		else
		{
			HeadTarget = Rng.FRandRange(-MaxHeadYaw, MaxHeadYaw);
		}
	}
	HeadYaw = FMath::FInterpTo(HeadYaw, HeadTarget, DeltaSeconds, 2.5f);
}
