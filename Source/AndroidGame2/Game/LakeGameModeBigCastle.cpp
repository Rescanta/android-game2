#include "Game/LakeGameMode.h"

#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "Engine/World.h"
#include "Game/BigCastleRules.h"
#include "Game/LakeSave.h"
#include "Kismet/GameplayStatics.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

// SURVIVAL -> BIG CASTLE: waves in its halls (BigCastleRules), put into the castle.

DEFINE_LOG_CATEGORY_STATIC(LogBigCastle, Log, All);

namespace BigCastleModeLocal
{
	FVector FeetOf(const ALakeWorld& Lake, const ACharacter& Who)
	{
		return Lake.ToMetres(Who.GetActorLocation() - FVector(0, 0, Who.GetSimpleCollisionHalfHeight()));
	}
}

void ALakeGameMode::SpawnBigCastleWave(int32 Wave)
{
	using namespace BigCastleRules;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	BigCastleTracks.Reset();
	if (!Lake || !Player)
	{
		return;
	}
	const BigCastleRules::FWave What = BigCastleRules::Wave(Wave);
	const FVector Origin = Lake->GetActorLocation();
	const TArray<FVector> Spots = Lake->GetBigCastleNav().SpawnPoints({ BigCastleModeLocal::FeetOf(*Lake, *Player) }, What.Total(), Rng, SpawnMinStraight, SpawnMinWalk, SpawnMaxWalk,
		[&](const FVector& Feet) { return !PlayerSeesBody(*GetWorld(), *Player, nullptr, Origin + Feet * 100.f, 45.f, 95.f); });
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const FVector Feet = Origin + Spots[i] * 100.f;
		const FRotator Facing = (Player->GetActorLocation() - Feet).GetSafeNormal2D().Rotation();
		AEnemyCreature* Creature = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Creature)
		{
			continue;
		}
		Creature->SetKind(i < What.Spears ? EEnemyKind::Spear : EEnemyKind::Archer);
		Creature->MakeBigCastle(Wave);
		Creature->bCountsForLevel = true;
		Creature->FinishSpawning(FTransform(Facing, Feet + FVector(0, 0, Creature->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f)));
		Enemies.Add(Creature);
		BigCastleTracks.Add({ Creature, Creature->GetActorLocation(), 0.f });
	}
	UE_LOG(LogBigCastle, Log, TEXT("Wave %d: %d with spears, %d with bows"), Wave, What.Spears, What.Archers);
}

void ALakeGameMode::TickBigCastle(float DeltaSeconds)
{
	if (GetAliveEnemies() == 0)
	{
		// All dead: a moment later the shop.
		AllKilledTime = AllKilledTime < 0.f ? 0.f : AllKilledTime + DeltaSeconds;
		if (AllKilledTime >= BigCastleRules::WaveClearDelay)
		{
			EndDay();
		}
		return;
	}
	AllKilledTime = -1.f;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Lake || !Player || Player->IsDead())
	{
		return;
	}
	BigCastleTracks.RemoveAll([](const FBigCastleTrack& T) { return !T.Foe.IsValid() || T.Foe->IsDead(); });
	for (FBigCastleTrack& T : BigCastleTracks)
	{
		AEnemyBase& E = *T.Foe;
		if (E.CanSeeTarget() || FVector::Dist(E.GetActorLocation(), T.At) > 150.f)
		{
			T.At = E.GetActorLocation();
			T.Still = 0.f;
			continue;
		}
		T.Still += DeltaSeconds;
		const float Half = E.GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Radius = E.GetCapsuleComponent()->GetScaledCapsuleRadius();
		const FVector Origin = Lake->GetActorLocation();
		auto IsHidden = [&](const FVector& Feet) { return !PlayerSeesBody(*GetWorld(), *Player, &E, Origin + Feet * 100.f, Radius, Half); };
		if (T.Still < BigCastleRules::StuckSeconds || !IsHidden(BigCastleModeLocal::FeetOf(*Lake, E)))
		{
			continue;
		}
		T.Still = 0.f;
		const TArray<FVector> Spot = Lake->GetBigCastleNav().SpawnPoints({ BigCastleModeLocal::FeetOf(*Lake, *Player) }, 1, Rng, BigCastleRules::SpawnMinStraight,
			BigCastleRules::SpawnMinWalk, BigCastleRules::SpawnMaxWalk, IsHidden);
		if (Spot.Num() > 0 && IsHidden(Spot[0]))
		{
			UE_LOG(LogBigCastle, Log, TEXT("%s was stuck at %s (%.0f m to go): appears somewhere else"), *E.GetName(), *BigCastleModeLocal::FeetOf(*Lake, E).ToCompactString(), E.GetWayMetres());
			E.SetActorLocation(Origin + Spot[0] * 100.f + FVector(0, 0, Half + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
			E.OnTeleported();
			T.At = E.GetActorLocation();
		}
		break; // (one a frame)
	}
}

void ALakeGameMode::OfferBigCastleRecord()
{
	if (!BigCastleBest.Offer(DayClock.Day, Kills))
	{
		return;
	}
	bNewHighscore = true;
	if (ULakeSaveGame* Saves = ULakeSaveGame::LoadOrCreate())
	{
		Saves->BestBigCastleWave = BigCastleBest.Wave;
		Saves->BestBigCastleKills = BigCastleBest.Kills;
		Saves->Write();
	}
	UE_LOG(LogBigCastle, Log, TEXT("New record: wave %d, %d kills"), BigCastleBest.Wave, BigCastleBest.Kills);
}
