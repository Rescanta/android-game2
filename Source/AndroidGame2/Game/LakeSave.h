#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Player/Weapons.h"
#include "Player/SpecialItems.h"
#include "Game/MultiRules.h"
#include "LakeSave.generated.h"

struct FGameSettings;

/** Which map a saved game belongs to: each kind has its own list (LOAD tabs) and its own limit. */
enum class ESaveKind : uint8 { Lake, Castle, Survival, Count };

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
	/** FRunStats: seconds played and kills by headshot so far (-1 = a save from before they were counted). */
	UPROPERTY() double PlaySeconds = -1.0;
	UPROPERTY() int32 Headshots = -1;
	UPROPERTY() TArray<double> DaySeconds;
	/** A SURVIVAL game (loads into the survival field; at most SurvivalRules::MaxSaves are kept). */
	UPROPERTY() bool bSurvival = false;
	/** ... on the plain square NOTHINGNESS instead of in the fog. */
	UPROPERTY() bool bNothingness = false;
	/** A CASTLE DEFENCE game (loads into the castle at the start of Day; at most CastleSurvivalRules::MaxSaves). */
	UPROPERTY() bool bCastle = false;
	/** Castle only: the two allies' health (0 = fallen) and whether the castle map was bought. */
	UPROPERTY() float FighterHealth = 0.f;
	UPROPERTY() float GunnerHealth = 0.f;
	UPROPERTY() bool bCastleMap = false;
	/** Lake only: the machine gunner fell earlier in this play and stays gone. */
	UPROPERTY() bool bGunnerFallen = false;
	/** Lake only: the missions the two allies help on (FLakeAllies; 0 = not drawn yet). */
	UPROPERTY() int32 FighterMission = 0;
	UPROPERTY() int32 GunnerMission = 0;
	/** Lake only: which of the free guns near the spawn were taken (PickupRules::StartGunBit); -1 = saved before it was kept. */
	UPROPERTY() int32 StartGunsTaken = -1;
	/** The same; an older save's: those it carries. */
	int32 GetStartGunsTaken() const;
	/** Euros earned by killing so far (the score; spending never lowers it). */
	UPROPERTY() int32 Score = 0;
	/** The difficulty this game was begun with (FGameSettings::Difficulty / EnemyCount); NoDifficulty = saved before it was kept. */
	UPROPERTY() float Difficulty = NoDifficulty;
	UPROPERTY() float EnemyCount = NoDifficulty;
	/** FGameSettings::MoneyGain; a game saved before there was one pays as ever. */
	UPROPERTY() float MoneyGain = NoDifficulty;
	UPROPERTY() FDateTime SavedAt;
	/** Per carry slot: weapon (EWeapon; EmptySlot = empty), bullets in the magazine and in reserve. */
	UPROPERTY() TArray<uint8> Slots;
	UPROPERTY() TArray<int32> Ammo;
	UPROPERTY() TArray<int32> Reserve;
	UPROPERTY() int32 HandSlot = 0;
	/** Upgrade levels, EUpgrade::Count per weapon kind, in EWeapon order. */
	UPROPERTY() TArray<int32> Upgrades;
	/** The special items (Lake): SpecialRules::EPlan and the item chosen (EWeapon), the boots, the headhunter's gain. */
	UPROPERTY() uint8 SpecialPlan = 0;
	UPROPERTY() uint8 SpecialItem = 255;
	UPROPERTY() uint8 SpecialWay = 0;
	UPROPERTY() bool bJumpBoots = false;
	UPROPERTY() bool bDash = false;
	UPROPERTY() bool bInstinct = false;
	UPROPERTY() bool bRage = false;
	UPROPERTY() bool bLandmines = false;
	/** Where landmines lie on the day to start: metres on the map, and the floor's height (MineRules::OnGround: not known). */
	UPROPERTY() TArray<FVector> MinePlaces;
	/** The same in saves from before the heights were kept. */
	UPROPERTY() TArray<FVector2D> MineSpots;
	TArray<FVector> GetMinePlaces() const;
	/** The barrels that stay (SpecialRules::FChoice::BarrelsStay): the foot of each (world), and its damage. */
	UPROPERTY() TArray<FVector4> Barrels;
	UPROPERTY() int32 HeadhunterBonus = 0;
	/** The soldier was hired for this day; the shop's HEAL was already used before it (the shop opens again after a load). */
	UPROPERTY() bool bAllyHired = false;
	UPROPERTY() bool bShopHealUsed = false;
	/** MAX HEALTH upgrades bought in the shop. */
	UPROPERTY() int32 MaxHealthLevel = 0;

	void StoreSpecialChoice(const SpecialRules::FChoice& Choice);
	SpecialRules::FChoice GetSpecialChoice() const;

	static constexpr float NoDifficulty = -100.f;
	void StoreDifficulty(const FGameSettings& Settings);
	/** Sets the settings to this game's difficulty (left alone when it isn't known). */
	void RestoreDifficulty(FGameSettings& Settings) const;

	ESaveKind GetKind() const { return bCastle ? ESaveKind::Castle : bSurvival ? ESaveKind::Survival : ESaveKind::Lake; }

	static constexpr uint8 EmptySlot = 255;
	/** Slot Index holds a weapon (old saves marked empty slots with their weapon count). */
	bool IsSlotFilled(int32 Index) const;

	void StoreArsenal(const FArsenal& Arsenal);
	/** Rebuilds the weapons; unknown/missing data leaves the defaults. */
	void RestoreArsenal(FArsenal& Arsenal) const;
	/** What the saved Day is called in its mode: "Mission 3" (Lake), "Day 3" (castle), "Wave 3" (survival). */
	FString DayLabel() const;
	/** The save's name; an older Lake save that was named "Day 3" by itself shows as "Mission 3". */
	FString ShownName() const;
	/** "Lake house - Mission 3 - 1200 EUR" style line for the LOAD list. */
	FString Describe() const;
};

/**
 * All saved games, newest first within each kind, plus records and unlocks. On disk the castle games are in a file of
 * their own (CastleSlotName), everything else in SlotName; in memory they are one list.
 */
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
	/** The same on NOTHINGNESS. */
	UPROPERTY() int32 BestNothingnessKills = 0;
	/** SURVIVAL MULTIPLAYER: most creatures killed by both players together in one game, on any map. */
	UPROPERTY() int32 BestMultiKills = 0;
	/** ... and on each map (MultiRules::FMapInfo::Option -> kills; older saves only know the one above). */
	UPROPERTY() TMap<FString, int32> MultiMapKills;
	/** The labyrinths two escaped from together: MAZE -> best time (s). LabyrinthBestTimes are those of one player. */
	UPROPERTY() TMap<int32, double> LabyrinthTimesForTwo;
	/** A multiplayer game on that map ended with so many kills: kept if it is a record (not written). */
	bool OfferMultiKills(MultiRules::EMap Map, int32 Kills);
	/** CASTLE DEFENCE by two: the last day reached together (10 = all 9 survived). */
	UPROPERTY() int32 BestMultiCastleDay = 0;
	/** Survival 2 (ruined arena) highscore: most spear enemies killed in one run. */
	UPROPERTY() int32 BestSurvival2Kills = 0;
	/** BIG CASTLE: the furthest wave and the most kills (each on its own). */
	UPROPERTY() int32 BestBigCastleWave = 0;
	UPROPERTY() int32 BestBigCastleKills = 0;
	/** GRAND CASTLE's survival: the best score, and the time (s) and the highest floor (1-based) of that game. */
	UPROPERTY() int32 BestGrandCastleScore = 0;
	UPROPERTY() int32 BestGrandCastleSeconds = 0;
	UPROPERTY() int32 BestGrandCastleFloor = 0;
	/** Castle Defence separate records: most player kills and highest wave reached. */
	UPROPERTY() int32 BestCastleKills = 0;
	UPROPERTY() int32 BestCastleWave = 0;
	/** The highscore (FHighscore): best score (euros earned) and the level it reached. */
	UPROPERTY() int32 BestScore = 0;
	UPROPERTY() int32 BestScoreLevel = 0;
	/** Unlock chain (UnlockRules): highest Lake level and Castle Defence day ever beaten. -1 = a save from before
	 *  the chain (filled from the old records once, UnlockRules::*FromOldRecord). */
	UPROPERTY() int32 BestLakeLevelBeaten = -1; // (unlocks nothing any more)
	UPROPERTY() int32 BestCastleDayBeaten = -1;
	/** Store version (DayLock): the full game was paid for; LastOpenDay = DayLock::WaitedOut: the wait is over, EXTRAS is open
	 *  (other values are from older versions and mean nothing); when the wait began (UTC, 0 = not running). */
	UPROPERTY() bool bFullGame = false;
	UPROPERTY() int32 LastOpenDay = 3;
	UPROPERTY() FDateTime DayWaitStart = FDateTime(0);
	/** Store version: the code for Google's app reviewers was typed (DayLock::IsReviewCode). */
	UPROPERTY() bool bReviewer = false;
	/** Labyrinth mode progression (LabyrinthRules): highest level ever reached (min 1), highest beaten, best escape times (s). */
	UPROPERTY() int32 LabyrinthHighestReached = 1;
	UPROPERTY() int32 LabyrinthHighestBeaten = 0;
	UPROPERTY() TArray<double> LabyrinthBestTimes;
	/** Levels past LabyrinthHighestReached opened by beating a locked one, and the day one was last played (LabyrinthRules::DayNumber, 0 = never). */
	UPROPERTY() TArray<int32> LabyrinthOpened;
	UPROPERTY() int32 LabyrinthLockedPlayDay = 0;
	/** How many levels there were when LabyrinthHighestReached was written (LabyrinthRules::ReachedAfterUpdate, 0 = an older save). */
	UPROPERTY() int32 LabyrinthLevelsThen = 0;
	/** The labyrinth numbers above are those of the levels sorted by difficulty (LoadOrCreate sorts an older save's once, and again
	 *  whenever LabyrinthLevelsThen says that there were fewer). */
	UPROPERTY() bool bLabyrinthSorted = false;
	/** The tutorial was played to its end: never offered again. */
	UPROPERTY() bool bTutorialDone = false;
	/** RateApp::EAnswer: what the player said when asked to rate the game. */
	UPROPERTY() uint8 RateAnswer = 0;
	/** Somebody has played here: a saved game or a record in any mode. */
	bool HasAnySaveOrRecord() const;
	void SortLabyrinth();

	static constexpr int32 MaxEntries = 12;
	static const TCHAR* SlotName() { return TEXT("LakeSaves"); }
	static const TCHAR* CastleSlotName() { return TEXT("CastleSaves"); }

	/** Loads the saves from disk (an empty list when there are none). */
	static ULakeSaveGame* LoadOrCreate();
	/** Adds a save at the top (a save with the same name and mode is replaced; only the newest MaxEntries lake saves
	 *  and SurvivalRules::MaxSaves survival saves are kept) and writes the file. */
	bool Add(const FLakeSaveEntry& Entry);
	/** Keeps the newest MaxEntries lake saves, SurvivalRules::MaxSaves survival saves and CastleSurvivalRules::MaxSaves
	 *  castle saves (list newest first). */
	static void Trim(TArray<FLakeSaveEntry>& InOut);
	/** Index of the newest save of that kind (the main menu's CONTINUE: the Lake's), INDEX_NONE = none. */
	static int32 Newest(const TArray<FLakeSaveEntry>& All, ESaveKind Kind);
	/** The castle games of All (bCastle) or all the others, in the same order: what goes into which file. */
	static TArray<FLakeSaveEntry> Only(const TArray<FLakeSaveEntry>& All, bool bCastle);
	/** One list from the two files. Castle games still in the lake file (saved before they had their own) come after
	 *  the castle file's, unless that already has one of the same name. */
	static TArray<FLakeSaveEntry> Merge(const TArray<FLakeSaveEntry>& LakeFile, const TArray<FLakeSaveEntry>& CastleFile);
	/** Writes both files. */
	bool Write();
};
