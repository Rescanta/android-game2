#include "Enemy/EnemyBase.h"

#include "Game/Cover.h"
#include "Audio/GameAudio.h"

#include "AIController.h"
#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Enemy/EnemyNav.h"
#include "Game/GameSettings.h"
#include "Game/GrandSurvivalRules.h"
#include "Game/LakeGameMode.h"
#include "Game/Rewards.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/Barrel.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"
#include "World/LakeCastleNav.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeWorld.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Game/Friendly.h"
#include "Player/SpecialItems.h"

AEnemyBase::AEnemyBase()
{
	PrimaryActorTick.bCanEverTick = true;
	GrandFoe = GrandSurvival::EFoe::Count;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	// Shots hit the body parts (accurate hitboxes, head = double damage), not the capsule.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 420.f, 0.f);
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
	// Multiplayer: the joined phone sees every creature on the field (the square's corners are > 150 m apart).
	SetNetCullDistanceSquared(FMath::Square(1000.f * 100.f));
}

void AEnemyBase::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Health = MaxHealth; // a joined phone's copy gets it from the host
	}
}

void AEnemyBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AEnemyBase, MaxHealth);
	DOREPLIFETIME(AEnemyBase, Health);
}

void AEnemyBase::OnRep_Health(float OldHealth)
{
	if (HasAuthority() || Health >= OldHealth || DeathTime >= 0.f)
	{
		return;
	}
	const float Amount = OldHealth - Health;
	FlinchTime = 0.2f;
	PlayHurtSound(Amount);
	OnHurt(Amount);
	if (IsDead())
	{
		Die();
	}
}

float AEnemyBase::TakeNetHit(float Damage, const FVector& Dir, bool bHead, AController* By, AActor* Causer)
{
	bForceHeadshot = bHead;
	const FPointDamageEvent Event(Damage, FHitResult(), Dir, UDamageType::StaticClass());
	const float Dealt = TakeDamage(Damage, Event, By, Causer);
	bForceHeadshot = false;
	return Dealt;
}

UStaticMesh* AEnemyBase::Shape(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
}

UMaterialInterface* AEnemyBase::LakeMaterial(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Lake/Materials/%s.%s"), Name, Name));
}

UMaterialInterface* AEnemyBase::Tinted(UMaterialInterface* Base, const FLinearColor& Tint)
{
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	if (OutlinedMaterials.Contains(Base))
	{
		OutlinedMaterials.Add(M);
	}
	return M;
}

USceneComponent* AEnemyBase::Pivot(USceneComponent* Parent, const FVector& Loc, const FRotator& Rot)
{
	USceneComponent* C = NewObject<USceneComponent>(this);
	C->SetupAttachment(Parent);
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->RegisterComponent();
	return C;
}

UStaticMeshComponent* AEnemyBase::Part(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Material, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot, bool bHitbox)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	if (Material)
	{
		C->SetMaterial(0, Material);
	}
	C->SetRelativeLocation(Loc);
	C->SetRelativeRotation(Rot);
	C->SetRelativeScale3D(SizeCm / 100.f);
	if (bHitbox)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		// Moving parts, not ground: traces for the ground (a giant's feet, footsteps) must not land on them.
		C->SetCollisionObjectType(ECC_WorldDynamic);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Hitboxes.Add(C);
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	C->RegisterComponent();
	if (bHitbox && Mesh && Mesh->GetName().Contains(TEXT("Sphere")) && SizeCm.GetMin() < SizeCm.GetMax() * 0.98f)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		USphereComponent* Rough = NewObject<USphereComponent>(this);
		Rough->SetupAttachment(C);
		Rough->SetUsingAbsoluteScale(true);
		Rough->SetSphereRadius(SizeCm.GetMax() * 0.5f * Parent->GetComponentScale().GetMax() * 1.45f, false); // (a slime stretches)
		Rough->SetGenerateOverlapEvents(false);
		Rough->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Rough->SetCollisionObjectType(ECC_WorldDynamic);
		Rough->SetCollisionResponseToAllChannels(ECR_Ignore);
		Rough->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Rough->SetCanEverAffectNavigation(false);
		Rough->RegisterComponent();
		RoughHitboxes.Add(Rough);
	}

	if (bDrawOutlines && OutlineMaterial && Material && OutlinedMaterials.Contains(Material) && WantsOutline(SizeCm))
	{
		// Same shape and transform; M_Outline inflates it in the vertex shader, and reversed culling draws only its
		// back faces, so it shows only as a rim round the part (and round the parts in front of others).
		UStaticMeshComponent* O = NewObject<UStaticMeshComponent>(this);
		O->bReverseCulling = true;
		O->SetupAttachment(Parent);
		O->SetStaticMesh(Mesh);
		O->SetMaterial(0, OutlineMaterial);
		O->SetRelativeLocation(Loc);
		O->SetRelativeRotation(Rot);
		O->SetRelativeScale3D(SizeCm / 100.f);
		O->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		O->SetCastShadow(false);
		// The vertex shader pushes it out by up to tens of cm when far away: keep it from being culled early.
		O->SetBoundsScale(3.f);
		O->RegisterComponent();
		Outlines.Add(O);
	}
	return C;
}

// ------------------------------------------------------------------ carried by a flyer

void AEnemyBase::PickUp(AActor* InCarrier)
{
	Carrier = InCarrier;
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	// Its carrier flies with it held close: they must not push each other.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

void AEnemyBase::Release(const FVector& Velocity)
{
	if (!Carrier.IsValid() && !IsDead())
	{
		return;
	}
	Carrier.Reset();
	if (IsDead())
	{
		bCorpseFalling = true;
		CorpseVelocity = Velocity;
		return;
	}
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = Velocity;
	OnReleased();
}

void AEnemyBase::ApplyDifficultyHealth()
{
	if (bDifficultyApplied || IsDead() || !HasAuthority())
	{
		return;
	}
	bDifficultyApplied = true;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const float Scale = FGameSettings::Get().DifficultyScale() * (GM ? GM->EnemyHealthFactor() : 1.f);
	if (!FMath::IsNearlyEqual(Scale, 1.f, 0.001f))
	{
		MaxHealth = FMath::Max(1.f, MaxHealth * Scale);
		Health = FMath::Max(1.f, Health * Scale);
	}
	UE_LOG(LogTemp, Verbose, TEXT("%s: %.0f health (x%.2f)"), *GetName(), MaxHealth, Scale);
}

void AEnemyBase::StartFleeing(const FVector& AwayFrom)
{
	if (IsDead())
	{
		return;
	}
	bFleeing = true;
	bHidingInHut = false;
	FleeOrigin = AwayFrom;
}

void AEnemyBase::IgnoreBoundary()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (UPrimitiveComponent* Boundary = Lake ? Lake->GetBoundary() : nullptr)
	{
		GetCapsuleComponent()->IgnoreComponentWhenMoving(Boundary, true);
		Boundary->IgnoreActorWhenMoving(this, true);
	}
}

void AEnemyBase::EnterFromWoods(const FVector2D& EntryXY)
{
	bEntering = true;
	EntryPoint = EntryXY;
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		// (two flying side by side, a slanting edge: the point could lie at the wall or even outside it)
		const FVector2D Origin(Lake->GetActorLocation());
		EntryPoint = Origin + Lake->GetTerrain().MovedInside((EntryXY - Origin) / 100.f, BoundaryRoom() + EntryReached + 0.3f) * 100.f;
	}
	EnterTime = 0.f;
	EnterGiveUp = FMath::Max(10.f, 5.f * FVector2D::Distance(FVector2D(GetActorLocation()), EntryXY) / FMath::Max(100.f, GetCharacterMovement()->MaxWalkSpeed));
	IgnoreBoundary();
}

float AEnemyBase::BoundaryRoom() const
{
	return GetCapsuleComponent()->GetScaledCapsuleRadius() / 100.f + 0.5f + 0.3f; // half the wall's thickness, a little to spare
}

void AEnemyBase::TickEntering(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!bEntering || bFleeing || IsDead() || !Lake)
	{
		return;
	}
	EnterTime += IsCarried() ? 0.f : DeltaSeconds;
	if (EnterTime > EnterGiveUp)
	{
		// Held up by something out there: it is in anyway.
		const bool bFlies = GetCharacterMovement()->IsFlying();
		const float Z = Lake->GetGroundZ(EntryPoint) + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 20.f;
		SetActorLocation(FVector(EntryPoint, bFlies ? FMath::Max(Z, GetActorLocation().Z) : Z), false, nullptr, ETeleportType::TeleportPhysics);
	}
	const FVector2D Me(GetActorLocation());
	const FVector2D Metres = (Me - FVector2D(Lake->GetActorLocation())) / 100.f;
	// The wall is solid for it again only once its whole body is inside: shut out, it slid round the map along the wall for good.
	const float Clear = Lake->GetTerrain().ClearOfBoundary(Metres);
	if (Clear > BoundaryRoom() && (Clear > 2.f || FVector2D::Distance(Me, EntryPoint) < EntryReached * 100.f))
	{
		bEntering = false;
		if (UPrimitiveComponent* Boundary = Lake->GetBoundary())
		{
			GetCapsuleComponent()->IgnoreComponentWhenMoving(Boundary, false);
			Boundary->IgnoreActorWhenMoving(this, false);
		}
	}
}

void AEnemyBase::StartHidingInHut(const FVector& InsidePos)
{
	if (IsDead())
	{
		return;
	}
	bFleeing = true;
	bHidingInHut = true;
	HutHideTarget = InsidePos;
}

void AEnemyBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bDifficultyApplied && !IsDead() && HasAuthority())
	{
		ApplyDifficultyHealth();
	}
	TickEntering(DeltaSeconds);
	TickWading(DeltaSeconds);
	if (bConfused)
	{
		UpdateConfusionStars(DeltaSeconds);
	}
	if (!bCorpseFalling)
	{
		return;
	}
	// A body dropped from the air: falls under gravity until it lies on the ground (or floats on the water).
	CorpseVelocity.Z -= 980.f * DeltaSeconds;
	const FVector Before = GetActorLocation();
	FVector P = Before + CorpseVelocity * DeltaSeconds;
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		const float Floor = FMath::Max(Lake->GetFloorZ(FVector(P.X, P.Y, Before.Z - Half)), Lake->GetWaterZ()) + Half;
		if (P.Z <= Floor)
		{
			P.Z = Floor;
			bCorpseFalling = false;
		}
	}
	else if (P.Z < -100000.f)
	{
		bCorpseFalling = false;
	}
	SetActorLocation(P);
}

void AEnemyBase::TickWading(float DeltaSeconds)
{
	if (!CanWade() || IsDead() || IsCarried() || !HasAuthority())
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const FVector L = GetActorLocation();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (!Lake || (!bWading && !Lake->IsOverWater(FVector2D(L))))
	{
		return;
	}
	const float WaterZ = Lake->GetWaterZ(), FloatFeetZ = WaterZ - WadeSunk * 2.f * Half;
	auto Bed = [&](const FVector& At) { return FMath::Max(Lake->GetGroundZ(FVector2D(At)), WaterZ - FLakeTerrain::LakeFloorDepth * 100.f); };
	const FVector Way = Move->GetCurrentAcceleration().GetSafeNormal2D();
	const bool bHeldUp = L.Z - Half < WaterZ - 10.f && Bed(L) > WaterZ - 200.f && !Way.IsNearlyZero() && GetVelocity().Size2D() < 80.f && FlinchTime <= 0.f && Move->MovementMode != MOVE_Falling;
	BankTime = bHeldUp ? BankTime + DeltaSeconds : 0.f;
	if (BankTime > 0.35f)
	{
		BankTime = 0.f;
		bWading = false;
		LaunchCharacter(Way * 350.f + FVector(0, 0, 560.f), true, true); // 1.6 m up
		return;
	}
	if (!bWading)
	{
		const bool bWalksOrSinks = Move->MovementMode == MOVE_Walking || (Move->MovementMode == MOVE_Falling && Move->Velocity.Z <= 0.f);
		if (!bWalksOrSinks || L.Z - Half > FloatFeetZ || Bed(L) > FloatFeetZ - 5.f)
		{
			return; // (on its feet: shallow, or tall enough; or up on the pier)
		}
		bWading = true;
		Move->SetMovementMode(MOVE_Flying);
	}
	else if (Bed(L) > FloatFeetZ + 10.f || Move->MovementMode != MOVE_Flying)
	{
		bWading = false;
		if (Move->MovementMode == MOVE_Flying)
		{
			Move->SetMovementMode(MOVE_Falling); // finds its feet on the bank
		}
		return;
	}
	Move->MaxFlySpeed = Move->MaxWalkSpeed * WadeSpeed;
	Move->BrakingDecelerationFlying = 1500.f;
	Move->Velocity.Z = 0.f;
	// At the surface, over the rising bank ahead.
	const float WantZ = FMath::Max(FloatFeetZ, Bed(L + GetVelocity().GetSafeNormal2D() * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 20.f)) + 5.f) + Half;
	SetActorLocation(FVector(L.X, L.Y, FMath::FInterpConstantTo(L.Z, WantZ, DeltaSeconds, 260.f)), true);
}

// ------------------------------------------------------------------ confused

void AEnemyBase::Confuse()
{
	if (bConfused || IsDead())
	{
		return;
	}
	bConfused = true;
	Tags.AddUnique(Friendly::Tag); // green crosshair
	Target.Reset();
	SenseTimer = 0.f;
	UStaticMesh* Ball = Shape(TEXT("Sphere"));
	UMaterialInterface* Emissive = LakeMaterial(TEXT("M_Emissive"));
	if (Ball && Emissive)
	{
		UMaterialInstanceDynamic* Pink = UMaterialInstanceDynamic::Create(Emissive, this);
		Pink->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.1f, 0.02f, 0.5f));
		const float Size = FMath::Clamp(GetSimpleCollisionHalfHeight() * 0.16f, 12.f, 70.f);
		for (int32 i = 0; i < 4; ++i)
		{
			ConfusionStars.Add(Part(GetRootComponent(), Ball, Pink, FVector::ZeroVector, FVector(Size)));
			ConfusionStars.Last()->SetCastShadow(false);
		}
	}
	UpdateConfusionStars(0.f);
	OnConfused();
}

void AEnemyBase::UpdateConfusionStars(float DeltaSeconds)
{
	ConfusionTime += DeltaSeconds;
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const float Ring = FMath::Max(Half * 0.45f, 28.f);
	for (int32 i = 0; i < ConfusionStars.Num(); ++i)
	{
		const float A = ConfusionTime * 4.f + UE_TWO_PI * i / ConfusionStars.Num();
		ConfusionStars[i]->SetRelativeLocation(FVector(FMath::Cos(A) * Ring, FMath::Sin(A) * Ring, Half * 1.2f + 25.f + 6.f * FMath::Sin(A * 2.f)));
		ConfusionStars[i]->SetVisibility(!IsDead());
	}
}

AEnemyBase* AEnemyBase::PickEnemyTarget() const
{
	AEnemyBase* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsDead() || It->IsConfused() || It->IsCarried())
		{
			continue;
		}
		const float Score = ConfusionRules::Score(GetActorLocation(), It->GetActorLocation());
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = *It;
		}
	}
	return Best;
}

// ------------------------------------------------------------------ senses and movement

APawn* AEnemyBase::GetTarget() const
{
	if (bConfused)
	{
		return Target.Get(); // never the player
	}
	if (APawn* T = Target.Get())
	{
		return T;
	}
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

bool AEnemyBase::IsTargetAlive(const APawn* T)
{
	if (const AFPSCharacter* P = Cast<AFPSCharacter>(T))
	{
		return !P->IsDead();
	}
	if (const AAllyFighter* A = Cast<AAllyFighter>(T))
	{
		return !A->IsDead();
	}
	if (const AAllyGunner* G = Cast<AAllyGunner>(T))
	{
		return !G->IsDead();
	}
	if (const AEnemyBase* E = Cast<AEnemyBase>(T))
	{
		return !E->IsDead(); // (one side of a fight with a confused enemy)
	}
	return T != nullptr;
}

void AEnemyBase::UpdateSense(float DeltaSeconds, float EyeHeight, bool bDirect)
{
	SenseTimer -= DeltaSeconds;
	if (SenseTimer > 0.f && !(bConfused && Target.IsValid() && !IsTargetAlive(Target.Get())))
	{
		return;
	}
	SenseTimer = 0.25f;
	// Go for whoever is nearest: the player or a living ally (the fighter, the machine gunner; the hired soldier is left
	// alone).
	// Multiplayer: the nearest living player of the two.
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* P = It->Get() ? It->Get()->GetPawn() : nullptr;
		if (P && IsTargetAlive(P) && (!PlayerPawn || !IsTargetAlive(PlayerPawn)
			|| FVector::DistSquared(P->GetActorLocation(), GetActorLocation()) < FVector::DistSquared(PlayerPawn->GetActorLocation(), GetActorLocation())))
		{
			PlayerPawn = P;
		}
	}
	APawn* Chosen = PlayerPawn;
	APawn* const Allies[] = { AAllyFighter::Find(GetWorld()), AAllyGunner::Find(GetWorld()) };
	for (APawn* Ally : Allies)
	{
		if (PrefersPlayer() && Chosen && IsTargetAlive(Chosen))
		{
			break;
		}
		if (Ally && (!Chosen || !IsTargetAlive(Chosen)
			|| FVector::DistSquared(Ally->GetActorLocation(), GetActorLocation()) < FVector::DistSquared(Chosen->GetActorLocation(), GetActorLocation())))
		{
			Chosen = Ally;
		}
	}
	if (bConfused)
	{
		Chosen = PickEnemyTarget();
	}
	else
	{
		// A confused enemy fights for the player: gone for like an ally.
		for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
		{
			if (PrefersPlayer() && Chosen && IsTargetAlive(Chosen))
			{
				break;
			}
			if (It->IsConfused() && !It->IsDead() && *It != this && (!Chosen || !IsTargetAlive(Chosen)
				|| FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FVector::DistSquared(Chosen->GetActorLocation(), GetActorLocation())))
			{
				Chosen = *It;
			}
		}
	}
	Target = Chosen;
	const APawn* Player = Chosen;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Player)
	{
		bLineOfSight = false;
		return;
	}
	// Line of sight from the eyes to the player's eyes (trees and the house block it).
	const FVector From = GetActorLocation() + FVector(0, 0, EyeHeight);
	const FVector To = Player->GetPawnViewLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemySight), false, this);
	bLineOfSight = !GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params) || Hit.GetActor() == Player;
	bWaitsToSee &= !(bLineOfSight && IsTargetAlive(Player) && FVector::Dist(From, To) < SeesWithinCm);

	// Route: through the Grand Castle's (or the Big Castle's) doorways and up its stairs; around the lake when the straight line crosses water
	// (unless flying).
	bWalledOff = false;
	if (Lake && (Lake->IsGrandCastle() || Lake->IsBigCastle()))
	{
		RouteThroughGrandCastle(*Lake, Lake->ToMetres(Player->GetActorLocation() - FVector(0, 0, Player->GetSimpleCollisionHalfHeight())));
		SenseTimer = bLineOfSight || WayMetres < 25.f ? 0.12f : 0.25f; // corners come up fast in there
	}
	else if (Lake && Lake->IsLabyrinth())
	{
		SenseTimer = 0.1f; // a turn every 5 m
		const FLabyrinthNav& Nav = Lake->GetLabyrinthNav();
		const FVector Me = Lake->ToMetres(GetActorLocation()), Goal = Lake->ToMetres(Player->GetActorLocation());
		if (Kind == EEnemyKind::Flyer)
		{
			FVector Next;
			Waypoint = Nav.NextFlyPoint(Me, Goal, Next, &MazeSteps) ? FVector2D(Lake->GetActorLocation() + Next * 100.f) : FVector2D(Player->GetActorLocation());
		}
		else
		{
			const FVector Feet = Me - FVector(0, 0, GetSimpleCollisionHalfHeight() / 100.f), GoalFeet = Goal - FVector(0, 0, Player->GetSimpleCollisionHalfHeight() / 100.f);
			Waypoint = FVector2D(Lake->GetActorLocation()) + Nav.NextPoint(Feet, GoalFeet, GetSimpleCollisionRadius() / 100.f, &MazeSteps) * 100.f;
		}
	}
	else if (Lake && !bDirect)
	{
		const FVector2D Origin(Lake->GetActorLocation());
		const FVector2D Me = (FVector2D(GetActorLocation()) - Origin) / 100.f;
		const FVector2D Goal = (FVector2D(Player->GetActorLocation()) - Origin) / 100.f;
		// (a giant is too wide for the pier: he walks up beside it)
		auto IsOnDeck = [&](const APawn* P) { return Lake->IsOnPier(FVector2D(P->GetActorLocation())) && P->GetActorLocation().Z > Lake->GetActorLocation().Z + FLakeTerrain::PierDeckZMetres * 100.f; };
		Waypoint = Origin + (IsOnDeck(Player) && GetSimpleCollisionRadius() < 70.f ? EnemyNav::PierWaypoint(Lake->GetTerrain(), Me, Goal, IsOnDeck(this))
			: EnemyNav::NextWaypoint(Lake->GetTerrain(), Me, Goal, true, GetSimpleCollisionRadius() / 100.f + 0.25f)) * 100.f;
		if (RouteThroughLakeCastle())
		{
			SenseTimer = FMath::Min(SenseTimer, 0.12f); // doorways and stairs come up fast in there
		}
	}
	else
	{
		Waypoint = FVector2D(Player->GetActorLocation());
		if (Lake && Kind != EEnemyKind::Flyer) // (they have their own way, TickFlyer)
		{
			// Straight across the lake (the tallest giants, the crocodile, mosquitoes), but not into the castle's walls.
			const FVector2D Origin(Lake->GetActorLocation()), Goal = (Waypoint - Origin) / 100.f;
			Waypoint = Origin + EnemyNav::RoundLakeCastle(Lake->GetTerrain(), (FVector2D(GetActorLocation()) - Origin) / 100.f, Goal, Goal, GetSimpleCollisionRadius() / 100.f + 0.25f) * 100.f;
		}
	}
}

void AEnemyBase::RouteThroughGrandCastle(const ALakeWorld& Lake, const FVector& ToFeetM)
{
	const FVector Feet = Lake.ToMetres(GetActorLocation()) - FVector(0, 0, Kind == EEnemyKind::Flyer ? GrandSurvival::FlyHeightM : GetSimpleCollisionHalfHeight() / 100.f);
	const bool bWide = Kind != EEnemyKind::Flyer && GetSimpleCollisionRadius() > 45.f;
	const FGrandCastleNav::FStep Step = Lake.IsBigCastle() ? Lake.GetBigCastleNav().Next(Feet, ToFeetM) : Lake.GetGrandCastleNav().Next(Feet, ToFeetM, bWide);
	bWalledOff = Step.bWalledOff;
	WayMetres = Step.Way;
	WayPoint3D = Lake.GetActorLocation() + Step.Point * 100.f;
	Waypoint = FVector2D(WayPoint3D);
}

bool AEnemyBase::RouteThroughLakeCastle()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* To = GetTarget();
	if (!Lake || !To || !Lake->GetTerrain().HasLakeCastle())
	{
		return false;
	}
	const FLakeTerrain::FFrame Frame = Lake->GetTerrain().LakeCastleFrame();
	const FVector Origin = Lake->GetActorLocation();
	auto Feet = [&](const APawn* P)
	{
		const ACharacter* C = Cast<ACharacter>(P);
		const FVector M = (P->GetActorLocation() - Origin) / 100.f;
		return FVector(Frame.ToLocal(FVector2D(M)), M.Z - (C ? C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / 100.f : 0.9f) - Lake->GetTerrain().LakeCastleBaseZ());
	};
	const FVector Me = Feet(this), Goal = Feet(To);
	if (!LakeCastleNav::Applies(Me, Goal))
	{
		return false;
	}
	const FVector2D Next = LakeCastleNav::WalkPoint(Me, Goal, FMath::Max(LakeCastleNav::BodyMetres, GetSimpleCollisionRadius() / 100.f + 0.25f));
	Waypoint = FVector2D(Origin) + Frame.ToWorld(Next.X, Next.Y) * 100.f;
	return true;
}

FEnemySense AEnemyBase::SensePlayer() const
{
	const APawn* Player = GetTarget();
	FEnemySense In;
	In.bPlayerAlive = IsTargetAlive(Player) && !bWaitsToSee; // (nobody to go for yet)
	if (Player)
	{
		In.DistanceToPlayer = FVector::Dist(Player->GetActorLocation(), GetActorLocation());
		In.HorizontalDistance = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
		In.VerticalDistance = FMath::Abs(Player->GetActorLocation().Z - GetActorLocation().Z);
		if (const AEnemyBase* Other = Cast<AEnemyBase>(Player))
		{
			// Another enemy (a confused one's fight) can be far bigger than the player the attack ranges are made for:
			// measured to the nearest part of its body.
			const float R = Other->GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = Other->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector C = Other->GetActorLocation(), Me = GetActorLocation();
			const FVector P(C.X, C.Y, FMath::Clamp(Me.Z, C.Z - FMath::Max(0.f, Half - 90.f), C.Z + FMath::Max(0.f, Half - 90.f)));
			const float Fat = FMath::Max(0.f, R - 34.f);
			In.DistanceToPlayer = FMath::Max(0.f, FVector::Dist(P, Me) - Fat);
			In.HorizontalDistance = FMath::Max(0.f, FVector::Dist2D(P, Me) - Fat);
			In.VerticalDistance = FMath::Abs(P.Z - Me.Z);
		}
	}
	In.bLineOfSight = bLineOfSight;
	if (!bLineOfSight && Player)
	{
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsLabyrinth())
		{
			const float Way = (MazeSteps < 0 ? 100 : MazeSteps) * LabyrinthLayout::CellSizeM * 100.f;
			In.DistanceToPlayer = FMath::Max(In.DistanceToPlayer, Way);
		}
		else if (Lake && (Lake->IsGrandCastle() || Lake->IsBigCastle()) && !Player->IsA<AEnemyBase>())
		{
			// (Near the way's end the grid is coarser than an arm's length.)
			In.DistanceToPlayer = FMath::Max(In.DistanceToPlayer, WayMetres < 0.f ? 5000.f : WayMetres * 100.f - 150.f);
		}
	}
	return In;
}

void AEnemyBase::WalkToWaypoint(float DeltaSeconds, float SidestepStrength, float TurnDegrees)
{
	if (FlinchTime > 0.f)
	{
		return;
	}
	const FVector2D& Goal = bEntering && !bFleeing ? EntryPoint : Waypoint; // (out of the fog first)
	FVector Dir = FVector(Goal - FVector2D(GetActorLocation()), 0.f).GetSafeNormal().RotateAngleAxis(TurnDegrees, FVector::UpVector);
	// Unstick: if walking into a tree trunk or wall, sidestep for a moment. Held up in the same place for long (a brute stood in the corner
	// between two big stones for good): back out of there and further round each time, now to one side, now to the other.
	if (FVector2D::Distance(HeldAt, FVector2D(GetActorLocation())) > HeldWithinCm)
	{
		HeldAt = FVector2D(GetActorLocation());
		HeldFor = 0.f;
	}
	HeldFor += DeltaSeconds;
	// (Not one that paces to and fro in the Labyrinth until it sees the player: it is never far from HeldAt, turns round by itself
	// when held up, and backing out took it out of its two cells.)
	const bool bPocket = HeldFor > 4.f && !bWaitsToSee;
	if (SidestepTime > 0.f)
	{
		SidestepTime -= DeltaSeconds;
		const FVector Across = FVector::CrossProduct(FVector::UpVector, Dir) * SidestepSign;
		Dir = (bPocketStep ? Across - Dir * 0.6f : Dir + Across * SidestepStrength).GetSafeNormal();
	}
	else if (GetVelocity().Size2D() < 40.f)
	{
		StuckTime += DeltaSeconds;
		if (StuckTime > 0.6f)
		{
			StuckTime = 0.f;
			bPocketStep = bPocket;
			SidestepTime = bPocket ? FMath::Min(0.6f + HeldFor * 0.15f, 3.5f) : 0.9f;
			SidestepSign = bPocket ? -SidestepSign : FMath::RandBool() ? 1.f : -1.f;
			// Held up by a red barrel: hits it out of the way (the last thing it does), so barrels never shut anybody out.
			const FVector Low = GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() - 50.f);
			ABarrel::StrikeAlong(GetWorld(), Low, Low + Dir * (GetSimpleCollisionRadius() + 20.f), 10.f);
		}
	}
	else
	{
		StuckTime = 0.f;
	}
	AddMovementInput(Dir, 1.f);
}

void AEnemyBase::TurnTowardsPlayer(float DeltaSeconds, float Speed)
{
	if (const APawn* Player = GetTarget())
	{
		const FRotator Want = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation();
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, Speed));
	}
}

bool AEnemyBase::PlayerInFront(float MinDot) const
{
	const APawn* Player = GetTarget();
	if (!Player)
	{
		return false;
	}
	const FVector ToPlayer = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	return FVector::DotProduct(GetActorForwardVector(), ToPlayer) > MinDot;
}

void AEnemyBase::HurtPlayer(float Damage)
{
	if (bFleeing)
	{
		return;
	}
	APawn* Player = GetTarget();
	if (Player && HasClearReach(Player))
	{
		if (bConfused)
		{
			Damage *= ConfusionRules::DamageFactor;
		}
		const float Scaled = Damage >= 5000.f ? Damage : FMath::Max(1.f, Damage * FGameSettings::Get().DifficultyScale());
		UGameplayStatics::ApplyDamage(Player, Scaled, GetController(), this, UDamageType::StaticClass());
		ABarrel::StrikeAlong(GetWorld(), GetActorLocation(), Player->GetActorLocation(), 10.f); // (a red barrel between the two is hit as well)
	}
}

bool AEnemyBase::HasClearReach(const AActor* Victim) const
{
	// Melee (stab, bash, club, claw, bite) only lands when nothing solid is in between: no hits through the house
	// walls or floor, a wall-gun wall, a tree trunk or a rock, nor from behind another creature standing at one.
	return Cover::CanReach(this, Victim);
}

// ------------------------------------------------------------------ damage

bool AEnemyBase::TraceShot(const UWorld* World, FHitResult& Hit, const FVector& From, const FVector& To, const FCollisionQueryParams& Params)
{
	FCollisionQueryParams Past = Params;
	FHitResult Next;
	FVector End = To;
	bool bBody = false;
	Hit = FHitResult(From, To);
	while (World && World->LineTraceSingleByChannel(Next, From, End, ECC_Visibility, Past))
	{
		Next.TraceEnd = To;
		const AEnemyBase* Enemy = Cast<AEnemyBase>(Next.GetActor());
		if (!Enemy)
		{
			Hit = Next;
			return true;
		}
		FVector At = Next.ImpactPoint;
		if (Enemy->IsBodyCrossed(From, End, 0.f, &At))
		{
			Next.ImpactPoint = At; // (the blood comes out of the body, not out of the air in front of it)
			Hit = Next;
			End = At; // (its rough hitbox reaches further than the body: is there a wall or another one in between?)
			bBody = true;
		}
		Past.AddIgnoredActor(Enemy);
	}
	return bBody;
}

namespace EnemyBaseLocal
{
	/** How far along From -> To (0..1) the line comes into the part (the engine's basic shapes, ExtraCm bigger); < 0 = never. */
	double EntersPart(const UPrimitiveComponent& Part, const FVector& From, const FVector& To, float ExtraCm)
	{
		const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(&Part);
		const UStaticMesh* Mesh = C ? C->GetStaticMesh() : nullptr;
		if (!Mesh)
		{
			return -1.0;
		}
		const FTransform T = C->GetComponentTransform();
		const FBox Box = Mesh->GetBoundingBox();
		const FVector Half = Box.GetExtent() * T.GetScale3D().GetAbs() + FVector(ExtraCm);
		if (Half.GetMin() < 0.01)
		{
			return -1.0;
		}
		// Squeezed so that the shape is 1 big from its middle to each side.
		auto Local = [&](const FVector& P) { return (T.InverseTransformPositionNoScale(P) - Box.GetCenter() * T.GetScale3D()) / Half; };
		const FVector A = Local(From), D = Local(To) - A;
		const bool bCube = Mesh->GetName().Contains(TEXT("Cube")), bBall = Mesh->GetName().Contains(TEXT("Sphere"));
		double In = 0.0, Out = 1.0;
		auto Between = [&](double Start, double Step) // -1 .. 1 along one side
		{
			if (FMath::Abs(Step) < 1.e-9)
			{
				Out = FMath::Abs(Start) > 1.0 ? -1.0 : Out;
				return;
			}
			const double P = (-1.0 - Start) / Step, Q = (1.0 - Start) / Step;
			In = FMath::Max(In, FMath::Min(P, Q));
			Out = FMath::Min(Out, FMath::Max(P, Q));
		};
		auto Round = [&](const FVector& S, const FVector& Step) // within 1 of the middle
		{
			const double K = Step | Step, B = S | Step, Rest = (S | S) - 1.0, Root = B * B - K * Rest;
			if (Root < 0.0 || (K < 1.e-12 && Rest > 0.0))
			{
				Out = -1.0;
			}
			else if (K >= 1.e-12)
			{
				In = FMath::Max(In, (-B - FMath::Sqrt(Root)) / K);
				Out = FMath::Min(Out, (-B + FMath::Sqrt(Root)) / K);
			}
		};
		if (bBall)
		{
			Round(A, D);
		}
		else if (bCube)
		{
			Between(A.X, D.X);
			Between(A.Y, D.Y);
			Between(A.Z, D.Z);
		}
		else // a cylinder (or a cone, near enough)
		{
			Round(FVector(A.X, A.Y, 0.0), FVector(D.X, D.Y, 0.0));
			Between(A.Z, D.Z);
		}
		return In <= Out ? In : -1.0;
	}

	double EntersAny(TConstArrayView<TObjectPtr<UPrimitiveComponent>> Parts, const FVector& From, const FVector& To, float ExtraCm)
	{
		double First = -1.0;
		for (const UPrimitiveComponent* P : Parts)
		{
			const double At = P ? EntersPart(*P, From, To, ExtraCm) : -1.0;
			First = At >= 0.0 && (First < 0.0 || At < First) ? At : First;
		}
		return First;
	}
}

bool AEnemyBase::IsBodyCrossed(const FVector& From, const FVector& To, float ExtraCm, FVector* OutAt) const
{
	const double At = EnemyBaseLocal::EntersAny(Hitboxes, From, To, ExtraCm);
	if (At >= 0.0 && OutAt)
	{
		*OutAt = FMath::Lerp(From, To, At);
	}
	return At >= 0.0;
}

bool AEnemyBase::IsHeadHit(const FHitResult& Hit) const
{
	const double Length = FVector::Dist(Hit.TraceStart, Hit.TraceEnd);
	if (Length < 1.0)
	{
		return HeadHitboxes.Contains(Hit.GetComponent()); // (not a shot with a way of its own)
	}
	const double Head = EnemyBaseLocal::EntersAny(HeadHitboxes, Hit.TraceStart, Hit.TraceEnd, 0.f);
	return Head >= 0.0 && (Head - EnemyBaseLocal::EntersAny(Hitboxes, Hit.TraceStart, Hit.TraceEnd, 0.f)) * Length <= HeadDepthCm;
}

void AEnemyBase::AlertAlongShot(UWorld* World, const FVector& From, const FVector& To, float WithinCm)
{
	if (!World)
	{
		return;
	}
	for (TActorIterator<AEnemyBase> It(World); It; ++It)
	{
		if (It->IsDead() || !It->HasAuthority())
		{
			continue;
		}
		// From the shot's line to the body's middle line.
		const FVector Mid = It->GetActorLocation(), Half(0, 0, It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		FVector OnShot, OnBody;
		FMath::SegmentDistToSegmentSafe(From, To, Mid - Half, Mid + Half, OnShot, OnBody);
		if (FVector::DistSquared(OnShot, OnBody) <= FMath::Square(WithinCm))
		{
			It->OnAlerted();
		}
	}
}

float AEnemyBase::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead() || DamageAmount <= 0.f || !HasAuthority())
	{
		return 0.f; // (a joined phone's copy: the host deals the damage, see AFPSCharacter::ServerHitEnemy)
	}
	const AFPSCharacter* ByPlayer = Cast<AFPSCharacter>(DamageCauser);
	if (!ByPlayer && DamageCauser)
	{
		ByPlayer = Cast<AFPSCharacter>(DamageCauser->GetInstigator());
	}
	if (!ByPlayer && EventInstigator)
	{
		ByPlayer = Cast<AFPSCharacter>(EventInstigator->GetPawn());
	}
	bLastHitByPlayer = ByPlayer || Cast<APlayerController>(EventInstigator) != nullptr;
	bHurtByPlayer |= bLastHitByPlayer;
	float Amount = DamageAmount * (ByPlayer ? ByPlayer->GetRage().Factor() * ByPlayer->GetFuryFactor() : 1.f); // (every way the player hurts anything)
	bool bHeadshot = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		if (bForceHeadshot || IsHeadHit(Point.HitInfo))
		{
			bHeadshot = true;
			Amount *= Rewards::HeadshotMultiplier;
		}
	}
	AlertAround(GetWorld(), GetActorLocation(), HurtAlertCm);
	bWaitsToSee = false;
	Health = FMath::Max(0.f, Health - Amount);
	bKilledByHeadshot = bHeadshot && IsDead();
	FlinchTime = 0.2f;
	PlayHurtSound(Amount);
	Bleed(DamageCauser);
	OnHurt(Amount);
	if (IsDead())
	{
		Die();
	}
	return Amount;
}

void AEnemyBase::Bleed(const AActor* By)
{
	const AEnemyBase* Enemy = Cast<AEnemyBase>(By);
	if (!Enemy && By)
	{
		Enemy = Cast<AEnemyBase>(By->GetInstigator()); // its arrow or spear
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Enemy || Enemy == this || Now - LastBleedTime < 0.2) // (fire and the mosquito hurt many times a second)
	{
		return;
	}
	LastBleedTime = Now;
	AShotEffects* Fx = AShotEffects::Get(GetWorld());
	if (!Fx)
	{
		return;
	}
	// On the side of the body the blow came from, at its height, sticking out a little so that the body doesn't hide it.
	const FVector C = GetActorLocation(), From = By->GetActorLocation();
	const float Half = GetSimpleCollisionHalfHeight();
	const FVector Side = (From - C).GetSafeNormal2D();
	Fx->SpawnBloodSpray(FVector(C.X, C.Y, FMath::Clamp(From.Z, C.Z - Half * 0.4f, C.Z + Half * 0.6f)) + Side * GetSimpleCollisionRadius(),
		Side + FVector(0, 0, 0.4f), FMath::Clamp(Half / 90.f, 1.f, 4.5f));
}

void AEnemyBase::PlayHurtSound(float Damage)
{
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	if (!Audio)
	{
		return;
	}
	if (IsWooden())
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Wall, GetAimPoint());
		return;
	}
	const EVoiceKind Voice = Kind == EEnemyKind::Giant || Kind == EEnemyKind::Tree || Kind == EEnemyKind::Sentinel || Kind == EEnemyKind::Crocodile ? EVoiceKind::Giant
		: Kind == EEnemyKind::Snake || Kind == EEnemyKind::Anaconda ? EVoiceKind::Snake : EVoiceKind::Creature;
	const FVector Mouth = GetAimPoint();
	if (IsDead())
	{
		Audio->PlayDeathYell(Voice, Mouth); // "Aaaahgh!"
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastGruntTime >= EnemySounds::GruntCooldown && EnemySounds::ShouldGrunt(Voice, Damage, Health, MaxHealth))
	{
		LastGruntTime = Now;
		Audio->PlayHurt(Voice, Mouth);
	}
}

void AEnemyBase::Die()
{
	DeathTime = GetWorld()->GetTimeSeconds();
	const FVector Moving = GetVelocity();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (const TArray<TObjectPtr<UPrimitiveComponent>>* Boxes : { &Hitboxes, &RoughHitboxes })
	{
		for (UPrimitiveComponent* P : *Boxes)
		{
			P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	if (HasAuthority())
	{
		SetLifeSpan(8.f); // (a joined phone's copy goes when the host's does)
	}
	if (Carrier.IsValid())
	{
		// Shot while being carried: the body drops.
		Carrier.Reset();
		bCorpseFalling = true;
		CorpseVelocity = FVector::ZeroVector;
	}
	else if (FallsWhenKilled())
	{
		// Killed in the air (a flyer): drops out of the sky under gravity until it lies on the ground / water.
		bCorpseFalling = true;
		CorpseVelocity = FVector(Moving.X * 0.4f, Moving.Y * 0.4f, FMath::Min(Moving.Z, 0.f));
	}
	if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
	{
		GM->OnEnemyKilled(this);
	}
	OnDeath();
}
