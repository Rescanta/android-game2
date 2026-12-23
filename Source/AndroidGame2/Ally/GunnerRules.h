#pragma once

#include "CoreMinimal.h"

/**
 * The machine gunner (the user's Meshy model "PeilisIrKulkosvaidis": knife and machine gun, kicks): comes to help in
 * the big waves (every 3rd wave) and goes when that wave is beaten. He covers the player's BACK: stands behind them
 * facing the other way and shoots what comes from behind; only when nothing is behind the player does he turn to the
 * front. Up close he alternates knife slashes and kicks. Plain C++, unit tested. Distances in cm.
 */
namespace GunnerRules
{
	constexpr float MaxHealth = 900.f;
	constexpr float HeightCm = 182.f;
	constexpr float RunSpeed = 700.f;
	constexpr float WalkSpeed = 280.f;
	/** Where he stands: this far behind the player (opposite to where the player looks). */
	constexpr float CoverDistance = 350.f;
	/** Walks to his spot beyond StandWithin, runs beyond RunBeyond; left further behind than CatchUp he jumps there. */
	constexpr float StandWithin = 150.f;
	constexpr float RunBeyond = 700.f;
	constexpr float CatchUp = 4500.f;
	/** The same in the castle, where the way goes round by stairs (cm). */
	constexpr float CastleCatchUp = 15000.f;

	/** Machine gun ("kulkosvaidis"): fast bullets with a little spread. */
	constexpr float FireInterval = 0.09f;
	constexpr float BulletDamage = 14.f;
	constexpr float SpreadDegrees = 2.5f;
	constexpr float RangeCm = 5000.f;
	/** Knife and kick: an enemy this close (cm, body to body). */
	constexpr float MeleeRange = 180.f;
	constexpr float KnifeDamage = 60.f;
	constexpr float KickDamage = 35.f;
	/** A kick throws the enemy back this fast (cm/s). */
	constexpr float KickPush = 1100.f;
	constexpr float MeleeTime = 0.75f;
	constexpr float MeleeHitFraction = 0.45f;

	/** Where he wants to stand (2D, cm). */
	inline FVector2D CoverSpot(const FVector2D& PlayerXY, const FVector2D& PlayerForward)
	{
		return PlayerXY - PlayerForward.GetSafeNormal() * CoverDistance;
	}
	/** An enemy at EnemyXY is behind the player (on the far side of the line through the player across their view). */
	inline bool IsBehind(const FVector2D& PlayerXY, const FVector2D& PlayerForward, const FVector2D& EnemyXY)
	{
		return FVector2D::DotProduct(EnemyXY - PlayerXY, PlayerForward.GetSafeNormal()) < 0.f;
	}

	struct FSeen
	{
		FVector2D XY = FVector2D::ZeroVector; // the enemy (cm)
		float Distance = 0.f;                 // from the gunner (cm)
		bool bVisible = false;                // he has a clear line of fire
	};
	/** Who to shoot (index or INDEX_NONE): the nearest visible enemy in range BEHIND the player; if none is behind, the
	 *  nearest visible one in front. */
	inline int32 PickTarget(const TArray<FSeen>& Enemies, const FVector2D& PlayerXY, const FVector2D& PlayerForward)
	{
		int32 Behind = INDEX_NONE, Front = INDEX_NONE;
		for (int32 i = 0; i < Enemies.Num(); ++i)
		{
			const FSeen& E = Enemies[i];
			if (!E.bVisible || E.Distance > RangeCm)
			{
				continue;
			}
			int32& Best = IsBehind(PlayerXY, PlayerForward, E.XY) ? Behind : Front;
			if (Best == INDEX_NONE || E.Distance < Enemies[Best].Distance)
			{
				Best = i;
			}
		}
		return Behind != INDEX_NONE ? Behind : Front;
	}
}

/** What the gunner does each frame (plain C++, unit tested). */
struct ANDROIDGAME2_API FGunnerBrain
{
	enum class EState : uint8 { Cover, Shoot, Knife, Kick, Dead };
	struct FInput
	{
		bool bAlive = true;
		float DistanceToSpot = 0.f;
		bool bHasTarget = false;
		float DistanceToTarget = 0.f;
	};
	struct FOutput
	{
		bool bMove = false;
		float Speed = 0.f;
		bool bFaceTarget = false;
		bool bFire = false;       // one machine-gun bullet this frame
		bool bMeleeStart = false; // a knife slash or kick begins (State says which)
		bool bMeleeHit = false;   // ...and lands this frame
	};

	EState State = EState::Cover;
	float FireCooldown = 0.f;
	float MeleeLeft = 0.f;
	/** Knife, kick, knife, kick... */
	bool bKickNext = false;

	FOutput Update(float DeltaSeconds, const FInput& In)
	{
		using namespace GunnerRules;
		FOutput Out;
		FireCooldown = FMath::Max(0.f, FireCooldown - DeltaSeconds);
		if (!In.bAlive)
		{
			State = EState::Dead;
			return Out;
		}
		if (MeleeLeft > 0.f)
		{
			const float Before = MeleeProgress();
			MeleeLeft = FMath::Max(0.f, MeleeLeft - DeltaSeconds);
			const float After = MeleeLeft > 0.f ? MeleeProgress() : 1.f;
			Out.bMeleeHit = Before < MeleeHitFraction && After >= MeleeHitFraction;
			Out.bFaceTarget = In.bHasTarget;
			return Out;
		}
		if (In.bHasTarget && In.DistanceToTarget <= MeleeRange)
		{
			State = bKickNext ? EState::Kick : EState::Knife;
			bKickNext = !bKickNext;
			MeleeLeft = MeleeTime;
			Out.bMeleeStart = true;
			Out.bFaceTarget = true;
			return Out;
		}
		// Keep to the cover spot (shooting as he goes).
		if (In.DistanceToSpot > StandWithin)
		{
			Out.bMove = true;
			Out.Speed = In.DistanceToSpot > RunBeyond ? RunSpeed : WalkSpeed;
		}
		if (In.bHasTarget)
		{
			State = EState::Shoot;
			Out.bFaceTarget = true;
			if (FireCooldown <= 0.f)
			{
				Out.bFire = true;
				FireCooldown = FireInterval;
			}
		}
		else
		{
			State = EState::Cover;
		}
		return Out;
	}
	float MeleeProgress() const { return MeleeLeft > 0.f ? 1.f - MeleeLeft / GunnerRules::MeleeTime : 0.f; }
};
