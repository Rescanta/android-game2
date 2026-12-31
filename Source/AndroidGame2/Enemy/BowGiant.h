#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBrains.h"
#include "Game/SpawnRules.h"

/**
 * Lake day 14's "Giant with bow" (plain C++, unit tested): a 6 m giant in blue trousers and brown boots who walks out
 * of the woods as the day starts and shoots huge arrows across the whole map. One arrow kills the player; it stays in the
 * ground for 30 s and shakes the ground when it lands near them. He has 5 chicken drumsticks on his belt and eats one
 * when hurt, for 20% of his max health each. Once he is dead the castle's brute comes out of the woods (LakeFinale).
 */
namespace BowGiantRules
{
	constexpr float HeightMetres = 6.f;
	/** Times the health a giant of his height has. */
	constexpr float HealthFactor = 5.f;
	inline float Health() { return SpawnRules::GiantHealth(HeightMetres) * HealthFactor; }

	/** Closer than this he takes the quick short-range shot, further away the slow long-range one. */
	constexpr float NearShotCm = 4000.f;
	/** He stops walking at the player here (he only shoots). */
	constexpr float KeepDistanceCm = 1800.f;
	/** Arrow: 3x an archer's, fast enough to cross the map (564 x 600 m) in a flat arc. */
	constexpr float ArrowSpeedCmS = 9000.f;
	constexpr float ArrowScale = 3.f;
	constexpr float ArrowStaysSeconds = 30.f;
	constexpr float PlayerDamage = 10000.f; // one shot kills, whatever the health
	constexpr float AllyDamage = 300.f;
	/** How far off he may be at this distance: dead on up close, a few metres across the lake (the first ones often land
	 *  beside a player who stands still). No leading: a moving player outruns the arrow's aim. */
	inline float MissCm(float DistanceCm) { return DistanceCm < NearShotCm ? 0.f : FMath::Min(DistanceCm * 0.012f, 260.f); }

	/** The ground shakes for a player this close to where an arrow lands (metres), harder the closer. */
	constexpr float ShakeWithinMetres = 15.f;
	inline float LandingShake(float DistanceMetres)
	{
		return DistanceMetres >= ShakeWithinMetres ? 0.f : FMath::Lerp(0.75f, 0.3f, FMath::Max(DistanceMetres, 0.f) / ShakeWithinMetres);
	}

	constexpr int32 Drumsticks = 5;
	constexpr float HealPerDrumstick = 0.2f; // of his max health
	constexpr float EatBelowHealth = 0.6f;
	constexpr float EatSeconds = 3.f;
	constexpr float EatAgainAfter = 10.f;
}

struct ANDROIDGAME2_API FBowGiantBrain
{
	/** Draw: arrow from the quiver, nock, pull (ends in the shot); Loose: the arm comes down after it. */
	enum class EState : uint8 { Approach, DrawNear, LooseNear, DrawFar, LooseFar, Eat, Idle };

	struct FOutput
	{
		bool bMove = false;
		bool bFacePlayer = false;
		bool bRelease = false; // the arrow leaves the bow this frame
		bool bAte = false;     // a drumstick is finished: heal now
	};

	static constexpr float DrawNearTime = 1.25f;
	static constexpr float LooseNearTime = 0.6f;
	static constexpr float DrawFarTime = 3.2f;
	static constexpr float LooseFarTime = 1.2f;
	static constexpr float RestNear = 1.1f;  // between shots
	static constexpr float RestFar = 1.8f;
	static constexpr float FirstShotAfter = 3.f; // once he is out of the woods

	EState State = EState::Approach;
	float Timer = 0.f;
	float Rest = FirstShotAfter;
	float EatWait = 0.f;
	int32 Drumsticks = BowGiantRules::Drumsticks;

	static float StateTime(EState S)
	{
		switch (S)
		{
		case EState::DrawNear: return DrawNearTime;
		case EState::LooseNear: return LooseNearTime;
		case EState::DrawFar: return DrawFarTime;
		case EState::LooseFar: return LooseFarTime;
		case EState::Eat: return BowGiantRules::EatSeconds;
		default: return 0.f;
		}
	}
	/** 0..1 through a timed state. */
	float Progress() const
	{
		const float T = StateTime(State);
		return T <= 0.f ? 0.f : FMath::Clamp(1.f - Timer / T, 0.f, 1.f);
	}
	bool IsDrawing() const { return State == EState::DrawNear || State == EState::DrawFar; }

	void Enter(EState S)
	{
		State = S;
		Timer = StateTime(S);
	}

	/** HealthFraction: his health now, 0..1. */
	FOutput Update(float DeltaSeconds, const FEnemySense& In, float HealthFraction)
	{
		FOutput Out;
		if (!In.bPlayerAlive)
		{
			State = EState::Idle;
			return Out;
		}
		if (State == EState::Idle)
		{
			State = EState::Approach;
		}
		Timer -= DeltaSeconds;
		Rest = FMath::Max(0.f, Rest - DeltaSeconds);
		EatWait = FMath::Max(0.f, EatWait - DeltaSeconds);
		switch (State)
		{
		case EState::Approach:
			if (Drumsticks > 0 && EatWait <= 0.f && HealthFraction <= BowGiantRules::EatBelowHealth)
			{
				Enter(EState::Eat);
			}
			else if (In.bLineOfSight && Rest <= 0.f)
			{
				Enter(In.DistanceToPlayer < BowGiantRules::NearShotCm ? EState::DrawNear : EState::DrawFar);
			}
			else
			{
				Out.bMove = !In.bLineOfSight || In.DistanceToPlayer > BowGiantRules::KeepDistanceCm;
				Out.bFacePlayer = !Out.bMove;
			}
			break;
		case EState::DrawNear:
		case EState::DrawFar:
			Out.bFacePlayer = true;
			if (Timer <= 0.f)
			{
				Out.bRelease = true;
				Rest = State == EState::DrawNear ? RestNear : RestFar;
				Enter(State == EState::DrawNear ? EState::LooseNear : EState::LooseFar);
			}
			break;
		case EState::LooseNear:
		case EState::LooseFar:
			if (Timer <= 0.f)
			{
				State = EState::Approach;
			}
			break;
		case EState::Eat:
			if (Timer <= 0.f)
			{
				--Drumsticks;
				Out.bAte = true;
				EatWait = BowGiantRules::EatAgainAfter;
				State = EState::Approach;
			}
			break;
		default:
			break;
		}
		return Out;
	}
};

/** Lake day 14, the last: first the giant with the bow, then the fire breathers, and once they are all dead (user's wish) the
 *  castle's brute with his axe; once he is dead everybody flees or hides, and only then the crocodile comes out of the lake (ACrocodileEnemy); its death wins the day. */
struct ANDROIDGAME2_API FLakeFinale
{
	static constexpr float FireAfterSeconds = 5.f;      // from the bow giant's death
	static constexpr float BruteAfterSeconds = 5.f;     // from the last fire breather's
	static constexpr float CrocodileAfterSeconds = 5.f; // from the brute's death: the others are on their way out

	bool bOn = false;
	bool bBowGiantCame = false;
	bool bBruteCame = false;
	bool bFireCame = false; // the fire breathers, before him
	bool bBruteDead = false;
	bool bCrocodileCame = false;
	bool bWon = false;
	float Wait = 0.f;

	void Start(bool bLastDay)
	{
		*this = FLakeFinale();
		bOn = bLastDay;
		Wait = FireAfterSeconds;
	}
	/** True when the fire breathers should come now (called again until OnFireCame). */
	bool TickFire(float DeltaSeconds, bool bBowGiantAlive)
	{
		if (!bOn || bFireCame || bBruteDead || bWon || bBowGiantAlive)
		{
			return false;
		}
		Wait -= DeltaSeconds;
		return Wait <= 0.f;
	}
	void OnFireCame()
	{
		bFireCame = true;
		Wait = BruteAfterSeconds;
	}
	/** True when the brute should come out of the woods now (called again until BruteCame). */
	bool Tick(float DeltaSeconds, bool bFireBreathersAlive)
	{
		if (!bOn || !bFireCame || bBruteCame || bBruteDead || bWon || bFireBreathersAlive)
		{
			return false;
		}
		Wait -= DeltaSeconds;
		return Wait <= 0.f;
	}
	void OnBruteDead()
	{
		bBruteDead = true;
		Wait = CrocodileAfterSeconds;
	}
	/** True when the crocodile should come out of the lake now (called again until CrocodileCame). */
	bool TickCrocodile(float DeltaSeconds)
	{
		if (!bOn || !bBruteDead || bCrocodileCame || bWon)
		{
			return false;
		}
		Wait -= DeltaSeconds;
		return Wait <= 0.f;
	}
	/** The day can't end on its waves alone while one of them is still to be killed. */
	bool BlocksDayEnd() const { return bOn && !bWon; }
};
