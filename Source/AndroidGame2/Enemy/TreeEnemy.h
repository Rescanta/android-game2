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
class USkeletalMeshComponent;
class UCreatureAnimInstance;

/**
 * MakeSentinel: the user's Meshy "Twisted Sentinel" instead (/Game/Models/Sentinel, rigged by tools/art/meshy_rig.py:
 * Hips, LegL / LegR = the two crossed trunks, Trunk, Crown, BranchL / BranchR): a bare twisted tree striding on its
 * trunks, leaning back and slamming its crown down on the player. Shots to the fork of the trunk are headshots.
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

	static constexpr float SentinelHeightCm = 460.f;
	static constexpr float SentinelHealth = 1000.f;
	static constexpr float SentinelSpeed = 380.f;
	static constexpr float SentinelSmashDamage = 45.f;

	/** The twisted tree (EEnemyKind::Sentinel). Call before FinishSpawning. */
	void MakeSentinel();
	bool IsSentinel() const { return Kind == EEnemyKind::Sentinel; }
	bool UsesModel() const { return Model != nullptr; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;
	const FGiantBrain& GetBrain() const { return Brain; }

protected:
	virtual void BeginPlay() override;

private:
	void BuildBody();
	/** The Sentinel model with invisible hitboxes; false if it isn't imported (the primitive tree then). */
	bool BuildSentinelBody();
	void Animate(float DeltaSeconds);
	void AnimateSentinel(float Amount, float Swing);

	FGiantBrain Brain;
	float WalkPhase = 0.f;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LegR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ArmR;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	float Sway = 0.f;
};
