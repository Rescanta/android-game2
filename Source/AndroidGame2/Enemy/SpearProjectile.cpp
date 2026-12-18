#include "Enemy/SpearProjectile.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Player/FPSCharacter.h"

void ASpearProjectile::BuildSpearMesh(AActor* Owner, USceneComponent* Parent, const FVector& Offset, bool bAlongX)
{
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UMaterialInterface* Wood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_SpearWood.MI_SpearWood"));
	UMaterialInterface* Stone = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_SpearTip.MI_SpearTip"));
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

void ASpearProjectile::Launch(const FVector& Velocity, AActor* Thrower)
{
	SetInstigator(Cast<APawn>(Thrower));
	if (Thrower)
	{
		Collision->IgnoreActorWhenMoving(Thrower, true);
	}
	Collision->OnComponentHit.AddDynamic(this, &ASpearProjectile::OnHit);
	// Tip at the actor's front so it sticks into whatever it hits.
	BuildSpearMesh(this, Collision, FVector(-100.f, 0.f, 0.f), true);
	Movement->Velocity = Velocity;
	Movement->Activate();
}

void ASpearProjectile::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bHasHit)
	{
		return;
	}
	bHasHit = true;
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(OtherActor))
	{
		UGameplayStatics::ApplyDamage(Player, Damage, GetInstigatorController(), this, UDamageType::StaticClass());
		Destroy();
		return;
	}
	// Stick in the ground / tree / wall.
	Movement->StopMovementImmediately();
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(6.f);
}
