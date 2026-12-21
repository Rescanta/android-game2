#pragma once

#include "CoreMinimal.h"

/**
 * Plain-C++ serpentine locomotion and twist-free spine solver for ASnakeEnemy (especially the 16 m golden anaconda).
 * Unit-tested without a rendering device in Tests/MeshyEnemyTests.cpp.
 *
 * Distances in cm, angles in degrees, normalized body parameter T in [0, 1] (0 = nose tip, 1 = tail tip).
 */
namespace SnakeMotion
{
	/** Smooth envelope for lateral S-undulation: 0 at the nose (head stays aimed at prey), ramps up smoothly across
	 *  the neck, full sweep across the muscular mid-body, gentle taper at the tail tip. */
	inline float LateralEnvelope(float T)
	{
		const float HeadRamp = FMath::SmoothStep(0.02f, 0.20f, T);
		const float TailTaper = 1.f - 0.55f * FMath::SmoothStep(0.78f, 1.0f, T);
		return HeadRamp * TailTaper;
	}

	/** Lateral S-wave displacement (cm) perpendicular to the spine at normalized position T along a snake of LengthCm.
	 *  Phase advances continuously (radians) so waves travel gracefully from neck to tail.
	 *  Activity in [0, 1]: 1 = full slither, ~0.55 = living coil/idle sway, 0 = dead. */
	inline float LateralWaveCm(float T, float LengthCm, float PhaseRad, float Activity = 1.f)
	{
		// ~2.0 broad, majestic S-waves along the body; amplitude ~6.2% of body length (~100 cm each side for a 16 m
		// anaconda) so curvature radius stays > 3x body radius (zero inner-bend pinching).
		constexpr float WavesAlongBody = 2.0f;
		const float Amp = LengthCm * 0.062f * FMath::Clamp(Activity, 0.f, 1.3f);
		return Amp * LateralEnvelope(T) * FMath::Sin(T * WavesAlongBody * UE_TWO_PI - PhaseRad);
	}

	/** Vertical neck/head lift (cm above ground) at normalized body position T:
	 *  - ProwlLiftCm: head glides slightly above the grass while hunting (~42 cm for 16 m anaconda).
	 *  - StrikeLiftCm: dramatic reared S-arch during Coil/Lunge (up to ~175 cm for 16 m anaconda).
	 *  Lift peaks at the head/upper neck and tapers smoothly into the grounded body over the front ~28% of length. */
	inline float NeckLiftCm(float T, float ProwlLiftCm, float StrikeLiftCm, float BreathPhaseRad)
	{
		const float ProwlCurve = 1.f - FMath::SmoothStep(0.0f, 0.18f, T);
		const float StrikeCurve = 1.f - FMath::SmoothStep(0.0f, 0.30f, T);
		// Subtle vertical undulation / breathing in the prowling neck so it feels alive.
		const float Breath = FMath::Sin(BreathPhaseRad - T * 4.f) * (ProwlLiftCm * 0.14f) * ProwlCurve;
		return ProwlLiftCm * ProwlCurve + StrikeLiftCm * StrikeCurve + Breath;
	}

	/** Build a twist-free, up-stabilized bone orientation (in actor space) for a spine segment whose bind pose points
	 *  along -X (nose -> tail) with +Z up, and whose posed direction from bone i to bone i+1 is BackDir (unit).
	 *  Never flips or accumulates roll even on 180-degree U-turns.
	 *  RollDeg: optional banking into curves or death roll-over (degrees around the forward axis). */
	inline FQuat SegmentOrientation(const FVector& BackDir, float RollDeg = 0.f)
	{
		const FVector Forward = (-BackDir).GetSafeNormal();
		if (Forward.IsNearlyZero())
		{
			return FQuat::Identity;
		}
		// Pick a stable up reference (actor +Z unless nearly vertical, e.g. hanging straight down from a flyer).
		const FVector RefUp = FMath::Abs(Forward.Z) < 0.96f ? FVector::UpVector : FVector::RightVector;
		FQuat Q = FRotationMatrix::MakeFromXZ(Forward, RefUp).ToQuat();
		if (!FMath::IsNearlyZero(RollDeg))
		{
			Q = Q * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(RollDeg));
		}
		return Q.GetNormalized();
	}

	/** Given posed spine points Points[0..N-1] (in actor space, head to tail), compute the per-bone relative
	 *  actor-frame rotations OutDelta[0..N-1] for UCreatureAnimInstance::SetRotation (so cumulative product equals
	 *  each segment's up-stabilized orientation). DeathRoll01 in [0, 1] rolls the body onto its side when dead. */
	inline void SolveBoneRotations(const TArrayView<const FVector>& Points, TArray<FQuat>& OutDelta, float DeathRoll01 = 0.f)
	{
		const int32 N = Points.Num();
		OutDelta.SetNum(N);
		if (N == 0)
		{
			return;
		}
		FQuat Before = FQuat::Identity;
		FVector LastDir = -FVector::ForwardVector;
		for (int32 i = 0; i < N; ++i)
		{
			FVector Dir = (i + 1 < N) ? (Points[i + 1] - Points[i]).GetSafeNormal() : LastDir;
			if (Dir.IsNearlyZero())
			{
				Dir = LastDir;
			}
			// Subtle natural bank into horizontal curves (when alive) + smooth roll-over on death.
			float BankDeg = 0.f;
			if (DeathRoll01 <= 0.01f && i > 0 && i + 1 < N)
			{
				const FVector Prev2D = FVector(LastDir.X, LastDir.Y, 0.f).GetSafeNormal();
				const FVector Cur2D = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
				const float CrossZ = FVector::CrossProduct(Prev2D, Cur2D).Z;
				BankDeg = FMath::Clamp(CrossZ * 28.f, -12.f, 12.f);
			}
			const float T = N > 1 ? float(i) / float(N - 1) : 0.f;
			const float RollDeg = BankDeg + DeathRoll01 * 82.f * (1.f - 0.3f * T);
			LastDir = Dir;
			const FQuat Want = SegmentOrientation(Dir, RollDeg);
			OutDelta[i] = (Before.Inverse() * Want).GetNormalized();
			Before = Want;
		}
	}
}
