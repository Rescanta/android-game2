// CASTLE DEFENCE and the LABYRINTH for two players on two phones (the survival waves for two: ALakeGameMode::TickMulti). The host
// runs everything; what stands on both screens goes through ALakeGameState (FMultiBoard). The world never stops for two: no
// briefings, no shop, no saves.

#include "Game/LakeGameMode.h"

#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "EngineUtils.h"
#include "Game/LabyrinthRules.h"
#include "Game/LakeGameState.h"
#include "Game/LakeSave.h"
#include "Game/SurvivalMaps.h"
#include "Player/FPSCharacter.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogMultiGame, Log, All);

namespace
{
	FString MultiClock(double Seconds)
	{
		const int32 S = FMath::Max(0, FMath::FloorToInt(Seconds));
		return FString::Printf(TEXT("%d:%02d"), S / 60, S % 60);
	}
}

TArray<AFPSCharacter*> ALakeGameMode::GetLivingPlayers() const
{
	TArray<AFPSCharacter*> Out = GetPlayerCharacters();
	Out.RemoveAll([](const AFPSCharacter* P) { return P->IsDead(); });
	return Out;
}

bool ALakeGameMode::TickMultiTogether(float DeltaSeconds)
{
	if (bMultiWaiting)
	{
		MultiWaitTime = MultiRules::CanStart(GetNumPlayers()) ? MultiWaitTime + DeltaSeconds : 0.f;
		if (MultiWaitTime < MultiRules::FirstWaveDelay)
		{
			return true;
		}
		bMultiWaiting = false;
		UE_LOG(LogMultiGame, Log, TEXT("Multiplayer: %s begins, %d players"), bCastle ? TEXT("Castle Defence") : TEXT("the labyrinth"), GetNumPlayers());
	}
	// Low health comes back slowly, as for one player.
	const TArray<AFPSCharacter*> Players = GetPlayerCharacters();
	for (int32 i = 0; i < FMath::Min(Players.Num(), MultiRules::MaxPlayers); ++i)
	{
		const bool bLow = !Players[i]->IsDead() && Players[i]->GetHealth() < Players[i]->GetMaxHealth() * MusicRules::IntenseHealthFraction;
		if (const float Back = MultiRegen[i].Tick(DeltaSeconds, bLow && MatchState == ELakeMatchState::Playing); Back > 0.f)
		{
			Players[i]->Heal(Back);
		}
	}
	return false; // (on with TickCastle / TickLabyrinth)
}

void ALakeGameMode::MultiHealAndRevive(float HealShare)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AFPSCharacter* C = It->Get() ? Cast<AFPSCharacter>(It->Get()->GetPawn()) : nullptr;
		if (!C || !Lake)
		{
			continue;
		}
		if (C->IsDead())
		{
			FTransform Spawn = Lake->GetPlayerSpawnTransform();
			const FVector2D XY = MultiRules::SpawnXY(It->Get()->IsLocalController() ? 0 : 1) * 100.f;
			Spawn.AddToTranslation(FVector(XY.X, XY.Y, 0.f));
			C->Revive(Spawn);
			UE_LOG(LogMultiGame, Log, TEXT("Multiplayer: %s is back"), It->Get()->IsLocalController() ? TEXT("the host") : TEXT("player 2"));
		}
		else
		{
			C->Heal(C->GetMaxHealth() * HealShare);
		}
	}
}

void ALakeGameMode::TickMultiLabyrinth(float DeltaSeconds)
{
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const TArray<AFPSCharacter*> Living = GetLivingPlayers();
	if (!Lake || Living.Num() == 0)
	{
		return;
	}
	const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(LabyrinthRules::MazeOf(LabyrinthLevel));
	TArray<FVector, TInlineAllocator<2>> Feet;
	int32 Out = 0;
	for (const AFPSCharacter* P : Living)
	{
		Feet.Add(P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight()));
		Out += Maze.IsAtExit(Lake->ToMetres(Feet.Last())) ? 1 : 0;
	}
	TellLabyrinthEvents(*Lake, Lake->TickLabyrinth(Feet, DeltaSeconds), Feet[0]);

	// The fallen one is back beside the other after a while.
	AFPSCharacter* Fallen = nullptr;
	for (AFPSCharacter* P : GetPlayerCharacters())
	{
		Fallen = P->IsDead() ? P : Fallen;
	}
	MultiFallenSeconds = Fallen ? MultiFallenSeconds + DeltaSeconds : 0.f;
	if (Fallen && MultiFallenSeconds >= MultiRules::LabyrinthReturnSeconds)
	{
		MultiFallenSeconds = 0.f;
		const AFPSCharacter* Beside = Living[0];
		const UCapsuleComponent* Body = Beside->GetCapsuleComponent();
		FVector At = Beside->GetActorLocation();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MultiReturn), false, Beside);
		Params.AddIgnoredActor(Fallen);
		for (int32 i = 0; i < 16; ++i)
		{
			// (Behind the other one first; in the tightest corner just where they stand.)
			const FVector Spot = At + FRotator(0.f, Beside->GetActorRotation().Yaw + 180.f + (i % 2 ? 1.f : -1.f) * (i + 1) / 2 * 22.5f, 0.f).Vector() * 110.f;
			FHitResult Hit;
			if (!GetWorld()->SweepSingleByChannel(Hit, At, Spot, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Body->GetScaledCapsuleRadius() * 0.9f, Body->GetScaledCapsuleHalfHeight() * 0.8f), Params))
			{
				At = Spot;
				break;
			}
		}
		Fallen->Revive(FTransform(FRotator(0.f, Beside->GetActorRotation().Yaw, 0.f), At));
		UE_LOG(LogMultiGame, Log, TEXT("Multiplayer: the fallen player is back beside the other one"));
	}

	if (Out == Living.Num() && Out > 0)
	{
		CompleteLabyrinthEscape(false);
		ALakeGameState::Share(GetWorld(), ENetEvent::Victory, FVector::ZeroVector);
		return;
	}
	if (Out > 0)
	{
		LabyrinthMessage = TEXT("ONE OF YOU IS OUT  -  the other one has to come here too");
		LabyrinthMessageKey = -1;
		LabyrinthMessageLeft = 0.5f;
	}
	TickLabyrinthFoes(*Lake, Living, DeltaSeconds);
}

void ALakeGameMode::FillMultiBoard(ALakeGameState& GS) const
{
	FMultiBoard B;
	GS.bVictory = MatchState == ELakeMatchState::DayEnd;
	GS.ReturnIn = bLabyrinth && MultiFallenSeconds > 0.f ? FMath::Max(1, FMath::CeilToInt(MultiRules::LabyrinthReturnSeconds - MultiFallenSeconds)) : 0;
	GS.Boss = nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (bCastle)
	{
		GS.Level = CastleDay;
		GS.CastleWave = CastleWave;
		GS.bCastleGateBroken = Lake && Lake->IsCastleGateBroken();
		GS.Boss = CastleBossBrute.IsValid() && !CastleBossBrute->IsDead() ? CastleBossBrute.Get() : nullptr;
		B.Title = bMultiWaiting ? FString::Printf(TEXT("DAY %d"), CastleDay)
			: bCastlePrep ? FString::Printf(TEXT("DAY %d BEGINS IN %ds"), CastleDay, FMath::CeilToInt(GetCastlePrepLeft()))
			: FString::Printf(TEXT("DAY %d OF %d  -  WAVE %d / %d"), CastleDay, CastleSurvivalRules::Days, GetCastleWaveInDay(), CastleSurvivalRules::WavesPerDay);
		const int32 Left = bCastlePrep ? 0 : GetAliveEnemies() + CastleSpawnQueue.Num() + CastleGiantsToCome;
		B.Line = Left > 0 ? FString::Printf(TEXT("KILLS: %d   |   ENEMIES LEFT: %d"), Kills, Left) : FString::Printf(TEXT("KILLS: %d"), Kills);
		if (bCastlePrep)
		{
			B.Small = TEXT("Take weapons from the floor  -  enough for both");
		}
		else if (CastleGiant.IsValid() && CastleGiant->IsHeldAtGate() && !CastleGiant->IsDead())
		{
			B.Small = TEXT("A giant beats on the gate!");
		}
		else if (IsCastleSwiftWave())
		{
			B.Small = TEXT("SWIFT WAVE: fast but fragile flyers!");
		}
		if (bBossVictoryBanner)
		{
			B.News = TEXT("VICTORY!");
		}
		else if (AllKilledTime >= 0.f)
		{
			B.News = FString::Printf(TEXT("DAY %d SURVIVED"), CastleDay);
		}
		B.bNewsGood = true;
		B.Result = bCastleVictory ? FString::Printf(TEXT("All %d days survived together   -   kills: %d"), CastleSurvivalRules::Days, Kills)
			: FString::Printf(TEXT("Day %d, wave %d   -   kills together: %d   -   best: %s"), CastleDay, GetCastleWaveInDay(), Kills,
				MultiCastleBest > CastleSurvivalRules::Days ? TEXT("all days") : *FString::Printf(TEXT("day %d"), FMath::Max(1, MultiCastleBest)));
	}
	else if (bLabyrinth)
	{
		GS.Level = LabyrinthLevel;
		GS.Boss = const_cast<AEnemyCreature*>(GetLabyrinthBrute());
		GS.EscapeSeconds = bLabyrinthEscaped ? float(LabyrinthElapsed) : 0.f;
		if (Lake)
		{
			GS.LabyrinthKeys = uint32(Lake->GetLabyrinthRun().Held);
			GS.LabyrinthOpen = Lake->GetLabyrinthRun().OpenBits();
		}
		B.Title = FString::Printf(TEXT("LABYRINTH %d"), LabyrinthLevel);
		B.Line = MultiClock(LabyrinthElapsed);
		const int32 Left = GetLabyrinthFoesLeft();
		B.Small = Left > 0 ? FString::Printf(TEXT("ENEMIES LEFT: %d"), Left) : FString(TEXT("ALL ENEMIES DEFEATED"));
		LabyrinthFoes::EFoe Next = LabyrinthFoes::EFoe::Count;
		if (const float In = LabyrinthFoeRun.NextKindIn(Next); In >= 0.f && Next != LabyrinthFoes::EFoe::Count)
		{
			B.Small += In > 0.f ? FString::Printf(TEXT("   |   %s IN %s"), LabyrinthFoes::Name(Next), *MultiClock(FMath::CeilToInt(In))) : FString::Printf(TEXT("   |   NEXT: %s"), LabyrinthFoes::Name(Next));
		}
		B.News = bLabyrinthEscaped ? FString(TEXT("ESCAPED!")) : !LabyrinthNews.IsEmpty() ? LabyrinthNews
			: LabyrinthElapsed < 4.0 && !bMultiWaiting ? LabyrinthRules::LevelTitle(LabyrinthLevel) : FString();
		B.bNewsGood = bLabyrinthEscaped || LabyrinthNews.IsEmpty() || bLabyrinthNewsGood;
		B.Message = bLabyrinthEscaped ? FString() : LabyrinthMessage;
		B.MessageKey = int8(LabyrinthMessageKey);
		B.Result = bLabyrinthEscaped ? FString::Printf(TEXT("Out together in %s"), *FRunStats::FormatExact(LabyrinthElapsed))
			: FString::Printf(TEXT("Labyrinth %d   -   %s   -   enemies defeated: %d"), LabyrinthLevel, *MultiClock(LabyrinthElapsed), Kills);
	}
	if (!(GS.Board == B))
	{
		GS.Board = MoveTemp(B);
	}
}

void ALakeGameMode::OfferMultiCastleBest()
{
	const int32 Day = bCastleVictory ? CastleSurvivalRules::Days + 1 : CastleDay;
	if (Day <= MultiCastleBest)
	{
		return;
	}
	MultiCastleBest = Day;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestMultiCastleDay = MultiCastleBest;
		Saves->Write();
	}
}

void ALakeGameMode::RecordJoinedEscape(int32 Level, double Seconds)
{
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->LabyrinthHighestReached = LabyrinthRules::ReachedAfterUpdate(Saves->LabyrinthHighestReached, Saves->LabyrinthHighestBeaten, Saves->LabyrinthLevelsThen);
		TArray<double> Alone = Saves->LabyrinthBestTimes; // (left as it is: the time is a record of two)
		LabyrinthRules::RecordEscape(Saves->LabyrinthHighestReached, Saves->LabyrinthHighestBeaten, Alone, Saves->LabyrinthOpened, Level, Seconds);
		LabyrinthRules::OfferTimeForTwo(Saves->LabyrinthTimesForTwo, Level, Seconds);
		Saves->LabyrinthLevelsThen = LabyrinthRules::TotalLevels;
		Saves->Write();
	}
}

FString ALakeGameMode::GetRecordLine(MultiRules::EMap Map, bool bTwoPlayers) const
{
	using MultiRules::EMap;
	FString Record;
	if (Map == EMap::Labyrinth)
	{
		int32 Escaped = LabyrinthTimesForTwo.Num();
		if (!bTwoPlayers)
		{
			Escaped = LabyrinthRules::NumBeaten(LabyrinthBestTimes);
		}
		Record = Escaped > 0 ? FString::Printf(TEXT("%d of %d escaped"), Escaped, LabyrinthRules::TotalLevels) : FString(TEXT("-"));
	}
	else if (Map == EMap::CastleDefence)
	{
		Record = !bTwoPlayers ? GetCastleRecordLine() : MultiCastleBest > CastleSurvivalRules::Days ? FString(TEXT("beaten"))
			: MultiCastleBest > 0 ? FString::Printf(TEXT("day %d reached"), MultiCastleBest) : FString(TEXT("-"));
	}
	else if (bTwoPlayers)
	{
		Record = SurvivalMaps::RecordLine(GetMultiBestOn(Map));
	}
	else if (Map == EMap::BigCastle)
	{
		Record = BigCastleRules::RecordLine(BigCastleBest);
	}
	else
	{
		Record = Map == EMap::GrandCastle ? GrandSurvival::RecordLine(GrandBest)
			: SurvivalMaps::RecordLine(Map == EMap::Ruins ? Survival2Best : Map == EMap::Nothingness ? NothingnessBest : SurvivalBest);
	}
	Record.RemoveFromStart(TEXT("RECORD: "));
	return (bTwoPlayers ? TEXT("2 PLAYERS: ") : TEXT("1 PLAYER: ")) + Record;
}

void ALakeGameMode::SetRecordsForShots()
{
	SurvivalBest = 142;
	NothingnessBest = 1284;
	Survival2Best = 96;
	GrandBest = { 123450, 912, 6 };
	BigCastleBest = { 14, 83 };
	CastleBestWave = 27;
	MultiCastleBest = 4;
	MultiBest = 2310;
	for (int32 i = 0; i <= int32(MultiRules::EMap::Nothingness); ++i)
	{
		MultiMapKills.Add(MultiRules::Get(MultiRules::EMap(i)).Option, i == 1 ? 0 : 2310 / (i + 1));
	}
	LabyrinthBestTimes = { 225.48, 0.0, 3671.2 };
	LabyrinthTimesForTwo = { { LabyrinthRules::MazeOf(1), 198.07 }, { LabyrinthRules::MazeOf(2), 754.3 } };
	LabyrinthHighestReached = 5;
}
