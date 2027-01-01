#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "TargetEnemy.generated.h"

/**
 * TUTORIAL: a flat wooden board sawn out in the shape of the spear creature (tools/build-tutorial-target.sh). It stands still or slides to
 * and fro on a rail, hurts nobody, and falls over backwards with the first hit. An enemy like any other for the guns (AUTO FIRE, headshots).
 */
UCLASS()
class ANDROIDGAME2_API ATargetEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	/** The picture's size (cm), its bottom edge on the ground: WIDTH x HEIGHT in tools/art/tutorial_target.py. */
	static constexpr float WidthCm = 165.f;
	static constexpr float HeightCm = 220.f;
	static constexpr float HalfHeightCm = 90.f;
	static constexpr float FallSeconds = 0.45f;

	ATargetEnemy();
	/** A new one with its feet at Feet, its picture towards Yaw; SlideCm > 0: slides that far to each side on a rail, there and back in Seconds. */
	static ATargetEnemy* Place(UWorld* World, const FVector& Feet, float Yaw, float SlideCm = 0.f, float Seconds = 4.f, float Phase = 0.f);
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;
	virtual bool IsWooden() const override { return true; }
	virtual bool CanBeSwapped() const override { return false; }
	virtual bool CanBePushed() const override { return false; }
	bool IsSliding() const { return Slide > 0.f; }

protected:
	virtual void BeginPlay() override;
	virtual bool CanWade() const override { return false; }

private:
	/** Where it is on its rail (cm to its left) after Time seconds. */
	float SlideAt(float Time) const { return Slide * FMath::Sin(UE_TWO_PI * (Time / FMath::Max(Period, 0.1f) + Phase01)); }

	/** On the rail, and the board's foot, round which it falls over. */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Sled;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Board;
	float Slide = 0.f, Period = 4.f, Phase01 = 0.f, Clock = 0.f;
};
