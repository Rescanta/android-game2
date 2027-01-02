#include "Game/LakeGameMode.h"
#include "Net/InternetPlay.h"
#include "Net/WifiPlay.h"
#include "Player/Barrel.h"
#include "Player/Landmine.h"
#include "Player/AllySoldier.h"
#include "Ally/AllyGunner.h"
#include "Enemy/TreeEnemy.h"
#include "Enemy/SlimeEnemy.h"
#include "Enemy/CrocodileEnemy.h"
#include "Enemy/SpiderEnemy.h"
#include "Enemy/MosquitoEnemy.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SnakeEnemy.h"
#include "Game/GameSettings.h"
#include "Game/FpsTestDirector.h"
#include "Game/LakeShotDirector.h"
#include "Game/TrailerDirector.h"
#include "Game/LakeGameState.h"
#include "Game/MultiRules.h"
#include "Game/Rewards.h"
#include "Game/Shop.h"
#include "Game/SpawnRules.h"
#include "Game/Survival2Rules.h"
#include "Game/SurvivalRules.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Engine/GameViewportClient.h"
#include "RHI.h"
#include "RenderCore.h"
#include "UnrealClient.h"
#include "Audio/GameAudio.h"
#include "Ally/AllyFighter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "Player/FPSPlayerController.h"
#include "Player/WeaponPickup.h"
#include "Player/Explosives.h"
#include "Store/RateApp.h"
#include "Store/StoreBilling.h"
#include "UI/FPSHUD.h"
#include "World/BigCastleLayout.h"
#include "World/LabyrinthThemes.h"
#include "World/CastleLayout.h"
#include "World/CastleNav.h"
#include "World/ChickenHut.h"
#include "World/Crocodile.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeWorld.h"

namespace LakeGameModeLocal
{
	/** The user's Meshy enemies of Dec 2026 (slime, anaconda, mosquito, twisted tree), deferred: FinishSpawning is
	 *  the caller's. Null for the other kinds. */
	AEnemyBase* SpawnMeshyKind(UWorld* World, EEnemyKind Kind, const FTransform& At, ESpawnActorCollisionHandlingMethod Handling, FRandomStream& Rng)
	{
		switch (Kind)
		{
		case EEnemyKind::Slime:
			if (ASlimeEnemy* Slime = World->SpawnActorDeferred<ASlimeEnemy>(ASlimeEnemy::StaticClass(), At, nullptr, nullptr, Handling))
			{
				Slime->SetGeneration(0);
				return Slime;
			}
			return nullptr;
		case EEnemyKind::Anaconda:
			if (ASnakeEnemy* Snake = World->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), At, nullptr, nullptr, Handling))
			{
				Snake->MakeAnaconda();
				return Snake;
			}
			return nullptr;
		case EEnemyKind::Mosquito:
			if (AMosquitoEnemy* Mosquito = World->SpawnActorDeferred<AMosquitoEnemy>(AMosquitoEnemy::StaticClass(), At, nullptr, nullptr, Handling))
			{
				Mosquito->SetFlyHeight(Rng.FRandRange(MosquitoRules::MinFlyMetres, MosquitoRules::MaxFlyMetres));
				return Mosquito;
			}
			return nullptr;
		case EEnemyKind::Sentinel:
			if (ATreeEnemy* Tree = World->SpawnActorDeferred<ATreeEnemy>(ATreeEnemy::StaticClass(), At, nullptr, nullptr, Handling))
			{
				Tree->MakeSentinel();
				return Tree;
			}
			return nullptr;
		case EEnemyKind::Spider:
			return World->SpawnActorDeferred<ASpiderEnemy>(ASpiderEnemy::StaticClass(), At, nullptr, nullptr, Handling);
		default:
			return nullptr;
		}
	}

	/** How far above the ground a new enemy of this kind starts (flyers up at their height). */
	float SpawnLift(const AEnemyBase* Enemy)
	{
		if (const AMosquitoEnemy* Mosquito = Cast<AMosquitoEnemy>(Enemy))
		{
			return Mosquito->GetFlyHeightCm();
		}
		return 0.f;
	}
}

DEFINE_LOG_CATEGORY_STATIC(LogLakeGame, Log, All);

ALakeGameMode::ALakeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AFPSCharacter::StaticClass();
	PlayerControllerClass = AFPSPlayerController::StaticClass();
	HUDClass = AFPSHUD::StaticClass();
	GameStateClass = ALakeGameState::StaticClass();
}

void ALakeGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// "?NewGame" (used when restarting after death) skips the menu.
	bAutoStart = UGameplayStatics::HasOption(Options, TEXT("NewGame"));
	bSurvival = UGameplayStatics::HasOption(Options, TEXT("Survival"));
	bSurvival2 = UGameplayStatics::HasOption(Options, TEXT("Survival2"));
	bGrandCastle = UGameplayStatics::HasOption(Options, TEXT("GrandCastle"));
	bBigCastle = UGameplayStatics::HasOption(Options, TEXT("BigCastle"));
	bTest = UGameplayStatics::HasOption(Options, TEXT("Test"));
	bCastle = UGameplayStatics::HasOption(Options, TEXT("Castle"));
	bLabyrinth = UGameplayStatics::HasOption(Options, TEXT("Labyrinth"));
	bMulti = UGameplayStatics::HasOption(Options, TEXT("Multi"));
	bTutorial = false;
	if (bLabyrinth)
	{
		bSurvival = false;
		bSurvival2 = false;
		bGrandCastle = false;
		bBigCastle = false;
		bTest = false;
		bCastle = false;
		LabyrinthLevel = LabyrinthRules::LevelOf(FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("LabyrinthLevel"), 1), 1, LabyrinthRules::TotalLevels)); // (the option is the maze)
	}
	else if (bGrandCastle || bBigCastle)
	{
		bSurvival = false;
		bSurvival2 = false;
		bTest = false;
		bCastle = false;
	}
	else if (bSurvival2)
	{
		bSurvival = false;
		bTest = false;
		bCastle = false;
	}
	else if (bCastle)
	{
		bSurvival = false;
		bTest = false;
	}
	else if (bTest)
	{
		bSurvival = false;
		TestConfig = TestRules::FTestConfig::FromOptionString(UGameplayStatics::ParseOption(Options, TEXT("TestCounts")));
		bTutorial = UGameplayStatics::HasOption(Options, TEXT("Tutorial"));
	}
	// SURVIVAL MULTIPLAYER: survival waves on whichever map the host chose (ALakeWorld::MultiMapOf reads the same options).
	bMulti = bMulti && bSurvival;
	if (bMulti)
	{
		// CASTLE DEFENCE and the LABYRINTH by two: their own rules, not the survival waves (LakeGameModeMulti.cpp).
		const FString Option = UGameplayStatics::ParseOption(Options, TEXT("MultiMap"));
		const MultiRules::EMap Map = MultiRules::FromOption(Option);
		bCastle = Map == MultiRules::EMap::CastleDefence;
		bLabyrinth = Map == MultiRules::EMap::Labyrinth;
		bSurvival = !MultiRules::HasOwnRules(Map);
		if (bLabyrinth)
		{
			LabyrinthLevel = LabyrinthRules::LevelOf(FMath::Clamp(MultiRules::MazeFromOption(Option), 1, LabyrinthRules::TotalLevels));
		}
	}
	bNothingness = bSurvival && !bMulti && UGameplayStatics::HasOption(Options, TEXT("Nothingness"));
	bMultiWaiting = bMulti;
	bInternet = bMulti && UGameplayStatics::HasOption(Options, TEXT("Internet"));
	bPublic = bMulti && UGameplayStatics::HasOption(Options, TEXT("Public"));
	bPrivate = bMulti && UGameplayStatics::HasOption(Options, TEXT("Private"));
	FGameSettings::Get().bDifficultyApplies = HasDifficulty();
	// "?Load=N": LOAD chosen from the death / main menu; the save is applied once the game has started.
	if (UGameplayStatics::HasOption(Options, TEXT("Load")))
	{
		PendingLoad = UGameplayStatics::GetIntOption(Options, TEXT("Load"), INDEX_NONE);
	}
	Rng.Initialize(int32(FPlatformTime::Cycles()));
}

void ALakeGameMode::BeginPlay()
{
	Super::BeginPlay();
	AGameAudio::Get(GetWorld()); // starts the music
	if (bInternet)
	{
		FInternetPlay::Get().Host(bPublic); // (PLAY AGAIN: still the same room)
	}
	else
	{
		FInternetPlay::Get().Stop();
	}
	if (bMulti && !bInternet && (bPublic || bPrivate))
	{
		FWifiPlay::Get().Host(bPublic);
	}
	else
	{
		FWifiPlay::Get().Stop();
	}
	if (const ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Highscore.Score = Saves->BestScore;
		Highscore.Level = Saves->BestScoreLevel;
		SurvivalBest = Saves->BestSurvivalKills;
		NothingnessBest = Saves->BestNothingnessKills;
		MultiBest = Saves->BestMultiKills;
		MultiMapKills = Saves->MultiMapKills;
		MultiCastleBest = Saves->BestMultiCastleDay;
		Survival2Best = Saves->BestSurvival2Kills;
		BigCastleBest = { Saves->BestBigCastleWave, Saves->BestBigCastleKills };
		GrandBest = { Saves->BestGrandCastleScore, Saves->BestGrandCastleSeconds, Saves->BestGrandCastleFloor };
		CastleBestKills = Saves->BestCastleKills;
		if (const int32 Last = ULakeSaveGame::Newest(Saves->Entries, ESaveKind::Lake); Last != INDEX_NONE)
		{
			// (Named saves only: "Mission 5 - Mission 5" says nothing.)
			const FString Day = Saves->Entries[Last].DayLabel();
			const FString Name = Saves->Entries[Last].ShownName();
			ContinueLabel = Name == Day ? Day : Day + TEXT(" - ") + (Name.Len() > 16 ? Name.Left(15) + TEXT("...") : Name);
		}
		CastleBestWave = Saves->BestCastleWave;
		LakeLevelsBeaten = Saves->BestLakeLevelBeaten >= 0 ? Saves->BestLakeLevelBeaten
			: UnlockRules::LakeLevelsFromOldRecord(Saves->BestScoreLevel);
		CastleDaysBeaten = Saves->BestCastleDayBeaten >= 0 ? Saves->BestCastleDayBeaten
			: UnlockRules::CastleDaysFromOldRecord(Saves->BestCastleWave > 0 ? CastleSurvivalRules::DayOfWave(Saves->BestCastleWave) : 0);
		Lock = DayLock::FState::FromSave(Saves->bFullGame, Saves->bReviewer, Saves->LastOpenDay, Saves->DayWaitStart);
		LabyrinthHighestBeaten = FMath::Max(0, Saves->LabyrinthHighestBeaten);
		LabyrinthHighestReached = LabyrinthRules::ReachedAfterUpdate(Saves->LabyrinthHighestReached, LabyrinthHighestBeaten, Saves->LabyrinthLevelsThen);
		LabyrinthBestTimes = Saves->LabyrinthBestTimes;
		LabyrinthTimesForTwo = Saves->LabyrinthTimesForTwo;
		LabyrinthOpened = Saves->LabyrinthOpened;
		LabyrinthLockedPlayDay = Saves->LabyrinthLockedPlayDay;
	}
	if (DayLock::IsStoreBuild())
	{
		BeginExtrasWait(); // (mission 4 was beaten in a version without the wait)
		StoreBilling::Start();
	}
}

void ALakeGameMode::SaveLock()
{
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->bFullGame = Lock.bOwned;
		Saves->bReviewer = Lock.bReviewer;
		if (Lock.bWaited)
		{
			Saves->LastOpenDay = DayLock::WaitedOut;
		}
		Saves->DayWaitStart = Lock.WaitStart;
		Saves->Write();
	}
}

bool ALakeGameMode::BeginExtrasWait()
{
	if (!DayLock::IsStoreBuild() || !Lock.BeginWait(LakeLevelsBeaten, FDateTime::UtcNow()))
	{
		return false;
	}
	SaveLock();
	UE_LOG(LogLakeGame, Log, TEXT("The %d-day wait for EXTRAS begins"), DayLock::WaitDays);
	return true;
}

void ALakeGameMode::ShowExtrasLocked()
{
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (AFPSHUD* HUD = PC->GetHUD<AFPSHUD>())
		{
			HUD->SetScreen(EMenuScreen::ExtrasLocked);
		}
	}
}

void ALakeGameMode::TickStore()
{
	if (!DayLock::IsStoreBuild())
	{
		return;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AFPSHUD* HUD = PC ? PC->GetHUD<AFPSHUD>() : nullptr;
	const bool bWasOpen = Lock.IsOpen();
	if (Lock.Update(FDateTime::UtcNow()))
	{
		SaveLock();
		if (HUD && !bWasOpen && Lock.IsOpen())
		{
			HUD->SetNotice(TEXT("The wait is over: EXTRAS is open!"), true);
			if (HUD->GetScreen() == EMenuScreen::ExtrasLocked)
			{
				HUD->SetScreen(EMenuScreen::Extras);
			}
		}
	}
	StoreBilling::FNews News;
	if (StoreBilling::Consume(News))
	{
		if (!News.Price.IsEmpty())
		{
			FullGamePrice = News.Price;
		}
		if (News.bOwnershipKnown && News.bOwned != Lock.bOwned)
		{
			Lock.bOwned = News.bOwned;
			SaveLock();
			if (HUD && Lock.bOwned && HUD->GetScreen() == EMenuScreen::ExtrasLocked)
			{
				HUD->SetScreen(EMenuScreen::Extras);
			}
		}
		if (HUD && !News.Message.IsEmpty())
		{
			HUD->SetNotice(News.Message, News.bOwned);
		}
	}
}

void ALakeGameMode::OfferLakeLevelBeaten(int32 Level)
{
	if (Level <= LakeLevelsBeaten)
	{
		return;
	}
	LakeLevelsBeaten = Level;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestLakeLevelBeaten = LakeLevelsBeaten;
		Saves->BestCastleDayBeaten = CastleDaysBeaten;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("Unlock chain: Lake level %d beaten"), Level);
	if (BeginExtrasWait() && !Lock.IsOpen())
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (AFPSHUD* HUD = PC ? PC->GetHUD<AFPSHUD>() : nullptr)
		{
			HUD->SetNotice(FString::Printf(TEXT("New in the main menu: EXTRAS! Free in %d days, or unlock it now"), DayLock::WaitDays), true);
		}
	}
}

void ALakeGameMode::OfferCastleDayBeaten(int32 Day)
{
	if (Day <= CastleDaysBeaten)
	{
		return;
	}
	CastleDaysBeaten = Day;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestLakeLevelBeaten = LakeLevelsBeaten;
		Saves->BestCastleDayBeaten = CastleDaysBeaten;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("Unlock chain: castle day %d beaten (survival %s)"), Day, IsSurvivalUnlocked() ? TEXT("unlocked") : TEXT("locked"));
}

void ALakeGameMode::SetPaused(bool bPause)
{
	if (bPause && MatchState != ELakeMatchState::Playing && MatchState != ELakeMatchState::Planting)
	{
		return;
	}
	bPaused = bPause;
	if (!bPause)
	{
		if (!bInStartShop)
		{
			TutorialDo(TutorialRules::EAction::Resumed);
		}
		bInStartShop = false;
	}
	if (bMulti)
	{
		// The other player keeps playing: only the host's own menu opens, the world never stops.
		if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->SetMenuMode(bPause);
		}
		return;
	}
	UGameplayStatics::SetGamePaused(this, bPause);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(It->Get()))
		{
			PC->SetMenuMode(bPause);
		}
	}
}

void ALakeGameMode::ExitToMainMenu()
{
	RecordScore();
	if (bMulti && MatchState != ELakeMatchState::Menu)
	{
		OfferMultiBest();
	}
	else if (bSurvival && MatchState != ELakeMatchState::Menu)
	{
		OfferSurvivalBest();
	}
	if (bSurvival2 && MatchState != ELakeMatchState::Menu)
	{
		OfferSurvival2Best();
	}
	if (bBigCastle && !bMulti && MatchState != ELakeMatchState::Menu)
	{
		OfferBigCastleRecord();
	}
	if (bCastle && MatchState != ELakeMatchState::Menu)
	{
		OfferCastleRecords();
	}
	UGameplayStatics::SetGamePaused(this, false);
	bPaused = false;
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true);
}

void ALakeGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	if (bMulti && MatchState != ELakeMatchState::Menu)
	{
		// Player 2 joined the host's game: their pawn next to the host's (its arsenal is set in its BeginPlay); the
		// waves start soon (TickMulti).
		RestartPlayer(NewPlayer);
		UE_LOG(LogLakeGame, Log, TEXT("Multiplayer: %s joined (%d players)"), *GetNameSafe(NewPlayer), GetNumPlayers());
		return;
	}
	if (bAutoStart)
	{
		MatchState = ELakeMatchState::Menu;
		StartNewGame(PendingLoad == INDEX_NONE);
		if (ALakeShotDirector::IsRequested())
		{
			ALakeShotDirector::ShootAfterReload(this); // (NEW GAME after a death: the map is new, so is everything in it)
		}
		if (PendingLoad != INDEX_NONE)
		{
			const int32 Index = PendingLoad;
			PendingLoad = INDEX_NONE;
			LoadGame(Index);
		}
		return;
	}
	// Stay in the menu: no pawn yet, a camera looking over the lake.
	MatchState = ELakeMatchState::Menu;
	if (ALakeShotDirector::IsRequested())
	{
		if (AFpsTestDirector::IsRequested())
		{
			GetWorld()->SpawnActor<AFpsTestDirector>();
			return;
		}
		if (ATrailerDirector::IsRequested())
		{
			GetWorld()->SpawnActor<ATrailerDirector>();
			return;
		}
		GetWorld()->SpawnActor<ALakeShotDirector>();
		return;
	}
	ShowMenuCamera(NewPlayer);
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(NewPlayer))
	{
		PC->SetMenuMode(true);
	}
}

void ALakeGameMode::ShowMenuCamera(APlayerController* PC)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!PC || !Lake)
	{
		return;
	}
	if (!MenuCamera)
	{
		FTransform T = Lake->GetPlayerSpawnTransform();
		T.AddToTranslation(FVector(0, 0, 250.f));
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		MenuCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), T, Params);
		if (MenuCamera)
		{
			MenuCamera->GetCameraComponent()->SetFieldOfView(80.f);
			MenuCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}
	PC->SetViewTarget(MenuCamera);
}

void ALakeGameMode::RestartPlayer(AController* NewPlayer)
{
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		FTransform Spawn = Lake->GetPlayerSpawnTransform();
		if (bMulti)
		{
			// Side by side: the host on the left, player 2 on the right.
			const int32 Index = NewPlayer && NewPlayer->IsLocalController() ? 0 : 1;
			const FVector2D XY = MultiRules::SpawnXY(Index) * 100.f;
			Spawn.AddToTranslation(FVector(XY.X, XY.Y, 0.f));
		}
		RestartPlayerAtTransform(NewPlayer, Spawn);
		return;
	}
	Super::RestartPlayer(NewPlayer);
}

void ALakeGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty())
	{
		return;
	}
	if (!bMulti)
	{
		ErrorMessage = TEXT("That phone is not hosting a multiplayer game");
	}
	else if (bPrivate && !bInternet && UGameplayStatics::ParseOption(Options, TEXT("Code")) != FWifiPlay::Get().GetCode()) // (over the internet nobody gets this far without it)
	{
		ErrorMessage = TEXT("That game is private: it needs its code");
	}
	else if (GetNumPlayers() >= MultiRules::MaxPlayers)
	{
		ErrorMessage = TEXT("The game is full");
	}
	else if (MatchState == ELakeMatchState::Dead)
	{
		ErrorMessage = TEXT("That game is over");
	}
}

void ALakeGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
	if (bMulti)
	{
		UE_LOG(LogLakeGame, Log, TEXT("Multiplayer: %s left"), *GetNameSafe(Exiting));
		if (APawn* Pawn = Exiting ? Exiting->GetPawn() : nullptr)
		{
			Pawn->Destroy();
		}
	}
}

TArray<AFPSCharacter*> ALakeGameMode::GetPlayerCharacters() const
{
	TArray<AFPSCharacter*> Out;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSCharacter* C = It->Get() ? Cast<AFPSCharacter>(It->Get()->GetPawn()) : nullptr)
		{
			Out.Add(C);
		}
	}
	return Out;
}

void ALakeGameMode::GameWelcomePlayer(UNetConnection* Connection, FString& RedirectURL)
{
	Super::GameWelcomePlayer(Connection, RedirectURL);
	if (bMulti)
	{
		RedirectURL = ALakeWorld::MultiOptionOf(*GetWorld());
	}
}

void ALakeGameMode::StartMultiHost(MultiRules::EMap Map, bool bOverInternet, bool bOpenToAnyone, int32 Maze)
{
	UGameplayStatics::SetGamePaused(this, false);
	if (bMulti)
	{
		// (Player 2 follows the server travel; who can join stays as it was.)
		GetWorld()->ServerTravel(FString::Printf(TEXT("/Game/Maps/%s?%s"), *UGameplayStatics::GetCurrentLevelName(this), *MultiRules::HostOptions(Map, bInternet, bPublic, Maze)));
		return;
	}
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, MultiRules::HostOptions(Map, bOverInternet, bOpenToAnyone, Maze));
}

FString ALakeGameMode::JoinError;

void ALakeGameMode::JoinMulti(UObject* WorldContext, const FString& Ip, const FString& Code)
{
	static bool bBound = false;
	if (!bBound)
	{
		bBound = true;
		GEngine->OnNetworkFailure().AddLambda([](UWorld*, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Why)
		{
			if (Driver && Driver->ServerConnection == nullptr && Type != ENetworkFailure::PendingConnectionFailure)
			{
				return; // (this phone is the host)
			}
			// The host's own words when it says no (PreLogin), else Unreal's technical ones in plain words.
			JoinError = Type == ENetworkFailure::PendingConnectionFailure && Why.StartsWith(TEXT("Th")) ? Why
				: Type == ENetworkFailure::OutdatedClient || Type == ENetworkFailure::OutdatedServer ? FString(TEXT("The two phones have different versions of the game"))
				: FString(TEXT("The connection to the other phone ended"));
			UE_LOG(LogLakeGame, Display, TEXT("Multiplayer, told the player: %s"), *JoinError);
		});
	}
	JoinError.Reset();
	UGameplayStatics::SetGamePaused(WorldContext, false);
	// The options tell the joining phone's ALakeWorld that it is multiplayer; which map to build comes from the host.
	UGameplayStatics::OpenLevel(WorldContext, FName(*MultiRules::ConnectAddress(Ip)), true, Code.IsEmpty() ? FString(MultiRules::JoinOptions()) : FString(MultiRules::JoinOptions()) + TEXT("?Code=") + Code);
}

void ALakeGameMode::StartSurvival(bool bOnNothingness)
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, bOnNothingness ? TEXT("NewGame?Survival?Nothingness") : TEXT("NewGame?Survival"));
}

void ALakeGameMode::StartSurvival2()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame?Survival2"));
}

void ALakeGameMode::StartGrandCastle()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame?GrandCastle"));
}

void ALakeGameMode::StartBigCastle()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame?BigCastle"));
}

void ALakeGameMode::StartCastleSurvival()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame?Castle"));
}

void ALakeGameMode::StartLabyrinthLevel(int32 Level)
{
	const int32 PlayLevel = LabyrinthRules::ClampPlayableLevel(Level);
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true,
		FString::Printf(TEXT("NewGame?Labyrinth?LabyrinthLevel=%d"), LabyrinthRules::MazeOf(PlayLevel)));
}

bool ALakeGameMode::CanPlayLockedLabyrinth() const
{
	return LabyrinthRules::CanPlayLocked(LabyrinthLockedPlayDay, LabyrinthRules::DayNumber(FDateTime::Now()));
}

bool ALakeGameMode::StartLockedLabyrinthLevel(int32 Level)
{
	if (!CanPlayLockedLabyrinth())
	{
		return false;
	}
	LabyrinthLockedPlayDay = LabyrinthRules::DayNumber(FDateTime::Now());
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->LabyrinthLockedPlayDay = LabyrinthLockedPlayDay;
		Saves->Write();
	}
	StartLabyrinthLevel(Level);
	return true;
}

bool ALakeGameMode::ApplyLabyrinthCode(const FString& Typed)
{
	if (!LabyrinthRules::IsUnlockAllCode(Typed))
	{
		return false;
	}
	LabyrinthHighestReached = LabyrinthRules::TotalLevels;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->LabyrinthHighestReached = LabyrinthHighestReached;
		Saves->LabyrinthLevelsThen = LabyrinthRules::TotalLevels;
		Saves->Write();
	}
	return true;
}

void ALakeGameMode::StartTest(const TestRules::FTestConfig& Config)
{
	if (bTest && MatchState != ELakeMatchState::Dead && MatchState != ELakeMatchState::Menu)
	{
		// Already on the plain square: swap enemies immediately and keep bought weapons.
		TestConfig = Config;
		Kills = 0;
		TestKilled = 0;
		GoToDay(1);
		return;
	}
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true,
		FString::Printf(TEXT("NewGame?Test?TestCounts=%s"), *Config.ToOptionString()));
}

void ALakeGameMode::StartNewGame(bool bStartShop)
{
	if (bMulti && (MatchState == ELakeMatchState::Dead || MatchState == ELakeMatchState::DayEnd))
	{
		// PLAY AGAIN on the host: both phones go round again.
		StartMultiHost(ALakeWorld::MultiMapOf(*GetWorld()), bInternet, bPublic, LabyrinthRules::MazeOf(LabyrinthLevel));
		return;
	}
	if (bLabyrinth && (MatchState == ELakeMatchState::Dead || MatchState == ELakeMatchState::DayEnd))
	{
		if (IsLabyrinthLevelOpen(LabyrinthLevel))
		{
			StartLabyrinthLevel(LabyrinthLevel);
		}
		else
		{
			StartLockedLabyrinthLevel(LabyrinthLevel); // (nothing if today's go has been taken)
		}
		return;
	}
	if (bCastle && bCastleVictory)
	{
		StartCastleSurvival(); // PLAY AGAIN on the victory screen
		return;
	}
	if (MatchState == ELakeMatchState::Dead)
	{
		if (bTest)
		{
			StartTest(TestConfig);
			return;
		}
		if (bCastle)
		{
			StartCastleSurvival();
			return;
		}
		if (bGrandCastle)
		{
			StartGrandCastle();
			return;
		}
		if (bBigCastle)
		{
			StartBigCastle();
			return;
		}
		if (bSurvival2)
		{
			StartSurvival2();
			return;
		}
		// Clean slate: reload the map and skip the menu (the same mode again).
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, bNothingness ? TEXT("NewGame?Survival?Nothingness") : bSurvival ? TEXT("NewGame?Survival") : TEXT("NewGame"));
		return;
	}
	if (MatchState == ELakeMatchState::Playing)
	{
		return;
	}
	MatchState = ELakeMatchState::Playing;
	bHowToPlayDue = bStartShop && IsLakeCampaign();
	Kills = 0;
	RunStats = FRunStats();
	bGunnerFallen = false;
	StartGunsTaken = 0;
	Allies = FLakeAllies::Draw(Rng);
	TestKilled = 0;
	CastleWave = 0;
	CastleDay = 1;
	bCastlePrep = true;
	CastlePrepElapsed = 0.f;
	CastleWaveElapsed = 0.f;
	CastleSpawnQueue.Reset();
	CastleGiantsToCome = 0;
	CastleSpawnDelay = 0.f;
	bNewCastleKillsRecord = false;
	bNewCastleWaveRecord = false;
	bCastleVictory = false;
	bCastleMap = false;
	bShopHealUsed = false;
	bShopBeforeDay = false;
	LabyrinthElapsed = 0.0;
	bLabyrinthEscaped = false;
	LabyrinthEscapeBanner = -1.f;
	bLabyrinthNewBest = false;
	bLabyrinthOpenedLocked = false;
	LabyrinthMessage.Reset();
	Euros = (bCastle || bNothingness || bGrandCastle || bBigCastle || bLabyrinth) ? 0 : bSurvival2 ? Survival2Rules::StartingEuros : bTest ? TestRules::StartingEuros : bSurvival ? SurvivalRules::StartingEuros : Shop::StartingEuros;
	Score = 0;
	bNewHighscore = false;
	bAllyHired = false;
	Special = SpecialRules::FChoice();
	MineSpots.Reset();
	MineMarks.Reset();
	if (bCastle)
	{
		SpawnCastlePickups();
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		RestartPlayer(It->Get());
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(It->Get()->GetPawn()))
		{
			// Survival 2, Grand Castle and Big Castle start with Handgun (Pistol) + Knife; other modes start with Knife only.
			Player->GetArsenalMutable() = bMulti ? MultiRules::ArsenalOf(ALakeWorld::MultiMapOf(*GetWorld())) : (bSurvival2 || bGrandCastle || bBigCastle) ? Survival2Rules::StartingArsenal() : FArsenal::Starting();
			Player->SetMaxHealthLevel(0);
			if (bLabyrinth)
			{
				BeginLabyrinthFoes(*Player); // pistol, shotgun, rifle, knife and some grenades
			}
			Player->GetArsenalMutable().bNoDamageUpgrades = bBigCastle && !bMulti;
			if (bGrandCastle)
			{
				BeginGrandSurvival(*Player); // pistol, knife and a few grenades; the rest lies in the castle
			}
			if (bNothingness)
			{
				Player->UseWaveWeapons(MultiRules::EMap::Nothingness); // what two have there
			}
			Player->WeaponsChanged();
		}
	}
	SetMenuModeAll(false);
	// The start shop first (on the Lake after the special item choice), then the level 1 briefing; Castle Defence, Grand Castle,
	// Big Castle and Labyrinth drop straight in.
	StartDay(1, false);
	if (AFPSCharacter* Player = bTutorial ? Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)) : nullptr)
	{
		BeginTutorial(*Player); // (its shop comes later)
	}
	else if (bStartShop && !bNothingness && !bCastle && !bGrandCastle && !bBigCastle && !bMulti && !bLabyrinth)
	{
		if (IsLakeCampaign())
		{
			ShowSpecialChoice(true);
		}
		else
		{
			OpenStartShop();
		}
	}
	else if (!ALakeShotDirector::IsRequested() && !bSurvival && !bSurvival2 && !bGrandCastle && !bBigCastle && !bTest && !bCastle && !bLabyrinth)
	{
		BeginBriefing();
	}
	UE_LOG(LogLakeGame, Log, TEXT("New game%s"), bLabyrinth ? TEXT(" (labyrinth)") : bBigCastle ? TEXT(" (big castle)") : bGrandCastle ? TEXT(" (grand castle)") : bSurvival2 ? TEXT(" (survival 2)") : bCastle ? TEXT(" (castle defence)") : bTest ? TEXT(" (test)") : bSurvival ? TEXT(" (survival)") : TEXT(""));
}

void ALakeGameMode::OpenStartShop()
{
	// World paused until START.
	if (!bPaused)
	{
		SetPaused(true);
	}
	bInStartShop = true;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
		{
			HUD->ShopTab = EShopTab::Buy;
			HUD->SetScreen(EMenuScreen::Shop);
		}
	}
}

void ALakeGameMode::ShowSpecialChoice(bool bShopAfter)
{
	Special = SpecialRules::FChoice();
	bChoosingSpecial = true;
	bShopAfterChoice = bShopAfter;
	MatchState = ELakeMatchState::Playing;
	if (!bPaused)
	{
		SetPaused(true);
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
		{
			HUD->SpecialPicked = NoWeapon;
			HUD->bSpecialNone = false;
			HUD->SetScreen(EMenuScreen::SpecialChoice);
		}
	}
}

void ALakeGameMode::ChooseSpecial(SpecialRules::EPlan Plan, EWeapon Item, int32 Way)
{
	if (!bChoosingSpecial)
	{
		return;
	}
	bChoosingSpecial = false;
	Special.Plan = Plan == SpecialRules::EPlan::NotChosen ? SpecialRules::EPlan::None : Plan;
	Special.Item = Item;
	Special.Way = SpecialRules::HasWays(Item) && Way == 1 ? 1 : 0;
	if (Special.TookOne())
	{
		if (SpecialRules::HasOwnDays(Item))
		{
			Special.Plan = SpecialRules::EPlan::OwnDays;
			AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
			if (Player && Item == EWeapon::Instinct)
			{
				Shop::RefundUpgrades(Player->GetArsenalMutable(), Euros); // no upgrades all game: those kept from the last round go too
			}
		}
		else if (Special.Plan == SpecialRules::EPlan::OwnDays)
		{
			Special.Plan = SpecialRules::EPlan::FirstHalf;
		}
	}
	PrepareSpecials(DayClock.Day);
	UE_LOG(LogLakeGame, Log, TEXT("Special item: %s, plan %d, way %d"), FWeaponSpec::Get(Special.Item).Name, int32(Special.Plan), Special.Way);
	if (bShopAfterChoice)
	{
		bShopAfterChoice = false;
		OpenStartShop(); // START there goes on to the briefing
		return;
	}
	BeginBriefing();
}

void ALakeGameMode::PrepareSpecials(int32 Day)
{
	ABarrel::RemoveAll(GetWorld(), Special.BarrelsStay()); // the player has all of them again; those that stay do so till the last mission
	DayBarrels = ABarrel::Standing(GetWorld());
	const int32 Barrels = BarrelRules::PerDayOf(Special.BarrelsStay());
	for (TActorIterator<AWeaponPickup> It(GetWorld()); It; ++It)
	{
		if (IsSpecialItem(It->GetWeapon()))
		{
			It->Destroy(); // left lying the day before
		}
	}
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	FArsenal& Arsenal = Player->GetArsenalMutable();
	const TArray<EWeapon> OnGround = SpecialRules::BeginDay(Arsenal, Special, Day);
	for (int32 i = 0; i < FArsenal::MaxWeapons; ++i)
	{
		const EWeapon W = Arsenal.GetWeaponInSlot(i);
		if (IsSpecialItem(W) && FArsenal::RefillsDaily(W))
		{
			FRifleState S = Arsenal.StateOfSlot(i);
			S.Refill();
			S.Ammo = W == EWeapon::Barrels ? Barrels : S.Ammo;
			Arsenal.SetSlotState(i, S);
		}
	}
	Player->WeaponsChanged();
	for (int32 i = 0; i < OnGround.Num(); ++i)
	{
		const FVector2D Spot = SpecialRules::GroundSpot(i) * 100.f;
		AWeaponPickup* const Pickup = PlacePickup(OnGround[i], Spot.X, Spot.Y);
		if (Pickup && OnGround[i] == EWeapon::Barrels)
		{
			FRifleState S = FRifleState::FromSpec(FWeaponSpec::Get(EWeapon::Barrels));
			S.Ammo = Barrels;
			Pickup->LeaveWithAmmo(S);
		}
	}
}

void ALakeGameMode::LeaveStartShop()
{
	if (!bInStartShop || bChoosingSpecial)
	{
		return;
	}
	bInStartShop = false;
	bPaused = false;
	if (bAllyHired && !bTest && !bSurvival2 && !bGrandCastle)
	{
		bAllyHired = false;
		SpawnAlly();
	}
	if (bSurvival || bSurvival2 || bGrandCastle || bTest)
	{
		// No briefing in survival, survival 2, or test: straight into the arena.
		MatchState = ELakeMatchState::Playing;
		UGameplayStatics::SetGamePaused(this, false);
		SetMenuModeAll(false);
		TutorialDo(TutorialRules::EAction::LeftShop);
		return;
	}
	BeginBriefing();
}

void ALakeGameMode::BeginBriefing()
{
	MatchState = ELakeMatchState::Briefing;
	bPaused = false;
	bMinesDue = true;
	UGameplayStatics::SetGamePaused(this, true);
	SetMenuModeAll(true);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
		{
			// A loaded game with a shop before its day: the shop first (user's wish), the briefing under it.
			if (bShopBeforeDay && !ALakeShotDirector::IsRequested())
			{
				HUD->ShopTab = EShopTab::Buy;
				HUD->SetScreen(EMenuScreen::Shop);
			}
			else
			{
				HUD->SetScreen(EMenuScreen::None);
			}
		}
	}
	if (bCastle)
	{
		UE_LOG(LogLakeGame, Log, TEXT("Castle Defence day %d briefing"), CastleDay);
		return;
	}
	UE_LOG(LogLakeGame, Log, TEXT("Level %d briefing: %s (%d waves)"), DayClock.Day, *Waves.Plan.ObjectiveText(), Waves.Plan.NumWaves());
}

void ALakeGameMode::ContinueFromBriefing()
{
	if (MatchState != ELakeMatchState::Briefing)
	{
		return;
	}
	AFPSHUD* HUD = nullptr;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		HUD = PC->GetHUD<AFPSHUD>();
	}
	if (bHowToPlayDue && HUD && DayClock.Day == 1)
	{
		bHowToPlayDue = false;
		HUD->SetScreen(EMenuScreen::HowToPlay); // still paused; START comes back here
		return;
	}
	bHowToPlayDue = false;
	if (bMinesDue && IsLakeCampaign() && HasLandmines() && Special.PlantsOn(DayClock.Day))
	{
		BeginPlanting(); // FinishPlanting comes back here
		return;
	}
	bMinesDue = false;
	bShopBeforeDay = false;
	if (bAllyHired)
	{
		bAllyHired = false;
		SpawnAlly(); // (hired just now, in the shop before a loaded mission)
	}
	if (HUD)
	{
		HUD->SetScreen(EMenuScreen::None);
	}
	LayMines();
	MatchState = ELakeMatchState::Playing;
	UGameplayStatics::SetGamePaused(this, false);
	SetMenuModeAll(false);
}

bool ALakeGameMode::HasLandmines() const
{
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	return IsLakeCampaign() && Player && Player->GetArsenal().bLandmines;
}

void ALakeGameMode::SetSpecialForShots(EWeapon Item, int32 Way)
{
	Special.Plan = SpecialRules::EPlan::OwnDays;
	Special.Item = Item;
	Special.Way = uint8(Way);
	MineMarks.Reset();
}

void ALakeGameMode::StopPlantingForShots()
{
	if (IsPlanting())
	{
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Player->EndPlanting();
		}
		ALandmine::RemoveAll(GetWorld());
		Special = SpecialRules::FChoice();
		MatchState = ELakeMatchState::Playing;
	}
}

void ALakeGameMode::BeginPlanting()
{
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Player || !Lake)
	{
		return;
	}
	// Nobody else about: the mission's own enemies and allies come when it starts (FinishPlanting).
	ClearField();
	SpawnQueue.Reset();
	if (IsValid(Ally))
	{
		bAllyHired = true;
		Ally->Destroy();
	}
	Ally = nullptr;
	if (IsValid(Fighter))
	{
		Fighter->Destroy();
	}
	Fighter = nullptr;
	SetGunner(false);
	MatchState = ELakeMatchState::Planting;
	bPaused = false;
	Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
	Player->BeginPlanting();
	ShowMarks();
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (AFPSHUD* HUD = PC->GetHUD<AFPSHUD>())
		{
			HUD->SetScreen(EMenuScreen::None);
		}
	}
	UGameplayStatics::SetGamePaused(this, false);
	SetMenuModeAll(false);
	UE_LOG(LogLakeGame, Log, TEXT("Marking landmines for mission %d (%d marked already)"), DayClock.Day + 1, MineMarks.Num());
}

void ALakeGameMode::FinishPlanting()
{
	if (!IsPlanting())
	{
		return;
	}
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->EndPlanting();
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
	}
	bMinesDue = false;
	StartDay(DayClock.Day, false); // everybody back where the mission begins
	MatchState = ELakeMatchState::Briefing;
	ContinueFromBriefing();
}

MineRules::ETap ALakeGameMode::MarkMine(const FVector& Metres)
{
	int32 Nearest = INDEX_NONE;
	auto Away = [&](int32 i) { return FVector2D::Distance(FVector2D(MineMarks[i]), FVector2D(Metres)); };
	for (int32 i = 0; i < MineMarks.Num(); ++i)
	{
		if (Away(i) <= MineRules::UnmarkMetres && FMath::Abs(MineMarks[i].Z - Metres.Z) < 2.f && (Nearest == INDEX_NONE || Away(i) < Away(Nearest)))
		{
			Nearest = i;
		}
	}
	if (Nearest != INDEX_NONE)
	{
		MineMarks.RemoveAt(Nearest);
		ShowMarks();
		return MineRules::ETap::Removed;
	}
	if (MineMarks.Num() >= GetMaxMarks())
	{
		return MineRules::ETap::AllPlaced;
	}
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	FVector Spot, Where;
	if (!Lake || !ALandmine::FindSpot(*Lake, Metres, Spot, Where))
	{
		return MineRules::ETap::NoRoom;
	}
	MineMarks.Add(Spot);
	ShowMarks();
	return MineRules::ETap::Placed;
}

void ALakeGameMode::ShowMarks()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!IsPlanting() || !Lake)
	{
		return;
	}
	ALandmine::RemoveAll(GetWorld());
	for (const FVector& Metres : MineMarks)
	{
		FVector Spot, Where;
		if (ALandmine::FindSpot(*Lake, Metres, Spot, Where))
		{
			ALandmine::Lay(GetWorld(), Where, EMineKind::Mark);
		}
	}
}

TArray<FVector> ALakeGameMode::MinesOn(int32 Day) const
{
	if (!Special.HasItemOn(Day) || Special.Item != EWeapon::Landmines)
	{
		return TArray<FVector>();
	}
	if (Day == DayClock.Day)
	{
		return MineSpots;
	}
	if (!Special.MinesHidden())
	{
		return MineMarks; // never more than five at once: last mission's are gone
	}
	TArray<FVector> Out;
	if (const ALakeWorld* Lake = bMinesLaid ? ALakeWorld::Find(GetWorld()) : nullptr)
	{
		for (const ALandmine* Mine : ALandmine::All(GetWorld()))
		{
			Out.Add(Lake->ToMetres(Mine->GetActorLocation()));
		}
	}
	else
	{
		Out = MineSpots;
	}
	Out.Append(MineMarks);
	return Out;
}

void ALakeGameMode::LayMines()
{
	ALandmine::RemoveAll(GetWorld());
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !HasLandmines())
	{
		return;
	}
	const bool bHidden = Special.MinesHidden();
	int32 Laid = 0;
	for (const FVector& Metres : MineSpots)
	{
		FVector Spot, Where;
		if ((bHidden || Laid < MineRules::PerMission) && ALandmine::FindSpot(*Lake, Metres, Spot, Where))
		{
			Laid += ALandmine::Lay(GetWorld(), Where, bHidden ? EMineKind::Hidden : EMineKind::Visible) != nullptr;
		}
	}
	bMinesLaid = true;
	UE_LOG(LogLakeGame, Log, TEXT("%d landmines laid%s"), Laid, bHidden ? TEXT(" (invisible)") : TEXT(""));
}

void ALakeGameMode::SetMenuModeAll(bool bMenu)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(It->Get()); PC && (!bMulti || PC->IsLocalController()))
		{
			PC->SetMenuMode(bMenu);
		}
	}
}

void ALakeGameMode::StartDay(int32 Day, bool bBriefing)
{
	DayClock.StartDay(Day);
	AllKilledTime = -1.f;
	if (bLabyrinth)
	{
		SpawnQueue.Reset();
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->SetSunStage(0);
		}
		UE_LOG(LogLakeGame, Log, TEXT("Labyrinth level %d started"), LabyrinthLevel);
		return;
	}
	if (bCastle)
	{
		// Castle Defence: each day a 45 s calm, then 6 flying-creature waves over the North 3D mountains, with all
		// weapons on the courtyard floor and two permanent allies (Machine Gunner + Shotgun Fighter) from day 1 on.
		SpawnQueue.Reset();
		if (IsValid(Ally))
		{
			Ally->Destroy();
		}
		Ally = nullptr;
		if (Day <= 1)
		{
			SpawnCastleAllies();
		}
		StartCastleDay(Day);
		return;
	}
	if (bTest)
	{
		// Plain square arena: ONLY the chosen enemies, zero allies / snakes / pickups.
		SpawnQueue.Reset();
		TestSpawnQueue.Reset();
		TestSpawnDelay = 0.f;
		TestKilled = 0;
		UpdateSun();
		if (IsValid(Ally))
		{
			Ally->Destroy();
		}
		Ally = nullptr;
		if (IsValid(Fighter))
		{
			Fighter->Destroy();
		}
		Fighter = nullptr;
		SetGunner(false);
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const FVector Origin = Lake ? Lake->GetActorLocation() : FVector::ZeroVector;
		const FVector2D PlayerXY = Player ? FVector2D(Player->GetActorLocation() - Origin) / 100.f : FVector2D::ZeroVector;
		const float Yaw = Lake ? Lake->GetTerrain().PlayerSpawnYawDegrees() : 0.f;
		TestSpawnQueue = TestRules::BuildSpawns(TestConfig, PlayerXY, Yaw, Rng);
		// Spawn up to 8 right away so small tests appear on frame 1; larger counts stream in smoothly.
		const int32 Immediate = FMath::Min(8, TestSpawnQueue.Num());
		for (int32 i = 0; i < Immediate; ++i)
		{
			SpawnTestEnemy(TestSpawnQueue[0]);
			TestSpawnQueue.RemoveAt(0);
		}
		UE_LOG(LogLakeGame, Log, TEXT("Test mode: %d chosen enemies (%d spawned, %d queued)"), TestConfig.Total(), GetAliveEnemies(), TestSpawnQueue.Num());
		return;
	}
	if (bGrandCastle || bBigCastle)
	{
		// Grand Castle: its enemies come by its own clock (TickGrandSurvival). Big Castle: waves, the shop after each; no allies in either.
		SpawnQueue.Reset();
		UpdateSun();
		if (IsValid(Ally))
		{
			Ally->Destroy();
		}
		Ally = nullptr;
		if (IsValid(Fighter))
		{
			Fighter->Destroy();
		}
		Fighter = nullptr;
		SetGunner(false);
		if (bBigCastle)
		{
			SpawnBigCastleWave(Day);
		}
		UE_LOG(LogLakeGame, Log, TEXT("%s started (wave %d: %d enemies)"), bBigCastle ? TEXT("Big Castle") : TEXT("Grand Castle"), Day, GetAliveEnemies());
		return;
	}
	if (bSurvival2)
	{
		// Survival 2 (ruined arena): 6 spear enemies per wave, zero allies, shop before wave 1 and after every wave.
		SpawnQueue.Reset();
		UpdateSun();
		if (IsValid(Ally))
		{
			Ally->Destroy();
		}
		Ally = nullptr;
		if (IsValid(Fighter))
		{
			Fighter->Destroy();
		}
		Fighter = nullptr;
		SetGunner(false);
		SpawnSurvival2Wave(Day);
		UE_LOG(LogLakeGame, Log, TEXT("Survival 2 wave %d: %d spear enemies"), Day, GetAliveEnemies());
		return;
	}
	if (bSurvival)
	{
		// No plan of waves, allies, snakes or lake: one group of 6 for this level.
		SpawnQueue.Reset();
		UpdateSun();
		if (IsValid(Ally))
		{
			Ally->Destroy();
		}
		Ally = nullptr;
		if (bAllyHired && !bInStartShop)
		{
			bAllyHired = false;
			SpawnAlly();
		}
		if (bMulti && bMultiWaiting)
		{
			if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsGrandCastle())
			{
				Lake->GetGrandCastleNav(); // found now, while loading, not when the first wave comes
			}
			else if (Lake && Lake->IsBigCastle())
			{
				Lake->GetBigCastleNav();
			}
			UE_LOG(LogLakeGame, Log, TEXT("Multiplayer: waiting for player 2"));
			return; // TickMulti spawns the first group once both are in
		}
		SpawnSurvivalGroup(Day);
		UE_LOG(LogLakeGame, Log, TEXT("Survival level %d: %d enemies"), Day, GetAliveEnemies());
		return;
	}
	ALandmine::RemoveAll(GetWorld()); // the last mission's
	bMinesLaid = false;
	LayStartGuns();
	PrepareSpecials(Day);
	bPlayerKilledToday = false;
	Waves.Start(LevelPlans::Scaled(LevelPlans::Make(Day), FGameSettings::Get().EnemyCountScale()));
	Waves.Plan.bFighter = Allies.FighterHelps(Day);
	CameAround = 0;
	CloseShare = SpawnRules::FCloseShare();
	FiveLeft = 0;
	SpawnQueue.Reset();
	SpawnDelay = 0.f;
	bLakeVictory = false;
	bBossVictoryBanner = false;
	LakeBowGiant.Reset();
	LakeBossBrute.Reset();
	LakeFireFlyers.Reset();
	Finale.Start(Day >= LevelPlans::MaxLakeDays);
	LakeCrocodile.Reset();
	FireFlyerAssets.Reset();
	if (Finale.bOn)
	{
		for (UObject* Asset : AEnemyCreature::LoadFireFlyer())
		{
			FireFlyerAssets.Add(Asset);
		}
	}
	Garrison.Start(Finale.bOn ? INDEX_NONE : Waves.Plan.HutArchers);
	HutArchersCame = 0;
	for (TWeakObjectPtr<AEnemyCreature>& A : HutArchers)
	{
		A.Reset();
	}
	if (Finale.bOn)
	{
		SpawnLakeBowGiant(); // out of the woods now
	}
	SnakeClock = SpawnRules::FClock();
	LakeSnakeClock = SpawnRules::FLakeSnakeClock();
	NightMosquitoClock = SpawnRules::FNightMosquitoClock();
	CastleNest = LakeCastleNav::FNest();
	CastleSpiders.Reset();
	SpawnFighter(Day);
	SetGunner(Allies.GunnerHelps(Day, bGunnerFallen));
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		Lake->SetHouseRuined(ALakeWorld::IsHouseRuinedOnDay(Day));
		Lake->SetChickenHutPresent(ALakeWorld::IsChickenHutOnDay(Day));
		Lake->RestoreTrees();
		if (AChickenHut* Hut = Lake->GetChickenHut(); Hut && Hut->IsPresent())
		{
			Hut->SetHunting(Finale.bOn); // the last day: stands where its archers can shoot the player
		}
	}
	UpdateSun();
	// The forest snake that was always there at the start (not part of the waves).
	for (int32 i = 0; !Finale.bOn && !Waves.IsQuiet() && i < SpawnRules::Spec(EEnemyKind::Snake).Initial; ++i)
	{
		SpawnEnemy(EEnemyKind::Snake);
	}
	// The soldier stays one level only; a new one if he was bought for this one.
	if (IsValid(Ally))
	{
		Ally->Destroy();
	}
	Ally = nullptr;
	if (bAllyHired && !bInStartShop)
	{
		bAllyHired = false;
		SpawnAlly();
	}
	SpawnOpeningWave();
	UE_LOG(LogLakeGame, Log, TEXT("Level %d: %d enemies in %d waves"), Day, Waves.Total(), Waves.Plan.NumWaves());
	if (bBriefing && !ALakeShotDirector::IsRequested())
	{
		BeginBriefing();
	}
}

void ALakeGameMode::SpawnOpeningWave()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || Waves.Plan.Waves.Num() == 0 || !Waves.Plan.Waves[0].bOpening || !Waves.Advance(0, 0))
	{
		return;
	}
	const TArray<FSpawnUnit>& Units = Waves.Current()->Units; // (spear creatures, one by one)
	const FLakeTerrain& Terrain = Lake->GetTerrain();
	const TArray<FVector2D> Spots = SpawnRules::OpeningSpawns(Terrain, Terrain.PlayerSpawnXY(), Units.Num(), Rng.FRand() < 0.5f ? -1.f : 1.f);
	for (int32 i = 0; i < Units.Num(); ++i)
	{
		if (!SpawnEnemy(Units[i].Kind, Units[i].Variant, true, 0.f, true, nullptr, &Spots[i]))
		{
			SpawnQueue.Add(Units[i]); // comes across the lake like the others instead
		}
	}
}

void ALakeGameMode::SpawnAlly()
{
	if (IsValid(Ally))
	{
		Ally->Destroy();
	}
	Ally = nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	// Next to the player's spawn point, a little behind and to the right.
	const FTransform Spawn = Lake->GetPlayerSpawnTransform();
	const FVector P = Spawn.GetLocation() - Spawn.GetRotation().GetForwardVector() * 150.f + Spawn.GetRotation().GetRightVector() * 200.f;
	const float GroundZ = Lake->GetGroundZ(FVector2D(P));
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Ally = GetWorld()->SpawnActor<AAllySoldier>(AAllySoldier::StaticClass(), FVector(P.X, P.Y, FMath::Max(GroundZ, P.Z - 200.f) + 120.f), Spawn.Rotator(), SP);
	UE_LOG(LogLakeGame, Log, TEXT("The hired soldier joins on level %d"), DayClock.Day);
}

bool ALakeGameMode::IsAllyHired() const
{
	return bAllyHired || ((bInStartShop || MatchState == ELakeMatchState::Briefing) && IsValid(Ally));
}

Shop::EResult ALakeGameMode::HireAlly()
{
	if (IsAllyHired() || bTest || bCastle || bSurvival2 || bGrandCastle || bBigCastle)
	{
		return Shop::EResult::NotAvailable;
	}
	if (Euros < AllyRules::HirePrice)
	{
		return Shop::EResult::NotEnoughMoney;
	}
	Euros -= AllyRules::HirePrice;
	bAllyHired = true;
	UE_LOG(LogLakeGame, Log, TEXT("Soldier hired for the next level"));
	return Shop::EResult::Ok;
}

void ALakeGameMode::SetGunner(bool bOn)
{
	if (IsValid(Gunner))
	{
		if (bOn && !Gunner->IsDead())
		{
			return; // already here
		}
		Gunner->Destroy();
	}
	Gunner = nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!bOn || !Lake || !Player)
	{
		return;
	}
	// Behind the player, covering their back (beside them if that spot is in the lake).
	const FVector2D PlayerXY(Player->GetActorLocation());
	const FVector2D Forward(Player->GetControlRotation().Vector());
	FVector2D XY = GunnerRules::CoverSpot(PlayerXY, Forward.IsNearlyZero() ? FVector2D(1.f, 0.f) : Forward);
	if (Lake->GetGroundZ(XY) < Lake->GetWaterZ())
	{
		XY = PlayerXY + FVector2D(-Forward.Y, Forward.X).GetSafeNormal() * 200.f;
	}
	const FVector Location(XY.X, XY.Y, FMath::Max(Lake->GetGroundZ(XY), Player->GetActorLocation().Z - 200.f) + GunnerRules::HeightCm * 0.5f + 30.f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Gunner = GetWorld()->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Location, FRotator(0.f, Player->GetControlRotation().Yaw + 180.f, 0.f), Params);
	UE_LOG(LogLakeGame, Log, TEXT("The machine gunner joins on level %d"), DayClock.Day);
}

void ALakeGameMode::UpdateSun()
{
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		// Stays put all level; big castle uses midnight (stage 5), castle uses golden morning sun (stage 7), survival/grand castle/test use noon (stage 0).
		Lake->SetSunStage(bBigCastle ? 5 : bCastle ? 7 : (bSurvival || bSurvival2 || bGrandCastle || bTest) ? 0 : DayRules::StageForLevel(DayClock.Day));
	}
}

void ALakeGameMode::SpawnFighter(int32 Day)
{
	if (IsValid(Fighter))
	{
		Fighter->Destroy();
	}
	Fighter = nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Waves.Plan.bFighter || !Lake)
	{
		return;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector2D XY = FVector2D(Origin) + FighterRules::SpawnXY(Lake->GetTerrain()) * 100.f;
	const FVector Location(XY.X, XY.Y, Lake->GetGroundZ(XY) + FighterRules::HeightCm * 0.5f + 30.f);
	// Facing over the lake towards the player's side.
	const FRotator Facing = (Lake->GetPlayerSpawnTransform().GetLocation() - Location).GetSafeNormal2D().Rotation();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Fighter = GetWorld()->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), Location, Facing, Params);
	UE_LOG(LogLakeGame, Log, TEXT("Fighter (Meshy ally) joins on day %d at %s"), Day, *Location.ToString());
}

void ALakeGameMode::ClearField()
{
	for (AEnemyBase* E : Enemies)
	{
		if (IsValid(E))
		{
			E->Destroy();
		}
	}
	Enemies.Reset();
	for (TActorIterator<AExplosive> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
}

void ALakeGameMode::EndDay()
{
	if (MatchState != ELakeMatchState::Playing)
	{
		return;
	}
	MatchState = ELakeMatchState::DayEnd;
	bShopHealUsed = false;
	SpawnQueue.Reset();
	SetGunner(false);
	// A level beaten: 40% of the max health back (a survival wave: 5%).
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->Heal(Player->GetMaxHealth() * (bSurvival ? SurvivalRules::HealAfterWave : 0.4f));
	}
	UE_LOG(LogLakeGame, Log, TEXT("Level %d beaten (%d EUR, score %d)"), DayClock.Day, Euros, Score);
	if (bSurvival)
	{
		OfferSurvivalBest();
	}
	if (bSurvival2)
	{
		OfferSurvival2Best();
	}
	if (bBigCastle)
	{
		OfferBigCastleRecord();
	}
	if (bCastle)
	{
		OfferCastleRecords();
	}
	if (IsLakeCampaign())
	{
		OfferLakeLevelBeaten(DayClock.Day);
		if (DayClock.Day >= LevelPlans::MaxLakeDays)
		{
			bLakeVictory = true;
			if (!bBossVictoryBanner)
			{
				if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
				{
					Audio->PlayVictory();
				}
			}
			bBossVictoryBanner = false;
		}
	}
	RecordScore();
	UGameplayStatics::SetGamePaused(this, true);
	SetMenuModeAll(true);
	if (bSurvival2 || bBigCastle)
	{
		// Survival 2, Big Castle: shop opens automatically after every single wave!
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
			{
				HUD->SetScreen(EMenuScreen::Shop);
			}
		}
	}
	if (IsLakeCampaign())
	{
		AskForRating(DayClock.Day);
	}
}

void ALakeGameMode::AskForRating(int32 Day)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AFPSHUD* HUD = PC ? PC->GetHUD<AFPSHUD>() : nullptr;
	if (HUD && !ALakeShotDirector::IsRequested() && RateApp::ShouldAsk(bCastle, Day, RateApp::GetAnswer()))
	{
		HUD->SetScreen(EMenuScreen::RateApp);
		UE_LOG(LogLakeGame, Log, TEXT("Asking for a rating"));
	}
}

void ALakeGameMode::RecordScore()
{
	// Survival / Survival 2 / Castle / Labyrinth have their own records; test does not record highscores.
	if (bSurvival || bSurvival2 || bGrandCastle || bBigCastle || bTest || bCastle || bLabyrinth || MatchState == ELakeMatchState::Menu || !Highscore.Offer(Score, DayClock.Day))
	{
		return;
	}
	bNewHighscore = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestScore = Highscore.Score;
		Saves->BestScoreLevel = Highscore.Level;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("New highscore: %d (level %d)"), Highscore.Score, Highscore.Level);
}

void ALakeGameMode::NextDay()
{
	if (MatchState != ELakeMatchState::DayEnd || bCastleVictory || bLakeVictory)
	{
		return;
	}
	if (bLabyrinth)
	{
		const int32 NextLvl = LabyrinthRules::IsImplemented(LabyrinthLevel + 1) ? (LabyrinthLevel + 1) : LabyrinthLevel;
		StartLabyrinthLevel(NextLvl);
		return;
	}
	if (bTest)
	{
		Kills = 0;
		TestKilled = 0;
		GoToDay(1);
		return;
	}
	GoToDay(DayClock.Day + 1);
}

void ALakeGameMode::ReplayFromDay1()
{
	// New Game+: keep all current weapons, upgrades, and Euros; restart campaign from Day 1.
	if (!IsLakeCampaign())
	{
		return; // Castle Defence always starts over from nothing
	}
	// A new play for the victory screen: its own time, kills and headshots.
	Kills = 0;
	RunStats = FRunStats();
	bGunnerFallen = false;
	Allies = FLakeAllies::Draw(Rng);
	UGameplayStatics::SetGamePaused(this, false);
	bPaused = false;
	bInStartShop = false;
	bLakeVictory = false;
	bBossVictoryBanner = false;
	ClearField();
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->SetHealth(Player->GetMaxHealth());
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
		Player->GetArsenalMutable().RefillGuns();
		Player->WeaponsChanged();
	}
	MatchState = ELakeMatchState::Playing;
	SetMenuModeAll(false);
	Special = SpecialRules::FChoice(); // the special items of the last round are over: choose again
	MineSpots.Reset();
	MineMarks.Reset();
	StartDay(1, false);
	ShowSpecialChoice();
}

void ALakeGameMode::GoToDay(int32 Day)
{
	UGameplayStatics::SetGamePaused(this, false);
	bPaused = false;
	bInStartShop = false;
	bShopBeforeDay = false;
	bChoosingSpecial = false;
	Day = bCastle ? FMath::Clamp(Day, 2, CastleSurvivalRules::Days) : IsLakeCampaign() ? FMath::Min(Day, LevelPlans::MaxLakeDays) : Day;
	MineSpots = MinesOn(Day); // (while the mines of the day before still lie there)
	MineMarks = Special.MinesHidden() ? TArray<FVector>() : MineSpots; // the same places are marked again to begin with
	ClearField();
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		if (Lake && !bCastle && !bBigCastle) // Castle Defence, Big Castle: the next day / wave starts where the player stands
		{
			Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
		Player->EndPlanting();
		Player->GetArsenalMutable().RefillGuns();
		Player->WeaponsChanged();
	}
	MatchState = ELakeMatchState::Playing;
	SetMenuModeAll(false);
	StartDay(Day);
}

FString ALakeGameMode::ApplyCode(const FString& Typed)
{
	if (DayLock::IsStoreBuild() && DayLock::IsReviewCode(Typed))
	{
		Lock.bReviewer = true;
		SaveLock();
		return TEXT("Review code accepted: everything is unlocked");
	}
	const Codes::FCode Code = AreCodesAllowed() ? Codes::Parse(Typed) : Codes::FCode(); // no cheats in the store version
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	switch (Code.Kind)
	{
	case Codes::EKind::Invincibility:
		if (!Player)
		{
			break;
		}
		if (Player->IsInvincible())
		{
			Player->SetInvincible(0.f);
			return TEXT("Invincibility OFF");
		}
		Player->SetInvincible(Code.Value);
		return TEXT("Invincibility ON for 10 minutes");
	case Codes::EKind::SkipTime:
		if (MatchState != ELakeMatchState::Playing)
		{
			return TEXT("Time can only be skipped while playing");
		}
		if (bLabyrinth)
		{
			SkipLabyrinthTime(Code.Value * 60.f);
			return FString::Printf(TEXT("The enemies' clock jumps on %d minutes"), FMath::RoundToInt(Code.Value));
		}
		if (bGrandCastle)
		{
			SkipGrandTime(Code.Value * 60.f);
			return FString::Printf(TEXT("The clock jumps on %d minutes (no record this time)"), FMath::RoundToInt(Code.Value));
		}
		DayClock.Skip(Code.Value);
		return TEXT("The sun stays put now: nothing to skip");
	case Codes::EKind::AddHealth:
		if (!Player)
		{
			break;
		}
		Player->AddHealthBonus(Code.Value, Codes::Duration);
		bGrandCheated |= bGrandCastle;
		return FString::Printf(TEXT("+%d health for 10 minutes"), FMath::RoundToInt(Code.Value));
	case Codes::EKind::SkipDays:
	{
		if (MatchState != ELakeMatchState::Playing && MatchState != ELakeMatchState::DayEnd && MatchState != ELakeMatchState::Briefing && !IsPlanting())
		{
			return TEXT("Missions and days can only be skipped in a game");
		}
		if (bLabyrinth)
		{
			const int32 Level = LabyrinthRules::ClampPlayableLevel(LabyrinthLevel + FMath::Min(FMath::RoundToInt(Code.Value), LabyrinthRules::TotalLevels));
			if (Level == LabyrinthLevel)
			{
				return TEXT("This is the last level");
			}
			// Counts as reached from now on, like a level one has played up to.
			LabyrinthHighestReached = FMath::Max(GetLabyrinthHighestReached(), Level);
			if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
			{
				Saves->LabyrinthHighestReached = LabyrinthHighestReached;
				Saves->LabyrinthLevelsThen = LabyrinthRules::TotalLevels;
				Saves->Write();
			}
			StartLabyrinthLevel(Level);
			return FString::Printf(TEXT("Labyrinth %d"), Level);
		}
		if (bCastle && bCastleVictory)
		{
			return TEXT("The castle is already saved");
		}
		const int32 Day = bCastle ? FMath::Min(Codes::DayAfterSkip(CastleDay, FMath::RoundToInt(Code.Value)), CastleSurvivalRules::Days)
			: Codes::DayAfterSkip(DayClock.Day, FMath::RoundToInt(Code.Value));
		GoToDay(Day);
		return FString::Printf(TEXT("%s %d"), bCastle ? TEXT("Day") : TEXT("Mission"), Day);
	}
	case Codes::EKind::AddMoney:
		Euros += FMath::RoundToInt(Code.Value);
		return FString::Printf(TEXT("+%d euros"), FMath::RoundToInt(Code.Value));
	default:
		break;
	}
	return TEXT("Unknown code");
}

TArray<FLakeSaveEntry> ALakeGameMode::GetSaves() const
{
	const ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
	return Saves ? Saves->Entries : TArray<FLakeSaveEntry>();
}

bool ALakeGameMode::SaveGame(const FString& Name)
{
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate();
	if (!CanSave() || !Player || !Saves)
	{
		return false;
	}
	const FLakeSaveEntry E = MakeSave(*Player, Name);
	const bool bOk = Saves->Add(E);
	UE_LOG(LogLakeGame, Log, TEXT("Saved '%s' (day %d): %s"), *E.Name, E.Day, bOk ? TEXT("ok") : TEXT("FAILED"));
	return bOk;
}

FLakeSaveEntry ALakeGameMode::MakeSave(const AFPSCharacter& Player, const FString& Name) const
{
	FLakeSaveEntry E;
	// Saved at the end of a day: the next load starts the following day (or Day 1 after the Lake's victory for New Game+).
	E.Day = bLakeVictory ? 1 : (MatchState == ELakeMatchState::DayEnd ? DayClock.Day + 1 : DayClock.Day);
	E.Health = bLakeVictory ? Player.GetMaxHealth() : Player.GetHealthToSave();
	E.MaxHealthLevel = Player.GetMaxHealthLevel();
	E.Money = Euros;
	// (After the Lake's victory the save is a new play from day 1: its time, kills and headshots start over.)
	E.Kills = bLakeVictory ? 0 : Kills;
	E.PlaySeconds = bLakeVictory ? 0.0 : RunStats.Seconds;
	E.Headshots = bLakeVictory ? 0 : RunStats.Headshots;
	E.DaySeconds = bLakeVictory ? TArray<double>() : RunStats.DaySeconds;
	E.bGunnerFallen = !bLakeVictory && bGunnerFallen;
	E.StartGunsTaken = StartGunsTaken; // (after the victory too: the weapons are kept)
	E.FighterMission = bLakeVictory ? 0 : Allies.FighterMission; // (0: drawn when it is loaded)
	E.GunnerMission = bLakeVictory ? 0 : Allies.GunnerMission;
	// (Saved in the middle of a mission it starts again from before it: he is there for it once more.)
	E.bAllyHired = bAllyHired || (MatchState != ELakeMatchState::DayEnd && IsValid(Ally) && !Ally->IsDead());
	E.bShopHealUsed = bShopHealUsed;
	E.Score = Score;
	E.bSurvival = bSurvival;
	E.bNothingness = bNothingness;
	E.bCastle = bCastle;
	if (bCastle)
	{
		E.Day = FMath::Min(E.Day, CastleSurvivalRules::Days);
		E.FighterHealth = IsValid(Fighter) && !Fighter->IsDead() ? Fighter->GetHealth() : 0.f;
		E.GunnerHealth = IsValid(Gunner) && !Gunner->IsDead() ? Gunner->GetHealth() : 0.f;
		E.bCastleMap = bCastleMap;
	}
	E.Name = Name.TrimStartAndEnd();
	if (E.Name.IsEmpty())
	{
		E.Name = E.DayLabel();
	}
	E.SavedAt = FDateTime::Now();
	E.StoreDifficulty(FGameSettings::Get());
	E.StoreArsenal(Player.GetArsenalToSave());
	if (!bLakeVictory) // (after the victory: a new play, with a new choice)
	{
		E.StoreSpecialChoice(Special);
		E.MinePlaces = MinesOn(E.Day);
		if (Special.BarrelsStay())
		{
			E.Barrels = MatchState == ELakeMatchState::DayEnd ? ABarrel::Standing(GetWorld()) : DayBarrels;
		}
	}
	return E;
}

bool ALakeGameMode::ContinueLake()
{
	return LoadGame(ULakeSaveGame::Newest(GetSaves(), ESaveKind::Lake));
}

bool ALakeGameMode::LoadGame(int32 Index)
{
	const TArray<FLakeSaveEntry> Saves = GetSaves();
	if (!Saves.IsValidIndex(Index))
	{
		return false;
	}
	const FLakeSaveEntry& S = Saves[Index];
	if ((S.bSurvival || S.bCastle) && !AreExtrasUnlocked())
	{
		ShowExtrasLocked();
		return true;
	}
	// Castle Defence loads always come into a freshly built castle (the day-4 gate whole again, no leftovers), unless
	// this is that fresh map already (still in the castle's first briefing / its menu).
	const bool bFreshCastle = bCastle && (MatchState == ELakeMatchState::Menu || (MatchState == ELakeMatchState::Briefing && CastleDay == 1 && Kills == 0));
	if (MatchState == ELakeMatchState::Dead || bTest || bSurvival2 || bGrandCastle || bBigCastle || bMulti || S.bSurvival != bSurvival || S.bNothingness != bNothingness || S.bCastle != bCastle || (bCastle && !bFreshCastle))
	{
		// Clean slate (or the other mode's map): reload the map, then load (InitGame picks the options up).
		UGameplayStatics::SetGamePaused(this, false);
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true,
			FString::Printf(TEXT("NewGame?Load=%d%s"), Index, S.bCastle ? TEXT("?Castle") : S.bNothingness ? TEXT("?Survival?Nothingness") : S.bSurvival ? TEXT("?Survival") : TEXT("")));
		return true;
	}
	if (MatchState == ELakeMatchState::Menu)
	{
		StartNewGame(false);
	}
	ApplySave(Saves[Index]);
	return true;
}

void ALakeGameMode::ApplySave(const FLakeSaveEntry& Entry)
{
	UGameplayStatics::SetGamePaused(this, false);
	bPaused = false;
	bInStartShop = false;
	bChoosingSpecial = false;
	Special = Entry.GetSpecialChoice();
	MineSpots = Entry.GetMinePlaces();
	MineMarks = Special.MinesHidden() ? TArray<FVector>() : MineSpots;
	if (HasDifficulty())
	{
		Entry.RestoreDifficulty(FGameSettings::Get()); // before the waves are planned
	}
	ClearField();
	ABarrel::RemoveAll(GetWorld());
	for (const FVector4& B : Entry.Barrels)
	{
		ABarrel::Place(GetWorld(), FVector(B), FMath::FRandRange(0.f, 360.f), B.W, UGameplayStatics::GetPlayerPawn(this, 0));
	}
	Euros = Entry.Money;
	bAllyHired = Entry.bAllyHired;
	bShopHealUsed = Entry.bShopHealUsed;
	Kills = Entry.Kills;
	RunStats.Seconds = Entry.PlaySeconds;
	RunStats.Headshots = Entry.Headshots;
	RunStats.DaySeconds = Entry.DaySeconds;
	bGunnerFallen = Entry.bGunnerFallen;
	StartGunsTaken = Entry.GetStartGunsTaken();
	Allies.FighterMission = Entry.FighterMission;
	Allies.GunnerMission = Entry.GunnerMission;
	if (!Allies.IsSet())
	{
		Allies = FLakeAllies::Draw(Rng); // from before they were drawn
	}
	Score = FMath::Max(Entry.Score, 0);
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->EndPlanting();
		Entry.RestoreArsenal(Player->GetArsenalMutable());
		Player->GetArsenalMutable().RefillGuns(); // as before any day (GoToDay)
		Player->WeaponsChanged();
		Player->SetMaxHealthLevel(Entry.MaxHealthLevel);
		Player->SetHealth(Entry.Health);
		if (bNothingness)
		{
			Player->NewLevelRefill(); // (the grenades too)
		}
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
	}
	MatchState = ELakeMatchState::Playing;
	SetMenuModeAll(false);
	// Everything stands as before that day began, the shop too if there was one between the days (user's wish).
	bShopBeforeDay = !bCastle || CastleSurvivalRules::ShopAfterDay(FMath::Clamp(Entry.Day, 1, CastleSurvivalRules::Days) - 1);
	if (bCastle)
	{
		// Castle Defence: that day again from its briefing, with the allies as they were (a fallen one stays gone).
		bCastleVictory = false;
		bCastleMap = Entry.bCastleMap;
		SpawnCastleAllies();
		if (Entry.FighterHealth > 0.f && IsValid(Fighter))
		{
			Fighter->RestoreHealth(Entry.FighterHealth);
		}
		else if (IsValid(Fighter))
		{
			Fighter->Destroy();
			Fighter = nullptr;
		}
		if (Entry.GunnerHealth > 0.f && IsValid(Gunner))
		{
			Gunner->RestoreHealth(Entry.GunnerHealth);
		}
		else if (IsValid(Gunner))
		{
			Gunner->Destroy();
			Gunner = nullptr;
		}
		StartCastleDay(FMath::Clamp(Entry.Day, 1, CastleSurvivalRules::Days));
	}
	else
	{
		// A new play saved on the victory screen: the special items are chosen first.
		const bool bChoose = IsLakeCampaign() && Entry.Day <= 1 && Special.Plan == SpecialRules::EPlan::NotChosen && !ALakeShotDirector::IsRequested();
		StartDay(Entry.Day, !bChoose);
		if (bChoose)
		{
			ShowSpecialChoice();
		}
		else if (bSurvival && !bNothingness && !ALakeShotDirector::IsRequested())
		{
			OpenStartShop(); // no briefing there: the shop itself, START begins the wave
		}
	}
	UE_LOG(LogLakeGame, Log, TEXT("Loaded '%s' (%sday %d, %.0f health, %d EUR)"), *Entry.Name, bCastle ? TEXT("castle ") : TEXT(""), Entry.Day, Entry.Health, Entry.Money);
}

bool ALakeGameMode::CanSave() const
{
	if (bTest || bSurvival2 || bGrandCastle || bBigCastle || bMulti || bLabyrinth || MatchState == ELakeMatchState::Menu || MatchState == ELakeMatchState::Dead)
	{
		return false;
	}
	// Castle Defence: only between days (its Victory is the end: nothing to go on with).
	return !bCastle || (MatchState == ELakeMatchState::DayEnd && !bCastleVictory);
}

int32 ALakeGameMode::GetAliveEnemies() const
{
	int32 N = 0;
	for (const AEnemyBase* E : Enemies)
	{
		if (IsValid(E) && !E->IsDead())
		{
			++N;
		}
	}
	return N;
}

int32 ALakeGameMode::GetAlive(EEnemyKind Kind) const
{
	int32 N = 0;
	for (const AEnemyBase* E : Enemies)
	{
		if (IsValid(E) && !E->IsDead() && E->GetKind() == Kind)
		{
			++N;
		}
	}
	return N;
}

int32 ALakeGameMode::GetAliveCounted() const
{
	int32 N = 0;
	for (const AEnemyBase* E : Enemies)
	{
		const AEnemyCreature* C = Cast<AEnemyCreature>(E);
		if (IsValid(E) && !E->IsDead() && E->bCountsForLevel && !(C && C->IsStationedInHut()))
		{
			++N;
		}
	}
	return N;
}

EMusicMode ALakeGameMode::MusicModeOf(MultiRules::EMap Map)
{
	switch (Map)
	{
	case MultiRules::EMap::Fog:         return EMusicMode::Fog;
	case MultiRules::EMap::Ruins:       return EMusicMode::Ruins;
	case MultiRules::EMap::GrandCastle: return EMusicMode::GrandCastle;
	case MultiRules::EMap::BigCastle:
	case MultiRules::EMap::CastleDefence: return EMusicMode::Castle;
	case MultiRules::EMap::Labyrinth:   return EMusicMode::Labyrinth;
	default:                            return EMusicMode::Nothingness;
	}
}

FMusicStateInput ALakeGameMode::GetMusicState() const
{
	FMusicStateInput State;
	if (const ALakeWorld* Lake = bMulti ? ALakeWorld::Find(GetWorld()) : nullptr)
	{
		State.Mode = MusicModeOf(Lake->GetMultiMap());
	}
	else if (bLabyrinth)
	{
		State.Mode = EMusicMode::Labyrinth;
	}
	else if (bGrandCastle)
	{
		State.Mode = EMusicMode::GrandCastle;
	}
	else if (bCastle)
	{
		State.Mode = EMusicMode::Castle;
	}
	else if (bMulti || bTest || bNothingness)
	{
		State.Mode = EMusicMode::Nothingness;
	}
	else if (bBigCastle)
	{
		State.Mode = EMusicMode::Castle;
	}
	else if (bSurvival2)
	{
		State.Mode = EMusicMode::Ruins;
	}
	else if (bSurvival)
	{
		State.Mode = EMusicMode::Fog;
	}
	else
	{
		State.Mode = EMusicMode::Lake;
	}

	State.bInMenu = (MatchState == ELakeMatchState::Menu);
	// From NEW GAME on (start shop, special item, briefing) the calm music, until the player can move.
	State.bInBriefing = MatchState == ELakeMatchState::Briefing || IsPlanting() || bInStartShop || bChoosingSpecial;
	State.bPlaying = (MatchState == ELakeMatchState::Playing);
	State.Day = bCastle ? CastleDay : DayClock.Day;
	State.bBossActive = bCastle
		? (CastleBossBrute.IsValid() && !CastleBossBrute->IsDead())
		: bLabyrinth ? GetLabyrinthBrute() != nullptr
		: bGrandCastle ? GetGrandBoss() != nullptr
		: (IsLakeCampaign() && (GetLakeBowGiant() || GetLakeBossBrute() || GetLakeCrocodile() || GetLakeFireFlyers().Num() > 0));
	if (const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		State.bPlayerAlive = !Player->IsDead();
		State.PlayerHealth = Player->GetHealth();
		State.PlayerMaxHealth = Player->GetMaxHealth();
	}

	if (bCastle)
	{
		State.RemainingEnemies = (CastleWave > 0) ? (GetAliveEnemies() + CastleSpawnQueue.Num() + CastleGiantsToCome) : 0;
	}
	else if (State.Mode == EMusicMode::Lake)
	{
		const int32 AliveCounted = GetAliveCounted();
		if (AllKilledTime >= 0.f || (Waves.IsComplete(AliveCounted, SpawnQueue.Num() == 0) && Garrison.Left() <= 0))
		{
			State.RemainingEnemies = 0;
		}
		else
		{
			State.RemainingEnemies = FMath::Max(Waves.Remaining(), AliveCounted + SpawnQueue.Num());
		}
	}
	else
	{
		State.RemainingEnemies = GetAliveEnemies();
	}

	return State;
}

int32 ALakeGameMode::SpawnUnit(const FSpawnUnit& Unit)
{
	const ESpawnFrom From = Unit.From == ESpawnFrom::Player ? CloseShare.Next(Rng) : Unit.From;
	if (Unit.Kind != EEnemyKind::Flyer)
	{
		int32 Spawned = 0;
		for (int32 i = 0; i < Unit.Count; ++i)
		{
			Spawned += SpawnEnemy(Unit.Kind, Unit.Variant, true, 0.f, true, nullptr, nullptr, From) ? 1 : 0;
		}
		return Spawned;
	}
	// Flyers in threes, each at its own height; the highest and lowest climb back after each swoop. The lowest carries
	// the passenger, high enough (9 m+) for a snake to hang under it.
	TArray<float> Heights;
	for (int32 i = 0; i < Unit.Count; ++i)
	{
		Heights.Add(SpawnRules::RandomFlyHeight(Rng));
		if (Unit.HasPassenger())
		{
			Heights.Last() = FMath::Max(Heights.Last(), 9.f + i * 0.5f);
		}
	}
	const TArray<bool> Climbs = SpawnRules::FlyersClimbBack(Heights);
	int32 Lowest = 0;
	for (int32 i = 1; i < Heights.Num(); ++i)
	{
		Lowest = Heights[i] < Heights[Lowest] ? i : Lowest;
	}
	int32 Spawned = 0;
	for (int32 i = 0; i < Unit.Count; ++i)
	{
		AEnemyCreature* Flyer = Cast<AEnemyCreature>(SpawnEnemy(EEnemyKind::Flyer, EEnemyVariant::Normal, true, Heights[i], Climbs[i], nullptr, nullptr, From));
		if (!Flyer)
		{
			continue;
		}
		++Spawned;
		if (i == Lowest && Unit.HasPassenger())
		{
			const FVector Below = Flyer->GetActorLocation() - FVector(0.f, 0.f, Flyer->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 150.f);
			if (AEnemyBase* Passenger = SpawnEnemy(Unit.Passenger, EEnemyVariant::Normal, true, 0.f, true, &Below))
			{
				Flyer->CarryPassenger(Passenger);
				Passenger->EnterFromWoods(Flyer->GetEntryPoint()); // (dropped out there it still gets in)
				++Spawned;
			}
		}
	}
	return Spawned;
}

AEnemyBase* ALakeGameMode::SpawnEnemy(EEnemyKind Kind, EEnemyVariant Variant, bool bCounted, float FlyHeightMetres, bool bFlyerClimbsBack, const FVector* At,
	const FVector2D* GroundXY, ESpawnFrom From)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Lake || !Player)
	{
		return nullptr;
	}
	const FVector Origin = Lake->GetActorLocation();
	FVector Location;
	SpawnRules::FWoodsEntry Across;
	bool bAcross = false;
	if (At)
	{
		Location = *At;
	}
	else
	{
		const FVector2D PlayerXY = FVector2D(Player->GetActorLocation() - Origin) / 100.f;
		FVector2D XY = GroundXY ? *GroundXY : FVector2D::ZeroVector;
		if (!GroundXY)
		{
			if (!SpawnRules::ChooseEntry(Lake->GetTerrain(), PlayerXY, From, CameAround, Rng, Across))
			{
				return nullptr;
			}
			bAcross = true;
			XY = Across.From; // in the fog
		}
		const float GroundZ = Lake->GetGroundZ(FVector2D(Origin) + XY * 100.f);
		Location = FVector(Origin.X + XY.X * 100.f, Origin.Y + XY.Y * 100.f, GroundZ);
	}
	const FRotator Facing = (Player->GetActorLocation() - Location).GetSafeNormal2D().Rotation();
	const ESpawnActorCollisionHandlingMethod Handling = At ? ESpawnActorCollisionHandlingMethod::AlwaysSpawn : ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AEnemyBase* Enemy = nullptr;
	if (Kind == EEnemyKind::Snake)
	{
		ASnakeEnemy* Snake = GetWorld()->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, Handling);
		if (Snake)
		{
			// Carried snakes are the short ones (they hang under a flyer).
			Snake->SetLength(At ? SpawnRules::SnakeMinLength : SpawnRules::RandomSnakeLength(Rng));
		}
		Enemy = Snake;
	}
	else if (Kind >= EEnemyKind::Slime)
	{
		Enemy = LakeGameModeLocal::SpawnMeshyKind(GetWorld(), Kind, FTransform(Facing, Location), Handling, Rng);
	}
	else if (Kind == EEnemyKind::Tree)
	{
		Enemy = GetWorld()->SpawnActorDeferred<ATreeEnemy>(ATreeEnemy::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, Handling);
	}
	else
	{
		AEnemyCreature* Creature = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, Handling);
		if (Creature)
		{
			Creature->SetKind(Kind, SpawnRules::RandomGiantHeight(Rng));
			Creature->SetVariant(Variant);
			if (Kind == EEnemyKind::Flyer)
			{
				Creature->SetFlyerStyle(FlyHeightMetres > 0.f ? FlyHeightMetres : SpawnRules::RandomFlyHeight(Rng), bFlyerClimbsBack);
			}
		}
		Enemy = Creature;
	}
	if (!Enemy)
	{
		return nullptr;
	}
	Enemy->bCountsForLevel = bCounted;
	// Stand on the ground (capsule sized by the kind / length), flyers up in the air; a passenger right where it is
	// held.
	if (!At)
	{
		Location.Z += Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f + (Kind == EEnemyKind::Flyer ? FMath::Min(Cast<AEnemyCreature>(Enemy)->GetFlyerBrain().FlyHeightCm, bAcross ? SpawnRules::FlyStartMaxHeight * 100.f : 1.e6f) : LakeGameModeLocal::SpawnLift(Enemy));
	}
	Enemy->FinishSpawning(FTransform(Facing, Location));
	if (bAcross)
	{
		const FVector2D Entry = FVector2D(Origin) + Across.Entry * 100.f;
		Enemy->EnterFromWoods(Entry);
	}
	Enemies.Add(Enemy);
	UE_LOG(LogLakeGame, Log, TEXT("Spawned %s%s%s (%d alive of that kind)"), SpawnRules::Spec(Kind).Name,
		Variant == EEnemyVariant::Brute ? TEXT(" (brute)") : Variant == EEnemyVariant::Runner ? TEXT(" (runner)") : TEXT(""), At ? TEXT(", carried") : TEXT(""), GetAlive(Kind));
	return Enemy;
}

void ALakeGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

#if !UE_BUILD_SHIPPING
	// Frame-rate log (read with tools/phone-logs.sh in Development builds, no need to look at the phone).
	PerfFrames++;
	PerfTime += FApp::GetDeltaTime();
	PerfWorst = FMath::Max(PerfWorst, float(FApp::GetDeltaTime()));
	if (PerfTime >= 5.f)
	{
		FIntPoint Res(0, 0);
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
		{
			Res = GEngine->GameViewport->Viewport->GetSizeXY();
		}
		UE_LOG(LogLakeGame, Log, TEXT("[perf] %.1f fps average, worst frame %.0f ms | game %.1f ms, render %.1f ms, gpu %.1f ms | %dx%d"),
			PerfFrames / PerfTime, PerfWorst * 1000.f, FPlatformTime::ToMilliseconds(GGameThreadTime),
			FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)), Res.X, Res.Y);
		PerfFrames = 0;
		PerfTime = 0.f;
		PerfWorst = 0.f;
	}
#endif

	Enemies.RemoveAll([](const TObjectPtr<AEnemyBase>& E) { return !IsValid(E); });
	for (Rewards::FKillPopup& Popup : KillPopups)
	{
		Popup.Age += DeltaSeconds;
	}
	KillPopups.RemoveAll([](const Rewards::FKillPopup& P) { return P.IsDone(); });

	if (MatchState == ELakeMatchState::Menu && MenuCamera)
	{
		// Slow pan across the lake behind the menu.
		MenuPan += DeltaSeconds;
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		const float BaseYaw = Lake ? Lake->GetPlayerSpawnTransform().Rotator().Yaw : 0.f;
		MenuCamera->SetActorRotation(FRotator(-4.f, BaseYaw + 25.f * FMath::Sin(MenuPan * 0.12f), 0.f));
	}

	if (bMulti)
	{
		UpdateGameState();
	}
	if (MatchState != ELakeMatchState::Playing)
	{
		return;
	}
	if (bMulti && !bMultiWaiting && GetNumPlayers() > 0 && GetLivingPlayers().Num() == 0)
	{
		OnPlayerDied(); // (the one still standing has left the game)
		return;
	}
	if (bMulti && !bSurvival && TickMultiTogether(DeltaSeconds))
	{
		return;
	}
	if (AFPSCharacter* Player = bMulti ? nullptr : Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) // (not in multiplayer: the same for both)
	{
		// Low health comes back slowly; with instinct any health does, and faster while it isn't low.
		const bool bInstinct = Player->GetArsenal().bInstinct, bLow = MusicRules::IsLowHealth(GetMusicState());
		Player->Heal(LowHealthRegen.Tick(DeltaSeconds, bInstinct || bLow, bInstinct ? InstinctRules::PerSecond(bLow) : FLowHealthRegen::PointsPerSecond));
	}
	if (bBigCastle)
	{
		TickBigCastle(DeltaSeconds);
		return;
	}
	if (bLabyrinth)
	{
		TickLabyrinth(DeltaSeconds);
		return;
	}
	if (bCastle)
	{
		TickCastle(DeltaSeconds);
		return;
	}
	if (bGrandCastle)
	{
		TickGrandSurvival(DeltaSeconds);
		return;
	}
	if (bSurvival2)
	{
		TickSurvival2(DeltaSeconds);
		return;
	}
	if (bTutorial)
	{
		TickTutorial(DeltaSeconds);
		return;
	}
	if (bTest)
	{
		TickTest(DeltaSeconds);
		return;
	}
	if (bMulti)
	{
		TickMulti(DeltaSeconds);
		return;
	}
	if (bSurvival)
	{
		TickSurvival(DeltaSeconds);
		return;
	}
	// The sun stands still; the waves come one after another, FWaveRun::Advance says when.
	DayClock.Tick(DeltaSeconds);
	if (AllKilledTime < 0.f)
	{
		RunStats.Tick(DeltaSeconds, DayClock.Day); // stops the moment the level is won
	}
	if (bBossVictoryBanner)
	{
		AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
		if (AllKilledTime > 3.5f)
		{
			EndDay();
		}
		return;
	}
	if (!Waves.IsQuiet())
	{
		TickHutArchers(DeltaSeconds);
	}
	TickLakeFinale(DeltaSeconds);
	if (!Finale.bBruteDead) // (then only the crocodile is left)
	{
		TickCastleSpiders(DeltaSeconds);
	}
	if (Finale.bBruteDead)
	{
		return; // no more waves: only the crocodile is left
	}
	const int32 AliveCounted = GetAliveCounted();
	Waves.Tick(DeltaSeconds);
	int32 Queued = 0;
	for (const FSpawnUnit& U : SpawnQueue)
	{
		Queued += U.Enemies();
	}
	if (Waves.Advance(AliveCounted, Queued))
	{
		SpawnQueue.Append(Waves.Current()->Units);
		SpawnDelay = 0.f;
		if (!bGunnerFallen) // (fallen: his body is left to lie there until it goes by itself)
		{
			SetGunner(Allies.GunnerHelps(DayClock.Day));
		}
		UE_LOG(LogLakeGame, Log, TEXT("Level %d wave %d/%d: %d enemies"), DayClock.Day, Waves.WaveNumber(), Waves.Plan.NumWaves(), Waves.Current()->Enemies());
	}
	// A few at a time (spawning many in one frame stutters on the phone).
	SpawnDelay -= DeltaSeconds;
	if (SpawnQueue.Num() > 0 && SpawnDelay <= 0.f && FiveLeft <= 0 && SpawnQueue[0].From == ESpawnFrom::AcrossFive)
	{
		// Five at a time, side by side (mission 10): only once there is room for all of them.
		FSpawnUnit All = SpawnQueue[0];
		All.Count = FMath::Min(SpawnRules::FivePlaces, SpawnQueue.Num());
		FiveLeft = Waves.CanPlace(All, AliveCounted) ? All.Count : 0;
	}
	if (SpawnQueue.Num() > 0 && SpawnDelay <= 0.f && (SpawnQueue[0].From == ESpawnFrom::AcrossFive ? FiveLeft > 0 : Waves.CanPlace(SpawnQueue[0], AliveCounted)))
	{
		const bool bFive = SpawnQueue[0].From == ESpawnFrom::AcrossFive;
		if (SpawnUnit(SpawnQueue[0]) > 0)
		{
			SpawnQueue.RemoveAt(0);
			FiveLeft -= bFive ? 1 : 0;
			SpawnDelay = !bFive ? 0.2f : FiveLeft > 0 ? 0.04f : SpawnRules::FiveSeconds;
		}
		else
		{
			SpawnDelay = 1.f; // no spot right now: try again in a second
		}
	}
	if (Waves.IsComplete(AliveCounted, SpawnQueue.Num() == 0) && Garrison.Left() <= 0 && !Finale.BlocksDayEnd())
	{
		Waves.Killed = Waves.Total(); // (any that got lost count as killed)
		SetGunner(false);
		AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
		if (AllKilledTime > 3.f)
		{
			EndDay(); // all killed: the level is won (after a moment to read it)
			return;
		}
	}
	if (Finale.bOn || Waves.IsQuiet())
	{
		return; // the last day has no other enemies than its own: no snakes, no mosquitoes; nor does a calm start
	}
	// Snakes come as they always did: from the forest on their clock, and out of the lake.
	int32 ForestSnakes = 0;
	for (const AEnemyBase* E : Enemies)
	{
		ForestSnakes += IsValid(E) && !E->IsDead() && !E->bCountsForLevel && E->GetKind() == EEnemyKind::Snake ? 1 : 0;
	}
	if (SnakeClock.Tick(EEnemyKind::Snake, ForestSnakes, DeltaSeconds) && !SpawnEnemy(EEnemyKind::Snake))
	{
		SnakeClock.Time = SpawnRules::Spec(EEnemyKind::Snake).Interval - 1.f;
	}
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bOnGround = Player && !Player->IsDead() && !Player->IsSwimming() && Player->GetCharacterMovement()->IsMovingOnGround();
	if (LakeSnakeClock.Tick(DeltaSeconds, bOnGround))
	{
		SpawnLakeSnake();
	}
	// Night: a giant mosquito every 1.5-3 minutes, buzzing in from across the lake (not counted for the level).
	const ALakeWorld* LakeNow = ALakeWorld::Find(GetWorld());
	const bool bNight = LakeNow && LakeNow->IsNight() && Player && !Player->IsDead();
	if (NightMosquitoClock.Tick(DeltaSeconds, bNight, Rng) && !SpawnEnemy(EEnemyKind::Mosquito))
	{
		NightMosquitoClock.Time = NightMosquitoClock.Wait - 1.f; // no spot right now: try again in a second
	}
}

void ALakeGameMode::TickCastleSpiders(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Lake || !Player || !Lake->GetTerrain().HasLakeCastle())
	{
		return;
	}
	CastleSpiders.RemoveAll([](const TWeakObjectPtr<AEnemyBase>& S) { return !S.IsValid() || S->IsDead(); });
	const FLakeTerrain::FFrame Frame = Lake->GetTerrain().LakeCastleFrame();
	const float BaseZ = Lake->GetTerrain().LakeCastleBaseZ();
	const FVector Origin = Lake->GetActorLocation();
	const FVector P = (Player->GetActorLocation() - FVector(0.f, 0.f, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) - Origin) / 100.f;
	const bool bCalled = !Player->IsDead() && AllKilledTime < 0.f && LakeCastleNav::CallsSpiders(FVector(Frame.ToLocal(FVector2D(P)), P.Z - BaseZ));
	const int32 Come = CastleNest.Tick(DeltaSeconds, bCalled, CastleSpiders.Num());
	TArray<FVector> Spots = LakeCastleNav::NestSpots();
	for (int32 i = 0; i < Come && Spots.Num() > 0; ++i)
	{
		const int32 Pick = Rng.RandRange(0, Spots.Num() - 1);
		const FVector2D XY = Frame.ToWorld(Spots[Pick].X, Spots[Pick].Y);
		const FVector At = Origin + FVector(XY, BaseZ + Spots[Pick].Z + 0.75f) * 100.f;
		Spots.RemoveAt(Pick);
		if (AEnemyBase* Spider = SpawnEnemy(EEnemyKind::Spider, EEnemyVariant::Normal, false, 0.f, true, &At))
		{
			CastleSpiders.Add(Spider);
		}
	}
}

bool ALakeGameMode::SpawnLakeSnake()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Lake || !Player)
	{
		return false;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector2D XY = SpawnRules::LakeSnakeSpawn(Lake->GetTerrain(), FVector2D(Player->GetActorLocation() - Origin) / 100.f);
	FVector Location(Origin.X + XY.X * 100.f, Origin.Y + XY.Y * 100.f, Lake->GetGroundZ(FVector2D(Origin) + XY * 100.f));
	const FRotator Facing = (Player->GetActorLocation() - Location).GetSafeNormal2D().Rotation();
	ASnakeEnemy* Snake = GetWorld()->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Snake)
	{
		return false;
	}
	Snake->SetLength(SpawnRules::RandomSnakeLength(Rng));
	// On the lake bed in the shallows: it rises out of the water and slithers up the bank.
	Location.Z += Snake->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 10.f;
	Snake->FinishSpawning(FTransform(Facing, Location));
	Enemies.Add(Snake);
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FImpactInfo Splash;
		Splash.Kind = EImpactKind::Water;
		Splash.Point = FVector(Location.X, Location.Y, Lake->GetWaterZ());
		Splash.Color = FLinearColor(0.85f, 0.93f, 1.f);
		Splash.Scale = 2.5f;
		Fx->SpawnImpact(Splash);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayHiss(Location);
	}
	UE_LOG(LogLakeGame, Log, TEXT("A snake comes out of the lake at %s"), *Location.ToString());
	return true;
}

void ALakeGameMode::LayStartGuns()
{
	for (TActorIterator<AWeaponPickup> It(GetWorld()); It; ++It)
	{
		if (It->IsStartGun() || (StartGunsTaken & PickupRules::StartGunBit(It->GetWeapon())) != 0)
		{
			It->Destroy();
		}
	}
	// On the grass a few steps ahead of where the player starts: the sniper rifle to the right, shotgun to the left (the only
	// free weapons; everything else is bought in the shop).
	for (const EWeapon Gun : PickupRules::StartGuns)
	{
		if ((StartGunsTaken & PickupRules::StartGunBit(Gun)) == 0)
		{
			PlacePickup(Gun, 380.f, Gun == EWeapon::Shotgun ? -150.f : 150.f, PickupRules::StartGunBullets);
		}
	}
}

AWeaponPickup* ALakeGameMode::PlacePickup(EWeapon Weapon, float AheadCm, float RightCm, int32 Bullets)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return nullptr;
	}
	const FTransform Spawn = Lake->GetPlayerSpawnTransform();
	const FVector Ahead = Spawn.GetRotation().GetForwardVector(), Right = Spawn.GetRotation().GetRightVector();
	FVector P = Spawn.GetLocation() + Ahead * AheadCm + Right * RightCm;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PickupGround), false);
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Params.AddIgnoredActor(Player);
	}
	if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 400.f), P - FVector(0, 0, 1500.f), ECC_WorldStatic, Params))
	{
		P = Hit.ImpactPoint;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AWeaponPickup* Pickup = GetWorld()->SpawnActor<AWeaponPickup>(AWeaponPickup::StaticClass(), P, Spawn.Rotator(), SP))
	{
		Pickup->SetWeapon(Weapon);
		Pickup->SetBullets(Bullets);
		UE_LOG(LogLakeGame, Log, TEXT("%s lies at %s"), FWeaponSpec::Get(Weapon).Name, *P.ToString());
		return Pickup;
	}
	return nullptr;
}

void ALakeGameMode::OnEnemyKilled(AEnemyBase* Enemy)
{
	if (bGrandCastle)
	{
		if (Enemy)
		{
			OnGrandKill(*Enemy); // points, not euros
		}
		return;
	}
	if (bTutorial)
	{
		if (Enemy && Enemy->WasKilledByPlayer())
		{
			TutorialDo(TutorialRules::EAction::HitTarget); // no money, no records
		}
		return;
	}
	// Money, the same in every mode: 100 x its max health / 200 for a kill, 50 less for an assist, nothing for an
	// enemy the player never hurt (Rewards::Payout).
	// The score counts what it is worth, whatever MONEY GAINED the player chose: records stay comparable.
	const int32 Worth = Enemy ? Rewards::Payout(Enemy->GetMaxHealth(), Enemy->WasKilledByPlayer(), Enemy->WasHurtByPlayer()) : 0;
	const int32 Pay = Rewards::Scaled(Worth, FGameSettings::Get().MoneyScale());
	Euros += Pay;
	Score += Worth;
	if (bCastle)
	{
		// Castle Defence: the kill count is ONLY the player's own killing blows (not ally kills).
		if (Enemy && Enemy->WasKilledByPlayer())
		{
			++Kills;
			OfferCastleRecords();
		}
	}
	else
	{
		++Kills;
	}
	if (Enemy)
	{
		RunStats.OnKill(Enemy->WasKilledByPlayer(), Enemy->bKilledByHeadshot);
		bPlayerKilledToday |= Enemy->WasKilledByPlayer();
	}
	if (bSurvival2)
	{
		OfferSurvival2Best();
	}
	if (bBigCastle)
	{
		OfferBigCastleRecord();
	}
	if (bTest)
	{
		++TestKilled;
	}
	if (Enemy && Enemy->bCountsForLevel && !bCastle)
	{
		Waves.OnKilled();
	}
	if (Enemy && (Enemy->WasKilledByPlayer() || Enemy->WasHurtByPlayer()))
	{
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayKillConfirm(!Enemy->WasKilledByPlayer());
		}
	}
	if (bCastle && Enemy && Enemy == CastleBossBrute.Get())
	{
		// Castle Day 9 Boss killed: all other enemies flee/fly away, Victory sound & banner!
		CastleSpawnQueue.Reset();
		CastleGiantsToCome = 0;
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const FVector AwayFrom = Player ? Player->GetActorLocation() : Enemy->GetActorLocation();
		for (AEnemyBase* Other : Enemies)
		{
			if (IsValid(Other) && Other != Enemy && !Other->IsDead())
			{
				Other->StartFleeing(AwayFrom);
			}
		}
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayVictory();
		}
		ALakeGameState::Share(GetWorld(), ENetEvent::Victory, Enemy->GetActorLocation());
		bBossVictoryBanner = true;
		AllKilledTime = 0.f;
	}
	else if (IsLakeCampaign() && Enemy && Enemy == LakeBossBrute.Get())
	{
		// Lake Day 14: the brute with the axe is dead: the hut stops, the others flee or hide; the crocodile is next.
		Finale.OnBruteDead();
		SpawnQueue.Reset();
		SendLakeEnemiesAway();
	}
	else if (IsLakeCampaign() && Enemy && Enemy == LakeCrocodile.Get())
	{
		// ...and with the crocodile the last day is won.
		Finale.bWon = true;
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayVictory();
		}
		bBossVictoryBanner = true;
		AllKilledTime = 0.f;
	}
	const bool bNoMoney = bLabyrinth || IsMultiCastle(); // (only "HEADSHOT!" then)
	if (Enemy && Pay > 0 && (!bNoMoney || Enemy->bKilledByHeadshot))
	{
		Rewards::FKillPopup Popup;
		Popup.Euros = bNoMoney ? 0 : Pay;
		Popup.bHeadshot = Enemy->bKilledByHeadshot;
		const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
		Popup.Where = Enemy->GetActorLocation() + FVector(0, 0, Capsule ? Capsule->GetScaledCapsuleHalfHeight() + 40.f : 120.f);
		KillPopups.Add(Popup);
	}
}

void ALakeGameMode::OnPlayerDied()
{
	if (MatchState != ELakeMatchState::Playing)
	{
		return;
	}
	if (bMulti)
	{
		// One down: they come back at the next level while the other one fights on. Both down: game over.
		int32 Alive = 0;
		const TArray<AFPSCharacter*> Players = GetPlayerCharacters();
		for (const AFPSCharacter* P : Players)
		{
			Alive += P->IsDead() ? 0 : 1;
		}
		UE_LOG(LogLakeGame, Log, TEXT("Multiplayer: a player died, %d of %d alive (host %s)"), Alive, Players.Num(),
			Players.Num() > 0 && GetWorld()->GetFirstPlayerController() && Cast<AFPSCharacter>(GetWorld()->GetFirstPlayerController()->GetPawn())
				&& Cast<AFPSCharacter>(GetWorld()->GetFirstPlayerController()->GetPawn())->IsDead() ? TEXT("down") : TEXT("up"));
		if (!MultiRules::IsGameOver(Alive, Players.Num()))
		{
			return;
		}
		OfferMultiBest();
		MatchState = ELakeMatchState::Dead;
		DeathTime = GetWorld()->GetTimeSeconds();
		if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->SetMenuMode(true);
		}
		UpdateGameState();
		return;
	}
	if (bSurvival)
	{
		OfferSurvivalBest();
	}
	if (bSurvival2)
	{
		OfferSurvival2Best();
	}
	if (bCastle)
	{
		OfferCastleRecords();
	}
	if (bBigCastle)
	{
		OfferBigCastleRecord();
	}
	if (bGrandCastle)
	{
		OfferGrandRecord();
	}
	RecordScore();
	MatchState = ELakeMatchState::Dead;
	DeathTime = GetWorld()->GetTimeSeconds();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(It->Get()))
		{
			PC->SetMenuMode(true);
		}
	}
}

// ------------------------------------------------------------------ survival

void ALakeGameMode::TickSurvival(float DeltaSeconds)
{
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Lake && PC->PlayerCameraManager)
	{
		Lake->UpdateArenaFog(PC->PlayerCameraManager->GetCameraLocation());
	}
	if (GetAliveEnemies() > 0)
	{
		AllKilledTime = -1.f;
		return;
	}
	// The whole group is dead: after a moment the next level's group comes, or the shop after every 6th level.
	AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
	if (AllKilledTime < SurvivalRules::NextWaveDelay)
	{
		return;
	}
	if (AFPSCharacter* Player = bNothingness ? Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)) : nullptr)
	{
		Player->Heal(Player->GetMaxHealth() * SurvivalRules::HealAfterWave); // no shop: as for two, a little health and everything full
		Player->NewLevelRefill();
	}
	if (!bNothingness && SurvivalRules::ShopAfter(DayClock.Day))
	{
		EndDay(); // NEXT WAVE / SHOP / SAVE / LOAD / CODES / EXIT, with the shop open on top
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
			{
				HUD->ShopTab = EShopTab::Buy;
				HUD->SetScreen(EMenuScreen::Shop);
			}
		}
		return;
	}
	DayClock.StartDay(DayClock.Day + 1);
	AllKilledTime = -1.f;
	SpawnSurvivalGroup(DayClock.Day);
	UE_LOG(LogLakeGame, Log, TEXT("Survival level %d: %d enemies"), DayClock.Day, GetAliveEnemies());
}

void ALakeGameMode::SpawnSurvivalGroup(int32 Level)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Lake || !Player)
	{
		return;
	}
	// Multiplayer: round the middle of the living players.
	FVector Centre = Player->GetActorLocation();
	if (bMulti)
	{
		FVector Sum = FVector::ZeroVector;
		int32 N = 0;
		for (const AFPSCharacter* P : GetPlayerCharacters())
		{
			if (!P->IsDead())
			{
				Sum += P->GetActorLocation();
				++N;
			}
		}
		Centre = N > 0 ? Sum / N : Centre;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector2D Forward(Player->GetControlRotation().Vector());
	const int32 Count = FGameSettings::ScaledCount(SurvivalRules::GroupSize, FGameSettings::Get().EnemyCountScale());
	TArray<FVector2D> Spots;
	TArray<FVector> SpotsOnFloor; // (GRAND CASTLE: on the storeys where the players are)
	if (bMulti)
	{
		// Never right next to a player, wherever the two are.
		TArray<FVector2D> PlayersXY;
		TArray<FVector> PlayersFeet;
		for (const AFPSCharacter* P : GetPlayerCharacters())
		{
			if (!P->IsDead())
			{
				PlayersXY.Add(FVector2D(P->GetActorLocation() - Origin) / 100.f);
				PlayersFeet.Add(Lake->ToMetres(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight())));
			}
		}
		switch (Lake->GetMultiMap())
		{
		case MultiRules::EMap::Ruins:
			Spots = Survival2Rules::WaveSpawns(PlayersXY, MultiRules::MinEnemySpawnMetres, Rng, Count);
			break;
		case MultiRules::EMap::GrandCastle:
			SpotsOnFloor = Lake->GetGrandCastleNav().SpawnPoints(PlayersFeet, Count, Rng, MultiRules::MinEnemySpawnMetres); // in the halls around
			for (const FVector& P : SpotsOnFloor)
			{
				Spots.Add(FVector2D(P));
			}
			break;
		case MultiRules::EMap::BigCastle:
		{
			SpotsOnFloor = Lake->GetBigCastleNav().SpawnPoints(PlayersFeet, Count, Rng, MultiRules::MinEnemySpawnMetres, 24.f, 45.f, [](const FVector&) { return true; }); // in the halls around
			for (const FVector& P : SpotsOnFloor)
			{
				Spots.Add(FVector2D(P));
			}
			break;
		}
		default:
			Spots = SurvivalRules::GroupSpawn(FVector2D(Centre - Origin) / 100.f, Forward, Rng, Count); // round the middle of the two
			MultiRules::KeepAwayFromPlayers(Spots, PlayersXY, MultiRules::WalkHalfMetres - 2.f);
			break;
		}
	}
	else
	{
		Spots = SurvivalRules::GroupSpawn(FVector2D(Centre - Origin) / 100.f, Forward, Rng, Count);
	}
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const FVector2D XY = Spots[i];
		FVector Location(Origin.X + XY.X * 100.f, Origin.Y + XY.Y * 100.f,
			SpotsOnFloor.IsValidIndex(i) ? Origin.Z + SpotsOnFloor[i].Z * 100.f : Lake->GetGroundZ(FVector2D(Origin) + XY * 100.f));
		const FRotator Facing = (Centre - Location).GetSafeNormal2D().Rotation();
		AEnemyCreature* Creature = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Creature)
		{
			continue;
		}
		Creature->SetKind(EEnemyKind::Spear);
		Creature->MakeSurvivor(Level);
		Location.Z += Creature->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f;
		Creature->FinishSpawning(FTransform(Facing, Location));
		Enemies.Add(Creature);
	}
}

void ALakeGameMode::OfferSurvivalBest()
{
	int32& Best = bNothingness ? NothingnessBest : SurvivalBest;
	if (Kills <= Best)
	{
		return;
	}
	Best = Kills;
	bNewHighscore = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		(bNothingness ? Saves->BestNothingnessKills : Saves->BestSurvivalKills) = Best;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("New survival highscore: %d kills"), Best);
}

// ------------------------------------------------------------------ survival multiplayer

void ALakeGameMode::TickMulti(float DeltaSeconds)
{
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
		{
			Lake->UpdateArenaFog(PC->PlayerCameraManager->GetCameraLocation()); // FOG: the host's own view (AFPSPlayerController::TickNetClient: the other phone's)
		}
	}
	if (bMultiWaiting)
	{
		// The first group comes a moment after player 2 is in.
		MultiWaitTime = MultiRules::CanStart(GetNumPlayers()) ? MultiWaitTime + DeltaSeconds : 0.f;
		if (MultiWaitTime < MultiRules::FirstWaveDelay)
		{
			return;
		}
		bMultiWaiting = false;
		SpawnSurvivalGroup(DayClock.Day);
		UE_LOG(LogLakeGame, Log, TEXT("Multiplayer wave %d: %d enemies, %d players"), DayClock.Day, GetAliveEnemies(), GetNumPlayers());
		return;
	}
	if (GetAliveEnemies() > 0)
	{
		AllKilledTime = -1.f;
		return;
	}
	AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
	if (AllKilledTime >= SurvivalRules::NextWaveDelay)
	{
		MultiNextLevel();
	}
}

void ALakeGameMode::MultiNextLevel()
{
	DayClock.StartDay(DayClock.Day + 1);
	AllKilledTime = -1.f;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AFPSCharacter* C = It->Get() ? Cast<AFPSCharacter>(It->Get()->GetPawn()) : nullptr;
		if (!C)
		{
			continue;
		}
		if (C->IsDead() && Lake)
		{
			// Back in the game, at their start spot.
			FTransform Spawn = Lake->GetPlayerSpawnTransform();
			const FVector2D XY = MultiRules::SpawnXY(It->Get()->IsLocalController() ? 0 : 1) * 100.f;
			Spawn.AddToTranslation(FVector(XY.X, XY.Y, 0.f));
			C->Revive(Spawn);
			UE_LOG(LogLakeGame, Log, TEXT("Multiplayer: %s is back (%s)"), *GetNameSafe(It->Get()), It->Get()->IsLocalController() ? TEXT("host") : TEXT("player 2"));
		}
		else
		{
			C->Heal(C->GetMaxHealth() * SurvivalRules::HealAfterWave); // like single-player survival after a wave
		}
		C->NewLevelRefill();
	}
	SpawnSurvivalGroup(DayClock.Day);
	UE_LOG(LogLakeGame, Log, TEXT("Multiplayer wave %d: %d enemies, %d kills so far"), DayClock.Day, GetAliveEnemies(), Kills);
}

void ALakeGameMode::OfferMultiBest()
{
	if (bCastle)
	{
		OfferMultiCastleBest();
	}
	if (!bSurvival)
	{
		return; // (the record of kills is that of the survival waves)
	}
	const MultiRules::EMap Map = ALakeWorld::MultiMapOf(*GetWorld());
	if (Kills <= GetMultiBestOn(Map))
	{
		return;
	}
	MultiBest = FMath::Max(MultiBest, Kills);
	MultiMapKills.Add(MultiRules::Get(Map).Option, Kills);
	bNewHighscore = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->OfferMultiKills(Map, Kills);
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("New multiplayer highscore on %s: %d kills"), MultiRules::Get(Map).Name, Kills);
}

void ALakeGameMode::UpdateGameState()
{
	ALakeGameState* GS = GetGameState<ALakeGameState>();
	if (!GS)
	{
		return;
	}
	GS->bMulti = true;
	// What other phones see of this game in their list of games.
	FOpenGame Open;
	Open.Map = ALakeWorld::MultiMapOf(*GetWorld());
	Open.Wave = bMultiWaiting ? 0 : bCastle ? CastleDay : bLabyrinth ? LabyrinthLevel : DayClock.Day;
	Open.Version = FOpenGame::OwnVersion();
	const bool bFree = GetNumPlayers() < MultiRules::MaxPlayers && MatchState != ELakeMatchState::Dead;
	UNetDriver* Driver = GetWorld()->GetNetDriver();
	const TSharedPtr<const FInternetAddr> Addr = Driver ? Driver->GetLocalAddr() : nullptr;
	const int32 GamePort = Addr ? Addr->GetPort() : 0;
	if (!bInternet)
	{
		FWifiPlay::Get().SetGame(Open, bFree, GamePort);
	}
	else if (Driver)
	{
		FInternetPlay& Internet = FInternetPlay::Get();
		Internet.SetGame(Open, bFree);
		if (GamePort > 0)
		{
			Internet.SetGamePort(GamePort);
		}
		// A friend whose line went dead is gone at once, not only after Unreal's own minute of waiting.
		for (UNetConnection* Connection : TArray<UNetConnection*>(Driver->ClientConnections))
		{
			if (Connection && Connection->GetConnectionState() != USOCK_Closed && Connection->GetRemoteAddr() && Internet.IsClosedPort(Connection->GetRemoteAddr()->GetPort()))
			{
				Connection->Close();
			}
		}
	}
	GS->bWaiting = bMultiWaiting;
	GS->bGameOver = MatchState == ELakeMatchState::Dead;
	GS->bWaveCleared = IsWaveCleared();
	GS->Level = DayClock.Day;
	GS->Kills = Kills;
	GS->BestKills = GetMultiBestOn(Open.Map);
	GS->Players = GetNumPlayers();
	if (!bSurvival)
	{
		FillMultiBoard(*GS);
	}
}

// ------------------------------------------------------------------ survival 2 (ruined arena)

void ALakeGameMode::TickSurvival2(float DeltaSeconds)
{
	if (GetAliveEnemies() > 0)
	{
		AllKilledTime = -1.f;
		return;
	}
	// All 6 spear enemies of this wave are dead: after a brief beat, open the shop!
	AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
	if (AllKilledTime >= Survival2Rules::WaveClearDelay)
	{
		EndDay();
	}
}

void ALakeGameMode::SpawnSurvival2Wave(int32 Wave)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Lake || !Player)
	{
		return;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector2D PlayerXY = FVector2D(Player->GetActorLocation() - Origin) / 100.f;
	for (const FVector2D& XY : Survival2Rules::WaveSpawns(PlayerXY, Rng, FGameSettings::ScaledCount(Survival2Rules::GroupSize, FGameSettings::Get().EnemyCountScale())))
	{
		FVector Location(Origin.X + XY.X * 100.f, Origin.Y + XY.Y * 100.f, Lake->GetGroundZ(FVector2D(Origin) + XY * 100.f));
		const FRotator Facing = (Player->GetActorLocation() - Location).GetSafeNormal2D().Rotation();
		AEnemyCreature* Creature = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Creature)
		{
			continue;
		}
		Creature->SetKind(EEnemyKind::Spear);
		Creature->MakeSurvival2(Wave);
		Creature->bCountsForLevel = true;
		Location.Z += Creature->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f;
		Creature->FinishSpawning(FTransform(Facing, Location));
		Enemies.Add(Creature);
	}
}

void ALakeGameMode::OfferSurvival2Best()
{
	if (Kills <= Survival2Best)
	{
		return;
	}
	Survival2Best = Kills;
	bNewHighscore = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestSurvival2Kills = Survival2Best;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("New Survival 2 highscore: %d kills"), Survival2Best);
}

// ------------------------------------------------------------------ test mode

AEnemyBase* ALakeGameMode::SpawnTestEnemy(const TestRules::FTestSpawn& Spawn)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Lake || !Player)
	{
		return nullptr;
	}
	const FVector Origin = Lake->GetActorLocation();
	FVector Location(Origin.X + Spawn.XY.X * 100.f, Origin.Y + Spawn.XY.Y * 100.f, Lake->GetGroundZ(FVector2D(Origin) + Spawn.XY * 100.f));
	const FRotator Facing = (Player->GetActorLocation() - Location).GetSafeNormal2D().Rotation();
	const ESpawnActorCollisionHandlingMethod Handling = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AEnemyBase* Enemy = nullptr;
	if (Spawn.Kind == EEnemyKind::Snake)
	{
		ASnakeEnemy* Snake = GetWorld()->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, Handling);
		if (Snake)
		{
			Snake->SetLength(SpawnRules::RandomSnakeLength(Rng));
		}
		Enemy = Snake;
	}
	else if (Spawn.Kind >= EEnemyKind::Slime)
	{
		Enemy = LakeGameModeLocal::SpawnMeshyKind(GetWorld(), Spawn.Kind, FTransform(Facing, Location), Handling, Rng);
	}
	else if (Spawn.Kind == EEnemyKind::Tree)
	{
		Enemy = GetWorld()->SpawnActorDeferred<ATreeEnemy>(ATreeEnemy::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, Handling);
	}
	else
	{
		AEnemyCreature* Creature = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, Handling);
		if (Creature)
		{
			Creature->SetKind(Spawn.Kind, SpawnRules::RandomGiantHeight(Rng));
			Creature->SetVariant(Spawn.Variant);
			if (Spawn.Kind == EEnemyKind::Flyer)
			{
				Creature->SetFlyerStyle(Spawn.FlyHeightMetres > 0.f ? Spawn.FlyHeightMetres : SpawnRules::RandomFlyHeight(Rng), Spawn.bFlyerClimbsBack);
			}
		}
		Enemy = Creature;
	}
	if (!Enemy)
	{
		return nullptr;
	}
	Enemy->bCountsForLevel = true;
	Location.Z += Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f
		+ (Spawn.Kind == EEnemyKind::Flyer ? Cast<AEnemyCreature>(Enemy)->GetFlyerBrain().FlyHeightCm : LakeGameModeLocal::SpawnLift(Enemy));
	Enemy->FinishSpawning(FTransform(Facing, Location));
	Enemies.Add(Enemy);
	return Enemy;
}

void ALakeGameMode::TickTest(float DeltaSeconds)
{
	if (TestSpawnQueue.Num() > 0)
	{
		TestSpawnDelay -= DeltaSeconds;
		if (TestSpawnDelay <= 0.f)
		{
			const int32 Batch = FMath::Min(4, TestSpawnQueue.Num());
			for (int32 i = 0; i < Batch; ++i)
			{
				SpawnTestEnemy(TestSpawnQueue[0]);
				TestSpawnQueue.RemoveAt(0);
			}
			TestSpawnDelay = 0.05f;
		}
	}
	if (TestConfig.Total() == 0)
	{
		// Empty sandbox: never auto-ends.
		return;
	}
	if (TestSpawnQueue.Num() == 0 && GetAliveEnemies() == 0)
	{
		AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
		if (AllKilledTime > 2.5f)
		{
			EndDay();
		}
	}
	else
	{
		AllKilledTime = -1.f;
	}
}

// ------------------------------------------------------------------ castle defence

void ALakeGameMode::SpawnCastlePickups()
{
	LayCastlePickups(GetWorld());
}

void ALakeGameMode::LayCastlePickups(UWorld* World)
{
	const ALakeWorld* Lake = World ? ALakeWorld::Find(World) : nullptr;
	if (!Lake)
	{
		return;
	}
	// Collect which weapons are already lying on the floor so replenishing between waves never stacks duplicates.
	TSet<EWeapon> Existing;
	for (TActorIterator<AWeaponPickup> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			Existing.Add(It->GetWeapon());
		}
	}
	const FVector Origin = Lake->GetActorLocation();
	const FRotator Facing(0.f, 0.f, 0.f);
	for (const CastleSurvivalRules::FWeaponPedestal& Ped : CastleSurvivalRules::WeaponPedestals())
	{
		if (Existing.Contains(Ped.Weapon))
		{
			continue;
		}
		FVector P = Origin + FVector(Ped.XYMetres.X, Ped.XYMetres.Y, CastleLayout::GroundZ) * 100.f;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CastlePickupGround), false);
		if (World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 400.f), P - FVector(0, 0, 800.f), ECC_WorldStatic, Params))
		{
			P = Hit.ImpactPoint;
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWeaponPickup* Pickup = World->SpawnActor<AWeaponPickup>(AWeaponPickup::StaticClass(), P, Facing, SP))
		{
			Pickup->SetWeapon(Ped.Weapon);
		}
	}
}

void ALakeGameMode::SpawnCastleAllies()
{
	if (IsValid(Fighter))
	{
		Fighter->Destroy();
	}
	Fighter = nullptr;
	if (IsValid(Gunner))
	{
		Gunner->Destroy();
	}
	Gunner = nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FRotator FaceNorth(0.f, 0.f, 0.f);
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	// Permanent Shotgun Fighter ally (stays for as long as he survives; same health as player).
	{
		const FVector2D XY = CastleSurvivalRules::FighterSpawnXY();
		const FVector Loc = Origin + FVector(XY.X * 100.f, XY.Y * 100.f, CastleLayout::GroundZ * 100.f + FighterRules::HeightCm * 0.5f + 20.f);
		Fighter = GetWorld()->SpawnActor<AAllyFighter>(AAllyFighter::StaticClass(), Loc, FaceNorth, SP);
		if (Fighter)
		{
			Fighter->SetCastleAlly(true, CastleSurvivalRules::AllyHealth);
		}
	}
	// Permanent Machine Gunner ally (stays for as long as he survives; same health as player).
	{
		const FVector2D XY = CastleSurvivalRules::GunnerSpawnXY();
		const FVector Loc = Origin + FVector(XY.X * 100.f, XY.Y * 100.f, CastleLayout::GroundZ * 100.f + GunnerRules::HeightCm * 0.5f + 20.f);
		Gunner = GetWorld()->SpawnActor<AAllyGunner>(AAllyGunner::StaticClass(), Loc, FaceNorth, SP);
		if (Gunner)
		{
			Gunner->SetCastleAlly(true, CastleSurvivalRules::AllyHealth);
		}
	}
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence allies spawned: Fighter=%s, Gunner=%s"), *GetNameSafe(Fighter), *GetNameSafe(Gunner));
}

AEnemyCreature* ALakeGameMode::SpawnCastleFlyer(const CastleSurvivalRules::FCastleFlyerSpawn& Spec, int32 Wave)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return nullptr;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector Location = Origin + Spec.PositionM * 100.f;
	const FVector CastleCenter = Origin + FVector(CastleLayout::FountainCenter().X, CastleLayout::FountainCenter().Y, CastleLayout::TerraceZ) * 100.f;
	const FRotator Facing = (CastleCenter - Location).GetSafeNormal2D().Rotation();

	AEnemyCreature* Flyer = GetWorld()->SpawnActorDeferred<AEnemyCreature>(
		AEnemyCreature::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Flyer)
	{
		return nullptr;
	}
	Flyer->SetKind(EEnemyKind::Flyer);
	Flyer->MakeCastleFlyer(Spec, Wave);
	Flyer->bCountsForLevel = true;
	Flyer->FinishSpawning(FTransform(Facing, Location));
	Enemies.Add(Flyer);
	return Flyer;
}

void ALakeGameMode::SpawnFireFlyers(int32 Count)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector PlayerM = Player ? Lake->ToMetres(Player->GetActorLocation()) : FVector::ZeroVector;
	const TArray<FVector> Points = CastleSurvivalRules::FireFlyer::TakeOffPoints(PlayerM);
	for (int32 i = 0; i < FMath::Min(Count, Points.Num()); ++i)
	{
		const FTransform At(FRotator::ZeroRotator, Lake->GetActorLocation() + Points[i] * 100.f);
		AEnemyCreature* Flyer = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Flyer)
		{
			continue;
		}
		Flyer->SetKind(EEnemyKind::Flyer);
		Flyer->MakeFireFlyer(CastleWave);
		Flyer->bCountsForLevel = true;
		Flyer->FinishSpawning(At);
		Enemies.Add(Flyer);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()); Audio && Points.Num() > 0)
	{
		Audio->PlayGateRoar(Lake->GetActorLocation() + Points[0] * 100.f, 1.6f); // heard from inside the castle, behind the player
	}
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence: %d fire breather(s) fly out of the castle's yard"), Count);
}

void ALakeGameMode::StartCastleDay(int32 Day)
{
	CastleDay = FMath::Clamp(Day, 1, CastleSurvivalRules::Days);
	DayClock.StartDay(CastleDay);
	AllKilledTime = -1.f;
	CastleWave = CastleSurvivalRules::FirstWaveOfDay(CastleDay) - 1;
	bCastlePrep = true;
	CastlePrepElapsed = 0.f;
	CastleWaveElapsed = 0.f;
	CastleSpawnQueue.Reset();
	CastleGiantsToCome = 0;
	CastleSpawnDelay = 0.f;
	bFireFlyersCame = false;
	bCastleBossCame = false;
	CastleSwiftWaveInDay = CastleSurvivalRules::RollSwiftWaveInDay(Rng.FRand());
	UpdateSun();
	SpawnCastlePickups();
	// The gate the day-4 giant broke stays broken (also in a loaded save or after skipDay); whole again only for a new game.
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		Lake->SetCastleGateBroken(CastleSurvivalRules::GateBrokenAtDayStart(CastleDay));
		Lake->RestoreTrees();
		ALakeGameState::Share(GetWorld(), ENetEvent::RestoreTrees, Lake->GetActorLocation());
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PrepareGateSounds(); // made now, not in the middle of the fight
	}
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence day %d: %.0f s calm, then waves %d-%d (swift: wave %d of the day)"), CastleDay,
		CastleSurvivalRules::DayPrepSeconds, CastleWave + 1, CastleWave + CastleSurvivalRules::WavesPerDay, CastleSwiftWaveInDay);
	if (bMulti)
	{
		MultiHealAndRevive(MultiRules::DayHealShare);
		return; // (the world never stops for two: no briefing)
	}
	// Before every day (day 1 too): the BRIEFING lists its enemies and their health; CONTINUE starts the calm.
	if (!ALakeShotDirector::IsRequested())
	{
		BeginBriefing();
	}
}

void ALakeGameMode::EndCastleDay()
{
	if (bMulti)
	{
		AllKilledTime = -1.f;
		if (!CastleSurvivalRules::IsLastDay(CastleDay))
		{
			StartCastleDay(CastleDay + 1); // no menu, no shop: on it goes
			return;
		}
		if (!bBossVictoryBanner)
		{
			if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
			{
				Audio->PlayVictory();
			}
			ALakeGameState::Share(GetWorld(), ENetEvent::Victory, FVector::ZeroVector);
		}
		bBossVictoryBanner = false;
		bCastleVictory = true;
		OfferMultiCastleBest();
		MatchState = ELakeMatchState::DayEnd;
		SetMenuModeAll(true);
		UpdateGameState();
		UE_LOG(LogLakeGame, Log, TEXT("Castle Defence by two: VICTORY (%d kills)"), Kills);
		return;
	}
	OfferCastleRecords();
	OfferCastleDayBeaten(CastleDay);
	bShopHealUsed = false;
	AllKilledTime = -1.f;
	if (CastleSurvivalRules::IsLastDay(CastleDay))
	{
		// Day 9 cleared: the castle is saved.
		if (!bBossVictoryBanner)
		{
			if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
			{
				Audio->PlayVictory();
			}
		}
		bBossVictoryBanner = false;
		bCastleVictory = true;
		MatchState = ELakeMatchState::DayEnd;
		UGameplayStatics::SetGamePaused(this, true);
		SetMenuModeAll(true);
		UE_LOG(LogLakeGame, Log, TEXT("Castle Defence: VICTORY after day %d (%d kills)"), CastleDay, Kills);
		AskForRating(CastleDay);
		return;
	}
	// Every day ends on the DAY N SURVIVED menu (NEXT DAY / SAVE / LOAD ...); after days 3 and 5 the shop opens on top.
	MatchState = ELakeMatchState::DayEnd;
	UGameplayStatics::SetGamePaused(this, true);
	SetMenuModeAll(true);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSHUD* HUD = It->Get()->GetHUD<AFPSHUD>())
		{
			if (CastleSurvivalRules::ShopAfterDay(CastleDay))
			{
				HUD->ShopTab = EShopTab::Buy;
				HUD->SetScreen(EMenuScreen::Shop);
			}
			else
			{
				HUD->SetScreen(EMenuScreen::None);
			}
		}
	}
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence: day %d survived%s"), CastleDay, CastleSurvivalRules::ShopAfterDay(CastleDay) ? TEXT(", the shop opens") : TEXT(""));
	AskForRating(CastleDay);
}

FVector ALakeGameMode::CastleGiantStart(const ALakeWorld& Castle, const FVector2D& OutsideXY, float HalfHeightCm) const
{
	FVector Floor(OutsideXY, CastleLayout::GroundZ);
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Player && CastleNav::IsRoof(CastleNav::ZoneAt(Castle.ToMetres(Player->GetActorLocation() - FVector(0, 0, Player->GetSimpleCollisionHalfHeight())))))
	{
		// The player is out there on the roof terrace: he doesn't appear before their eyes, he comes up from the cellar.
		Floor = FVector(CastleSurvivalRules::GiantCellarSpotXY(), CastleLayout::LowZ);
	}
	return Castle.GetActorLocation() + Floor * 100.f + FVector(0.f, 0.f, HalfHeightCm + 15.f);
}

void ALakeGameMode::SpawnCastleGiant()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	const bool bGateBroken = Lake->IsCastleGateBroken();
	const float Scale = CastleSurvivalRules::GiantHeightMetres * 100.f / AEnemyCreature::HeightCm;
	const FVector Gate = Lake->GetActorLocation() + FVector(CastleSurvivalRules::GiantGateSpotXY(), CastleLayout::GroundZ) * 100.f + FVector(0.f, 0.f, 90.f * Scale + 15.f);
	const FVector At = CastleGiantStart(*Lake, bGateBroken ? CastleSurvivalRules::GiantBrokenGateSpotXY() : CastleSurvivalRules::GiantGateSpotXY(), 90.f * Scale);
	const FRotator Facing(0.f, 0.f, 0.f); // +X: at the gate
	AEnemyCreature* Giant = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, At), nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Giant)
	{
		return;
	}
	Giant->MakeCastleGiant();
	Giant->bCountsForLevel = true;
	Giant->FinishSpawning(FTransform(Facing, At));
	if (bGateBroken)
	{
		Giant->RoarAtGate(true); // nothing to stop him: he comes straight in
	}
	else
	{
		Giant->HoldAtGate(FVector::ForwardVector, Gate);
	}
	Enemies.Add(Giant);
	CastleGiant = Giant;
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence: a giant %s (%.0f health)"), bGateBroken ? TEXT("comes in through the broken gate") : TEXT("beats on the gate"),
		Giant->GetMaxHealth());
}

void ALakeGameMode::SpawnCastleBossBrute()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || CastleBossBrute.IsValid())
	{
		return;
	}
	// He comes in like the giants of the later days: from outside, through the Great Hall's broken gate.
	const FVector At = CastleGiantStart(*Lake, CastleSurvivalRules::GiantBrokenGateSpotXY(), 90.f * CastleSurvivalRules::BossBrute::Scale);
	const FRotator Facing(0.f, 0.f, 0.f); // +X: at the gate
	AEnemyCreature* Boss = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, At), nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Boss)
	{
		return;
	}
	Boss->MakeCastleBossBrute();
	Boss->bCountsForLevel = true;
	Boss->FinishSpawning(FTransform(Facing, At));
	Enemies.Add(Boss);
	CastleBossBrute = Boss;
	Boss->RoarAtGate(true);
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence Day 9: the Boss Brute comes in through the broken gate (%.0f health)"), Boss->GetMaxHealth());
}

const AEnemyCreature* ALakeGameMode::GetLakeBowGiant() const
{
	return LakeBowGiant.IsValid() && !LakeBowGiant->IsDead() ? LakeBowGiant.Get() : nullptr;
}

const AEnemyCreature* ALakeGameMode::GetLakeBossBrute() const
{
	return LakeBossBrute.IsValid() && !LakeBossBrute->IsDead() ? LakeBossBrute.Get() : nullptr;
}

TArray<const AEnemyBase*> ALakeGameMode::GetLakeFireFlyers() const
{
	TArray<const AEnemyBase*> Out;
	for (const TWeakObjectPtr<AEnemyCreature>& F : LakeFireFlyers)
	{
		if (F.IsValid() && !F->IsDead())
		{
			Out.Add(F.Get());
		}
	}
	return Out;
}

void ALakeGameMode::SetBowGiantForShots(AEnemyCreature* Giant)
{
	LakeBowGiant = Giant;
}

AEnemyCreature* ALakeGameMode::SpawnBossAcross(bool bBrute)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Lake || !Player)
	{
		return nullptr;
	}
	const FVector Origin = Lake->GetActorLocation();
	SpawnRules::FWoodsEntry E;
	if (!SpawnRules::ChooseAcrossEntry(Lake->GetTerrain(), Rng, E))
	{
		return nullptr;
	}
	const FVector2D From = FVector2D(Origin) + E.From * 100.f, Entry = FVector2D(Origin) + E.Entry * 100.f;
	const float Scale = bBrute ? CastleSurvivalRules::BossBrute::Scale : BowGiantRules::HeightMetres * 100.f / AEnemyCreature::HeightCm;
	const FVector At(From, Lake->GetGroundZ(From) + 90.f * Scale + 25.f);
	const FRotator Facing = FVector(Entry - From, 0.f).GetSafeNormal().Rotation();
	AEnemyCreature* Boss = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, At), nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Boss)
	{
		return nullptr;
	}
	if (bBrute)
	{
		Boss->MakeCastleBossBrute();
	}
	else
	{
		Boss->MakeBowGiant();
	}
	Boss->bCountsForLevel = false; // the day's waves go on around them
	Boss->FinishSpawning(FTransform(Facing, At));
	Boss->EnterFromWoods(Entry);
	Boss->RoarOnArrival(); // (user's wish: nobody roars while still in the fog)
	Enemies.Add(Boss);
	return Boss;
}

void ALakeGameMode::SpawnLakeBowGiant()
{
	LakeBowGiant = SpawnBossAcross(false);
	UE_LOG(LogLakeGame, Log, TEXT("Lake Day 14: the giant with the bow comes out of the woods (%s)"),
		LakeBowGiant.IsValid() ? *FString::Printf(TEXT("%.0f health"), LakeBowGiant->GetMaxHealth()) : TEXT("no spot found yet"));
}

AEnemyCreature* ALakeGameMode::SpawnBossForShots(bool bBrute)
{
	AEnemyCreature* Boss = SpawnBossAcross(bBrute);
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (Boss && Lake && Player)
	{
		// Beside the lake: the shore's way round, not straight at the water.
		const FVector Origin = Lake->GetActorLocation(), P = Player->GetActorLocation() - Origin;
		const float Height = Boss->GetActorLocation().Z - Lake->GetGroundZ(FVector2D(Boss->GetActorLocation()));
		const FVector2D Near = FVector2D(Origin) + FVector2D(P).GetRotated(FMath::RadiansToDegrees(3500.f / FMath::Max(1.f, float(P.Size2D()))));
		Boss->SetActorLocation(FVector(Near, Lake->GetGroundZ(Near) + Height), false, nullptr, ETeleportType::TeleportPhysics);
	}
	return Boss;
}

bool ALakeGameMode::SpawnLakeBossBrute()
{
	LakeBossBrute = SpawnBossAcross(true);
	UE_LOG(LogLakeGame, Log, TEXT("Lake Day 14: the brute with the axe comes out of the woods (%s)"), LakeBossBrute.IsValid() ? TEXT("here he is") : TEXT("no spot found yet"));
	return LakeBossBrute.IsValid();
}

bool ALakeGameMode::SpawnLakeFireFlyers()
{
	namespace F = CastleSurvivalRules::FireFlyer;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	SpawnRules::FWoodsEntry Where;
	if (!Lake || !SpawnRules::ChooseAcrossEntry(Lake->GetTerrain(), Rng, Where))
	{
		return false;
	}
	const FVector2D Origin(Lake->GetActorLocation()), In = (Where.Entry - Where.From).GetSafeNormal(), Along(-In.Y, In.X);
	for (int32 i = 0; i < F::LakeCount; ++i)
	{
		const FVector2D Aside = Along * (i % 2 ? -1.f : 1.f) * F::LakeBesideM;
		const FVector2D From = Origin + (Where.From + Aside) * 100.f;
		// Hidden low behind the solid fog like every flyer; from there it goes up and over the trees.
		const FTransform At(FVector(In, 0.f).Rotation(), FVector(From, Lake->GetGroundZ(From) + SpawnRules::FlyStartMaxHeight * 100.f));
		AEnemyCreature* Flyer = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Flyer)
		{
			continue;
		}
		Flyer->SetKind(EEnemyKind::Flyer);
		Flyer->MakeFireFlyer(F::LakeWave);
		Flyer->bCountsForLevel = false; // on top of the waves, like the bosses
		Flyer->FinishSpawning(At);
		Flyer->EnterOverTrees(Origin + (Where.Entry + Aside) * 100.f);
		Enemies.Add(Flyer);
		LakeFireFlyers.Add(Flyer);
	}
	UE_LOG(LogLakeGame, Log, TEXT("Lake Day 14: %d fire breathers come over the trees"), LakeFireFlyers.Num());
	return true;
}

void ALakeGameMode::TickLakeFinale(float DeltaSeconds)
{
	if (!Finale.bOn || Finale.bWon)
	{
		return;
	}
	if (!Finale.bBowGiantCame)
	{
		// (normally there from the day's first moment)
		if (!LakeBowGiant.IsValid())
		{
			SpawnLakeBowGiant();
		}
		Finale.bBowGiantCame = LakeBowGiant.IsValid();
		return;
	}
	if (Finale.bBruteDead)
	{
		RemoveFledEnemies();
		if (Finale.TickCrocodile(DeltaSeconds) || (Finale.bCrocodileCame && !LakeCrocodile.IsValid())) // (lost: another one)
		{
			Finale.bCrocodileCame = SpawnLakeCrocodile();
		}
		return;
	}
	if (Finale.TickFire(DeltaSeconds, GetLakeBowGiant() != nullptr))
	{
		if (SpawnLakeFireFlyers())
		{
			Finale.OnFireCame();
		}
	}
	else if (Finale.Tick(DeltaSeconds, GetLakeFireFlyers().Num() > 0))
	{
		Finale.bBruteCame = SpawnLakeBossBrute();
	}
	else if (Finale.bBruteCame && !LakeBossBrute.IsValid())
	{
		Finale.bBruteCame = false; // he got lost (fell out of the world): another one, or the day could never end
	}
}

void ALakeGameMode::SendLakeEnemiesAway()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	AChickenHut* Hut = Lake ? Lake->GetChickenHut() : nullptr;
	if (Hut)
	{
		Hut->StopWalkingForever();
	}
	for (AEnemyBase* Other : Enemies)
	{
		if (!IsValid(Other) || Other->IsDead())
		{
			continue;
		}
		if (Hut && Hut->IsInsideHut(Other->GetActorLocation()))
		{
			Other->StartHidingInHut(Hut->GetInteriorHideSpot());
		}
		else
		{
			// Away from the lake, whichever side they are on: straight into the woods and out of sight.
			Other->StartFleeing(Lake ? Lake->GetActorLocation() : FVector::ZeroVector);
			Other->IgnoreBoundary();
		}
	}
}

void ALakeGameMode::RemoveFledEnemies()
{
	constexpr float FledDepthMetres = 5.f; // (this far past the boundary the fog hides them)
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	for (AEnemyBase* E : Enemies)
	{
		if (IsValid(E) && !E->IsDead() && E->IsFleeing() && !E->IsHidingInHut())
		{
			const FVector2D P = FVector2D(E->GetActorLocation() - Lake->GetActorLocation()) / 100.f;
			if (Lake->GetTerrain().DistanceInsideBoundary(P.X, P.Y) < -FledDepthMetres)
			{
				E->Destroy();
			}
		}
	}
}

const AEnemyBase* ALakeGameMode::GetLakeCrocodile() const
{
	return LakeCrocodile.IsValid() && !LakeCrocodile->IsDead() ? LakeCrocodile.Get() : nullptr;
}

bool ALakeGameMode::SpawnLakeCrocodile()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Lake || !Player)
	{
		return false;
	}
	const FVector2D Origin(Lake->GetActorLocation());
	const FVector2D At = Origin + CrocodileRules::ChooseAmbush(Lake->GetTerrain(), (FVector2D(Player->GetActorLocation()) - Origin) / 100.f,
		FVector2D(FRotator(0.f, Player->GetControlRotation().Yaw, 0.f).Vector()), Rng) * 100.f;
	const FRotator Facing = FVector(FVector2D(Player->GetActorLocation()) - At, 0.f).GetSafeNormal().Rotation();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const float Half = GetDefault<ACrocodileEnemy>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	ACrocodileEnemy* Croc = GetWorld()->SpawnActor<ACrocodileEnemy>(ACrocodileEnemy::StaticClass(), FVector(At, Lake->GetGroundZ(At) + Half + 10.f), Facing, Params);
	if (!Croc)
	{
		return false;
	}
	Enemies.Add(Croc);
	LakeCrocodile = Croc;
	const FVector Surface(At, Lake->GetWaterZ());
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FImpactInfo Splash;
		Splash.Kind = EImpactKind::Water;
		Splash.Point = Surface;
		Splash.Color = FLinearColor(0.85f, 0.93f, 1.f);
		Splash.Scale = 3.5f;
		Fx->SpawnImpact(Splash);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Water, Surface);
	}
	UE_LOG(LogLakeGame, Log, TEXT("Lake Day 14: the crocodile comes out of the water, %.0f m from the player"), FVector::Dist2D(Surface, Player->GetActorLocation()) / 100.f);
	return true;
}

void ALakeGameMode::TickHutArchers(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	AChickenHut* Hut = Lake ? Lake->GetChickenHut() : nullptr;
	if (!Finale.bOn && Garrison.Left() <= 0)
	{
		return; // none on this day, or all dead
	}
	if (Finale.bBruteDead || !Hut || !Hut->HasModel())
	{
		if (!Finale.bOn)
		{
			Garrison.Start(0); // nowhere to live: the day must not wait for them
		}
		return;
	}
	for (int32 Slot = 0; Slot < HutArcherRules::Total; ++Slot)
	{
		const AEnemyCreature* A = HutArchers[Slot].Get();
		if (Garrison.bTaken[Slot] && (!A || A->IsDead() || !A->IsStationedInHut()))
		{
			Garrison.bTaken[Slot] = false; // killed, or swapped out of the hut
			HutArchers[Slot].Reset();
		}
	}
	int32 From = INDEX_NONE;
	for (int32 Post = Garrison.Relieve(From); Post != INDEX_NONE; Post = Garrison.Relieve(From))
	{
		HutArchers[Post] = HutArchers[From];
		HutArchers[From].Reset();
		HutArchers[Post]->SetHutSlot(Post);
	}
	const int32 Slot = Garrison.Tick(DeltaSeconds);
	if (Slot == INDEX_NONE)
	{
		return;
	}
	const FTransform At(Hut->GetActorRotation(), Hut->GetInteriorHideSpot());
	AEnemyCreature* Archer = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Archer)
	{
		return;
	}
	Archer->SetKind(EEnemyKind::Archer);
	Archer->bCountsForLevel = !Finale.bOn; // all to be killed (GetAliveCounted: the waves don't wait for them)
	Archer->FinishSpawning(At);
	Archer->StationInHut(Hut, Slot, HutArcherRules::NewOneAt());
	Enemies.Add(Archer);
	HutArchers[Slot] = Archer;
	++HutArchersCame;
	Garrison.Arrived(Slot, HutArchersCame < HutArcherRules::Total); // the first four one after another, at once
	UE_LOG(LogLakeGame, Log, TEXT("Hut archer %d comes, %d left"), HutArchersCame, Garrison.Left());
}

void ALakeGameMode::StartCastleWave(int32 Wave)
{
	CastleWave = FMath::Clamp(Wave, 1, CastleSurvivalRules::TotalWaves);
	CastleDay = CastleSurvivalRules::DayOfWave(CastleWave);
	bCastlePrep = false;
	CastleWaveElapsed = 0.f;
	CastleSpawnDelay = 0.f;
	const bool bSwift = CastleSurvivalRules::WaveInDay(CastleWave) == CastleSwiftWaveInDay;
	TArray<CastleSurvivalRules::FCastleFlyerSpawn> NewSpawns = CastleSurvivalRules::RollWave(CastleWave, Rng, bSwift, FGameSettings::Get().EnemyCountScale());
	CastleWaveSize = NewSpawns.Num();
	if (CastleSurvivalRules::GiantArrives(CastleWave) && !CastleGiant.IsValid())
	{
		SpawnCastleGiant();
		CastleGiantsToCome = CastleSurvivalRules::GiantCountOnDay(CastleDay) - 1; // the others follow him (TickCastle)
		CastleGiantDelay = CastleSurvivalRules::GiantGapSeconds;
	}
	int32 BigCount = 0;
	for (const auto& S : NewSpawns)
	{
		BigCount += S.bBigWings ? 1 : 0;
	}
	CastleSpawnQueue.Append(MoveTemp(NewSpawns));
	OfferCastleRecords();
	if (bMulti)
	{
		if (CastleSurvivalRules::WaveInDay(CastleWave) > 1) // (the first one: the day has just begun with more)
		{
			MultiHealAndRevive(SurvivalRules::HealAfterWave);
		}
		OfferMultiCastleBest();
	}
	SpawnCastlePickups(); // replenish any picked-up weapons on the courtyard floor
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence day %d wave %d/%d (wave %d) started: %d flyers (%d big-winged)%s"), CastleDay,
		CastleSurvivalRules::WaveInDay(CastleWave), CastleSurvivalRules::WavesPerDay, CastleWave, CastleWaveSize, BigCount, bSwift ? TEXT(" SWIFT") : TEXT(""));
}

void ALakeGameMode::ForceCastleWaveForShots(int32 Wave)
{
	if (!bCastle)
	{
		return;
	}
	CastlePrepElapsed = CastleSurvivalRules::FirstWaveDelay;
	CastleDay = CastleSurvivalRules::DayOfWave(Wave);
	DayClock.StartDay(CastleDay);
	StartCastleWave(Wave);
	while (CastleSpawnQueue.Num() > 0)
	{
		SpawnCastleFlyer(CastleSpawnQueue[0], CastleWave);
		CastleSpawnQueue.RemoveAt(0);
	}
}

void ALakeGameMode::TickCastle(float DeltaSeconds)
{
	if (AllKilledTime < 0.f)
	{
		RunStats.Tick(DeltaSeconds, CastleDay); // stops the moment the day is won
	}
	if (bBossVictoryBanner)
	{
		AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
		if (AllKilledTime > 3.5f)
		{
			EndCastleDay();
		}
		return;
	}
	if (bCastlePrep)
	{
		// The day's opening calm: no enemies yet.
		CastlePrepElapsed += DeltaSeconds;
		if (CastlePrepElapsed >= CastleSurvivalRules::DayPrepSeconds)
		{
			StartCastleWave(CastleWave + 1);
		}
		return;
	}

	// Stream queued flyers over the North mountains smoothly (spread across left/center/right peaks).
	if (CastleSpawnQueue.Num() > 0)
	{
		CastleSpawnDelay -= DeltaSeconds;
		if (CastleSpawnDelay <= 0.f)
		{
			SpawnCastleFlyer(CastleSpawnQueue[0], CastleWave);
			CastleSpawnQueue.RemoveAt(0);
			CastleSpawnDelay = 0.35f;
		}
	}

	// The day's other giants, one after the other, each once the one before has left the spot where they appear.
	if (CastleGiantsToCome > 0)
	{
		CastleGiantDelay -= DeltaSeconds;
		if (CastleGiantDelay <= 0.f)
		{
			const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
			const AEnemyCreature* Last = CastleGiant.Get();
			const float HalfHeight = Last ? Last->GetSimpleCollisionHalfHeight() : 0.f;
			if (!Lake || !Last || Last->IsDead()
				|| FVector::Dist(Last->GetActorLocation(), CastleGiantStart(*Lake, CastleSurvivalRules::GiantBrokenGateSpotXY(), HalfHeight)) > 250.f)
			{
				SpawnCastleGiant();
				--CastleGiantsToCome;
				CastleGiantDelay = CastleSurvivalRules::GiantGapSeconds;
			}
		}
	}

	CastleWaveElapsed += DeltaSeconds;
	const int32 FlyersLeft = GetAlive(EEnemyKind::Flyer) + CastleSpawnQueue.Num();
	// Day 4: the giant breaks the gate once the first flyer of its 6th wave is down.
	// (Killed out there before that, he crashes through it as he falls: it is broken from day 4 on either way.)
	if (AEnemyCreature* Giant = CastleGiant.Get(); Giant && Giant->IsHeldAtGate()
		&& (Giant->IsDead() || CastleSurvivalRules::GiantBreaksIn(CastleWave, FlyersLeft, CastleWaveSize)))
	{
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->BreakCastleGate();
			ALakeGameState::Share(GetWorld(), ENetEvent::GateBurst, Giant->GetActorLocation());
		}
		Giant->ReleaseFromGate();
		UE_LOG(LogLakeGame, Log, TEXT("Castle Defence: the giant breaks the gate and attacks"));
	}
	if (const int32 Fire = CastleSurvivalRules::FireFlyer::Coming(CastleWave, FlyersLeft, CastleWaveSize); Fire > 0 && !bFireFlyersCame)
	{
		bFireFlyersCame = true;
		SpawnFireFlyers(Fire);
	}
	if (!bCastleBossCame && CastleSurvivalRules::BossBruteComes(CastleWave, FlyersLeft, CastleWaveSize))
	{
		bCastleBossCame = true;
		SpawnCastleBossBrute();
	}
	if (CastleSurvivalRules::WaveInDay(CastleWave) == CastleSurvivalRules::WavesPerDay)
	{
		// The day's last wave: it ends once everything (the gate giant too) is dead, after a moment to read it.
		if (CastleSurvivalRules::DayCleared(CastleWave, GetAliveEnemies() + CastleSpawnQueue.Num() + CastleGiantsToCome))
		{
			AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
			if (AllKilledTime > 3.f)
			{
				EndCastleDay();
			}
		}
		return;
	}
	if (CastleSurvivalRules::ShouldStartNextWave(CastleWave, CastlePrepElapsed, CastleWaveElapsed, FlyersLeft))
	{
		StartCastleWave(CastleWave + 1);
	}
}

Shop::EResult ALakeGameMode::BuyCastleMap()
{
	if (!bCastle)
	{
		return Shop::EResult::NotAvailable;
	}
	if (bCastleMap)
	{
		return Shop::EResult::AlreadyOwned;
	}
	if (Euros < Shop::CastleMapPrice)
	{
		return Shop::EResult::NotEnoughMoney;
	}
	Euros -= Shop::CastleMapPrice;
	bCastleMap = true;
	return Shop::EResult::Ok;
}

Shop::EResult ALakeGameMode::BuyHeal()
{
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Player->IsDead())
	{
		return Shop::EResult::NotAvailable;
	}
	float Health = Player->GetHealth();
	const Shop::EResult R = Shop::BuyHeal(Health, Player->GetMaxHealth(), Euros, bShopHealUsed);
	if (R == Shop::EResult::Ok)
	{
		Player->Heal(Health - Player->GetHealth());
	}
	return R;
}

Shop::EResult ALakeGameMode::BuyMaxHealth()
{
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Player->IsDead())
	{
		return Shop::EResult::NotAvailable;
	}
	int32 Level = Player->GetMaxHealthLevel();
	const Shop::EResult R = Shop::BuyMaxHealth(Level, Euros);
	if (R == Shop::EResult::Ok)
	{
		Player->SetMaxHealthLevel(Level);
	}
	return R;
}

void ALakeGameMode::WinCastleForShots(float SecondsPerDay)
{
	for (int32 Day = 1; Day <= CastleSurvivalRules::Days; ++Day)
	{
		RunStats.Tick(SecondsPerDay + 31.37f * Day, Day);
	}
	CastleDay = CastleSurvivalRules::Days;
	EndCastleDay();
}

void ALakeGameMode::OfferCastleRecords()
{
	if (bMulti)
	{
		return; // (two have their own)
	}
	bool bChanged = false;
	if (Kills > CastleBestKills)
	{
		CastleBestKills = Kills;
		bNewCastleKillsRecord = true;
		bChanged = true;
	}
	if (CastleWave > CastleBestWave)
	{
		CastleBestWave = CastleWave;
		bNewCastleWaveRecord = true;
		bChanged = true;
	}
	if (!bChanged)
	{
		return;
	}
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestCastleKills = CastleBestKills;
		Saves->BestCastleWave = CastleBestWave;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("Castle Defence record updated: BestKills=%d, BestWave=%d"), CastleBestKills, CastleBestWave);
}

void ALakeGameMode::CompleteLabyrinthEscape(bool bOpenVictoryNow)
{
	if (!bLabyrinth || bLabyrinthEscaped)
	{
		return;
	}
	bLabyrinthEscaped = true;
	LabyrinthEscapeBanner = 0.f;
	bLabyrinthOpenedLocked = !IsLabyrinthLevelOpen(LabyrinthLevel);
	TArray<double> Alone = LabyrinthBestTimes;
	bLabyrinthNewBest = LabyrinthRules::RecordEscape(LabyrinthHighestReached, LabyrinthHighestBeaten, Alone, LabyrinthOpened, LabyrinthLevel, LabyrinthElapsed);
	if (bMulti) // (opens the next one just the same, but the time is a record of two)
	{
		bLabyrinthNewBest = LabyrinthRules::OfferTimeForTwo(LabyrinthTimesForTwo, LabyrinthLevel, LabyrinthElapsed);
	}
	else
	{
		LabyrinthBestTimes = Alone;
	}
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->LabyrinthHighestReached = LabyrinthHighestReached;
		Saves->LabyrinthLevelsThen = LabyrinthRules::TotalLevels;
		Saves->LabyrinthHighestBeaten = LabyrinthHighestBeaten;
		Saves->LabyrinthBestTimes = LabyrinthBestTimes;
		Saves->LabyrinthTimesForTwo = LabyrinthTimesForTwo;
		Saves->LabyrinthOpened = LabyrinthOpened;
		Saves->Write();
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayVictory();
	}
	UE_LOG(LogLakeGame, Log, TEXT("Labyrinth level %d escaped in %.2fs (highest reached=%d, new best=%d)"),
		LabyrinthLevel, LabyrinthElapsed, LabyrinthHighestReached, bLabyrinthNewBest ? 1 : 0);
	if (bOpenVictoryNow)
	{
		bPaused = false;
		MatchState = ELakeMatchState::DayEnd;
		UGameplayStatics::SetGamePaused(this, true);
		SetMenuModeAll(true);
	}
}

void ALakeGameMode::SetLabyrinthPreviewForShots(int32 Level, double ElapsedSeconds, bool bAsVictory)
{
	LabyrinthHighestReached = 1;
	LabyrinthHighestBeaten = 0;
	LabyrinthBestTimes.Reset();
	LabyrinthOpened.Reset();
	LabyrinthLockedPlayDay = 0;
	bLabyrinthOpenedLocked = !IsLabyrinthLevelOpen(Level);
	bLabyrinthNewBest = LabyrinthRules::RecordEscape(LabyrinthHighestReached, LabyrinthHighestBeaten,
		LabyrinthBestTimes, LabyrinthOpened, Level, ElapsedSeconds);
	if (bAsVictory)
	{
		LabyrinthElapsed = ElapsedSeconds;
		bLabyrinthEscaped = true;
		bPaused = false;
		MatchState = ELakeMatchState::DayEnd;
		UGameplayStatics::SetGamePaused(this, true);
		SetMenuModeAll(true);
	}
}

void ALakeGameMode::TickLabyrinth(float DeltaSeconds)
{
	if (bLabyrinthEscaped)
	{
		LabyrinthEscapeBanner += DeltaSeconds;
		if (LabyrinthEscapeBanner >= LabyrinthRules::EscapeBannerSeconds)
		{
			bPaused = false;
			MatchState = ELakeMatchState::DayEnd;
			UGameplayStatics::SetGamePaused(this, !bMulti);
			SetMenuModeAll(true);
		}
		return;
	}
	LabyrinthElapsed += double(DeltaSeconds);
	if (LabyrinthMessageLeft > 0.f && (LabyrinthMessageLeft -= DeltaSeconds) <= 0.f)
	{
		LabyrinthMessage.Reset();
	}
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (bMulti)
	{
		TickMultiLabyrinth(DeltaSeconds);
		return;
	}
	if (!Lake || !Player || Player->IsDead())
	{
		return;
	}
	const float HalfH = Player->GetCapsuleComponent() ? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const FVector FeetWorld = Player->GetActorLocation() - FVector(0.f, 0.f, HalfH);
	const FVector LocalMetres = Lake->ToMetres(FeetWorld);
	const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(LabyrinthLevel));
	TellLabyrinthEvents(*Lake, Lake->TickLabyrinth(FeetWorld, DeltaSeconds), FeetWorld);
	if (Maze.IsAtExit(LocalMetres))
	{
		CompleteLabyrinthEscape(false);
		return;
	}
	TickLabyrinthFoes(*Lake, { Player }, DeltaSeconds);
}

void ALakeGameMode::TellLabyrinthEvents(const ALakeWorld& Lake, const LabyrinthLayout::FRun::FEvents& Events, const FVector& Where)
{
	UWorld* World = GetWorld();
	const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(LabyrinthLevel));
	auto Say = [this](const FString& Text, int32 Key, float Seconds)
	{
		LabyrinthMessage = Text;
		LabyrinthMessageKey = Key;
		LabyrinthMessageLeft = Seconds;
	};
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	if (Events.KeyTaken >= 0)
	{
		Say(FString::Printf(TEXT("%s KEY!"), LabyrinthThemes::KeyName(Events.KeyTaken)), Events.KeyTaken, 3.f);
		if (Audio)
		{
			Audio->PlayShop(AGameAudio::EShopSound::Upgrade);
		}
		ALakeGameState::Share(World, ENetEvent::KeyTaken, Where);
	}
	else if (Events.DoorOpened >= 0)
	{
		Say(FString::Printf(TEXT("%s DOOR OPENED"), LabyrinthThemes::KeyName(Events.DoorOpened)), Events.DoorOpened, 2.f);
		if (Audio)
		{
			Audio->PlayWallRise(Where);
		}
		ALakeGameState::Share(World, ENetEvent::DoorOpened, Where);
	}
	else if (Events.LockedDoor >= 0)
	{
		Say(FString::Printf(TEXT("LOCKED  -  find the %s key"), *FString(LabyrinthThemes::KeyName(Events.LockedDoor)).ToLower()), Events.LockedDoor, 0.4f);
	}
	if (const int32 Gate = Events.GateOpened >= 0 ? Events.GateOpened : Events.GateShut; Gate >= 0)
	{
		const FVector At = Lake.GetActorLocation() + Maze.GatePos(Maze.Gates[Gate]) * 100.f;
		if (Audio)
		{
			Audio->PlayImpact(SoundSynth::EImpactSound::Wall, At);
		}
		ALakeGameState::Share(World, ENetEvent::GateClick, At);
	}
}
