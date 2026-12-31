#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyBrains.h"
#include "SnakeEnemy.generated.h"

/**
 * A very big snake, 4-9 m long (SetLength before it finishes spawning). The head drives a small capsule along
 * the route round the lake, weaving from side to side; the body is a chain of segments laid along the path
 * the head took, so it slithers in S-curves. Dark scales with yellow bands, slit-pupil eyes, forked tongue.
 * Rears up and lunges to bite (FSnakeBrain). Every segment can be shot; the head takes double damage.
 */
class USkeletalMeshComponent;
class UCreatureAnimInstance;

/**
 * MakeAnaconda: the user's Meshy "Golden Anaconda" body instead (/Game/Models/Anaconda: tools/art/meshy_rig.py
 * straightened the coiled model and gave it a chain of bones head -> tail, Root, B01..B23). Each bone is laid on the
 * path the head took, so the skinned body slithers exactly like the segments; the segments stay as invisible
 * hitboxes.
 */
UCLASS()
class ANDROIDGAME2_API ASnakeEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	ASnakeEnemy();

	/** Body length in metres (SpawnRules::SnakeMinLength..SnakeMaxLength); thickness follows it (health: always a spear creature's, user's wish). */
	void SetLength(float Metres);
	float GetLengthCm() const { return LengthCm; }
	/** Thickest body radius (cm): a 4 m snake is ~40 cm thick, a 9 m one ~68 cm. */
	static float RadiusForLength(float LengthCm) { return 9.f + LengthCm * 0.028f; }
	/** The golden anaconda's only. */
	static float AnacondaHealth(float LengthCm) { return 100.f + LengthCm * 0.33f; }
	int32 NumSegments() const { return Segments.Num(); }
	/** The golden anaconda's length (m): always this long, much longer than the forest snakes. */
	static constexpr float AnacondaMetres = 16.f;
	/** One anaconda bite (fixed, not by length like the forest snakes). */
	static constexpr float AnacondaBiteDamage = 130.f;
	/** The golden anaconda (EEnemyKind::Anaconda), Metres long. Call before FinishSpawning. */
	void MakeAnaconda(float Metres = AnacondaMetres);
	/** Cross-sectional thickening of the anaconda (1.5x wider and taller while keeping 16 m length and clean S-curves). */
	static constexpr float AnacondaThickness = 1.5f;
	/** Thickest body radius of the anaconda (cm): the model is ~26 cm wide for 4.14 m, thickened by AnacondaThickness. */
	static float AnacondaRadius(float LengthCm) { return LengthCm * 0.032f * AnacondaThickness; }
	bool UsesModel() const { return Model != nullptr; }
	int32 NumModelBones() const { return ChainBones.Num(); }
	const FSnakeBrain& GetBrain() const { return Brain; }
	const FGiantRoar& GetAnacondaRoar() const { return AnacondaRoar; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnHurt(float Amount) override;
public:
	virtual void OnTeleported() override;
protected:

private:
	void BuildBody();
	/** The trail laid out straight from the head: Dir (unit) away from it. */
	void LayTrail(const FVector& Dir);
	virtual void OnReleased() override { bDropped = true; }
	void RecordTrail();
	void PlaceSegments();
	void Animate(float DeltaSeconds);
	/** Build the anaconda model: hide the primitive body (kept as hitboxes), find the bone chain, add snout tongue. */
	void BuildModel();
	/** Lay the model's bones along the serpentine ground-hugging path (after PlaceSegments). */
	void PoseModel();
	/** Sample a point along the recorded trail at distance AlongCm behind the head, with serpentine S-wave + ground Z. */
	FVector SampleSpineWorld(float AlongCm, float BellyOffsetCm, float ProwlLiftCm, float StrikeLiftCm, const class ALakeWorld* Lake) const;

	FSnakeBrain Brain;
	/** Anaconda roar schedule (first sight, enraged at 65%/30% HP, and periodic during combat). */
	FGiantRoar AnacondaRoar;
	bool bInFog = false;
	float FogEdgeTime = 0.f;
	/** Hisses when it rears up to strike, and now and then while closing in. */
	float HissTimer = 2.f;
	FSnakeBrain::EState LastState = FSnakeBrain::EState::Approach;
	float LengthCm = 600.f;
	float Radius = 26.f;
	float Spacing = 25.f;
	float WeaveTime = 0.f;
	float SlitherPhase = 0.f;
	float SlitherActivity = 1.f;
	float TongueTime = 0.f;
	/** Dropped by a flyer and not yet landed: stretches out on the ground when it does. */
	bool bDropped = false;
	/** Was carried and has not landed alive since (its trail is laid by hand). */
	bool bHung = false;
	/** Where the head (capsule centre) has been, newest first, ~8 cm apart. */
	TArray<FVector> Trail;
	/** Last recorded actor position for distance-driven slither wave phase. */
	FVector LastHeadPos = FVector::ZeroVector;
	bool bHasLastHeadPos = false;

	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Segments;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Jaw;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Tongue;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> AnacondaTongue;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	/** Root, B01, B02... head to tail, and how far behind the head tip each one is (cm, scaled). */
	TArray<FName> ChainBones;
	TArray<float> ChainAlong;
	/** Height of the bones above the belly (cm, scaled). */
	float ChainZ = 0.f;
};
