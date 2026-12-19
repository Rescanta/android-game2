#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/SpawnRules.h"
#include "LakeGameMode.generated.h"

class AEnemyBase;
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
 * player in the yard and the first enemies of every kind on the far side of the lake, then reinforcements
 * arrive per kind (SpawnRules::Spec: initial count, cap, interval). On death the menu offers a new game.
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
	void OnEnemyKilled(AEnemyBase* Enemy);

	ELakeMatchState GetMatchState() const { return MatchState; }
	int32 GetKills() const { return Kills; }
	/** Dollars earned this game (Rewards::DollarsPerKill per creature). */
	int32 GetDollars() const { return Dollars; }
	int32 GetAliveEnemies() const;
	int32 GetAlive(EEnemyKind Kind) const;
	/** Seconds since the player died (menu appears after a short pause). */
	float GetTimeDead() const { return MatchState == ELakeMatchState::Dead ? GetWorld()->GetTimeSeconds() - DeathTime : 0.f; }
	bool IsMenuVisible() const { return bPaused || MatchState == ELakeMatchState::Menu || (MatchState == ELakeMatchState::Dead && GetTimeDead() > 1.5f); }

	/** Pause (the || button): the world stops, the pause menu shows (CONTINUE / SAVE / LOAD / SETTINGS / EXIT). */
	void SetPaused(bool bPause);
	bool IsPaused() const { return bPaused; }
	/** EXIT in the pause menu: back to the main menu (the map reloads, nothing kept). */
	void ExitToMainMenu();

	virtual void BeginPlay() override;

private:
	bool SpawnEnemy(EEnemyKind Kind, float FlyHeightMetres = 0.f, bool bFlyerClimbsBack = true);
	/** Spawn a group of the kind (SpawnRules GroupSize, up to MaxAlive); flyers get their heights and roles. Returns how many. */
	int32 SpawnGroup(EEnemyKind Kind, int32 Count);
	/** The sniper rifle and the red blaster lying on the grass near the player spawn. */
	void SpawnPickups();
	/** A snake coming up out of the lake near the player (SpawnRules::FLakeSnakeClock). */
	bool SpawnLakeSnake();
	void ShowMenuCamera(APlayerController* PC);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AEnemyBase>> Enemies;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> MenuCamera;

	ELakeMatchState MatchState = ELakeMatchState::Menu;
	bool bAutoStart = false;
	int32 Kills = 0;
	int32 Dollars = 0;
	SpawnRules::FClock Clocks[int32(EEnemyKind::Count)];
	SpawnRules::FLakeSnakeClock LakeSnakeClock;
	bool bPaused = false;
	float DeathTime = 0.f;
	float MenuPan = 0.f;
	int32 PerfFrames = 0;
	float PerfTime = 0.f;
	float PerfWorst = 0.f;
	FRandomStream Rng;
};
