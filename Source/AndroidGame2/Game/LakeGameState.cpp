#include "Game/LakeGameState.h"

#include "Audio/GameAudio.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/GiantStone.h"
#include "Enemy/SpearProjectile.h"
#include "Engine/World.h"
#include "Game/CastleSurvivalRules.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "World/LakeWorld.h"

ALakeGameState::ALakeGameState()
{
	// (The engine sends a game state only now and then; here a door or a blow must be seen at once.)
	SetNetUpdateFrequency(30.f);
	SetMinNetUpdateFrequency(10.f);
}

void ALakeGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALakeGameState, bMulti);
	DOREPLIFETIME(ALakeGameState, bWaiting);
	DOREPLIFETIME(ALakeGameState, bGameOver);
	DOREPLIFETIME(ALakeGameState, bVictory);
	DOREPLIFETIME(ALakeGameState, bWaveCleared);
	DOREPLIFETIME(ALakeGameState, Level);
	DOREPLIFETIME(ALakeGameState, Kills);
	DOREPLIFETIME(ALakeGameState, BestKills);
	DOREPLIFETIME(ALakeGameState, Players);
	DOREPLIFETIME(ALakeGameState, Board);
	DOREPLIFETIME(ALakeGameState, Boss);
	DOREPLIFETIME(ALakeGameState, bCastleGateBroken);
	DOREPLIFETIME(ALakeGameState, CastleWave);
	DOREPLIFETIME(ALakeGameState, ReturnIn);
	DOREPLIFETIME(ALakeGameState, LabyrinthKeys);
	DOREPLIFETIME(ALakeGameState, LabyrinthOpen);
	DOREPLIFETIME(ALakeGameState, EscapeSeconds);
}

const ALakeGameState* ALakeGameState::Get(const UWorld* World)
{
	return World ? World->GetGameState<ALakeGameState>() : nullptr;
}

ALakeGameState* ALakeGameState::HostOf(UWorld* World)
{
	ALakeGameState* GS = World && World->GetNetMode() == NM_ListenServer ? World->GetGameState<ALakeGameState>() : nullptr;
	return GS && GS->bMulti ? GS : nullptr;
}

void ALakeGameState::Share(UWorld* World, ENetEvent Event, const FVector& Where, float Amount)
{
	if (ALakeGameState* GS = HostOf(World))
	{
		GS->MulticastEvent(Event, Where, Amount);
	}
}

void ALakeGameState::ShareMissile(UWorld* World, AActor* Thrower, ENetMissile Kind, const FVector& From, const FVector& Velocity, float Scale)
{
	if (ALakeGameState* GS = HostOf(World))
	{
		GS->MulticastMissile(Thrower, Kind, From, Velocity, Scale);
	}
}

void ALakeGameState::ShareTree(UWorld* World, int32 Tree, const FVector& Dir)
{
	if (ALakeGameState* GS = HostOf(World))
	{
		GS->MulticastTree(Tree, Dir);
	}
}

void ALakeGameState::ShareAllyShot(UWorld* World, uint8 Weapon, const FVector& From, const TArray<FVector_NetQuantize>& Ends)
{
	if (ALakeGameState* GS = HostOf(World))
	{
		GS->MulticastAllyShot(Weapon, From, Ends);
	}
}

void ALakeGameState::MulticastEvent_Implementation(ENetEvent Event, FVector_NetQuantize Where, float Amount)
{
	if (!IsJoinedCopy())
	{
		return; // the host has it already
	}
	UWorld* World = GetWorld();
	AGameAudio* Audio = AGameAudio::Get(World);
	AShotEffects* Fx = AShotEffects::Get(World);
	ALakeWorld* Lake = ALakeWorld::Find(World);
	auto Burst = [&](EImpactKind Kind, const FLinearColor& Color, float Scale)
	{
		if (Fx)
		{
			FImpactInfo Info;
			Info.Kind = Kind;
			Info.Point = Where;
			Info.Color = Color;
			Info.Scale = Scale;
			Fx->SpawnImpact(Info);
		}
	};
	auto Shake = [&](float Strength, float RangeM)
	{
		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Player = PC ? PC->GetPawn() : nullptr;
		const float D = Player ? FVector::Dist(Player->GetActorLocation(), Where) / 100.f : RangeM;
		if (D < RangeM)
		{
			AFPSCharacter::ShakeViews(World, Where, Strength * (1.f - 0.6f * D / RangeM));
		}
	};
	namespace C = CastleSurvivalRules;
	const FLinearColor Dirt(0.32f, 0.21f, 0.11f);
	switch (Event)
	{
	case ENetEvent::AxeChop:
	case ENetEvent::AxeLand:
	{
		const bool bLand = Event == ENetEvent::AxeLand;
		Burst(EImpactKind::Dirt, Dirt, bLand ? 2.5f : 2.f);
		if (Audio) { Audio->PlayWallRise(Where); }
		Shake(bLand ? C::BossBrute::LandShake : C::BossBrute::ChopShake, bLand ? 40.f : 25.f);
		break;
	}
	case ENetEvent::Roar:
		if (Audio) { Audio->PlayRoar(Where, Amount); }
		break;
	case ENetEvent::GateRoar:
		if (Audio) { Audio->PlayGateRoar(Where, Amount > 1.5f ? 3.2f : 2.4f); }
		AFPSCharacter::ShakeViews(World, Where, C::GateRoarShake * Amount);
		break;
	case ENetEvent::GateSlam:
		if (Audio) { Audio->PlayGateSlam(Where); }
		Burst(EImpactKind::Dust, FLinearColor(0.35f, 0.24f, 0.15f), 0.9f);
		AFPSCharacter::ShakeViews(World, Where, C::GateBlowShake);
		break;
	case ENetEvent::GateBurst:
		if (Lake) { Lake->BreakCastleGate(); }
		break;
	case ENetEvent::StoneOut:
		Burst(EImpactKind::Dust, FLinearColor(0.45f, 0.36f, 0.26f), 4.f);
		if (Audio) { Audio->PlayWallRise(Where); }
		break;
	case ENetEvent::KeyTaken:
	case ENetEvent::KindBeaten:
		if (Audio) { Audio->PlayShop(AGameAudio::EShopSound::Upgrade); }
		break;
	case ENetEvent::DoorOpened:
		if (Audio) { Audio->PlayWallRise(Where); }
		break;
	case ENetEvent::GateClick:
		if (Audio) { Audio->PlayImpact(SoundSynth::EImpactSound::Wall, Where); }
		break;
	case ENetEvent::Victory:
		if (Audio) { Audio->PlayVictory(); }
		break;
	case ENetEvent::RestoreTrees:
		if (Lake) { Lake->RestoreTrees(); }
		break;
	}
}

void ALakeGameState::MulticastMissile_Implementation(AActor* Thrower, ENetMissile Kind, FVector_NetQuantize From, FVector_NetQuantize Velocity, float Scale)
{
	if (!IsJoinedCopy())
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (Kind == ENetMissile::Stone)
	{
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		UStaticMesh* Rock = Lake ? Lake->GetRandomRockMesh() : nullptr;
		if (AGiantStone* Stone = Rock ? GetWorld()->SpawnActor<AGiantStone>(AGiantStone::StaticClass(), From, FRotator::ZeroRotator, Params) : nullptr)
		{
			Stone->Launch(Rock, Lake->GetRockMaterial(), FTransform(FRotator::ZeroRotator, From, FVector(Scale)), Velocity, Thrower, 0.f, true);
		}
		return;
	}
	if (ASpearProjectile* Spear = GetWorld()->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), From, FVector(Velocity).Rotation(), Params))
	{
		if (Kind == ENetMissile::Arrow)
		{
			if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
			{
				Audio->PlayBowShot(From);
			}
		}
		Spear->Launch(Velocity, Thrower, Kind == ENetMissile::Arrow);
	}
}

void ALakeGameState::MulticastTree_Implementation(int32 Tree, FVector_NetQuantizeNormal Dir)
{
	if (ALakeWorld* Lake = IsJoinedCopy() ? ALakeWorld::Find(GetWorld()) : nullptr)
	{
		Lake->FellTree(Tree, Dir);
	}
}

void ALakeGameState::MulticastAllyShot_Implementation(uint8 Weapon, FVector_NetQuantize From, const TArray<FVector_NetQuantize>& Ends)
{
	if (!IsJoinedCopy())
	{
		return;
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(EWeapon(FMath::Min<uint8>(Weapon, uint8(EWeapon::Count) - 1)), From);
	}
	AShotEffects* Fx = AShotEffects::Get(GetWorld());
	if (!Fx)
	{
		return;
	}
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(AllyShotCopy), true);
	for (const FVector& End : Ends)
	{
		const FVector TraceEnd = End + (End - From).GetSafeNormal() * 30.f;
		const FVector Start = From + (End - From).GetSafeNormal() * 60.f; // (past the shooter himself)
		FHitResult Hit;
		const bool bHit = AEnemyBase::TraceShot(GetWorld(), Hit, Start, TraceEnd, Params);
		FVector FxEnd;
		FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, From, TraceEnd, FxEnd);
		Impact.Scale = Ends.Num() > 1 ? 0.7f : 1.f;
		Fx->FireTracer(From, bHit ? FxEnd : End, Impact);
	}
}
