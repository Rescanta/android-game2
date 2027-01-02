#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/MultiRules.h"
#include "Game/SpawnRules.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/DayCycle.h"
#include "Game/DayLock.h"
#include "Game/BigCastleRules.h"
#include "Game/GrandSurvivalRules.h"
#include "Game/LabyrinthFoes.h"
#include "Game/LabyrinthRules.h"
#include "Game/LakeSave.h"
#include "Game/LevelPlan.h"
#include "Game/Shop.h"
#include "Game/Rewards.h"
#include "Game/SurvivalRules.h"
#include "Game/TestRules.h"
#include "Game/TutorialRules.h"
#include "Game/UnlockRules.h"
#include "Player/HealthRegen.h"
#include "Player/SpecialItems.h"
#include "Audio/MusicRules.h"
#include "Enemy/BowGiant.h"
#include "World/HutArchers.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeCastleNav.h"
#include "LakeGameMode.generated.h"

class AEnemyBase;
class AAllySoldier;
class AAllyGunner;
class ACameraActor;

UENUM()
enum class ELakeMatchState : uint8
{
	Menu,
	Briefing, // before a level: what must be killed, CONTINUE starts it (world paused)
	Playing,
	DayEnd,   // every enemy of the level killed: SHOP / SAVE / LOAD / CODES / NEXT LEVEL
	Dead,
	Planting  // between the briefing and the level (special item LANDMINES): the player walks about alone and marks places
};

/**
 * Menu -> New Game -> start shop -> briefing -> the level. A level is a list of waves (FLevelPlan, FWaveRun): each wave
 * comes (on the other side of the lake from the player) once the last one is all killed; the level is won when the
 * last wave is. Snakes from the forest and the lake come on their own as always and don't count. On death the menu
 * offers a new game.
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
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void Logout(AController* Exiting) override;
	virtual void Tick(float DeltaSeconds) override;

	/** NEW GAME: level 1 starts with the world paused in the start shop (Shop::StartingEuros, empty hands) unless
	 *  bStartShop is false (a game being loaded). */
	void StartNewGame(bool bStartShop = true);
	/** SURVIVAL (main menu): the map reloads as the flat field in fog ("?Survival") and a survival game starts. */
	void StartSurvival(bool bOnNothingness = false);
	/** SURVIVAL 2 (main menu): shattered ruined arena ("?Survival2"), 6 spear enemies/wave, shop before wave 1 & after each wave, 0 EUR start, no allies. */
	void StartSurvival2();
	/** GRAND CASTLE (Survival map): endless survival for the highest score in a castle of 4 storeys ("?GrandCastle", GrandSurvivalRules). */
	void StartGrandCastle();
	/** SURVIVAL -> BIG CASTLE: 14,400 m² torchlit fortress (Floor 1, all 4 quarters, exploration with no enemies yet). */
	void StartBigCastle();
	/** TEST (main menu): plain square arena with ONLY the chosen enemies and counts. */
	void StartTest(const TestRules::FTestConfig& Config);
	/** CASTLE DEFENCE (main menu): 3D hilltop castle, 9 days of flyer waves (CastleSurvivalRules). */
	void StartCastleSurvival();
	/** LABYRINTH (main menu -> level grid): reloads the map with "?NewGame?Labyrinth?LabyrinthLevel=<its maze, LabyrinthRules::MazeOf>". */
	void StartLabyrinthLevel(int32 Level);
	bool IsLabyrinthLevelOpen(int32 Level) const { return LabyrinthRules::IsUnlocked(Level, LabyrinthHighestReached, LabyrinthOpened); }
	/** One locked level a day: may one be played now? */
	bool CanPlayLockedLabyrinth() const;
	/** Plays a locked level and takes the day's go (saved at once). False = it was taken already. */
	bool StartLockedLabyrinthLevel(int32 Level);
	/** The page of the level grid to show first. */
	int32 GetLabyrinthPage() const { return LabyrinthRules::PageToShow(bLabyrinth ? LabyrinthLevel : 0, LabyrinthHighestReached, LabyrinthOpened, GetLabyrinthsBeaten()); }
	bool AreAllLabyrinthLevelsOpen() const { return LabyrinthRules::AreAllUnlocked(LabyrinthHighestReached, LabyrinthOpened); }
	/** The secret code: every level open for good (saved at once), no records. False = another code. */
	bool ApplyLabyrinthCode(const FString& Typed);
	/** SURVIVAL MULTIPLAYER, HOST: that map loads as a listen server (MultiRules::HostOptions); the game starts once
	 *  player 2 has joined. Anybody may join, or only with the code. Maze: the labyrinth's. In a multiplayer game already: both phones go there together. */
	void StartMultiHost(MultiRules::EMap Map, bool bOverInternet = false, bool bOpenToAnyone = false, int32 Maze = 1);
	/** Multiplayer hosted over the internet (Net/InternetPlay) rather than Wi-Fi. */
	bool IsInternetGame() const { return bInternet; }
	/** Multiplayer host: anybody may join (it stands in the lists of other phones), not only with the code. */
	bool IsPublicGame() const { return bPublic; }
	/** Multiplayer: tells the phone that joins which map to build. */
	virtual void GameWelcomePlayer(UNetConnection* Connection, FString& RedirectURL) override;
	/** SURVIVAL MULTIPLAYER, JOIN: connect to the host's phone (its address); Code: for a private game on the Wi-Fi. */
	/** Joining phone: why it is not (any longer) in the game it joined, for the MULTIPLAYER screen; empty = nothing to tell. */
	static FString JoinError;
	static void JoinMulti(UObject* WorldContext, const FString& Ip, const FString& Code = FString());
	/** This is a SURVIVAL MULTIPLAYER game (on the host; the joining phone reads ALakeGameState). */
	bool IsMulti() const { return bMulti; }
	/** CASTLE DEFENCE / LABYRINTH for two (LakeGameModeMulti.cpp): their screens come from ALakeGameState::Board. */
	bool IsMultiCastle() const { return bMulti && bCastle; }
	bool IsMultiLabyrinth() const { return bMulti && bLabyrinth; }
	/** The last day of the siege two have reached together. */
	int32 GetMultiCastleBest() const { return MultiCastleBest; }
	/** The weapons of CASTLE DEFENCE laid out on the courtyard floor, those that aren't there any more. (Two players: each phone has its own.) */
	static void LayCastlePickups(UWorld* World);
	/** The joined phone: the labyrinth two have just got out of is beaten there too. */
	static void RecordJoinedEscape(int32 Level, double Seconds);
	/** Most creatures killed together in one multiplayer game, on any map / on that one (kept with the saves). */
	int32 GetMultiBest() const { return MultiBest; }
	int32 GetMultiBestOn(MultiRules::EMap Map) const { return MultiMapKills.FindRef(MultiRules::Get(Map).Option); }
	/** "1 PLAYER: 42 kills" / "2 PLAYERS: -": the record on that map, alone or by two (every map's card shows both). */
	FString GetRecordLine(MultiRules::EMap Map, bool bTwoPlayers) const;
	/** This phone's records, as if they had been played (pictures only, nothing is saved). */
	void SetRecordsForShots();
	/** Multiplayer: still waiting for player 2. */
	bool IsWaitingForPlayer() const { return bMulti && bMultiWaiting; }
	/** tools/trailer.sh: player 2 is played by ATrailerDirector, nobody will join. */
	void StartMultiForTrailer() { bMultiWaiting = false; bTrailerPartner = true; }
	bool HasTrailerPartner() const { return bTrailerPartner; }
	/** This is a survival game (waves of 6 melee spear creatures, shop every 6 levels, highscore = kills). */
	bool IsSurvival() const { return bSurvival; }
	/** This is Survival 2 (shattered ruined arena, 6 spear enemies/wave, shop before wave 1 & after each wave, 0 EUR start, no allies). */
	bool IsSurvival2() const { return bSurvival2; }
	/** This is the Grand Castle's survival (GrandSurvival; not its multiplayer). */
	bool IsGrandCastle() const { return bGrandCastle; }
	const GrandSurvival::FRun& GetGrandRun() const { return GrandRun; }
	/** Its record (kept with the saves), and whether the game just lost has beaten it. A game with cheat codes never does. */
	const GrandSurvival::FRecord& GetGrandBest() const { return GrandBest; }
	bool IsGrandRecord() const { return bGrandCastle && bGrandRecord; }
	bool IsGrandCheated() const { return bGrandCheated; }
	/** Written big for a few seconds: a new kind comes, a minute survived ... (good or bad news); and small: what was just picked up. */
	const FString& GetGrandNews() const { return GrandNews; }
	bool IsGrandNewsGood() const { return bGrandNewsGood; }
	const FString& GetGrandTaken() const { return GrandTaken; }
	/** The red brute with the axe while he lives. */
	const class AEnemyCreature* GetGrandBoss() const;
	/** What an enemy's blow on the player is multiplied by (the Grand Castle's danger; 1 in every other mode). */
	float GetPlayerDamageFactor() const;
	void OnGrandThiefGone();
	/** Something that always lies in the same hall (GrandSurvival::Supplies). */
	struct FGrandSupply
	{
		GrandSurvival::FSupply Spec;
		FVector Feet = FVector::ZeroVector; // on the floor, castle metres
		TWeakObjectPtr<class ACastleSupply> Actor;
		TWeakObjectPtr<class AWeaponPickup> Gun; // (guns)
		bool bWasThere = false;
		float ReturnIn = 0.f;
	};
	const TArray<FGrandSupply>& GetGrandSupplies() const { return GrandSupplies; }
	/** What dead enemies left behind. */
	const TArray<TWeakObjectPtr<class ACastleSupply>>& GetGrandDrops() const { return GrandDrops; }
	/** Which slot a gun from the floor goes into when all are full. */
	static int32 GrandSlotToSwap(const FArsenal& Arsenal);
	/** One of its enemies, its feet here (world cm). */
	class AEnemyBase* PlaceGrandFoe(GrandSurvival::EFoe Kind, const FVector& Feet, float Yaw);
	/** Cheat code, tests: the clock jumps on. */
	void SkipGrandTime(float Seconds);
	/** Tests: the same game again. */
	void SetRandomSeed(int32 Seed) { Rng.Initialize(Seed); }
	/** Screenshots. */
	void SetGrandRunForShots(float Seconds, int32 Score, int32 Kills, int32 Headshots, int32 Chain, bool bRecord);
	void SayGrandNews(const FString& Text, bool bGood, float Seconds);
	/** Can the player see anything of a body standing there? */
	static bool PlayerSeesBody(const UWorld& World, const class AFPSCharacter& Player, const AActor* Body, const FVector& Feet, float Radius, float HalfHeight);
	/** This is Big Castle (survival map: waves in the halls of a torchlit castle of 2 floors, BigCastleRules). */
	bool IsBigCastle() const { return bBigCastle; }
	/** This is a Test sandbox (plain square arena with only the chosen enemies). */
	bool IsTest() const { return bTest; }
	/** This is Castle Defence (open 3D hilltop castle map, currently exploration/sandbox with no enemies). */
	bool IsCastle() const { return bCastle; }
	/** This is Labyrinth mode (3-storey stone maze, no minimap, escape the labyrinth). */
	bool IsLabyrinth() const { return bLabyrinth; }
	int32 GetLabyrinthLevel() const { return LabyrinthLevel; }
	int32 GetLabyrinthHighestReached() const { return LabyrinthRules::NormalizeReached(LabyrinthHighestReached); }
	int32 GetLabyrinthLevelsBeaten() const { return LabyrinthRules::NumBeaten(GetLabyrinthsBeaten()); }
	int32 GetLabyrinthScore() const { return LabyrinthRules::TotalScore(GetLabyrinthsBeaten()); }
	/** The best time of one player alone / of two together (0 = not beaten that way). */
	double GetLabyrinthBestTime(int32 Level) const { return LabyrinthRules::BestTimeFor(LabyrinthBestTimes, Level); }
	double GetLabyrinthTimeForTwo(int32 Level) const { return LabyrinthTimesForTwo.FindRef(LabyrinthRules::MazeOf(Level)); }
	/** What was beaten, alone or by two. */
	TArray<double> GetLabyrinthsBeaten() const { return LabyrinthRules::BeatenBy1Or2(LabyrinthBestTimes, LabyrinthTimesForTwo); }
	double GetLabyrinthElapsed() const { return LabyrinthElapsed; }
	/** What the labyrinth has just told the player ("RED KEY!", "LOCKED ..."), empty = nothing; Key = its colour (-1 = white). */
	const FString& GetLabyrinthMessage() const { return LabyrinthMessage; }
	int32 GetLabyrinthMessageKey() const { return LabyrinthMessageKey; }
	bool IsLabyrinthEscaped() const { return bLabyrinth && bLabyrinthEscaped; }
	/** The labyrinth's enemies (LabyrinthFoes): the clock they come by, how many are still to be killed, the brute with the axe while
	 *  he lives, and what is written big for a few seconds (a new kind comes / one is beaten: good news). */
	const LabyrinthFoes::FRun& GetLabyrinthFoes() const { return LabyrinthFoeRun; }
	int32 GetLabyrinthFoesLeft() const;
	const class AEnemyCreature* GetLabyrinthBrute() const;
	const FString& GetLabyrinthNews() const { return LabyrinthNews; }
	bool IsLabyrinthNewsGood() const { return bLabyrinthNewsGood; }
	/** Unlocked, or today's go at a locked one is still there. */
	bool CanStartLabyrinthLevel(int32 Level) const { return IsLabyrinthLevelOpen(Level) || CanPlayLockedLabyrinth(); }
	/** Screenshots / tests: one of them, its feet here (world cm). */
	class AEnemyCreature* PlaceLabyrinthFoe(LabyrinthFoes::EFoe Foe, const FVector& Feet, float Yaw, int32 Number = 0);
	void SkipLabyrinthTime(float Seconds) { LabyrinthFoeRun.Skip(Seconds); }
	bool IsLabyrinthNewBest() const { return bLabyrinth && bLabyrinthNewBest; }
	/** The level just escaped was a locked one: it is open now, with the next. */
	bool HasOpenedLabyrinthLevel() const { return bLabyrinth && bLabyrinthOpenedLocked; }
	/** Marks the current labyrinth level escaped, updates & saves progress, and plays the victory fanfare. */
	void CompleteLabyrinthEscape(bool bOpenVictoryNow = false);
	/** Screenshot tool: previews a recorded finish time on the grid / victory screen without modifying disk saves. */
	void SetLabyrinthPreviewForShots(int32 Level, double ElapsedSeconds, bool bAsVictory);
	/** Whose saved games LOAD offers here: only those of the map being played. */
	ESaveKind GetSaveKind() const { return bCastle ? ESaveKind::Castle : (bSurvival || bSurvival2 || bGrandCastle || bBigCastle) ? ESaveKind::Survival : ESaveKind::Lake; }
	/** The Lake days (not any of the other modes). */
	bool IsLakeCampaign() const { return !bSurvival && !bSurvival2 && !bGrandCastle && !bBigCastle && !bCastle && !bTest && !bMulti && !bLabyrinth; }
	/** The DIFFICULTY sliders count only here (user's wish); every other mode is always at the default. */
	bool HasDifficulty() const { return IsLakeCampaign() || (bCastle && !bMulti); }
	/** x every enemy's health in this mode, on top of the difficulty. */
	float EnemyHealthFactor() const { return IsLakeCampaign() ? LevelPlans::LakeHealthFactor : LevelPlans::EnemyHealthFactor; }
	const TestRules::FTestConfig& GetTestConfig() const { return TestConfig; }
	int32 GetTestTotal() const { return TestConfig.Total(); }
	/** TUTORIAL (TutorialRules): on the plain square ("?Test?Tutorial"), Game/LakeGameModeTutorial.cpp. */
	void StartTutorial();
	/** START GAME / SKIP in the tutorial: a new game on the Lake. */
	void LeaveTutorial();
	bool IsTutorial() const { return bTutorial; }
	const TutorialRules::FRun& GetTutorial() const { return Tutorial; }
	/** The player did something the tutorial may be waiting for. */
	void TutorialDo(TutorialRules::EAction Action, float Amount = 1.f);
	/** What the red arrow points at now: the weapon to take, or the nearest target still standing. */
	bool GetTutorialPlace(FVector& Out) const;
	/** NEW GAME asks for the tutorial first: no saved game, no record, never played it to the end. */
	static bool ShouldOfferTutorial();
	/** Screenshots, tests: that step begins now. */
	void GoToTutorialStep(TutorialRules::EStep Step);
	int32 GetTestKilled() const { return TestKilled; }
	/** Most creatures killed in one survival game (kept with the saves). */
	int32 GetSurvivalBest() const { return bNothingness ? NothingnessBest : SurvivalBest; }
	/** ... on the plain square instead of in the fog: no shop and no money, but the weapons of two (MultiRules::StartingArsenal), full again every wave. */
	bool IsNothingness() const { return bNothingness; }
	/** FOG alone: no weapon's DAMAGE goes past level 5 (user's wish). */
	bool IsDamageCapped() const { return bSurvival && !bNothingness && !bMulti; }
	/** Most spear enemies killed in one Survival 2 run (kept with the saves). */
	int32 GetSurvival2Best() const { return Survival2Best; }
	/** BIG CASTLE: the furthest wave and the most kills. */
	const BigCastleRules::FRecord& GetBigCastleBest() const { return BigCastleBest; }
	/** Castle Defence: current wave (1..54, the last one started; 0 before the first), the day (1..9), seconds of the
	 *  day's opening calm left (0 once its first wave came), and the two separate records. */
	int32 GetCastleWave() const { return CastleWave; }
	int32 GetCastleDay() const { return CastleDay; }
	/** The wave of the current day (1..6), 0 during the day's opening calm. */
	int32 GetCastleWaveInDay() const { return bCastlePrep || CastleWave <= 0 ? 0 : CastleSurvivalRules::WaveInDay(CastleWave); }
	bool IsCastlePrep() const { return bCastle && bCastlePrep; }
	float GetCastlePrepLeft() const { return bCastle && bCastlePrep ? FMath::Max(0.f, CastleSurvivalRules::DayPrepSeconds - CastlePrepElapsed) : 0.f; }
	/** The wave being fought is a SWIFT one (weak, fast flyers). */
	bool IsCastleSwiftWave() const { return bCastle && !bCastlePrep && CastleWave > 0 && CastleSurvivalRules::WaveInDay(CastleWave) == CastleSwiftWaveInDay; }
	int32 GetCastleSwiftWaveInDay() const { return CastleSwiftWaveInDay; }
	/** Day 9 cleared: VICTORY (the end screen shows the kills). */
	bool IsCastleVictory() const { return bCastleVictory; }
	/** Castle Defence: the swift wave of the current day (for the briefing) and whether the shop opens after this day. */
	bool CanCastleShop() const { return bCastle && CastleSurvivalRules::ShopAfterDay(CastleDay); }
	/** SAVE is offered: Lake / Survival anywhere in a game, Castle Defence only between days. */
	bool CanSave() const;
	/** The day-4 giant: still beating on the gate / broken in. */
	class AEnemyCreature* GetCastleGiant() const { return CastleGiant.Get(); }
	/** Lake day 14's bosses while they live (the HUD's bar + minimap dots); null otherwise. */
	const class AEnemyCreature* GetLakeBowGiant() const;
	const class AEnemyCreature* GetLakeBossBrute() const;
	/** Those of the Lake's fire breathers still alive (the brute comes once there are none). */
	TArray<const class AEnemyBase*> GetLakeFireFlyers() const;
	const AEnemyBase* GetLakeCrocodile() const;
	/** The lake's crocodile has come out on land (or is dead already): nothing bites in the water any more. */
	bool HasCrocodileLeftLake() const { return Finale.bCrocodileCame; }
	/** Screenshot tool. */
	void ShowBriefingForShots() { BeginBriefing(); }
	/** Counts all but N of the level's enemies as killed. */
	void LeaveEnemiesForShots(int32 N) { Waves.Killed = FMath::Max(0, Waves.Total() - N); }
	/** One of day 14's bosses, but close to the player (35 m), so that he can be seen well in the picture. */
	class AEnemyCreature* SpawnBossForShots(bool bBrute);
	void SetBowGiantForShots(class AEnemyCreature* Giant);
	/** Shop: the castle minimap (Shop::CastleMapPrice), kept for the rest of the game. */
	bool HasCastleMap() const { return bCastleMap; }
	Shop::EResult BuyCastleMap();
	/** Shop: HEAL (Shop::HealPrice: 40% of the max health), in every mode; once each time the shop comes up
	 *  (start shop, end of a day / wave), however often it is closed and opened again. */
	Shop::EResult BuyHeal();
	/** Shop: MAX HEALTH (Shop::MaxHealthCost: +10% of the max health now), in every mode, no limit. */
	Shop::EResult BuyMaxHealth();
	bool IsShopHealUsed() const { return bShopHealUsed; }
	int32 GetCastleBestKills() const { return CastleBestKills; }
	int32 GetCastleBestWave() const { return CastleBestWave; }
	/** "RECORD: day 5 reached" / "RECORD: beaten". */
	FString GetCastleRecordLine() const { return CastleSurvivalRules::RecordLine(CastleBestWave, CastleDaysBeaten); }
	/** Screenshot tool: all days beaten, SecondsPerDay each. */
	void WinCastleForShots(float SecondsPerDay);
	/** Castle days ever beaten: SURVIVAL's maps need them (UnlockRules). */
	int32 GetCastleDaysBeaten() const { return CastleDaysBeaten; }
	/** Store version with the review code typed: everything is open and the cheat codes work (else none there). */
	bool IsReviewer() const { return DayLock::IsStoreBuild() && Lock.bReviewer; }
	bool AreCodesAllowed() const { return !DayLock::IsStoreBuild() || Lock.bReviewer; }
	/** EXTRAS (every mode but the Lake): in the store version paid content, the only thing locked there (DayLock). */
	bool AreExtrasUnlocked() const { return !DayLock::IsStoreBuild() || Lock.IsOpen(); }
	/** EXTRAS is in the main menu: always, but in the store version only once Lake mission 4 is beaten. */
	bool AreExtrasShown() const { return !DayLock::IsStoreBuild() || Lock.IsShown(); }
	void ShowExtrasLocked();
	bool IsSurvivalUnlocked() const { return IsReviewer() || UnlockRules::IsSurvivalUnlocked(CastleDaysBeaten); }
	/** Store version: the price to show, and the once-a-frame look at Google Play (called by the HUD, so it also runs in the
	 *  paused menus). */
	const DayLock::FState& GetExtrasLock() const { return Lock; }
	const FString& GetFullGamePrice() const { return FullGamePrice; }
	void TickStore();
	bool IsNewCastleKillsRecord() const { return bNewCastleKillsRecord; }
	bool IsNewCastleWaveRecord() const { return bNewCastleWaveRecord; }
	/** Screenshot tool: jump straight into Castle Defence Wave N (skips the 45 s prep timer). */
	void ForceCastleWaveForShots(int32 Wave);
	/** Day 9: the Castle Defence Last Day Boss Brute comes in (public for the screenshots). */
	void SpawnCastleBossBrute();
	/** Survival / Survival 2: the last wave is dead and the next one (or the shop) comes in a moment. */
	bool IsWaveCleared() const { return (bSurvival || bSurvival2 || bBigCastle) && AllKilledTime >= 0.f; }
	/** True while the start-of-game shop is open (its button says START). */
	bool IsInStartShop() const { return bInStartShop; }
	/** A saved game was loaded and its day hasn't begun yet: the briefing has a SHOP button (user's wish), as there was one between the days. */
	bool HasShopBeforeDay() const { return bShopBeforeDay && MatchState == ELakeMatchState::Briefing; }
	void ShowMenuCameraForShots() { ShowMenuCamera(GetWorld()->GetFirstPlayerController()); }
	/** START in the start shop: on to the level 1 briefing (Lake) or straight into the arena. */
	void LeaveStartShop();
	/** Before the start shop a new Lake game asks for this choice (EMenuScreen::SpecialChoice, world paused): one special item for half of the
	 *  days, or none until the last day (SpecialRules). It goes on to the start shop, or (the gear kept: PLAY DAY 1) the briefing. */
	bool IsChoosingSpecial() const { return bChoosingSpecial; }
	void ChooseSpecial(SpecialRules::EPlan Plan, EWeapon Item, int32 Way = 0);
	const SpecialRules::FChoice& GetSpecialChoice() const { return Special; }
	/** CONTINUE on the briefing: the level starts (in a new Lake game HOW TO PLAY comes in between, its START calls this again). */
	void ContinueFromBriefing();
	/** The special item LANDMINES (user's wish): after the briefing the player walks about the empty map with nothing but landmines and
	 *  marks places; those are where mines lie in the NEXT mission. DONE: back to the start, and this mission begins. */
	bool HasLandmines() const;
	bool IsPlanting() const { return MatchState == ELakeMatchState::Planting; }
	void BeginPlanting();
	void FinishPlanting();
	/** A place is marked at Metres (the map's frame, Z = the floor's height), or the mark close to it is taken away again. */
	MineRules::ETap MarkMine(const FVector& Metres);
	/** Screenshot tool: as if this item had been chosen. */
	void SetSpecialForShots(EWeapon Item, int32 Way);
	void StopPlantingForShots();
	/** Where mines lie this mission (at its start), and the places marked for the next one. */
	const TArray<FVector>& GetMineSpots() const { return MineSpots; }
	const TArray<FVector>& GetMineMarks() const { return MineMarks; }
	/** How many can be marked before one mission. */
	int32 GetMaxMarks() const { return MineRules::PerMissionOf(Special.MinesHidden()); }
	void OnPlayerDied();
	void OnEnemyKilled(AEnemyBase* Enemy);
	/** Lake: the machine gunner died; he stays gone until a play starts again from day 1. */
	void OnGunnerFell() { bGunnerFallen = true; }
	/** The player took one of the two free guns: it never lies there again in this play. */
	void OnStartGunTaken(EWeapon Weapon) { StartGunsTaken |= PickupRules::StartGunBit(Weapon); }
	bool HasGunnerFallen() const { return bGunnerFallen; }
	/** On which missions the two allies help in this play. */
	const FLakeAllies& GetAllies() const { return Allies; }

	ELakeMatchState GetMatchState() const { return MatchState; }
	int32 GetKills() const { return Kills; }
	/** The player's own killing blow has fallen since this Lake day began (allies' kills don't count). */
	bool HasPlayerKilledToday() const { return bPlayerKilledToday; }
	/** Time played and headshot kills of this play (the Lake's VICTORY screen). */
	const FRunStats& GetRunStats() const { return RunStats; }
	/** Euros earned this game (Rewards::Payout per creature), minus what was spent in the shop. */
	int32 GetEuros() const { return Euros; }
	int32& GetEurosMutable() { return Euros; }
	/** The score: euros earned by killing this game (spending never lowers it). */
	int32 GetScore() const { return Score; }
	const FDayClock& GetDayClock() const { return DayClock; }
	/** The level's waves and how far through them the player is. */
	const FWaveRun& GetWaves() const { return Waves; }
	/** The minimap shows the enemies now (the last few of a wave). */
	bool RevealsEnemies() const { return Waves.RevealsEnemies(GetAliveCounted(), SpawnQueue.Num() == 0); }
	/** Seconds since the last enemy of the level was killed (< 0: not yet). */
	float GetAllKilledTime() const { return AllKilledTime; }
	/** Levels beaten in this game (the one on the end-of-level screen counts). */
	int32 LevelsBeaten() const { return MatchState == ELakeMatchState::DayEnd ? DayClock.Day : DayClock.Day - 1; }
	/** Shop: the soldier for the next level (AllyRules::HirePrice; in the start shop: for level 1). */
	Shop::EResult HireAlly();
	bool IsAllyHired() const; // or there already, before a loaded day begins

	/** NEXT DAY: day + 1, back at the spawn point, guns refilled, a fresh wave of creatures. */
	void NextDay();
	/** New Game+ (the Lake only): after Day 14's Victory, replay from Day 1 keeping all weapons and money. */
	void ReplayFromDay1();
	bool IsLakeVictory() const { return bLakeVictory; }
	bool IsBossVictoryBanner() const { return bBossVictoryBanner; }
	/** That day starts now (NEXT DAY, code skipDay<N>): back at the spawn point, guns refilled, a fresh wave. */
	void GoToDay(int32 Day);
	/** A code typed in the CODES menu. Returns what happened, for the screen. */
	FString ApplyCode(const FString& Typed);
	/** SAVE: health, money, day and weapons under the typed name. */
	bool SaveGame(const FString& Name);
	/** What that save keeps. */
	FLakeSaveEntry MakeSave(const AFPSCharacter& Player, const FString& Name) const;
	/** LOAD: that saved game, starting its day from the beginning at the spawn point. */
	bool LoadGame(int32 Index);
	/** The same with a save at hand, for the map being played. */
	void ApplySave(const FLakeSaveEntry& Entry);
	/** CONTINUE (main menu): loads the newest Lake save. */
	bool ContinueLake();
	/** The save CONTINUE would load, for its button: "Mission 5 - name" (empty = no Lake save yet). */
	const FString& GetContinueLabel() const { return ContinueLabel; }
	TArray<FLakeSaveEntry> GetSaves() const;
	/** Screenshot tool: end the day now with some money to spend. */
	void EndDayForShots(int32 Bonus) { Euros += Bonus; EndDay(); }
	void EndCastleDayForTests(int32 Day) { CastleDay = Day; EndCastleDay(); }
	int32 GetAliveEnemies() const;
	int32 GetAlive(EEnemyKind Kind) const;
	/** Living enemies of the level's waves (bCountsForLevel; not the archers in the hut). */
	int32 GetAliveCounted() const;
	/** Archers of the hut on chicken legs still to be killed (0 on days without them, and on day 14). */
	int32 GetHutArchersLeft() const { return Garrison.Left(); }
	/** Snapshot of mode / player HP / remaining enemies for background music selection. */
	FMusicStateInput GetMusicState() const;
	/** A multiplayer map's track: its own, as in the game for one. */
	static EMusicMode MusicModeOf(MultiRules::EMap Map);
	/** An enemy spawned by another one (a slime's split): tracked like the rest (minimap, TEST mode's end). */
	void RegisterEnemy(AEnemyBase* Enemy) { if (Enemy) { Enemies.Add(Enemy); } }
	/** Every living enemy (for the minimap). */
	const TArray<TObjectPtr<AEnemyBase>>& GetEnemies() const { return Enemies; }
	AAllySoldier* GetAlly() const { return Ally; }
	/** Best score so far (all games, kept with the saves); shown big in the main menu. */
	const FHighscore& GetHighscore() const { return Highscore; }
	/** This game just set a new highscore (the end-of-level and death screens say so). */
	bool IsNewHighscore() const { return bNewHighscore; }
	/** "+100 €" texts over the creatures just killed (drawn by the HUD). */
	const TArray<Rewards::FKillPopup>& GetKillPopups() const { return KillPopups; }
	/** Seconds since the player died (menu appears after a short pause). */
	float GetTimeDead() const { return MatchState == ELakeMatchState::Dead ? GetWorld()->GetTimeSeconds() - DeathTime : 0.f; }
	bool IsMenuVisible() const
	{
		return bPaused || MatchState == ELakeMatchState::Menu || MatchState == ELakeMatchState::Briefing || MatchState == ELakeMatchState::DayEnd
			|| (MatchState == ELakeMatchState::Dead && GetTimeDead() > 1.5f);
	}

	/** Pause (the || button): the world stops, the pause menu shows (CONTINUE / SAVE / LOAD / SETTINGS / EXIT). */
	void SetPaused(bool bPause);
	bool IsPaused() const { return bPaused; }
	/** EXIT in the pause menu: back to the main menu (the map reloads, nothing kept). */
	void ExitToMainMenu();

	virtual void BeginPlay() override;

private:
	void BeginTutorial(class AFPSCharacter& Player);
	void TickTutorial(float DeltaSeconds);
	/** The targets, weapons and buttons this step needs. */
	void SetUpTutorialStep();
	void EndTutorial();
	/** A place on the ground that far (cm) from the player in direction Dir, Right = to the right of it. */
	FVector TutorialSpot(const class AFPSCharacter& Player, const FVector& Dir, float Ahead, float Right, float& OutYawToPlayer) const;
	/** The direction nearest to where the player looks in which all these places (ahead, right; cm) are inside the square and in plain sight. */
	FVector TutorialDirection(const class AFPSCharacter& Player, TConstArrayView<FVector2D> Places, float SlideCm = 0.f) const;
	void PlaceTutorialTargets(const class AFPSCharacter& Player, TConstArrayView<FVector2D> Places, float SlideCm = 0.f);
	bool bTutorial = false;
	TutorialRules::FRun Tutorial;
	/** The player as they were a frame ago: what changed is what they did. */
	struct FTutorialWatch
	{
		FRotator View = FRotator::ZeroRotator;
		FVector At = FVector::ZeroVector;
		bool bInAir = false, bTurning = false, bReloading = false, bDashing = false;
		int32 Slot = 0, C4 = 0, Grenades = 0;
	};
	FTutorialWatch TutorialWatch;
	/** One enemy: in the fog across the lake from the starting point (or wherever From says), on the ground at GroundXY (metres, lake-local), or
	 *  At (a flyer's passenger). */
	AEnemyBase* SpawnEnemy(EEnemyKind Kind, EEnemyVariant Variant = EEnemyVariant::Normal, bool bCounted = false, float FlyHeightMetres = 0.f,
		bool bFlyerClimbsBack = true, const FVector* At = nullptr, const FVector2D* GroundXY = nullptr, ESpawnFrom From = ESpawnFrom::Start);
	/** Day 1's first wave (FWave::bOpening) is put on the map at once, before the player can move. */
	void SpawnOpeningWave();
	/** One unit of a wave (a single enemy, or 3 flyers whose lowest carries a passenger). Returns how many were placed. */
	int32 SpawnUnit(const FSpawnUnit& Unit);
	/** The rifle and the shotgun on the grass near the player spawn, those never taken yet (each Lake day afresh). One that
	 *  was taken and left lying somewhere is gone the next day. */
	void LayStartGuns();
	/** The one level he helps on (FLakeAllies): the fighter across the lake (any old one goes). */
	void SpawnFighter(int32 Day);
	/** The machine gunner behind the player (his days, until he falls), or gone (bOn false). */
	void SetGunner(bool bOn);
	/** A snake coming up out of the lake near the player (SpawnRules::FLakeSnakeClock). */
	bool SpawnLakeSnake();
	void ShowMenuCamera(APlayerController* PC);
	/** Fresh level: its waves, the snake clocks, the fighter (level 4), the hired soldier; then its briefing. */
	void StartDay(int32 Day, bool bBriefing = true);
	void ShowSpecialChoice(bool bShopAfter = false);
	void OpenStartShop();
	/** The special items for this day: over ones taken away, due ones handed over or laid near the spawn, all refilled. */
	void PrepareSpecials(int32 Day);
	/** Something to take, lying AheadCm / RightCm from the player's spawn point. */
	AWeaponPickup* PlacePickup(EWeapon Weapon, float AheadCm, float RightCm, int32 Bullets = 0);
	void BeginBriefing();
	void EndDay();
	/** The score so far against the highscore (a level beaten, death, leaving the game). */
	void RecordScore();
	/** Removes all creatures and explosives (new day / loaded game). */
	void ClearField();
	void SetMenuModeAll(bool bMenu);
	void UpdateSun();
	/** Survival: the level's group of 6 melee spear creatures round the field. */
	void SpawnSurvivalGroup(int32 Level);
	void TickSurvival(float DeltaSeconds);
	/** Survival: records the kills as the best if they beat it. */
	void OfferSurvivalBest();
	/** Multiplayer: waits for player 2, then the survival waves; dead players come back at the next level. */
	void TickMulti(float DeltaSeconds);
	/** Multiplayer: the next level for both (the dead come back, guns refilled). */
	void MultiNextLevel();
	void OfferMultiBest();
	/** Mirrors what the joining phone's HUD needs into ALakeGameState. */
	void UpdateGameState();
	TArray<class AFPSCharacter*> GetPlayerCharacters() const;
	/** Survival 2: spawns 6 spear enemies in the ruined arena, ticks wave completion -> shop, records best kills. */
	void SpawnSurvival2Wave(int32 Wave);
	void TickSurvival2(float DeltaSeconds);
	void OfferSurvival2Best();
	/** BIG CASTLE (LakeGameModeBigCastle.cpp): a wave out of sight in the halls round the player, its end -> shop, the two records. */
	void SpawnBigCastleWave(int32 Wave);
	void TickBigCastle(float DeltaSeconds);
	void OfferBigCastleRecord();
	/** GRAND CASTLE's survival (LakeGameModeGrandCastle.cpp). */
	void BeginGrandSurvival(class AFPSCharacter& Player);
	void TickGrandSurvival(float DeltaSeconds);
	void OnGrandKill(class AEnemyBase& Enemy);
	void OfferGrandRecord();
	void LayGrandSupplies();
	void TickGrandSupplies(const class ALakeWorld& Lake, class AFPSCharacter& Player, const FVector& Feet, int32 Floor, float DeltaSeconds);
	/** True: taken (false: no use for it now, it stays). */
	bool TakeGrandSupply(class AFPSCharacter& Player, GrandSurvival::ESupply Kind);
	/** A place out of sight for one of that kind, in InOutRoom (INDEX_NONE: it picks the hall). */
	bool FindGrandSpot(const class ALakeWorld& Lake, const class AFPSCharacter& Player, GrandSurvival::EFoe Kind, const AActor* Ignore, int32& InOutRoom, FVector& OutFeet);
	/** Test: spawns one chosen enemy at its plain-square spot (no passengers, no extras). */
	AEnemyBase* SpawnTestEnemy(const TestRules::FTestSpawn& Spawn);
	void TickTest(float DeltaSeconds);
	/** Castle Defence: floor weapons, two permanent allies (Machine Gunner + Shotgun Fighter), mountain flyer waves & dual records. */
	void SpawnCastlePickups();
	void SpawnCastleAllies();
	void StartCastleWave(int32 Wave);
	/** A day's opening calm (DayPrepSeconds), then its 6 waves (also NEXT DAY after the shop, and the skip code). */
	void StartCastleDay(int32 Day);
	/** The day's last wave is all dead: the shop (after day 3 / 5), VICTORY (day 9) or straight on to the next day. */
	void EndCastleDay();
	/** After a mission / castle day won: RATE THE GAME over its end screen, if it is time for that (RateApp::ShouldAsk). */
	void AskForRating(int32 Day);
	/** Day 4: the giant at the Great Hall's back gate (CastleSurvivalRules::GiantGateSpotXY). */
	/** Where a giant (or the boss brute) of the castle appears: OutsideXY by the gate, or down in the cellar when the player
	 *  is out there on the roof terrace. */
	FVector CastleGiantStart(const class ALakeWorld& Castle, const FVector2D& OutsideXY, float HalfHeightCm) const;
	void SpawnCastleGiant();
	/** Lake Day 14 (FLakeFinale): the 6 m "Giant with bow" walks out of the woods as the day starts; once he is dead the
	 *  fire breathers come, and once those are dead the castle's boss brute with his axe; once he is dead the crocodile
	 *  comes out of the lake, and its death wins the day. */
	void SpawnLakeBowGiant();
	bool SpawnLakeBossBrute();
	/** The fire breathers who come before him, side by side over the trees. */
	bool SpawnLakeFireFlyers();
	void TickLakeFinale(float DeltaSeconds);
	/** How many of the day's enemies came from all round the map (SpawnRules::ChooseAroundEntry). */
	int32 CameAround = 0;
	SpawnRules::FCloseShare CloseShare;
	/** ESpawnFrom::AcrossFive: how many of the five that come side by side are still to be placed. */
	int32 FiveLeft = 0;
	/** One of the two, hidden in the fog, walking out at the player. */
	class AEnemyCreature* SpawnBossAcross(bool bBrute);
	/** The archers in the hut on chicken legs (HutArcherRules): the dead replaced, until all of the day's have
	 *  come, day 14 until the day is won. */
	void TickHutArchers(float DeltaSeconds);
	/** Lake Day 14, the brute is dead: the enemies run off into the woods (those in the hut hide there). */
	void SendLakeEnemiesAway();
	/** Those who ran off are gone once they are deep in the fog. */
	void RemoveFledEnemies();
	/** Then the crocodile comes out of the lake, behind the player if it can. */
	bool SpawnLakeCrocodile();
	class AEnemyCreature* SpawnCastleFlyer(const CastleSurvivalRules::FCastleFlyerSpawn& Spec, int32 Wave);
	/** Days 7 and 8: the fire breathers rise out of the closed yard. */
	void SpawnFireFlyers(int32 Count);
	void TickCastle(float DeltaSeconds);
	void OfferCastleRecords();
	/** Labyrinth: ticks elapsed escape timer and detects stepping into the Golden Exit Portal Archway. */
	void TickLabyrinth(float DeltaSeconds);
	/** Its enemies: they come by the clock out of sight not far away, and those left behind come round again (LakeGameModeLabyrinth.cpp). */
	void BeginLabyrinthFoes(AFPSCharacter& Player);
	void TickLabyrinthFoes(const ALakeWorld& Lake, const TArray<AFPSCharacter*>& Players, float DeltaSeconds);
	/** What opens, is taken or locked in there is written on the screen and heard. */
	void TellLabyrinthEvents(const ALakeWorld& Lake, const LabyrinthLayout::FRun::FEvents& Events, const FVector& Where);
	void SayLabyrinthNews(const FString& Text, bool bGood, float Seconds);
	/** A place for a body this big (cm), MinSteps..MaxSteps cells from the player on foot, that the player can't see. */
	bool FindLabyrinthSpot(const ALakeWorld& Lake, const TArray<AFPSCharacter*>& Players, float Radius, float HalfHeight, bool bFly, const AActor* Ignore, FVector& OutFeet);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AEnemyBase>> Enemies;
	UPROPERTY(Transient) TObjectPtr<class AAllyFighter> Fighter;
	UPROPERTY(Transient) TObjectPtr<AAllyGunner> Gunner;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> MenuCamera;

	/** The soldier, when hired in the shop (AllyRules::HirePrice): placed next to the player for one level. */
	UPROPERTY(Transient)
	TObjectPtr<AAllySoldier> Ally;
	void SpawnAlly();

	TArray<Rewards::FKillPopup> KillPopups;
	FHighscore Highscore;
	bool bNewHighscore = false;
	ELakeMatchState MatchState = ELakeMatchState::Menu;
	bool bAutoStart = false;
	bool bSurvival = false;
	bool bNothingness = false; // (with bSurvival)
	bool bSurvival2 = false;
	bool bGrandCastle = false;
	bool bBigCastle = false;
	bool bTest = false;
	bool bCastle = false;
	bool bLabyrinth = false;
	int32 LabyrinthLevel = 1;
	int32 LabyrinthHighestReached = 1;
	int32 LabyrinthHighestBeaten = 0;
	TArray<double> LabyrinthBestTimes;
	TMap<int32, double> LabyrinthTimesForTwo; // by maze
	TArray<int32> LabyrinthOpened;
	int32 LabyrinthLockedPlayDay = 0;
	bool bLabyrinthOpenedLocked = false;
	double LabyrinthElapsed = 0.0;
	FString LabyrinthMessage;
	int32 LabyrinthMessageKey = -1;
	float LabyrinthMessageLeft = 0.f;
	bool bLabyrinthEscaped = false;
	float LabyrinthEscapeBanner = -1.f;
	bool bLabyrinthNewBest = false;
	LabyrinthFoes::FRun LabyrinthFoeRun;
	float LabyrinthFoeWait = 0.f;
	int32 LabyrinthFoeNumber = 0;
	FString LabyrinthNews;
	float LabyrinthNewsLeft = 0.f;
	bool bLabyrinthNewsGood = false;
	struct FLabyrinthTrack
	{
		TWeakObjectPtr<class AEnemyCreature> Foe;
		int32 Cell = INDEX_NONE;
		float InCell = 0.f, Lost = 0.f;
	};
	TArray<FLabyrinthTrack> LabyrinthTracks;
	bool bMulti = false;
	bool bPublic = false;  // open to anyone
	bool bPrivate = false; // only with its code
	bool bInternet = false; // ("?Internet": hosted over the internet, Net/InternetPlay)
	bool bMultiWaiting = false;
	bool bTrailerPartner = false;
	// CASTLE DEFENCE and LABYRINTH for two (LakeGameModeMulti.cpp).
	/** Waiting for player 2, and the whole labyrinth. True: nothing else this frame. */
	bool TickMultiTogether(float DeltaSeconds);
	void TickMultiLabyrinth(float DeltaSeconds);
	/** Everybody living gets this share of the full health; the fallen are back at the start. */
	void MultiHealAndRevive(float HealShare);
	void FillMultiBoard(class ALakeGameState& GS) const;
	void OfferMultiCastleBest();
	TArray<AFPSCharacter*> GetLivingPlayers() const;
	int32 MultiCastleBest = 0;
	float MultiFallenSeconds = 0.f;
	FLowHealthRegen MultiRegen[MultiRules::MaxPlayers];
	float MultiWaitTime = 0.f;
	int32 MultiBest = 0;
	TMap<FString, int32> MultiMapKills;
	TestRules::FTestConfig TestConfig;
	TArray<TestRules::FTestSpawn> TestSpawnQueue;
	float TestSpawnDelay = 0.f;
	int32 TestKilled = 0;
	int32 SurvivalBest = 0;
	int32 NothingnessBest = 0;
	int32 Survival2Best = 0;
	BigCastleRules::FRecord BigCastleBest;
	/** Who stands still without seeing the player, since when and where (BigCastleRules::StuckSeconds). */
	struct FBigCastleTrack { TWeakObjectPtr<class AEnemyBase> Foe; FVector At = FVector::ZeroVector; float Still = 0.f; };
	TArray<FBigCastleTrack> BigCastleTracks;
	GrandSurvival::FRun GrandRun;
	GrandSurvival::FRecord GrandBest;
	bool bGrandRecord = false;
	TArray<FVector> GrandHallMiddles; // a free place in every hall (feet, metres), found once
	bool bGrandCheated = false;
	struct FGrandWaiting
	{
		GrandSurvival::EFoe Kind;
		int32 Room = INDEX_NONE;
	};
	TArray<FGrandWaiting> GrandQueue; // coming, not in the castle yet
	float GrandWait = 0.f;
	int32 GrandNumber = 0;
	struct FGrandTrack
	{
		TWeakObjectPtr<class AEnemyBase> Foe;
		FVector At = FVector::ZeroVector;
		float Still = 0.f, Lost = 0.f;
	};
	TArray<FGrandTrack> GrandTracks;
	TArray<FGrandSupply> GrandSupplies;
	TArray<TWeakObjectPtr<class ACastleSupply>> GrandDrops;
	TArray<TWeakObjectPtr<class AWeaponPickup>> GrandLeftGuns;
	FString GrandNews, GrandTaken;
	float GrandNewsLeft = 0.f, GrandTakenLeft = 0.f;
	bool bGrandNewsGood = false;
	int32 CastleWave = 0;
	int32 CastleBestKills = 0;
	int32 CastleBestWave = 0;
	int32 LakeLevelsBeaten = 0;
	int32 CastleDaysBeaten = 0;
	/** Saves the unlock-chain progress when Level (Lake) / Day (castle) beats the best so far. */
	void OfferLakeLevelBeaten(int32 Level);
	void OfferCastleDayBeaten(int32 Day);
	DayLock::FState Lock;
	FString FullGamePrice; // empty until Google Play has told it
	void SaveLock();
	/** Store version: the wait (DayLock::WaitDays) for EXTRAS begins once Lake mission 4 is beaten. True = it began now. */
	bool BeginExtrasWait();
	bool bNewCastleKillsRecord = false;
	bool bNewCastleWaveRecord = false;
	float CastlePrepElapsed = 0.f;
	int32 CastleDay = 1;
	bool bCastlePrep = true;
	int32 CastleSwiftWaveInDay = 1;
	bool bFireFlyersCame = false; // (this day)
	/** Lake day 14: its fire breathers' model, there before they come. */
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> FireFlyerAssets;
	bool bCastleBossCame = false; // (this day)
	int32 CastleWaveSize = 0;
	int32 CastleGiantsToCome = 0; // this day's giants still to come in through the gate, one after the other
	float CastleGiantDelay = 0.f;
	bool bCastleVictory = false;
	bool bLakeVictory = false;
	bool bBossVictoryBanner = false;
	bool bCastleMap = false;
	bool bShopHealUsed = false;
	FLowHealthRegen LowHealthRegen;
	TWeakObjectPtr<class AEnemyCreature> CastleGiant; // (the last one that came)
	TWeakObjectPtr<class AEnemyCreature> CastleBossBrute;
	TWeakObjectPtr<class AEnemyCreature> LakeBowGiant;
	TWeakObjectPtr<class AEnemyCreature> LakeBossBrute;
	TArray<TWeakObjectPtr<class AEnemyCreature>> LakeFireFlyers;
	FLakeFinale Finale;
	TWeakObjectPtr<class ACrocodileEnemy> LakeCrocodile;
	FHutGarrison Garrison;
	int32 HutArchersCame = 0;
	TWeakObjectPtr<class AEnemyCreature> HutArchers[HutArcherRules::Total];
	float CastleWaveElapsed = 0.f;
	TArray<CastleSurvivalRules::FCastleFlyerSpawn> CastleSpawnQueue;
	float CastleSpawnDelay = 0.f;
	int32 Kills = 0;
	bool bPlayerKilledToday = false;
	FRunStats RunStats;
	bool bGunnerFallen = false;
	int32 StartGunsTaken = 0; // PickupRules::StartGunBit
	FLakeAllies Allies;
	FString ContinueLabel;
	int32 Euros = 0;
	int32 Score = 0;
	FDayClock DayClock;
	FWaveRun Waves;
	/** Units of the current wave still to be placed (a few at a time). */
	TArray<FSpawnUnit> SpawnQueue;
	float SpawnDelay = 0.f;
	float AllKilledTime = -1.f;
	/** The soldier bought in the shop: joins at the start of the next level (in the start shop: level 1). */
	bool bAllyHired = false;
	/** A save to load once the new game has started (LOAD from the death / main menu reloads the map). */
	int32 PendingLoad = INDEX_NONE;
	/** Forest snakes (not part of the waves): the old clock, as always. */
	SpawnRules::FClock SnakeClock;
	SpawnRules::FLakeSnakeClock LakeSnakeClock;
	SpawnRules::FNightMosquitoClock NightMosquitoClock;
	/** The Lake castle's spiders (LakeCastleNav::FNest): two every 30 s while the player is on its ground storey. */
	void TickCastleSpiders(float DeltaSeconds);
	LakeCastleNav::FNest CastleNest;
	TArray<TWeakObjectPtr<AEnemyBase>> CastleSpiders;
	bool bPaused = false;
	bool bInStartShop = false;
	bool bShopBeforeDay = false;
	SpecialRules::FChoice Special;
	bool bChoosingSpecial = false;
	bool bShopAfterChoice = false; // the start shop comes once the special item is chosen
	/** A new Lake game: its first briefing goes on to EMenuScreen::HowToPlay before the mission starts. */
	bool bHowToPlayDue = false;
	/** LANDMINES: where they lie this mission (metres; Z = the floor's height) and where in the next; marking is still to come after the briefing. */
	TArray<FVector> MineSpots;
	TArray<FVector> MineMarks;
	bool bMinesDue = false;
	bool bMinesLaid = false; // this mission's are on the map
	void LayMines();
	void ShowMarks();
	/** Where mines lie when Day starts, as things are now: the marked places, and of the invisible ones those left over too. */
	TArray<FVector> MinesOn(int32 Day) const;
	/** BARRELS that stay: those standing when this mission began (a save in the middle of it goes back there). */
	TArray<FVector4> DayBarrels;
	float DeathTime = 0.f;
	float MenuPan = 0.f;
	int32 PerfFrames = 0;
	float PerfTime = 0.f;
	float PerfWorst = 0.f;
	FRandomStream Rng;
};
