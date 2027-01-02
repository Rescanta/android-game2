#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TrailerDirector.generated.h"

class AEnemyBase;
class AFPSCharacter;

/**
 * Development aid (tools/trailer.sh): "-lakeshots -trailer=<scene>" plays one short scene of the game by itself (the
 * player is moved, aims and shoots at the enemies) at a fixed 1/30 s per frame, writes every frame into
 * Saved/Screenshots/<platform>/trailer_<scene>/ and quits. With -touchui it plays with fingers on the real on-screen buttons.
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

	/** Finger Id on the screen at Pos (null = lifted): goes the same way as a real touch. */
	void Finger(int32 Id, const FVector2D* Pos);
	/** Walk (x = right, y = forward) and shoot, with the fingers where there are touch buttons. */
	void Steer(AFPSCharacter& Player, const FVector2D& Move, bool bFire, float DeltaSeconds);
	void PlayShop();
	/** LABYRINTH: the way to walk, and the enemies round its last corner. */
	void StartLabyrinth(AFPSCharacter& Player);
	void PlaceLabyrinthFoes();
	bool bFoesPlaced = false;
	FRotator WalkLabyrinth(const AFPSCharacter& Player, FVector2D& OutMove) const;
	/** MULTIPLAYER: player 2, in a silly outfit. */
	void StartPartner(const FVector& Feet);
	void PlayPartner(const AFPSCharacter& Player, float DeltaSeconds);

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
	float Fps = 30.f;
	bool bFingerDown[2] = {};
	FVector2D Thumb = FVector2D::ZeroVector;
	/** The next of the shop's taps (PlayShop), and the taps done so far for tools/art/trailer.py ("frame x y"). */
	int32 NextTap = 0;
	FString Taps;
	TArray<FVector> Way;
	UPROPERTY(Transient) TObjectPtr<AFPSCharacter> Partner;
	float PartnerShot = 0.f;
};
