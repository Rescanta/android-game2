#include "Game/LakeGameMode.h"
#include "Player/AllySoldier.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SnakeEnemy.h"
#include "Game/LakeShotDirector.h"
#include "Game/Rewards.h"
#include "Game/Shop.h"
#include "Game/SpawnRules.h"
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
#include "UI/FPSHUD.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogLakeGame, Log, All);

ALakeGameMode::ALakeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AFPSCharacter::StaticClass();
	PlayerControllerClass = AFPSPlayerController::StaticClass();
	HUDClass = AFPSHUD::StaticClass();
}

void ALakeGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// "?NewGame" (used when restarting after death) skips the menu.
	bAutoStart = UGameplayStatics::HasOption(Options, TEXT("NewGame"));
	bSurvival = UGameplayStatics::HasOption(Options, TEXT("Survival"));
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
	if (const ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Highscore.Level = Saves->BestLevel;
		Highscore.Kills = Saves->BestKills;
		SurvivalBest = Saves->BestSurvivalKills;
	}
}

void ALakeGameMode::SetPaused(bool bPause)
{
	if (bPause && MatchState != ELakeMatchState::Playing)
	{
		return;
	}
	bPaused = bPause;
	if (!bPause)
	{
		bInStartShop = false;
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
	UGameplayStatics::SetGamePaused(this, false);
	bPaused = false;
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true);
}

void ALakeGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	if (bAutoStart)
	{
		MatchState = ELakeMatchState::Menu;
		StartNewGame(PendingLoad == INDEX_NONE);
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
		RestartPlayerAtTransform(NewPlayer, Lake->GetPlayerSpawnTransform());
		return;
	}
	Super::RestartPlayer(NewPlayer);
}

void ALakeGameMode::StartSurvival()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NewGame?Survival"));
}

void ALakeGameMode::StartNewGame(bool bStartShop)
{
	if (MatchState == ELakeMatchState::Dead)
	{
		// Clean slate: reload the map and skip the menu (the same mode again).
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, bSurvival ? TEXT("NewGame?Survival") : TEXT("NewGame"));
		return;
	}
	if (MatchState == ELakeMatchState::Playing)
	{
		return;
	}
	MatchState = ELakeMatchState::Playing;
	Kills = 0;
	Euros = bSurvival ? SurvivalRules::StartingEuros : Shop::StartingEuros;
	bDefeat = false;
	bNewHighscore = false;
	if (!bSurvival)
	{
		SpawnPickups();
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		RestartPlayer(It->Get());
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(It->Get()->GetPawn()))
		{
			// Empty hands: the pistol and sniper rifle lie at the spawn, everything else is bought in the start shop.
			Player->GetArsenalMutable() = FArsenal::Empty();
			if (bSurvival)
			{
				Player->GetArsenalMutable().SetSlot(0, EWeapon::Knife); // survival: a knife in hand to start with
			}
			Player->WeaponsChanged();
		}
	}
	SetMenuModeAll(false);
	StartDay(1);
	if (bStartShop)
	{
		// The start shop: world paused (the day clock waits) until START.
		SetPaused(true);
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
	UE_LOG(LogLakeGame, Log, TEXT("New game: %d enemies"), GetAliveEnemies());
}

void ALakeGameMode::SetMenuModeAll(bool bMenu)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(It->Get()))
		{
			PC->SetMenuMode(bMenu);
		}
	}
}

void ALakeGameMode::SpawnInitialWave()
{
	for (int32 K = 0; K < int32(EEnemyKind::Count); ++K)
	{
		const SpawnRules::FKindSpec S = SpawnRules::DaySpec(EEnemyKind(K), DayClock.Day);
		for (int32 Left = SpawnRules::InitialCount(EEnemyKind(K), DayClock.Day); Left > 0; Left -= S.GroupSize)
		{
			SpawnGroup(EEnemyKind(K), FMath::Min(Left, S.GroupSize));
		}
	}
}

void ALakeGameMode::StartDay(int32 Day)
{
	DayClock.StartDay(Day);
	AllKilledTime = -1.f;
	if (bSurvival)
	{
		// No clock, no allies, no lake: one group of 6 for this level.
		UpdateSun();
		SpawnSurvivalGroup(Day);
		UE_LOG(LogLakeGame, Log, TEXT("Survival level %d: %d enemies"), Day, GetAliveEnemies());
		return;
	}
	for (SpawnRules::FClock& Clock : Clocks)
	{
		Clock = SpawnRules::FClock();
	}
	for (int32& Pending : PendingGroups)
	{
		Pending = 0;
	}
	LastElapsed = 0.f;
	LakeSnakeClock = SpawnRules::FLakeSnakeClock();
	SpawnFighter(Day);
	UpdateSun();
	SpawnInitialWave();
	SpawnAlly();
	UE_LOG(LogLakeGame, Log, TEXT("Day %d starts: %d enemies"), Day, GetAliveEnemies());
}

void ALakeGameMode::SpawnAlly()
{
	if (IsValid(Ally))
	{
		Ally->Destroy();
	}
	Ally = nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!SpawnRules::AllyOn(DayClock.Day) || !Lake)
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
	UE_LOG(LogLakeGame, Log, TEXT("The ally joins on day %d"), DayClock.Day);
}

void ALakeGameMode::UpdateSun()
{
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		// Stays put all level (only changes with the level); survival is always at noon (the fog hides the sky anyway).
		Lake->SetSunStage(bSurvival ? 0 : DayRules::StageForLevel(DayClock.Day));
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
	if (!FighterRules::PresentOnDay(Day) || !Lake)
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
	UE_LOG(LogLakeGame, Log, TEXT("Level %d beaten (%d EUR)"), DayClock.Day, Euros);
	if (bSurvival)
	{
		OfferSurvivalBest();
		UGameplayStatics::SetGamePaused(this, true);
		SetMenuModeAll(true);
		return;
	}
	// Highscore: only ever recorded here, when a level is beaten.
	bNewHighscore = Highscore.Offer(DayClock.Day, Kills);
	if (bNewHighscore)
	{
		if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
		{
			Saves->BestLevel = Highscore.Level;
			Saves->BestKills = Highscore.Kills;
			Saves->Write();
		}
		UE_LOG(LogLakeGame, Log, TEXT("New highscore: level %d, %d kills"), Highscore.Level, Highscore.Kills);
	}
	UGameplayStatics::SetGamePaused(this, true);
	SetMenuModeAll(true);
}

void ALakeGameMode::Defeat(int32 Left)
{
	if (MatchState != ELakeMatchState::Playing)
	{
		return;
	}
	bDefeat = true;
	DefeatLeft = Left;
	UE_LOG(LogLakeGame, Log, TEXT("Defeat: %d creatures left when day %d ran out"), Left, DayClock.Day);
	MatchState = ELakeMatchState::Dead;
	DeathTime = GetWorld()->GetTimeSeconds();
	SetMenuModeAll(true);
}

void ALakeGameMode::NextDay()
{
	if (MatchState != ELakeMatchState::DayEnd)
	{
		return;
	}
	GoToDay(DayClock.Day + 1);
}

void ALakeGameMode::GoToDay(int32 Day)
{
	UGameplayStatics::SetGamePaused(this, false);
	bPaused = false;
	bInStartShop = false;
	ClearField();
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
		Player->GetArsenalMutable().RefillGuns();
		Player->WeaponsChanged();
	}
	MatchState = ELakeMatchState::Playing;
	SetMenuModeAll(false);
	StartDay(Day);
}

FString ALakeGameMode::ApplyCode(const FString& Typed)
{
	const Codes::FCode Code = Codes::Parse(Typed);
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
		if (bSurvival)
		{
			return TEXT("Survival has no clock");
		}
		if (MatchState != ELakeMatchState::Playing)
		{
			return TEXT("Time can only be skipped during a level");
		}
		DayClock.Skip(Code.Value);
		UpdateSun();
		return FString::Printf(TEXT("Skipped %d minutes"), FMath::RoundToInt(Code.Value / 60.f));
	case Codes::EKind::AddHealth:
		if (!Player)
		{
			break;
		}
		Player->AddHealthBonus(Code.Value, Codes::Duration);
		return FString::Printf(TEXT("+%d health for 10 minutes"), FMath::RoundToInt(Code.Value));
	case Codes::EKind::SkipDays:
	{
		if (MatchState != ELakeMatchState::Playing && MatchState != ELakeMatchState::DayEnd)
		{
			return TEXT("Levels can only be skipped in a game");
		}
		const int32 Day = Codes::DayAfterSkip(DayClock.Day, FMath::RoundToInt(Code.Value));
		GoToDay(Day);
		return FString::Printf(TEXT("Level %d"), Day);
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
	if (!Player || !Saves || MatchState == ELakeMatchState::Menu || MatchState == ELakeMatchState::Dead)
	{
		return false;
	}
	FLakeSaveEntry E;
	E.Name = Name.TrimStartAndEnd().IsEmpty() ? FString::Printf(TEXT("Level %d"), DayClock.Day) : Name.TrimStartAndEnd();
	// Saved at the end of a day: the next load starts the following day.
	E.Day = MatchState == ELakeMatchState::DayEnd ? DayClock.Day + 1 : DayClock.Day;
	E.Health = Player->GetHealthToSave();
	E.Money = Euros;
	E.Kills = Kills;
	E.bSurvival = bSurvival;
	E.SavedAt = FDateTime::Now();
	E.StoreArsenal(Player->GetArsenal());
	const bool bOk = Saves->Add(E);
	UE_LOG(LogLakeGame, Log, TEXT("Saved '%s' (day %d): %s"), *E.Name, E.Day, bOk ? TEXT("ok") : TEXT("FAILED"));
	return bOk;
}

bool ALakeGameMode::LoadGame(int32 Index)
{
	const TArray<FLakeSaveEntry> Saves = GetSaves();
	if (!Saves.IsValidIndex(Index))
	{
		return false;
	}
	if (MatchState == ELakeMatchState::Dead || Saves[Index].bSurvival != bSurvival)
	{
		// Clean slate (or the other mode's map): reload the map, then load (InitGame picks the options up).
		UGameplayStatics::SetGamePaused(this, false);
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true,
			FString::Printf(TEXT("NewGame?Load=%d%s"), Index, Saves[Index].bSurvival ? TEXT("?Survival") : TEXT("")));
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
	ClearField();
	Euros = Entry.Money;
	Kills = Entry.Kills;
	bDefeat = false;
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Entry.RestoreArsenal(Player->GetArsenalMutable());
		Player->WeaponsChanged();
		Player->SetHealth(Entry.Health);
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Player->ResetToSpawn(Lake->GetPlayerSpawnTransform());
		}
	}
	MatchState = ELakeMatchState::Playing;
	SetMenuModeAll(false);
	StartDay(Entry.Day);
	UE_LOG(LogLakeGame, Log, TEXT("Loaded '%s' (day %d, %.0f health, %d EUR)"), *Entry.Name, Entry.Day, Entry.Health, Entry.Money);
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

int32 ALakeGameMode::SpawnGroup(EEnemyKind Kind, int32 Count)
{
	TArray<float> Heights;
	for (int32 i = 0; i < Count; ++i)
	{
		Heights.Add(Kind == EEnemyKind::Flyer ? SpawnRules::RandomFlyHeight(Rng) : 0.f);
	}
	const TArray<bool> Climbs = SpawnRules::FlyersClimbBack(Heights);
	int32 Spawned = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		Spawned += SpawnEnemy(Kind, Heights[i], Climbs[i]);
	}
	return Spawned;
}

bool ALakeGameMode::SpawnEnemy(EEnemyKind Kind, float FlyHeightMetres, bool bFlyerClimbsBack)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Lake || !Player)
	{
		return false;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector2D PlayerXY = FVector2D(Player->GetActorLocation() - Origin) / 100.f;
	const FVector2D Forward = FVector2D(PC->GetControlRotation().Vector());
	FVector2D XY;
	if (!SpawnRules::ChooseSpawn(Lake->GetTerrain(), PlayerXY, Forward, Rng, XY))
	{
		return false;
	}
	const float GroundZ = Lake->GetGroundZ(FVector2D(Origin) + XY * 100.f);
	FVector Location(Origin.X + XY.X * 100.f, Origin.Y + XY.Y * 100.f, GroundZ);
	const FRotator Facing = (Player->GetActorLocation() - Location).GetSafeNormal2D().Rotation();
	AEnemyBase* Enemy = nullptr;
	if (Kind == EEnemyKind::Snake)
	{
		ASnakeEnemy* Snake = GetWorld()->SpawnActorDeferred<ASnakeEnemy>(ASnakeEnemy::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (Snake)
		{
			Snake->SetLength(SpawnRules::RandomSnakeLength(Rng));
		}
		Enemy = Snake;
	}
	else
	{
		AEnemyCreature* Creature = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (Creature)
		{
			Creature->SetKind(Kind, SpawnRules::RandomGiantHeight(Rng));
			if (Kind == EEnemyKind::Flyer)
			{
				Creature->SetFlyerStyle(FlyHeightMetres > 0.f ? FlyHeightMetres : SpawnRules::RandomFlyHeight(Rng), bFlyerClimbsBack);
			}
		}
		Enemy = Creature;
	}
	if (!Enemy)
	{
		return false;
	}
	// Stand on the ground (capsule sized by the kind / length), flyers up in the air.
	Location.Z += Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.f + (Kind == EEnemyKind::Flyer ? Cast<AEnemyCreature>(Enemy)->GetFlyerBrain().FlyHeightCm : 0.f);
	Enemy->FinishSpawning(FTransform(Facing, Location));
	Enemies.Add(Enemy);
	UE_LOG(LogLakeGame, Log, TEXT("Spawned %s (%d alive of that kind)"), SpawnRules::Spec(Kind).Name, GetAlive(Kind));
	return true;
}

void ALakeGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Frame-rate log (read with tools/phone-logs.sh, no need to look at the phone).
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

	if (MatchState != ELakeMatchState::Playing)
	{
		return;
	}
	if (bSurvival)
	{
		TickSurvival(DeltaSeconds);
		return;
	}
	// The day: the clock runs down and the sun goes round. With 2 minutes left no more creatures come; every one left
	// must die before the end, or it is a defeat.
	const bool bOver = DayClock.Tick(DeltaSeconds);
	UpdateSun();
	const int32 Alive = GetAliveEnemies();
	if (DayClock.IsFinalPhase())
	{
		if (Alive == 0)
		{
			AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
			if (AllKilledTime > 3.f || bOver)
			{
				EndDay(); // all killed: the day is won (after a moment to read it)
			}
		}
		else if (bOver)
		{
			Defeat(Alive);
		}
		return;
	}
	const float Elapsed = DayClock.Elapsed();
	const int32 Day = DayClock.Day;
	for (int32 K = 0; K < int32(EEnemyKind::Count); ++K)
	{
		const EEnemyKind Kind = EEnemyKind(K);
		const SpawnRules::FKindSpec Spec = SpawnRules::DaySpec(Kind, Day);
		// Timed arrivals (a giant every 5 min), past the alive cap; retried until placed.
		PendingGroups[K] += SpawnRules::ScheduledGroups(Kind, Day, LastElapsed, Elapsed);
		if (PendingGroups[K] > 0 && SpawnGroup(Kind, Spec.GroupSize) > 0)
		{
			--PendingGroups[K];
			Clocks[K] = SpawnRules::FClock();
		}
		if (!SpawnRules::UsesNormalClock(Kind, Day))
		{
			continue;
		}
		if (Clocks[K].Tick(Kind, Day, GetAlive(Kind), DeltaSeconds) && SpawnGroup(Kind, SpawnRules::GroupToSpawn(Kind, Day, GetAlive(Kind))) == 0)
		{
			// No hidden spot right now: try again in a second instead of waiting a full interval.
			Clocks[K].Time = Spec.Interval - 1.f;
		}
	}
	LastElapsed = Elapsed;
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bOnGround = Player && !Player->IsDead() && !Player->IsSwimming() && Player->GetCharacterMovement()->IsMovingOnGround();
	if (LakeSnakeClock.Tick(DeltaSeconds, bOnGround))
	{
		SpawnLakeSnake();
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

void ALakeGameMode::SpawnPickups()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	// On the grass a few steps ahead of where the player starts: sniper rifle to the right, pistol to the left (the only
	// free weapons; everything else is bought in the shop).
	const FTransform Spawn = Lake->GetPlayerSpawnTransform();
	const FVector Ahead = Spawn.GetRotation().GetForwardVector(), Right = Spawn.GetRotation().GetRightVector();
	const FVector Pickups[] = { { 380.f, 150.f, float(EWeapon::Sniper) }, { 380.f, -150.f, float(EWeapon::Pistol) } };
	for (const FVector& Item : Pickups)
	{
		const EWeapon Weapon = EWeapon(int32(Item.Z));
		FVector P = Spawn.GetLocation() + Ahead * Item.X + Right * Item.Y;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(PickupGround), false);
		if (GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 400.f), P - FVector(0, 0, 1500.f), ECC_WorldStatic, Params))
		{
			P = Hit.ImpactPoint;
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AWeaponPickup* Pickup = GetWorld()->SpawnActor<AWeaponPickup>(AWeaponPickup::StaticClass(), P, Spawn.Rotator(), SP))
		{
			Pickup->SetWeapon(Weapon);
			UE_LOG(LogLakeGame, Log, TEXT("%s lies at %s"), FWeaponSpec::Get(Weapon).Name, *P.ToString());
		}
	}
}

void ALakeGameMode::OnEnemyKilled(AEnemyBase* Enemy)
{
	++Kills;
	Euros += Rewards::EurosPerKill;
	if (Enemy)
	{
		Rewards::FKillPopup Popup;
		Popup.Euros = Rewards::EurosPerKill;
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
	if (bSurvival)
	{
		OfferSurvivalBest();
	}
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
	if (SurvivalRules::ShopAfter(DayClock.Day))
	{
		EndDay(); // NEXT LEVEL / SHOP / SAVE / LOAD / CODES / EXIT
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
	const FVector Origin = Lake->GetActorLocation();
	for (const FVector2D& XY : SurvivalRules::GroupSpawn(FVector2D(Player->GetActorLocation() - Origin) / 100.f, Rng))
	{
		FVector Location(Origin.X + XY.X * 100.f, Origin.Y + XY.Y * 100.f, Lake->GetGroundZ(FVector2D(Origin) + XY * 100.f));
		const FRotator Facing = (Player->GetActorLocation() - Location).GetSafeNormal2D().Rotation();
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
	if (Kills <= SurvivalBest)
	{
		return;
	}
	SurvivalBest = Kills;
	bNewHighscore = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestSurvivalKills = SurvivalBest;
		Saves->Write();
	}
	UE_LOG(LogLakeGame, Log, TEXT("New survival highscore: %d kills"), SurvivalBest);
}
