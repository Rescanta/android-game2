#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/Weapons.h"
#include "WeaponPickup.generated.h"

class USceneComponent;
class UStaticMeshComponent;

/**
 * A weapon lying on the ground (the rifle near the spawn point). Walking up to it shows a big TAKE button;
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
	/** A special item left here keeps the ammo it had (or a one-a-day shot could be had again and again). */
	void LeaveWithAmmo(const FRifleState& State) { LeftAmmo = State; }
	const TOptional<FRifleState>& GetLeftAmmo() const { return LeftAmmo; }

	/** Bullets it comes with; 0 = the usual (one magazine for the guns sold by the magazine). */
	void SetBullets(int32 InBullets) { Bullets = InBullets; }
	int32 GetBullets() const { return Bullets; }
	/** One of the Lake's two free guns, not taken yet (PickupRules::StartGuns; only these come with a set number of bullets). */
	bool IsStartGun() const { return Bullets > 0; }

	/** Nearest pick-up within PickupRules::TakeRadius of Location, if any. */
	static AWeaponPickup* FindInReach(const UWorld* World, const FVector& Location);

private:
	void Rebuild();
	void BuildPictogram(const struct FWeaponModelKit& Kit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	/** Holds the model; lies on its side and slowly turns, so it's easy to spot. */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> ModelRoot;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Disc;

	/** Light shining up from the spot (1 m across, 1.5 m tall) so it can be found, near or far: thin glowing rays
	 *  round a brighter centre beam. */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Beacon;

	/** Round sign on top of the beam with a black pictogram (silhouette) of the item; faces the player, grows with
	 *  distance (PickupRules::SignScale). */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Sign;

	/** The pictogram under Sign (rebuilt when the item changes). */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Pictogram;

	EWeapon Weapon = EWeapon::Sniper;
	TOptional<FRifleState> LeftAmmo;
	int32 Bullets = 0;
	float Age = 0.f;
};
