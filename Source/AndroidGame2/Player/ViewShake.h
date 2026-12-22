#pragma once

#include "CoreMinimal.h"

/**
 * A small shake of the player's view (a giant beating on the castle gate). Plain C++, unit tested. Only what is seen
 * moves: aiming, shots and the controls stay exactly where they were.
 */
struct FViewShake
{
	/** At full strength: how far it tilts (degrees) and bounces (cm). */
	static constexpr float MaxDegrees = 2.2f;
	static constexpr float MaxCm = 6.f;
	/** Strength lost per second (a full shake is over in ~1.1 s, a blow on the gate in ~0.5 s). */
	static constexpr float DecayPerSecond = 0.9f;

	float Strength = 0.f; // 0..1
	float Time = 0.f;

	/** A new jolt; a weaker one never cuts a stronger one short, and jolts don't pile up. */
	void Add(float InStrength) { Strength = FMath::Max(Strength, FMath::Clamp(InStrength, 0.f, 1.f)); }

	void Tick(float DeltaSeconds)
	{
		Strength = FMath::Max(0.f, Strength - DecayPerSecond * DeltaSeconds);
		Time = Strength > 0.f ? Time + DeltaSeconds : 0.f;
	}

	bool IsActive() const { return Strength > 0.f; }

	/** Quick uneven wobble (sines that never line up); fades out smoothly. */
	FRotator Rotation() const
	{
		const float A = MaxDegrees * Strength;
		return FRotator(A * (0.6f * FMath::Sin(Time * 61.f) + 0.4f * FMath::Sin(Time * 97.f + 1.3f)),
			A * 0.6f * FMath::Sin(Time * 73.f + 0.7f), A * 0.7f * FMath::Sin(Time * 53.f + 2.1f));
	}
	float HeightCm() const { return -MaxCm * Strength * FMath::Cos(Time * 47.f); }
};
