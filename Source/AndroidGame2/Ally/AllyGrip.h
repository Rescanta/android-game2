#pragma once

#include "CoreMinimal.h"
#include "Enemy/HandGrip.h"

/**
 * How the two Meshy allies hold their weapons (HandGrip.h): handles on the game's own weapon models (their cm) and the
 * places they hold them at. Guns: right hand on the pistol grip, left hand under the fore-end.
 */
namespace AllyGrip
{
	// Pistol grips lean back: the thumb's side up and forward.
	const FHandle ShotgunGrip{ FVector(-6.f, 0.f, -4.5f), FVector(0.42f, 0.f, 0.91f), FVector(0.91f, 0.f, -0.42f), 2.2f };
	const FHandle ShotgunForeEnd{ FVector(12.f, 0.f, -0.2f), FVector(0.87f, -0.5f, 0.f), FVector(0.5f, 0.87f, 0.f), 2.3f };
	const FHandle MachineGunGrip{ FVector(-6.2f, 0.f, -5.2f), FVector(0.37f, 0.f, 0.93f), FVector(0.93f, 0.f, -0.37f), 2.f };
	const FHandle MachineGunForeEnd{ FVector(20.f, 0.f, -0.4f), FVector(0.87f, -0.5f, 0.f), FVector(0.5f, 0.87f, 0.f), 2.4f };
	// Knife and axe: the thumb's side towards the blade, the edge where the knuckles point.
	const FHandle Knife{ FVector(4.f, 0.f, 0.f), FVector::ForwardVector, FVector::DownVector, 1.4f };
	const FHandle Axe{ FVector(13.f, 0.f, 0.f), FVector::ForwardVector, FVector::UpVector, 2.f };
	const FHandle AxeLeft{ FVector(-6.f, 0.f, 0.f), FVector::ForwardVector, FVector::UpVector, 2.f };

	constexpr float ShotgunScale = 1.3f;
	/** (2.15 until Dec 2026: 1.65 m long, no hand could close round its grip) */
	constexpr float MachineGunScale = 1.35f;
	constexpr float KnifeScale = 1.3f;

	/** One way to hold a two-handed weapon: where its origin is from the right shoulder (cm) and where it points, both in the actor's frame. */
	struct FPose
	{
		FVector Offset = FVector::ZeroVector;
		FQuat Aim = FQuat::Identity;
		/** 0..1: it turns with the chest. */
		float Follow = 0.f;
		/** Where the right elbow points. */
		FVector Elbow = FVector(-0.4f, 0.7f, -0.9f);

		static FPose Mix(const FPose& A, const FPose& B, float Alpha)
		{
			return { FMath::Lerp(A.Offset, B.Offset, Alpha), FQuat::Slerp(A.Aim, B.Aim, Alpha), FMath::Lerp(A.Follow, B.Follow, Alpha), FMath::Lerp(A.Elbow, B.Elbow, Alpha) };
		}
		void Put(FWeaponHold& Hold, float Weight) const
		{
			Hold.Reach = Weight;
			Hold.Offset = Offset;
			Hold.Aim = Aim;
			Hold.Follow = Follow;
			Hold.MainFist = Hold.OtherFist = 1.f;
			Hold.OtherReach = 1.f;
			Hold.MaxBendDeg = 92.f;
			Hold.MainElbow = Elbow;
		}
	};
	/** The axe before his right shoulder, in both hands, its edge forward. */
	inline const FPose AxeReady{ FVector(34.f, -6.f, -36.f), FRotator(56.f, 26.f, 215.f).Quaternion(), 0.5f };
	/** At the shoulder: the butt stays in the hollow of the shoulder, the gun turns up and down round it. */
	inline FPose Shouldered(const FVector& ButtToOrigin, float PitchDeg)
	{
		const FQuat Aim = FRotator(PitchDeg, 0.f, 0.f).Quaternion();
		return { FVector(7.f, -1.f, -2.f) + Aim.RotateVector(ButtToOrigin), Aim, 0.f, FVector(-0.2f, 1.f, -0.3f) }; // (the elbow out)
	}
}
