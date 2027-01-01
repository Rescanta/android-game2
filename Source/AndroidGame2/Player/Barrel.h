#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Barrel.generated.h"

class UStaticMeshComponent;

/**
 * A red barrel put down by the player (the special item BARRELS; BarrelRules): it stands there, solid, until anything hits it:
 * a bullet of anybody's, a stab, an arrow or spear, a thrown rock, a club or axe, fire, another blast near by, or an enemy that
 * can't get past it. Then it blows up (AExplosive::Blast, as the player's own bomb). No cover for anybody (WorldDynamic).
 */
UCLASS()
class ANDROIDGAME2_API ABarrel : public AActor
{
	GENERATED_BODY()

public:
	ABarrel();

	/** Stands one with its foot at Base (it drops the last few centimetres). By: whose it is. */
	static ABarrel* Place(UWorld* World, const FVector& Base, float Yaw, float Damage, AActor* By);
	/** Where a barrel would stand if By put one down now, looking along Aim from Eye: on the floor where they look, at most
	 *  BarrelRules::FarCm away, nearer if there is no room. False: nowhere (a wall, water, a drop). */
	static bool FindSpot(const AActor* By, const FVector& Eye, const FVector& Aim, FVector& OutBase);

	/** Something hit it: it goes off after Delay seconds (at once = in its next tick, never inside the caller's loop). */
	void Strike(float Delay = 0.f);
	/** Hits every barrel for which Where is true. Returns how many. */
	static int32 StrikeWhere(const UWorld* World, TFunctionRef<bool(const ABarrel&)> Where, float Delay = 0.f);
	/** Hits every barrel that something RadiusCm thick touches on its way From -> To. */
	static int32 StrikeAlong(const UWorld* World, const FVector& From, const FVector& To, float RadiusCm);
	/** A blast: the barrels close by (BarrelRules::Chain*) go off too, one after another. */
	static int32 BlastNear(const UWorld* World, const FVector& Center, float BlastRadius);
	static int32 Count(const UWorld* World);
	/** Is Where true for one of them? */
	static bool Any(const UWorld* World, TFunctionRef<bool(const ABarrel&)> Where);
	/** Takes all of them away without a bang (a new mission), or only those that were about to go off. */
	static void RemoveAll(UWorld* World, bool bOnlyStruck = false);
	/** Those that stand there unhurt, for the save and Place: the foot of each (X, Y, Z) and its damage (W). */
	static TArray<FVector4> Standing(const UWorld* World);

	/** The middle of the barrel. */
	FVector GetMiddle() const;
	bool IsStruck() const { return Fuse >= 0.f; }
	bool IsStanding() const { return bStanding; }

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

private:
	void Explode();
	/** One frame of falling, or a look now and then whether the floor is still there. */
	void Settle(float DeltaSeconds);

	/** Invisible cylinder that shots and bodies meet (the root: its middle is the barrel's). */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Look;

	float Damage = 0.f;
	float Fuse = -1.f; // seconds to the bang; < 0: nobody has hit it
	float FallSpeed = 0.f;
	float NextLook = 0.f;
	bool bStanding = false;
	bool bExploded = false;
};
