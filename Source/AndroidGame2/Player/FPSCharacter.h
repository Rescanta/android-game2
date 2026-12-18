#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "FPSCharacter.generated.h"

class UCameraComponent;
class USceneComponent;
class UStaticMeshComponent;

/** Ammo/fire-rate/reload rules of the player's gun (a pistol), as plain data + logic (unit tested). */
struct ANDROIDGAME2_API FRifleState
{
	int32 MagazineSize = 12;
	int32 Ammo = 12;
	float FireInterval = 0.22f;
	float ReloadTime = 1.2f;
	float Cooldown = 0.f;
	float ReloadLeft = 0.f;

	bool IsReloading() const { return ReloadLeft > 0.f; }
	/** Advance time; finishes a reload when its timer runs out. */
	void Tick(float DeltaSeconds);
	/** Try to fire one shot now. Starts a reload automatically when the magazine runs dry. */
	bool TryFire();
	/** Start reloading (ignored when full or already reloading). */
	bool StartReload();
};

/** The player: first-person camera, pistol, health, walking and swimming in the lake. */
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
	void SetFiring(bool bInFiring) { bWantsFire = bInFiring; }
	void Reload() { Rifle.StartReload(); }

	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	bool IsDead() const { return Health <= 0.f; }
	bool IsSwimming() const { return bSwimming; }
	const FRifleState& GetRifle() const { return Rifle; }
	/** 0..1, fades after being hit (HUD red flash). */
	float GetHurtFlash() const { return HurtFlash; }
	/** 0..1, fades after a shot hits an enemy (HUD hit marker). */
	float GetHitMarker() const { return HitMarker; }

	UPROPERTY(EditAnywhere, Category = "Player")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, Category = "Player")
	float ShotDamage = 40.f;

	UPROPERTY(EditAnywhere, Category = "Player")
	float ShotRange = 15000.f;

protected:
	virtual void BeginPlay() override;

private:
	void FireShot();
	void UpdateSwimming(float DeltaSeconds);
	void BuildViewModel();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> GunRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> MuzzleFlash;

	FRifleState Rifle;
	float Health = 100.f;
	bool bWantsFire = false;
	bool bSwimming = false;
	float Recoil = 0.f;
	float FlashTime = 0.f;
	float HurtFlash = 0.f;
	float HitMarker = 0.f;
	float BobPhase = 0.f;
};
