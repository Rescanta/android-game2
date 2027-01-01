#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "LakeGameState.generated.h"

/** Things that happen once and that both phones must see and hear (ALakeGameState::Share). */
UENUM()
enum class ENetEvent : uint8
{
	AxeChop, AxeLand, Roar, GateRoar, GateSlam, GateBurst, StoneOut, KeyTaken, DoorOpened, GateClick, KindBeaten, Victory, RestoreTrees
};

UENUM()
enum class ENetMissile : uint8 { Spear, Arrow, Stone };

/** LABYRINTH / CASTLE DEFENCE for two: what stands on both phones' screens, written by the host's game mode. */
USTRUCT()
struct FMultiBoard
{
	GENERATED_BODY()
	/** At the top, from the biggest line to the smallest. */
	UPROPERTY() FString Title;
	UPROPERTY() FString Line;
	UPROPERTY() FString Small;
	/** Big in the middle for a few seconds. */
	UPROPERTY() FString News;
	UPROPERTY() bool bNewsGood = false;
	/** Keys, doors, "waiting for the other player"; Key = its colour (-1: white). */
	UPROPERTY() FString Message;
	UPROPERTY() int8 MessageKey = -1;
	/** Under GAME OVER / VICTORY. */
	UPROPERTY() FString Result;

	bool operator==(const FMultiBoard& O) const
	{
		return Title == O.Title && Line == O.Line && Small == O.Small && News == O.News && bNewsGood == O.bNewsGood && Message == O.Message && MessageKey == O.MessageKey && Result == O.Result;
	}
};

/**
 * What every machine needs to know about the game: only MULTIPLAYER fills it (the host's ALakeGameMode
 * writes it, it replicates to the joining phone, whose HUD reads it since the game mode exists only on the host).
 */
UCLASS()
class ANDROIDGAME2_API ALakeGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ALakeGameState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static const ALakeGameState* Get(const UWorld* World);

	/** This is a MULTIPLAYER game. */
	UPROPERTY(Replicated) bool bMulti = false;
	/** Waiting for player 2 (no creatures yet). */
	UPROPERTY(Replicated) bool bWaiting = false;
	/** Both players are dead: game over. */
	UPROPERTY(Replicated) bool bGameOver = false;
	/** The castle is saved / both are out of the labyrinth (with bGameOver: nothing goes on). */
	UPROPERTY(Replicated) bool bVictory = false;
	/** The level's group is all dead; the next one comes in a moment. */
	UPROPERTY(Replicated) bool bWaveCleared = false;
	UPROPERTY(Replicated) int32 Level = 1;
	/** Creatures killed by both players together (the multiplayer highscore). */
	UPROPERTY(Replicated) int32 Kills = 0;
	/** The host's best multiplayer kills. */
	UPROPERTY(Replicated) int32 BestKills = 0;
	UPROPERTY(Replicated) int32 Players = 0;

	UPROPERTY(Replicated) FMultiBoard Board;
	/** The one with a health bar (the brute with the axe). */
	UPROPERTY(Replicated) TObjectPtr<class AEnemyBase> Boss;
	/** CASTLE DEFENCE: the gate the giant broke. */
	UPROPERTY(Replicated) bool bCastleGateBroken = false;
	/** CASTLE DEFENCE: the wave, all days counted (the joined phone lays out its own weapons again with every new one). */
	UPROPERTY(Replicated) int32 CastleWave = 0;
	/** Seconds until the fallen player is back (0 = with the next wave). */
	UPROPERTY(Replicated) int32 ReturnIn = 0;
	/** LABYRINTH: the keys held by both together, the gates and doors that stand open (bits), and when they were out (seconds). */
	UPROPERTY(Replicated) uint32 LabyrinthKeys = 0;
	UPROPERTY(Replicated) uint32 LabyrinthOpen = 0;
	UPROPERTY(Replicated) float EscapeSeconds = 0.f;

	// The host's side: nothing unless this is a multiplayer game that somebody can have joined.
	static void Share(UWorld* World, ENetEvent Event, const FVector& Where, float Amount = 1.f);
	static void ShareMissile(UWorld* World, AActor* Thrower, ENetMissile Kind, const FVector& From, const FVector& Velocity, float Scale = 1.f);
	static void ShareTree(UWorld* World, int32 Tree, const FVector& Dir);
	/** A shot of an ally: seen and heard. */
	static void ShareAllyShot(UWorld* World, uint8 Weapon, const FVector& From, const TArray<FVector_NetQuantize>& Ends);

private:
	static ALakeGameState* HostOf(UWorld* World);
	bool IsJoinedCopy() const { return GetNetMode() == NM_Client; }

	UFUNCTION(NetMulticast, Reliable) void MulticastEvent(ENetEvent Event, FVector_NetQuantize Where, float Amount);
	UFUNCTION(NetMulticast, Reliable) void MulticastMissile(AActor* Thrower, ENetMissile Kind, FVector_NetQuantize From, FVector_NetQuantize Velocity, float Scale);
	UFUNCTION(NetMulticast, Reliable) void MulticastTree(int32 Tree, FVector_NetQuantizeNormal Dir);
	UFUNCTION(NetMulticast, Unreliable) void MulticastAllyShot(uint8 Weapon, FVector_NetQuantize From, const TArray<FVector_NetQuantize>& Ends);
};
