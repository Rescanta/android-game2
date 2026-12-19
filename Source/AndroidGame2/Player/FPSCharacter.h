#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Player/Weapons.h"
#include "Player/Stamina.h"
#include "FPSCharacter.generated.h"

class UCameraComponent;
class USceneComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class AWeaponPickup;
class AShotEffects;

/** The player: first-person camera, 4 weapons (pistol, shock gun, shotgun, knife), health, walking and swimming. */
UCLASS()
class ANDROIDGAME2_API AFPSCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AFPSCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void Move(const FVector2D& Input);
	void Look(const FVector2D& DegreesYawPitch);
	void StartJump();
	void StopJump();
	/** RUN button: toggles running at FStamina::RunSpeedFactor x the walk speed while there is energy. */
	void ToggleRun() { Stamina.ToggleRun(); }
	bool IsRunning() const { return Stamina.bRunning; }
	const FStamina& GetStamina() const { return Stamina; }
	void SetFiring(bool bInFiring) { bWantsFire = bInFiring; }
	void Reload() { Arsenal.State().StartReload(); }
	void SwitchWeapon();
	void SelectSlot(int32 Slot);
	/** Aim down the sights (zoom; the sniper looks through its scope). Ignored for the knife. */
	void SetAiming(bool bAim);
	void ToggleAim() { SetAiming(!bAiming); }
	bool IsAiming() const { return bAiming; }
	/** Looking through the sniper scope right now (HUD draws the scope, the gun model is hidden). */
	bool IsScoped() const;
	/** A weapon on the ground close enough to take (HUD shows the TAKE button), or null. */
	AWeaponPickup* GetPickupInReach() const;
	/** Take the weapon in reach: it replaces the one in hand, which is left on the ground. */
	bool TakePickup();
	/** Screenshot tool (-lakeshots): take Weapon in hand and fire it once right now. */
	void FireForShots(EWeapon Weapon);

	/** Top walking speed (cm/s): as fast as the spear creature runs (FCreatureBrain::ChaseSpeed). */
	static constexpr float WalkSpeed = 770.f;
	/** Jump speed of a high (energy) jump: twice the old 470 cm/s jump's height (height ~ speed squared). */
	static constexpr float HighJumpSpeed = 665.f;

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	bool IsDead() const { return Health <= 0.f; }
	bool IsSwimming() const { return bSwimming; }
	/** Ammo state of the weapon in hand. */
	const FRifleState& GetRifle() const { return Arsenal.State(); }
	const FArsenal& GetArsenal() const { return Arsenal; }
	/** 0..1, fades after being hit (HUD red flash). */
	float GetHurtFlash() const { return HurtFlash; }
	/** 0..1, fades after a shot hits an enemy (HUD hit marker). */
	float GetHitMarker() const { return HitMarker; }

	UPROPERTY(EditAnywhere, Category = "Player")
	float MaxHealth = 240.f;

protected:
	virtual void BeginPlay() override;

private:
	void FireShot();
	void FireTraces(const FWeaponSpec& Spec);
	void FireShock(const FWeaponSpec& Spec);
	void FireBlast(const FWeaponSpec& Spec);
	void FireWall(const FWeaponSpec& Spec);
	/** Muzzle fire for this many seconds, Size x the pistol's (bigger guns, bigger flames). */
	void StartMuzzleFire(float Seconds, float Size);
	void UpdateMuzzleFire(float DeltaSeconds);
	AShotEffects* Effects();
	void UpdateFootsteps(float DeltaSeconds);
	void PlayFootstep();
	/** Bolts use the blue lightning or the red blaster beam material. */
	void SetBoltStyle(bool bRed);
	bool DealPointDamage(const FHitResult& Hit, float Damage, const FVector& Dir);
	void UpdateSwimming(float DeltaSeconds);
	void BuildViewModel();
	void OnWeaponChanged();
	void ShowWeapon();
	FVector MuzzleWorld() const;
	void UpdateBolts(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> GunRoot;

	/** Muzzle fire: a bright core, a long forward flame and side petals (all under one root at the muzzle). */
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> FireRoot;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> FireParts;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FireCoreMat;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> FireOuterMat;

	float StepDistance = 0.f;
	bool bWasOnGround = true;

	/** One root per weapon kind (EWeapon) under GunRoot; only the one in hand is visible. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneComponent>> WeaponRoots;

	/** Pool of thin glowing boxes (world space) that draw the shock gun's lightning. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BoltSegments;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BlueBoltMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> RedBoltMat;

	/** Red fireball where a blaster shot lands. */
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ImpactFlash;

	FArsenal Arsenal;
	FStamina Stamina;
	bool bRedBolts = false;
	float ImpactTime = 0.f;
	/** Shock bolts: end points in world space (they start at the muzzle); re-jagged every frame while shown. */
	TArray<FVector> BoltEnds;
	float BoltTime = 0.f;
	float KnifeSwing = 0.f;
	float SwitchDip = 0.f;
	bool bAiming = false;
	float AimBlend = 0.f;
	TWeakObjectPtr<AWeaponPickup> NearbyPickup;
	float Health = 240.f;
	bool bWantsFire = false;
	bool bSwimming = false;
	float Recoil = 0.f;
	float FlashTime = 0.f;
	float FlashDuration = 0.1f;
	float FlashSize = 1.f;
	TArray<FVector> FireJitter; // per part, re-rolled every shot
	TWeakObjectPtr<AShotEffects> ShotFxActor;
	float HurtFlash = 0.f;
	float HitMarker = 0.f;
	float BobPhase = 0.f;
};
