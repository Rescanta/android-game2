#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Player/AllyRules.h"
#include "AllySoldier.generated.h"

class AEnemyBase;
class UStaticMeshComponent;
class UMaterialInterface;

/**
 * The allied soldier, bought in the shop for one level (AllyRules::HirePrice; the game mode places him next to the
 * player when the level starts). Blue uniform, green helmet, a rifle, a green diamond over his head; tagged Friendly
 * (the crosshair turns green on him). Follows the player (round the lake, catching up in one jump when left far
 * behind) and shoots the nearest enemy he can see (AllyRules). Enemies leave him alone; the player's shots do hurt him.
 * If he sees the player hit an enemy with a weapon stronger than his rifle he turns (the crosshair is no longer green
 * on him), and once the player hasn't looked at him for 20 s he shoots the player dead (AllyRules::FBetrayal).
 * Body made of primitives, legs and arms swing as he walks.
 */
UCLASS()
class ANDROIDGAME2_API AAllySoldier : public ACharacter
{
	GENERATED_BODY()

public:
	AAllySoldier();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	const AEnemyBase* GetTarget() const { return Target.Get(); }
	bool IsDead() const { return Health <= 0.f; }
	float GetHealth() const { return Health; }
	bool HasTurned() const { return Betrayal.bTurned; }
	float GetUnwatched() const { return Betrayal.Unwatched; }
	/** The player just hit an enemy with the weapon in hand, doing ShotDamage per shot. */
	void OnPlayerHitEnemy(float ShotDamage);
	/** The living soldier in the world, if any. */
	static AAllySoldier* Find(const UWorld* World);

	/** Screenshots (-lakeshots): just stands there. */
	bool bShowcase = false;

protected:
	virtual void BeginPlay() override;

private:
	void BuildBody();
	UStaticMeshComponent* Part(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator);
	USceneComponent* Pivot(USceneComponent* Parent, const FVector& Loc);
	UMaterialInterface* Tinted(const TCHAR* Base, const FLinearColor& Tint);
	/** Picks a target and the next waypoint (4x a second). */
	void Sense();
	void Shoot();
	/** Puts him next to the player (left far behind or fell into the lake). */
	void CatchUp();
	void Animate(float DeltaSeconds);
	bool CanSeePlayer() const;
	/** The player looks his way (within AllyRules::WatchConeDeg of the view centre). */
	bool IsWatched() const;
	/** The betrayal: one shot at the player, who dies. */
	void ShootPlayer();

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Gun;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Marker;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Flash;

	TWeakObjectPtr<AEnemyBase> Target;
	FVector2D Waypoint = FVector2D::ZeroVector;
	float SenseTimer = 0.f;
	float FireTimer = 0.f;
	float FlashTime = 0.f;
	float WalkPhase = 0.f;
	float StuckTime = 0.f;
	float SidestepTime = 0.f;
	float SidestepSign = 1.f;
	bool bMoving = false;
	float Health = AllyRules::MaxHealth;
	float DeathTime = -1.f;
	AllyRules::FBetrayal Betrayal;
};
