#pragma once

#include "CoreMinimal.h"

/**
 * The allied soldier (AAllySoldier, from day 3 on, SpawnRules::AllyOn): keeps close to the player and shoots the
 * nearest enemy he can see. Plain C++, unit tested. Distances in metres.
 */
namespace AllyRules
{
	/** He sets off after the player beyond this distance and stops again inside StopM. */
	constexpr float FollowM = 6.f;
	constexpr float StopM = 3.5f;
	/** Walks like the player; runs (2x) when far behind. */
	constexpr float WalkCmS = 770.f;
	constexpr float RunCmS = 1540.f;
	constexpr float RunBeyondM = 14.f;
	/** Left this far behind (or fallen in the lake) he catches up in one jump, to a spot next to the player. */
	constexpr float CatchUpM = 60.f;
	/** Shooting: enemies he can see within this range, one shot every FireInterval s, Damage each (headshots x2). */
	constexpr float RangeM = 45.f;
	constexpr float FireInterval = 0.45f;
	constexpr float Damage = 34.f;
	/** Only fires once turned to within this many degrees of the target. */
	constexpr float AimToleranceDeg = 20.f;

	/** Where he wants to stand: 2.5 m behind and 2.5 m to the right of the player. */
	inline FVector2D FollowSpot(const FVector2D& PlayerXY, const FVector2D& PlayerForward)
	{
		const FVector2D F = PlayerForward.GetSafeNormal();
		const FVector2D R(-F.Y, F.X);
		return PlayerXY - F * 2.5f + R * 2.5f;
	}

	/** Moving or standing, with a gap so he doesn't start and stop every frame. */
	inline bool KeepsMoving(bool bMoving, float DistToSpotM)
	{
		return bMoving ? DistToSpotM > StopM : DistToSpotM > FollowM;
	}

	inline float Speed(float DistToSpotM)
	{
		return DistToSpotM > RunBeyondM ? RunCmS : WalkCmS;
	}

	inline bool ShouldCatchUp(float DistToPlayerM, bool bInWater)
	{
		return DistToPlayerM > CatchUpM || bInWater;
	}

	struct FTarget
	{
		float DistM = 0.f;
		bool bVisible = false;
	};
	/**
	 * Which enemy to shoot (index, INDEX_NONE for none): the nearest visible one in range. The current one is kept
	 * unless another is clearly (5 m) nearer, so he doesn't flick between two.
	 */
	inline int32 PickTarget(const TArray<FTarget>& Targets, int32 Current)
	{
		int32 Best = INDEX_NONE;
		for (int32 i = 0; i < Targets.Num(); ++i)
		{
			const FTarget& T = Targets[i];
			if (T.bVisible && T.DistM <= RangeM && (Best == INDEX_NONE || T.DistM < Targets[Best].DistM))
			{
				Best = i;
			}
		}
		if (Targets.IsValidIndex(Current) && Best != INDEX_NONE && Best != Current)
		{
			const FTarget& C = Targets[Current];
			if (C.bVisible && C.DistM <= RangeM && C.DistM < Targets[Best].DistM + 5.f)
			{
				return Current;
			}
		}
		return Best;
	}
}
