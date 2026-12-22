#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "SpiderEnemy.generated.h"

class UProceduralMeshComponent;

namespace SpiderRules
{
	/** Exact count of very long black grass-like hairs on the spider's body. */
	constexpr int32 NumBodyHairs = 20;
	constexpr float BaseHealth = 140.f;
	constexpr float BiteDamage = 18.f;
	constexpr float RunSpeedCmS = 720.f;
	constexpr float BiteReachCm = 175.f;
	constexpr float BiteCooldownS = 0.75f;
}

/**
 * Giant hairy black tarantula spider (from the user's reference picture):
 * velvety charcoal-black cephalothorax & bulbous abdomen, 8 thick 3-segment legs with scuttling gait,
 * 2 pedipalps, 2 fangs, 6 glossy tiny eyes, rear spinnerets, and 20 very long black grass-blade hairs
 * sprouting across its body.
 */
UCLASS()
class ANDROIDGAME2_API ASpiderEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	ASpiderEnemy();
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override { return GetActorLocation() + FVector(0.f, 0.f, 12.f); }
	int32 GetHairCount() const { return Hairs.Num(); }

protected:
	virtual void BeginPlay() override;

private:
	void BuildBody();
	void BuildBlackHairs(UMaterialInterface* HairMat);
	void Animate(float DeltaSeconds);

	UPROPERTY(Transient) TObjectPtr<USceneComponent> BodyRoot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Abdomen;
	/** 8 leg root pivots (0..3 left front-to-back, 4..7 right front-to-back). */
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> LegHips;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> LegKnees;
	/** 20 very long black grass-like hairs on the body. */
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Hairs;

	float StridePhase = 0.f;
	float BiteCooldown = 0.f;
	float LungeAnim = 0.f;
};
