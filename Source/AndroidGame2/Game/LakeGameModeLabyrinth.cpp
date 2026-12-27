// The labyrinth's enemies (rules: LabyrinthFoes): when they come, where they appear, and those the player has left behind.

#include "Game/LakeGameMode.h"

#include "Audio/GameAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Enemy/EnemyCreature.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

namespace
{
	FVector LabyrinthFeet(const ACharacter& C)
	{
		return C.GetActorLocation() - FVector(0, 0, C.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}

	/** Can the player see anything of a body standing there? */
	bool SeesLabyrinthBody(const UWorld& World, const AFPSCharacter& Player, const AActor* Body, const FVector& Feet, float Radius, float HalfHeight)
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
}

void ALakeGameMode::BeginLabyrinthFoes(AFPSCharacter& Player)
{
	LabyrinthFoeRun = LabyrinthFoes::FRun();
	LabyrinthFoeWait = 0.f;
	LabyrinthTracks.Reset();
	LabyrinthNews.Reset();
	LabyrinthNewsLeft = 0.f;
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
		if (bLabyrinth && IsValid(C) && !C->IsDead() && C->GetLabyrinthFoe() == LabyrinthFoes::EFoe::Axe)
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

bool ALakeGameMode::FindLabyrinthSpot(const ALakeWorld& Lake, const AFPSCharacter& Player, float Radius, float HalfHeight, bool bFly, const AActor* Ignore, FVector& OutFeet)
{
	const FLabyrinthNav& Nav = Lake.GetLabyrinthNav();
	const FVector PlayerFeet = LabyrinthFeet(Player);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LabyrinthSpotRoom), false, Ignore);
	const TPair<int32, int32> Ranges[] = { { LabyrinthFoes::SpawnMinSteps, LabyrinthFoes::SpawnMaxSteps }, { 3, 30 } };
	for (const TPair<int32, int32>& Range : Ranges)
	{
		TArray<int32> Cells = Nav.CellsAround(Lake.ToMetres(PlayerFeet), Range.Key, Range.Value, bFly);
		for (int32 Try = 0; Try < 24 && Cells.Num() > 0; ++Try)
		{
			const int32 Pick = Rng.RandRange(0, Cells.Num() - 1);
			const FVector Feet = Lake.GetActorLocation() + Nav.CellFloor(Cells[Pick]) * 100.f;
			Cells.RemoveAtSwap(Pick);
			if (FVector::Dist(Feet, PlayerFeet) < LabyrinthFoes::SpawnMinMetres * 100.f || SeesLabyrinthBody(*GetWorld(), Player, Ignore, Feet, Radius, HalfHeight))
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

void ALakeGameMode::TickLabyrinthFoes(const ALakeWorld& Lake, AFPSCharacter& Player, float DeltaSeconds)
{
	using namespace LabyrinthFoes;
	if (LabyrinthNewsLeft > 0.f && (LabyrinthNewsLeft -= DeltaSeconds) <= 0.f)
	{
		LabyrinthNews.Reset();
	}
	AGameAudio* Audio = AGameAudio::Get(GetWorld());

	// The clock: who comes now.
	EFoe NewKind = EFoe::Count;
	if (LabyrinthFoeRun.Tick(DeltaSeconds, GetAliveEnemies(), &NewKind))
	{
		SayLabyrinthNews(ComingText(NewKind), false, 5.f);
		if (Audio && NewKind != EFoe::Spear)
		{
			// Heard through the walls, from somewhere in the maze.
			Audio->PlayRoar(Player.GetActorLocation() + FVector(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), 0.f).GetSafeNormal() * 1500.f, NewKind == EFoe::Axe ? 1.4f : 1.f);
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
		if (FindLabyrinthSpot(Lake, Player, Radius, Half, bFly, nullptr, Feet))
		{
			const float Yaw = (Player.GetActorLocation() - Feet).GetSafeNormal2D().Rotation().Yaw;
			if (PlaceLabyrinthFoe(Foe, Feet, Yaw, LabyrinthFoeNumber++))
			{
				LabyrinthFoeRun.Queue.RemoveAt(0);
			}
		}
	}

	// Left behind (no way to the player, far away, or held up by something) and out of sight: comes round from closer by.
	const FLabyrinthNav& Nav = Lake.GetLabyrinthNav();
	LabyrinthTracks.RemoveAll([](const FLabyrinthTrack& T) { return !T.Foe.IsValid() || T.Foe->IsDead(); });
	int32 Alive[NumFoes] = {};
	for (FLabyrinthTrack& T : LabyrinthTracks)
	{
		AEnemyCreature& C = *T.Foe;
		++Alive[int32(C.GetLabyrinthFoe())];
		const FVector Feet = LabyrinthFeet(C);
		const int32 Cell = Nav.CellOf(Lake.ToMetres(Feet));
		T.InCell = Cell == T.Cell ? T.InCell + DeltaSeconds : 0.f;
		T.Cell = Cell;
		const int32 Steps = C.GetMazeSteps();
		const bool bHeldUp = T.InCell > StuckSeconds && !C.CanSeeTarget();
		T.Lost = Steps < 0 || Steps > LostSteps || bHeldUp ? T.Lost + DeltaSeconds : 0.f;
		if (T.Lost < (bHeldUp ? 0.5f : LostSeconds))
		{
			continue;
		}
		T.Lost -= 1.f; // (not again before a second has passed)
		const float Radius = C.GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = C.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const bool bFly = C.GetKind() == EEnemyKind::Flyer;
		FVector To;
		if (!SeesLabyrinthBody(*GetWorld(), Player, &C, Feet, Radius, Half) && FindLabyrinthSpot(Lake, Player, Radius, Half, bFly, &C, To))
		{
			C.GetCharacterMovement()->StopMovementImmediately();
			C.SetActorLocation(To + FVector(0, 0, bFly ? FLabyrinthNav::FlyHeightM * 100.f : Half + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
			C.OnTeleported();
			T.Lost = T.InCell = 0.f;
			UE_LOG(LogTemp, Log, TEXT("Labyrinth: %s (left behind, %d cells away) comes round from closer by"), *C.GetName(), Steps);
		}
	}

	// All of a kind dead: the guns are full again and some health comes back.
	const EFoe Beaten = LabyrinthFoeRun.TakeBeaten(Alive);
	if (Beaten != EFoe::Count)
	{
		const bool bAll = LabyrinthFoeRun.IsAllBeaten();
		SayLabyrinthNews(bAll ? FString(AllBeatenText) : BeatenText(Beaten), true, bAll ? 8.f : 5.f);
		Player.RefillWeapons();
		Player.Heal(Player.GetMaxHealth() * HealShare);
		if (Audio)
		{
			bAll ? Audio->PlayVictory() : Audio->PlayShop(AGameAudio::EShopSound::Upgrade);
		}
	}
}
