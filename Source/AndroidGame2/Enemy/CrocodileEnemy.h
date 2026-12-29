#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "CrocodileEnemy.generated.h"

/**
 * Lake day 14's last enemy (FLakeFinale): once the brute with the axe is dead and the others have run off, the lake's
 * crocodile comes out on land behind the player and runs after them; one bite kills (CrocodileRules). Its death wins the
 * day. Whoever goes into the lake is swum after: straight there, under water where it is deep enough, and up at them for
 * the bite. (The one that strikes at once in the water is this one: it is gone from the lake.)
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
	bool IsSwimming() const { return bSwimming; }

protected:
	virtual void BeginPlay() override;
	/** The player, never the allies. */
	virtual bool PrefersPlayer() const override { return true; }
	virtual bool CanWade() const override { return false; } // (swims its own way, UpdateSwimming)

private:
	void BuildBody();
	void Animate(float DeltaSeconds);
	void Bite(APawn* Victim);
	/** Into and out of the water, and how deep it swims. */
	void UpdateSwimming(float DeltaSeconds, const APawn* Victim);

	float Stride = 0.f;
	float BiteCooldown = 0.f;
	/** 1 as the jaws snap shut, fades. */
	float SnapAnim = 0.f;
	float Pitch = 0.f;
	bool bSwimming = false;
	float SwimClimb = 0.f; // cm/s up

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LowerJaw;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Legs;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Tail;
};
