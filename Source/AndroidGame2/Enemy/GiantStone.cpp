#include "Enemy/GiantStone.h"
#include "Game/GameSettings.h"

#include "Game/Cover.h"
#include "Player/Landmine.h"
#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Audio/GameAudio.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Barrel.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "World/LakeWorld.h"
#include "Enemy/EnemyBase.h"
#include "Player/SpecialItems.h"

AGiantStone::AGiantStone()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stone"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetMobility(EComponentMobility::Movable);
	RootComponent = Mesh;
}

void AGiantStone::Launch(UStaticMesh* InMesh, UMaterialInterface* Material, const FTransform& From, const FVector& InVelocity, AActor* InThrower, float InDamage, bool bInCrumbles)
{
	Mesh->SetStaticMesh(InMesh);
	if (Material)
	{
		Mesh->SetMaterial(0, Material);
	}
	SetActorTransform(From);
	Thrower = InThrower;
	Velocity = InVelocity;
	Damage = InDamage;
	bCrumbles = bInCrumbles;
	const FVector Sc = From.GetScale3D();
	Radius = InMesh ? 0.42f * InMesh->GetBoundingBox().GetSize().GetMax() * FMath::Max(Sc.X, Sc.Y) : 50.f;
	Spin = FRotator(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-200.f, 200.f));
	bFlying = true;
}

void AGiantStone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bFlying)
	{
		return;
	}
	Age += DeltaSeconds;
	const FVector From = GetActorLocation();
	Velocity.Z -= 980.f * DeltaSeconds;
	FVector To = From + Velocity * DeltaSeconds;

	// What it strikes this frame: nobody behind that is hurt.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GiantStone), false, this);
	if (Thrower.IsValid() && Age < 0.4f)
	{
		Params.AddIgnoredActor(Thrower.Get());
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	const bool bStruck = GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Radius * 0.6f), Params);
	if (bStruck)
	{
		To = Hit.Location;
	}

	const bool bPicture = GetNetMode() == NM_Client; // (multiplayer: the host's one does the hurting)
	if (!bPicture)
	{
		ABarrel::StrikeAlong(GetWorld(), From, To, Radius * 0.8f);
	}
	// The player (or an ally) in the way: hurt once, the stone drops off them.
	if (!bHasHurt && !bPicture)
	{
		TArray<APawn*> Victims;
		const AEnemyBase* By = Cast<AEnemyBase>(Thrower.Get());
		const bool bConfused = By && By->IsConfused();
		for (TActorIterator<AFPSCharacter> It(GetWorld()); It; ++It)
		{
			Victims.Add(*It);
		}
		if (AAllyFighter* Ally = AAllyFighter::Find(GetWorld()))
		{
			Victims.Add(Ally);
		}
		if (AAllyGunner* Gunner = AAllyGunner::Find(GetWorld()))
		{
			Victims.Add(Gunner);
		}
		if (bConfused)
		{
			Victims.Reset(); // a confused giant's stone only hurts the other enemies...
		}
		for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
		{
			if (*It != By && !It->IsDead() && It->IsConfused() != bConfused)
			{
				Victims.Add(*It); // ...and theirs hurt it
			}
		}
		for (APawn* V : Victims)
		{
			const UCapsuleComponent* Cap = V ? V->FindComponentByClass<UCapsuleComponent>() : nullptr;
			if (!Cap)
			{
				continue;
			}
			const FVector C = V->GetActorLocation();
			const float Half = Cap->GetScaledCapsuleHalfHeight();
			// Closest point of this frame's path to the capsule's axis segment.
			const FVector P = FMath::ClosestPointOnSegment(C, From, To);
			const FVector Axis = FMath::ClosestPointOnSegment(P, C - FVector(0, 0, Half), C + FVector(0, 0, Half));
			const FVector Body(Axis.X, Axis.Y, FMath::Max(Axis.Z, C.Z - Half + 30.f)); // (not the ground at their feet)
			if (FVector::Dist(P, Axis) <= Radius + Cap->GetScaledCapsuleRadius() && !Cover::IsBlocked(GetWorld(), P, Body, this))
			{
				bHasHurt = true;
				UGameplayStatics::ApplyDamage(V, FMath::Max(1.f, Damage * (bConfused ? ConfusionRules::DamageFactor : 1.f) * FGameSettings::Get().DifficultyScale()), nullptr, Thrower.IsValid() ? Thrower.Get() : this, UDamageType::StaticClass());
				Velocity = FVector(Velocity.X * -0.15f, Velocity.Y * -0.15f, FMath::Min(Velocity.Z, 0.f));
				break;
			}
		}
	}

	if (bStruck || Age > 6.f)
	{
		Land(To);
		return;
	}
	SetActorLocation(To);
	AddActorWorldRotation(Spin * DeltaSeconds);
}

void AGiantStone::Land(const FVector& Where)
{
	bFlying = false;
	SetActorTickEnabled(false);
	// Sit on the ground under where it struck, upright again with a random turn.
	FVector Rest = Where;
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		const float Ground = Lake->GetFloorZ(Where);
		Rest.Z = bCrumbles ? Where.Z : Ground - 8.f; // (dust where it struck, also up on a wall)
	}
	SetActorLocationAndRotation(Rest, FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
	if (GetNetMode() != NM_Client)
	{
		ALandmine::ShotAlong(GetWorld(), Rest, Rest, Radius);
	}
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FImpactInfo Dust;
		Dust.Kind = EImpactKind::Dust;
		Dust.Point = Rest + FVector(0, 0, 20.f);
		Dust.Color = FLinearColor(0.55f, 0.48f, 0.38f);
		Dust.Scale = 4.f;
		Fx->SpawnImpact(Dust);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayWallRise(Rest);
	}
	if (bCrumbles)
	{
		Destroy();
		return;
	}
	// Solid again, and up for grabs.
	if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		UBoxComponent* Box = ALakeWorld::MakeStoneCollider(this, Mesh, Mesh->GetStaticMesh(), GetActorTransform(), true);
		Lake->AddBigStone(Mesh, Box, Radius);
	}
}
