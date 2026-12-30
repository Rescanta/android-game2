#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyBrains.h"
#include "MosquitoEnemy.generated.h"

class USkeletalMeshComponent;
class UCreatureAnimInstance;
class UAudioComponent;
class USoundWaveProcedural;

/** Giant mosquito numbers (plain C++, unit tested). Distances cm, times s, angles degrees. */
namespace MosquitoRules
{
	/** Head to the tip of the abdomen / legs (the model is ~1.9 m across its legs). */
	constexpr float SizeCm = 170.f;
	constexpr float Health = 70.f;
	/** Instant damage on the initial sting when it latches onto the player. */
	constexpr float InitialStingDamage = 10.f;
	constexpr float StingDamage = InitialStingDamage;
	/** Blood-sucking HP drain per second while glued to the player. */
	constexpr float DrainPerSecond = 25.f;
	/** Pulse interval (seconds) for latched HP drain (6.25 HP every 0.25 s = 25 HP/s). */
	constexpr float DrainTickSeconds = 0.25f;
	/** Distance from player centre (cm) at which the latched mosquito clings with its proboscis plunged in. */
	constexpr float LatchDistanceCm = 92.f;
	/** Height above player centre (cm) while latched (chest/shoulder level). */
	constexpr float LatchHeightOffsetCm = 24.f;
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

	/** Its buzz (SoundSynth::MosquitoBuzz, looped, at the mosquito): full loudness within BuzzNearCm, fading out to
	 *  silence BuzzFalloffCm further (heard ~35 m away). The pitch rises with its speed (a dive whines higher). */
	constexpr float BuzzVolume = 1.1f;
	constexpr float BuzzNearCm = 400.f;
	constexpr float BuzzFalloffCm = 3100.f;
	inline float BuzzPitch(float SpeedCmPerS, bool bLatched)
	{
		return bLatched ? 1.08f : 0.92f + 0.3f * FMath::Clamp(SpeedCmPerS / 1300.f, 0.f, 1.f);
	}

	/** Accumulator for steady blood-sucking HP drain while latched (plain C++, unit tested). */
	struct FMosquitoDrain
	{
		float Timer = 0.f;

		/** Advance by DeltaSeconds; returns HP to drain this frame (exact DrainPerSecond rate). */
		float Tick(float DeltaSeconds)
		{
			Timer += FMath::Max(DeltaSeconds, 0.f);
			float Out = 0.f;
			while (Timer >= DrainTickSeconds)
			{
				Timer -= DrainTickSeconds;
				Out += DrainPerSecond * DrainTickSeconds;
			}
			return Out;
		}

		void Reset() { Timer = 0.f; }
	};
}

/**
 * The user's Meshy "Silent Wings of the Mosquito" (/Game/Models/Mosquito, rigged by tools/art/meshy_rig.py: Root,
 * Head, Abdomen, WingL, WingR). Flies at its own height towards the player (straight, over the lake too), dives in,
 * stings for 10 HP and latches ("glued") onto the player, draining 25 HP/s until killed. Head shots are headshots.
 * Killed, it detaches, drops out of the air and lies on its back.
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
	bool IsLatched() const { return bLatched; }
	/** Latch onto Victim immediately (dealing InitialStingDamage and starting DrainPerSecond). */
	void LatchOnto(APawn* Victim);
	void Unlatch();

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnHurt(float Amount) override { if (!bLatched) { Brain.OnHurt(); } }
	virtual void OnConfused() override { Unlatch(); }
	virtual bool FallsWhenKilled() const override { return true; }
	virtual bool CanWade() const override { return false; }

private:
	void BuildBody();
	void Fly(float DeltaSeconds, const FEnemySense& In);
	void TickLatched(float DeltaSeconds);
	void Animate(float DeltaSeconds);
	/** Keeps the looping buzz fed and pitched; silent once dead. */
	void UpdateBuzz();
	float HeightAboveGround() const;

	FFlyerBrain Brain;
	float FlapTime = 0.f;
	float Pitch = 0.f;
	float Blocked = 0.f;
	float ClimbOver = 0.f;
	bool bLatched = false;
	TWeakObjectPtr<APawn> LatchedTarget;
	/** Horizontal unit direction from the latched target to this mosquito (kept in world space so turning aims at it). */
	FVector LatchDir2D = FVector::ForwardVector;
	MosquitoRules::FMosquitoDrain Drain;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Body;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Buzz;
	UPROPERTY(Transient) TObjectPtr<USoundWaveProcedural> BuzzWave;
};
