#pragma once

#include "CoreMinimal.h"

/**
 * Behaviour of the newer enemies as plain state machines (unit tested), next to FCreatureBrain (the spear
 * creature). Distances in cm, times in seconds.
 */

/** What every enemy brain knows about the player. */
struct FEnemySense
{
	float DistanceToPlayer = 1e9f;   // 3D, body to body
	float HorizontalDistance = 1e9f; // ignoring height (flyers)
	bool bLineOfSight = false;
	bool bPlayerAlive = true;
};

/**
 * Archer: the spear creature with a bow. Runs up until it can see the player within bow range, then stands,
 * draws and looses an arrow, nocks the next one and repeats. Too close to shoot: hits with the bow.
 */
struct ANDROIDGAME2_API FArcherBrain
{
	enum class EState : uint8 { Approach, Draw, Nock, BashWindup, BashRecover, Idle };
	struct FOutput
	{
		bool bMove = false;
		bool bFacePlayer = false;
		bool bLoose = false;   // shoot an arrow this frame
		bool bBashHit = false; // the bow swing connects this frame
	};

	EState State = EState::Approach;
	float Timer = 0.f;

	float ShootMinRange = 380.f;
	float ShootMaxRange = 4200.f;
	float DrawTime = 0.9f;
	float NockTime = 0.7f;
	float BashRange = 190.f;
	float BashWindup = 0.2f;
	float BashRecover = 0.5f;
	static constexpr float RunSpeed = 620.f;

	FOutput Update(float DeltaSeconds, const FEnemySense& In);
	float Progress() const;
	void OnHurt() { if (State == EState::Draw) { Timer += 0.3f; } }
};

/** Giant with a club: lumbers at the player, raises the club overhead and smashes it down. */
struct ANDROIDGAME2_API FGiantBrain
{
	enum class EState : uint8 { Approach, Windup, Smash, Recover, Idle };
	struct FOutput
	{
		bool bMove = false;
		bool bFacePlayer = false;
		bool bSmashHit = false; // the club lands this frame (hits if the player is within reach)
	};

	EState State = EState::Approach;
	float Timer = 0.f;

	float Reach = 520.f;
	float WindupTime = 0.75f;
	float SmashTime = 0.18f;
	float RecoverTime = 0.9f;
	static constexpr float Speed = 460.f;

	FOutput Update(float DeltaSeconds, const FEnemySense& In);
	float Progress() const;
};

/**
 * Giant roaring schedule (plain C++, unit tested): roars immediately on first sight of the player, then again when
 * health drops past enraged thresholds (65% and 30%) and periodically (every 10-18 s) for as long as the fight lasts,
 * keeping at least MinGap seconds between roars so they never overlap.
 */
struct ANDROIDGAME2_API FGiantRoar
{
	static constexpr float MinInterval = 10.f;
	static constexpr float MaxInterval = 18.f;
	static constexpr float MinGap = 4.5f;
	static constexpr float EnrageThresholds[2] = { 0.65f, 0.30f };

	bool bSpotted = false;
	float SinceLast = 1e6f;
	float NextInterval = 14.f;
	uint8 EnrageMask = 0;

	bool Tick(float DeltaSeconds, bool bLineOfSight, float HealthFraction, float RandomUnit01);
};

/**
 * Winged creature: flies towards the player at its own height above the ground (straight over the lake too),
 * then swoops down and slashes with its claws. Climbers (bClimbsBack: the highest and lowest of each group of 3) climb back up after each swoop;
 * the others stay down and keep swooping at the player (they only climb again if the player gets away).
 */
struct ANDROIDGAME2_API FFlyerBrain
{
	enum class EState : uint8 { Fly, Dive, Slash, Climb, Idle };
	struct FOutput
	{
		bool bMove = false;      // fly towards the player horizontally
		bool bDive = false;      // head straight for the player (down from the air)
		bool bFacePlayer = false;
		bool bSlashHit = false;  // claws connect this frame
		float HeightCm = 500.f;  // wanted height above the ground while not diving
	};

	EState State = EState::Fly;
	float Timer = 0.f;

	float FlyHeightCm = 500.f;
	bool bClimbsBack = true;
	float DiveStartRange = 750.f; // horizontal
	float SlashRange = 210.f;     // 3D
	float MaxDiveTime = 1.4f;
	/** Flying height; higher flyers start their dive further out and may dive for longer. */
	void SetHeight(float HeightCm)
	{
		FlyHeightCm = HeightCm;
		DiveStartRange = 750.f + 0.5f * FMath::Max(HeightCm - 500.f, 0.f);
		MaxDiveTime = 1.4f + FMath::Max(HeightCm - 500.f, 0.f) / DiveSpeed * 1.3f;
	}
	/** A non-climber that loses the player (this far, horizontally) climbs back to its height. */
	float LoseRange = 1500.f;
	float SlashTime = 0.2f;
	float ClimbTime = 1.1f;
	static constexpr float FlySpeed = 900.f;
	static constexpr float DiveSpeed = 1500.f;

	FOutput Update(float DeltaSeconds, const FEnemySense& In);
	float Progress() const;
	/** A hit knocks a climber out of its dive (the others keep coming). */
	void OnHurt();
};

/** Giant snake: slithers up, rears back and lunges to bite. A longer snake reaches further and bites harder. */
struct ANDROIDGAME2_API FSnakeBrain
{
	enum class EState : uint8 { Approach, Coil, Lunge, Recover, Idle };
	struct FOutput
	{
		bool bMove = false;
		bool bFacePlayer = false;
		bool bBiteHit = false;
	};

	EState State = EState::Approach;
	float Timer = 0.f;
	float LengthCm = 600.f;

	float CoilTime = 0.45f;
	float LungeTime = 0.22f;
	float RecoverTime = 0.6f;
	static constexpr float Speed = 540.f;

	/** How far the lunge reaches: 1.6 m + a quarter of the body length. */
	float LungeRange() const { return 160.f + LengthCm * 0.25f; }
	/** Bite damage grows with length (25 for a 4 m snake, 40 for a 9 m one). */
	float BiteDamage() const { return 13.f + LengthCm * 0.03f; }

	FOutput Update(float DeltaSeconds, const FEnemySense& In);
	float Progress() const;
};
