#pragma once

#include "CoreMinimal.h"

/**
 * The allied soldier (AAllySoldier): bought in the shop (HirePrice) for one level; keeps close to the player and shoots
 * the nearest enemy he can see. Not to be trusted: once he sees the player hit an enemy with a weapon that does more
 * damage than his rifle, he turns (FBetrayal). Plain C++, unit tested. Distances in metres.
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
	/** Shooting: enemies he can see within this range, one shot every FireInterval s, Damage each (headshots x2.5). */
	constexpr float RangeM = 45.f;
	constexpr float FireInterval = 0.45f;
	constexpr float Damage = 34.f;
	/** Only fires once turned to within this many degrees of the target. */
	constexpr float AimToleranceDeg = 20.f;
	/** Shop price for one level of his help (euros). */
	constexpr int32 HirePrice = 30000;
	/** The player's shots hurt him (no friendly-fire protection); this much health. */
	constexpr float MaxHealth = 600.f;
	/** A weapon "stronger than his" does more than his rifle's Damage per shot (per trigger pull: all pellets, or the blast). */
	inline bool IsStrongerWeapon(float ShotDamage) { return ShotDamage > Damage; }
	/** He notices the player's hits within this distance, if he can see the player. */
	constexpr float NoticeM = 90.f;
	/** Once turned: when the player has not looked at him for this long (s), he shoots the player dead. */
	constexpr float BetrayAfterUnwatched = 20.f;
	/** The player "looks at him" while he is within this many degrees of the middle of the view. */
	constexpr float WatchConeDeg = 35.f;

	/** Jealousy (plain C++, unit tested). */
	struct FBetrayal
	{
		bool bTurned = false;
		bool bFired = false;
		float Unwatched = 0.f;

		/** The player just hit an enemy with a weapon doing ShotDamage per shot; bSeesPlayer = he saw it. */
		void OnPlayerHit(float ShotDamage, bool bSeesPlayer)
		{
			if (!bTurned && bSeesPlayer && IsStrongerWeapon(ShotDamage))
			{
				bTurned = true;
				Unwatched = 0.f;
			}
		}
		/** True once, when he fires at the player (once he can see them: never through a wall). */
		bool Tick(float DeltaSeconds, bool bWatched, TFunctionRef<bool()> CanSee = [] { return true; })
		{
			if (!bTurned || bFired)
			{
				return false;
			}
			Unwatched = bWatched ? 0.f : Unwatched + DeltaSeconds;
			if (Unwatched >= BetrayAfterUnwatched && CanSee())
			{
				bFired = true;
				return true;
			}
			return false;
		}
	};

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
