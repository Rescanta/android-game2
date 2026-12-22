#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GiantStone.generated.h"

class UStaticMeshComponent;

/**
 * A big stone thrown by a hurt giant (FGiantStoneThrow): flies on a ballistic arc, hurts the player (or an ally) it
 * hits, and where it lands it stays as a solid stone that a giant can pick up again (ALakeWorld::AddBigStone).
 */
UCLASS()
class ANDROIDGAME2_API AGiantStone : public AActor
{
	GENERATED_BODY()

public:
	AGiantStone();

	/** bCrumbles: a rock ripped out of the ground, breaks to dust where it lands instead of lying there for good.
	 *  Mesh / world transform of the stone that was picked up; Velocity in cm/s. */
	void Launch(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& From, const FVector& Velocity, AActor* Thrower, float Damage, bool bCrumbles = false);
	virtual void Tick(float DeltaSeconds) override;
	bool IsFlying() const { return bFlying; }
	float GetRadius() const { return Radius; }

private:
	void Land(const FVector& Where);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	TWeakObjectPtr<AActor> Thrower;
	FVector Velocity = FVector::ZeroVector;
	FRotator Spin = FRotator::ZeroRotator;
	float Damage = 0.f;
	float Radius = 50.f;
	float Age = 0.f;
	bool bFlying = false;
	bool bHasHurt = false;
	bool bCrumbles = false;
};
