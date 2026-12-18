#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "LakeGameMode.generated.h"

class AEnemyCreature;
class ACameraActor;

UENUM()
enum class ELakeMatchState : uint8
{
	Menu,
	Playing,
	Dead
};

/**
 * Menu -> New Game -> fight. The map loads behind the menu (slow pan over the lake); New Game spawns the
 * player in the yard and the first creatures on the far side of the lake, then reinforcements arrive
 * (never more than SpawnRules::MaxAlive at once). On death the menu offers a new game.
 */
UCLASS()
class ANDROIDGAME2_API ALakeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALakeGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	void StartNewGame();
	void OnPlayerDied();
	void OnEnemyKilled(AEnemyCreature* Enemy);

	ELakeMatchState GetMatchState() const { return MatchState; }
	int32 GetKills() const { return Kills; }
	/** Dollars earned this game (Rewards::DollarsPerKill per creature). */
	int32 GetDollars() const { return Dollars; }
	int32 GetAliveEnemies() const;
	/** Seconds since the player died (menu appears after a short pause). */
	float GetTimeDead() const { return MatchState == ELakeMatchState::Dead ? GetWorld()->GetTimeSeconds() - DeathTime : 0.f; }
	bool IsMenuVisible() const { return MatchState == ELakeMatchState::Menu || (MatchState == ELakeMatchState::Dead && GetTimeDead() > 1.5f); }

private:
	bool SpawnEnemy();
	/** The sniper rifle and the red blaster lying on the grass near the player spawn. */
	void SpawnPickups();
	void ShowMenuCamera(APlayerController* PC);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AEnemyCreature>> Enemies;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> MenuCamera;

	ELakeMatchState MatchState = ELakeMatchState::Menu;
	bool bAutoStart = false;
	int32 Kills = 0;
	int32 Dollars = 0;
	float SinceSpawn = 0.f;
	float DeathTime = 0.f;
	float MenuPan = 0.f;
	int32 PerfFrames = 0;
	float PerfTime = 0.f;
	float PerfWorst = 0.f;
	FRandomStream Rng;
};
