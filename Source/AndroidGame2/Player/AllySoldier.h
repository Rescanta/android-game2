#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AllySoldier.generated.h"

class AEnemyBase;
class UStaticMeshComponent;
class UMaterialInterface;

/**
 * The allied soldier who fights at the player's side from day 3 on (SpawnRules::AllyOn; spawned by the game mode at
 * the start of each day next to the player). Blue uniform, green helmet, a rifle, a green diamond over his head;
 * tagged Friendly (the crosshair turns green on him). Follows the player (round the lake, catching up in one jump
 * when left far behind) and shoots the nearest enemy he can see (AllyRules). Enemies leave him alone and nothing
 * hurts him. Body made of primitives, legs and arms swing as he walks.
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

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmL;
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
};
