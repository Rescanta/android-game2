#pragma once

#include "CoreMinimal.h"

/**
 * Behaviour of the spear creature as a plain state machine (unit tested):
 * approach -> throw the spear once the player is in range and visible -> draw the second spear from the back
 * -> chase and stab in melee (wind-up, stab, recover) for the rest of its life. The spear creature stands still while
 * it throws, draws and stabs; a brute walks on meanwhile, a runner runs on (AttackMoveSpeed). Distances in cm.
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
	/** The game's original, slow attacks, which one sees coming (user's wish: back to them). */
	float ThrowWindup = 0.75f;
	float DrawTime = 0.9f;
	float StabRange = 200.f;
	float StabWindup = 0.4f;
	float StabTime = 0.15f;
	float RecoverTime = 0.85f;
	/** How fast it goes on towards the player while it attacks (cm/s, 0 = it stands still). */
	float AttackMoveSpeed = 0.f;
	/** The runner: three times as many attacks, almost without warning, at a run. */
	void MakeQuick()
	{
		ThrowWindup = 0.1f;
		DrawTime = 0.45f;
		StabWindup = StabTime = 0.05f;
		RecoverTime = 0.37f;
		AttackMoveSpeed = ChaseSpeed;
	}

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

	/** Running at the player: everything except walking up unalerted (Approach), attacking slower than that, and Idle. */
	bool IsRunning() const { return MoveSpeed() >= ChaseSpeed; }
	/** Throwing, drawing the next spear or stabbing. */
	bool IsAttacking() const { return State != EState::Idle && State != EState::Approach && State != EState::Chase; }

	/** Ground speeds (cm/s) of the 1.8 m spear creature, walking up unalerted and running at the player: what its walk and
	 *  run clips really cover (CreatureAnimRules), so its feet don't slide. Its variants: VariantRules::SpeedFactor. */
	static constexpr float WalkSpeed = 300.f;
	static constexpr float ChaseSpeed = 650.f;
	float MoveSpeed() const { return IsAttacking() ? AttackMoveSpeed : State == EState::Chase || (State == EState::Approach && bAlerted) ? ChaseSpeed : WalkSpeed; }
};
