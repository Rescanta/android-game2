// The labyrinth's enemies (rules: LabyrinthFoes): when they come, where they appear, and those who have lost the player.

#include "Game/LakeGameMode.h"

#include "Audio/GameAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Game/LakeGameState.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

namespace
{
	FVector LabyrinthFeet(const ACharacter& C)
	{
		return C.GetActorLocation() - FVector(0, 0, C.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}
}

bool ALakeGameMode::PlayerSeesBody(const UWorld& World, const AFPSCharacter& Player, const AActor* Body, const FVector& Feet, float Radius, float HalfHeight)
{
	const FVector Eyes = Player.GetPawnViewLocation();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, (Feet - Eyes).GetSafeNormal2D()) * Radius;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LabyrinthSpot), false, &Player);
	Params.AddIgnoredActor(Body);
	for (const float Up : { 0.1f, 1.f, 1.9f })
	{
		for (const float Across : { -1.f, 0.f, 1.f })
		{
			FHitResult Hit;
			if (!World.LineTraceSingleByObjectType(Hit, Eyes, Feet + FVector(0, 0, HalfHeight * Up) + Side * Across, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
			{
				return true;
			}
		}
	}
	return false;
}

void ALakeGameMode::BeginLabyrinthFoes(AFPSCharacter& Player)
{
	LabyrinthFoeRun = LabyrinthFoes::FRun();
	LabyrinthFoeWait = 0.f;
	LabyrinthTracks.Reset();
	LabyrinthNews.Reset();
	LabyrinthNewsLeft = 0.f;
	if (bMulti)
	{
		return; // (MultiRules::LabyrinthArsenal, AFPSCharacter::BeginPlay)
	}
	Player.GetArsenalMutable() = LabyrinthFoes::StartingArsenal();
	Player.GiveGrenades(LabyrinthFoes::RollGrenades(Rng));
}

int32 ALakeGameMode::GetLabyrinthFoesLeft() const
{
	return LabyrinthFoeRun.ToCome() + GetAliveEnemies();
}

const AEnemyCreature* ALakeGameMode::GetLabyrinthBrute() const
{
	for (const AEnemyBase* E : Enemies)
	{
		const AEnemyCreature* C = Cast<AEnemyCreature>(E);
		if (bLabyrinth && IsValid(C) && !C->IsDead() && !C->IsWaitingToSee() && C->GetLabyrinthFoe() == LabyrinthFoes::EFoe::Axe)
		{
			return C;
		}
	}
	return nullptr;
}

void ALakeGameMode::SayLabyrinthNews(const FString& Text, bool bGood, float Seconds)
{
	LabyrinthNews = Text;
	bLabyrinthNewsGood = bGood;
	LabyrinthNewsLeft = Seconds;
	UE_LOG(LogTemp, Log, TEXT("Labyrinth, %.0f s: %s"), LabyrinthFoeRun.Seconds, *Text);
}

bool ALakeGameMode::FindLabyrinthSpot(const ALakeWorld& Lake, const TArray<AFPSCharacter*>& Players, float Radius, float HalfHeight, bool bFly, const AActor* Ignore, FVector& OutFeet)
{
	const FLabyrinthNav& Nav = Lake.GetLabyrinthNav();
	if (Players.Num() == 0)
	{
		return false;
	}
	const FVector PlayerFeet = LabyrinthFeet(*Players[Players.Num() > 1 ? Rng.RandRange(0, Players.Num() - 1) : 0]); // (round one of two)
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LabyrinthSpotRoom), false, Ignore);
	const TPair<int32, int32> Ranges[] = { { LabyrinthFoes::SpawnMinSteps, LabyrinthFoes::SpawnMaxSteps }, { 3, 60 } };
	for (const TPair<int32, int32>& Range : Ranges)
	{
		TArray<int32> Cells = Nav.CellsAround(Lake.ToMetres(PlayerFeet), Range.Key, Range.Value, bFly);
		for (int32 Try = 0; Try < 24 && Cells.Num() > 0; ++Try)
		{
			const int32 Pick = Rng.RandRange(0, Cells.Num() - 1);
			const FVector Feet = Lake.GetActorLocation() + Nav.CellFloor(Cells[Pick]) * 100.f;
			Cells.RemoveAtSwap(Pick);
			if (Players.ContainsByPredicate([&](const AFPSCharacter* P)
				{ return FVector::Dist(Feet, LabyrinthFeet(*P)) < LabyrinthFoes::SpawnMinMetres * 100.f || PlayerSeesBody(*GetWorld(), *P, Ignore, Feet, Radius, HalfHeight); }))
			{
				continue;
			}
			if (!GetWorld()->OverlapBlockingTestByChannel(Feet + FVector(0, 0, HalfHeight + 8.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Params))
			{
				OutFeet = Feet;
				return true;
			}
		}
	}
	return false;
}

AEnemyCreature* ALakeGameMode::PlaceLabyrinthFoe(LabyrinthFoes::EFoe Foe, const FVector& Feet, float Yaw, int32 Number)
{
	const FRotator Facing(0.f, Yaw, 0.f);
	AEnemyCreature* C = GetWorld()->SpawnActorDeferred<AEnemyCreature>(AEnemyCreature::StaticClass(), FTransform(Facing, Feet), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!C)
	{
		return nullptr;
	}
	C->MakeLabyrinthFoe(Foe, Number);
	C->bCountsForLevel = true;
	const float Up = C->GetKind() == EEnemyKind::Flyer ? FLabyrinthNav::FlyHeightM * 100.f : C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f;
	C->FinishSpawning(FTransform(Facing, Feet + FVector(0, 0, Up)));
	Enemies.Add(C);
	LabyrinthTracks.AddDefaulted_GetRef().Foe = C;
	return C;
}

void ALakeGameMode::TickLabyrinthFoes(const ALakeWorld& Lake, const TArray<AFPSCharacter*>& Players, float DeltaSeconds)
{
	using namespace LabyrinthFoes;
	if (LabyrinthNewsLeft > 0.f && (LabyrinthNewsLeft -= DeltaSeconds) <= 0.f)
	{
		LabyrinthNews.Reset();
	}
	AGameAudio* Audio = AGameAudio::Get(GetWorld());

	// The clock: who comes now.
	EFoe NewKind = EFoe::Count;
	int32 AfterPlayer = 0;
	for (const FLabyrinthTrack& T : LabyrinthTracks)
	{
		AfterPlayer += T.Foe.IsValid() && !T.Foe->IsDead() && !T.Foe->IsWaitingToSee();
	}
	if (LabyrinthFoeRun.Tick(DeltaSeconds, AfterPlayer, &NewKind))
	{
		SayLabyrinthNews(ComingText(NewKind), false, 5.f);
		if (NewKind != EFoe::Spear && Players.Num() > 0)
		{
			// Heard through the walls, from somewhere in the maze.
			const FVector From = Players[0]->GetActorLocation() + FVector(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * 1500.f;
			const float Loud = NewKind == EFoe::Axe ? 1.4f : 1.f;
			if (Audio)
			{
				Audio->PlayRoar(From, Loud);
			}
			ALakeGameState::Share(GetWorld(), ENetEvent::Roar, From, Loud);
		}
	}
	LabyrinthFoeWait -= DeltaSeconds;
	if (LabyrinthFoeRun.Queue.Num() > 0 && LabyrinthFoeWait <= 0.f)
	{
		const EFoe Foe = LabyrinthFoeRun.Queue[0];
		const bool bFly = Foe == EFoe::Flyer || Foe == EFoe::Fire;
		const float Scale = Foe == EFoe::Giant ? GiantMetres / 1.8f : 1.f;
		const float Radius = Foe == EFoe::Axe ? AEnemyCreature::StoopCapsuleRadius : bFly ? 60.f : 40.f * Scale;
		const float Half = Foe == EFoe::Axe ? AEnemyCreature::StoopCapsuleHalfHeight : 90.f * Scale;
		FVector Feet;
		LabyrinthFoeWait = BetweenSeconds;
		if (FindLabyrinthSpot(Lake, Players, Radius, Half, bFly, nullptr, Feet))
		{
			if (AEnemyCreature* C = PlaceLabyrinthFoe(Foe, Feet, Rng.FRandRange(-180.f, 180.f), LabyrinthFoeNumber++))
			{
				C->WaitToSee();
				LabyrinthFoeRun.Queue.RemoveAt(0);
			}
		}
	}

	// Lost the player (no way there, far behind, or held up by something): gives up, until the player comes in sight again.
	const FLabyrinthNav& Nav = Lake.GetLabyrinthNav();
	LabyrinthTracks.RemoveAll([](const FLabyrinthTrack& T) { return !T.Foe.IsValid() || T.Foe->IsDead(); });
	int32 Alive[NumFoes] = {};
	for (FLabyrinthTrack& T : LabyrinthTracks)
	{
		AEnemyCreature& C = *T.Foe;
		++Alive[int32(C.GetLabyrinthFoe())];
		if (C.IsWaitingToSee())
		{
			T.Lost = T.InCell = 0.f;
			continue;
		}
		const int32 Cell = Nav.CellOf(Lake.ToMetres(LabyrinthFeet(C)));
		T.InCell = Cell == T.Cell ? T.InCell + DeltaSeconds : 0.f;
		T.Cell = Cell;
		const int32 Steps = C.GetMazeSteps();
		T.Lost = !C.CanSeeTarget() && (Steps < 0 || Steps > LostSteps) ? T.Lost + DeltaSeconds : 0.f;
		if (T.Lost > LostSeconds || (T.InCell > StuckSeconds && !C.CanSeeTarget()))
		{
			C.WaitToSee();
		}
	}

	// All of a kind dead: the guns are full again and some health comes back.
	const EFoe Beaten = LabyrinthFoeRun.TakeBeaten(Alive);
	if (Beaten != EFoe::Count)
	{
		const bool bAll = LabyrinthFoeRun.IsAllBeaten();
		SayLabyrinthNews(bAll ? FString(AllBeatenText) : BeatenText(Beaten), true, bAll ? 8.f : 5.f);
		for (AFPSCharacter* Player : Players)
		{
			if (bMulti)
			{
				Player->NewLevelRefill(); // (on the phone it belongs to; the grenades too)
			}
			else
			{
				Player->RefillWeapons();
			}
			Player->Heal(Player->GetMaxHealth() * HealShare);
		}
		ALakeGameState::Share(GetWorld(), bAll ? ENetEvent::Victory : ENetEvent::KindBeaten, FVector::ZeroVector);
		if (Audio)
		{
			bAll ? Audio->PlayVictory() : Audio->PlayShop(AGameAudio::EShopSound::Upgrade);
		}
	}
}
