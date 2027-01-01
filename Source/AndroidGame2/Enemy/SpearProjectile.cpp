#include "Enemy/SpearProjectile.h"
#include "Game/GameSettings.h"

#include "Ally/AllyFighter.h"
#include "Player/Landmine.h"
#include "Ally/AllyGunner.h"
#include "Audio/GameAudio.h"
#include "Enemy/BowGiant.h"
#include "Enemy/EnemyBase.h"
#include "EngineUtils.h"
#include "Player/Barrel.h"
#include "Player/ShotEffects.h"
#include "Player/WallBlock.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Player/FPSCharacter.h"
#include "Enemy/EnemyBase.h"
#include "Player/SpecialItems.h"

void ASpearProjectile::BuildSpearMesh(AActor* Owner, USceneComponent* Parent, const FVector& Offset, bool bAlongX, bool bThrown)
{
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UMaterialInterface* Wood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_SpearWood.MI_SpearWood"));
	UMaterialInterface* Stone = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_SpearTip.MI_SpearTip"));
	UMaterialInterface* Black = nullptr;
	if (bThrown)
	{
		if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_SpearGlow.MI_SpearGlow")))
		{
			Wood = Glow;
			Stone = Glow;
		}
		Black = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_Pupil.MI_Pupil"));
	}
	if (!Cyl || !Cone)
	{
		return;
	}
	// Cylinder/cone are built along Z; a -90 pitch turns them to point along +X.
	const FRotator Rot = bAlongX ? FRotator(-90.f, 0.f, 0.f) : FRotator::ZeroRotator;
	const FVector Axis = bAlongX ? FVector::ForwardVector : FVector::UpVector;
	auto Part = [&](UStaticMesh* Mesh, UMaterialInterface* Mat, float Along, const FVector& Scale)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetRelativeLocation(Offset + Axis * Along);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->RegisterComponent();
	};
	Part(Cyl, Wood, 15.f, FVector(0.032f, 0.032f, 1.7f));   // shaft, -70..+100 cm
	Part(Cone, Stone, 108.f, FVector(0.06f, 0.06f, 0.18f)); // stone tip
	Part(Cyl, Stone, 96.f, FVector(0.045f, 0.045f, 0.06f));  // binding
	if (Black)
	{
		// Black bands along the glowing shaft: high contrast against both sky and grass.
		for (float Along : { -55.f, -25.f, 5.f, 35.f, 65.f })
		{
			Part(Cyl, Black, Along, FVector(0.042f, 0.042f, 0.07f));
		}
	}
}

void ASpearProjectile::BuildArrowMesh(AActor* Owner, USceneComponent* Parent, const FVector& Offset, bool bAlongX, bool bFlying)
{
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Shaft = LoadObject<UMaterialInterface>(nullptr, bFlying ? TEXT("/Game/Lake/Materials/MI_SpearGlow.MI_SpearGlow") : TEXT("/Game/Lake/Materials/MI_SpearWood.MI_SpearWood"));
	UMaterialInterface* Tip = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_SpearTip.MI_SpearTip"));
	UMaterialInterface* Feather = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_EyeRim.MI_EyeRim"));
	if (!Cyl || !Cone || !Cube)
	{
		return;
	}
	const FRotator Rot = bAlongX ? FRotator(-90.f, 0.f, 0.f) : FRotator::ZeroRotator;
	const FVector Axis = bAlongX ? FVector::ForwardVector : FVector::UpVector;
	auto Part = [&](UStaticMesh* Mesh, UMaterialInterface* Mat, float Along, const FVector& Scale, const FRotator& Extra = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetRelativeLocation(Offset + Axis * Along);
		C->SetRelativeRotation((FQuat(Rot) * FQuat(Extra)).Rotator());
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->RegisterComponent();
	};
	const float Thick = bFlying ? 0.022f : 0.014f; // the flying one a bit fatter so it can be seen coming
	Part(Cyl, Shaft, ArrowLength * 0.45f, FVector(Thick, Thick, ArrowLength * 0.9f / 100.f));
	Part(Cone, Tip, ArrowLength - 3.f, FVector(0.035f, 0.035f, 0.07f));
	// Two crossed red feathers at the back.
	Part(Cube, Feather, 7.f, FVector(0.005f, 0.06f, 0.12f));
	Part(Cube, Feather, 7.f, FVector(0.06f, 0.005f, 0.12f));
}

ASpearProjectile::ASpearProjectile()
{
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(7.f);
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	RootComponent = Collision;

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->bRotationFollowsVelocity = true;
	Movement->ProjectileGravityScale = 1.f;
	Movement->bAutoActivate = false;
	Movement->UpdatedComponent = Collision;
	InitialLifeSpan = 10.f;
}

void ASpearProjectile::Launch(const FVector& Velocity, AActor* Thrower, bool bArrow)
{
	SetInstigator(Cast<APawn>(Thrower));
	if (Thrower)
	{
		Collision->IgnoreActorWhenMoving(Thrower, true);
	}
	Collision->OnComponentHit.AddDynamic(this, &ASpearProjectile::OnHit);
	// Tip at the actor's front so it sticks into whatever it hits.
	if (bArrow)
	{
		Damage = ArrowDamage;
		Collision->SetSphereRadius(5.f);
		BuildArrowMesh(this, Collision, FVector(-ArrowLength, 0.f, 0.f), true, true);
	}
	else
	{
		BuildSpearMesh(this, Collision, FVector(-100.f, 0.f, 0.f), true, true);
	}
	Movement->Velocity = Velocity;
	Movement->Activate();
}

void ASpearProjectile::IgnoreFriends(const AActor* Thrower)
{
	const AEnemyBase* By = Cast<AEnemyBase>(Thrower);
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		if (*It == By || !By || It->IsConfused() == By->IsConfused())
		{
			Collision->IgnoreActorWhenMoving(*It, true);
		}
	}
}

void ASpearProjectile::LaunchGiantArrow(const FVector& Velocity, AActor* Thrower)
{
	bGiantArrow = true;
	SetInstigator(Cast<APawn>(Thrower));
	// Only the player, the allies and the world stop it (and whoever is on the other side of a confused one's fight).
	IgnoreFriends(Thrower);
	Collision->OnComponentHit.AddDynamic(this, &ASpearProjectile::OnHit);
	Collision->SetSphereRadius(15.f);
	USceneComponent* Big = NewObject<USceneComponent>(this);
	Big->SetupAttachment(Collision);
	Big->SetRelativeScale3D(FVector(BowGiantRules::ArrowScale));
	Big->RegisterComponent();
	// The head goes a little way into what it hits.
	BuildArrowMesh(this, Big, FVector(-ArrowLength + 12.f, 0.f, 0.f), true, true);
	Movement->Velocity = Velocity;
	Movement->Activate();
}

void ASpearProjectile::LandGiantArrow(AActor* OtherActor, const FHitResult& Hit)
{
	const AEnemyBase* From = Cast<AEnemyBase>(GetInstigator());
	if (From && OtherActor && (OtherActor->IsA<AEnemyBase>() || From->IsConfused()) && OtherActor->IsA<APawn>())
	{
		// A confused giant hurts only the other enemies, never the player or an ally; a clear-headed one hurts confused ones.
		if (OtherActor->IsA<AEnemyBase>())
		{
			UGameplayStatics::ApplyDamage(OtherActor, BowGiantRules::AllyDamage * (From->IsConfused() ? ConfusionRules::DamageFactor : 1.f), GetInstigatorController(), this,
				UDamageType::StaticClass());
		}
		Destroy();
		return;
	}
	if (OtherActor && OtherActor->IsA<AFPSCharacter>())
	{
		// One arrow kills, whatever the health or the difficulty.
		UGameplayStatics::ApplyDamage(OtherActor, BowGiantRules::PlayerDamage, GetInstigatorController(), this, UDamageType::StaticClass());
		Destroy();
		return;
	}
	if (OtherActor && (OtherActor->IsA<AAllyFighter>() || OtherActor->IsA<AAllyGunner>()))
	{
		UGameplayStatics::ApplyDamage(OtherActor, BowGiantRules::AllyDamage, GetInstigatorController(), this, UDamageType::StaticClass());
		Destroy();
		return;
	}
	const FVector Where = Hit.ImpactPoint;
	AWallBlock* Wall = Cast<AWallBlock>(OtherActor);
	if (Wall)
	{
		Wall->Strike(Where, true); // one arrow brings it down
	}
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FImpactInfo Dust;
		Dust.Kind = EImpactKind::Dirt;
		Dust.Point = Where;
		Dust.Normal = Hit.ImpactNormal;
		Dust.Scale = 2.2f;
		Fx->SpawnImpact(Dust);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayWallRise(Where);
	}
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		const float Shake = BowGiantRules::LandingShake(FVector::Dist(Player->GetActorLocation(), Where) / 100.f);
		if (Shake > 0.f)
		{
			AFPSCharacter::ShakeViews(GetWorld(), Where, Shake);
		}
	}
	Movement->StopMovementImmediately();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(Wall ? 0.5f : BowGiantRules::ArrowStaysSeconds); // (it would hang in the air where the wall was)
}

void ASpearProjectile::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bHasHit)
	{
		return;
	}
	bHasHit = true;
	if (GetNetMode() == NM_Client)
	{
		// Multiplayer, the joined phone's picture of it: the host's one does the hurting.
		if (OtherActor && OtherActor->IsA<APawn>())
		{
			Destroy();
			return;
		}
		Movement->StopMovementImmediately();
		Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SetLifeSpan(6.f);
		return;
	}
	if (ABarrel* Barrel = Cast<ABarrel>(OtherActor))
	{
		Barrel->Strike();
		Destroy(); // (nothing left to stick in)
		return;
	}
	ALandmine::ShotAlong(GetWorld(), Hit.ImpactPoint, Hit.ImpactPoint);
	if (bGiantArrow)
	{
		LandGiantArrow(OtherActor, Hit);
		return;
	}
	const AEnemyBase* From = Cast<AEnemyBase>(GetInstigator());
	const AEnemyBase* Struck = Cast<AEnemyBase>(OtherActor);
	const bool bConfused = From && From->IsConfused();
	// Enemies hurt each other only when one of the two is confused (which never hurts the player or an ally).
	const bool bHurts = Struck ? From && From != Struck && bConfused != Struck->IsConfused()
		: !bConfused && OtherActor && (OtherActor->IsA<AFPSCharacter>() || OtherActor->IsA<AAllyFighter>());
	if (bHurts)
	{
		APawn* Player = Cast<APawn>(OtherActor);
		UGameplayStatics::ApplyDamage(Player, FMath::Max(1.f, Damage * (bConfused ? ConfusionRules::DamageFactor : 1.f) * FGameSettings::Get().DifficultyScale()), GetInstigatorController(), this, UDamageType::StaticClass());
		Destroy();
		return;
	}
	// Stick in the ground / tree / wall.
	Movement->StopMovementImmediately();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(6.f);
}
