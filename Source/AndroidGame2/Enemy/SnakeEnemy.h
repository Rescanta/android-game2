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
UCLASS()
class ANDROIDGAME2_API ASnakeEnemy : public AEnemyBase
{
	GENERATED_BODY()

public:
	ASnakeEnemy();

	/** Body length in metres (SpawnRules::SnakeMinLength..SnakeMaxLength); thickness and health follow it. */
	void SetLength(float Metres);
	float GetLengthCm() const { return LengthCm; }
	/** Thickest body radius (cm): a 4 m snake is ~40 cm thick, a 9 m one ~68 cm. */
	static float RadiusForLength(float LengthCm) { return 9.f + LengthCm * 0.028f; }
	static float HealthForLength(float LengthCm) { return 100.f + LengthCm * 0.33f; }
	int32 NumSegments() const { return Segments.Num(); }
	const FSnakeBrain& GetBrain() const { return Brain; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnHurt(float Amount) override;

private:
	void BuildBody();
	/** The trail laid out straight from the head: Dir (unit) away from it. */
	void LayTrail(const FVector& Dir);
	virtual void OnReleased() override { bDropped = true; }
	void RecordTrail();
	void PlaceSegments();
	void Animate(float DeltaSeconds);

	FSnakeBrain Brain;
	/** Hisses when it rears up to strike, and now and then while closing in. */
	float HissTimer = 2.f;
	FSnakeBrain::EState LastState = FSnakeBrain::EState::Approach;
	float LengthCm = 600.f;
	float Radius = 26.f;
	float Spacing = 25.f;
	float WeaveTime = 0.f;
	float TongueTime = 0.f;
	/** Dropped by a flyer and not yet landed: stretches out on the ground when it does. */
	bool bDropped = false;
	/** Was carried and has not landed alive since (its trail is laid by hand). */
	bool bHung = false;
	/** Where the head (capsule centre) has been, newest first, ~8 cm apart. */
	TArray<FVector> Trail;

	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Segments;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Jaw;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Tongue;
};
