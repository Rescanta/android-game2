#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Landmine.generated.h"

class ALakeWorld;
class USceneComponent;

/**
 * One of the landmines the player lays before a mission (special item LANDMINES, rules in MineRules): goes off when anybody
 * stands on it (enemy, ally, the player), when a shot, arrow or stone hits it, or another blast is right beside it, and kills
 * everybody near who isn't behind something solid. A red light blinks over the grass where it lies. It has no collision:
 * shots are checked against it as lines (ShotAlong), so nobody trips over it and it is in nobody's way.
 */
UCLASS()
class ANDROIDGAME2_API ALandmine : public AActor
{
	GENERATED_BODY()

public:
	ALandmine();

	/** A free place on the ground for a mine at Metres (the map's frame), or as close to it as there is one. False = none there
	 *  (the lake, a big stone, outside the map, where the player starts). */
	static bool FindSpot(const ALakeWorld& Lake, const FVector2D& Metres, FVector2D& OutMetres, FVector& OutWorld);
	static ALandmine* Lay(UWorld* World, const FVector& Where);
	/** A bullet, arrow or stone (ExtraCm thick) went From -> To, where it stopped: sets off the mines on its way. */
	static void ShotAlong(UWorld* World, const FVector& From, const FVector& To, float ExtraCm = 0.f);
	/** Another blast: the mines this close to it go off a moment later. */
	static void BlastNear(UWorld* World, const FVector& Center, float WithinCm);
	/** Those that haven't gone off yet. */
	static TArray<const ALandmine*> All(const UWorld* World);
	static void RemoveAll(UWorld* World);

	virtual void Tick(float DeltaSeconds) override;
	/** Goes off in the next frame, or after Seconds. */
	void SetOff(float Seconds = 0.f);

private:
	bool IsSteppedOn() const;
	void Explode();

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Light;
	float FuseLeft = -1.f; // < 0: nobody has set it off
	float Age = 0.f;
	bool bExploded = false;
};
