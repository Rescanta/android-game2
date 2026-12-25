#pragma once

#include "CoreMinimal.h"
#include "Player/Weapons.h"

class AActor;

/** A weapon's side view as flat shapes for the HUD: the same silhouette as on the signs over the weapons on the ground,
 *  made from the same model (no pictures to keep up to date). */
struct ANDROIDGAME2_API FWeaponPictogram
{
	/** Convex outlines, X right (muzzle), Y down, centred on 0; the longer side of it all is 1. */
	TArray<TArray<FVector2D>> Shapes;
	FVector2D Size = FVector2D::ZeroVector;

	/** Builds the model for a moment under Owner to read its parts. */
	static FWeaponPictogram Make(AActor* Owner, EWeapon Weapon);
	/** The convex outline round these points. */
	static TArray<FVector2D> Hull(TArray<FVector2D> Points);
};
