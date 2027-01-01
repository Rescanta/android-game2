#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Ally/FighterRules.h"
#include "Enemy/HandGrip.h"
#include "AllyFighter.generated.h"

class AEnemyBase;
class UAnimSequence;
class UCreatureAnimInstance;
class USkeletalMeshComponent;

/**
 * The allied fighter (FighterRules): the user's Meshy model /Game/Models/Shadow (clips Run, Walk, RunShoot, Attack,
 * Death; the slash / thrust clips are never imported). Follows the player round the lake, blasts the nearest enemy
 * with his shotgun and swings an axe at anything that gets close. Tagged Friendly (green crosshair); only enemies
 * can hurt him (1020 health). Enemies go for him too when he is nearer than the player.
 */
UCLASS()
class ANDROIDGAME2_API AAllyFighter : public ACharacter
{
	GENERATED_BODY()

public:
	AAllyFighter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	bool IsDead() const { return Health <= 0.f; }
	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	int32 GetShells() const { return Shells; }
	/** Top of his head (health bar). */
	FVector GetHeadLocation() const { return GetActorLocation() + FVector(0, 0, FighterRules::HeightCm * 0.5f + 25.f); }

	/** Screenshots (-lakeshots): ignores enemies and just stands there. */
	bool bShowcase = false;
	/** ...held in one pose: State, Progress through the axe swing, walking / running at Speed, Phase (0..1) through the leg clip. */
	void HoldForShots(FFighterBrain::EState State, float Progress, float Speed, float Phase, bool bNoShells = false);
	/** CASTLE DEFENCE: stays with the player across waves for as long as he survives (unlimited shells, wide anti-air range, custom health). */
	void SetCastleAlly(bool bEnable, float InMaxHealth = FighterRules::MaxHealth)
	{
		bCastleAlly = bEnable;
		MaxHealth = InMaxHealth;
		Health = InMaxHealth;
	}
	bool IsCastleAlly() const { return bCastleAlly; }
	/** Castle LOAD: the health he had when the game was saved (living, so > 0). */
	void RestoreHealth(float InHealth) { Health = FMath::Clamp(InHealth, 1.f, MaxHealth); }

	/** The living ally in the world, if any. */
	static AAllyFighter* Find(const UWorld* World);
	/** True if damage from this causer counts as coming from an enemy (its body or something it threw; a landmine too: it
	 *  kills anybody). */
	static bool IsFromEnemy(const AActor* DamageCauser);

private:
	/** Dead: he falls (seen on both phones). */
	void Fall();
	UFUNCTION() void OnRep_Health(float OldHealth);
	UFUNCTION() void OnRep_Net();
	/** For a joined phone: what he is doing (the brain's state) + how many times he has swung the axe, x8. */
	UPROPERTY(ReplicatedUsing = OnRep_Net) uint8 NetBrain = 0;
	float LastSwingLeft = 0.f;
	bool BuildModel();
	void BuildGear();
	void UpdateSense(float DeltaSeconds);
	/** CASTLE DEFENCE: the next point of his way (rooms, doors, stairs), to the enemy or back to the player; returns how
	 *  long the way to the player is (cm). */
	float RouteInCastle(const class ALakeWorld& Castle, const APawn* Player, const class AEnemyBase* Foe);
	void FireShotgun();
	void LandAxe();
	void Animate(float DeltaSeconds, float Speed);
	/** Both hands on the shotgun or the axe (AllyGrip). SwingWeight: how much the axe clip moves his arms. */
	void HoldGear(float DeltaSeconds, float Speed, float SwingWeight);
	/** Roughly his eyes: what he can see from. */
	FVector MuzzleLocation() const;

	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> RunClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> RunShootClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> AttackClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> DeathClip;
	/** Gear in the right fist: the shotgun, swapped for the axe up close. */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> GunPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> AxePivot;
	/** Where the axe hangs while the shotgun is out (on his back). */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> BackAxe;
	FWeaponGripPtr GunGrip, GunForeEnd, AxeGrip, AxeLeft;
	FVector RunShootTravel = FVector::ZeroVector; // that clip runs ahead of him: taken out again
	float AimAlpha = 0.f;                         // 0 = carried across the body, 1 = at the shoulder
	float AimPitch = 0.f;

	UPROPERTY(Replicated) TWeakObjectPtr<AEnemyBase> Enemy;
	bool bEnemyVisible = false;
	FVector2D Waypoint = FVector2D::ZeroVector;
	float SenseTimer = 0.f;
	FFighterBrain Brain;
	FFighterIdle Idle;
	FName BoneHips, BoneSpine, BoneChest, BoneHead;
	/** Facing he is turning to while standing about (FFighterIdle); NAN = none. */
	float IdleFacing = NAN;
	UPROPERTY(Replicated) float MaxHealth = FighterRules::MaxHealth;
	UPROPERTY(ReplicatedUsing = OnRep_Health) float Health = FighterRules::MaxHealth;
	int32 Shells = FighterRules::Shells;
	bool bCastleAlly = false;
	float ClipTime = 0.f;
	float HeldSpeed = -1.f, HeldPhase = 0.f; // >= 0: HoldForShots
	float DeathTime = -1.f;
	float StuckTime = 0.f;
	float SidestepTime = 0.f;
	float SidestepSign = 1.f;
};
