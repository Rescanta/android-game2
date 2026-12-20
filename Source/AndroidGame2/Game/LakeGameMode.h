#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/SpawnRules.h"
#include "Game/DayCycle.h"
#include "Game/LakeSave.h"
#include "Game/Rewards.h"
#include "LakeGameMode.generated.h"

class AEnemyBase;
class AAllySoldier;
class ACameraActor;

UENUM()
enum class ELakeMatchState : uint8
{
	Menu,
	Playing,
	DayEnd,  // the 10 minutes are up: SHOP / SAVE / LOAD / CODES / NEXT DAY
	Dead     // killed, or a defeat (creatures left when the day ran out)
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

	/** NEW GAME: day 1 starts with the world paused in the start shop (Shop::StartingEuros, empty hands) unless
	 *  bStartShop is false (a game being loaded). */
	void StartNewGame(bool bStartShop = true);
	/** SURVIVAL (main menu): the map reloads as the flat field in fog ("?Survival") and a survival game starts. */
	void StartSurvival();
	/** This is a survival game (waves of 6 melee spear creatures, shop every 6 levels, highscore = kills). */
	bool IsSurvival() const { return bSurvival; }
	/** Most creatures killed in one survival game (kept with the saves). */
	int32 GetSurvivalBest() const { return SurvivalBest; }
	/** Survival: the last wave is dead and the next one (or the shop) comes in a moment. */
	bool IsWaveCleared() const { return bSurvival && AllKilledTime >= 0.f; }
	/** True while the start-of-game shop is open (its button says START). */
	bool IsInStartShop() const { return bInStartShop; }
	void OnPlayerDied();
	void OnEnemyKilled(AEnemyBase* Enemy);

	ELakeMatchState GetMatchState() const { return MatchState; }
	int32 GetKills() const { return Kills; }
	/** Euros earned this game (Rewards::EurosPerKill per creature), minus what was spent in the shop. */
	int32 GetEuros() const { return Euros; }
	int32& GetEurosMutable() { return Euros; }
	const FDayClock& GetDayClock() const { return DayClock; }
	/** Lost because creatures were still alive when the day ran out. */
	bool IsDefeat() const { return bDefeat; }
	int32 GetDefeatLeft() const { return DefeatLeft; }
	/** Seconds since every creature of the final 2 minutes was killed (< 0: not yet). */
	float GetAllKilledTime() const { return AllKilledTime; }

	/** NEXT DAY: day + 1, back at the spawn point, guns refilled, a fresh wave of creatures. */
	void NextDay();
	/** That day starts now (NEXT DAY, code skipDay<N>): back at the spawn point, guns refilled, a fresh wave. */
	void GoToDay(int32 Day);
	/** A code typed in the CODES menu. Returns what happened, for the screen. */
	FString ApplyCode(const FString& Typed);
	/** SAVE: health, money, day and weapons under the typed name. */
	bool SaveGame(const FString& Name);
	/** LOAD: that saved game, starting its day from the beginning at the spawn point. */
	bool LoadGame(int32 Index);
	TArray<FLakeSaveEntry> GetSaves() const;
	/** Screenshot tool: end the day now with some money to spend. */
	void EndDayForShots(int32 Bonus) { Euros += Bonus; EndDay(); }
	int32 GetAliveEnemies() const;
	int32 GetAlive(EEnemyKind Kind) const;
	AAllySoldier* GetAlly() const { return Ally; }
	const TArray<TObjectPtr<AEnemyBase>>& GetEnemies() const { return Enemies; }
	/** Highest level beaten so far (all games, kept with the saves); shown big in the main menu. */
	const FHighscore& GetHighscore() const { return Highscore; }
	/** The level just beaten set a new highscore (the end-of-level screen says so). */
	bool IsNewHighscore() const { return bNewHighscore; }
	/** "+100 €" texts over the creatures just killed (drawn by the HUD). */
	const TArray<Rewards::FKillPopup>& GetKillPopups() const { return KillPopups; }
	/** Seconds since the player died (menu appears after a short pause). */
	float GetTimeDead() const { return MatchState == ELakeMatchState::Dead ? GetWorld()->GetTimeSeconds() - DeathTime : 0.f; }
	bool IsMenuVisible() const
	{
		return bPaused || MatchState == ELakeMatchState::Menu || MatchState == ELakeMatchState::DayEnd || (MatchState == ELakeMatchState::Dead && GetTimeDead() > 1.5f);
	}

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
	/** From day 3 (FighterRules::FirstDay): a fresh ally across the lake each day (the old one goes). */
	void SpawnFighter(int32 Day);
	/** A snake coming up out of the lake near the player (SpawnRules::FLakeSnakeClock). */
	bool SpawnLakeSnake();
	void ShowMenuCamera(APlayerController* PC);
	/** Fresh day: clock, spawn timers, the first creatures of every kind. */
	void StartDay(int32 Day);
	void EndDay();
	void Defeat(int32 Left);
	/** Removes all creatures and explosives (new day / loaded game). */
	void ClearField();
	void SpawnInitialWave();
	void SetMenuModeAll(bool bMenu);
	void ApplySave(const FLakeSaveEntry& Entry);
	void UpdateSun();
	/** Survival: the level's group of 6 melee spear creatures round the field. */
	void SpawnSurvivalGroup(int32 Level);
	void TickSurvival(float DeltaSeconds);
	/** Survival: records the kills as the best if they beat it. */
	void OfferSurvivalBest();

	UPROPERTY(Transient)
	TArray<TObjectPtr<AEnemyBase>> Enemies;
	UPROPERTY(Transient) TObjectPtr<class AAllyFighter> Fighter;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> MenuCamera;

	/** The allied soldier (from day 3 on, SpawnRules::AllyOn): placed next to the player at the start of each day. */
	UPROPERTY(Transient)
	TObjectPtr<AAllySoldier> Ally;
	void SpawnAlly();

	TArray<Rewards::FKillPopup> KillPopups;
	FHighscore Highscore;
	bool bNewHighscore = false;
	ELakeMatchState MatchState = ELakeMatchState::Menu;
	bool bAutoStart = false;
	bool bSurvival = false;
	int32 SurvivalBest = 0;
	int32 Kills = 0;
	int32 Euros = 0;
	FDayClock DayClock;
	bool bDefeat = false;
	int32 DefeatLeft = 0;
	float AllKilledTime = -1.f;
	/** A save to load once the new game has started (LOAD from the death / main menu reloads the map). */
	int32 PendingLoad = INDEX_NONE;
	SpawnRules::FClock Clocks[int32(EEnemyKind::Count)];
	/** Timed groups (SpawnRules::ScheduledGroups) not placed yet, and the day time they were last checked at. */
	int32 PendingGroups[int32(EEnemyKind::Count)] = {};
	float LastElapsed = 0.f;
	SpawnRules::FLakeSnakeClock LakeSnakeClock;
	bool bPaused = false;
	bool bInStartShop = false;
	float DeathTime = 0.f;
	float MenuPan = 0.f;
	int32 PerfFrames = 0;
	float PerfTime = 0.f;
	float PerfWorst = 0.f;
	FRandomStream Rng;
};
