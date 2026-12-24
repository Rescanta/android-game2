#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpearProjectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;

/**
 * A thrown spear (or an archer's arrow): flies in an arc, hurts the player on impact, then sticks where it
 * landed for a while.
 */
UCLASS()
class ANDROIDGAME2_API ASpearProjectile : public AActor
{
	GENERATED_BODY()

public:
	ASpearProjectile();

	/** bArrow: a lighter, faster arrow (ArrowDamage) instead of a spear. */
	void Launch(const FVector& Velocity, AActor* Thrower, bool bArrow = false);

	/** Lake day 12's "Giant with bow": a 3x bigger arrow that kills the player with one hit, shakes the ground where it
	 *  lands near them and stays there for 30 s (BowGiantRules). */
	void LaunchGiantArrow(const FVector& Velocity, AActor* Thrower);
	/** It flies past the shooter's own side (enemies as confused / clear-headed as it is). */
	void IgnoreFriends(const AActor* Thrower);
	bool IsGiantArrow() const { return bGiantArrow; }
	bool HasLanded() const { return bHasHit; }

	UPROPERTY(EditAnywhere, Category = "Spear")
	float Damage = 30.f;

	static constexpr float ArrowDamage = 14.f;
	/** Arrow length (cm): nock at 0, tip at +ArrowLength. */
	static constexpr float ArrowLength = 78.f;

	/** Spear meshes on any actor: shaft along local +X, tip at +X. Used by the creature too. */
	/** bThrown: the flying spear glows with black bands so it can be seen in the air. */
	static void BuildSpearMesh(AActor* Owner, USceneComponent* Parent, const FVector& Offset, bool bAlongX, bool bThrown = false);
	/** Arrow along local +X (bAlongX) or +Z: nock at Offset, tip ArrowLength further. bFlying: glowing shaft. */
	static void BuildArrowMesh(AActor* Owner, USceneComponent* Parent, const FVector& Offset, bool bAlongX, bool bFlying);

private:
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	bool bHasHit = false;
	bool bGiantArrow = false;
	void LandGiantArrow(AActor* OtherActor, const FHitResult& Hit);
};
