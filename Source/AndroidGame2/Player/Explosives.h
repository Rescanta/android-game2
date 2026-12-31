#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/Weapons.h"
#include "Explosives.generated.h"

class AController;
class USceneComponent;

/** Pure flight rules of thrown / fired explosives (unit tested). */
namespace ExplosiveRules
{
	constexpr float Gravity = 980.f;
	/** Rockets that hit nothing go off after this long. */
	constexpr float RocketLife = 8.f;
	/** Bounce: velocity kept along the surface / straight off it. */
	constexpr float BounceKeep = 0.45f;
	/** Launch velocity for a throw along Aim: a bit of lift so it arcs. Rockets fly dead straight. */
	ANDROIDGAME2_API FVector LaunchVelocity(EWeapon Kind, const FVector& Aim);
	/** Velocity after bouncing off a surface with normal N. */
	ANDROIDGAME2_API FVector Bounce(const FVector& Velocity, const FVector& N);
	/** Slower than this into a surface it doesn't bounce any more but slides / rolls along it (cm/s). */
	constexpr float BounceMinSpeed = 90.f;
	/** Rolling: slowed down by this share of its weight on the surface. */
	constexpr float Friction = 0.6f;
	/** It lies still only on ground this flat (the normal's Z), and only when this slow. */
	constexpr float RestNormalZ = 0.7f;
	constexpr float RestSpeed = 40.f;
	/** Velocity after touching a surface: a bounce, or a slide along it, which goes on speeding up on anything steep. */
	ANDROIDGAME2_API FVector Touch(const FVector& Velocity, const FVector& N, float DeltaSeconds);
	inline bool CanRest(const FVector& Velocity, const FVector& N) { return N.Z >= RestNormalZ && Velocity.SizeSquared() < RestSpeed * RestSpeed; }
	/** Damage at Distance from the centre of a blast: full in the inner half, falling to 40% at the edge. */
	ANDROIDGAME2_API float DamageAt(float Damage, float Radius, float Distance);
	/** The player's own bomb: from SelfDamageMax right at the body down to SelfDamageMin at SelfRadiusFactor of the blast's
	 *  radius (rocket 2.5 m, grenade 3 m, dynamite 4.5 m, C4 8.4 m), nothing past that. Upgrades don't raise it, and one
	 *  alone never kills a player with full health (240). */
	constexpr float SelfRadiusFactor = 0.6f;
	constexpr float SelfDamageMax = 200.f;
	constexpr float SelfDamageMin = 30.f;
	ANDROIDGAME2_API float SelfDamageAt(float BlastRadius, float Distance);
	/** A rocket brings down a wall-gun wall it hits, or goes off this close to. */
	constexpr float RocketWallReachCm = 150.f;
}

/**
 * A rocket in flight, or a thrown grenade / long grenade / dynamite / C4 charge. Flies under its own simple physics
 * (sweeps, bounces, sinks in the lake), then explodes: on impact (rocket), when its fuse burns down (grenades,
 * dynamite), or when DETONATE is pressed (C4, which sticks where it lands, even on a creature).
 */
UCLASS()
class ANDROIDGAME2_API AExplosive : public AActor
{
	GENERATED_BODY()

public:
	AExplosive();

	static AExplosive* Launch(UWorld* World, EWeapon Kind, const FVector& From, const FVector& Velocity, float Damage, AActor* Thrower);
	/** Sets off every C4 charge in the world (one after another, quickly). Returns how many. */
	static int32 DetonateAll(UWorld* World);
	static int32 CountC4(const UWorld* World);
	/** A blast: hurts every creature within Radius (and the player who set it off, when
	 *  too close: AFPSCharacter::HurtByOwnBlast), throws dirt and fire, booms. bBarrel: a red barrel's, with its own damage
	 *  over the distance (BarrelRules::DamageAt) and a far bigger fire. */
	static void Blast(UWorld* World, const FVector& Center, float Radius, float Damage, AActor* Causer, AController* Instigator, bool bBarrel = false);

	virtual void Tick(float DeltaSeconds) override;
	/** Multiplayer, not the host: only the picture of a bomb the host has thrown. It flies the same way but its bang (and
	 *  the damage) is the host's (AFPSCharacter::MulticastBlast). */
	void MakePicture() { bPicture = true; }
	/** The look and sound of a blast, no damage. */
	static void BlastEffects(UWorld* World, const FVector& Center, float Radius, bool bBarrel = false);
	EWeapon GetKind() const { return Kind; }
	bool IsResting() const { return bResting; }

private:
	void Build();
	void Explode();
	void Rest(const FHitResult& Hit);
	/** Is what it lies on / sticks to still there? (a creature walks off, a wall crumbles, a tree is felled) */
	bool IsHeld() const;
	/** One frame of flight: falls, bounces, rolls. */
	void Fly(float DeltaSeconds);

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Model;
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Thrower;

	EWeapon Kind = EWeapon::Grenade;
	FVector Velocity = FVector::ZeroVector;
	float Damage = 0.f;
	float Radius = 0.f;
	float Fuse = 0.f;      // seconds left (< 0: waits for DETONATE)
	float Age = 0.f;
	float DetonateDelay = -1.f;
	float SmokeTime = 0.f;
	bool bResting = false;
	bool bStuckToActor = false;                    // C4 on something that moves (attached to it)
	FVector RestNormal = FVector::UpVector;        // of the surface it lies on
	bool bExploded = false;
	bool bPicture = false;
	FRotator Spin = FRotator::ZeroRotator;
};
