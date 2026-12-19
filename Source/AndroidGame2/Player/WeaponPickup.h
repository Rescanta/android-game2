#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/Weapons.h"
#include "WeaponPickup.generated.h"

class USceneComponent;
class UStaticMeshComponent;

/**
 * A weapon lying on the ground (the sniper rifle near the spawn point). Walking up to it shows a big TAKE button;
 * taking it swaps it with the weapon in hand, which is left lying here instead.
 */
UCLASS()
class ANDROIDGAME2_API AWeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	AWeaponPickup();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	EWeapon GetWeapon() const { return Weapon; }
	/** Show a different weapon lying here (rebuilds the model). */
	void SetWeapon(EWeapon InWeapon);

	/** Nearest pick-up within PickupRules::TakeRadius of Location, if any. */
	static AWeaponPickup* FindInReach(const UWorld* World, const FVector& Location);

private:
	void Rebuild();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	/** Holds the model; lies on its side and slowly turns, so it's easy to spot. */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> ModelRoot;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Disc;

	/** Light shining up from the spot (1 m across, 1.5 m tall) so it can be found from afar: thin glowing rays round
	 *  a brighter centre beam. Shown while the player is further than PickupRules::BeaconDistance away. */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Beacon;

	EWeapon Weapon = EWeapon::Sniper;
	float Age = 0.f;
};
