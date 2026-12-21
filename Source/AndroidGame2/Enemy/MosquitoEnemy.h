#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyBrains.h"
#include "MosquitoEnemy.generated.h"

class USkeletalMeshComponent;
class UCreatureAnimInstance;

/** Giant mosquito numbers (plain C++, unit tested). Distances cm, times s, angles degrees. */
namespace MosquitoRules
{
	/** Head to the tip of the abdomen / legs (the model is ~1.9 m across its legs). */
	constexpr float SizeCm = 170.f;
	constexpr float Health = 70.f;
	constexpr float StingDamage = 12.f;
	/** Each flies at its own height (metres above the ground). */
	constexpr float MinFlyMetres = 2.5f;
	constexpr float MaxFlyMetres = 5.f;
	/** Wingbeats per second (a blur at 60 fps would look still: kept below the frame rate's half). */
	constexpr float WingHz = 13.f;
	/** Each wing beats this far up and down from its rest angle. */
	constexpr float WingBeatDeg = 38.f;
	/** Wing angle (degrees, + = up) at Seconds; the two wings beat together (mirror images). */
	inline float WingAngle(float Seconds, bool bAlive)
	{
		return bAlive ? WingBeatDeg * FMath::Sin(Seconds * WingHz * UE_TWO_PI) : -25.f;
	}
}

/**
 * The user's Meshy "Silent Wings of the Mosquito" (/Game/Models/Mosquito, rigged by tools/art/meshy_rig.py: Root,
 * Head, Abdomen, WingL, WingR). Flies at its own height towards the player (straight, over the lake too), dives at
 * them and stings (FFlyerBrain), climbs back up and comes again. Head shots are headshots. Killed, it drops out of
 * the air and lies on its back.
 */
UCLASS()
class ANDROIDGAME2_API AMosquitoEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	AMosquitoEnemy();

	/** Its flying height (metres above the ground). Call before FinishSpawning. */
	void SetFlyHeight(float Metres);
	float GetFlyHeightCm() const { return Brain.FlyHeightCm; }
	const FFlyerBrain& GetBrain() const { return Brain; }
	bool UsesModel() const { return Model != nullptr; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnHurt(float Amount) override { Brain.OnHurt(); }
	virtual bool FallsWhenKilled() const override { return true; }

private:
	void BuildBody();
	void Fly(float DeltaSeconds, const FEnemySense& In);
	void Animate(float DeltaSeconds);
	float HeightAboveGround() const;

	FFlyerBrain Brain;
	float FlapTime = 0.f;
	float Pitch = 0.f;
	float Blocked = 0.f;
	float ClimbOver = 0.f;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
};
