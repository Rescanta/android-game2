#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyBrains.h"
#include "TreeEnemy.generated.h"

/**
 * A walking tree (big waves only, LevelPlans::BigWave): a bark trunk on two root legs, a leafy crown, two branch arms
 * and a pair of glowing eyes in the trunk. Slow and very tough; walks round the lake to the player, raises both
 * branches and smashes them down (FGiantBrain timings). Shots to the face (upper trunk) do double damage.
 */
UCLASS()
class ANDROIDGAME2_API ATreeEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	ATreeEnemy();

	static constexpr float HeightCm = 430.f;
	static constexpr float MaxHealthValue = 900.f;
	static constexpr float Speed = 400.f;
	static constexpr float Reach = 330.f;
	static constexpr float SmashDamage = 40.f;

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;
	const FGiantBrain& GetBrain() const { return Brain; }

protected:
	virtual void BeginPlay() override;

private:
	void BuildBody();
	void Animate(float DeltaSeconds);

	FGiantBrain Brain;
	float WalkPhase = 0.f;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmR;
};
