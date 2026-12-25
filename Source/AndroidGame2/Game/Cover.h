#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * Nobody is hurt through something solid (a house wall, a floor, a wall-gun wall, a rock, a tree trunk): the one test
 * every kind of attack uses. Only the world is cover: creatures, the player and the allies never are. The invisible
 * walls round the maps are none either (shots and claws pass them).
 */
namespace Cover
{
	/** Something solid stands between the two points. */
	bool IsBlocked(const UWorld* World, const FVector& From, const FVector& To, const AActor* Ignore = nullptr);
	/** A melee hit (stab, club, axe, claws, bite, kick) gets from Attacker to Victim: at the victim's own height, so a giant
	 *  doesn't hit down over a wall and nobody hits up over one; a low stone that the upper body clears doesn't stop it. */
	bool CanReach(const AActor* Attacker, const AActor* Victim);
	/** Where a shot or a missile really starts: Start (a muzzle, a hand in front of the body), or right before whatever solid is
	 *  between that and the shooter's body, so a gun poking through a wall doesn't shoot behind it. */
	FVector ClearStart(const AActor* Shooter, const FVector& Start, float RadiusCm = 0.f);
	/** A blast at Center gets to any part of Victim's body (from a little above the ground it lies on too: the ground is bumpy). */
	bool BlastReaches(const UWorld* World, const FVector& Center, const AActor* Victim);
}
