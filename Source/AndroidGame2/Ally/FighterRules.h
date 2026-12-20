#pragma once

#include "CoreMinimal.h"
#include "Game/LevelPlan.h"

struct FLakeTerrain;

/**
 * The allied fighter (the user's Meshy model "Hunger's Shadow"): only on level 4 (the old level 3), starts on the far
 * side of the lake and comes over to the player, shotgun as his main weapon (58 shells in all, then only the axe), an
 * axe up close. Friendly fire never hurts him
 * (only enemies can), he never hurts the player. Plain C++ (unit tested).
 */
namespace FighterRules
{
	constexpr float MaxHealth = 1020.f;
	/** He fights on this level only (the old level 3, now 4) and is gone after it. */
	constexpr int32 Level = LevelPlans::FighterLevel;
	inline bool PresentOnDay(int32 Day) { return Day == Level; }
	/** Shotgun shells he has in all; then he fights with the axe only. */
	constexpr int32 Shells = LevelPlans::FighterShells;

	constexpr float HeightCm = 183.f;
	constexpr float RunSpeed = 720.f;
	constexpr float WalkSpeed = 260.f;
	/** Following the player: stands within FollowNear, walks up to FollowFar, runs beyond. */
	constexpr float FollowNear = 450.f;
	constexpr float FollowFar = 900.f;
	/** Never strays further than this from the player to chase an enemy he can't see. */
	constexpr float LeashCm = 2000.f;

	/** Enemies he notices (cm). */
	constexpr float SightCm = 4500.f;
	/** Shotgun: pellets per shot, damage per pellet, spread, range, seconds between shots. */
	constexpr int32 Pellets = 9;
	constexpr float PelletDamage = 18.f;
	constexpr float SpreadDegrees = 3.5f;
	constexpr float ShotgunRange = 3000.f;
	constexpr float ShotInterval = 1.f;
	/** Axe: used when an enemy is this close; one swing takes AxeSwingTime and lands at AxeHitFraction of it. */
	constexpr float AxeRange = 240.f;
	constexpr float AxeDamage = 130.f;
	constexpr float AxeSwingTime = 0.9f;
	constexpr float AxeHitFraction = 0.5f;

	/** Friendly fire: only damage that comes from an enemy (its body or something it threw) hurts him. */
	inline bool AcceptsDamage(bool bFromEnemy) { return bFromEnemy; }

	/** Where he starts each day: on the grass across the lake from the player's spawn (terrain metres). */
	ANDROIDGAME2_API FVector2D SpawnXY(const FLakeTerrain& Terrain);
}

/**
 * Standing about with nothing to shoot: never frozen. He breathes, shifts his weight, glances round with his head and
 * every few seconds turns to look somewhere else (a few slow steps on the spot). Plain C++ (unit tested).
 */
struct ANDROIDGAME2_API FFighterIdle
{
	static constexpr float BreathSeconds = 3.6f;
	static constexpr float MinLookGap = 3.f, MaxLookGap = 7.f;
	/** Head glance (degrees either side) and how far he turns his whole body to look elsewhere. */
	static constexpr float MaxHeadYaw = 40.f;
	static constexpr float MaxBodyTurn = 75.f;

	float Time = 0.f;
	float NextLook = 2.f;
	/** Head yaw it eases to / is at (degrees, actor frame). */
	float HeadTarget = 0.f, HeadYaw = 0.f;
	/** Body yaw offset he wants (added to his facing once, then 0 again: SetActorRotation does the turn). */
	float TurnRequest = 0.f;
	FRandomStream Rng = FRandomStream(17);

	/** bIdle false (moving, fighting): resets the glances so the next idle starts calm. */
	void Tick(float DeltaSeconds, bool bIdle);
	/** -1..1 breathing (chest up and down). */
	float Breath() const { return FMath::Sin(Time * 2.f * UE_PI / BreathSeconds); }
	/** -1..1 slow weight shift from one leg to the other. */
	float Sway() const { return FMath::Sin(Time * 2.f * UE_PI / (BreathSeconds * 2.7f)); }
	/** Takes the turn wanted this frame (degrees); 0 once taken. */
	float TakeTurn() { const float T = TurnRequest; TurnRequest = 0.f; return T; }
};

/** What the ally does each frame. */
struct ANDROIDGAME2_API FFighterBrain
{
	enum class EState : uint8 { Follow, Fight, Melee, Dead };

	struct FInput
	{
		bool bAlive = true;
		float DistanceToPlayer = 0.f;
		bool bHasEnemy = false;
		float DistanceToEnemy = 0.f;
		bool bEnemyVisible = false;
		/** Shotgun shells left (none: he closes in for the axe). */
		bool bHasAmmo = true;
	};
	struct FOutput
	{
		bool bMoveToPlayer = false;
		bool bMoveToEnemy = false;
		float Speed = 0.f;
		bool bFaceEnemy = false;
		bool bFire = false;       // one shotgun blast this frame
		bool bSwingStart = false; // the axe swing begins
		bool bSwingHit = false;   // the axe lands this frame
	};

	EState State = EState::Follow;
	float ShotCooldown = 0.f;
	float SwingLeft = 0.f;

	FOutput Update(float DeltaSeconds, const FInput& In);
	/** 0..1 through the current axe swing (0 when not swinging). */
	float SwingProgress() const { return SwingLeft > 0.f ? 1.f - SwingLeft / FighterRules::AxeSwingTime : 0.f; }
};
