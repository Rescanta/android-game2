#pragma once

#include "CoreMinimal.h"

/**
 * Behaviour of the spear creature as a plain state machine (unit tested):
 * approach -> throw the spear once the player is in range and visible -> draw the second spear from the back
 * -> chase and stab in melee (wind-up, stab, recover) for the rest of its life.
 * Distances in cm.
 */
struct ANDROIDGAME2_API FCreatureBrain
{
	enum class EState : uint8 { Approach, ThrowWindup, Drawing, Chase, StabWindup, Stab, Recover, Idle };

	struct FInput
	{
		float DistanceToPlayer = 1e9f;
		bool bLineOfSight = false;
		bool bPlayerAlive = true;
	};

	struct FOutput
	{
		bool bMove = false;         // walk/run towards the player (via the route around the lake)
		bool bFacePlayer = false;   // turn to face the player while standing
		bool bReleaseThrow = false; // throw the spear this frame
		bool bStabHit = false;      // the stab connects this frame
	};

	EState State = EState::Approach;
	float Timer = 0.f;
	bool bHasThrowSpear = true;

	float ThrowMinRange = 350.f;
	float ThrowMaxRange = 2600.f;
	float ThrowWindup = 0.75f;
	float DrawTime = 0.9f;
	float StabRange = 200.f;
	float StabWindup = 0.4f;
	float StabTime = 0.15f;
	float RecoverTime = 0.85f;

	FOutput Update(float DeltaSeconds, const FInput& In);
	/** Getting shot staggers wind-ups a little. */
	void OnHurt();
	/** 0..1 progress through the current timed state. */
	float Progress() const;

	bool IsRunning() const { return State == EState::Chase; }

	/** Ground speeds (cm/s): wandering vs. running at the player. */
	static constexpr float WalkSpeed = 340.f;
	static constexpr float ChaseSpeed = 770.f;
	float MoveSpeed() const { return IsRunning() ? ChaseSpeed : WalkSpeed; }
};
