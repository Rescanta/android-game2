#include "Player/FPSCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "World/LakeWorld.h"
#include "Game/LakeGameMode.h"

// ------------------------------------------------------------------ rifle rules

void FRifleState::Tick(float DeltaSeconds)
{
	Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
	if (ReloadLeft > 0.f)
	{
		ReloadLeft -= DeltaSeconds;
		if (ReloadLeft <= 0.f)
		{
			ReloadLeft = 0.f;
			Ammo = MagazineSize;
		}
	}
}

bool FRifleState::TryFire()
{
	if (IsReloading() || Cooldown > 0.f)
	{
		return false;
	}
	if (Ammo <= 0)
	{
		StartReload();
		return false;
	}
	--Ammo;
	Cooldown = FireInterval;
	if (Ammo == 0)
	{
		StartReload();
	}
	return true;
}

bool FRifleState::StartReload()
{
	if (IsReloading() || Ammo >= MagazineSize)
	{
		return false;
	}
	ReloadLeft = ReloadTime;
	return true;
}

// ------------------------------------------------------------------ character

namespace
{
	UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(SizeCm / 100.f);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->RegisterComponent();
		return C;
	}
}

AFPSCharacter::AFPSCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	BaseEyeHeight = 66.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(85.f);

	GunRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GunRoot"));
	GunRoot->SetupAttachment(Camera);
	GunRoot->SetRelativeLocation(FVector(40.f, 17.f, -21.f));
	GunRoot->SetRelativeScale3D(FVector(0.8f));

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = 480.f;
	Move->JumpZVelocity = 470.f;
	Move->AirControl = 0.35f;
	Move->MaxFlySpeed = 300.f;               // swimming (see UpdateSwimming)
	Move->BrakingDecelerationFlying = 700.f;
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->bOrientRotationToMovement = false;
}

void AFPSCharacter::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	BuildViewModel();
}

void AFPSCharacter::BuildViewModel()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_GunMetal.MI_GunMetal"));
	UMaterialInterface* Wood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_GunWood.MI_GunWood"));
	UMaterialInterface* Flash = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/MI_MuzzleFlash.MI_MuzzleFlash"));
	if (!Cube || !Cyl)
	{
		return;
	}
	// A simple bolt-action-ish rifle made of primitives (X forward).
	AddPart(this, GunRoot, Cube, Metal, FVector(6, 0, 0), FVector(34, 5, 7));                 // receiver
	AddPart(this, GunRoot, Cyl, Metal, FVector(36, 0, 1.5f), FVector(2.6f, 2.6f, 40), FRotator(-90, 0, 0)); // barrel
	AddPart(this, GunRoot, Cube, Wood, FVector(14, 0, -3.5f), FVector(30, 5.4f, 5));         // fore-end
	AddPart(this, GunRoot, Cube, Wood, FVector(-17, 0, -4), FVector(20, 4.6f, 9), FRotator(-8, 0, 0)); // stock
	AddPart(this, GunRoot, Cube, Metal, FVector(4, 0, -8), FVector(6, 3.6f, 12), FRotator(10, 0, 0));   // magazine
	AddPart(this, GunRoot, Cube, Metal, FVector(-6, 0, -7), FVector(4, 3, 8), FRotator(-15, 0, 0));     // grip
	AddPart(this, GunRoot, Cyl, Metal, FVector(8, 0, 6), FVector(3, 3, 16), FRotator(-90, 0, 0));       // scope
	if (Sphere)
	{
		MuzzleFlash = AddPart(this, GunRoot, Sphere, Flash, FVector(58, 0, 1.5f), FVector(9, 9, 9));
		MuzzleFlash->SetVisibility(false);
	}
}

void AFPSCharacter::Move(const FVector2D& Input)
{
	if (IsDead() || !Controller)
	{
		return;
	}
	const FRotator View = Controller->GetControlRotation();
	if (bSwimming)
	{
		// Swim where you look (dive by looking down).
		const FRotationMatrix R(FRotator(View.Pitch, View.Yaw, 0.f));
		AddMovementInput(R.GetUnitAxis(EAxis::X), Input.Y);
		AddMovementInput(R.GetUnitAxis(EAxis::Y), Input.X);
		return;
	}
	const FRotationMatrix R(FRotator(0.f, View.Yaw, 0.f));
	AddMovementInput(R.GetUnitAxis(EAxis::X), Input.Y);
	AddMovementInput(R.GetUnitAxis(EAxis::Y), Input.X);
}

void AFPSCharacter::Look(const FVector2D& DegreesYawPitch)
{
	if (!Controller || IsDead())
	{
		return;
	}
	FRotator R = Controller->GetControlRotation();
	R.Yaw += DegreesYawPitch.X;
	R.Pitch = FMath::Clamp(FRotator::NormalizeAxis(R.Pitch + DegreesYawPitch.Y), -85.f, 85.f);
	Controller->SetControlRotation(R);
}

void AFPSCharacter::StartJump()
{
	if (!IsDead())
	{
		Jump();
	}
}

void AFPSCharacter::StopJump()
{
	StopJumping();
}

void AFPSCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateSwimming(DeltaSeconds);

	Rifle.Tick(DeltaSeconds);
	if (bWantsFire && !IsDead() && Rifle.TryFire())
	{
		FireShot();
	}

	HurtFlash = FMath::Max(0.f, HurtFlash - DeltaSeconds * 1.5f);
	HitMarker = FMath::Max(0.f, HitMarker - DeltaSeconds * 4.f);
	FlashTime -= DeltaSeconds;
	if (MuzzleFlash)
	{
		MuzzleFlash->SetVisibility(FlashTime > 0.f);
	}

	// View model: recoil kick, reload dip, walk bob.
	Recoil = FMath::FInterpTo(Recoil, 0.f, DeltaSeconds, 12.f);
	const float Speed = GetVelocity().Size2D();
	if (GetCharacterMovement()->IsMovingOnGround() && Speed > 50.f)
	{
		BobPhase += DeltaSeconds * Speed / 60.f;
	}
	const float Bob = FMath::Sin(BobPhase) * FMath::Min(Speed / 480.f, 1.f);
	const float ReloadDip = Rifle.IsReloading() ? FMath::Sin(UE_PI * (1.f - Rifle.ReloadLeft / Rifle.ReloadTime)) : 0.f;
	if (GunRoot)
	{
		GunRoot->SetRelativeLocation(FVector(40.f - Recoil * 6.f, 17.f + Bob * 0.6f, -21.f - FMath::Abs(Bob) * 0.8f - ReloadDip * 14.f));
		GunRoot->SetRelativeRotation(FRotator(Recoil * 4.f - ReloadDip * 25.f, 0.f, ReloadDip * 30.f));
	}
}

void AFPSCharacter::FireShot()
{
	Recoil = 1.f;
	FlashTime = 0.05f;
	Look(FVector2D(FMath::FRandRange(-0.15f, 0.15f), 0.35f));

	const FVector Start = Camera->GetComponentLocation();
	const FVector Dir = Camera->GetForwardVector();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerShot), true, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * ShotRange, ECC_Visibility, Params) && Hit.GetActor())
	{
		const float Dealt = UGameplayStatics::ApplyPointDamage(Hit.GetActor(), ShotDamage, Dir, Hit, Controller, this, UDamageType::StaticClass());
		if (Dealt > 0.f)
		{
			HitMarker = 1.f;
		}
	}
}

float AFPSCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead() || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	Health = FMath::Max(0.f, Health - DamageAmount);
	HurtFlash = 1.f;
	UE_LOG(LogTemp, Log, TEXT("Player hit by %s for %.0f, health %.0f"), *GetNameSafe(DamageCauser), DamageAmount, Health);
	if (IsDead())
	{
		bWantsFire = false;
		GetCharacterMovement()->DisableMovement();
		if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
		{
			GM->OnPlayerDied();
		}
	}
	return DamageAmount;
}

void AFPSCharacter::UpdateSwimming(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Lake || IsDead())
	{
		return;
	}
	const FVector L = GetActorLocation();
	const float Feet = L.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float WaterZ = Lake->GetWaterZ();
	const float Depth = WaterZ - Feet;
	const bool bOver = Lake->IsOverWater(FVector2D(L));

	if (!bSwimming && bOver && Depth > 135.f)
	{
		bSwimming = true;
		Move->SetMovementMode(MOVE_Flying);
	}
	else if (bSwimming && (!bOver || Depth < 110.f))
	{
		bSwimming = false;
		Move->SetMovementMode(MOVE_Falling);
	}
	if (!bSwimming)
	{
		return;
	}
	// Float with the head just above the surface; can dive by swimming downwards.
	const float SurfaceZ = WaterZ - 28.f;
	if (L.Z > SurfaceZ)
	{
		SetActorLocation(FVector(L.X, L.Y, SurfaceZ));
		Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 0.f);
	}
	else if (Move->GetCurrentAcceleration().Z <= 0.f)
	{
		Move->Velocity.Z = FMath::Min(Move->Velocity.Z + 160.f * DeltaSeconds, 90.f);
	}
	if (bPressedJump)
	{
		AddMovementInput(FVector::UpVector, 1.f);
	}
}
