#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Player/Weapons.h"
#include "LakeSave.generated.h"

/** One saved game: the player's name for it, the day, health, money and weapons (with their upgrades). */
USTRUCT()
struct ANDROIDGAME2_API FLakeSaveEntry
{
	GENERATED_BODY()

	UPROPERTY() FString Name;
	UPROPERTY() int32 Day = 1;
	UPROPERTY() float Health = 240.f;
	UPROPERTY() int32 Money = 0;
	UPROPERTY() int32 Kills = 0;
	/** A SURVIVAL game (loads into the survival field; at most SurvivalRules::MaxSaves are kept). */
	UPROPERTY() bool bSurvival = false;
	/** A DEFEND CASTLE game (loads into the castle at the start of Day; at most CastleSurvivalRules::MaxSaves). */
	UPROPERTY() bool bCastle = false;
	/** Castle only: the two allies' health (0 = fallen) and whether the castle map was bought. */
	UPROPERTY() float FighterHealth = 0.f;
	UPROPERTY() float GunnerHealth = 0.f;
	UPROPERTY() bool bCastleMap = false;
	/** Euros earned by killing so far (the score; spending never lowers it). */
	UPROPERTY() int32 Score = 0;
	UPROPERTY() FDateTime SavedAt;
	/** Per carry slot: weapon (EWeapon; EmptySlot = empty), bullets in the magazine and in reserve. */
	UPROPERTY() TArray<uint8> Slots;
	UPROPERTY() TArray<int32> Ammo;
	UPROPERTY() TArray<int32> Reserve;
	UPROPERTY() int32 HandSlot = 0;
	/** Upgrade levels, EUpgrade::Count per weapon kind, in EWeapon order. */
	UPROPERTY() TArray<int32> Upgrades;

	static constexpr uint8 EmptySlot = 255;
	/** Slot Index holds a weapon (old saves marked empty slots with their weapon count). */
	bool IsSlotFilled(int32 Index) const;

	void StoreArsenal(const FArsenal& Arsenal);
	/** Rebuilds the weapons; unknown/missing data leaves the defaults. */
	void RestoreArsenal(FArsenal& Arsenal) const;
	/** "Lake house - Day 3 - 1200 EUR" style line for the LOAD list. */
	FString Describe() const;
};

/** All saved games, newest first, in one save slot. */
UCLASS()
class ANDROIDGAME2_API ULakeSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FLakeSaveEntry> Entries;
	/** Old highscore (highest level beaten), no longer used. */
	UPROPERTY() int32 BestLevel = 0;
	UPROPERTY() int32 BestKills = 0;
	/** Survival highscore: most creatures killed in one survival game. */
	UPROPERTY() int32 BestSurvivalKills = 0;
	/** SURVIVAL MULTIPLAYER: most creatures killed by both players together in one game. */
	UPROPERTY() int32 BestMultiKills = 0;
	/** Survival 2 (ruined arena) highscore: most spear enemies killed in one run. */
	UPROPERTY() int32 BestSurvival2Kills = 0;
	/** Castle Survival separate records: most player kills and highest wave reached. */
	UPROPERTY() int32 BestCastleKills = 0;
	UPROPERTY() int32 BestCastleWave = 0;
	/** The highscore (FHighscore): best score (euros earned) and the level it reached. */
	UPROPERTY() int32 BestScore = 0;
	UPROPERTY() int32 BestScoreLevel = 0;
	/** Unlock chain (UnlockRules): highest Lake level and Defend Castle day ever beaten. -1 = a save from before
	 *  the chain (filled from the old records once, UnlockRules::*FromOldRecord). */
	UPROPERTY() int32 BestLakeLevelBeaten = -1;
	UPROPERTY() int32 BestCastleDayBeaten = -1;

	static constexpr int32 MaxEntries = 12;
	static const TCHAR* SlotName() { return TEXT("LakeSaves"); }

	/** Loads the saves from disk (an empty list when there are none). */
	static ULakeSaveGame* LoadOrCreate();
	/** Adds a save at the top (a save with the same name and mode is replaced; only the newest MaxEntries lake saves
	 *  and SurvivalRules::MaxSaves survival saves are kept) and writes the file. */
	bool Add(const FLakeSaveEntry& Entry);
	/** Keeps the newest MaxEntries lake saves, SurvivalRules::MaxSaves survival saves and CastleSurvivalRules::MaxSaves
	 *  castle saves (list newest first). */
	static void Trim(TArray<FLakeSaveEntry>& InOut);
	/** Writes the file. */
	bool Write();
};
