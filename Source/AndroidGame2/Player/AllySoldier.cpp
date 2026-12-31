#include "Player/AllySoldier.h"
#include "World/CinematicShadows.h"
#include "AIController.h"
#include "Game/Cover.h"
#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/HandGrip.h"
#include "Enemy/EnemyNav.h"
#include "EngineUtils.h"
#include "Game/Friendly.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Barrel.h"
#include "Player/AllyRules.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "Player/WeaponModels.h"
#include "World/LakeWorld.h"

#include "Player/Landmine.h"
namespace AllySoldierLocal
{
	constexpr float HalfHeight = 90.f;
	/** The rifle is the sniper rifle's model, a bit bigger than life so it reads from afar. */
	constexpr float GunScale = 1.6f;
	const FVector GunAt(49.f, 15.f, 153.f); // from the feet: the butt at his right shoulder, the scope before his eye
	constexpr float ChestYaw = 24.f;        // he stands behind it a little side-on, the left shoulder forward
	const FVector Eye(0.f, 0.f, 75.f);       // from the capsule centre
}

AAllySoldier::AAllySoldier()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Tags.Add(Friendly::Tag);
	GetCapsuleComponent()->InitCapsuleSize(35.f, AllySoldierLocal::HalfHeight);
	// The capsule blocks Visibility: the player's bullets hit him (and hurt him) and the crosshair turns green on him
	// (until he turns).
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false; // he turns himself: to his target while shooting, else where he walks
	Move->MaxWalkSpeed = AllyRules::WalkCmS;
	Move->MaxAcceleration = 4000.f;
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
}

void AAllySoldier::BeginPlay()
{
	Super::BeginPlay();
	BuildBody();
	FireTimer = AllyRules::FireInterval;
}

AAllySoldier* AAllySoldier::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAllySoldier> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (!It->IsDead())
		{
			return *It;
		}
	}
	return nullptr;
}

float AAllySoldier::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// No friendly-fire protection: the player's shots (and anything else) hurt him.
	if (IsDead() || DamageAmount <= 0.f || DamageCauser == this)
	{
		return 0.f;
	}
	Health = FMath::Max(0.f, Health - DamageAmount);
	if (IsDead())
	{
		DeathTime = GetWorld()->GetTimeSeconds();
		Tags.Remove(Friendly::Tag);
		GetCharacterMovement()->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Marker)
		{
			Marker->SetVisibility(false, true);
		}
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayDeathYell(EVoiceKind::Creature, GetActorLocation() + FVector(0, 0, 60.f));
		}
		SetLifeSpan(6.f);
	}
	return DamageAmount;
}

bool AAllySoldier::CanSeePlayer() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player || FVector::Dist(Player->GetActorLocation(), GetActorLocation()) > AllyRules::NoticeM * 100.f)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AllySeesPlayer), false, this);
	Params.AddIgnoredActor(Player);
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + AllySoldierLocal::Eye, Player->GetPawnViewLocation(), ECC_Visibility, Params);
}

bool AAllySoldier::IsWatched() const
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!Player)
	{
		return false;
	}
	const FVector Eye = Player->GetPawnViewLocation();
	const FVector To = (GetActorLocation() + FVector(0, 0, 40.f) - Eye).GetSafeNormal();
	return FVector::DotProduct(PC->GetControlRotation().Vector(), To) >= FMath::Cos(FMath::DegreesToRadians(AllyRules::WatchConeDeg));
}

void AAllySoldier::OnPlayerHitEnemy(float ShotDamage)
{
	if (IsDead() || Betrayal.bTurned)
	{
		return;
	}
	Betrayal.OnPlayerHit(ShotDamage, CanSeePlayer());
	if (Betrayal.bTurned)
	{
		// No longer a friend: the crosshair stays white on him.
		Tags.Remove(Friendly::Tag);
		UE_LOG(LogTemp, Log, TEXT("The soldier saw a weapon stronger than his (%.0f per shot): he turns"), ShotDamage);
	}
}

void AAllySoldier::ShootPlayer()
{
	AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Player->IsDead() || !Gun)
	{
		return;
	}
	SetActorRotation((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation());
	const FVector Muzzle = Gun->GetComponentTransform().TransformPosition(WeaponModels::MuzzleOffset(EWeapon::Sniper));
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FImpactInfo Impact;
		Impact.Kind = EImpactKind::Blood;
		Impact.Color = FLinearColor(0.6f, 0.02f, 0.02f);
		Impact.Point = Player->GetPawnViewLocation();
		Fx->FireTracer(Muzzle, Impact.Point, Impact);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(EWeapon::Sniper, Muzzle);
	}
	if (Flash)
	{
		Flash->SetVisibility(true);
		FlashTime = 0.06f;
	}
	UE_LOG(LogTemp, Log, TEXT("The soldier shoots the player in the back"));
	Player->ShotByTraitor(this);
}

UStaticMeshComponent* AAllySoldier::Part(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot)
{
	UStaticMeshComponent* C = WeaponModels::AddPart(this, Parent, Mesh, Mat, Loc, SizeCm, Rot);
	C->SetCastShadow(true);
	return C;
}

USceneComponent* AAllySoldier::Pivot(USceneComponent* Parent, const FVector& Loc)
{
	USceneComponent* P = NewObject<USceneComponent>(this);
	P->SetupAttachment(Parent);
	P->SetRelativeLocation(Loc);
	P->RegisterComponent();
	return P;
}

UMaterialInterface* AAllySoldier::Tinted(const TCHAR* Base, const FLinearColor& Tint)
{
	UMaterialInterface* M = AEnemyBase::LakeMaterial(Base);
	if (!M)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
	D->SetVectorParameterValue(TEXT("Tint"), Tint);
	return D;
}

void AAllySoldier::BuildBody()
{
	using namespace AllySoldierLocal;
	UStaticMesh* Cube = AEnemyBase::Shape(TEXT("Cube"));
	UStaticMesh* Cyl = AEnemyBase::Shape(TEXT("Cylinder"));
	UStaticMesh* Sphere = AEnemyBase::Shape(TEXT("Sphere"));
	UMaterialInterface* Uniform = Tinted(TEXT("MI_Cloth"), FLinearColor(0.08f, 0.2f, 0.75f));
	UMaterialInterface* Trousers = Tinted(TEXT("MI_Cloth"), FLinearColor(0.05f, 0.09f, 0.32f));
	UMaterialInterface* Helmet = Tinted(TEXT("MI_Cloth"), FLinearColor(0.16f, 0.32f, 0.1f));
	UMaterialInterface* Boots = Tinted(TEXT("MI_Cloth"), FLinearColor(0.05f, 0.035f, 0.02f));
	UMaterialInterface* Skin = Tinted(TEXT("MI_ClothWhite"), FLinearColor(0.95f, 0.68f, 0.52f));
	UMaterialInterface* Dark = AEnemyBase::LakeMaterial(TEXT("MI_Pupil"));

	// Everything hangs off Body, whose origin is between the feet.
	Body = Pivot(GetCapsuleComponent(), FVector(0, 0, -HalfHeight));
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USceneComponent* Hip = Pivot(Body, FVector(0, Side * 11.f, 95.f));
		Part(Hip, Cyl, Trousers, FVector(0, 0, -44.f), FVector(17, 17, 88));
		Part(Hip, Cube, Boots, FVector(6, 0, -89.f), FVector(30, 16, 12));
		(Side < 0 ? LegL : LegR) = Hip;
	}
	Part(Body, Cube, Uniform, FVector(0, 0, 124.f), FVector(28, 42, 56), FRotator(0.f, ChestYaw, 0.f)); // jacket
	Part(Body, Cube, Boots, FVector(0, 0, 98.f), FVector(30, 44, 7));              // belt
	const FQuat Chest = FRotator(0.f, ChestYaw, 0.f).Quaternion();
	Part(Body, Cube, Trousers, Chest.RotateVector(FVector(-18, 0, 128.f)), FVector(10, 30, 34), Chest.Rotator()); // backpack
	Part(Body, Cyl, Skin, FVector(0, 0, 155.f), FVector(12, 12, 10));              // neck
	Part(Body, Sphere, Skin, FVector(0, 0, 168.f), FVector(25, 23, 27));           // head
	Part(Body, Sphere, Dark, FVector(11.f, -5.f, 170.f), FVector(4, 4, 4));        // eyes
	Part(Body, Sphere, Dark, FVector(11.f, 5.f, 170.f), FVector(4, 4, 4));
	Part(Body, Sphere, Helmet, FVector(0, 0, 176.f), FVector(31, 29, 20));         // helmet
	Part(Body, Cyl, Helmet, FVector(1, 0, 173.f), FVector(35, 33, 3));             // its rim

	// The rifle at his right shoulder; both hands on it: the right one round the grip, the left one under the fore-stock.
	Gun = Pivot(Body, GunAt);
	Gun->SetRelativeScale3D(FVector(GunScale));
	auto Arm = [&](const FVector& Shoulder, const FVector& HandAt, const FVector& Elbow)
	{
		constexpr float Upper = 33.f, Fore = 31.f;
		FVector Wrist = HandAt;
		const FVector E = FWeaponHold::SolveElbow(Shoulder, Wrist, Upper, Fore, Elbow);
		auto Limb = [&](const FVector& From, const FVector& To, float Thick)
		{
			Part(Body, Cyl, Uniform, (From + To) * 0.5f, FVector(Thick, Thick, FVector::Dist(From, To)), FRotationMatrix::MakeFromZ(To - From).Rotator());
		};
		Limb(Shoulder, E, 13.f);
		Limb(E, FMath::Lerp(E, Wrist, 0.88f), 11.f);
		Part(Body, Sphere, Uniform, E, FVector(12.5f));
		Part(Body, Sphere, Uniform, Shoulder, FVector(15.f));
		Part(Body, Sphere, Skin, Wrist, FVector(13.f, 11.5f, 12.f));
	};
	Arm(Chest.RotateVector(FVector(0.f, 25.f, 146.f)), GunAt + FVector(-7.f, 0.f, -5.f) * GunScale, FVector(-0.2f, 0.8f, -1.f));
	Arm(Chest.RotateVector(FVector(0.f, -25.f, 146.f)), GunAt + FVector(8.f, -1.f, -3.4f) * GunScale, FVector(0.f, -0.35f, -1.f));

	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	if (Kit.IsValid())
	{
		WeaponModels::Build(this, Gun, EWeapon::Sniper, Kit);
		Flash = WeaponModels::AddPart(this, Gun, Kit.Sphere, Kit.Flash, WeaponModels::MuzzleOffset(EWeapon::Sniper) + FVector(4, 0, 0), FVector(12, 9, 9));
		Flash->SetVisibility(false);
	}

	// A green diamond over his head: a friend, even far away.
	Marker = Pivot(Body, FVector(0, 0, 222.f));
	if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive")))
	{
		UMaterialInstanceDynamic* Green = UMaterialInstanceDynamic::Create(Emissive, this);
		Green->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.3f, 4.f, 0.6f, 1.f));
		Part(Marker, Cube, Green, FVector::ZeroVector, FVector(13, 13, 13), FRotator(45.f, 0.f, 45.f))->SetCastShadow(false);
	}
}

void AAllySoldier::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this); // the sun's real shadows: creatures and allies only
	Super::Tick(DeltaSeconds);
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (IsDead())
	{
		// Falls over backwards.
		const float T = FMath::Clamp((GetWorld()->GetTimeSeconds() - DeathTime) / 0.7f, 0.f, 1.f);
		if (Body)
		{
			Body->SetRelativeRotation(FRotator(-88.f * T * T, 0.f, 0.f));
		}
		return;
	}
	if (!Player || Player->IsDead() || bShowcase)
	{
		Animate(DeltaSeconds);
		return;
	}
	// Turned on the player: unwatched long enough, he shoots.
	if (Betrayal.Tick(DeltaSeconds, IsWatched(), [this] { return CanSeePlayer(); }))
	{
		ShootPlayer();
		Animate(DeltaSeconds);
		return;
	}
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const bool bInWater = Lake && GetActorLocation().Z - AllySoldierLocal::HalfHeight < Lake->GetWaterZ() - 40.f;
	const float ToPlayerM = FVector::Dist2D(GetActorLocation(), Player->GetActorLocation()) / 100.f;
	if (AllyRules::ShouldCatchUp(ToPlayerM, bInWater) && !Player->IsSwimming())
	{
		CatchUp();
	}

	SenseTimer -= DeltaSeconds;
	if (SenseTimer <= 0.f)
	{
		SenseTimer = 0.25f;
		Sense();
	}

	// Follow: to the spot behind and right of the player, round the lake.
	const FVector2D Spot = AllyRules::FollowSpot(FVector2D(Player->GetActorLocation()) / 100.f, FVector2D(Player->GetActorForwardVector()));
	const float ToSpotM = FVector2D::Distance(Spot, FVector2D(GetActorLocation()) / 100.f);
	bMoving = AllyRules::KeepsMoving(bMoving, ToSpotM);
	GetCharacterMovement()->MaxWalkSpeed = AllyRules::Speed(ToSpotM);
	FVector MoveDir = FVector::ZeroVector;
	if (bMoving)
	{
		MoveDir = FVector(Waypoint - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
		if (SidestepTime > 0.f)
		{
			SidestepTime -= DeltaSeconds;
			MoveDir = (MoveDir + FVector::CrossProduct(FVector::UpVector, MoveDir) * SidestepSign * 1.5f).GetSafeNormal();
		}
		else if (GetVelocity().Size2D() < 40.f)
		{
			StuckTime += DeltaSeconds;
			if (StuckTime > 0.6f)
			{
				StuckTime = 0.f;
				SidestepTime = 0.9f;
				SidestepSign = FMath::RandBool() ? 1.f : -1.f;
			}
		}
		else
		{
			StuckTime = 0.f;
		}
		AddMovementInput(MoveDir, 1.f);
	}

	// Face the target, else where he walks, else the way the player looks.
	AEnemyBase* Enemy = Target.Get();
	if (Enemy && Enemy->IsDead())
	{
		Target.Reset();
		Enemy = nullptr;
	}
	FVector Face = Enemy ? Enemy->GetAimPoint() - GetActorLocation() : (bMoving ? MoveDir : Player->GetActorForwardVector());
	Face.Z = 0.f;
	if (!Face.IsNearlyZero())
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Face.Rotation(), DeltaSeconds, Enemy ? 10.f : 6.f));
	}

	FireTimer -= DeltaSeconds;
	if (Enemy && FireTimer <= 0.f)
	{
		const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(GetActorForwardVector(), Face.GetSafeNormal()), -1.f, 1.f)));
		if (Off <= AllyRules::AimToleranceDeg)
		{
			FireTimer = AllyRules::FireInterval;
			Shoot();
		}
	}
	Animate(DeltaSeconds);
}

void AAllySoldier::Sense()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Player)
	{
		return;
	}
	// Route to the follow spot (round the lake when the straight line crosses water).
	const FVector2D SpotM = AllyRules::FollowSpot(FVector2D(Player->GetActorLocation()) / 100.f, FVector2D(Player->GetActorForwardVector()));
	Waypoint = SpotM * 100.f;
	if (Lake)
	{
		const FVector2D Origin(Lake->GetActorLocation());
		const FVector2D Me = (FVector2D(GetActorLocation()) - Origin) / 100.f;
		Waypoint = Origin + EnemyNav::NextWaypoint(Lake->GetTerrain(), Me, SpotM - Origin / 100.f) * 100.f;
	}

	// The nearest enemy he can see.
	const FVector Eye = GetActorLocation() + AllySoldierLocal::Eye;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AllySight), false, this);
	Params.AddIgnoredActor(Player);
	TArray<AEnemyBase*> Enemies;
	TArray<AllyRules::FTarget> Targets;
	int32 Current = INDEX_NONE;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		AEnemyBase* E = *It;
		if (!IsValid(E) || E->IsDead() || E->IsConfused())
		{
			continue;
		}
		AllyRules::FTarget T;
		T.DistM = FVector::Dist(Eye, E->GetAimPoint()) / 100.f;
		if (T.DistM <= AllyRules::RangeM)
		{
			FHitResult Hit;
			T.bVisible = !GetWorld()->LineTraceSingleByChannel(Hit, Eye, E->GetAimPoint(), ECC_Visibility, Params) || Hit.GetActor() == E;
		}
		if (E == Target.Get())
		{
			Current = Enemies.Num();
		}
		Enemies.Add(E);
		Targets.Add(T);
	}
	const int32 Pick = AllyRules::PickTarget(Targets, Current);
	Target = Enemies.IsValidIndex(Pick) ? Enemies[Pick] : nullptr;
}

void AAllySoldier::Shoot()
{
	AEnemyBase* Enemy = Target.Get();
	if (!Enemy || !Gun)
	{
		return;
	}
	const FVector Muzzle = Cover::ClearStart(this, Gun->GetComponentTransform().TransformPosition(WeaponModels::MuzzleOffset(EWeapon::Sniper)));
	// A little spread: most shots land, some miss.
	const FVector Aim = Enemy->GetAimPoint() + FMath::VRand() * 25.f;
	const FVector Dir = (Aim - Muzzle).GetSafeNormal();
	const FVector End = Muzzle + Dir * (AllyRules::RangeM + 10.f) * 100.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AllyShot), true, this);
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Params.AddIgnoredActor(Player);
	}
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Muzzle, End, ECC_Visibility, Params);
	if (bHit && Cast<AEnemyBase>(Hit.GetActor()))
	{
		UGameplayStatics::ApplyPointDamage(Hit.GetActor(), AllyRules::Damage, Dir, Hit, GetController(), this, UDamageType::StaticClass());
	}
	else if (ABarrel* Barrel = bHit ? Cast<ABarrel>(Hit.GetActor()) : nullptr)
	{
		Barrel->Strike(); // one of the player's red barrels in the way
	}
	AEnemyBase::AlertAlongShot(GetWorld(), Muzzle, bHit ? FVector(Hit.ImpactPoint) : End);
	ALandmine::ShotAlong(GetWorld(), Muzzle, bHit ? FVector(Hit.ImpactPoint) : End);
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		FVector TracerEnd;
		FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, Muzzle, End, TracerEnd);
		Fx->FireTracer(Muzzle, bHit ? TracerEnd : FMath::Lerp(Muzzle, TracerEnd, 0.35f), Impact);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(EWeapon::Sniper, Muzzle);
	}
	if (Flash)
	{
		Flash->SetVisibility(true);
		FlashTime = 0.06f;
	}
}

void AAllySoldier::CatchUp()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Player || !Lake)
	{
		return;
	}
	const FVector2D Spot = AllyRules::FollowSpot(FVector2D(Player->GetActorLocation()) / 100.f, FVector2D(Player->GetActorForwardVector())) * 100.f;
	const float GroundZ = Lake->GetGroundZ(Spot);
	if (GroundZ < Lake->GetWaterZ())
	{
		return; // that spot is in the lake: wait for a dry one
	}
	SetActorLocation(FVector(Spot.X, Spot.Y, GroundZ + AllySoldierLocal::HalfHeight + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	bMoving = false;
}

void AAllySoldier::Animate(float DeltaSeconds)
{
	const float Speed = GetVelocity().Size2D();
	const float Amount = FMath::Clamp(Speed / AllyRules::WalkCmS, 0.f, 1.f);
	WalkPhase += DeltaSeconds * (4.f + 5.f * FMath::Clamp(Speed / AllyRules::RunCmS, 0.f, 1.f)) * (Amount > 0.05f ? 1.f : 0.f);
	const float Swing = FMath::Sin(WalkPhase * 2.f) * 32.f * Amount;
	if (LegL && LegR)
	{
		LegL->SetRelativeRotation(FRotator(Swing, 0.f, 0.f));
		LegR->SetRelativeRotation(FRotator(-Swing, 0.f, 0.f));
	}
	if (Body)
	{
		Body->SetRelativeLocation(FVector(0, 0, -AllySoldierLocal::HalfHeight + FMath::Abs(FMath::Cos(WalkPhase * 2.f)) * 3.f * Amount));
	}
	if (Marker)
	{
		Marker->AddRelativeRotation(FRotator(0.f, 120.f * DeltaSeconds, 0.f));
	}
	if (Flash && FlashTime > 0.f)
	{
		FlashTime -= DeltaSeconds;
		if (FlashTime <= 0.f)
		{
			Flash->SetVisibility(false);
		}
	}
}
