#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "CrocodileEnemy.generated.h"

/**
 * Lake day 12's last enemy (FLakeFinale): once the brute with the axe is dead and the others have run off, the lake's
 * crocodile comes out on land behind the player and runs after them; one bite kills (CrocodileRules). Its death wins the
 * day. Nothing is left in the lake then: whoever is in the water (CrocodileRules::InReach) isn't bitten, by this one
 * either: it waits on the shore as near as it gets.
 */
UCLASS()
class ANDROIDGAME2_API ACrocodileEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	ACrocodileEnemy();
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;
	virtual bool CanBePushed() const override { return false; }
	/** Somebody this deep in the lake is safe from it. */
	static bool IsInWater(const APawn* Pawn);

protected:
	virtual void BeginPlay() override;
	/** The player, never the allies. */
	virtual bool PrefersPlayer() const override { return true; }

private:
	void BuildBody();
	void Animate(float DeltaSeconds);
	void Bite(APawn* Victim);

	float Stride = 0.f;
	float BiteCooldown = 0.f;
	/** 1 as the jaws snap shut, fades. */
	float SnapAnim = 0.f;
	float Pitch = 0.f;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LowerJaw;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Legs;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Tail;
};
