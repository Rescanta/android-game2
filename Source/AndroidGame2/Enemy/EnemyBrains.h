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
	float VerticalDistance = 0.f;    // |Player.Z - Enemy.Z| (ground lunges cannot reach a 2nd floor)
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
	/** How fast every giant runs at the player: the player's own RUN speed (AFPSCharacter::WalkSpeed 770 x the
	 *  energy bar's 2x run). */
	static constexpr float RunSpeed = 1540.f;

	FOutput Update(float DeltaSeconds, const FEnemySense& In);
	float Progress() const;
};

/**
 * How a giant moves by his height (plain C++, unit tested). The bigger he is the longer his strides, so at the same
 * speed the run plays slower: the biggest looked like slow motion. Those walk instead, at the speed their steps make.
 */
namespace GiantGait
{
	/** Ground speed (cm/s) per metre of height at which the model's run / walk clip plays at 1x (measured on its feet). */
	constexpr float RunPerMetre = 286.f;
	constexpr float WalkPerMetre = 84.f;
	/** A run played slower than this looks like slow motion: walk. */
	constexpr float SlowestRunRate = 0.85f;
	/** The walk is played this much faster than made: a heavy, hurried stride. */
	constexpr float WalkRate = 1.5f;
	/** The 16 m lake boss: always walks, a little slower than the player does (770), so he can be walked away from. At
	 *  his old 320 his steps took 4 s each: slow motion. */
	constexpr float LakeBossMetres = 16.f;
	constexpr float LakeBossSpeed = 700.f;
	/** TopSpeed: the lake boss's is much lower than the others' (he only ever walks). */
	inline bool Walks(float Metres, float TopSpeed = FGiantBrain::RunSpeed) { return TopSpeed < SlowestRunRate * RunPerMetre * Metres; }
	inline float Speed(float Metres) { return Walks(Metres) ? WalkRate * WalkPerMetre * Metres : FGiantBrain::RunSpeed; }
	inline float ClipRate(float Speed, float Metres, bool bWalkClip)
	{
		return Speed / ((bWalkClip ? WalkPerMetre : RunPerMetre) * FMath::Max(Metres, 1.f));
	}
}

/**
 * A hurt giant throwing big stones (plain C++, unit tested): below half health, seeing the player out of club reach, he
 * lifts a stone over his head and hurls it at them: a big stone within 5 m if there is one (he walks to it), else a
 * rock he rips out of the ground where he stands. Each giant throws 1, 2 or 3 times in all (rolled once), never more.
 */
struct ANDROIDGAME2_API FGiantStoneThrow
{
	enum class EState : uint8 { None, GoToStone, Lift, Throw, Recover };
	static constexpr float HealthBelow = 0.5f;
	static constexpr float SeekRadiusCm = 500.f;   // a big stone this close (to his body)
	static constexpr float MinPlayerCm = 700.f;    // closer than this he just clubs
	static constexpr float MaxPlayerCm = 6000.f;
	static constexpr float GoToTimeout = 4.f;      // stuck on the way: give up on that stone
	static constexpr float LiftTime = 1.0f;
	static constexpr float ThrowTime = 0.3f;
	static constexpr float RecoverTime = 0.8f;
	static constexpr float Damage = 70.f;
	static constexpr int32 MaxThrowsEver = 3;

	struct FOutput
	{
		bool bMoveToStone = false;
		bool bPickUp = false;   // reached it: take it now
		bool bRelease = false;  // let it fly this frame
		bool bFacePlayer = false;
	};

	EState State = EState::None;
	float Timer = 0.f;
	int32 Allowed = 1; // 1..3, rolled when the giant appears
	int32 Thrown = 0;

	static int32 RollAllowed(float Random01) { return FMath::Clamp(1 + int32(Random01 * MaxThrowsEver), 1, MaxThrowsEver); }
	bool IsBusy() const { return State != EState::None; }
	bool HasThrowsLeft() const { return Thrown < Allowed; }
	/** Start now? (With or without a big stone near.) */
	bool WantsToStart(float HealthFraction, float DistToPlayerCm, bool bSeesPlayer, bool bPlayerAlive) const;
	void Start() { State = EState::GoToStone; Timer = GoToTimeout; }
	/** No big stone near: rips one out of the ground right here. */
	void StartFromGround() { State = EState::Lift; Timer = LiftTime; }
	/** DistToStone: to the stone it is going for; Reach: close enough to pick it up. */
	FOutput Update(float DeltaSeconds, float DistToStoneCm, float ReachCm, bool bPlayerAlive);
	/** The stone was gone when he got there (another giant took it): back to fighting. */
	void Abort() { State = EState::None; Timer = 0.f; }
	float Progress() const;
	/** Launch velocity (cm/s) of a stone thrown From -> Target under gravity (980 cm/s^2): flight time from distance. */
	static FVector LaunchVelocity(const FVector& From, const FVector& Target, float& OutSeconds);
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
	/** Maximum vertical height difference (cm) a ground-crawling snake can bite across (never reaches a 2nd storey). */
	float MaxBiteHeight() const { return FMath::Min(150.f + LengthCm * 0.05f, 220.f); }
	/** Bite damage grows with length (25 for a 4 m snake, 40 for a 9 m one). */
	float BiteDamage() const { return 13.f + LengthCm * 0.03f; }

	FOutput Update(float DeltaSeconds, const FEnemySense& In);
	float Progress() const;
};
