#pragma once

#include "CoreMinimal.h"

/**
 * The player's energy (plain C++, unit tested). The RUN button toggles running at RunSpeedFactor x the walk speed;
 * a full bar lasts RunSeconds of running (only while actually moving) or JumpsPerBar high jumps. Running stops by
 * itself when the bar is empty; with too little energy a jump is a low one (LowJumpFactor of the height) and costs
 * nothing. The bar refills when energy hasn't been used for RegenDelay seconds.
 */
struct ANDROIDGAME2_API FStamina
{
	static constexpr float RunSpeedFactor = 2.f;
	static constexpr float RunSeconds = 10.f;
	static constexpr int32 JumpsPerBar = 10;
	static constexpr float JumpCost = 1.f / JumpsPerBar;
	static constexpr float RegenDelay = 1.f;
	/** Seconds to refill an empty bar. */
	static constexpr float RegenSeconds = 12.f;
	/** Running can't be switched on below this (so it doesn't flicker on and off at an empty bar). */
	static constexpr float MinToStartRun = 0.1f;
	/** Jump height without energy, relative to a full (energy) jump. */
	static constexpr float LowJumpFactor = 0.5f;

	float Energy = 1.f;
	bool bRunning = false;
	float SinceUse = 100.f;

	/** RUN button pressed: on <-> off (on only with enough energy). */
	void ToggleRun()
	{
		bRunning = !bRunning && Energy >= MinToStartRun;
	}

	/** bMoving: running on the ground right now (only then does running cost energy). */
	void Tick(float DeltaSeconds, bool bMoving)
	{
		if (bRunning && bMoving)
		{
			Spend(DeltaSeconds / RunSeconds);
			if (Energy <= 0.f)
			{
				bRunning = false;
			}
		}
		else
		{
			SinceUse += DeltaSeconds;
			if (SinceUse >= RegenDelay)
			{
				Energy = FMath::Min(1.f, Energy + DeltaSeconds / RegenSeconds);
			}
		}
	}

	/** A jump starts: returns true for a high (energy) jump, which costs JumpCost; false for a low free one. */
	bool TryHighJump()
	{
		if (Energy < JumpCost - 1e-4f)
		{
			return false;
		}
		Spend(JumpCost);
		return true;
	}

	float SpeedFactor() const { return bRunning ? RunSpeedFactor : 1.f; }

private:
	void Spend(float Amount)
	{
		Energy = FMath::Max(0.f, Energy - Amount);
		SinceUse = 0.f;
	}
};
