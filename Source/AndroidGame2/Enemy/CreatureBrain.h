#pragma once

#include "CoreMinimal.h"

/**
 * Behaviour of the spear creature as a plain state machine (unit tested):
 * approach -> throw the spear once the player is in range and visible -> draw the second spear from the back
 * -> chase and stab in melee (wind-up, stab, recover) for the rest of its life. It keeps running at the player
 * while it throws, draws and stabs (attacks never stop it). Distances in cm.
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
	/**
	 * Attacks per second relative to the original timings: a stab cycle (wind-up + stab + recover, 1.4 s) and the
	 * throw (wind-up + draw, 1.65 s) take a third of the time. Most of the cut is in the wind-ups, so attacks come
	 * almost without warning.
	 */
	static constexpr float AttackRate = 3.f;
	float ThrowWindup = 0.1f;                                     // was 0.75
	float DrawTime = 1.65f / AttackRate - 0.1f;                   // was 0.9
	float StabRange = 200.f;
	float StabWindup = 0.05f;                                     // was 0.4
	float StabTime = 0.05f;                                       // was 0.15
	float RecoverTime = 1.4f / AttackRate - 0.05f - 0.05f;        // was 0.85

	FOutput Update(float DeltaSeconds, const FInput& In);
	/** Getting shot staggers wind-ups a little. */
	void OnHurt();
	/** 0..1 progress through the current timed state. */
	float Progress() const;
	/** How long a timed state lasts (0 for the untimed ones). */
	float StateTime(EState S) const;
	/** A joined phone's copy: shows the state the host's brain is in (its timer runs from the start of it). */
	void ShowState(EState S) { if (S != State) { State = S; Timer = StateTime(S); } }

	/** It walks up (Approach) until something alerts it, then runs for the rest of its life: it sees the player within
	 *  AlertSightRange, is hurt, or a shot / a hurt fellow is close (AEnemyBase::AlertAlongShot / AlertAround). */
	bool bAlerted = false;
	static constexpr float AlertSightRange = 7000.f;
	void Alert() { bAlerted = true; }

	/** Running at the player: everything except walking up unalerted (Approach) and Idle, attacks included. */
	bool IsRunning() const { return State != EState::Idle && (State != EState::Approach || bAlerted); }

	/** Ground speeds (cm/s): walking up unalerted vs. running at the player. */
	static constexpr float WalkSpeed = 340.f;
	static constexpr float ChaseSpeed = 770.f;
	float MoveSpeed() const { return IsRunning() ? ChaseSpeed : WalkSpeed; }
};
