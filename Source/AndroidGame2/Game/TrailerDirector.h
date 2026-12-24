#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TrailerDirector.generated.h"

class AEnemyBase;

/**
 * Development aid (tools/trailer.sh): "-lakeshots -trailer=<scene>" plays one short scene of the game by itself (the
 * player is moved, aims and shoots at the enemies) at a fixed 1/30 s per frame, writes every frame into
 * Saved/Screenshots/<platform>/trailer_<scene>/ and quits.
 */
UCLASS(NotPlaceable)
class ANDROIDGAME2_API ATrailerDirector : public AActor
{
	GENERATED_BODY()

public:
	ATrailerDirector();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static bool IsRequested();

private:
	void StartScene();
	void Play(float DeltaSeconds);
	AEnemyBase* Spawn(uint8 Kind, uint8 Variant, const FVector& Feet, float Height = 6.f);

	FString Scene;
	float Time = -4.f; // the world settles first (shaders, sky, grass)
	bool bStarted = false;
	/** Seconds of the scene before the first frame is kept. */
	float Lead = 0.8f;
	int32 Frame = 0;
	int32 Frames = 180;
	/** Where the player walks back to, and the way the scene is looked at. */
	FVector Home = FVector::ZeroVector;
	FRotator LookAt = FRotator::ZeroRotator;
	UPROPERTY(Transient) TObjectPtr<AEnemyBase> Target;
};
