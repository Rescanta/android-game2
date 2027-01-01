#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Ally/GunnerRules.h"
#include "Enemy/HandGrip.h"
#include "AllyGunner.generated.h"

class AEnemyBase;
class UAnimSequence;
class UCreatureAnimInstance;
class USkeletalMeshComponent;

/**
 * The machine gunner (GunnerRules): the user's Meshy model /Game/Models/Gunner (camouflage shirt; clips Run, Walk,
 * ShootWalk, ShootBack, Knife, Kick, Kick2, Kick3). Placed behind the player when a big wave starts and gone when it is
 * beaten. Covers the player's back with a machine gun, the front only when nothing is behind; knife slashes and kicks
 * up close. Tagged Friendly (green crosshair); only enemies can hurt him. Enemies go for him when he is nearest.
 */
UCLASS()
class ANDROIDGAME2_API AAllyGunner : public ACharacter
{
	GENERATED_BODY()

public:
	AAllyGunner();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	bool IsDead() const { return Health <= 0.f; }
	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	FVector GetHeadLocation() const { return GetActorLocation() + FVector(0, 0, GunnerRules::HeightCm * 0.5f + 25.f); }
	const FGunnerBrain& GetBrain() const { return Brain; }

	/** CASTLE DEFENCE: stays across waves as long as he survives, longer anti-air range, clamped inside castle, custom health. */
	void SetCastleAlly(bool bEnable, float InMaxHealth = GunnerRules::MaxHealth)
	{
		bCastleAlly = bEnable;
		MaxHealth = InMaxHealth;
		Health = InMaxHealth;
	}
	bool IsCastleAlly() const { return bCastleAlly; }
	/** Castle LOAD: the health he had when the game was saved (living, so > 0). */
	void RestoreHealth(float InHealth) { Health = FMath::Clamp(InHealth, 1.f, MaxHealth); }

	/** The living gunner in the world, if any. */
	static AAllyGunner* Find(const UWorld* World);

	/** Screenshots (-lakeshots): held in one pose, see AAllyFighter::HoldForShots. */
	void HoldForShots(FGunnerBrain::EState State, float Progress, float Speed, float Phase);

private:
	/** Dead: he falls (seen on both phones). */
	void Fall();
	UFUNCTION() void OnRep_Health(float OldHealth);
	UFUNCTION() void OnRep_Net();
	/** For a joined phone: what he is doing (the brain's state) + how many times he has stabbed or kicked, x8. */
	UPROPERTY(ReplicatedUsing = OnRep_Net) uint8 NetBrain = 0;
	float LastMeleeLeft = 0.f;
	void ShowFlash();
	bool BuildModel();
	void BuildGear();
	void Sense();
	void Fire();
	void LandMelee();
	void CatchUp(const FVector2D& Spot);
	float SpotFloorZ = 0.f; // castle: the floor at his spot (three storeys)
	void Animate(float DeltaSeconds);
	/** Both hands on the machine gun, or the knife in his fist (AllyGrip). MeleeWeight: how much a knife / kick clip moves him. */
	void HoldGear(float DeltaSeconds, float Speed, float MeleeWeight);
	FVector MuzzleLocation() const;

	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> RunClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ShootWalkClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ShootBackClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> KnifeClip;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequence>> KickClips;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> CurrentKick;
	/** Machine gun in the right fist and the knife (shown while slashing). */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> GunPivot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KnifePivot;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;
	FWeaponGripPtr GunGrip, GunForeEnd, KnifeGrip;
	float AimAlpha = 0.f, RunAlpha = 0.f, AimPitch = 0.f; // how he holds the gun: at the shoulder, across the chest, else low before him

	UPROPERTY(Replicated) TWeakObjectPtr<AEnemyBase> Target;
	FVector2D Waypoint = FVector2D::ZeroVector;
	FVector2D Spot = FVector2D::ZeroVector;
	float SenseTimer = 0.f;
	FGunnerBrain Brain;
	UPROPERTY(Replicated) float MaxHealth = GunnerRules::MaxHealth;
	UPROPERTY(ReplicatedUsing = OnRep_Health) float Health = GunnerRules::MaxHealth;
	bool bCastleAlly = false;
	float LegTime = 0.f;
	float HeldSpeed = 0.f, HeldPhase = 0.f;
	bool bHeldForShots = false;
	float DeathTime = -1.f;
	float FlashTime = 0.f;
	int32 ShotCount = 0;
	float StuckTime = 0.f;
	float SidestepTime = 0.f;
	float SidestepSign = 1.f;
};
