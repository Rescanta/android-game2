#include "Player/Explosives.h"

#include "Game/Cover.h"
#include "Player/Landmine.h"
#include "Audio/GameAudio.h"
#include "Components/PrimitiveComponent.h"
#include "Enemy/EnemyBase.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Barrel.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "Player/SpecialItems.h"
#include "Player/WallBlock.h"
#include "Player/WeaponModels.h"
#include "World/LakeWorld.h"

FVector ExplosiveRules::LaunchVelocity(EWeapon Kind, const FVector& Aim)
{
	const FWeaponSpec& S = FWeaponSpec::Get(Kind);
	const FVector Dir = Aim.GetSafeNormal();
	if (!S.IsThrown())
	{
		return Dir * S.ProjectileSpeed;
	}
	// Thrown by hand: along the aim plus a little lift, so a level throw lobs forward.
	return Dir * S.ProjectileSpeed + FVector(0, 0, S.ProjectileSpeed * 0.22f);
}

FVector ExplosiveRules::Bounce(const FVector& Velocity, const FVector& N)
{
	const FVector Normal = N.GetSafeNormal();
	const float Into = FVector::DotProduct(Velocity, Normal);
	const FVector Along = Velocity - Into * Normal;
	return Along * BounceKeep - Into * Normal * BounceKeep * 0.6f;
}

FVector ExplosiveRules::Touch(const FVector& Velocity, const FVector& N, float DeltaSeconds)
{
	const FVector Normal = N.GetSafeNormal();
	const float Into = FVector::DotProduct(Velocity, Normal);
	if (Into < -BounceMinSpeed)
	{
		return Bounce(Velocity, Normal);
	}
	const FVector Along = Velocity - FMath::Min(Into, 0.f) * Normal;
	const float Slowed = Friction * Gravity * FMath::Max(0.f, static_cast<float>(Normal.Z)) * DeltaSeconds;
	return Along.GetSafeNormal() * FMath::Max(0.f, static_cast<float>(Along.Size()) - Slowed);
}

float ExplosiveRules::DamageAt(float Damage, float Radius, float Distance)
{
	if (Distance > Radius)
	{
		return 0.f;
	}
	const float T = FMath::Clamp((Distance / FMath::Max(Radius, 1.f) - 0.5f) / 0.5f, 0.f, 1.f);
	return Damage * FMath::Lerp(1.f, 0.4f, T);
}

float ExplosiveRules::SelfDamageAt(float BlastRadius, float Distance)
{
	const float Reach = BlastRadius * SelfRadiusFactor;
	return Distance >= Reach ? 0.f : FMath::Lerp(SelfDamageMax, SelfDamageMin, FMath::Max(0.f, Distance) / Reach);
}

AExplosive::AExplosive()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AExplosive* AExplosive::Launch(UWorld* World, EWeapon Kind, const FVector& From, const FVector& Velocity, float Damage, AActor* Thrower)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AExplosive* E = World->SpawnActor<AExplosive>(AExplosive::StaticClass(), FTransform(Velocity.Rotation(), From), P);
	if (!E)
	{
		return nullptr;
	}
	const FWeaponSpec& S = FWeaponSpec::Get(Kind);
	E->Kind = Kind;
	E->Velocity = Velocity;
	E->Damage = Damage;
	E->Radius = S.BlastRadiusCm;
	E->Fuse = S.FuseSeconds;
	E->Thrower = Thrower;
	E->Spin = FRotator(FMath::FRandRange(-500.f, -300.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-200.f, 200.f));
	E->Build();
	return E;
}

void AExplosive::Build()
{
	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	Model = NewObject<USceneComponent>(this);
	Model->SetupAttachment(GetRootComponent());
	Model->RegisterComponent();
	if (Kind == EWeapon::Rocket)
	{
		WeaponModels::BuildRocket(this, Model, Kit);
		Model->SetRelativeScale3D(FVector(1.6f));
	}
	else
	{
		// The thing itself, as seen in the hand (and as big).
		USceneComponent* Inner = NewObject<USceneComponent>(this);
		Inner->SetupAttachment(Model);
		Inner->SetRelativeLocation(-WeaponModels::MuzzleOffset(Kind) * 0.5f);
		Inner->RegisterComponent();
		WeaponModels::Build(this, Inner, Kind, Kit);
		Model->SetRelativeScale3D(FVector(WeaponModels::DisplayScale));
	}
}

int32 AExplosive::CountC4(const UWorld* World)
{
	int32 N = 0;
	if (World)
	{
		for (TActorIterator<AExplosive> It(World); It; ++It)
		{
			N += It->Kind == EWeapon::C4 && !It->bExploded && It->DetonateDelay < 0.f;
		}
	}
	return N;
}

int32 AExplosive::DetonateAll(UWorld* World)
{
	int32 N = 0;
	if (!World)
	{
		return 0;
	}
	for (TActorIterator<AExplosive> It(World); It; ++It)
	{
		if (It->Kind == EWeapon::C4 && !It->bExploded && It->DetonateDelay < 0.f)
		{
			It->DetonateDelay = 0.05f + 0.09f * N++; // a quick ripple of bangs
		}
	}
	return N;
}

void AExplosive::Blast(UWorld* World, const FVector& Center, float BlastRadius, float BlastDamage, AActor* Causer, AController* Instigator, bool bBarrel)
{
	if (!World)
	{
		return;
	}
	AEnemyBase::AlertAround(World, Center, BlastRadius + AEnemyBase::HurtAlertCm);
	// Every creature whose body (any part with collision: capsule, hitboxes, snake segments) is within the radius.
	// Solid things are cover (Cover::BlastReaches looks from above the charge too: lying on the bumpy ground it "saw" almost
	// nothing and did no damage at all).
	bool bHurt = false;
	for (TActorIterator<AEnemyBase> It(World); It; ++It)
	{
		AEnemyBase* Enemy = *It;
		if (Enemy->IsDead())
		{
			continue;
		}
		float Best = TNumericLimits<float>::Max();
		Enemy->ForEachComponent<UPrimitiveComponent>(false, [&](UPrimitiveComponent* P)
		{
			if (P->IsRegistered() && P->IsCollisionEnabled())
			{
				Best = FMath::Min(Best, FMath::Sqrt(P->Bounds.GetBox().ComputeSquaredDistanceToPoint(Center)));
			}
		});
		if (Best == TNumericLimits<float>::Max())
		{
			Best = FVector::Dist(Enemy->GetActorLocation(), Center);
		}
		const float Amount = bBarrel ? BarrelRules::DamageAt(BlastDamage, BlastRadius, Best) : ExplosiveRules::DamageAt(BlastDamage, BlastRadius, Best);
		if (Amount > 0.f && Cover::BlastReaches(World, Center, Enemy))
		{
			bHurt |= UGameplayStatics::ApplyDamage(Enemy, Amount, Instigator, Causer, UDamageType::StaticClass()) > 0.f;
		}
	}
	ABarrel::BlastNear(World, Center, BlastRadius); // (they go off a moment later, one after another)
	if (AFPSCharacter* Own = Cast<AFPSCharacter>(Causer))
	{
		Own->HurtByOwnBlast(Center, BlastRadius);
	}
	if (bHurt)
	{
		AFPSCharacter* Thrower = Cast<AFPSCharacter>(Causer);
		if (AFPSCharacter* Player = Thrower && Thrower->IsNetworked() ? Thrower : Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
		{
			Player->ShowBlastMarker();
		}
	}
	ALandmine::BlastNear(World, Center, BlastRadius * MineRules::BlastShare);
	BlastEffects(World, Center, BlastRadius, bBarrel);
	if (AFPSCharacter* Thrower = Cast<AFPSCharacter>(Causer); Thrower && Thrower->IsNetworked())
	{
		Thrower->MulticastBlast(Center, BlastRadius);
	}
}

void AExplosive::BlastEffects(UWorld* World, const FVector& Center, float BlastRadius, bool bBarrel)
{
	if (bBarrel)
	{
		AFPSCharacter::ShakeViews(World, Center, 1.f);
	}
	if (AShotEffects* Fx = AShotEffects::Get(World))
	{
		// The fireball stays a sane size; the shrapnel shows how far the blast really reaches.
		if (bBarrel)
		{
			Fx->SpawnBarrelBlast(Center, BlastRadius);
		}
		else
		{
			Fx->SpawnExplosion(Center, FMath::Min(BlastRadius, 900.f));
			Fx->SpawnShrapnel(Center, BlastRadius);
		}
	}
	if (AGameAudio* Audio = AGameAudio::Get(World))
	{
		Audio->PlayExplosion(Center, BlastRadius);
	}
}

void AExplosive::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	if (bPicture)
	{
		Destroy();
		return;
	}
	AActor* By = Thrower.Get();
	APawn* Pawn = Cast<APawn>(By);
	Blast(GetWorld(), GetActorLocation(), Radius, Damage, By ? By : this, Pawn ? Pawn->GetController() : nullptr);
	if (Kind == EWeapon::Rocket)
	{
		AWallBlock::BlastNear(GetWorld(), GetActorLocation(), ExplosiveRules::RocketWallReachCm); // (after the blast: it was cover)
	}
	Destroy();
}

void AExplosive::Rest(const FHitResult& Hit)
{
	bResting = true;
	Velocity = FVector::ZeroVector;
	RestNormal = Hit.ImpactNormal;
	SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 4.f);
	// C4 sticks flat on what it hit, and rides along if that moves (a creature).
	if (Kind == EWeapon::C4)
	{
		SetActorRotation(FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator());
		if (AActor* On = Hit.GetActor(); On && On->IsRootComponentMovable())
		{
			AttachToActor(On, FAttachmentTransformRules::KeepWorldTransform);
			bStuckToActor = true;
		}
	}
	else
	{
		const FRotator R = GetActorRotation();
		SetActorRotation(FRotator(0.f, R.Yaw, 90.f)); // lying on its side
	}
}

bool AExplosive::IsHeld() const
{
	if (bStuckToActor)
	{
		const AActor* On = GetAttachParentActor();
		return IsValid(On) && On->GetActorEnableCollision();
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ExplosiveRest), false, this);
	if (AActor* By = Thrower.Get())
	{
		Params.AddIgnoredActor(By);
	}
	FHitResult Hit;
	const FVector At = GetActorLocation();
	return GetWorld()->SweepSingleByChannel(Hit, At + RestNormal * 6.f, At - RestNormal * 8.f, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(5.f), Params)
		&& (Kind == EWeapon::C4 || !Cast<APawn>(Hit.GetActor()));
}

void AExplosive::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (DetonateDelay >= 0.f)
	{
		DetonateDelay -= DeltaSeconds;
		if (DetonateDelay < 0.f)
		{
			Explode();
		}
		return;
	}
	if (Fuse > 0.f)
	{
		Fuse -= DeltaSeconds;
		if (Fuse <= 0.f)
		{
			Explode();
			return;
		}
	}
	if (Kind == EWeapon::Rocket && Age > ExplosiveRules::RocketLife)
	{
		Explode();
		return;
	}
	AShotEffects* Fx = AShotEffects::Get(GetWorld());
	// Smoke behind a rocket, sparks off a burning fuse.
	SmokeTime -= DeltaSeconds;
	if (Fx && SmokeTime <= 0.f && (Kind == EWeapon::Rocket || Kind == EWeapon::Dynamite || (Kind != EWeapon::C4 && !bResting)))
	{
		SmokeTime = Kind == EWeapon::Rocket ? 0.025f : 0.08f;
		if (Kind == EWeapon::Rocket && Age > 0.08f)
		{
			// Not right at the muzzle: puffs next to the eye would fill the screen.
			Fx->SpawnPuff(GetActorLocation() - Velocity.GetSafeNormal() * 45.f, FLinearColor(0.75f, 0.73f, 0.7f), 14.f, 0.7f);
		}
		else if (Kind == EWeapon::Dynamite)
		{
			Fx->SpawnPuff(GetActorLocation() + FVector(0, 0, 12.f), FLinearColor(9.f, 4.f, 0.8f), 5.f, 0.25f);
		}
	}
	if (bResting)
	{
		if (IsHeld())
		{
			return;
		}
		// What it lay on is gone: it falls.
		if (bStuckToActor)
		{
			DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}
		bResting = bStuckToActor = false;
	}
	Fly(DeltaSeconds);
}

void AExplosive::Fly(float DeltaSeconds)
{
	const bool bRocket = Kind == EWeapon::Rocket;
	FVector V = Velocity;
	if (!bRocket)
	{
		V.Z -= ExplosiveRules::Gravity * DeltaSeconds;
	}
	// In the lake: slowed right down, sinks slowly.
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		if (Lake->IsOverWater(FVector2D(GetActorLocation())) && GetActorLocation().Z < Lake->GetWaterZ())
		{
			if (bRocket)
			{
				Explode();
				return;
			}
			V *= FMath::Exp(-4.f * DeltaSeconds);
			V.Z = FMath::Max(V.Z, -120.f);
		}
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Explosive), false, this);
	if (AActor* By = Thrower.Get())
	{
		Params.AddIgnoredActor(By);
	}
	const FCollisionShape Ball = FCollisionShape::MakeSphere(bRocket ? 10.f : 6.f);
	float Left = DeltaSeconds;
	for (int32 Touches = 0; Touches < 4 && Left > UE_KINDA_SMALL_NUMBER; ++Touches)
	{
		const FVector From = GetActorLocation();
		const FVector To = From + V * Left;
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, Ball, Params))
		{
			SetActorLocation(To);
			break;
		}
		if (bRocket || Fuse == 0.f)
		{
			SetActorLocation(Hit.Location);
			Explode();
			return;
		}
		if (Kind == EWeapon::C4)
		{
			Rest(Hit);
			return;
		}
		const APawn* Creature = Cast<APawn>(Hit.GetActor());
		// (the ball's own normal: at an edge it rolls off, where the surface's normal would hold it up)
		FVector N = Hit.Normal.IsNearlyZero() ? FVector(Hit.ImpactNormal) : FVector(Hit.Normal);
		if (Hit.bStartPenetrating)
		{
			if (Creature)
			{
				Params.AddIgnoredActor(Creature); // it walked into it: straight on, out of its body
				continue;
			}
			SetActorLocation(From + N * (Hit.PenetrationDepth + 1.f));
			V = ExplosiveRules::Touch(V, N, Left);
			break;
		}
		Left *= 1.f - Hit.Time;
		V = ExplosiveRules::Touch(V, N, Left);
		SetActorLocation(Hit.Location + N * 0.5f);
		if (Creature)
		{
			// Nobody carries it about on their head or shoulders: it slips off, away from their middle.
			if (N.Z > 0.3f)
			{
				FVector Off = FVector(Hit.Location - Creature->GetActorLocation()).GetSafeNormal2D();
				Off = Off.IsNearlyZero() ? Creature->GetActorRightVector() : Off;
				V += Off * FMath::Max(0.f, 150.f - static_cast<float>(FVector::DotProduct(V, Off)));
			}
		}
		else if (ExplosiveRules::CanRest(V, Hit.ImpactNormal) && N.Z >= ExplosiveRules::RestNormalZ)
		{
			Rest(Hit);
			return;
		}
	}
	Velocity = V;
	if (bRocket)
	{
		SetActorRotation(V.Rotation());
	}
	else
	{
		AddActorLocalRotation(Spin * DeltaSeconds);
	}
}
