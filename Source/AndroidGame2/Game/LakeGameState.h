#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "LakeGameState.generated.h"

/**
 * What every machine needs to know about the game: only SURVIVAL MULTIPLAYER fills it (the host's ALakeGameMode
 * writes it, it replicates to the joining phone, whose HUD reads it since the game mode exists only on the host).
 */
UCLASS()
class ANDROIDGAME2_API ALakeGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static const ALakeGameState* Get(const UWorld* World);

	/** This is a SURVIVAL MULTIPLAYER game. */
	UPROPERTY(Replicated) bool bMulti = false;
	/** Waiting for player 2 (no creatures yet). */
	UPROPERTY(Replicated) bool bWaiting = false;
	/** Both players are dead: game over. */
	UPROPERTY(Replicated) bool bGameOver = false;
	/** The level's group is all dead; the next one comes in a moment. */
	UPROPERTY(Replicated) bool bWaveCleared = false;
	UPROPERTY(Replicated) int32 Level = 1;
	/** Creatures killed by both players together (the multiplayer highscore). */
	UPROPERTY(Replicated) int32 Kills = 0;
	/** The host's best multiplayer kills. */
	UPROPERTY(Replicated) int32 BestKills = 0;
	UPROPERTY(Replicated) int32 Players = 0;
};
