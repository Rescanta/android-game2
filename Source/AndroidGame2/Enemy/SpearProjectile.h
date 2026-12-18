#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpearProjectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;

/** A thrown spear: flies in an arc, hurts the player on impact, then sticks where it landed for a while. */
UCLASS()
class ANDROIDGAME2_API ASpearProjectile : public AActor
{
	GENERATED_BODY()

public:
	ASpearProjectile();

	void Launch(const FVector& Velocity, AActor* Thrower);

	UPROPERTY(EditAnywhere, Category = "Spear")
	float Damage = 30.f;

	/** Spear meshes on any actor: shaft along local +X, tip at +X. Used by the creature too. */
	/** bThrown: the flying spear glows with black bands so it can be seen in the air. */
	static void BuildSpearMesh(AActor* Owner, USceneComponent* Parent, const FVector& Offset, bool bAlongX, bool bThrown = false);

private:
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Movement;

	bool bHasHit = false;
};
