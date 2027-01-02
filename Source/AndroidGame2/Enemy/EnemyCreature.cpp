#include "Enemy/EnemyCreature.h"
#include "Net/UnrealNetwork.h"
#include "Game/Cover.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/GameSettings.h"
#include "Game/GrandSurvivalRules.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/PlayerController.h"
#include "Player/Barrel.h"
#include "Player/Explosives.h"
#include "Game/LakeGameMode.h"
#include "Enemy/GiantStone.h"
#include "Game/BigCastleRules.h"
#include "Game/Survival2Rules.h"
#include "Game/SurvivalRules.h"
#include "World/CastleLayout.h"
#include "World/CastleNav.h"
#include "World/ChickenHut.h"
#include "World/CinematicShadows.h"
#include "World/HutArchers.h"
#include "World/LakeCastleNav.h"
#include "World/LakeCastleRules.h"
#include "Audio/GameAudio.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/SpearProjectile.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "GameFramework/RootMotionSource.h"
#include "Ally/AllyFighter.h"
#include "Ally/AllyGunner.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"
#include "Game/LakeGameState.h"
#include "World/TreeImpostors.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/ShotEffects.h"
#include "Player/SpecialItems.h"
#include "Player/WallBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogCreature, Log, All);

namespace CreatureAnim
{
	/** A shake of the view for players within RangeM of Where only (ShakeViews alone is felt all over the map). */
	inline void ShakeNear(UWorld* World, const FVector& Where, float Strength, float RangeM)
	{
		const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
		const float D = Player ? FVector::Dist(Player->GetActorLocation(), Where) / 100.f : RangeM;
		if (D < RangeM)
		{
			AFPSCharacter::ShakeViews(World, Where, Strength * (1.f - 0.6f * D / RangeM));
		}
	}

	inline float Ease(float A)
	{
		return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f);
	}

	/** The spear stab (user's wish: a big movement): drawn right back, then thrust out with a long step. Degrees and cm of a 1.8 m creature. */
	namespace StabPose
	{
		constexpr float BackArm = -35.f, BackElbow = 118.f, BackLean = 12.f, BackTurn = 35.f, BackCm = 12.f, BackWide = 0.2f;
		constexpr float OutArm = 104.f, OutElbow = 4.f, OutLean = -34.f, OutTurn = -35.f;
		constexpr float StepCm = 45.f, StepHip = 42.f, DropCm = 12.f;
		constexpr float KeepAwayCm = 130.f; // the step ends this far from the one it stabs
	}

	/** Rotation that turns a cylinder/cone (built along +Z) to point from A to B. */
	inline FRotator AlongZ(const FVector& A, const FVector& B)
	{
		return FRotationMatrix::MakeFromZ((B - A).GetSafeNormal()).Rotator();
	}
}
using CreatureAnim::Ease;
using CreatureAnim::ShakeNear;

AEnemyCreature::AEnemyCreature()
{
	GetCapsuleComponent()->InitCapsuleSize(36.f, 90.f); // wide enough for the thick body
	GetCharacterMovement()->MaxWalkSpeed = 360.f;
}

float AEnemyCreature::MaxHealthFor(EEnemyKind K)
{
	switch (K)
	{
	case EEnemyKind::Giant: return SpawnRules::GiantHealth(6.f);
	case EEnemyKind::Flyer: return 90.f;
	default: return 100.f;
	}
}

void AEnemyCreature::SetKind(EEnemyKind NewKind, float GiantHeightMetres)
{
	Kind = NewKind == EEnemyKind::Snake ? EEnemyKind::Spear : NewKind;
	MaxHealth = Health = MaxHealthFor(Kind);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Kind == EEnemyKind::Giant)
	{
		const float Metres = FMath::Clamp(GiantHeightMetres, SpawnRules::GiantMinHeight, SpawnRules::GiantMaxHeight);
		BodyScale = Metres * 100.f / HeightCm;
		GiantMetres = Metres;
		MaxHealth = Health = SpawnRules::GiantHealth(Metres);
		GetCapsuleComponent()->SetCapsuleSize(36.f * BodyScale, 90.f * BodyScale, false);
		Move->MaxStepHeight = 45.f * BodyScale;
		Move->RotationRate = FRotator(0.f, 200.f, 0.f);
		Move->Mass = 2000.f;
		GiantBrain.Reach = 210.f * BodyScale; // bigger giants reach further
	}
	else if (Kind == EEnemyKind::Flyer)
	{
		Move->DefaultLandMovementMode = MOVE_Flying;
		Move->bOrientRotationToMovement = false;
		Move->MaxFlySpeed = FFlyerBrain::FlySpeed;
		Move->BrakingDecelerationFlying = 1600.f;
		Move->MaxAcceleration = 3000.f;
	}
}

void AEnemyCreature::SetVariant(EEnemyVariant NewVariant)
{
	if (Kind != EEnemyKind::Spear || NewVariant == EEnemyVariant::Normal)
	{
		return;
	}
	Variant = NewVariant;
	BodyScale = VariantRules::Scale(Variant);
	MaxHealth = Health = MaxHealthFor(Kind) * VariantRules::HealthFactor(Variant);
	if (Variant == EEnemyVariant::Runner)
	{
		Brain.MakeQuick();
	}
	else
	{
		Brain.AttackMoveSpeed = FCreatureBrain::WalkSpeed; // walks on at its victim while it attacks
	}
	StabDamage *= VariantRules::DamageFactor(Variant);
	BashDamage *= VariantRules::DamageFactor(Variant);
	GetCapsuleComponent()->SetCapsuleSize(36.f * BodyScale, 90.f * BodyScale, false);
	GetCharacterMovement()->MaxStepHeight = 45.f * FMath::Max(1.f, BodyScale);
}

void AEnemyCreature::CarryPassenger(AEnemyBase* InPassenger)
{
	if (Kind != EEnemyKind::Flyer || !InPassenger)
	{
		return;
	}
	Passenger = InPassenger;
	InPassenger->PickUp(this);
}

FVector AEnemyCreature::PassengerThrow(const FVector& From, const FVector& Target, float FallHeightCm)
{
	const FVector2D To = FVector2D(Target - From);
	const float Dist = To.Size();
	const float Seconds = FMath::Sqrt(2.f * FMath::Max(FallHeightCm, 50.f) / 980.f);
	const float Speed = FMath::Min(FMath::Max(Dist - PassengerLandShort, 0.f) / Seconds, 2500.f);
	const FVector2D Dir = Dist > 1.f ? To / Dist : FVector2D::ZeroVector;
	return FVector(Dir * Speed, 0.f);
}

void AEnemyCreature::UpdatePassenger(const FEnemySense& In)
{
	AEnemyBase* P = Passenger.Get();
	if (!P || P->GetCarrier() != this)
	{
		Passenger.Reset();
		return;
	}
	const APawn* Target = GetTarget();
	if (!IsDead() && Target && In.bPlayerAlive && In.HorizontalDistance > PassengerDropRange)
	{
		// Hanging under it.
		const float Below = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 10.f;
		P->SetActorLocationAndRotation(GetActorLocation() - FVector(0.f, 0.f, Below), FRotator(0.f, GetActorRotation().Yaw, 0.f));
		return;
	}
	// Close to its target (or dying): thrown down near it.
	const float Height = P->GetActorLocation().Z - FMath::Max(GroundBelowZ(), 0.f);
	const FVector Velocity = IsDead() || !Target ? GetVelocity() : PassengerThrow(P->GetActorLocation(), Target->GetActorLocation(), Height);
	Passenger.Reset();
	P->Release(Velocity);
	UE_LOG(LogCreature, Log, TEXT("%s drops %s"), *GetName(), *P->GetName());
}

bool AEnemyCreature::PosesNow(const FVector& EyeCm, const FVector& AimDir, bool bAiming, float DeltaSeconds, float& OutSeconds)
{
	const FVector Chest = GetActorLocation() + FVector(0, 0, 40.f);
	bFar = Kind == EEnemyKind::Spear && !bCastleBossBrute && !bHeldForShots && !FTreeImpostorRules::Wants3D(Chest, EyeCm, bAiming, AimDir, FGameSettings::EnemyFarMetres(FGameSettings::Get().Enemies));
	PoseWait += DeltaSeconds;
	OutSeconds = PoseWait;
	if (bFar && PoseWait < FarPoseSeconds)
	{
		return false;
	}
	PoseWait = 0.f;
	return true;
}

void AEnemyCreature::SetFlyerStyle(float HeightMetres, bool bClimbsBack)
{
	FlyerBrain.SetHeight(FMath::Clamp(HeightMetres, SpawnRules::FlyMinHeight, SpawnRules::FlyMaxHeight) * 100.f);
	FlyerBrain.bClimbsBack = bClimbsBack;
}

void AEnemyCreature::BeginPlay()
{
	if (HasAuthority())
	{
		FillNetLook();
	}
	else
	{
		ApplyNetLook();
	}
	Super::BeginPlay();
	PoseWait = bHeldForShots ? 0.f : (GetUniqueID() % 8) / 8.f * FarPoseSeconds; // (a crowd far away doesn't pose all in the same frame)
	if (Kind == EEnemyKind::Flyer)
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		if (!bHeldForShots)
		{
			FlapPhase = FMath::FRandRange(0.f, UE_TWO_PI);
		}
		PrevFlyerYaw = GetActorRotation().Yaw;
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->IsCastle())
		{
			if (UInstancedStaticMeshComponent* Boundary = Lake->GetCastleBoundary())
			{
				// Flyers swoop right over the battlements into the castle while ground pawns stay fenced inside.
				GetCapsuleComponent()->IgnoreComponentWhenMoving(Boundary, true);
				Boundary->IgnoreActorWhenMoving(this, true);
			}
		}
	}
	BuildBody();
	if (bMeleeOnly && BackSpear)
	{
		BackSpear->SetVisibility(false, true); // nothing to throw: only the spear in its hand
	}
	if (Kind == EEnemyKind::Giant)
	{
		StoneThrow.Allowed = bBowGiant ? 0 : FGiantStoneThrow::RollAllowed(FMath::FRand()); // 1, 2 or 3 stones in his life
	}
}

void AEnemyCreature::MakeSurvivor(int32 Level)
{
	bMeleeOnly = true;
	Brain.bHasThrowSpear = false;
	MaxHealth = Health = MaxHealthFor(Kind) * SurvivalRules::HealthScale(Level);
	StabDamage = SurvivalRules::Damage(StabDamage, Level);
	BashDamage = SurvivalRules::Damage(BashDamage, Level);
}

void AEnemyCreature::MakeSurvival2(int32 Wave)
{
	bMeleeOnly = false;
	Brain.bHasThrowSpear = true;
	MaxHealth = Health = MaxHealthFor(Kind) * Survival2Rules::HealthScale(Wave);
	StabDamage = Survival2Rules::Damage(StabDamage, Wave);
	BashDamage = Survival2Rules::Damage(BashDamage, Wave);
}

void AEnemyCreature::MakeBigCastle(int32 Wave)
{
	bMeleeOnly = false;
	Brain.bHasThrowSpear = true;
	MaxHealth = Health = MaxHealthFor(Kind) * BigCastleRules::HealthScale(Wave);
	StabDamage = BigCastleRules::Damage(StabDamage, Wave);
	BashDamage = BigCastleRules::Damage(BashDamage, Wave);
	ArrowDamage = BigCastleRules::Damage(ArrowDamage, Wave);
}

void AEnemyCreature::MakeCastleFlyer(bool bInBigWings, int32 Wave, float InApproachOffsetY, bool bSwift)
{
	bCastleFlyer = true;
	bBigWings = bInBigWings && !bSwift;
	WingScale = bBigWings || bSwift ? CastleSurvivalRules::BigWingScale : CastleSurvivalRules::SmallWingScale;
	MaxHealth = Health = bSwift ? CastleSurvivalRules::SwiftHealth(Wave) : CastleSurvivalRules::WaveHealth(bBigWings, Wave);
	ClawDamage = bSwift ? CastleSurvivalRules::SwiftDamage(Wave) : CastleSurvivalRules::WaveDamage(bBigWings, Wave);
	FlySpeedFactor = bSwift ? CastleSurvivalRules::SwiftSpeedFactor : 1.f;
	bSwiftFlyer = bSwift;
	CastleApproachOffsetY = InApproachOffsetY;
}

void AEnemyCreature::MakeCastleFlyer(const CastleSurvivalRules::FCastleFlyerSpawn& Spec, int32 Wave)
{
	SetFlyerStyle(Spec.FlyHeightM, Spec.bClimbsBack);
	MakeCastleFlyer(Spec.bBigWings, Wave, Spec.ApproachOffsetY, Spec.bSwift);
}

void AEnemyCreature::MakeFireFlyer(int32 Wave)
{
	MakeCastleFlyer(false, Wave);
	bFireFlyer = true;
	MaxHealth = Health = CastleSurvivalRules::FireFlyer::Health(Wave);
	SetFlyerStyle(CastleSurvivalRules::FireFlyer::FlyHeightM, true);
}

void AEnemyCreature::MakeLabyrinthFoe(LabyrinthFoes::EFoe Foe, int32 Number)
{
	using LabyrinthFoes::EFoe;
	switch (Foe)
	{
	case EFoe::Spear:
		SetKind(EEnemyKind::Spear);
		Brain.Alert(); // once they have seen the player (WaitToSee) they run
		break;
	case EFoe::Flyer:
	case EFoe::Fire:
		SetKind(EEnemyKind::Flyer);
		SetFlyerStyle(SpawnRules::FlyMinHeight, Number % 3 != 1); // (every third stays down after a swoop)
		WingScale = LabyrinthFoes::WingScale;
		bFireFlyer = Foe == EFoe::Fire;
		break;
	case EFoe::Giant:
		SetKind(EEnemyKind::Giant, LabyrinthFoes::GiantMetres);
		break;
	default:
		MakeCastleBossBrute();
		break;
	}
	MaxHealth = Health = LabyrinthFoes::Health(Foe);
	LabyrinthFoe = Foe;
}

void AEnemyCreature::MakeGrandFoe(GrandSurvival::EFoe Foe, float Danger, int32 Number)
{
	namespace G = GrandSurvival;
	using G::EFoe;
	GrandFoe = Foe;
	BigRunCmS = G::BigRunCmS(Danger);
	switch (Foe)
	{
	case EFoe::Archer:
		SetKind(EEnemyKind::Archer);
		break;
	case EFoe::Flyer:
	case EFoe::Fire:
		SetKind(EEnemyKind::Flyer);
		SetFlyerStyle(SpawnRules::FlyMinHeight, Number % 3 != 1); // (every third stays down after a swoop)
		WingScale = G::WingScale;
		bFireFlyer = Foe == EFoe::Fire;
		break;
	case EFoe::Runner:
	case EFoe::Brute:
		SetKind(EEnemyKind::Spear);
		SetVariant(Foe == EFoe::Brute ? EEnemyVariant::Brute : EEnemyVariant::Runner);
		break;
	case EFoe::Giant:
		SetKind(EEnemyKind::Giant, G::GiantMetres);
		BlowOnPlayer = G::GiantBlow;
		break;
	case EFoe::Axe:
		MakeCastleBossBrute();
		BlowOnPlayer = G::AxeBlow;
		Brain.StabWindup = G::AxeWindupSeconds;
		// He is as tall as the halls: with the capsule he has bent low he fits through every door, and he bends under them (UpdateStoop).
		bStooping = true;
		GetCapsuleComponent()->SetCapsuleSize(StoopCapsuleRadius, StoopCapsuleHalfHeight, false);
		break;
	case EFoe::Bomber:
	case EFoe::Thief:
		SetKind(EEnemyKind::Spear);
		bMeleeOnly = true;
		Brain.bHasThrowSpear = false;
		PaceFactor = Foe == EFoe::Bomber ? G::Bomber::SpeedFactor : G::Thief::SpeedFactor;
		ThiefLeft = G::Thief::StaysSeconds;
		break;
	default:
		SetKind(EEnemyKind::Spear);
		break;
	}
	Brain.Alert(); // they know where the player is, and run
	MaxHealth = Health = G::Foe(Foe).Health * G::HealthScale(Danger);
}

void AEnemyCreature::BuildKeg()
{
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UMaterialInterface* Red = Tinted(LakeMaterial(TEXT("MI_Cloth")), FLinearColor(0.75f, 0.05f, 0.02f));
	UMaterialInterface* Hoop = LakeMaterial(TEXT("MI_SpearTip"));
	// On its back, standing up, a little bigger than its chest: seen from in front too, to both sides of the head.
	USceneComponent* Keg = BonePivot(TEXT("Spine2"), FVector(-34.f, 0.f, 128.f), FRotator(8.f, 0.f, 0.f));
	Part(Keg, Cyl, Red, FVector::ZeroVector, FVector(50, 50, 62), FRotator::ZeroRotator, true);
	for (const float Z : { -22.f, 0.f, 22.f })
	{
		Part(Keg, Cyl, Hoop, FVector(0, 0, Z), FVector(53, 53, 5));
	}
	Part(Keg, Cyl, LakeMaterial(TEXT("MI_ClothWhite")), FVector(8, 0, 40), FVector(3, 3, 22), FRotator(12, 0, 0)); // the fuse
	UMaterialInterface* Spark = nullptr;
	if (UMaterialInterface* Emissive = LakeMaterial(TEXT("M_Emissive")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Emissive, this);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(9.f, 4.f, 0.7f, 1.f));
		Spark = M;
	}
	KegSpark = Part(Keg, Shape(TEXT("Sphere")), Spark, FVector(11, 0, 53), FVector(13, 13, 13));
}

void AEnemyCreature::BuildSack()
{
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UMaterialInterface* Linen = Tinted(LakeMaterial(TEXT("MI_Cloth")), FLinearColor(0.35f, 0.2f, 0.08f));
	UMaterialInterface* Gold = nullptr;
	if (UMaterialInterface* Emissive = LakeMaterial(TEXT("M_Emissive")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Emissive, this);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(2.6f, 1.6f, 0.2f, 1.f));
		Gold = M;
	}
	USceneComponent* Sack = BonePivot(TEXT("Spine2"), FVector(-38.f, 0.f, 122.f), FRotator(14.f, 0.f, 0.f));
	Part(Sack, Sphere, Linen, FVector::ZeroVector, FVector(58, 66, 70), FRotator::ZeroRotator, true);
	Part(Sack, Sphere, Linen, FVector(4, 0, 34), FVector(26, 26, 22));
	for (int32 i = 0; i < 7; ++i)
	{
		const float A = i * 0.9f;
		Part(Sack, Shape(TEXT("Cylinder")), Gold, FVector(4.f + FMath::Cos(A) * 9.f, FMath::Sin(A) * 9.f, 45.f + (i % 3) * 3.f), FVector(11, 11, 3), FRotator(i * 25.f, 0, i * 40.f));
	}
}

void AEnemyCreature::TickBomber(float DeltaSeconds, const FEnemySense& In)
{
	namespace B = GrandSurvival::Bomber;
	GetCharacterMovement()->MaxWalkSpeed = FCreatureBrain::ChaseSpeed * GetSpeedFactor();
	if (KegSpark)
	{
		// Flickers, and swells as the fuse burns down.
		const float Lit = FuseLeft >= 0.f ? 1.f - FuseLeft / B::FuseSeconds : 0.f;
		KegSpark->SetRelativeScale3D(FVector(0.13f * FMath::FRandRange(0.7f, 1.4f) * (1.f + 3.f * Lit)));
	}
	if (FuseLeft >= 0.f)
	{
		FuseLeft -= DeltaSeconds;
		TurnTowardsPlayer(DeltaSeconds);
		if (FuseLeft < 0.f)
		{
			TakeDamage(Health + 1.f, FDamageEvent(), nullptr, this); // (nobody's kill)
		}
		return;
	}
	if (In.bPlayerAlive && In.bLineOfSight && In.DistanceToPlayer < B::LightAtMetres * 100.f)
	{
		FuseLeft = B::FuseSeconds;
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayHiss(GetActorLocation());
		}
		return;
	}
	if (In.bPlayerAlive)
	{
		WalkToWaypoint(DeltaSeconds);
	}
}

void AEnemyCreature::BlowUpKeg(bool bByPlayer)
{
	namespace G = GrandSurvival;
	if (bKegGone)
	{
		return;
	}
	bKegGone = true;
	KegLeft = -1.f;
	const FVector Centre = GetActorLocation() + FVector(0, 0, 20.f);
	SetActorHiddenInGame(true); // nothing is left of it
	APlayerController* PC = bByPlayer ? UGameplayStatics::GetPlayerController(this, 0) : nullptr;
	AExplosive::Blast(GetWorld(), Centre, G::Bomber::RadiusMetres * 100.f, G::Bomber::EnemyDamage, this, PC);
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const float Away = FMath::Max(0.f, FVector::Dist(Player->GetActorLocation(), Centre) - 60.f) / (G::Bomber::RadiusMetres * 100.f);
		if (Away < 1.f && Cover::BlastReaches(GetWorld(), Centre, Player))
		{
			UGameplayStatics::ApplyDamage(Player, G::Bomber::PlayerDamage * (1.f - 0.67f * Away), nullptr, this, UDamageType::StaticClass());
		}
	}
	ShakeNear(GetWorld(), Centre, 0.5f, G::Bomber::RadiusMetres * 2.5f);
}

void AEnemyCreature::OnDeath()
{
	Super::OnDeath();
	if (GrandFoe == GrandSurvival::EFoe::Bomber)
	{
		KegLeft = WasKilledByPlayer() ? 0.12f : 0.f; // (one after the other, when several stand together)
	}
}

void AEnemyCreature::TickThief(float DeltaSeconds)
{
	namespace T = GrandSurvival::Thief;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Player = GetTarget();
	ThiefLeft -= DeltaSeconds;
	if (ThiefLeft <= 0.f || !Lake)
	{
		if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
		{
			FImpactInfo Puff;
			Puff.Kind = EImpactKind::Dust;
			Puff.Point = GetActorLocation();
			Puff.Color = FLinearColor(1.f, 0.75f, 0.15f);
			Puff.Scale = 4.f;
			Fx->SpawnImpact(Puff);
		}
		if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>())
		{
			GM->OnGrandThiefGone();
		}
		Destroy();
		return;
	}
	FGrandCastleNav& Nav = Lake->GetGrandCastleNav();
	const FVector Feet = Lake->ToMetres(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight()));
	const FVector From = Player ? Lake->ToMetres(Player->GetActorLocation() - FVector(0, 0, Player->GetSimpleCollisionHalfHeight())) : Feet;
	if (ThiefGoalTime >= 0.f)
	{
		RouteThroughGrandCastle(*Lake, ThiefGoal); // (UpdateSense has just looked for the way to the player)
	}
	ThiefGoalTime -= DeltaSeconds;
	// (On the player's storey: up to them on the roof, where nobody can appear.)
	const int32 Storey = GrandCastleLayout::FloorIndexAtZ(From.Z) == GrandCastleLayout::RoofFloorIndex ? GrandCastleLayout::RoofFloorIndex : GrandCastleLayout::FloorIndexAtZ(Feet.Z);
	const bool bThere = FVector2D::Distance(FVector2D(Feet), FVector2D(ThiefGoal)) < 2.f;
	// Running into the player's arms: another way.
	const FVector2D Ahead = (Waypoint - FVector2D(GetActorLocation())).GetSafeNormal(), ToPlayer = FVector2D(From - Feet);
	const bool bInto = bLineOfSight && ToPlayer.Size() < 14.f && FVector2D::DotProduct(Ahead, ToPlayer.GetSafeNormal()) > 0.3f;
	if (ThiefGoalTime < 0.f || bThere || (bInto && ThiefGoalTime < 6.5f))
	{
		ThiefGoalTime = 8.f;
		FRandomStream Rng(FMath::Rand());
		float Best = -TNumericLimits<float>::Max();
		for (int32 Try = 0; Try < 5; ++Try)
		{
			FVector Spot;
			if (!Nav.RandomSpot(Feet, Storey, 12.f, 45.f, false, Rng, Spot))
			{
				continue;
			}
			// Far from the player, and off in a direction away from them.
			const FVector2D Off = (FVector2D(Nav.Next(Feet, Spot).Point) - FVector2D(Feet)).GetSafeNormal();
			const float Good = FVector::Dist(Spot, From) - 25.f * FVector2D::DotProduct(Off, ToPlayer.GetSafeNormal());
			if (Good > Best)
			{
				Best = Good;
				ThiefGoal = Spot;
			}
		}
		RouteThroughGrandCastle(*Lake, ThiefGoal);
	}
	GetCharacterMovement()->MaxWalkSpeed = FCreatureBrain::ChaseSpeed * GetSpeedFactor();
	WalkToWaypoint(DeltaSeconds);
}

void AEnemyCreature::UpdateRoomLight()
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !Lake->IsLabyrinth())
	{
		return;
	}
	const int8 Now = !Lake->GetLabyrinthNav().IsOpenAbove(Lake->ToMetres(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight())));
	if (Now != InRoom)
	{
		InRoom = Now;
		ForEachComponent<UPrimitiveComponent>(true, [Now](UPrimitiveComponent* C) { C->SetLightingChannels(!Now, Now != 0, false); });
	}
}

void AEnemyCreature::HoldFireForShots(const FVector& Aim)
{
	bHeldForShots = true;
	FireBreath.State = FFireBreath::EState::Breathe;
	FireBreath.Timer = 1e6f;
	FireBreath.Aim = Aim.GetSafeNormal();
	SurpriseHold = 1e6f;
}

void AEnemyCreature::MakeCastleGiant()
{
	SetKind(EEnemyKind::Giant, CastleSurvivalRules::GiantHeightMetres);
	MaxHealth = Health = CastleSurvivalRules::GiantHealth();
}

void AEnemyCreature::MakeCastleBossBrute()
{
	namespace B = CastleSurvivalRules::BossBrute;
	Kind = EEnemyKind::Spear;
	Variant = EEnemyVariant::Brute;
	bCastleBossBrute = true;
	bMeleeOnly = true;
	Brain.bHasThrowSpear = false;
	Brain.StabRange = 320.f; // scaled for 2.9x capsule radius + height difference
	// The axe: he stops, swings it up over his head and brings it down (A_Swampling_AxeChop, FActionClip::AxeChop).
	Brain.StabWindup = B::ChopWindupSeconds;
	Brain.StabTime = B::ChopLandSeconds;
	Brain.RecoverTime = B::ChopRecoverSeconds;
	Brain.AttackMoveSpeed = FCreatureBrain::ChaseSpeed; // (where he stands still: TickCastleBossBrute)
	BodyScale = B::Scale;
	MaxHealth = Health = B::Health;
	StabDamage = B::OneHitDamage;
	BashDamage = B::OneHitDamage;
	GetCapsuleComponent()->SetCapsuleSize(36.f * BodyScale, 90.f * BodyScale, false);
	GetCharacterMovement()->MaxStepHeight = 45.f * BodyScale;
	GetCharacterMovement()->MaxWalkSpeed = B::RunSpeedCmS;
	BossPrevLoc = GetActorLocation();
}

void AEnemyCreature::MakeBowGiant()
{
	bBowGiant = true;
	SetKind(EEnemyKind::Giant, BowGiantRules::HeightMetres);
	MaxHealth = Health = BowGiantRules::Health();
}

void AEnemyCreature::HoldBowForShots(FBowGiantBrain::EState State, float Progress)
{
	bHeldForShots = true;
	BowBrain.State = State;
	BowBrain.Timer = (1.f - FMath::Clamp(Progress, 0.f, 1.f)) * FBowGiantBrain::StateTime(State);
}

void AEnemyCreature::HoldLeapForShots(float Air, float Landed)
{
	bHeldForShots = true;
	bBossPouncing = Landed < 0.f;
	BossAir = Air;
	BossLanded = Landed;
}

void AEnemyCreature::HoldFlyerPhaseForShots(float PhaseRad, FFlyerBrain::EState State, float BankDeg)
{
	bHeldForShots = true;
	FlapPhase = PhaseRad;
	FlyerBrain.State = State;
	FlyerBankDeg = BankDeg;
}

FVector AEnemyCreature::GetAimPoint() const
{
	return GetActorLocation() + FVector(0, 0, 25.f * BodyScale);
}

float AEnemyCreature::GroundBelowZ() const
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return 0.f;
	}
	if (Kind == EEnemyKind::Flyer && !IsDead() && Lake->IsCastle())
	{
		// Keep incoming flyers soaring OVER the North 3D mountain peaks and gliding down over the Sky-Terrace; over the
		// castle and round it the courtyard's level counts (the closed yard and the valley are far below it).
		const FVector P = Lake->ToMetres(GetActorLocation());
		const CastleNav::EZone Zone = CastleNav::FlyZoneAt(P);
		const bool bBelow = Zone != CastleNav::EZone::SkyN && Zone != CastleNav::EZone::SkyS;
		return Lake->GetActorLocation().Z + (bBelow ? CastleNav::FloorOf(Zone) : CastleSurvivalRules::MountainApproachFloorZ(P.X)) * 100.f;
	}
	return FMath::Max(Lake->GetFloorZ(GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())), Lake->GetWaterZ());
}

float AEnemyCreature::GetHeightAboveGround() const
{
	return GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - GroundBelowZ();
}

// ------------------------------------------------------------------ body

void AEnemyCreature::BuildBody()
{
	if (BuildModelBody())
	{
		return;
	}
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cube = Shape(TEXT("Cube"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	if (!Sphere || !Cyl || !Cube || !Cone)
	{
		return;
	}
	UMaterialInterface* Skin = LakeMaterial(TEXT("MI_Skin"));
	UMaterialInterface* EarIn = LakeMaterial(TEXT("MI_EarInner"));
	UMaterialInterface* EyeWhite = LakeMaterial(TEXT("MI_EyeWhite"));
	UMaterialInterface* EyeRim = LakeMaterial(TEXT("MI_EyeRim"));
	UMaterialInterface* Iris = LakeMaterial(TEXT("MI_Iris"));
	UMaterialInterface* Pupil = LakeMaterial(TEXT("MI_Pupil"));
	UMaterialInterface* Lips = LakeMaterial(TEXT("MI_Lips"));
	UMaterialInterface* MouthDark = LakeMaterial(TEXT("MI_MouthDark"));
	UMaterialInterface* Teeth = LakeMaterial(TEXT("MI_Teeth"));
	UMaterialInterface* Brow = LakeMaterial(TEXT("MI_Brow"));
	UMaterialInterface* Cloth = LakeMaterial(TEXT("MI_Cloth"));
	UMaterialInterface* ClothWhite = LakeMaterial(TEXT("MI_ClothWhite"));
	UMaterialInterface* Wood = LakeMaterial(TEXT("MI_SpearWood"));
	UMaterialInterface* Stone = LakeMaterial(TEXT("MI_SpearTip"));
	OutlineMaterial = LakeMaterial(TEXT("M_Outline"));
	OutlinedMaterials = { Skin, Cloth, ClothWhite };
	if (Kind == EEnemyKind::Giant)
	{
		// Grey-blue hide and a brown leather loincloth: clearly not one of the small ones.
		Skin = Tinted(Skin, FLinearColor(0.62f, 0.64f, 0.78f));
		Cloth = Tinted(Cloth, FLinearColor(0.5f, 0.26f, 0.08f));
	}

	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	BodyRoot = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half)); // at the feet (pivot for falling over)
	if (Kind == EEnemyKind::Giant)
	{
		BodyRoot->SetRelativeScale3D(FVector(BodyScale));
	}
	USceneComponent* Pelvis = Pivot(BodyRoot, FVector(0, 0, 92));
	// Body parts (not the head) are BodyThickness times as wide and deep as the original slim build; heights stay.
	const float Th = BodyThickness;

	// Legs: thick thighs and shins.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Y = (Side == 0 ? -9.f : 9.f) * Th;
		USceneComponent* Hip = Pivot(Pelvis, FVector(0, Y, 0));
		Part(Hip, Cyl, Skin, FVector(0, 0, -22), FVector(8 * Th, 8 * Th, 46), FRotator::ZeroRotator, true);
		USceneComponent* Knee = Pivot(Hip, FVector(0, 0, -44));
		Part(Knee, Sphere, Skin, FVector(1, 0, 0), FVector(9 * Th, 9 * Th, 9));
		Part(Knee, Cyl, Skin, FVector(0, 0, -22), FVector(6.5f * Th, 6.5f * Th, 44), FRotator::ZeroRotator, true);
		// Foot: long oval with a round heel and three stubby toes, flat on the ground (knee is 48 cm up).
		Part(Knee, Sphere, Skin, FVector(6, 0, -44.5f), FVector(26, 6 * Th, 8));
		Part(Knee, Sphere, Skin, FVector(-3, 0, -44), FVector(10, 5 * Th, 9));
		for (int32 T = -1; T <= 1; ++T)
		{
			Part(Knee, Sphere, Skin, FVector(18 - FMath::Abs(T) * 1.5f, T * 1.8f * Th, -46), FVector(7, 1.9f * Th, 4));
		}
		(Side == 0 ? HipL : HipR) = Hip;
		(Side == 0 ? KneeL : KneeR) = Knee;
	}
	// Ragged loincloth.
	Part(Pelvis, Cube, Cloth, FVector(0, 0, -4), FVector(17 * Th, 24 * Th, 19), FRotator::ZeroRotator, true);
	Part(Pelvis, Cube, ClothWhite, FVector(0, 0, 4.5f), FVector(18 * Th, 25 * Th, 2.6f)); // white waistband
	// Front and back flaps: blue with a white hem.
	USceneComponent* FrontFlap = Pivot(Pelvis, FVector(9 * Th, 0, -15), FRotator(8, 0, 0));
	Part(FrontFlap, Cube, Cloth, FVector::ZeroVector, FVector(3, 15 * Th, 22));
	Part(FrontFlap, Cube, ClothWhite, FVector(0, 0, -9.8f), FVector(3.4f, 15.4f * Th, 3));
	USceneComponent* BackFlap = Pivot(Pelvis, FVector(-9 * Th, 0, -14), FRotator(-8, 0, 0));
	Part(BackFlap, Cube, Cloth, FVector::ZeroVector, FVector(3, 17 * Th, 20));
	Part(BackFlap, Cube, ClothWhite, FVector(0, 0, -8.8f), FVector(3.4f, 17.4f * Th, 3));

	// Stocky torso with a pot belly.
	Spine = Pivot(Pelvis, FVector(0, 0, 4));
	Part(Spine, Sphere, Skin, FVector(0, 0, 27), FVector(20 * Th, 26 * Th, 56), FRotator::ZeroRotator, true);
	Part(Spine, Sphere, Skin, FVector(3 * Th, 0, 11), FVector(20 * Th, 21 * Th, 22));
	Part(Spine, Cyl, Skin, FVector(0, 0, 57), FVector(8.5f * Th, 8.5f * Th, 16));

	// Arms: thick.
	UMaterialInterface* ClawMat = Kind == EEnemyKind::Flyer ? Tinted(Teeth, FLinearColor(1.1f, 1.0f, 0.75f)) : nullptr;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Y = (Side == 0 ? -15.f : 15.f) * Th;
		USceneComponent* Shoulder = Pivot(Spine, FVector(0, Y, 47));
		Part(Shoulder, Sphere, Skin, FVector::ZeroVector, FVector(9 * Th, 9 * Th, 9 * Th));
		Part(Shoulder, Cyl, Skin, FVector(0, 0, -15), FVector(5.5f * Th, 5.5f * Th, 30), FRotator::ZeroRotator, true);
		USceneComponent* Elbow = Pivot(Shoulder, FVector(0, 0, -30));
		Part(Elbow, Cyl, Skin, FVector(0, 0, -14), FVector(4.6f * Th, 4.6f * Th, 28), FRotator::ZeroRotator, true);
		Part(Elbow, Sphere, Skin, FVector(0, 0, -30), FVector(7 * Th, 6 * Th, 9));
		if (ClawMat)
		{
			BuildClaws(Elbow, ClawMat);
		}
		else
		{
			// Long bony fingers.
			for (int32 F = -1; F <= 1; ++F)
			{
				Part(Elbow, Cyl, Skin, FVector(1.5f * Th, F * 1.8f * Th, -36), FVector(1.4f * Th, 1.4f * Th, 8), FRotator(10, 0, F * 8.f));
			}
		}
		(Side == 0 ? ShoulderL : ShoulderR) = Shoulder;
		(Side == 0 ? ElbowL : ElbowR) = Elbow;
	}

	switch (Kind)
	{
	case EEnemyKind::Archer:
	{
		// Bow in the left hand; quiver full of arrows at the right side, hanging from the waistband.
		Bow = Pivot(ElbowL, FVector(1 * Th, 0, -31));
		BuildBow(Bow, Tinted(Wood, FLinearColor(0.5f, 0.28f, 0.1f)));
		UMaterialInterface* Leather = Tinted(LakeMaterial(TEXT("MI_Cloth")), FLinearColor(0.16f, 0.06f, 0.015f));
		USceneComponent* Quiver = Pivot(Pelvis, FVector(-3 * Th, 16 * Th, -6), FRotator(-12, 0, -14));
		Part(Quiver, Cyl, Leather, FVector(0, 0, 0), FVector(13, 13, 60), FRotator::ZeroRotator, true);
		Part(Quiver, Cyl, ClothWhite, FVector(0, 0, 28), FVector(14, 14, 3));
		for (int32 i = 0; i < 5; ++i)
		{
			// Arrows tip down, red fletching sticking out of the top.
			const FVector At(FMath::Cos(i * 1.3f) * 3.f, FMath::Sin(i * 1.3f) * 3.f, 28.f);
			USceneComponent* A = Pivot(Quiver, At, FRotator(180.f + i * 4.f - 8.f, 0, i * 3.f - 6.f));
			ASpearProjectile::BuildArrowMesh(this, A, FVector(0, 0, -20.f), false, false);
		}
		Part(Spine, Cube, Leather, FVector(-1, 0, 30), FVector(24 * Th, 30 * Th, 3), FRotator(0, 0, 35)); // strap
		break;
	}
	case EEnemyKind::Giant:
		Club = Pivot(ElbowR, FVector(1 * Th, 0, -31));
		BuildClub(Club, Wood, Stone);
		break;
	case EEnemyKind::Flyer:
	{
		UMaterialInterface* Membrane = Tinted(LakeMaterial(TEXT("MI_Skin")), FLinearColor(0.32f, 0.03f, 0.07f));
		for (const float Side : { -1.f, 1.f })
		{
			USceneComponent* WingRoot = Pivot(Spine, FVector(-8 * Th, Side * 7 * Th, 44));
			BuildWing(WingRoot, Side, Skin, Membrane);
			if (WingScale != 1.f)
			{
				WingRoot->SetRelativeScale3D(FVector(WingScale));
			}
			Wings.Add(WingRoot);
		}
		break;
	}
	default:
		// Spear in the right hand (thrown first) and one strapped on the back (drawn for melee).
		HandSpear = Pivot(ElbowR, FVector(1 * Th, 0, -31));
		ASpearProjectile::BuildSpearMesh(this, HandSpear, FVector::ZeroVector, false);
		BackSpear = Pivot(Spine, FVector(-13 * Th, 0, 30), FRotator(0, 0, 25));
		ASpearProjectile::BuildSpearMesh(this, BackSpear, FVector::ZeroVector, false);
		Part(Spine, Cube, ClothWhite, FVector(-1, 0, 32), FVector(24 * Th, 30 * Th, 3), FRotator(0, 0, -35)); // white strap
		break;
	}

	// ----- Head (the concept picture): wide bulbous lower face, big ears, huge eyes, toothy grin.
	Head = Pivot(Spine, FVector(0, 0, 63));
	HeadHitboxes.Add(Part(Head, Sphere, Skin, FVector(0, 0, 25), FVector(30, 33, 31), FRotator::ZeroRotator, true));  // cranium
	HeadHitboxes.Add(Part(Head, Sphere, Skin, FVector(4, 0, 9), FVector(32, 41, 25), FRotator::ZeroRotator, true));   // jowls
	Part(Head, Sphere, Skin, FVector(5, 0, 2), FVector(24, 30, 14));                                                  // chin/throat
	FaceNormal = LakeMaterial(TEXT("MI_Face"));
	FaceSurprised = LakeMaterial(TEXT("MI_FaceSurprised"));
	if (FaceNormal && FaceSurprised)
	{
		// The face IS the user's picture (cut out, on a curved mask in front of the head shapes above).
		BuildFaceMask(Head);
	}
	else
	{
		// Fallback when the face textures are missing: the face built from primitives.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float S = Side == 0 ? -1.f : 1.f;
			Part(Head, Sphere, Skin, FVector(-2, S * 21, 21), FVector(6, 16, 21), FRotator(0, S * 25.f, 0));
			Part(Head, Sphere, EarIn, FVector(0.5f, S * 21.5f, 21), FVector(3, 11, 15), FRotator(0, S * 25.f, 0));
			// Eye: red rim behind a big white eyeball, orange-brown iris, black pupil.
			Part(Head, Sphere, EyeRim, FVector(10.5f, S * 8.2f, 27), FVector(15.5f, 15.5f, 15.5f));
			USceneComponent* Eye = Pivot(Head, FVector(12.5f, S * 8.2f, 27));
			Part(Eye, Sphere, EyeWhite, FVector::ZeroVector, FVector(14, 14, 14));
			Part(Eye, Sphere, Iris, FVector(6.4f, 0, 0), FVector(2.2f, 7.2f, 7.2f));
			USceneComponent* PupilPivot = Pivot(Eye, FVector(7.3f, 0, 0));
			Part(PupilPivot, Sphere, Pupil, FVector::ZeroVector, FVector(1.2f, 3.2f, 3.2f));
			Eyes.Add(Eye);
			Pupils.Add(PupilPivot);
			// Sparse furrowed brow.
			USceneComponent* BrowPivot = Pivot(Head, FVector(13.5f, S * 8.5f, 35.5f));
			Part(BrowPivot, Cube, Brow, FVector::ZeroVector, FVector(3, 12, 2.2f));
			Brows.Add(BrowPivot);
		}
		// Flat nose with two nostrils.
		Part(Head, Sphere, Skin, FVector(17, 0, 18), FVector(7, 10, 6));
		Part(Head, Sphere, MouthDark, FVector(20, -2.4f, 16.6f), FVector(2, 2.6f, 2));
		Part(Head, Sphere, MouthDark, FVector(20, 2.4f, 16.6f), FVector(2, 2.6f, 2));
		// Mouth: lips, dark inside, tongue, pointed teeth (scaled as one for expressions).
		Mouth = Pivot(Head, FVector(15.5f, 0, 8));
		Part(Mouth, Sphere, Lips, FVector(0, 0, 0), FVector(6, 30, 15));
		Part(Mouth, Sphere, MouthDark, FVector(1.3f, 0, 0), FVector(6, 27, 12.5f));
		Part(Mouth, Sphere, Lips, FVector(2, 0, -2.5f), FVector(4, 11, 3.5f)); // tongue
		for (int32 i = 0; i < 7; ++i)
		{
			const float Y = -10.f + i * (20.f / 6.f);
			const float Curve = FMath::Square(Y / 12.f) * 3.f;
			const float Len = (i % 2 == 0) ? 8.f : 5.5f; // big fangs alternate with smaller teeth
			Part(Mouth, Cone, Teeth, FVector(3.4f - Curve, Y, 4.2f - Len * 0.5f), FVector(3.4f, 3.4f, Len), FRotator(180, 0, 0));
		}
		for (int32 i = 0; i < 5; ++i)
		{
			const float Y = -8.f + i * 4.f;
			const float Curve = FMath::Square(Y / 12.f) * 3.f;
			Part(Mouth, Cone, Teeth, FVector(3.2f - Curve, Y, -4.2f + 2.6f), FVector(2.8f, 2.8f, 5.2f));
		}
	}
	for (UPrimitiveComponent* P : HeadHitboxes)
	{
		Hitboxes.AddUnique(P);
	}
	UE_LOG(LogCreature, Log, TEXT("%s body (%s): %d outline shells"), *GetName(), SpawnRules::Spec(Kind).Name, Outlines.Num());
}

const FCreatureHead* FCreatureHead::Find(const FString& InModel)
{
	static const FCreatureHead Heads[] = {
		{ TEXT("Swampling"), TEXT("Head"), FVector(-0.9f, 0.f, 161.f), FVector(31.f, 24.5f, 29.f) },
		// (its Head bone moves nothing: the head hangs on the neck and Bone_083)
		{ TEXT("Grimwing"), TEXT("Neck"), FVector(0.f, 4.f, 160.f), FVector(24.5f, 20.5f, 21.f) },
		{ TEXT("Firewing"), TEXT("Head"), FVector(0.f, 4.f, 160.f), FVector(24.5f, 20.5f, 21.f) },
		{ TEXT("Titan"), TEXT("Head"), FVector(0.f, -1.7f, 276.f), FVector(18.5f, 21.5f, 24.5f) },
		{ TEXT("BowGiant"), TEXT("Head"), FVector(0.f, -1.7f, 276.f), FVector(18.5f, 21.5f, 24.5f) },
	};
	for (const FCreatureHead& H : Heads)
	{
		if (InModel == H.Model)
		{
			return &H;
		}
	}
	return nullptr;
}

bool FCreatureHead::IsCrossedBy(const FVector& From, const FVector& To) const
{
	// Squeezed so that the ellipsoid is the unit sphere round the origin.
	return FMath::PointDistToSegmentSquared(FVector::ZeroVector, (From - Centre) / Radii, (To - Centre) / Radii) <= 1.0;
}

FVector AEnemyCreature::GetHeadCentre() const
{
	return Model && ModelHead ? Model->GetSocketTransform(ModelHead->Bone).TransformPosition(ModelHeadBind.InverseTransformPosition(ModelHead->Centre)) : GetAimPoint();
}

bool AEnemyCreature::IsHeadHit(const FHitResult& Hit) const
{
	if (Model && ModelHead) // (whichever part stopped it: the chest's body, an arm's, the giant's club)
	{
		// Where the shot flew, taken from the head's bone as it is now to the model as it was modelled.
		const FTransform Bone = Model->GetSocketTransform(ModelHead->Bone);
		auto InModel = [&](const FVector& P) { return ModelHeadBind.TransformPosition(Bone.InverseTransformPosition(P)); };
		return ModelHead->IsCrossedBy(InModel(Hit.TraceStart), InModel(Hit.TraceEnd));
	}
	return Super::IsHeadHit(Hit);
}

bool AEnemyCreature::IsBodyCrossed(const FVector& From, const FVector& To, float ExtraCm, FVector* OutAt) const
{
	if (!Model)
	{
		return Super::IsBodyCrossed(From, To, ExtraCm, OutAt); // (the body of simple shapes)
	}
	return !ModelShape || ModelShape->IsCrossedBy(*Model, From, To, 1.f, ExtraCm, OutAt);
}

bool AEnemyCreature::BuildModelBody()
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *ModelAsset(MyModelName(), TEXT("SK_")));
	if (!Mesh)
	{
		return false;
	}
	RunClip = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), TEXT("_Run")));
	if (Kind == EEnemyKind::Spear && Variant == EEnemyVariant::Runner)
	{
		// The runner sprints in the model's other, faster run.
		if (UAnimSequence* Fast = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), TEXT("_RunFast")), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			RunClip = Fast;
			bFastRunClip = true;
		}
	}
	// Walking pace (before it has seen the player): the model's own walk, not the run played slowly.
	WalkClip = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), TEXT("_Walk")), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Kind == EEnemyKind::Spear || Kind == EEnemyKind::Archer || bBowGiant)
	{
		DeathClip = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), TEXT("_Death")));
		// The Swampling has two death falls (backwards, onto its face): each creature gets one of them.
		if (Kind == EEnemyKind::Spear && FMath::RandBool())
		{
			if (UAnimSequence* Forward = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), TEXT("_DeathForward")), nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				DeathClip = Forward;
			}
		}
	}
	auto Optional = [&](const TCHAR* Suffix) { return LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), Suffix), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	if (bCastleBossBrute)
	{
		ChopClip = Optional(TEXT("_AxeChop"));
		LeapClip = Optional(TEXT("_AxeLeap"));
	}
	if (bBowGiant)
	{
		ShootNearClip = Optional(TEXT("_ShootNear"));
		ShootFarClip = Optional(TEXT("_ShootFar"));
	}
	else if (Kind == EEnemyKind::Giant || Kind == EEnemyKind::Archer)
	{
		ActionClip = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), Kind == EEnemyKind::Giant ? TEXT("_Attack") : TEXT("_Shoot")));
	}
	if (Kind == EEnemyKind::Giant && !bBowGiant)
	{
		JumpClip = LoadObject<UAnimSequence>(nullptr, *ModelAsset(MyModelName(), TEXT("A_"), TEXT("_Jump")));
	}
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	BodyRoot = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half)); // at the feet (pivot for falling over)
	// Model height -> HeightCm x BodyScale (a giant is 4-8 m tall).
	const float ModelHeight = FMath::Max(Mesh->GetImportedBounds().GetBox().GetSize().Z, 50.f);
	BodyRoot->SetRelativeScale3D(FVector(BodyScale));

	// Turn the model's forward (heel -> toe in the bind pose) to the actor's +X.
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	auto BindPos = [&](const TCHAR* Name)
	{
		FTransform T = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(Name); i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			T = T * Ref.GetRefBonePose()[i];
		}
		return T.GetLocation();
	};
	// The toes point forward (heel -> toe); the head jutting forward of the hips is the fallback (it got the
	// upright Titan backwards). Snapped to 90 degrees.
	FVector Forward = (BindPos(TEXT("LeftToeBase")) - BindPos(TEXT("LeftFoot")) + BindPos(TEXT("RightToeBase")) - BindPos(TEXT("RightFoot"))).GetSafeNormal2D();
	if (Forward.IsNearlyZero() || Ref.FindBoneIndex(TEXT("LeftToeBase")) == INDEX_NONE)
	{
		Forward = (BindPos(TEXT("Head")) - BindPos(TEXT("Hips"))).GetSafeNormal2D();
	}
	ModelHead = FCreatureHead::Find(MyModelName());
	ModelShape = FCreatureShape::Find(MyModelName());
	if (ModelHead)
	{
		ModelHeadBind = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(ModelHead->Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			ModelHeadBind = ModelHeadBind * Ref.GetRefBonePose()[i];
		}
	}
	const float Yaw = Forward.IsNearlyZero() ? 0.f : -90.f * FMath::RoundToFloat(FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)) / 90.f);

	Model = NewObject<USkeletalMeshComponent>(this);
	Model->SetupAttachment(BodyRoot);
	Model->SetSkeletalMeshAsset(Mesh);
	if (UMaterialInterface* Skin = LoadObject<UMaterialInterface>(nullptr, *ModelAsset(MyModelName(), TEXT("MI_"))))
	{
		if (Variant != EEnemyVariant::Normal)
		{
			// Brutes dark red, runners yellow: told apart at a glance.
			UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(Skin, this);
			Tint->SetVectorParameterValue(TEXT("Tint"), Variant == EEnemyVariant::Brute ? FLinearColor(1.25f, 0.35f, 0.3f) : FLinearColor(1.4f, 1.25f, 0.35f));
			Skin = Tint;
		}
		if (GrandFoe == GrandSurvival::EFoe::Thief || GrandFoe == GrandSurvival::EFoe::Bomber)
		{
			// The thief is golden all over, the bomber sooty.
			UMaterialInstanceDynamic* Tint = UMaterialInstanceDynamic::Create(Skin, this);
			Tint->SetVectorParameterValue(TEXT("Tint"), GrandFoe == GrandSurvival::EFoe::Thief ? FLinearColor(3.2f, 2.2f, 0.35f) : FLinearColor(0.6f, 0.5f, 0.45f));
			Skin = Tint;
		}
		Model->SetMaterial(0, Skin);
	}
	ModelYaw = Yaw;
	Model->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	Model->SetRelativeScale3D(FVector(HeightCm / ModelHeight));
	if (bFireFlyer)
	{
		// The Head bone starts at the top of the neck (tools/art/firewing.py).
		FTransform Bone = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(TEXT("Head")); i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			Bone = Bone * Ref.GetRefBonePose()[i];
		}
		const FQuat Look = FRotator(0.f, -Yaw, 0.f).Quaternion(); // the actor's +X in the mesh's own space
		HeadInBone = FTransform(Bone.GetRotation().Inverse() * Look);
	}
	Model->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Model->SetAnimInstanceClass(UCreatureAnimInstance::StaticClass());
	Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Model->bEnableUpdateRateOptimizations = true;
	// Shots hit the physics-asset bodies (through the head = headshot, FCreatureHead); nothing else collides with it.
	Model->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Model->SetCollisionObjectType(ECC_WorldDynamic); // not ground: a giant's feet must not stand on another creature
	Model->SetCollisionResponseToAllChannels(ECR_Ignore);
	Model->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Model->SetGenerateOverlapEvents(false);
	Model->RegisterComponent();
	Hitboxes.Add(Model);
	// No hitboxes on the wings (Bone_026 / Bone_029 and everything under them): the physics asset's rough shapes there
	// filled the air round the thin wings (and the spear creature's hidden ones), so near misses counted as hits.
	{
		const FReferenceSkeleton& Skel = Mesh->GetRefSkeleton();
		const int32 WingL = Skel.FindBoneIndex(TEXT("Bone_026")), WingR = Skel.FindBoneIndex(TEXT("Bone_029"));
		for (FBodyInstance* Body : Model->Bodies)
		{
			if (!Body || !Body->BodySetup.IsValid())
			{
				continue;
			}
			for (int32 i = Skel.FindBoneIndex(Body->BodySetup->BoneName); i != INDEX_NONE; i = Skel.GetParentIndex(i))
			{
				if (i == WingL || i == WingR)
				{
					Body->SetResponseToAllChannels(ECR_Ignore);
					++WingBodiesOff;
					break;
				}
			}
		}
	}
	ModelAnim = Cast<UCreatureAnimInstance>(Model->GetAnimInstance());
	if (ModelAnim)
	{
		ModelAnim->SetMeshYaw(Yaw);
	}

	// Dark outline: the same mesh following the model's pose, pushed out along the normals, back faces only.
	UMaterialInterface* OutlineMat = bDrawOutlines ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Models/M_SkinOutline.M_SkinOutline")) : nullptr;
	if (OutlineMat)
	{
		ModelOutline = NewObject<USkeletalMeshComponent>(this);
		ModelOutline->SetupAttachment(Model);
		ModelOutline->SetSkeletalMeshAsset(Mesh);
		ModelOutline->SetLeaderPoseComponent(Model);
		for (int32 i = 0; i < ModelOutline->GetNumMaterials(); ++i)
		{
			ModelOutline->SetMaterial(i, OutlineMat);
		}
		ModelOutline->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ModelOutline->SetCastShadow(false);
		ModelOutline->SetBoundsScale(3.f);
		ModelOutline->RegisterComponent();
	}

	if (ModelAnim && Kind == EEnemyKind::Flyer && WingScale != 1.f)
	{
		// Big-winged flying variant: twice bigger wings on the exact same Grimwing skeleton.
		ModelAnim->SetScale(TEXT("Bone_026"), FVector(WingScale));
		ModelAnim->SetScale(TEXT("Bone_029"), FVector(WingScale));
	}
	if (ModelAnim && Kind == EEnemyKind::Archer)
	{
		// Archer (the winged Grimwing model): no wings, shorter arms, much shorter nails.
		ModelAnim->SetScale(TEXT("Bone_026"), FVector(0.01f));
		ModelAnim->SetScale(TEXT("Bone_029"), FVector(0.01f));
		for (const TCHAR* Side : { TEXT("Left"), TEXT("Right") })
		{
			ModelAnim->SetReach(*FString::Printf(TEXT("%sForeArm"), Side), ShortArmReach);
			ModelAnim->SetReach(*FString::Printf(TEXT("%sHand"), Side), ShortArmReach);
			for (const TCHAR* Finger : { TEXT("Index1"), TEXT("Middle1"), TEXT("Ring1"), TEXT("Thumb1") })
			{
				ModelAnim->SetScale(*FString::Printf(TEXT("%sHand%s"), Side, Finger), FVector(SmallNailScale));
			}
		}
	}

	// Weapons and gear, held at the hand bones (their rotation is set in world space every frame).
	UMaterialInterface* ClothWhite = LakeMaterial(TEXT("MI_ClothWhite"));
	UMaterialInterface* Wood = LakeMaterial(TEXT("MI_SpearWood"));
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	const float ModelScale = BodyScale * HeightCm / ModelHeight;
	const float FingerScale = Kind == EEnemyKind::Archer ? SmallNailScale : 1.f;
	auto Grip = [&](bool bLeft, const FHandle& Handle, float CantDeg = 0.f) { return FWeaponGrip::Make(Ref, bLeft, Handle, BodyScale, ModelScale, FingerScale, CantDeg); };
	// Fixed in the closed fist (HandGrip.h): the hand turns the weapon, never the other way round.
	auto HandPivot = [&](const TCHAR* Bone, const FWeaponGripPtr& Held)
	{
		USceneComponent* C = NewObject<USceneComponent>(this);
		C->SetupAttachment(Model, Bone);
		if (Held)
		{
			C->SetRelativeLocationAndRotation(Held->WeaponInHand.GetLocation(), Held->WeaponInHand.GetRotation());
		}
		C->SetUsingAbsoluteScale(true); // the skeleton carries the FBX unit scale; gear keeps its own size
		C->SetRelativeScale3D(FVector(BodyScale));
		C->RegisterComponent();
		return C;
	};
	if (Kind == EEnemyKind::Archer)
	{
		MainGrip = Grip(true, WeaponGripRules::Bow);
		OtherGrip = Grip(false, WeaponGripRules::BowString);
		Bow = HandPivot(TEXT("LeftHand"), MainGrip);
		BuildBow(Bow, Tinted(Wood, FLinearColor(0.5f, 0.28f, 0.1f)));
		UMaterialInterface* Leather = Tinted(LakeMaterial(TEXT("MI_Cloth")), FLinearColor(0.16f, 0.06f, 0.015f));
		USceneComponent* Quiver = BonePivot(TEXT("Hips"), FVector(-17.f, 25.f, 86.f), FRotator(14, 0, 4)); // on the belt, behind the arm: it falls with him
		Part(Quiver, Cyl, Leather, FVector::ZeroVector, FVector(13, 13, 60), FRotator::ZeroRotator, true);
		Part(Quiver, Cyl, ClothWhite, FVector(0, 0, 28), FVector(14, 14, 3));
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector At(FMath::Cos(i * 1.3f) * 3.f, FMath::Sin(i * 1.3f) * 3.f, 28.f);
			USceneComponent* A = Pivot(Quiver, At, FRotator(180.f + i * 4.f - 8.f, 0, i * 3.f - 6.f));
			ASpearProjectile::BuildArrowMesh(this, A, FVector(0, 0, -20.f), false, false);
		}
	}
	else if (bBowGiant)
	{
		DrumstickGrip = Grip(false, WeaponGripRules::Drumstick);
		HeldDrumstick = HandPivot(TEXT("RightHand"), DrumstickGrip);
		BuildDrumstick(HeldDrumstick);
		HeldDrumstick->SetVisibility(false, true);
		MainGrip = Grip(true, WeaponGripRules::Bow);
		OtherGrip = Grip(false, WeaponGripRules::BowString);
		Bow = HandPivot(TEXT("LeftHand"), MainGrip);
		BuildBow(Bow, Tinted(Wood, FLinearColor(0.42f, 0.2f, 0.07f)));
		BuildBowGiantGear();
	}
	else if (bCastleBossBrute)
	{
		MainGrip = Grip(false, WeaponGripRules::Axe);
		OtherGrip = Grip(true, WeaponGripRules::Axe);
		Axe = HandPivot(TEXT("RightHand"), MainGrip);
		BuildAxe(Axe, Wood);
	}
	else if (Kind == EEnemyKind::Giant)
	{
		MainGrip = Grip(false, WeaponGripRules::Club);
		OtherGrip = Grip(true, WeaponGripRules::Club);
		Club = HandPivot(TEXT("RightHand"), MainGrip);
		BuildClub(Club, Wood, LakeMaterial(TEXT("MI_SpearTip")));
	}
	else if (Kind == EEnemyKind::Spear)
	{
		MainGrip = Grip(false, WeaponGripRules::Spear, WeaponGripRules::SpearCantDeg);
		OverhandGrip = Grip(false, WeaponGripRules::SpearOverhand);
		HandSpear = HandPivot(TEXT("RightHand"), MainGrip);
		ASpearProjectile::BuildSpearMesh(this, HandSpear, FVector::ZeroVector, false);
		BackSpear = BonePivot(TEXT("Spine2"), FVector(-26.f, -16.f, 125.f), FRotator(4, 0, -45)); // across its back, also when it lies dead; past the head on the left, clear of the arms in every pose
		ASpearProjectile::BuildSpearMesh(this, BackSpear, FVector::ZeroVector, false);
		if (GrandFoe == GrandSurvival::EFoe::Bomber || GrandFoe == GrandSurvival::EFoe::Thief)
		{
			HandSpear->SetVisibility(false, true); // (empty hands)
			GrandFoe == GrandSurvival::EFoe::Bomber ? BuildKeg() : BuildSack();
		}
	}
	UE_LOG(LogCreature, Log, TEXT("%s body (%s): Meshy model %s (%.0f cm), forward %s, yaw %.0f, run clip %s, action clip %s, death clip %s"), *GetName(), SpawnRules::Spec(Kind).Name, *GetNameSafe(Mesh), ModelHeight, *Forward.ToString(), Yaw, *GetNameSafe(RunClip), *GetNameSafe(ActionClip), *GetNameSafe(DeathClip));
	return true;
}

void AEnemyCreature::PoseModel(const FPose& P, float DeltaSeconds)
{
	if (!ModelAnim)
	{
		return;
	}
	ModelAnim->SetClip(P.bLegsFromClip ? (bWalkingClip ? WalkClip.Get() : RunClip.Get()) : nullptr, RunClipTime);
	ModelAnim->BeginPose();
	ModelAnim->SetRotation(TEXT("Spine"), FRotator(P.SpineLean, P.SpineTurn, 0));
	ModelAnim->SetRotation(TEXT("Head"), FRotator(P.HeadPitch, -P.SpineTurn * 0.9f, 0)); // (it keeps looking ahead)
	if (bFireFlyer)
	{
		ModelAnim->SetRotation(TEXT("Jaw"), FRotator(-P.JawDeg, 0, 0)); // the chin drops
	}
	// Arms: always from the code (they hold the weapons), replacing the clip's arm swing.
	// Swampling's bind pose spreads its arms ~39 deg out; tuck upper arm + forearm to match the relaxed "no pose" hang.
	const float ArmTuck = CreatureAnimRules::ArmTuckDeg(Kind);
	const float ForeTuck = CreatureAnimRules::ForeArmTuckDeg(Kind);
	ModelAnim->SetRotation(TEXT("LeftArm"), CreatureAnimRules::UpperArmRotation(P.ShL, -1.f, ArmTuck), true);
	ModelAnim->SetRotation(TEXT("LeftForeArm"), CreatureAnimRules::ForeArmRotation(P.ElL, -1.f, ArmTuck, ForeTuck), true);
	// (HandIn turns the whole arm in across the chest: hand at the mouth)
	ModelAnim->SetRotation(TEXT("RightArm"), FRotator(0.f, -67.f * P.HandIn, 0.f).Quaternion() * CreatureAnimRules::UpperArmRotation(P.ShR, 1.f, ArmTuck), true);
	ModelAnim->SetRotation(TEXT("RightForeArm"), CreatureAnimRules::ForeArmRotation(P.ElR, 1.f, ArmTuck, ForeTuck), true);
	if (!P.bLegsFromClip)
	{
		ModelAnim->SetRotation(TEXT("LeftUpLeg"), FRotator(P.HipL, 0, 0), true);
		ModelAnim->SetRotation(TEXT("RightUpLeg"), FRotator(P.HipR, 0, 0), true);
		ModelAnim->SetRotation(TEXT("LeftLeg"), FRotator(P.KneeL, 0, 0), true);
		ModelAnim->SetRotation(TEXT("RightLeg"), FRotator(P.KneeR, 0, 0), true);
	}
	// The user's action clip (club swing, bow shot) over the coded pose; the archer turns side-on for its shot.
	if (JumpTime >= 0.f && JumpClip)
	{
		ModelAnim->SetOverlay(JumpClip, JumpTime, FGiantJump::Weight(JumpTime, JumpClip->GetPlayLength())); // over a stone
	}
	else
	{
		ModelAnim->SetOverlay(P.ActionSeq, P.Action.Time, P.ActionSeq ? P.Action.Weight : 0.f);
	}
	const float Yaw = ModelYaw + (P.ActionSeq ? P.Action.TurnDeg : 0.f);
	if (!FMath::IsNearlyEqual(Model->GetRelativeRotation().Yaw, Yaw, 0.01f))
	{
		Model->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	}
	HoldWeapon(P, JumpTime >= 0.f && JumpClip ? FGiantJump::Weight(JumpTime, JumpClip->GetPlayLength()) : P.ActionSeq ? P.Action.Weight : 0.f);
	if (Kind == EEnemyKind::Flyer)
	{
		if (P.bBigWingPose)
		{
			// Improved multi-bone articulated wingbeat for the big-winged flyer:
			// Shoulder -> Elbow -> Wrist -> 3 outer wing finger chains with progressive phase lag & feathering twist.
			const auto& BW = P.BigWing;
			for (const float Side : { -1.f, 1.f })
			{
				const bool bLeft = Side < 0.f;
				// Shoulder (Bone_026 / Bone_029): deep asymmetric flap + forward/back sweep + pitch pronation/supination.
				const FQuat Out(FVector::ForwardVector, FMath::DegreesToRadians(-Side * (BW.ShoulderFlapDeg + 20.f)));
				const FQuat Back(FVector::UpVector, FMath::DegreesToRadians(Side * BW.ShoulderSweepDeg));
				const FQuat Twist(FVector::RightVector, FMath::DegreesToRadians(BW.ShoulderTwistDeg));
				ModelAnim->SetRotation(bLeft ? TEXT("Bone_026") : TEXT("Bone_029"), Back * Out * Twist);

				// Mid-wing / elbow (Bone_025 / Bone_028): folds inward on upstroke, snaps wide on downstroke.
				const FQuat ElbowFlap(FVector::ForwardVector, FMath::DegreesToRadians(Side * BW.ElbowFoldDeg));
				const FQuat ElbowSweep(FVector::UpVector, FMath::DegreesToRadians(Side * (BW.ElbowFoldDeg * 0.35f)));
				ModelAnim->SetRotation(bLeft ? TEXT("Bone_025") : TEXT("Bone_028"), ElbowSweep * ElbowFlap);

				// Wrist (Bone_024 / Bone_027): smooth lagging camber wave along the 2x wingspan.
				const FQuat WristFlap(FVector::ForwardVector, FMath::DegreesToRadians(Side * BW.WristFlexDeg));
				const FQuat WristSweep(FVector::UpVector, FMath::DegreesToRadians(Side * (BW.WristFlexDeg * 0.28f)));
				ModelAnim->SetRotation(bLeft ? TEXT("Bone_024") : TEXT("Bone_027"), WristSweep * WristFlap);

				// Three outer wing finger chains (leading, middle, inner membrane): trailing tip whip!
				const TCHAR* LeftFingers[3] = { TEXT("Bone_061"), TEXT("Bone_065"), TEXT("Bone_069") };
				const TCHAR* RightFingers[3] = { TEXT("Bone_073"), TEXT("Bone_077"), TEXT("Bone_081") };
				const float Scales[3] = { 0.85f, 1.0f, 1.15f };
				for (int32 f = 0; f < 3; ++f)
				{
					const FQuat Whip(FVector::ForwardVector, FMath::DegreesToRadians(Side * BW.FingerWhipDeg * Scales[f]));
					ModelAnim->SetRotation(bLeft ? LeftFingers[f] : RightFingers[f], Whip);
				}
			}
		}
		else
		{
			// Original small-winged flyer wingbeat (Bone_026 left, Bone_029 right).
			for (const float Side : { -1.f, 1.f })
			{
				const FQuat Out(FVector::ForwardVector, FMath::DegreesToRadians(-Side * (P.WingFlap + 20.f)));
				const FQuat Back(FVector::UpVector, FMath::DegreesToRadians(Side * P.WingSweep));
				ModelAnim->SetRotation(Side < 0.f ? TEXT("Bone_026") : TEXT("Bone_029"), Back * Out);
			}
		}
	}
}

float AEnemyCreature::BowNocked(const FPose& P) const
{
	if (bBowGiant)
	{
		if (!BowBrain.IsDrawing())
		{
			return 0.f;
		}
		const float From = BowBrain.State == FBowGiantBrain::EState::DrawFar ? FActionClip::BowFarNockS : FActionClip::BowNearNockS;
		return FMath::SmoothStep(From, From + 0.12f, P.Action.Time);
	}
	return ArcherBrain.State == FArcherBrain::EState::Draw ? FMath::SmoothStep(FActionClip::ArcherNockFrom, FActionClip::ArcherNockTo, ArcherBrain.Progress()) : 0.f;
}

float AEnemyCreature::BowPull() const
{
	if (!Bow || !Model || !OtherGrip)
	{
		return 0.f;
	}
	const FVector Fingers = Bow->GetComponentTransform().InverseTransformPosition(Model->GetSocketTransform(TEXT("RightHand")).TransformPosition(OtherGrip->Fist.Grip));
	return FMath::Clamp(static_cast<float>(Fingers.Z - OtherGrip->Handle.At.Z), 0.f, WeaponGripRules::MaxPull);
}

void AEnemyCreature::HoldWeapon(const FPose& P, float ActionWeight)
{
	FWeaponHold Hold;
	FWeaponHold Food;
	const FTransform Body = Model->GetRelativeTransform() * BodyRoot->GetRelativeTransform();
	Hold.ActorToMesh = Food.ActorToMesh = Body.GetRotation().Inverse();
	Hold.ModelScale = Food.ModelScale = FMath::Max(Model->GetComponentScale().X, UE_KINDA_SMALL_NUMBER);
	Hold.Main = MainGrip;
	if (HandSpear)
	{
		// Over the head in the throw, else from below; its direction is all that counts.
		const bool bThrow = Brain.State == FCreatureBrain::EState::ThrowWindup;
		Hold.Main = bThrow ? OverhandGrip : MainGrip;
		Hold.CantDeg = bThrow ? 0.f : WeaponGripRules::SpearCantDeg * FMath::SmoothStep(35.f, 75.f, -P.HeldPitch);
		if (Hold.Main)
		{
			const FTransform T = Hold.Main->Canted(Hold.CantDeg);
			HandSpear->SetRelativeLocationAndRotation(T.GetLocation(), T.GetRotation());
		}
		Hold.Aim = FRotator(P.HeldPitch, 0.f, 0.f).Quaternion();
		Hold.bFreeRoll = true;
		Hold.Turn = Hold.MainFist = HandSpear->IsVisible() ? 1.f : 0.f;
	}
	else if (Axe || Club)
	{
		const bool bHeld = !IsHoldingStone();
		Hold.Other = OtherGrip;
		Hold.Aim = FRotator(P.HeldPitch, 0.f, Axe ? WeaponGripRules::BossAxeRollDeg : WeaponGripRules::ClubRollDeg).Quaternion();
		Hold.bFreeRoll = Hold.bOtherFreeRoll = true;
		Hold.Turn = bHeld ? 1.f - ActionWeight : 0.f; // in the user's clips the hands swing it themselves...
		if (Club && bHeld && P.ActionSeq && JumpTime < 0.f)
		{
			// ...but the club goes straight over his head and down in front of him.
			const float W = P.Action.Weight;
			Hold.Aim = FRotator(FMath::Lerp(P.HeldPitch, FActionClip::GiantClubPitch(P.Action.Time), W), FActionClip::GiantClubYaw(P.Action.Time) * W, WeaponGripRules::ClubRollDeg * (1.f - W)).Quaternion();
			Hold.Turn = 1.f;
			Hold.Rebend = FActionClip::GiantRebend(P.Action.Time) * W;
			Hold.MaxBendDeg = 80.f;
		}
		Hold.MainFist = bHeld ? 1.f : 0.f;
		Hold.OtherReach = Hold.OtherFist = bHeld ? P.ActionSeq ? P.Action.Weight : 0.f : 0.f; // ...both of them
		Hold.SlideAxis = FVector::UpVector;
		Hold.SlideMin = Hold.SlideMax = -WeaponGripRules::HandsApart;
		if (Axe)
		{
			Hold.Reach = Hold.Turn;
			Hold.Offset = WeaponGripRules::BossAxeAt * BodyScale;
			Hold.bFreeRoll = false; // (the edge forward)
			Hold.MaxBendDeg = 80.f;
		}
	}
	else if (Bow)
	{
		// Upright, its belly towards the target, whatever the arm does; carried, a little turned (the string beside the arm).
		Hold.Other = OtherGrip;
		Hold.Aim = (FRotator(0.f, WeaponGripRules::BowCarryYaw * (1.f - ActionWeight), 0.f).Quaternion() * FRotator(90.f, 0.f, 0.f).Quaternion());
		Hold.Turn = Hold.MainFist = 1.f;
		const float Nocked = BowNocked(P);
		Hold.LevelWithOther = bBowGiant ? Nocked : 0.f;
		Hold.OtherReach = Hold.OtherFist = Nocked;
		Hold.bOtherKeepsTurn = true;
		Hold.OtherElbow = FVector(-0.6f, 0.8f, 0.3f); // drawn: the elbow up and back
		Hold.SlideAxis = FVector::UpVector;
		Hold.SlideMax = WeaponGripRules::MaxPull;
		if (HeldDrumstick && HeldDrumstick->IsVisible())
		{
			Food.Main = DrumstickGrip;
			Food.Aim = FRotator(-140.f, 0.f, 0.f).Quaternion(); // the meat at his mouth
			Food.bFreeRoll = true;
			Food.Turn = Food.MainFist = 1.f;
		}
	}
	ModelAnim->SetHold(Hold);
	ModelAnim->SetHold(Food, 1);
}

void AEnemyCreature::ShakeGround(const FVector& Where, bool bStrike) const
{
	if (const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
	{
		const float Metres = FVector::Dist(Player->GetActorLocation(), Where) / 100.f;
		if (const float Strength = bStrike ? GiantShake::Strike(Metres, GiantMetres) : GiantShake::Step(Metres, GiantMetres); Strength > 0.f)
		{
			AFPSCharacter::ShakeViews(GetWorld(), Where, Strength);
		}
	}
}

void AEnemyCreature::UpdateFootPlacement(float DeltaSeconds)
{
	if (!Model || !ModelAnim || !BodyRoot)
	{
		return;
	}
	// Ground under each foot (the terrain and rocks: world-static only, never the creature's own hitboxes).
	const float Floor = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float MaxStep = GetCharacterMovement()->MaxStepHeight;
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GiantFeet), false, this);
	float Ground[2];
	const TCHAR* Feet[2] = { TEXT("LeftFoot"), TEXT("RightFoot") };
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector Foot = Model->GetSocketLocation(Feet[i]);
		FHitResult Hit;
		const FVector From(Foot.X, Foot.Y, Floor + MaxStep + 50.f), To(Foot.X, Foot.Y, Floor - MaxStep - 50.f);
		Ground[i] = GetWorld()->LineTraceSingleByObjectType(Hit, From, To, Objects, Params) ? Hit.ImpactPoint.Z : Floor;
	}
	const FFootPlacement Want = FFootPlacement::Solve(Ground[0], Ground[1], Floor, MaxStep);
	FootDrop = FMath::FInterpTo(FootDrop, Want.Drop, DeltaSeconds, 10.f);
	const float Scale = FMath::Max(BodyRoot->GetComponentScale().Z, 0.01f);
	Model->SetRelativeLocation(FVector(0.f, 0.f, FootDrop / Scale));
	const TCHAR* Thighs[2] = { TEXT("LeftUpLeg"), TEXT("RightUpLeg") };
	const TCHAR* Shins[2] = { TEXT("LeftLeg"), TEXT("RightLeg") };
	for (int32 i = 0; i < 2; ++i)
	{
		FootLift[i] = FMath::FInterpTo(FootLift[i], Want.Lift[i], DeltaSeconds, 12.f);
		const float Segment = FVector::Dist(Model->GetSocketLocation(Thighs[i]), Model->GetSocketLocation(Shins[i]));
		const float Bend = FFootPlacement::KneeBendDegrees(FootLift[i], Segment);
		if (Bend > 0.5f)
		{
			// Thigh forward and up, shin back: the knee comes up, the foot stays under the hip, raised by the lift.
			ModelAnim->SetPostRotation(Thighs[i], FRotator(Bend, 0.f, 0.f));
			ModelAnim->SetPostRotation(Shins[i], FRotator(-2.f * Bend, 0.f, 0.f));
		}
	}
}

void AEnemyCreature::BuildBow(USceneComponent* Hand, UMaterialInterface* Wood)
{
	// A recurve-ish longbow along the hand's local X (vertical when the arm points forward), grip in the fist,
	// limbs bending back towards the archer (+Z of the hand) where the string runs.
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	constexpr int32 N = 8;
	constexpr float HalfLen = 72.f, Bend = 18.f;
	auto P = [&](float T) { return FVector(T * HalfLen, 0.f, Bend * T * T); };
	for (int32 i = 0; i < N; ++i)
	{
		const float T0 = -1.f + 2.f * i / N, T1 = -1.f + 2.f * (i + 1) / N;
		const FVector A = P(T0), B = P(T1);
		const float Thick = FMath::Lerp(7.f, 4.f, FMath::Abs(T0 + T1) * 0.5f);
		Part(Hand, Cyl, Wood, (A + B) * 0.5f, FVector(Thick, Thick, FVector::Dist(A, B) + 1.f), CreatureAnim::AlongZ(A, B));
	}
	// The string: two straight pieces from the tips to the nocking point (pulled back while drawing).
	UMaterialInterface* StringMat = LakeMaterial(TEXT("MI_ClothWhite"));
	for (int32 i = 0; i < 2; ++i)
	{
		USceneComponent* S = Pivot(Hand, FVector::ZeroVector);
		Part(S, Cyl, StringMat, FVector(0, 0, 50.f), FVector(1.2f, 1.2f, 100.f));
		BowString.Add(S);
	}
	// The arrow on the string, pointing away from the archer (-Z of the hand); shown only while drawing.
	NockedArrow = Pivot(Hand, FVector(0, 0, Bend), FRotator(180.f, 0.f, 0.f));
	ASpearProjectile::BuildArrowMesh(this, NockedArrow, FVector::ZeroVector, false, false);
	NockedArrow->SetVisibility(false, true);
}

void AEnemyCreature::BuildAxe(USceneComponent* Hand, UMaterialInterface* Wood)
{
	// Along +Z of the hand pivot: a long haft through the fist, at its top a heavy two-part head: a broad curved blade
	// towards +X (a flat disc, half of it past the head) and a spike behind.
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cube = Shape(TEXT("Cube"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	UMaterialInterface* Steel = Tinted(LakeMaterial(TEXT("MI_SpearTip")), FLinearColor(0.75f, 0.8f, 0.9f));
	UMaterialInterface* Edge = LakeMaterial(TEXT("MI_ClothWhite"));
	UMaterialInterface* Grip = Tinted(LakeMaterial(TEXT("MI_Cloth")), FLinearColor(0.16f, 0.06f, 0.015f));
	const FRotator Flat(0.f, 0.f, 90.f); // the disc's axis along Y
	Part(Hand, Cyl, Wood, FVector(0, 0, 22), FVector(5.5f, 5.5f, 116));
	Part(Hand, Cyl, Grip, FVector(0, 0, 0), FVector(6.5f, 6.5f, 26));
	Part(Hand, Cyl, Steel, FVector(0, 0, 81), FVector(7.f, 7.f, 5.f));
	Part(Hand, Cube, Steel, FVector(4, 0, 66), FVector(20, 6, 17));
	Part(Hand, Cyl, Steel, FVector(16, 0, 66), FVector(44, 44, 3.2f), Flat);
	Part(Hand, Cyl, Edge, FVector(17.5f, 0, 66), FVector(45, 45, 1.2f), Flat);
	Part(Hand, Cone, Steel, FVector(-14, 0, 66), FVector(9, 9, 22), FRotator(90.f, 0.f, 0.f));
}

void AEnemyCreature::BuildDrumstick(USceneComponent* Parent)
{
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UMaterialInterface* Meat = Tinted(LakeMaterial(TEXT("MI_SpearWood")), FLinearColor(1.15f, 0.42f, 0.12f));
	UMaterialInterface* Bone = LakeMaterial(TEXT("MI_ClothWhite"));
	Part(Parent, Cyl, Bone, FVector(0, 0, -2), FVector(3.2f, 3.2f, 18));
	Part(Parent, Sphere, Bone, FVector(1.6f, 0, 7.5f), FVector(4.4f, 4.4f, 4.4f));
	Part(Parent, Sphere, Bone, FVector(-1.6f, 0, 7.5f), FVector(4.4f, 4.4f, 4.4f));
	Part(Parent, Sphere, Meat, FVector(0, 0, -17), FVector(15, 15, 20));
	Part(Parent, Sphere, Meat, FVector(0, 0, -9), FVector(8.5f, 8.5f, 15));
}

USceneComponent* AEnemyCreature::BonePivot(const TCHAR* Bone, const FVector& At, const FRotator& Rot)
{
	const FReferenceSkeleton& Ref = Model->GetSkeletalMeshAsset()->GetRefSkeleton();
	FTransform BoneCS = FTransform::Identity;
	for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
	{
		BoneCS = BoneCS * Ref.GetRefBonePose()[i];
	}
	const float ModelScale = FMath::Max(Model->GetRelativeScale3D().X, 1e-4f);
	const FQuat ToModel = FRotator(0.f, -ModelYaw, 0.f).Quaternion();
	const FTransform Want(ToModel * Rot.Quaternion(), ToModel.RotateVector(At) / ModelScale, FVector(1.f / ModelScale));
	USceneComponent* C = NewObject<USceneComponent>(this);
	C->SetupAttachment(Model, Bone);
	C->SetRelativeTransform(Want.GetRelativeTransform(BoneCS));
	C->RegisterComponent();
	return C;
}

void AEnemyCreature::BuildBowGiantGear()
{
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UMaterialInterface* Leather = Tinted(LakeMaterial(TEXT("MI_Cloth")), FLinearColor(0.16f, 0.06f, 0.015f));
	// The quiver across his back, its mouth over the right shoulder (where both clips reach for an arrow).
	USceneComponent* Quiver = BonePivot(TEXT("Spine2"), FVector(-24.f, 8.f, 138.f), FRotator(-8.f, 0.f, -28.f));
	Part(Quiver, Cyl, Leather, FVector::ZeroVector, FVector(15, 15, 62));
	Part(Quiver, Cyl, LakeMaterial(TEXT("MI_ClothWhite")), FVector(0, 0, 29), FVector(16, 16, 3));
	for (int32 i = 0; i < 6; ++i)
	{
		// Tips down, red feathers out of the top.
		const FVector At(FMath::Cos(i * 1.05f) * 4.f, FMath::Sin(i * 1.05f) * 4.f, 34.f);
		USceneComponent* A = Pivot(Quiver, At, FRotator(180.f + i * 3.f - 7.f, 0.f, i * 3.f - 7.f));
		ASpearProjectile::BuildArrowMesh(this, A, FVector(0, 0, -20.f), false, false);
	}
	// The drumsticks hang round his belt: at the sides and behind, clear of the thighs.
	const FVector Belt[BowGiantRules::Drumsticks] = { { 13.f, -25.f, 95.f }, { 13.f, 25.f, 95.f }, { -8.f, -29.f, 95.f }, { -8.f, 29.f, 95.f }, { 21.f, 11.f, 94.f } };
	for (int32 i = 0; i < BowGiantRules::Drumsticks; ++i)
	{
		USceneComponent* D = BonePivot(TEXT("Hips"), Belt[i], FRotator(0.f, i * 50.f, Belt[i].Y > 0.f ? -10.f : 10.f));
		BuildDrumstick(D);
		BeltDrumsticks.Add(D);
	}
}

void AEnemyCreature::BuildClub(USceneComponent* Hand, UMaterialInterface* Wood, UMaterialInterface* Stone)
{
	// Along +Z of the hand pivot (like the spear): handle through the fist, a big knobbly head with stone spikes
	// (the head is HeadScale times the original size, growing up from the top of the handle).
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	Part(Hand, Cyl, Wood, FVector(0, 0, 8), FVector(7, 7, 56), FRotator::ZeroRotator, true);
	constexpr float HeadBase = 30.f;
	USceneComponent* ClubHead = Pivot(Hand, FVector(0, 0, HeadBase));
	ClubHead->SetRelativeScale3D(FVector(ClubHeadScale));
	auto H = [](float Z) { return Z - HeadBase; };
	Part(ClubHead, Cone, Wood, FVector(0, 0, H(50)), FVector(22, 22, 44), FRotator(180, 0, 0), true);
	Part(ClubHead, Sphere, Wood, FVector(0, 0, H(76)), FVector(24, 24, 26), FRotator::ZeroRotator, true);
	for (int32 Ring = 0; Ring < 2; ++Ring)
	{
		for (int32 i = 0; i < 6; ++i)
		{
			const float A = UE_TWO_PI * (i + Ring * 0.5f) / 6.f;
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.25f);
			const FVector Base = FVector(0, 0, H(62.f + Ring * 16.f)) + FVector(Dir.X, Dir.Y, 0) * (9.f + Ring * 2.f);
			Part(ClubHead, Cone, Stone, Base + Dir * 4.f, FVector(5, 5, 10), CreatureAnim::AlongZ(FVector::ZeroVector, Dir));
		}
	}
	Part(ClubHead, Cone, Stone, FVector(0, 0, H(92)), FVector(6, 6, 12));
}

void AEnemyCreature::BuildClaws(USceneComponent* Hand, UMaterialInterface* Claw)
{
	// Three big curved nails per hand, each about as long as the hand: three tapering segments curling
	// forward, then a sharp point.
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	const float Th = BodyThickness;
	constexpr float Seg = (ClawLength - 3.f) / 3.f;
	const float Thick[3] = { 3.4f, 2.7f, 2.0f };
	for (int32 F = -1; F <= 1; ++F)
	{
		USceneComponent* P = Pivot(Hand, FVector(2.f * Th, F * 2.f * Th, -33.f), FRotator(14.f, 0.f, F * 10.f));
		for (int32 S = 0; S < 3; ++S)
		{
			Part(P, Cyl, Claw, FVector(0, 0, -Seg * 0.5f), FVector(Thick[S], Thick[S], Seg + 0.6f));
			P = Pivot(P, FVector(0, 0, -Seg), FRotator(26.f, 0.f, 0.f));
		}
		Part(P, Cone, Claw, FVector(0, 0, -1.5f), FVector(2.f, 2.f, 3.5f), FRotator(180.f, 0.f, 0.f));
	}
}

void AEnemyCreature::BuildWing(USceneComponent* Parent, float Side, UMaterialInterface* Bone, UMaterialInterface* Membrane)
{
	// Bat wing about as long as the creature is tall: an arm bone to the wrist, three long finger bones fanning
	// out, and a leathery membrane between them (scalloped trailing edge) down to the lower back.
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	const float S = Side;
	const FVector Root(0, 0, 0);
	const FVector Wrist(-6, S * 72.f, 32);
	const FVector Tips[3] = { FVector(-14, S * WingLength, 50), FVector(-24, S * 178.f, -30), FVector(-24, S * 118.f, -92) };
	const FVector Scallops[3] = { FVector(-18, S * 150.f, 6), FVector(-22, S * 128.f, -42), FVector(-16, S * 58.f, -62) };
	const FVector Bottom(-8, S * 8.f, -66);

	auto BoneBetween = [&](const FVector& A, const FVector& B, float Thick)
	{
		Part(Parent, Cyl, Bone, (A + B) * 0.5f, FVector(Thick, Thick, FVector::Dist(A, B)), CreatureAnim::AlongZ(A, B), true);
	};
	BoneBetween(Root, Wrist, 8.f);
	for (const FVector& Tip : Tips)
	{
		BoneBetween(Wrist, Tip, 4.5f);
	}
	// A small hooked thumb claw at the wrist.
	Part(Parent, Cone, Bone, Wrist + FVector(6, 0, 6), FVector(4, 4, 10), FRotator(-60.f, 0.f, 0.f));

	// Membrane: fan from the root round the outline; both faces (it is seen from above and below).
	const TArray<FVector> Rim = { Wrist, Tips[0], Scallops[0], Tips[1], Scallops[1], Tips[2], Scallops[2], Bottom };
	TArray<FVector> V, N;
	TArray<FVector2D> UV;
	TArray<int32> Tri;
	for (int32 Face = 0; Face < 2; ++Face)
	{
		const int32 Base = V.Num();
		const FVector Normal = FVector(Face == 0 ? -1.f : 1.f, 0.f, 0.f);
		V.Add(Root);
		for (const FVector& P : Rim)
		{
			V.Add(P);
		}
		for (int32 i = Base; i < V.Num(); ++i)
		{
			N.Add(Normal);
			UV.Add(FVector2D(FMath::Abs(V[i].Y) / 100.f, V[i].Z / 100.f));
		}
		for (int32 i = 0; i + 1 < Rim.Num(); ++i)
		{
			const int32 A = Base, B = Base + 1 + i, C = Base + 2 + i;
			// Winding flips with the side (mirror) and with the face.
			if ((Face == 0) == (S > 0.f))
			{
				Tri.Append({ A, B, C });
			}
			else
			{
				Tri.Append({ A, C, B });
			}
		}
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(Parent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->CreateMeshSection(0, V, Tri, N, UV, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, Membrane);
	Mesh->RegisterComponent();
}

void AEnemyCreature::BuildFaceMask(USceneComponent* Parent)
{
	// The picture (2000 px square) covers W x H cm, eyes at the height the primitive eyes used to be. The mask
	// wraps round the sides (ears) and curves back a little at the top and bottom.
	constexpr float W = 64.f;
	constexpr float H = 64.f;
	constexpr float Top = 45.f;
	constexpr float Front = 22.f;
	constexpr float Wrap = 16.f;
	constexpr int32 NU = 24;
	constexpr int32 NV = 24;
	auto Pos = [&](float U, float V)
	{
		const float X = 2.f * U - 1.f;
		const float Y = 2.f * V - 1.f;
		const float Depth = Front - Wrap * (1.f - FMath::Sqrt(FMath::Max(0.f, 1.f - X * X * 0.85f))) - 4.f * Y * Y;
		// Image right is the creature's left (-Y) when you look at it from the front.
		return FVector(Depth, (0.5f - U) * W, Top - V * H);
	};
	TArray<FVector> Verts, Normals;
	TArray<FVector2D> UVs;
	TArray<int32> Tris;
	for (int32 J = 0; J <= NV; ++J)
	{
		for (int32 I = 0; I <= NU; ++I)
		{
			const float U = float(I) / NU;
			const float V = float(J) / NV;
			Verts.Add(Pos(U, V));
			UVs.Add(FVector2D(U, V));
			const float E = 0.01f;
			const FVector DU = Pos(U + E, V) - Pos(U - E, V);
			const FVector DV = Pos(U, V + E) - Pos(U, V - E);
			Normals.Add(FVector::CrossProduct(DU, DV).GetSafeNormal());
		}
	}
	for (int32 J = 0; J < NV; ++J)
	{
		for (int32 I = 0; I < NU; ++I)
		{
			// Unreal's front face for (I0, I1, I2) is (P2 - P0) x (P1 - P0): (A, A + row, A + 1) faces +X here.
			const int32 A = J * (NU + 1) + I, B = A + 1, C = A + NU + 1, D = C + 1;
			Tris.Append({ A, C, B, B, C, D });
		}
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(Parent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); // shots pass through to the head hitboxes behind
	Mesh->CreateMeshSection(0, Verts, Tris, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, FaceNormal);
	Mesh->RegisterComponent();
	FaceMask = Mesh;

	// Dark contour round the picture (the head shapes' outlines are hidden behind it): a copy just behind it, cut
	// out by the same alpha, whose vertices M_FaceOutline pushes out from its centre (the middle of the face).
	FaceOutlineNormal = LakeMaterial(TEXT("MI_FaceOutline"));
	FaceOutlineSurprised = LakeMaterial(TEXT("MI_FaceOutlineSurprised"));
	if (bDrawOutlines && FaceOutlineNormal && FaceOutlineSurprised)
	{
		const FVector Centre(0.f, 0.f, Top - H * 0.5f);
		const FVector Back(-1.5f, 0.f, 0.f);
		TArray<FVector> OutlineVerts;
		for (const FVector& V : Verts)
		{
			OutlineVerts.Add(V - Centre + Back);
		}
		UProceduralMeshComponent* O = NewObject<UProceduralMeshComponent>(this);
		O->SetupAttachment(Parent);
		O->SetRelativeLocation(Centre);
		O->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		O->SetCastShadow(false);
		O->CreateMeshSection(0, OutlineVerts, Tris, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		O->SetMaterial(0, FaceOutlineNormal);
		O->SetBoundsScale(1.5f);
		O->RegisterComponent();
		FaceOutline = O;
	}
}

// ------------------------------------------------------------------ behaviour

void AEnemyCreature::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AEnemyCreature, NetLook, COND_InitialOnly);
	DOREPLIFETIME(AEnemyCreature, NetShow);
}

void AEnemyCreature::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this); // the sun's real shadows: creatures and allies only
	if (Model)
	{
		// Far away, or with SETTINGS -> ENEMIES below HIGHEST: small models animate less often.
		Model->bEnableUpdateRateOptimizations = bFar || FGameSettings::EnemyAnimThrottle(FGameSettings::Get().Enemies);
	}
	Super::Tick(DeltaSeconds);
	UpdateNetShow();
	if (LabyrinthFoe != LabyrinthFoes::EFoe::Count)
	{
		UpdateRoomLight();
	}

	if (IsDead())
	{
		if (KegLeft >= 0.f && (KegLeft -= DeltaSeconds) < 0.f)
		{
			BlowUpKeg(WasKilledByPlayer());
		}
		if (IsHoldingStone() && HasAuthority())
		{
			ReleaseHeldStone(false); // killed holding a stone: it drops where he stood
		}
		bFar = false;
		if (Passenger.IsValid())
		{
			UpdatePassenger(FEnemySense()); // a dead carrier lets go
		}
		if (GrabbedVictim.IsValid())
		{
			LetGoOfVictim(false); // killed carrying the player / an ally off: they drop where they are
		}
		TickThrown(DeltaSeconds);
		Animate(DeltaSeconds);
		return;
	}
	if (IsCarried())
	{
		// Hanging under a flyer: its carrier moves it; nothing to decide until it is dropped.
		Animate(DeltaSeconds);
		return;
	}
	if (!HasAuthority())
	{
		// A joined phone's copy: the host moves it and decides; here it only plays what the host's one does.
		FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
		TickNetCopy(DeltaSeconds);
		AnimateByDistance(DeltaSeconds);
		return;
	}
	TickThrown(DeltaSeconds);
	if (IsFleeing())
	{
		if (GrabbedVictim.IsValid() || bCarryingVictim)
		{
			LetGoOfVictim(false);
		}
		if (HutHome.IsValid())
		{
			TickHutArcher(DeltaSeconds, FEnemySense()); // at home in the hut: goes in and stays there
		}
		else
		{
			TickFleeing(DeltaSeconds);
		}
		Animate(DeltaSeconds);
		return;
	}
	if (GrabbedVictim.IsValid() || bCarryingVictim)
	{
		// Carrying the player / an ally off the castle: nothing else to decide until it throws or lets go.
		TickGrab(DeltaSeconds);
		Animate(DeltaSeconds);
		return;
	}
	// Flyers go straight over the lake; giants of 7 m+ wade straight through it; castle boss walks straight; the rest walk round.
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const bool bStraight = Kind == EEnemyKind::Flyer || HutHome.IsValid() || (bCastleBossBrute && Lake && Lake->IsCastle()) || (Kind == EEnemyKind::Giant && SpawnRules::GiantWadesLake(GiantMetres));
	UpdateSense(DeltaSeconds, 75.f * BodyScale, bStraight);
	if (IsEntering() && Kind != EEnemyKind::Flyer)
	{
		// Out of the woods first, through the invisible boundary (AEnemyBase::TickEntering); then he fights.
		bInFog = true;
		FogEdgeTime = 0.f;
		GetCharacterMovement()->MaxWalkSpeed = Kind == EEnemyKind::Giant ? GiantSpeed()
			: Kind == EEnemyKind::Archer ? FArcherBrain::RunSpeed
			: bCastleBossBrute ? CastleSurvivalRules::BossBrute::RunSpeedCmS : Brain.MoveSpeed() * GetSpeedFactor();
		FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
		WalkToWaypoint(DeltaSeconds);
		Animate(DeltaSeconds);
		return;
	}
	if (bInFog)
	{
		FogEdgeTime += DeltaSeconds;
		const FVector At = Lake ? (GetActorLocation() - Lake->GetActorLocation()) / 100.f : FVector::ZeroVector;
		bInFog = Lake && FogEdgeTime < ClearOfFogSeconds && Lake->GetTerrain().DistanceInsideBoundary(At.X, At.Y) < ClearOfFogMetres;
	}
	if (bRoarsOnArrival && !bInFog)
	{
		bRoarsOnArrival = false;
		PlayRoar(GetActorLocation() + FVector(0, 0, 200.f), 2.f);
		GiantRoar.bSpotted = true; // (that was his first one; the next after the usual time)
		GiantRoar.SinceLast = 0.f;
	}
	if (Kind == EEnemyKind::Giant || bCastleBossBrute)
	{
		// In the castle he comes in through the gateway and the Great Hall instead of walking into its walls.
		if (const APawn* Victim = GetTarget(); Victim && Lake && Lake->IsCastle())
		{
			// On the top storey round the keep: his own way through the hall; anywhere else (the ward's roofs, the storeys
			// below) by the rooms and stairs like everybody.
			auto Feet = [](const APawn* P) { return P->GetActorLocation() - FVector(0, 0, P->GetSimpleCollisionHalfHeight()); };
			auto ByTheKeep = [&](const APawn* P)
			{
				const CastleNav::EZone Zone = CastleNav::ZoneAt(Lake->ToMetres(Feet(P)));
				return Zone <= CastleNav::EZone::RoofN;
			};
			bCastleRoute = !ByTheKeep(this) || !ByTheKeep(Victim);
			const FVector2D Origin(Lake->GetActorLocation());
			Waypoint = bCastleRoute ? Lake->CastleWalkPoint(Feet(this), Feet(Victim))
				: Origin + CastleSurvivalRules::GiantWaypoint((FVector2D(GetActorLocation()) - Origin) / 100.f,
					(FVector2D(Victim->GetActorLocation()) - Origin) / 100.f) * 100.f;
		}
	}
	if (Kind == EEnemyKind::Giant && !bAtGate && !bInFog && GiantRoar.Tick(DeltaSeconds, bLineOfSight, Health / FMath::Max(MaxHealth, 1.f), FMath::FRand()))
	{
		PlayRoar(GetActorLocation() + FVector(0, 0, GiantMetres * 80.f), 1.6f);
	}
	FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
	const FEnemySense In = SensePlayer();
	if (!bHeldForShots) // held for a screenshot: the brain stays where it was put
	{
		switch (Kind)
		{
		case EEnemyKind::Archer:
			if (HutHome.IsValid())
			{
				TickHutArcher(DeltaSeconds, In);
			}
			else
			{
				TickArcher(DeltaSeconds, In);
			}
			break;
		case EEnemyKind::Giant:
			if (bBowGiant)
			{
				TickBowGiant(DeltaSeconds, In);
			}
			else
			{
				TickGiant(DeltaSeconds, In);
			}
			break;
		case EEnemyKind::Flyer: TickFlyer(DeltaSeconds, In); break;
		default:
			if (bCastleBossBrute)
			{
				TickCastleBossBrute(DeltaSeconds, In);
			}
			else if (GrandFoe == GrandSurvival::EFoe::Bomber)
			{
				TickBomber(DeltaSeconds, In);
			}
			else if (GrandFoe == GrandSurvival::EFoe::Thief)
			{
				TickThief(DeltaSeconds);
				if (IsActorBeingDestroyed())
				{
					return;
				}
			}
			else
			{
				TickSpear(DeltaSeconds, In);
			}
			break;
		}
		if (IsWaitingToSee())
		{
			TickPatrol(DeltaSeconds);
		}
	}
	AnimateByDistance(DeltaSeconds);
}

void AEnemyCreature::AnimateByDistance(float DeltaSeconds)
{
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	float Seconds = DeltaSeconds;
	if (!Cam || PosesNow(Cam->GetCameraLocation(), Cam->GetCameraRotation().Vector(), Player && (Player->GetArsenal().GetSpec().bScope || Player->IsZoomedIn()), DeltaSeconds, Seconds))
	{
		Animate(Seconds);
	}
}

void AEnemyCreature::TickSpear(float DeltaSeconds, const FEnemySense& Sense)
{
	FCreatureBrain::FInput In;
	In.bPlayerAlive = Sense.bPlayerAlive;
	In.DistanceToPlayer = Sense.DistanceToPlayer;
	In.bLineOfSight = Sense.bLineOfSight;
	const FCreatureBrain::EState Before = Brain.State;
	const FCreatureBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	if (Brain.State != Before)
	{
		UE_LOG(LogCreature, Verbose, TEXT("%s: state %d -> %d (dist %.0f m, sight %d)"), *GetName(), int32(Before), int32(Brain.State), In.DistanceToPlayer / 100.f, In.bLineOfSight);
	}
	GetCharacterMovement()->MaxWalkSpeed = Brain.MoveSpeed() * GetSpeedFactor();
	if (Out.bMove)
	{
		WalkToWaypoint(DeltaSeconds);
	}
	if (bWalledOff)
	{
		// The player is shut in behind wall-gun walls: no other way, so they beat one down.
		ObstacleTimer -= DeltaSeconds;
		if (ObstacleTimer <= 0.f)
		{
			const FObstacle Ahead = FindObstacle(FVector(Waypoint - FVector2D(GetActorLocation()), 0.f), 120.f);
			ObstacleTimer = Ahead.Wall.IsValid() ? 2.5f : 0.3f;
			if (Ahead.Wall.IsValid())
			{
				Ahead.Wall->Strike(Ahead.Where);
			}
		}
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds);
	}
	if (Out.bReleaseThrow)
	{
		ThrowSpear();
	}
	if (Out.bStabHit && PlayerInFront())
	{
		HurtPlayer(StabDamage);
	}
}

void AEnemyCreature::OnAlerted()
{
	Brain.Alert();
	bGiantRuns |= !IsWaitingToSee();
}

void AEnemyCreature::WaitToSee()
{
	Super::WaitToSee();
	bGiantRuns = false;
	PatrolEnds[0] = PatrolEnds[1] = INDEX_NONE; // about the place where it is now
}

void AEnemyCreature::TickPatrol(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake || !Lake->IsLabyrinth())
	{
		return;
	}
	const FLabyrinthNav& Nav = Lake->GetLabyrinthNav();
	const bool bFlies = Kind == EEnemyKind::Flyer;
	const FVector Feet = Lake->ToMetres(GetActorLocation() - FVector(0, 0, bFlies ? FLabyrinthNav::FlyHeightM * 100.f : GetSimpleCollisionHalfHeight()));
	if (PatrolEnds[0] == INDEX_NONE)
	{
		PatrolEnds[0] = Nav.CellOf(Feet);
		PatrolEnds[1] = Nav.PatrolCell(Feet, FMath::FRand());
		PatrolLeg = 1;
		PatrolLegTime = 0.f;
	}
	if (PatrolEnds[0] == INDEX_NONE || PatrolEnds[1] == INDEX_NONE)
	{
		return; // a cell nobody gets out of: it stands there
	}
	PatrolLegTime += DeltaSeconds;
	const FVector To = Nav.CellFloor(PatrolEnds[PatrolLeg]);
	// Turns round once there, or when something holds it up.
	if (FVector2D::Distance(FVector2D(To), FVector2D(Feet)) < 0.8f || PatrolLegTime > 8.f)
	{
		PatrolLeg = 1 - PatrolLeg;
		PatrolLegTime = 0.f;
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bFlies)
	{
		Move->MaxFlySpeed = FCreatureBrain::WalkSpeed;
		AddMovementInput(FVector(FVector2D(To - Feet).GetSafeNormal(), 0.f), 1.f);
		return;
	}
	Move->MaxWalkSpeed = Kind == EEnemyKind::Giant ? GiantGait::WalkSpeed(GiantMetres) : bCastleBossBrute ? CastleSurvivalRules::BossBrute::WalkSpeedCmS : FCreatureBrain::WalkSpeed;
	Waypoint = FVector2D(Lake->GetActorLocation()) + Nav.NextPoint(Feet, To, GetSimpleCollisionRadius() / 100.f) * 100.f;
	WalkToWaypoint(DeltaSeconds);
}

void AEnemyCreature::TickFleeing(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Kind == EEnemyKind::Flyer)
	{
		// Fly high and away toward the North mountains / out of the map.
		FVector Away = (GetActorLocation() - FleeOrigin).GetSafeNormal2D();
		if (Away.IsNearlyZero())
		{
			Away = FVector::ForwardVector;
		}
		const FVector Dir = (Away + FVector(0.f, 0.f, 0.45f)).GetSafeNormal();
		Move->MaxFlySpeed = FFlyerBrain::FlySpeed * 1.45f;
		AddMovementInput(Dir, 1.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Away.Rotation(), DeltaSeconds, 4.f));
		return;
	}
	if (IsHidingInHut())
	{
		const FVector To = HutHideTarget - GetActorLocation();
		const float Dist2D = To.Size2D();
		if (Dist2D > 60.f)
		{
			Move->MaxWalkSpeed = FCreatureBrain::WalkSpeed;
			const FVector Dir = To.GetSafeNormal2D();
			AddMovementInput(Dir, 1.f);
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), Dir.Rotation(), DeltaSeconds, 5.f));
		}
		return;
	}
	FVector Away = (GetActorLocation() - FleeOrigin).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = FVector::ForwardVector;
	}
	Move->MaxWalkSpeed = Kind == EEnemyKind::Giant ? GiantGait::RunSpeed(GiantMetres) : FCreatureBrain::ChaseSpeed * GetSpeedFactor();
	FlinchTime = 0.f;
	Waypoint = FVector2D(GetActorLocation() + Away * 1000.f);
	WalkToWaypoint(DeltaSeconds); // (round a tree or a rock in the way)
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Away.Rotation(), DeltaSeconds, 6.f));
}

TArray<APawn*> AEnemyCreature::AxeVictims() const
{
	TArray<APawn*> Out;
	const float Feet = GetActorLocation().Z - GetSimpleCollisionHalfHeight();
	TArray<APawn*, TInlineAllocator<6>> Candidates = { GetTarget(), AAllyFighter::Find(GetWorld()), AAllyGunner::Find(GetWorld()) };
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		Candidates.Add(It->Get() ? It->Get()->GetPawn() : nullptr); // (both players in multiplayer)
	}
	for (APawn* V : Candidates)
	{
		if (V && IsTargetAlive(V) && !(IsConfused() && !V->IsA<AEnemyBase>()) // (a confused one never hurts the player's side)
			&& CastleSurvivalRules::BossBrute::SameHeight(Feet - (V->GetActorLocation().Z - V->GetSimpleCollisionHalfHeight())))
		{
			Out.AddUnique(V);
		}
	}
	return Out;
}

void AEnemyCreature::StrikeWithAxe(bool (*Hits)(const FVector2D& Offset, const FVector2D& Forward))
{
	namespace B = CastleSurvivalRules::BossBrute;
	if (IsFleeing())
	{
		return;
	}
	for (APawn* V : AxeVictims())
	{
		FVector2D Offset(V->GetActorLocation() - GetActorLocation()), Forward(GetActorForwardVector());
		if (V->IsA<AEnemyBase>())
		{
			// (turned aside so that the blade comes down on it, TurnToStrike; measured to the near side of a fat body)
			Forward = Forward.GetRotated(-BigFight::AxeLeftDeg);
			Offset -= Offset.GetSafeNormal() * FMath::Clamp(V->GetSimpleCollisionRadius() - 34.f, 0.f, float(Offset.Size()));
		}
		if (Hits(Offset, Forward) && HasClearReach(V))
		{
			const float Damage = V->IsA<AEnemyBase>() ? BigFight::AxeDamage * (IsConfused() ? ConfusionRules::DamageFactor : 1.f) : BlowOnPlayer >= 0.f ? BlowOnPlayer : B::OneHitDamage;
			UGameplayStatics::ApplyDamage(V, Damage, GetController(), this, UDamageType::StaticClass());
		}
	}
}

void AEnemyCreature::Shove(ACharacter* Who, const FVector2D& Way, float Seconds)
{
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(Who); Player && Player->IsNetworked() && Player->HasAuthority() && !Player->IsLocallyControlled())
	{
		Player->ClientShove(Way, Seconds); // the joined phone moves its own player
		return;
	}
	TSharedPtr<FRootMotionSource_ConstantForce> Push = MakeShared<FRootMotionSource_ConstantForce>();
	Push->InstanceName = TEXT("AxeShove");
	Push->AccumulateMode = ERootMotionAccumulateMode::Override;
	Push->Priority = 500;
	Push->Duration = Seconds;
	Push->Force = FVector(Way / Seconds, 0.f);
	Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Push->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	Who->GetCharacterMovement()->ApplyRootMotionSource(Push);
}

AEnemyBase* AEnemyCreature::FoeToFight() const
{
	return Kind == EEnemyKind::Giant || bCastleBossBrute ? Cast<AEnemyBase>(GetTarget()) : nullptr;
}

float AEnemyCreature::FightDistance(const AEnemyBase* Foe) const
{
	const float Mine = GetSimpleCollisionRadius(), Theirs = Foe->GetSimpleCollisionRadius();
	float OtherReach = 0.f;
	if (const AEnemyCreature* Big = Cast<AEnemyCreature>(Foe); Big && Big->GetTarget() == this)
	{
		// (where a giant raises his club, a step nearer)
		OtherReach = Big->bCastleBossBrute ? BigFight::AxeReachCm : Big->Kind == EEnemyKind::Giant && !Big->bBowGiant ? Big->GiantBrain.Reach * 0.85f + FMath::Max(0.f, Mine - 34.f) - 40.f : 0.f;
	}
	return BigFight::Apart(bCastleBossBrute ? BigFight::AxeReachCm : BigFight::ClubReachPerScale * BodyScale, OtherReach, Mine + Theirs);
}

void AEnemyCreature::MakeRoomToStrike(float Seconds)
{
	AEnemyCreature* Foe = Cast<AEnemyCreature>(FoeToFight());
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Foe || Foe->IsDead() || Foe->HutHome.IsValid() || Foe->IsEntering() || Foe->IsCarried() || Foe->ShovedUntil > Now || ShovedUntil > Now
		|| !Foe->GetCharacterMovement()->IsMovingOnGround() || !GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}
	const FVector2D Between(Foe->GetActorLocation() - GetActorLocation());
	const float Missing = FightDistance(Foe) - Between.Size();
	if (Missing <= BigFight::SlackCm)
	{
		return;
	}
	const FVector2D Dir = Between.Size() > 1.f ? Between.GetSafeNormal() : FVector2D(GetActorForwardVector()).GetSafeNormal();
	const FVector2D Way = Dir * FMath::Min(Missing, BigFight::PushSpeedCmS * Seconds);
	const bool bPush = Foe->CanBePushed();
	(bPush ? Foe : this)->ShovedUntil = Now + Seconds;
	Shove(bPush ? Foe : this, bPush ? Way : -Way, Seconds);
}

void AEnemyCreature::TurnToStrike(float DeltaSeconds, float Speed)
{
	if (const AEnemyBase* Foe = FoeToFight())
	{
		FRotator Want = (Foe->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation();
		Want.Yaw += bCastleBossBrute ? BigFight::AxeLeftDeg : 0.f;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, Speed));
	}
}

void AEnemyCreature::ShoveUnderAxe(float Seconds)
{
	namespace B = CastleSurvivalRules::BossBrute;
	const FVector2D Forward = FVector2D(GetActorForwardVector()).GetSafeNormal();
	for (APawn* V : AxeVictims())
	{
		ACharacter* C = Cast<ACharacter>(V);
		const FVector2D Offset(V->GetActorLocation() - GetActorLocation());
		if (!C || V->IsA<AEnemyBase>() || Offset.Size() >= B::TooCloseCm || (Offset.Size() > 60.f && FVector2D::DotProduct(Offset.GetSafeNormal(), Forward) < 0.4f))
		{
			continue;
		}
		// Along the ground, whatever they are doing, and they stop where it ends (or at a wall).
		const FVector2D Way = Forward * B::AxeReachCm - Offset;
		Shove(C, Way, Seconds);
	}
}

void AEnemyCreature::TickCastleBossBrute(float DeltaSeconds, const FEnemySense& RealSense)
{
	namespace B = CastleSurvivalRules::BossBrute;
	// Distances as if both stood on the same floor: having landed on somebody's head he is not "too far away" to chop.
	FEnemySense Sense = RealSense;
	const ALakeWorld* Map = ALakeWorld::Find(GetWorld());
	const bool bGrand = Map && Map->IsGrandCastle();
	const bool bBehindWall = !RealSense.bLineOfSight && Map && (Map->IsLabyrinth() || bGrand); // (as far as the way round is long)
	if (const APawn* Victim = GetTarget(); Victim && !Victim->IsA<AEnemyBase>() && !bBehindWall)
	{
		const float Half = GetSimpleCollisionHalfHeight(), VictimHalf = Victim->GetSimpleCollisionHalfHeight();
		if (B::SameHeight((GetActorLocation().Z - Half) - (Victim->GetActorLocation().Z - VictimHalf)))
		{
			Sense.DistanceToPlayer = FVector2D(Sense.HorizontalDistance, Half - VictimHalf).Size();
		}
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Loc = GetActorLocation();
	const float MovedCm = BossPrevLoc.IsZero() ? 0.f : FVector::Dist2D(Loc, BossPrevLoc);
	BossPrevLoc = Loc;
	BossJumpCooldown = FMath::Max(0.f, BossJumpCooldown - DeltaSeconds);
	UpdateStoop(DeltaSeconds);

	if (bBossPouncing)
	{
		BossAirTime += DeltaSeconds;
		if (!Move->IsFalling() && BossAirTime > 0.05f)
		{
			LandLeap(); // the axe comes down with him
		}
		else
		{
			// How far through the leap he is: the clip's strike must come as his feet touch down.
			const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			FHitResult Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BossLeapFloor), false, this);
			const float Drop = GetWorld()->LineTraceSingleByObjectType(Floor, Loc, Loc - FVector(0, 0, Half + 1500.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
				? FMath::Max(0.f, Floor.Distance - Half) : 0.f;
			BossAir = FMath::Max(BossAir, B::LeapProgress(BossAirTime, GetVelocity().Z, Drop));
		}
	}
	else if (BossLanded >= 0.f)
	{
		BossLanded += DeltaSeconds;
		if (BossLanded > FActionClip::LeapRecoverSeconds)
		{
			BossLanded = -1.f;
		}
	}
	const bool bLeaping = bBossPouncing || BossLanded >= 0.f;

	const bool bCanSprint = bGrand || BossStamina.CanRunAndJump();
	BossStamina.Tick(DeltaSeconds, bCanSprint && !bBossPouncing && MovedCm > 5.f, MovedCm);

	// Pounce jump 3m high & 5m forward when close to player and not tired!
	const bool bChopping = Brain.State == FCreatureBrain::EState::StabWindup || Brain.State == FCreatureBrain::EState::Stab
		|| (Brain.State == FCreatureBrain::EState::Recover && Brain.Progress() < 0.6f);
	if (bCanSprint && !bLeaping && !bChopping && !bStooping && BossJumpCooldown <= 0.f && !Move->IsFalling() && Sense.bPlayerAlive && Sense.bLineOfSight
		&& (!FoeToFight() || FVector::Dist2D(FoeToFight()->GetActorLocation(), Loc) > FightDistance(FoeToFight()) + 100.f) // (not onto one already under his axe)
		&& Sense.DistanceToPlayer >= B::JumpMinDistCm && Sense.DistanceToPlayer <= B::JumpMaxDistCm)
	{
		if (APawn* TargetPawn = GetTarget())
		{
			const FVector2D Dir2D = FVector2D(TargetPawn->GetActorLocation() - Loc).GetSafeNormal();
			const AEnemyBase* Foe = FoeToFight();
			LaunchCharacter(B::JumpVelocity(Dir2D, Foe ? FMath::Clamp(FVector::Dist2D(Foe->GetActorLocation(), Loc) - FightDistance(Foe), 0.f, B::JumpDistanceCm)
				: B::LeapDistance(Sense.HorizontalDistance)), true, true);
			bBossPouncing = true;
			BossAirTime = BossAir = 0.f;
			BossLanded = -1.f;
			SetActorRotation(FVector(Dir2D.X, Dir2D.Y, 0.f).Rotation() + FRotator(0.f, Foe ? BigFight::AxeLeftDeg : 0.f, 0.f));
			PlayRoar(Loc + FVector(0.f, 0.f, 220.f), 1.4f);
			return;
		}
	}

	Move->MaxWalkSpeed = bCanSprint ? B::RunSpeedCmS * (bCastleRoute ? 0.6f : 1.f) : B::WalkSpeedCmS; // (slower by the castle's stairs)
	if (bGrand)
	{
		Move->MaxWalkSpeed = RealSense.bLineOfSight ? BigRunCmS : GrandSurvival::BigCornerCmS;
	}
	if (bLeaping)
	{
		return; // in the air, or pulling the axe out of the ground
	}
	// A wall-gun wall or a tree in his way gets the axe as well.
	bStrikingObstacle = WantsToStrikeObstacle(DeltaSeconds, Brain.State == FCreatureBrain::EState::Chase);
	FCreatureBrain::FInput In;
	In.bPlayerAlive = Sense.bPlayerAlive;
	In.DistanceToPlayer = bStrikingObstacle ? 0.f : Sense.DistanceToPlayer;
	In.bLineOfSight = Sense.bLineOfSight;
	// Near enough to another enemy he stops walking, so there he must chop as well, whatever the height between them: standing on
	// a stone he was "too far away" for the chop and stood there for good.
	const AEnemyBase* Foe = bStrikingObstacle ? nullptr : FoeToFight();
	const bool bNearEnough = Foe && Sense.bLineOfSight && FVector::Dist2D(Foe->GetActorLocation(), Loc) < FightDistance(Foe)
		&& B::SameHeight((Loc.Z - GetSimpleCollisionHalfHeight()) - (Foe->GetActorLocation().Z - Foe->GetSimpleCollisionHalfHeight()));
	if (bNearEnough)
	{
		In.DistanceToPlayer = FMath::Min(In.DistanceToPlayer, Brain.StabRange - 1.f);
	}
	const bool bWasSwinging = Brain.State == FCreatureBrain::EState::StabWindup;
	const FCreatureBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	if (Foe && !bWasSwinging && Brain.State == FCreatureBrain::EState::StabWindup)
	{
		MakeRoomToStrike(B::ChopWindupSeconds);
	}
	if (Brain.State != FCreatureBrain::EState::StabWindup)
	{
		bBossShoved = false;
	}
	else if (!bBossShoved && Brain.Timer <= B::ShoveSeconds)
	{
		bBossShoved = true;
		ShoveUnderAxe(FMath::Max(Brain.Timer, 0.05f));
	}
	if (Out.bMove && !bChopping && !bNearEnough && Brain.State != FCreatureBrain::EState::StabWindup)
	{
		WalkToWaypoint(DeltaSeconds); // he stands still for the chop
	}
	if (Out.bFacePlayer)
	{
		if (bStrikingObstacle)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), (ObstacleAt - Loc).GetSafeNormal2D().Rotation(), DeltaSeconds, 8.f));
		}
		else if (Foe)
		{
			TurnToStrike(DeltaSeconds, 9.f);
		}
		else
		{
			TurnTowardsPlayer(DeltaSeconds);
		}
	}
	if (Out.bStabHit)
	{
		StrikeWithAxe(&B::ChopHits);
		const FVector Hit = Loc + GetActorForwardVector() * B::AxeReachCm - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
		{
			FImpactInfo Dirt;
			Dirt.Kind = EImpactKind::Dirt;
			Dirt.Point = Hit;
			Dirt.Color = FLinearColor(0.32f, 0.21f, 0.11f);
			Dirt.Scale = 2.f;
			Fx->SpawnImpact(Dirt);
		}
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayWallRise(Hit);
		}
		ShakeNear(GetWorld(), Hit, B::ChopShake, 25.f);
		ALakeGameState::Share(GetWorld(), ENetEvent::AxeChop, Hit);
		StrikeObstacle(B::AxeReachCm);
	}
}

void AEnemyCreature::LandLeap()
{
	namespace B = CastleSurvivalRules::BossBrute;
	bBossPouncing = false;
	BossJumpCooldown = B::JumpCooldownSeconds;
	BossLanded = 0.f;
	const FVector Loc = GetActorLocation();
	const FVector Feet = Loc - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector AxeAt = Feet + GetActorForwardVector() * B::AxeReachCm;
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayWallRise(Loc);
	}
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
	{
		for (const FVector& At : { Feet, AxeAt })
		{
			FImpactInfo Dirt;
			Dirt.Kind = EImpactKind::Dirt;
			Dirt.Point = At;
			Dirt.Color = FLinearColor(0.32f, 0.21f, 0.11f);
			Dirt.Scale = 2.5f;
			Fx->SpawnImpact(Dirt);
		}
	}
	ShakeNear(GetWorld(), AxeAt, B::LandShake, 40.f);
	ALakeGameState::Share(GetWorld(), ENetEvent::AxeLand, AxeAt);
	StrikeWithAxe(&B::LeapHits); // under him or under the axe
	StrikeObstacle(B::AxeReachCm);
}

void AEnemyCreature::UpdateStoop(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (Lake && Lake->IsGrandCastle())
	{
		// (His capsule is always the low one there.) Bent under a door or a low arch just ahead of him.
		const FVector Low = GetActorLocation() + FVector(0, 0, 60.f), Ahead = GetVelocity().GetSafeNormal2D() * 220.f;
		const float HeadRoom = 90.f * BodyScale * 2.f - GetSimpleCollisionHalfHeight() - 60.f + 20.f;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BossDoor), false, this);
		FHitResult Hit;
		bool bLow = false;
		for (const FVector& At : { Low, Low + Ahead })
		{
			bLow |= GetWorld()->LineTraceSingleByObjectType(Hit, At, At + FVector(0, 0, HeadRoom), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		}
		StoopAmount = FMath::FInterpTo(StoopAmount, bLow ? 1.f : 0.f, DeltaSeconds, 5.f);
		return;
	}
	if (!Lake || !(Lake->IsCastle() || Lake->IsLabyrinth()))
	{
		return;
	}
	// The gate arch is 4.4 m high and the hall's beams hang at 4.85 m; he is 5.8 m tall. Bent low he gets through. In a
	// labyrinth wherever there is a roof (4.3 m).
	namespace B = CastleSurvivalRules::BossBrute;
	const FVector FeetM = Lake->ToMetres(GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	const bool bWant = Lake->IsLabyrinth() ? !Lake->GetLabyrinthNav().IsOpenAbove(FeetM) : B::StoopsAt(FeetM);
	StoopAmount = FMath::FInterpTo(StoopAmount, bWant ? 1.f : 0.f, DeltaSeconds, 5.f);
	if (bWant == bStooping)
	{
		return;
	}
	const float FullRadius = 36.f * BodyScale, FullHalf = 90.f * BodyScale;
	if (bWant)
	{
		GetCapsuleComponent()->SetCapsuleSize(StoopCapsuleRadius, StoopCapsuleHalfHeight);
		SetActorLocation(GetActorLocation() - FVector(0, 0, FullHalf - StoopCapsuleHalfHeight), false, nullptr, ETeleportType::TeleportPhysics);
		bStooping = true;
		return;
	}
	// Straightens up once there is room for all of him.
	const FVector Up = GetActorLocation() + FVector(0, 0, FullHalf - StoopCapsuleHalfHeight + 5.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossStandUp), false, this);
	FCollisionResponseParams Solid;
	Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	if (!GetWorld()->OverlapBlockingTestByChannel(Up, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(FullRadius, FullHalf), Params, Solid))
	{
		SetActorLocation(Up, false, nullptr, ETeleportType::TeleportPhysics);
		GetCapsuleComponent()->SetCapsuleSize(FullRadius, FullHalf);
		bStooping = false;
	}
}

AEnemyCreature::FObstacle AEnemyCreature::FindObstacle(const FVector& Dir, float LookCm) const
{
	FObstacle Out;
	const FVector Flat = Dir.GetSafeNormal2D();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (Flat.IsNearlyZero())
	{
		return Out;
	}
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius(), Ball = Radius * 0.7f;
	const FVector From = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Ball - 50.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GiantObstacle), false, this);
	FCollisionResponseParams Solid;
	Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, From, From + Flat * (Radius - Ball + LookCm), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Ball), Params, Solid))
	{
		Out.Where = Hit.ImpactPoint;
		Out.Wall = Cast<AWallBlock>(Hit.GetActor());
		if (Lake && !Out.Wall.IsValid())
		{
			Out.Tree = Lake->FindTree(Hit.GetComponent(), Hit.ImpactPoint);
		}
	}
	return Out;
}

void AEnemyCreature::StrikeObstacle(float LookCm)
{
	{
		// A red barrel under the blow.
		const FVector Low = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 50.f);
		ABarrel::StrikeAlong(GetWorld(), Low, Low + GetActorForwardVector() * (GetCapsuleComponent()->GetScaledCapsuleRadius() + LookCm), 40.f);
	}
	const FObstacle Hit = FindObstacle(GetActorForwardVector(), LookCm);
	if (AWallBlock* Wall = Hit.Wall.Get())
	{
		Wall->Strike(Hit.Where);
	}
	else if (Hit.Tree != INDEX_NONE)
	{
		if (ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			Lake->FellTree(Hit.Tree, GetActorForwardVector());
			ALakeGameState::ShareTree(GetWorld(), Hit.Tree, GetActorForwardVector());
		}
	}
}

bool AEnemyCreature::WantsToStrikeObstacle(float DeltaSeconds, bool bFree)
{
	if (!bFree)
	{
		return bStrikingObstacle; // mid-swing: the same thing until it is over
	}
	ObstacleTimer -= DeltaSeconds;
	if (ObstacleTimer > 0.f)
	{
		return false;
	}
	ObstacleTimer = 0.1f;
	const FVector Dir(Waypoint - FVector2D(GetActorLocation()), 0.f);
	const FObstacle Ahead = FindObstacle(Dir, FMath::Max(120.f, GetVelocity().Size2D() * 0.15f));
	ObstacleAt = Ahead.Where;
	return Ahead.IsSet();
}

void AEnemyCreature::UpdateGiantPace(const FEnemySense& In)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	bGiantRuns |= In.bPlayerAlive && In.bLineOfSight && In.DistanceToPlayer < (GrandFoe == GrandSurvival::EFoe::Giant ? GrandSurvival::GiantRunsWithinCm : Lake && Lake->IsLabyrinth() ? GiantGait::LabyrinthRunWithinCm : GiantGait::RunWithinCm);
	// (Indoors in the castle there are tight corners and stairs.)
	GetCharacterMovement()->MaxWalkSpeed = FMath::Min(GiantSpeed(), bCastleRoute ? 450.f : UE_MAX_FLT);
	if (GrandFoe == GrandSurvival::EFoe::Giant)
	{
		GetCharacterMovement()->MaxWalkSpeed = In.bLineOfSight ? FMath::Min(GiantSpeed(), BigRunCmS) : GrandSurvival::BigCornerCmS;
	}
}

void AEnemyCreature::TickBowGiant(float DeltaSeconds, const FEnemySense& In)
{
	UpdateGiantPace(In);
	const float Before = BowBrain.State == FBowGiantBrain::EState::Eat ? BowBrain.Progress() : 0.f;
	const FBowGiantBrain::FOutput Out = BowBrain.Update(DeltaSeconds, In, Health / FMath::Max(MaxHealth, 1.f));
	if (Out.bMove)
	{
		WalkToWaypoint(DeltaSeconds, 2.f);
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 5.f);
	}
	if (Out.bRelease)
	{
		ShootGiantArrow();
	}
	if (BowBrain.State == FBowGiantBrain::EState::Eat && FMath::FloorToInt(BowBrain.Progress() * 4.f) > FMath::FloorToInt(Before * 4.f))
	{
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayImpact(SoundSynth::EImpactSound::Flesh, GetActorLocation() + FVector(0, 0, 200.f)); // a bite
		}
	}
	if (Out.bAte)
	{
		Health = FMath::Min(MaxHealth, Health + MaxHealth * BowGiantRules::HealPerDrumstick);
		UE_LOG(LogCreature, Log, TEXT("Bow giant ate a drumstick: %.0f / %.0f health, %d left"), Health, MaxHealth, BowBrain.Drumsticks);
	}
}

void AEnemyCreature::HoldActionForShots(uint8 State, float Progress)
{
	bHeldForShots = true;
	const float Left = 1.f - FMath::Clamp(Progress, 0.f, 1.f);
	if (Kind == EEnemyKind::Spear)
	{
		Brain.State = FCreatureBrain::EState(State);
		Brain.Timer = Left * Brain.StateTime(Brain.State);
	}
	if (Kind == EEnemyKind::Giant)
	{
		GiantBrain.State = FGiantBrain::EState(State);
		const FGiantBrain::EState S = GiantBrain.State;
		GiantBrain.Timer = Left * (S == FGiantBrain::EState::Windup ? GiantBrain.WindupTime : S == FGiantBrain::EState::Smash ? GiantBrain.SmashTime : GiantBrain.RecoverTime);
	}
	else if (Kind == EEnemyKind::Archer)
	{
		ArcherBrain.State = FArcherBrain::EState(State);
		ArcherBrain.Timer = Left * (ArcherBrain.State == FArcherBrain::EState::Draw ? ArcherBrain.DrawTime : ArcherBrain.NockTime);
	}
}

void AEnemyCreature::TickArcher(float DeltaSeconds, const FEnemySense& In)
{
	const FArcherBrain::FOutput Out = ArcherBrain.Update(DeltaSeconds, In);
	GetCharacterMovement()->MaxWalkSpeed = FArcherBrain::RunSpeed;
	if (Out.bMove)
	{
		WalkToWaypoint(DeltaSeconds);
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 10.f);
	}
	if (Out.bLoose)
	{
		ShootArrow();
	}
	if (Out.bBashHit && PlayerInFront())
	{
		HurtPlayer(BashDamage);
	}
}

void AEnemyCreature::StationInHut(AChickenHut* Hut, int32 Slot, const FVector2D& AtMetres)
{
	if (!Hut)
	{
		return;
	}
	HutHome = Hut;
	HutSlot = Slot;
	ArcherBrain.ShootMinRange = ArcherBrain.BashRange; // can't step back or closer: always shoots
	ArcherBrain.ShootMaxRange = HutArcherRules::ShootRangeCm;
	ArrowSpeed = HutArcherRules::ArrowSpeedCmS;
	// Hung on the hut (which walks and sways) instead of standing on it by physics.
	GetCharacterMovement()->DisableMovement();
	AttachToActor(Hut, FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeLocation(FVector(AtMetres, ChickenHutRules::FloorHeight) * 100.f + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f));
}

bool AEnemyCreature::IsAtHutPost() const
{
	return HutHome.IsValid() && HutArcherRules::IsPost(HutSlot)
		&& FVector2D::Distance(FVector2D(GetRootComponent()->GetRelativeLocation()) / 100.f, HutArcherRules::Spot(HutSlot)) < 0.05f;
}

void AEnemyCreature::OnTeleported()
{
	BossPrevLoc = FVector::ZeroVector;
	if (HutHome.IsValid())
	{
		// Swapped out of the hut: from now on an archer like any other.
		HutHome.Reset();
		HutSlot = INDEX_NONE;
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		const AEnemyCreature* Default = GetDefault<AEnemyCreature>();
		ArcherBrain.ShootMinRange = Default->ArcherBrain.ShootMinRange;
		ArcherBrain.ShootMaxRange = Default->ArcherBrain.ShootMaxRange;
		ArrowSpeed = Default->ArrowSpeed;
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}

void AEnemyCreature::TickHutArcher(float DeltaSeconds, const FEnemySense& In)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->MovementMode != MOVE_None)
	{
		Move->DisableMovement();
	}
	const AChickenHut* Hut = HutHome.Get();
	const FVector Local = GetRootComponent()->GetRelativeLocation();
	const FVector2D At = FVector2D(Local) / 100.f;
	const FVector2D Goal = IsFleeing() ? HutArcherRules::HideSpot(HutSlot) : HutArcherRules::Spot(HutSlot);
	const FVector2D Next = HutArcherRules::Step(At, Goal, HutArcherRules::WalkSpeed * DeltaSeconds);
	if (!Next.Equals(At, 0.001f))
	{
		SetActorRelativeLocation(FVector(Next * 100.f, Local.Z));
		const FVector Dir = Hut->GetActorTransform().TransformVectorNoScale(FVector(Next - At, 0.f)).GetSafeNormal2D();
		Move->Velocity = Dir * HutArcherRules::WalkSpeed * 100.f; // (for the walking animation)
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Dir.Rotation(), DeltaSeconds, 10.f));
		ArcherBrain.State = FArcherBrain::EState::Approach;
		return;
	}
	Move->Velocity = FVector::ZeroVector;
	const APawn* Victim = GetTarget();
	const bool bVisitor = Victim && Hut->IsInsideHut(Victim->GetActorLocation());
	if (IsFleeing() || !(HutArcherRules::IsPost(HutSlot) || bVisitor))
	{
		// Waiting: looks out of the door.
		const FVector Door = Hut->GetActorTransform().TransformPosition(FVector(HutArcherRules::DoorX, HutArcherRules::DoorOutY, 0.f) * 100.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), (Door - GetActorLocation()).GetSafeNormal2D().Rotation(), DeltaSeconds, 5.f));
		ArcherBrain.State = FArcherBrain::EState::Approach;
		return;
	}
	TickArcher(DeltaSeconds, In);
	if (ArcherBrain.State == FArcherBrain::EState::Approach)
	{
		TurnTowardsPlayer(DeltaSeconds, 5.f); // (nobody in sight: keeps looking their way)
	}
}

void AEnemyCreature::HoldAtGate(const FVector& FaceDir, const FVector& Spot)
{
	bAtGate = true;
	bGateFight = false;
	GateSpot = Spot;
	GateFaceDir = FaceDir.GetSafeNormal2D().IsNearlyZero() ? FVector::ForwardVector : FaceDir.GetSafeNormal2D();
	GateRoarTimer = 0.f; // roars as he arrives
	SetActorRotation(GateFaceDir.Rotation());
}

void AEnemyCreature::ReleaseFromGate()
{
	if (!bAtGate)
	{
		return;
	}
	bAtGate = false;
	if (IsDead())
	{
		return; // fell through it
	}
	GiantBrain.State = FGiantBrain::EState::Approach;
	GiantBrain.Timer = 0.f;
	RoarAtGate(true); // the gate gives way: heard all over the castle
}

void AEnemyCreature::PlayRoar(const FVector& Where, float Volume)
{
	++Roars;
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayRoar(Where, Volume);
	}
	ALakeGameState::Share(GetWorld(), ENetEvent::Roar, Where, Volume);
}

void AEnemyCreature::RoarAtGate(bool bLoud)
{
	const FVector RoarAt = GetActorLocation() + FVector(0, 0, GiantMetres * 40.f);
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGateRoar(RoarAt, bLoud ? 3.2f : 2.4f);
	}
	AFPSCharacter::ShakeViews(GetWorld(), RoarAt, CastleSurvivalRules::GateRoarShake * (bLoud ? 2.f : 1.f));
	ALakeGameState::Share(GetWorld(), ENetEvent::GateRoar, RoarAt, bLoud ? 2.f : 1.f);
}

void AEnemyCreature::TickGiantAtGate(float DeltaSeconds)
{
	// He clubs the gate over and over: the brain's own windup / smash / recover, with the "target" always in reach;
	// each blow thuds on the gate instead of hurting anyone.
	FEnemySense AtGate;
	AtGate.DistanceToPlayer = 0.f;
	AtGate.bLineOfSight = true;
	AtGate.bPlayerAlive = true;
	const FGiantBrain::FOutput Out = GiantBrain.Update(DeltaSeconds, AtGate);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), GateFaceDir.Rotation(), DeltaSeconds, 4.f));
	if (Out.bSmashHit)
	{
		// On the door itself (its outer face is ~3 m ahead of him), at club height: small wood chips, not a cloud
		// that hides him.
		const FVector Hit = GetActorLocation() + GateFaceDir * 260.f + FVector(0, 0, 60.f);
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayGateSlam(Hit);
		}
		AFPSCharacter::ShakeViews(GetWorld(), Hit, CastleSurvivalRules::GateBlowShake);
		ALakeGameState::Share(GetWorld(), ENetEvent::GateSlam, Hit);
		if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
		{
			FImpactInfo Chips;
			Chips.Kind = EImpactKind::Dust;
			Chips.Point = Hit;
			Chips.Normal = -GateFaceDir;
			Chips.Color = FLinearColor(0.35f, 0.24f, 0.15f);
			Chips.Scale = 0.9f;
			Fx->SpawnImpact(Chips);
		}
	}
	GateRoarTimer -= DeltaSeconds;
	if (GateRoarTimer <= 0.f)
	{
		GateRoarTimer = FMath::FRandRange(6.f, 9.f);
		RoarAtGate(false);
	}
}

bool AEnemyCreature::IsHoldingStone() const
{
	return HeldStone && HeldStone->IsVisible();
}

void AEnemyCreature::ReleaseHeldStone(bool bThrow)
{
	if (!IsHoldingStone())
	{
		return;
	}
	FTransform From = HeldStone->GetComponentTransform();
	From.SetLocation(Cover::ClearStart(this, From.GetLocation(), 20.f)); // (his arms may reach through a wall)
	HeldStone->SetVisibility(false);
	if (Model)
	{
		Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	}
	FVector Velocity = FVector::ZeroVector;
	if (bThrow)
	{
		if (const APawn* Victim = GetTarget())
		{
			// Aimed at the chest, a little ahead of where they are running.
			float Seconds = 1.f;
			FGiantStoneThrow::LaunchVelocity(From.GetLocation(), Victim->GetActorLocation(), Seconds);
			const FVector Lead = Victim->GetActorLocation() + Victim->GetVelocity() * Seconds * 0.5f;
			Velocity = FGiantStoneThrow::LaunchVelocity(From.GetLocation(), Lead, Seconds);
		}
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AGiantStone* Stone = GetWorld()->SpawnActor<AGiantStone>(AGiantStone::StaticClass(), From, P))
	{
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		Stone->Launch(HeldStone->GetStaticMesh(), Lake ? Lake->GetRockMaterial() : nullptr, From, Velocity, this, FGiantStoneThrow::Damage * BigFight::Might(GiantMetres), bStoneFromGround);
		ALakeGameState::ShareMissile(GetWorld(), this, ENetMissile::Stone, From.GetLocation(), Velocity, From.GetScale3D().X);
	}
}

void AEnemyCreature::HoldStone(UStaticMesh* Mesh, const FVector& Scale, UMaterialInterface* Material)
{
	if (!HeldStone)
	{
		HeldStone = NewObject<UStaticMeshComponent>(this);
		HeldStone->SetupAttachment(GetRootComponent());
		HeldStone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HeldStone->RegisterComponent();
	}
	HeldStone->SetStaticMesh(Mesh);
	HeldStone->SetMaterial(0, Material);
	HeldStone->SetRelativeScale3D(Scale);
	HeldStone->SetVisibility(true);
	if (Model)
	{
		// The rock leaves from his hands: they must move even while nobody is looking at him.
		Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
}

void AEnemyCreature::HoldStoneForShots()
{
	HoldActionForShots(uint8(FGiantBrain::EState::Windup), 1.f);
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		HoldStone(Lake->GetRandomRockMesh(), FVector(1.35f), Lake->GetRockMaterial());
		HeldStone->SetRelativeLocation(StoneHighPoint());
	}
}

FVector AEnemyCreature::StoneHighPoint() const
{
	if (!Model || !HeldStone || !HeldStone->GetStaticMesh())
	{
		return FVector(5.f * BodyScale, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 1.1f);
	}
	// Between his two hands, resting on them: the rock's middle is most of its radius further out along the arms.
	const FVector Hands = (Model->GetSocketLocation(TEXT("LeftHand")) + Model->GetSocketLocation(TEXT("RightHand"))) * 0.5f;
	const FVector Shoulders = (Model->GetSocketLocation(TEXT("LeftArm")) + Model->GetSocketLocation(TEXT("RightArm"))) * 0.5f;
	const FBox Box = HeldStone->GetStaticMesh()->GetBoundingBox();
	const FVector Scale = HeldStone->GetRelativeScale3D();
	const float Out = 0.35f * Box.GetSize().GetMax() * Scale.X + 12.f * BodyScale;
	const FVector Centre = GetActorTransform().InverseTransformPosition(Hands + (Hands - Shoulders).GetSafeNormal() * Out);
	return Centre - HeldStone->GetRelativeRotation().RotateVector(Box.GetCenter() * Scale);
}

bool AEnemyCreature::TickGiantStone(float DeltaSeconds, const FEnemySense& In)
{
	ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return false;
	}
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float HealthFraction = Health / FMath::Max(MaxHealth, 1.f);
	if (!StoneThrow.IsBusy())
	{
		if (!StoneThrow.HasThrowsLeft() || HealthFraction >= FGiantStoneThrow::HealthBelow || JumpTime >= 0.f
			|| GiantBrain.State != FGiantBrain::EState::Approach)
		{
			return false;
		}
		StoneSeekTimer -= DeltaSeconds;
		if (StoneSeekTimer > 0.f)
		{
			return false;
		}
		StoneSeekTimer = 0.5f;
		float Dist = -1.f;
		// (Multiplayer: always out of the ground. Big stones that wander about would lie elsewhere on the other phone.)
		const int32 Index = Lake->IsMultiplayer() ? INDEX_NONE : Lake->FindFreeBigStone(GetActorLocation(), FGiantStoneThrow::SeekRadiusCm + Radius, &Dist);
		if (In.DistanceToPlayer < GiantBrain.Reach || !StoneThrow.WantsToStart(HealthFraction, In.DistanceToPlayer, In.bLineOfSight, In.bPlayerAlive))
		{
			return false;
		}
		StoneTarget = Index;
		bStoneFromGround = Index == INDEX_NONE;
		if (bStoneFromGround)
		{
			UStaticMesh* Rock = Lake->GetRandomRockMesh();
			if (!Rock)
			{
				return false;
			}
			StoneThrow.StartFromGround();
			HoldStone(Rock, FVector(FMath::FRandRange(1.2f, 1.5f) * FMath::Clamp(GiantMetres / 5.f, 1.f, 2.5f)), Lake->GetRockMaterial());
			const FVector Where = GetActorLocation() + GetActorForwardVector() * 65.f * BodyScale - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 20.f);
			if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
			{
				FImpactInfo Dust;
				Dust.Kind = EImpactKind::Dust;
				Dust.Point = Where;
				Dust.Color = FLinearColor(0.45f, 0.36f, 0.26f);
				Dust.Scale = 4.f;
				Fx->SpawnImpact(Dust);
			}
			if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
			{
				Audio->PlayWallRise(Where);
			}
			ALakeGameState::Share(GetWorld(), ENetEvent::StoneOut, Where);
		}
		else
		{
			StoneThrow.Start();
		}
		UE_LOG(LogCreature, Log, TEXT("%s goes for a stone (%s, throw %d of %d)"), *GetName(), bStoneFromGround ? TEXT("out of the ground") : TEXT("a big one nearby"), StoneThrow.Thrown + 1, StoneThrow.Allowed);
	}
	float ToStone = 0.f;
	if (StoneThrow.State == FGiantStoneThrow::EState::GoToStone)
	{
		const float D = Lake->DistanceToBigStone(StoneTarget, GetActorLocation());
		ToStone = D < 0.f ? -1.f : FMath::Max(0.f, D - Radius);
	}
	const FGiantStoneThrow::FOutput Out = StoneThrow.Update(DeltaSeconds, ToStone, 70.f * BodyScale, In.bPlayerAlive);
	if (Out.bMoveToStone && Lake->GetBigStones().IsValidIndex(StoneTarget))
	{
		const FVector Dir = (Lake->GetBigStones()[StoneTarget].Location - GetActorLocation()).GetSafeNormal2D();
		AddMovementInput(Dir, 1.f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Dir.Rotation(), DeltaSeconds, 5.f));
	}
	if (Out.bPickUp)
	{
		UStaticMesh* StoneMesh = nullptr;
		FTransform StoneT;
		if (!Lake->TakeBigStone(StoneTarget, StoneMesh, StoneT))
		{
			StoneThrow.Abort(); // another giant got there first
			GiantBrain.State = FGiantBrain::EState::Approach;
			return false;
		}
		HoldStone(StoneMesh, StoneT.GetScale3D(), Lake->GetRockMaterial());
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 3.f);
	}
	// The body plays the club smash (lift = windup, throw = smash) without the club; the stone goes from the ground
	// into his hands and stays in them until it flies.
	const float P = StoneThrow.Progress();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Low(65.f * BodyScale, 0.f, -Half * 0.75f), InHands = StoneHighPoint();
	switch (StoneThrow.State)
	{
	case FGiantStoneThrow::EState::GoToStone:
		GiantBrain.State = FGiantBrain::EState::Approach;
		break;
	case FGiantStoneThrow::EState::Lift:
		GiantBrain.State = FGiantBrain::EState::Windup;
		GiantBrain.Timer = (1.f - P) * GiantBrain.WindupTime;
		if (HeldStone)
		{
			HeldStone->SetRelativeLocation(FMath::Lerp(Low, InHands, FMath::SmoothStep(0.f, 0.8f, P)));
		}
		break;
	case FGiantStoneThrow::EState::Throw:
		// It leaves his hands while they are still high in front; the recovery carries the swing on down.
		GiantBrain.State = FGiantBrain::EState::Smash;
		GiantBrain.Timer = (1.f - 0.4f * P) * GiantBrain.SmashTime;
		if (HeldStone)
		{
			HeldStone->SetRelativeLocation(InHands);
		}
		break;
	case FGiantStoneThrow::EState::Recover:
		GiantBrain.State = FGiantBrain::EState::Recover;
		GiantBrain.Timer = (1.f - P) * GiantBrain.RecoverTime;
		break;
	default:
		GiantBrain.State = FGiantBrain::EState::Approach;
		break;
	}
	if (Out.bRelease)
	{
		ReleaseHeldStone(true);
		UE_LOG(LogCreature, Log, TEXT("%s throws a stone (%d of %d)"), *GetName(), StoneThrow.Thrown, StoneThrow.Allowed);
	}
	return true;
}

bool AEnemyCreature::FightsOutsideGate(const FEnemySense& In) const
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const APawn* Victim = GetTarget();
	return Lake && Victim && In.bPlayerAlive && In.DistanceToPlayer < (bGateFight ? 4500.f : 2800.f) && (bGateFight || In.bLineOfSight)
		&& CastleNav::IsRoof(CastleNav::ZoneAt(Lake->ToMetres(Victim->GetActorLocation() - FVector(0, 0, Victim->GetSimpleCollisionHalfHeight()))));
}

void AEnemyCreature::TickGiant(float DeltaSeconds, const FEnemySense& In)
{
	UpdateGiantPace(In);
	if (bAtGate)
	{
		const bool bFight = FightsOutsideGate(In);
		if (bFight != bGateFight)
		{
			bGateFight = bFight;
			GiantBrain.State = FGiantBrain::EState::Approach;
			GiantBrain.Timer = 0.f;
			if (bFight)
			{
				RoarAtGate(false); // turns on them
			}
		}
		if (!bFight)
		{
			if (FVector::Dist2D(GetActorLocation(), GateSpot) < 90.f)
			{
				TickGiantAtGate(DeltaSeconds);
				return;
			}
			// (Back) to the gate.
			if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
			{
				const FVector Down(0, 0, GetSimpleCollisionHalfHeight());
				GetCharacterMovement()->MaxWalkSpeed = GiantGait::WalkSpeed(GiantMetres);
				Waypoint = FVector::Dist2D(GetActorLocation(), GateSpot) < 800.f ? FVector2D(GateSpot)
					: Lake->CastleWalkPoint(GetActorLocation() - Down, FVector(GateSpot.X, GateSpot.Y, GetActorLocation().Z - Down.Z));
				WalkToWaypoint(DeltaSeconds, 2.f);
				SetActorRotation(FMath::RInterpTo(GetActorRotation(), (FVector(Waypoint, 0.f) - GetActorLocation()).GetSafeNormal2D().Rotation(), DeltaSeconds, 5.f));
			}
			return;
		}
	}
	if (TickGiantStone(DeltaSeconds, In))
	{
		return;
	}
	// A wall-gun wall or a tree in his way: he clubs it (a wall takes 3 blows, a tree 1).
	bStrikingObstacle = WantsToStrikeObstacle(DeltaSeconds, GiantBrain.State == FGiantBrain::EState::Approach);
	FEnemySense Sense = In;
	if (bStrikingObstacle)
	{
		Sense.DistanceToPlayer = 0.f;
	}
	const bool bWasSwinging = GiantBrain.State == FGiantBrain::EState::Windup;
	const FGiantBrain::FOutput Out = GiantBrain.Update(DeltaSeconds, Sense);
	const AEnemyBase* Foe = bStrikingObstacle ? nullptr : FoeToFight();
	if (Foe && !bWasSwinging && GiantBrain.State == FGiantBrain::EState::Windup)
	{
		MakeRoomToStrike(GiantBrain.WindupTime);
	}
	if (Out.bMove)
	{
		WalkToWaypoint(DeltaSeconds, 2.f);
	}
	// Jump over a big stone on the way (the Meshy jump clip), not while swinging the club.
	JumpCooldown = FMath::Max(0.f, JumpCooldown - DeltaSeconds);
	if (JumpTime >= 0.f)
	{
		JumpTime += DeltaSeconds;
		if (!JumpClip || JumpTime > JumpClip->GetPlayLength())
		{
			JumpTime = -1.f;
			JumpCooldown = FGiantJump::CooldownS;
		}
	}
	else if (JumpClip && Out.bMove && JumpCooldown <= 0.f)
	{
		const FVector2D Pos(GetActorLocation()), Vel(GetVelocity());
		if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
		{
			for (const ALakeWorld::FBigStone& Stone : Lake->GetBigStones())
			{
				if (!Stone.bTaken && FGiantJump::StoneAhead(Pos, Vel, Vel.Size(), FVector2D(Stone.Location), HeightCm * BodyScale))
				{
					JumpTime = 0.f;
					break;
				}
			}
		}
	}
	if (Out.bFacePlayer && bStrikingObstacle)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), (ObstacleAt - GetActorLocation()).GetSafeNormal2D().Rotation(), DeltaSeconds, 5.f));
	}
	else if (Out.bFacePlayer && Foe)
	{
		TurnToStrike(DeltaSeconds, 5.f);
	}
	else if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 3.f);
	}
	if (Out.bSmashHit)
	{
		const float Down = GetSimpleCollisionHalfHeight();
		ShakeGround(GetActorLocation() + GetActorForwardVector() * BigFight::ClubReachPerScale * BodyScale - FVector(0, 0, Down), true);
		if (In.DistanceToPlayer < GiantBrain.Reach && PlayerInFront(0.2f))
		{
			const AFPSCharacter* Player = Cast<AFPSCharacter>(GetTarget());
			HurtPlayer(Foe ? BigFight::ClubDamage(GiantMetres) : Player && BlowOnPlayer >= 0.f ? BlowOnPlayer : ClubHitDamage(ClubDamage * BigFight::Might(GiantMetres), Player ? Player->GetHealth() : -1.f)); // one club hit kills the player
		}
		StrikeObstacle(GiantBrain.Reach * 0.6f);
	}
}

TArray<UObject*> AEnemyCreature::LoadFireFlyer()
{
	const TCHAR* Name = TEXT("Firewing");
	return { LoadObject<USkeletalMesh>(nullptr, *ModelAsset(Name, TEXT("SK_")), nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UAnimSequence>(nullptr, *ModelAsset(Name, TEXT("A_"), TEXT("_Run")), nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UMaterialInterface>(nullptr, *ModelAsset(Name, TEXT("MI_")), nullptr, LOAD_NoWarn | LOAD_Quiet),
		LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Flame.M_Flame"), nullptr, LOAD_NoWarn | LOAD_Quiet) };
}

void AEnemyCreature::EnterOverTrees(const FVector2D& EntryXY)
{
	EnterFromWoods(EntryXY);
	bOverTrees = true;
}

bool AEnemyCreature::TickOverTrees(float DeltaSeconds)
{
	if (!IsEntering())
	{
		return false;
	}
	const float Missing = CastleSurvivalRules::FireFlyer::OverTreesM * 100.f - GetHeightAboveGround();
	const FVector Ahead = FVector(GetEntryPoint() - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
	FVector Dir(0.f, 0.f, FMath::Clamp(Missing / 150.f, -1.f, 1.f));
	if (Missing < 60.f)
	{
		Dir += Ahead; // (high enough: not before, or it would fly through the crowns)
	}
	GetCharacterMovement()->MaxFlySpeed = FFlyerBrain::FlySpeed;
	if (FlinchTime <= 0.f)
	{
		AddMovementInput(Dir.GetClampedToMaxSize(1.f), 1.f);
	}
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Ahead.Rotation(), DeltaSeconds, 5.f));
	return true;
}

bool AEnemyCreature::TickOverBattlements(float DeltaSeconds)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const FVector Me = Lake ? Lake->ToMetres(GetActorLocation()) : FVector::ZeroVector;
	const float Out = FMath::Max(FMath::Abs(Me.X), FMath::Abs(Me.Y));
	constexpr float Over = 5.5f; // (so high the invisible wall on the battlements is)
	if (!Lake || !Lake->IsGrandCastle() || Out < GrandCastleLayout::MaxX - 2.5f || (Out < GrandCastleLayout::MaxX - 1.f && Me.Z < GrandCastleLayout::RoofZ + Over))
	{
		return false;
	}
	const float Missing = GrandCastleLayout::RoofZ + Over + 2.2f - Me.Z;
	const FVector Ahead = FVector(FVector2D(FMath::Clamp(Me.X, -58.0, 58.0), FMath::Clamp(Me.Y, -58.0, 58.0)) - FVector2D(Me), 0.f).GetSafeNormal();
	const FVector Dir = FVector(0.f, 0.f, FMath::Clamp(Missing / 1.5f, -1.f, 1.f)) + (Missing < 0.9f ? Ahead : FVector::ZeroVector);
	GetCharacterMovement()->MaxFlySpeed = FFlyerBrain::FlySpeed;
	if (FlinchTime <= 0.f)
	{
		AddMovementInput(Dir.GetClampedToMaxSize(1.f), 1.f);
	}
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Ahead.Rotation(), DeltaSeconds, 5.f));
	return true;
}

void AEnemyCreature::TickFlyer(float DeltaSeconds, const FEnemySense& Sensed)
{
	if ((bOverTrees && TickOverTrees(DeltaSeconds)) || (GrandFoe != GrandSurvival::EFoe::Count && TickOverBattlements(DeltaSeconds)))
	{
		return;
	}
	if (bFireFlyer && TickFireBreath(DeltaSeconds, Sensed))
	{
		return;
	}
	// Carrying: no swooping until the passenger has been dropped.
	FEnemySense In = Sensed;
	if (Passenger.IsValid())
	{
		In.HorizontalDistance = FMath::Max(In.HorizontalDistance, FlyerBrain.DiveStartRange + 200.f);
		In.DistanceToPlayer = FMath::Max(In.DistanceToPlayer, In.HorizontalDistance);
	}
	FFlyerBrain::FOutput Out = FlyerBrain.Update(DeltaSeconds, In);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const APawn* Player = GetTarget();
	if (bOverTrees)
	{
		const float Glide = CastleSurvivalRules::FireFlyer::GlideHeightM(In.HorizontalDistance / 100.f) * 100.f;
		bOverTrees = Glide > Out.HeightCm;
		Out.HeightCm = FMath::Max(Out.HeightCm, Glide);
	}
	// CASTLE DEFENCE: a target on a storey below, or on the other side of the keep, is reached through the closed yard and
	// its arcades (CastleNav); in the rooms it flies low under the ceiling.
	const ALakeWorld* Castle = ALakeWorld::Find(GetWorld());
	if (Castle && !Castle->IsCastle())
	{
		Castle = nullptr;
	}
	bool bRoute = false, bBelow = false, bRoom = false;
	FVector RoutePoint = FVector::ZeroVector;
	if (Castle && Player)
	{
		const FVector MeM = Castle->ToMetres(GetActorLocation());
		const CastleNav::EZone Zone = CastleNav::FlyZoneAt(MeM);
		bRoom = CastleNav::IsIndoorsBelow(Zone) || Zone == CastleNav::EZone::Hall;
		bBelow = bRoom || Zone == CastleNav::EZone::Yard;
		bRoute = CastleNav::NextFlyPoint(MeM, Castle->ToMetres(Player->GetActorLocation() - FVector(0, 0, Player->GetSimpleCollisionHalfHeight())), RoutePoint);
		RoutePoint = Castle->GetActorLocation() + RoutePoint * 100.f;
	}
	else if (const ALakeWorld* Maze = ALakeWorld::Find(GetWorld()); Maze && Maze->IsLabyrinth() && Player)
	{
		// LABYRINTH: through its passages, stairs and shafts, over the walls where there is no roof.
		const FLabyrinthNav& Nav = Maze->GetLabyrinthNav();
		const FVector MeM = Maze->ToMetres(GetActorLocation());
		bRoom = !Nav.IsOpenAbove(MeM);
		bBelow = true;
		bRoute = Nav.NextFlyPoint(MeM, Maze->ToMetres(Player->GetActorLocation()), RoutePoint);
		RoutePoint = Maze->GetActorLocation() + RoutePoint * 100.f;
	}
	else if (Maze && Maze->IsGrandCastle() && Player)
	{
		// GRAND CASTLE: like those on foot (UpdateSense), at its own height; straight on once it sees its target.
		// Under the open sky of the roof as everywhere outdoors.
		const bool bSky = GrandCastleLayout::IsOnRoof(Maze->ToMetres(GetActorLocation()).Z - 1.f) && GrandCastleLayout::IsOnRoof(Maze->ToMetres(Player->GetActorLocation()).Z - 0.9f);
		bRoom = bBelow = !bSky;
		bRoute = !bSky && !In.bLineOfSight && !WayPoint3D.IsZero();
		RoutePoint = WayPoint3D + FVector(0, 0, GrandSurvival::FlyHeightM * 100.f);
	}
	FVector2D RoundXY = Waypoint;
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Lake->GetTerrain().HasLakeCastle() && Player)
	{
		// THE LAKE: round its big castle. Inside (in through a window after somebody, or blown in) and with nobody to see it flies low along
		// the floors and stairs out through a gate, like those on foot: some stayed in there for good, pushing against a wall.
		const FLakeTerrain::FFrame Frame = Lake->GetTerrain().LakeCastleFrame();
		auto Local = [&](const FVector& W) { const FVector M = Lake->ToMetres(W); return FVector(Frame.ToLocal(FVector2D(M)), M.Z - Lake->GetTerrain().LakeCastleBaseZ()); };
		auto IsInside = [](const FVector& P) { return LakeCastleNav::IsIndoors(FVector2D(P)) && P.Z < LakeCastleRules::RoofZ - 0.2f; };
		// (GetHeightAboveGround knows only the ground, not the castle's floors.)
		FHitResult Floor;
		const FVector Low = GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight());
		const float Over = LakeCastleNav::IsIndoors(FVector2D(Local(Low))) && GetWorld()->LineTraceSingleByObjectType(Floor, GetActorLocation(), Low - FVector(0, 0, 2000.f), FCollisionObjectQueryParams(ECC_WorldStatic))
			? float(Low.Z - Floor.ImpactPoint.Z) : GetHeightAboveGround();
		const FVector Me = Local(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() + Over)), Goal = Local(Player->GetActorLocation() - FVector(0, 0, Player->GetSimpleCollisionHalfHeight()));
		const bool bIn = IsInside(Me), bGoalIn = IsInside(Goal);
		if (Goal.Z < LakeCastleRules::RoofZ - 0.2f || !LakeCastleNav::IsIndoors(FVector2D(Goal)) || bIn)
		{
			if (bIn || (bGoalIn && !In.bLineOfSight && FVector2D(Me).Size() < 45.f))
			{
				const FVector2D Next = LakeCastleNav::WalkPoint(Me, Goal);
				const bool bLow = bIn || FVector2D::Distance(Next, FVector2D(Me)) < 9.f;
				bRoom = bBelow = bIn;
				bRoute = !In.bLineOfSight;
				RoutePoint = FVector(FVector2D(Lake->GetActorLocation()) + Frame.ToWorld(Next.X, Next.Y) * 100.f, GetActorLocation().Z + (bLow ? 150.f : Out.HeightCm) - Over);
			}
			else if (!bGoalIn && FVector2D(Me).Size() < 90.f)
			{
				const FVector2D Next = LakeCastleNav::FlyPoint(FVector2D(Me), FVector2D(Goal));
				RoundXY = FVector2D(Lake->GetActorLocation()) + Frame.ToWorld(Next.X, Next.Y) * 100.f;
			}
		}
	}
	if (bRoute && Out.bDive && !In.bLineOfSight)
	{
		FlyerBrain.State = FFlyerBrain::EState::Fly; // it has slipped behind a wall or down the stairs: after it, no use diving
	}
	const float Height = GetHeightAboveGround();
	// Hold about HeightCm above the ground or the water below.
	const float Climb = FMath::Clamp(((IsWaitingToSee() ? 240.f : Out.HeightCm) - Height) / 150.f, -1.f, 1.f);
	FVector Dir(0.f, 0.f, Climb);
	if (Out.bDive && Player)
	{
		Move->MaxFlySpeed = FFlyerBrain::DiveSpeed * FlySpeedFactor;
		Dir = (Player->GetActorLocation() + FVector(0, 0, 20.f) - GetActorLocation()).GetSafeNormal();
	}
	else if (Out.bMove)
	{
		float CruiseSpeed = FFlyerBrain::FlySpeed;
		FVector2D GoalXY = RoundXY;
		if (bCastleFlyer)
		{
			if (const ALakeWorld* Lake = Castle)
			{
				const float LocalX = (GetActorLocation().X - Lake->GetActorLocation().X) / 100.f;
				if (LocalX > CastleSurvivalRules::FarApproachThresholdM)
				{
					// Sweeping in over the North 3D mountains and alpine lake: cruise briskly along its own left/right lane.
					CruiseSpeed = CastleSurvivalRules::FarApproachSpeedCmS;
					const float LaneWeight = FMath::SmoothStep(CastleSurvivalRules::FarApproachThresholdM, 180.f, LocalX);
					GoalXY.Y += CastleApproachOffsetY * 100.f * LaneWeight;
				}
			}
		}
		if (bBelow)
		{
			CruiseSpeed *= 0.7f;
		}
		Move->MaxFlySpeed = CruiseSpeed * FlySpeedFactor;
		FVector Across = FVector(GoalXY - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
		const bool bFollowRoute = bRoute && FlyerBrain.State != FFlyerBrain::EState::Climb;
		if (bFollowRoute)
		{
			Dir = (RoutePoint - GetActorLocation()).GetSafeNormal();
			Across = FVector::ZeroVector;
		}
		else if (bRoom)
		{
			Dir.Z = FMath::Clamp((240.f - Height) / 100.f, -1.f, 1.f);
		}
		if (FlyerBrain.State == FFlyerBrain::EState::Climb)
		{
			// Pull up and away after a swoop, then turn back for the next one.
			Across *= -0.6f;
			Dir.Z = bRoom ? Dir.Z : FMath::Max(Dir.Z, 0.f) * 1.5f;
		}
		Dir += Across;
		// Flying into trees or the house (it heads straight for the player)? Climb up and over them.
		// (Straight above its goal it isn't stuck: with something between them it used to climb there for ever.)
		const bool bOverhead = !bRoute && FVector2D::Distance(GoalXY, FVector2D(GetActorLocation())) < 200.f;
		if (FlinchTime <= 0.f && !bOverhead && (bRoute ? GetVelocity().Size() : GetVelocity().Size2D()) < CruiseSpeed * 0.3f)
		{
			FlyerBlocked += DeltaSeconds;
			if (FlyerBlocked > 0.3f && bBelow)
			{
				FlyerBlocked = 0.f; // a column, an arch: past it sideways
				FlyerSlipTime = 0.5f;
				FlyerSlipSide = FMath::RandBool() ? 1.f : -1.f;
			}
			else if (FlyerBlocked > 0.3f)
			{
				FlyerClimbOver = 1.2f;
			}
		}
		else
		{
			FlyerBlocked = 0.f;
		}
		if (FlyerSlipTime > 0.f && bBelow)
		{
			Dir += FVector::CrossProduct(FVector::UpVector, Dir.GetSafeNormal2D()) * FlyerSlipSide * 1.3f;
		}
	}
	FlyerSlipTime = FMath::Max(0.f, FlyerSlipTime - DeltaSeconds);
	FlyerClimbOver = bBelow ? 0.f : FMath::Max(0.f, FlyerClimbOver - DeltaSeconds);
	if (FlyerClimbOver > 0.f && !Out.bDive)
	{
		Dir.Z = 1.f;
	}
	if (FlinchTime <= 0.f && !Dir.IsNearlyZero())
	{
		AddMovementInput(Dir.GetClampedToMaxSize(1.f), 1.f);
	}
	// Face where it flies (or the player while attacking); compute smooth banking roll from turn rate.
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 10.f);
	}
	else if (GetVelocity().Size2D() > 50.f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), GetVelocity().GetSafeNormal2D().Rotation(), DeltaSeconds, 5.f));
	}
	if (DeltaSeconds > 1e-4f)
	{
		const float YawNow = GetActorRotation().Yaw;
		const float YawRate = FRotator::NormalizeAxis(YawNow - PrevFlyerYaw) / DeltaSeconds;
		PrevFlyerYaw = YawNow;
		const float TargetBank = FMath::Clamp(YawRate * 0.32f, -26.f, 26.f);
		FlyerBankDeg = FMath::FInterpTo(FlyerBankDeg, TargetBank, DeltaSeconds, 6.f);
	}
	if (Out.bSlashHit)
	{
		// CASTLE DEFENCE: a strong big-winged flyer grabs its victim instead of clawing (and carries it off the castle).
		APawn* Victim = GetTarget();
		if (!(Victim && HasClearReach(Victim) && TryGrab(Victim)))
		{
			HurtPlayer(ClawDamage);
		}
	}
	if (Passenger.IsValid())
	{
		UpdatePassenger(Sensed);
	}
}

FTransform AEnemyCreature::HeadFrame() const
{
	if (Model)
	{
		const FTransform Bone = Model->GetSocketTransform(TEXT("Head"));
		return FTransform(Bone.GetRotation() * HeadInBone.GetRotation(), Bone.GetLocation(), FVector(BodyScale));
	}
	// (the primitive body, without the 3D model)
	return Head ? Head->GetComponentTransform() : FTransform(GetActorQuat(), GetActorLocation() + FVector(0.f, 0.f, 50.f));
}

FVector AEnemyCreature::FireMouth() const
{
	return HeadFrame().TransformPosition(FVector(17.f, 0.f, 5.f));
}

bool AEnemyCreature::TickFireBreath(float DeltaSeconds, const FEnemySense& In)
{
	const APawn* Victim = GetTarget();
	const FVector Lips = FireMouth();
	const FVector ToVictim = Victim ? Victim->GetActorLocation() - Lips : FireBreath.Aim * 100.f;
	FEnemySense Sense = In;
	Sense.bPlayerAlive &= Victim != nullptr;
	const FFireBreath::FOutput Out = FireBreath.Update(DeltaSeconds, Sense, ToVictim);
	if (Out.bStarted)
	{
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayFireBreath(Lips);
		}
	}
	if (Out.bBurn)
	{
		// The player and the allies: whoever the jet reaches (not through walls), not only the one it is blown at.
		const float Damage = FMath::Max(1.f, FFireBreath::BurnDamage * (IsConfused() ? ConfusionRules::DamageFactor : FGameSettings::Get().DifficultyScale()));
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (!It->IsA<AEnemyBase>() && FFireBreath::IsInJet(FireBreath.Aim, It->GetActorLocation() - Lips) && HasClearReach(*It))
			{
				UGameplayStatics::ApplyDamage(*It, Damage, GetController(), this, UDamageType::StaticClass());
			}
		}
		ABarrel::StrikeWhere(GetWorld(), [&](const ABarrel& B) { return FFireBreath::IsInJet(FireBreath.Aim, B.GetMiddle() - Lips) && HasClearReach(&B); });
	}
	if (!Out.bBusy)
	{
		return false;
	}
	SurpriseHold = FMath::Max(SurpriseHold, 0.15f); // mouth wide open
	const FRotator Facing(0.f, FireBreath.Aim.Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 10.f));
	return true;
}

void AEnemyCreature::UpdateFlames(float DeltaSeconds)
{
	const bool bBlow = FireBreath.IsBreathing() && !IsDead();
	const float Glow = IsDead() ? 0.f : FireBreath.Glow();
	if (!Flames)
	{
		Flames = NewObject<UFlameJetComponent>(this, NAME_None, RF_Transient);
		Flames->SetupAttachment(GetRootComponent());
		Flames->RegisterComponent();
		Flames->Setup();
	}
	const FVector Lips = FireMouth();
	float Length = FFireBreath::ReachCm;
	if (bBlow)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(FireBreath), false, this);
		FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Lips, Lips + FireBreath.Aim * Length, Solid, Params))
		{
			Length = Hit.Distance;
		}
	}
	Flames->SetHead(HeadFrame(), GetVelocity());
	Flames->Update(DeltaSeconds, bBlow, Lips, FireBreath.Aim, Length, Glow);
}

bool AEnemyCreature::TryGrab(APawn* Victim)
{
	namespace G = CastleSurvivalRules::Grab;
	const ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>();
	const float Factor = GM ? GM->EnemyHealthFactor() : 1.f; // (the rule is about the health of its wave, without it)
	if (!G::CanGrab(bCastleFlyer, bBigWings, MaxHealth / Factor, Health / Factor) || IsDead() || GrabbedVictim.IsValid() || Passenger.IsValid()
		|| !Victim || !IsTargetAlive(Victim) || Victim->ActorHasTag(GrabbedTag()))
	{
		return false;
	}
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	ACharacter* Char = Cast<ACharacter>(Victim);
	if (!Lake || !Lake->IsCastle() || !Char)
	{
		return false;
	}
	const FVector LocalM = (Victim->GetActorLocation() - Lake->GetActorLocation()) / 100.f;
	if (CastleLayout::DistanceInsideCastle(LocalM.X, LocalM.Y) <= 0.f)
	{
		return false;
	}
	// Under a roof (the rooms, the cloisters, the arcades, the Great Hall) there is no lifting anybody away: it claws.
	FHitResult Roof;
	FCollisionQueryParams RoofParams(SCENE_QUERY_STAT(FlyerGrabRoof), false, this);
	RoofParams.AddIgnoredActor(Victim);
	if (GetWorld()->LineTraceSingleByObjectType(Roof, Victim->GetActorLocation(), Victim->GetActorLocation() + FVector(0, 0, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), RoofParams)
		&& Roof.GetComponent() != Lake->GetCastleBoundary())
	{
		return false;
	}
	GrabbedVictim = Victim;
	bCarryingVictim = true;
	Victim->Tags.AddUnique(GrabbedTag());
	GrabDir = G::ThrowDir(FVector2D(LocalM));
	UCharacterMovementComponent* VictimMove = Char->GetCharacterMovement();
	VictimMove->StopMovementImmediately();
	VictimMove->DisableMovement();
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(Victim); Player && Player->IsNetworked() && !Player->IsLocallyControlled())
	{
		Player->TrustTheirPhone(false);
		Player->ClientGrabbed(this);
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->StopMovementImmediately();
	Move->DisableMovement();
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	FlyerBrain.State = FFlyerBrain::EState::Fly;
	FlyerBrain.Timer = 0.f;
	FlinchTime = 0.f;
	UE_LOG(LogTemp, Log, TEXT("Castle flyer grabbed %s (health %.0f / %.0f)"), *Victim->GetName(), Health, MaxHealth);
	return true;
}

void AEnemyCreature::TickGrab(float DeltaSeconds)
{
	namespace G = CastleSurvivalRules::Grab;
	APawn* Victim = GrabbedVictim.Get();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Victim || !IsTargetAlive(Victim) || !Lake || G::LetsGo(MaxHealth, Health))
	{
		LetGoOfVictim(false); // shot below 65%: lets go at once and fights on
		return;
	}
	const FVector Origin = Lake->GetActorLocation();
	const FVector NewM = G::Step((Victim->GetActorLocation() - Origin) / 100.f, GrabDir, DeltaSeconds);
	const FVector VictimLoc = Origin + NewM * 100.f;
	Victim->SetActorLocation(VictimLoc, false, nullptr, ETeleportType::TeleportPhysics);
	// Holding it by the shoulders: its feet just above the victim's head, facing where it carries it.
	const float Above = Victim->GetSimpleCollisionHalfHeight() + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.55f;
	SetActorLocation(VictimLoc + FVector(0.f, 0.f, Above), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FVector(GrabDir, 0.f).Rotation(), DeltaSeconds, 6.f));
	FlyerBankDeg = FMath::FInterpTo(FlyerBankDeg, 0.f, DeltaSeconds, 4.f);
	PrevFlyerYaw = GetActorRotation().Yaw;
	if (G::ReadyToThrow(NewM))
	{
		LetGoOfVictim(true);
	}
}

void AEnemyCreature::LetGoOfVictim(bool bThrow)
{
	namespace G = CastleSurvivalRules::Grab;
	APawn* Victim = GrabbedVictim.Get();
	GrabbedVictim.Reset();
	bCarryingVictim = false;
	if (Victim)
	{
		Victim->Tags.Remove(GrabbedTag());
		if (ACharacter* Char = Cast<ACharacter>(Victim); Char && IsTargetAlive(Victim))
		{
			UCharacterMovementComponent* VictimMove = Char->GetCharacterMovement();
			VictimMove->SetMovementMode(MOVE_Falling);
			VictimMove->Velocity = bThrow ? FVector(GrabDir * G::ThrowSpeedCmS, G::ThrowUpCmS) : FVector::ZeroVector;
		}
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(Victim); Player && Player->IsNetworked() && !Player->IsLocallyControlled())
		{
			Player->TrustTheirPhone(true);
			Player->ClientLetGo(Player->GetActorLocation(), bThrow ? FVector(GrabDir * G::ThrowSpeedCmS, G::ThrowUpCmS) : FVector::ZeroVector);
		}
		if (bThrow)
		{
			ThrownVictim = Victim;
			ThrownSeconds = 0.f;
			UE_LOG(LogTemp, Log, TEXT("Castle flyer threw %s off the castle"), *Victim->GetName());
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Castle flyer let go of %s (health %.0f / %.0f)"), *Victim->GetName(), Health, MaxHealth);
		}
	}
	if (!IsDead())
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		// Back to the fight: pull up and come round again.
		FlyerBrain.State = FFlyerBrain::EState::Climb;
		FlyerBrain.Timer = FlyerBrain.ClimbTime;
	}
}

void AEnemyCreature::TickThrown(float DeltaSeconds)
{
	APawn* Victim = ThrownVictim.Get();
	if (!Victim)
	{
		return;
	}
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!IsTargetAlive(Victim) || !Lake)
	{
		ThrownVictim.Reset();
		return;
	}
	ThrownSeconds += DeltaSeconds;
	const float GroundZ = FMath::Max(Lake->GetGroundZ(FVector2D(Victim->GetActorLocation())), Lake->GetWaterZ());
	const float FeetAboveM = (Victim->GetActorLocation().Z - Victim->GetSimpleCollisionHalfHeight() - GroundZ) / 100.f;
	if (CastleSurvivalRules::Grab::FellOff(FeetAboveM, ThrownSeconds))
	{
		ThrownVictim.Reset();
		if (AFPSCharacter* Player = Cast<AFPSCharacter>(Victim))
		{
			Player->ThrownOffCastle(this);
		}
		else
		{
			UGameplayStatics::ApplyDamage(Victim, 1.0e6f, GetController(), this, UDamageType::StaticClass());
		}
	}
}

void AEnemyCreature::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GrabbedVictim.IsValid())
	{
		LetGoOfVictim(false);
	}
	if (ThrownVictim.IsValid())
	{
		TickThrown(CastleSurvivalRules::Grab::DeadAfterSeconds); // gone before it landed: it falls all the same
	}
	Super::EndPlay(Reason);
}

void AEnemyCreature::OnHurt(float Amount)
{
	// The surprised wide-eyed look.
	SurpriseHold = 0.9f;
	if (!bCastleBossBrute)
	{
		Brain.OnHurt(); // (shots don't hold the boss's axe up)
	}
	ArcherBrain.OnHurt();
	FlyerBrain.OnHurt();
	if (Kind == EEnemyKind::Giant || bCastleBossBrute)
	{
		FlinchTime = 0.f; // too big to be pushed around, or to stop for a hit
		bGiantRuns = true;
	}
	if (IsDead())
	{
		DeathZ = GetActorLocation().Z;
	}
}

void AEnemyCreature::ThrowSpear()
{
	const APawn* Player = GetTarget();
	if (!Player || !HandSpear)
	{
		return;
	}
	const FVector Start = Cover::ClearStart(this, GetActorLocation() + GetActorForwardVector() * 40.f + FVector(0, 0, 80.f), 7.f);
	// Lead the target a little and miss sometimes.
	const float Dist = FVector::Dist(Start, Player->GetActorLocation());
	FVector Target = Player->GetActorLocation() + Player->GetVelocity() * (Dist / ThrowSpeed) * 0.7f;
	Target += FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-20.f, 50.f));
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Start, Target, 0.f, 0.42f))
	{
		Velocity = (Target - Start).GetSafeNormal() * ThrowSpeed + FVector(0, 0, 300.f);
	}
	FActorSpawnParameters Params;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASpearProjectile* Spear = GetWorld()->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), Start, Velocity.Rotation(), Params))
	{
		Spear->Launch(Velocity, this);
		ALakeGameState::ShareMissile(GetWorld(), this, ENetMissile::Spear, Start, Velocity);
	}
	HandSpear->SetVisibility(false, true);
}

void AEnemyCreature::ShootArrow()
{
	const APawn* Player = GetTarget();
	if (!Player)
	{
		return;
	}
	const FVector Start = Cover::ClearStart(this, GetActorLocation() + GetActorForwardVector() * 70.f + FVector(0, 0, 70.f), 5.f); // (never behind a wall it stands at)
	const float Dist = FVector::Dist(Start, Player->GetActorLocation());
	FVector Target = Player->GetActorLocation() + Player->GetVelocity() * (Dist / ArrowSpeed) * 0.8f;
	// Less accurate the further away.
	const float Miss = 40.f + Dist * 0.025f;
	Target += FVector(FMath::FRandRange(-Miss, Miss), FMath::FRandRange(-Miss, Miss), FMath::FRandRange(-20.f, 40.f));
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity(this, Velocity, Start, Target, ArrowSpeed, false, 0.f, 0.f, ESuggestProjVelocityTraceOption::DoNotTrace))
	{
		Velocity = (Target - Start).GetSafeNormal() * ArrowSpeed + FVector(0, 0, 200.f);
	}
	FActorSpawnParameters Params;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASpearProjectile* Arrow = GetWorld()->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), Start, Velocity.Rotation(), Params))
	{
		if (HutHome.IsValid())
		{
			Arrow->IgnoreFriends(this); // never into the back of the one beside it
		}
		Arrow->Launch(Velocity, this, true);
		Arrow->Damage = ArrowDamage;
		ALakeGameState::ShareMissile(GetWorld(), this, ENetMissile::Arrow, Start, Velocity);
	}
}

void AEnemyCreature::ShootGiantArrow()
{
	const APawn* Victim = GetTarget();
	if (!Victim)
	{
		return;
	}
	const FVector Hand = Bow ? Bow->GetComponentLocation() : GetActorLocation() + FVector(0, 0, 130.f);
	const FVector Start = Cover::ClearStart(this, Hand + (Victim->GetActorLocation() - Hand).GetSafeNormal() * 150.f, 15.f);
	const float Miss = BowGiantRules::MissCm(FVector::Dist(Start, Victim->GetActorLocation()));
	const float Angle = FMath::FRandRange(0.f, UE_TWO_PI), Off = Miss * FMath::Sqrt(FMath::FRand());
	const FVector Aim = Victim->GetActorLocation() + FVector(FMath::Cos(Angle) * Off, FMath::Sin(Angle) * Off, 0.f);
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity(this, Velocity, Start, Aim, BowGiantRules::ArrowSpeedCmS, false, 0.f, 0.f, ESuggestProjVelocityTraceOption::DoNotTrace))
	{
		Velocity = (Aim - Start).GetSafeNormal() * BowGiantRules::ArrowSpeedCmS;
	}
	FActorSpawnParameters Params;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ASpearProjectile* Arrow = GetWorld()->SpawnActor<ASpearProjectile>(ASpearProjectile::StaticClass(), Start, Velocity.Rotation(), Params))
	{
		Arrow->LaunchGiantArrow(Velocity, this);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayBowShot(Start);
	}
}

// ------------------------------------------------------------------ procedural animation

void AEnemyCreature::Animate(float DeltaSeconds)
{
	if (!BodyRoot)
	{
		return;
	}

	if (bFireFlyer)
	{
		UpdateFlames(DeltaSeconds);
	}

	// Face: surprise snaps in fast and relaxes slowly.
	SurpriseHold -= DeltaSeconds;
	Surprise = SurpriseHold > 0.f ? FMath::FInterpTo(Surprise, 1.f, DeltaSeconds, 18.f) : FMath::FInterpTo(Surprise, 0.f, DeltaSeconds, 3.f);
	const float Sp = IsDead() ? 1.f : Surprise;
	for (int32 i = 0; i < Eyes.Num(); ++i)
	{
		Eyes[i]->SetRelativeScale3D(FVector(FMath::Lerp(1.f, 1.45f, Sp)));
		Pupils[i]->SetRelativeScale3D(FVector(1.f, FMath::Lerp(1.f, 0.5f, Sp), FMath::Lerp(1.f, 0.5f, Sp)));
		const float Side = i == 0 ? -1.f : 1.f;
		// Angry (inner ends down) -> raised high and arched.
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(22.f, -14.f, Sp)) * Side;
		Brows[i]->SetRelativeRotation(FQuat(FVector::ForwardVector, Angle));
		Brows[i]->SetRelativeLocation(FVector(13.5f + Sp * 1.5f, Side * 8.5f, 35.5f + Sp * 5.f));
	}
	if (FaceMask && (Sp > 0.5f) != bShowingSurprised)
	{
		bShowingSurprised = Sp > 0.5f;
		FaceMask->SetMaterial(0, bShowingSurprised ? FaceSurprised : FaceNormal);
		if (FaceOutline)
		{
			FaceOutline->SetMaterial(0, bShowingSurprised ? FaceOutlineSurprised : FaceOutlineNormal);
		}
	}
	if (Mouth)
	{
		// Wide grin -> rounder, open "O".
		Mouth->SetRelativeScale3D(FVector(1.f, FMath::Lerp(1.f, 0.62f, Sp), FMath::Lerp(1.f, 1.75f, Sp)));
	}

	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	if (IsDead())
	{
		const float T = GetWorld()->GetTimeSeconds() - DeathTime;
		if (Kind == EEnemyKind::Flyer)
		{
			// Drops out of the sky onto the ground (AEnemyBase::Tick, under gravity), wings folded.
			for (int32 i = 0; i < Wings.Num(); ++i)
			{
				Wings[i]->SetRelativeRotation(FRotator(0.f, (i == 0 ? -1.f : 1.f) * 10.f, (i == 0 ? 1.f : -1.f) * 50.f));
			}
		}
		if (Model && ModelAnim && DeathClip)
		{
			// The user's death fall (it brings the body down to the ground itself).
			const FActionClip Fall = FActionClip::Death(T, DeathClip->GetPlayLength());
			ModelAnim->SetOverlay(DeathClip, Fall.Time, Fall.Weight);
			// Whatever he holds falls with him, still in his fist.
			FWeaponHold Hold = ModelAnim->Holds[0];
			Hold.Turn = FMath::Min(Hold.Turn, 1.f - Fall.Weight);
			Hold.OtherReach = Hold.LevelWithOther = 0.f;
			ModelAnim->SetHold(Hold);
			ModelAnim->SetHold(FWeaponHold(), 1);
			if (bBowGiant)
			{
				if (!FMath::IsNearlyEqual(Model->GetRelativeRotation().Yaw, ModelYaw, 0.01f))
				{
					Model->SetRelativeRotation(FRotator(0.f, ModelYaw, 0.f)); // killed mid-shot
				}
				if (HeldDrumstick && HeldDrumstick->IsVisible())
				{
					HeldDrumstick->SetVisibility(false, true);
				}
				if (Bow)
				{
					// The bow tips over with him and ends up flat on the ground.
					Bow->SetUsingAbsoluteRotation(true);
					const float Down = FMath::SmoothStep(FActionClip::BowFallFromS, FActionClip::BowFallToS, T);
					Bow->SetWorldRotation(FQuat::Slerp(GetActorQuat() * FRotator(90.f, 0.f, 0.f).Quaternion(), GetActorQuat() * FRotator(0.f, 60.f, 90.f).Quaternion(), Down));
					SetBowString(0.f, false);
				}
			}
			return;
		}
		// Topple over backwards.
		const float A = Ease(T / (Kind == EEnemyKind::Giant ? 1.4f : 0.7f));
		BodyRoot->SetRelativeRotation(FRotator(A * 88.f, 0.f, A * 10.f));
		return;
	}

	// Walk cycle (a giant's stride is longer).
	const float Scale = BodyScale;
	const bool bFlying = Kind == EEnemyKind::Flyer;
	const float Speed = bFlying ? 0.f : bHeldForShots ? HeldSpeed : GetVelocity().Size2D();
	WalkPhase = bHeldForShots ? HeldPhase * UE_TWO_PI : WalkPhase + DeltaSeconds * Speed / (38.f * Scale);
	const float Amount = FMath::Min(Speed / (300.f * Scale), 1.f);
	const float Swing = FMath::Sin(WalkPhase) * Amount;
	float HipLP = Swing * 32.f, HipRP = -Swing * 32.f;
	float KneeLP = -FMath::Max(0.f, FMath::Cos(WalkPhase)) * 45.f * Amount;
	float KneeRP = -FMath::Max(0.f, -FMath::Cos(WalkPhase)) * 45.f * Amount;
	BodyRoot->SetRelativeLocation(FVector(0, 0, -Half + FMath::Abs(FMath::Cos(WalkPhase)) * 3.f * Amount * Scale));

	// Upper body by state. Angles: shoulder pitch > 0 swings the arm forward/up.
	float SpineLean = -6.f * Amount;         // hunched forward when moving
	float ShL = -Swing * 28.f, ElL = 25.f;
	float ShR = 15.f + Swing * 10.f, ElR = 30.f;
	float HandIn = 0.f;                      // bow giant eating: 0..1 the right hand is at his mouth
	float HeldPitch = -15.f;                 // total pitch of the held spear/club (0 = upright, -90 = pointing forward)
	float SpineTurn = 0.f, Lunge = 0.f;      // spear stab: the chest turned, and -1 = weight right back .. 1 = a long step forward
	float WingFlap = 0.f, WingSweep = 0.f;
	bool bUseBigWingPose = false;
	CastleSurvivalRules::FBigWingFlightPose BigWingPose;
	switch (Kind)
	{
	case EEnemyKind::Archer:
	{
		const float P = ArcherBrain.Progress();
		float BowPitch = 90.f; // bow upright along the hanging arm
		float Pull = 0.f;
		bool bArrow = false;
		switch (ArcherBrain.State)
		{
		case FArcherBrain::EState::Draw:
			// Bow arm straight out at the player, string hand pulls back to the cheek.
			ShL = FMath::Lerp(10.f, 88.f, Ease(P * 2.5f));
			ElL = FMath::Lerp(25.f, 0.f, Ease(P * 2.5f));
			BowPitch = FMath::Lerp(90.f, 0.f, Ease(P * 2.5f));
			ShR = FMath::Lerp(20.f, 82.f, Ease(P * 2.5f));
			ElR = FMath::Lerp(30.f, 150.f, Ease(P));
			Pull = 52.f * Ease(P);
			SpineLean = 4.f;
			bArrow = true;
			break;
		case FArcherBrain::EState::Nock:
			// Lower the bow, reach down to the quiver at the side for the next arrow.
			ShL = FMath::Lerp(88.f, 20.f, Ease(P));
			ElL = FMath::Lerp(0.f, 25.f, Ease(P));
			BowPitch = FMath::Lerp(0.f, 90.f, Ease(P));
			ShR = P < 0.5f ? FMath::Lerp(82.f, -25.f, Ease(P * 2.f)) : FMath::Lerp(-25.f, 20.f, Ease(P * 2.f - 1.f));
			ElR = P < 0.5f ? FMath::Lerp(150.f, 20.f, Ease(P * 2.f)) : 30.f;
			break;
		case FArcherBrain::EState::BashWindup:
			ShL = FMath::Lerp(20.f, 150.f, Ease(P));
			ElL = 10.f;
			break;
		case FArcherBrain::EState::BashRecover:
			ShL = FMath::Lerp(150.f, 15.f, Ease(P * 3.f));
			ElL = 15.f;
			break;
		default:
			ShR = 10.f + Swing * 25.f;
			ShL = 6.f - Swing * 14.f;
			ElL = 50.f; // the bow carried upright in front of the hip
			break;
		}
		if (Bow)
		{
			if (!Model)
			{
				Bow->SetRelativeRotation(FRotator(BowPitch, 0.f, 0.f));
			}
			if (!Model) // (the model's: AnimateBow)
			{
				SetBowString(Pull, bArrow);
			}
		}
		break;
	}
	case EEnemyKind::Giant:
	{
		const float P = GiantBrain.Progress();
		ShR = 25.f + Swing * 12.f;
		ElR = 45.f;
		HeldPitch = -35.f; // club carried forward, head up
		if (bBowGiant)
		{
			// Bow in the left hand, held off the ground in front of him; a drumstick goes to his mouth and back.
			ShL = 30.f - Swing * 8.f;
			ElL = 40.f;
			ShR = 5.f + Swing * 20.f;
			ElR = 30.f;
			if (BowBrain.State == FBowGiantBrain::EState::Eat)
			{
				const float Q = BowBrain.Progress();
				const float Up = FMath::SmoothStep(0.f, 0.15f, Q) * (1.f - FMath::SmoothStep(0.9f, 1.f, Q));
				const float Bite = FMath::Abs(FMath::Sin(Q * UE_PI * 4.f));
				ShR = FMath::Lerp(5.f, 8.f, Up);
				ElR = FMath::Lerp(30.f, 114.f + 8.f * Bite, Up);
				SpineLean = -6.f * Up * Bite;
				HandIn = Up;
			}
			break;
		}
		switch (GiantBrain.State)
		{
		case FGiantBrain::EState::Windup:
			ShR = FMath::Lerp(25.f, 205.f, Ease(P));
			ElR = FMath::Lerp(45.f, -5.f, Ease(P));
			HeldPitch = FMath::Lerp(-35.f, 60.f, Ease(P));
			SpineLean = FMath::Lerp(0.f, 14.f, Ease(P));
			ShL = FMath::Lerp(0.f, 60.f, Ease(P));
			break;
		case FGiantBrain::EState::Smash:
			ShR = FMath::Lerp(205.f, 50.f, Ease(P));
			ElR = FMath::Lerp(-5.f, 0.f, Ease(P));
			HeldPitch = FMath::Lerp(60.f, -110.f, Ease(P));
			SpineLean = FMath::Lerp(14.f, -24.f, Ease(P));
			ShL = 40.f;
			break;
		case FGiantBrain::EState::Recover:
			ShR = FMath::Lerp(50.f, 25.f, Ease(P));
			ElR = FMath::Lerp(0.f, 45.f, Ease(P));
			HeldPitch = FMath::Lerp(-110.f, -35.f, Ease(P));
			SpineLean = FMath::Lerp(-24.f, 0.f, Ease(P));
			break;
		default:
			break;
		}
		break;
	}
	case EEnemyKind::Flyer:
	{
		const float P = FlyerBrain.Progress();
		if (WingScale > CastleSurvivalRules::SmallWingScale) // (the swift ones too)
		{
			// Improved multi-bone flight animation for the big-winged variant:
			// asymmetric sweeping upstroke + powerful downstroke, deep lift heave, dynamic pitch & banking roll.
			bUseBigWingPose = true;
			BigWingPose = CastleSurvivalRules::FBigWingFlightPose::Evaluate(FlapPhase, FlyerBrain.State, P, FlyerBankDeg);
			if (!bHeldForShots)
			{
				FlapPhase += DeltaSeconds * BigWingPose.FlapRate;
				BigWingPose = CastleSurvivalRules::FBigWingFlightPose::Evaluate(FlapPhase, FlyerBrain.State, P, FlyerBankDeg);
			}
			SpineLean = BigWingPose.SpinePitchDeg;
			HipLP = BigWingPose.HipPitchDeg + FMath::Sin(FlapPhase * 0.5f) * 4.f;
			HipRP = BigWingPose.HipPitchDeg - FMath::Sin(FlapPhase * 0.5f) * 4.f;
			KneeLP = KneeRP = BigWingPose.KneePitchDeg;
			ShL = ShR = 50.f;
			ElL = ElR = 60.f;
			if (FlyerBrain.State == FFlyerBrain::EState::Dive)
			{
				ShL = ShR = 155.f;
				ElL = ElR = 5.f;
			}
			else if (FlyerBrain.State == FFlyerBrain::EState::Slash)
			{
				ShL = ShR = FMath::Lerp(165.f, 5.f, Ease(P));
				ElL = ElR = FMath::Lerp(0.f, 45.f, Ease(P));
			}
			WingFlap = BigWingPose.ShoulderFlapDeg;
			WingSweep = BigWingPose.ShoulderSweepDeg;
			for (int32 i = 0; i < Wings.Num(); ++i)
			{
				const float Side = i == 0 ? -1.f : 1.f;
				Wings[i]->SetRelativeRotation(FRotator(BigWingPose.ShoulderTwistDeg, Side * WingSweep, -Side * WingFlap));
			}
			BodyRoot->SetRelativeLocation(FVector(0, 0, -Half + BigWingPose.BodyHeaveCm));
			BodyRoot->SetRelativeRotation(FRotator(0.f, 0.f, BigWingPose.BodyRollDeg));
			break;
		}
		// Original small-winged flyer animation: legs dangle back, body tilted forward, claws ready.
		const float T = GetWorld()->GetTimeSeconds();
		float Flap = 0.f, Sweep = 12.f, FlapRate = 7.f;
		HipLP = -24.f + FMath::Sin(T * 3.f) * 6.f;
		HipRP = -24.f - FMath::Sin(T * 3.f) * 6.f;
		KneeLP = KneeRP = -38.f;
		SpineLean = -22.f;
		ShL = ShR = 45.f;
		ElL = ElR = 55.f;
		switch (FlyerBrain.State)
		{
		case FFlyerBrain::EState::Dive:
			// Wings half folded back, claws thrust forward.
			FlapRate = 2.f;
			Sweep = 38.f;
			SpineLean = -38.f;
			ShL = ShR = 150.f;
			ElL = ElR = 5.f;
			break;
		case FFlyerBrain::EState::Slash:
			ShL = ShR = FMath::Lerp(160.f, 10.f, Ease(P));
			ElL = ElR = FMath::Lerp(0.f, 40.f, Ease(P));
			SpineLean = -10.f;
			FlapRate = 12.f;
			break;
		case FFlyerBrain::EState::Climb:
			FlapRate = 11.f;
			SpineLean = -10.f;
			break;
		default:
			break;
		}
		if (const float Fire = FireBreath.Glow(); bFireFlyer && Fire > 0.f)
		{
			// Draws breath leaning back with its arms spread, then thrusts its head forward to blow.
			FlapRate = 10.f;
			Sweep = 6.f;
			SpineLean = FireBreath.IsBreathing() ? -16.f : 14.f * Fire;
			ShL = ShR = FireBreath.IsBreathing() ? -35.f : 20.f;
			ElL = ElR = 40.f;
		}
		if (!bHeldForShots)
		{
			FlapPhase += DeltaSeconds * FlapRate;
		}
		Flap = FMath::Sin(FlapPhase) * (FlyerBrain.State == FFlyerBrain::EState::Dive ? 8.f : 40.f) + 8.f;
		WingFlap = Flap;
		WingSweep = Sweep;
		for (int32 i = 0; i < Wings.Num(); ++i)
		{
			const float Side = i == 0 ? -1.f : 1.f;
			// Positive "Flap" raises the tips; positive "Sweep" folds them backwards.
			Wings[i]->SetRelativeRotation(FRotator(0.f, Side * Sweep, -Side * Flap));
		}
		// Bob up and down with the wing beats.
		BodyRoot->SetRelativeLocation(FVector(0, 0, -Half - FMath::Cos(FlapPhase) * 6.f));
		break;
	}
	default:
	{
		const float P = Brain.Progress();
		switch (Brain.State)
		{
		case FCreatureBrain::EState::ThrowWindup:
			ShR = FMath::Lerp(15.f, 205.f, Ease(P));
			ElR = FMath::Lerp(30.f, -20.f, Ease(P));
			SpineLean = FMath::Lerp(0.f, 14.f, Ease(P));
			ShL = FMath::Lerp(0.f, 70.f, Ease(P)); // aiming arm
			HeldPitch = -90.f;
			break;
		case FCreatureBrain::EState::Drawing:
			// Follow-through of the throw, then reach over the shoulder for the back spear.
			if (P < 0.25f)
			{
				ShR = FMath::Lerp(205.f, 60.f, Ease(P / 0.25f));
				SpineLean = FMath::Lerp(14.f, -14.f, Ease(P / 0.25f));
			}
			else
			{
				const float Q = (P - 0.25f) / 0.75f;
				ShR = Q < 0.5f ? FMath::Lerp(60.f, 195.f, Ease(Q * 2.f)) : FMath::Lerp(195.f, 20.f, Ease(Q * 2.f - 1.f));
				ElR = Q < 0.5f ? 60.f : 30.f;
				if (Q >= 0.5f && BackSpear && BackSpear->IsVisible())
				{
					BackSpear->SetVisibility(false, true);
					HandSpear->SetVisibility(true, true);
				}
			}
			HeldPitch = 0.f;
			break;
		case FCreatureBrain::EState::Chase:
			SpineLean = -14.f * Amount;
			ShR = -14.f + Swing * 8.f;
			ElR = 66.f;
			HeldPitch = -78.f; // spear levelled at the hip while charging
			break;
		case FCreatureBrain::EState::StabWindup:
			// (user's wish: a big stab) Leans and turns right back, the spear drawn far behind...
			ShR = FMath::Lerp(-14.f, CreatureAnim::StabPose::BackArm, Ease(P));
			ElR = FMath::Lerp(66.f, CreatureAnim::StabPose::BackElbow, Ease(P));
			SpineLean = FMath::Lerp(-6.f, CreatureAnim::StabPose::BackLean, Ease(P));
			SpineTurn = CreatureAnim::StabPose::BackTurn * Ease(P);
			Lunge = -Ease(P);
			HandIn = -CreatureAnim::StabPose::BackWide * Ease(P); // (the arm held out: clear of the spare spear on the back)
			ShL = FMath::Lerp(0.f, 65.f, Ease(P)); // the free arm out at the player
			HeldPitch = -90.f;
			break;
		case FCreatureBrain::EState::Stab:
			// ...then the whole body goes into it: a long step, the chest round and forward, the arm out straight.
			ShR = FMath::Lerp(CreatureAnim::StabPose::BackArm, CreatureAnim::StabPose::OutArm, Ease(P));
			ElR = FMath::Lerp(CreatureAnim::StabPose::BackElbow, CreatureAnim::StabPose::OutElbow, Ease(P));
			SpineLean = FMath::Lerp(CreatureAnim::StabPose::BackLean, CreatureAnim::StabPose::OutLean, Ease(P));
			SpineTurn = FMath::Lerp(CreatureAnim::StabPose::BackTurn, CreatureAnim::StabPose::OutTurn, Ease(P));
			Lunge = FMath::Lerp(-1.f, 1.f, Ease(P));
			HandIn = -CreatureAnim::StabPose::BackWide * (1.f - Ease(P));
			ShL = FMath::Lerp(65.f, -40.f, Ease(P));
			HeldPitch = -90.f;
			break;
		case FCreatureBrain::EState::Recover:
		{
			// Stays out there for a moment, so that one sees it, then draws back.
			const float Q = Ease((P - 0.2f) / 0.8f);
			ShR = FMath::Lerp(CreatureAnim::StabPose::OutArm, -14.f, Q);
			ElR = FMath::Lerp(CreatureAnim::StabPose::OutElbow, 66.f, Q);
			SpineLean = FMath::Lerp(CreatureAnim::StabPose::OutLean, -6.f, Q);
			SpineTurn = FMath::Lerp(CreatureAnim::StabPose::OutTurn, 0.f, Q);
			Lunge = 1.f - Q;
			ShL = FMath::Lerp(-40.f, 0.f, Q);
			HeldPitch = FMath::Lerp(-90.f, -80.f, Q);
			break;
		}
		default:
			break;
		}
		break;
	}
	}
	if (bCastleBossBrute)
	{
		// The axe over the right shoulder; the chop and the leap are the user's clips (below). In the
		// castle's gate and hall he runs bent low.
		ShR = 12.f + Swing * 10.f;
		ElR = 78.f;
		HeldPitch = 8.f - 66.f * StoopAmount;
		SpineLean = FMath::Lerp(-10.f * Amount, -62.f, StoopAmount);
	}
	if (bCastleBossBrute || !Model)
	{
		SpineTurn = Lunge = HandIn = 0.f;
		ShL = bCastleBossBrute ? -Swing * 28.f : ShL;
	}
	// Flinch backwards when shot.
	SpineLean += FlinchTime * 60.f;

	if (Model)
	{
		FPose Pose;
		Pose.SpineTurn = SpineTurn;
		if (Lunge != 0.f)
		{
			// Standing: the left foot steps out, the right one stays; on the move the clip goes on running underneath.
			if (Speed <= 30.f)
			{
				const float Out = FMath::Max(Lunge, 0.f), Back = FMath::Max(-Lunge, 0.f);
				HipLP = FMath::Lerp(HipLP, CreatureAnim::StabPose::StepHip, Out) + 14.f * Back;
				KneeLP = FMath::Lerp(KneeLP, -CreatureAnim::StabPose::StepHip, Out) - 6.f * Back;
				HipRP = FMath::Lerp(HipRP, -CreatureAnim::StabPose::StepHip * 0.75f, Out) + 6.f * Back;
				KneeRP = FMath::Lerp(KneeRP, -4.f, Out) - 14.f * Back;
			}
		}
		Pose.SpineLean = SpineLean;
		Pose.HeadPitch = -SpineLean * 0.6f;
		if (bFireFlyer)
		{
			// Looks down the fire it is going to blow, its mouth wide open before the first flame comes; dead, it hangs open a little.
			const float Open = IsDead() ? 0.35f : FireBreath.MouthOpen();
			Pose.JawDeg = Open * 32.f;
			if (!IsDead())
			{
				Pose.HeadPitch = FMath::Lerp(Pose.HeadPitch, FMath::Clamp(FireBreath.Aim.Rotation().Pitch - SpineLean + 10.f, -60.f, 60.f), Open);
			}
		}
		Pose.ShL = ShL;
		Pose.ElL = ElL;
		Pose.ShR = ShR;
		Pose.ElR = ElR;
		Pose.HandIn = HandIn;
		Pose.HipL = HipLP;
		Pose.HipR = HipRP;
		Pose.KneeL = KneeLP;
		Pose.KneeR = KneeRP;
		Pose.WingFlap = WingFlap;
		Pose.WingSweep = WingSweep;
		Pose.bBigWingPose = bUseBigWingPose;
		Pose.BigWing = BigWingPose;
		// Running: the Meshy "Running" clip moves the legs (and its own bob), the code still does the arms.
		Pose.bLegsFromClip = !bFlying && RunClip && Speed > 30.f;
		if (Pose.bLegsFromClip)
		{
			BodyRoot->SetRelativeLocation(FVector(0, 0, -Half));
			// Slow (walking about) -> the walk clip at its own pace; fast -> the run clip; both by how big it is.
			const float Size = bFastRunClip ? 1.f : BodyScale; // (the small, fast runner: just quick)
			bWalkingClip = WalkClip && (Kind == EEnemyKind::Giant ? GiantGait::PlaysWalk(Speed, GiantMetres) : CreatureAnimRules::PlaysWalk(Speed, Size));
			const float ClipWas = RunClipTime;
			RunClipTime += DeltaSeconds * (Kind == EEnemyKind::Giant ? GiantGait::ClipRate(Speed, GiantMetres, bWalkingClip)
				: bFastRunClip && !bWalkingClip ? Speed / CreatureAnimRules::RunFastClipSpeed : CreatureAnimRules::ClipRate(Speed, Size, bWalkingClip));
			if (Kind == EEnemyKind::Giant && !bWalkingClip && !bHeldForShots && JumpTime < 0.f && !GetCharacterMovement()->IsFalling()
				&& GiantShake::FeetDown(RunClipTime, RunClip->GetPlayLength()) != GiantShake::FeetDown(ClipWas, RunClip->GetPlayLength()))
			{
				ShakeGround(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight()), false); // (he runs: every step)
			}
			if (bHeldForShots)
			{
				RunClipTime = HeldPhase * (bWalkingClip ? WalkClip : RunClip)->GetPlayLength();
			}
		}
		if (bCastleBossBrute)
		{
			const bool bLeap = bBossPouncing || BossLanded >= 0.f;
			Pose.ActionSeq = bLeap ? LeapClip.Get() : ChopClip.Get();
			Pose.Action = bLeap ? FActionClip::AxeLeap(BossAir, BossLanded) : FActionClip::AxeChop(Brain.State, Brain.Progress());
		}
		else if (bBowGiant)
		{
			const bool bFarShot = BowBrain.State == FBowGiantBrain::EState::DrawFar || BowBrain.State == FBowGiantBrain::EState::LooseFar;
			Pose.ActionSeq = bFarShot ? ShootFarClip.Get() : ShootNearClip.Get();
			Pose.Action = FActionClip::BowGiant(BowBrain.State, BowBrain.Progress());
		}
		else if (ActionClip)
		{
			Pose.ActionSeq = ActionClip;
			const float Length = ActionClip->GetPlayLength();
			Pose.Action = Kind == EEnemyKind::Giant ? FActionClip::Giant(GiantBrain.State, GiantBrain.Progress(), Length)
				: FActionClip::Archer(ArcherBrain.State, ArcherBrain.Progress(), Length);
		}
		ShownPitch = bHeldForShots ? HeldPitch : FMath::FInterpTo(ShownPitch, HeldPitch, DeltaSeconds, 18.f);
		Pose.HeldPitch = ShownPitch;
		if (Lunge != 0.f)
		{
			// The step: the body goes along (never into the one it stabs), and down a little.
			const APawn* Victim = bHeldForShots ? nullptr : GetTarget();
			const float Room = Victim ? FMath::Max(0.f, static_cast<float>(FVector::Dist2D(GetActorLocation(), Victim->GetActorLocation())) - CreatureAnim::StabPose::KeepAwayCm * BodyScale) / BodyScale : CreatureAnim::StabPose::StepCm;
			const float Step = Lunge > 0.f ? FMath::Min(CreatureAnim::StabPose::StepCm, Room) * Lunge : CreatureAnim::StabPose::BackCm * Lunge;
			BodyRoot->AddRelativeLocation(FVector(Step, 0.f, Pose.bLegsFromClip ? 0.f : -CreatureAnim::StabPose::DropCm * FMath::Max(Lunge, 0.f)));
		}
		PoseModel(Pose, DeltaSeconds);
		if (Kind == EEnemyKind::Giant && JumpTime < 0.f)
		{
			UpdateFootPlacement(DeltaSeconds); // (in the air while jumping: no feet to place)
		}
		if (Club && Kind == EEnemyKind::Giant && Club->IsVisible() == IsHoldingStone())
		{
			Club->SetVisibility(!IsHoldingStone(), true); // both hands are on the rock
		}
		if (bHeldForShots && IsHoldingStone())
		{
			HeldStone->SetRelativeLocation(StoneHighPoint());
		}
		if (Bow)
		{
			AnimateBow(DeltaSeconds, Pose);
		}
		return;
	}

	HipL->SetRelativeRotation(FRotator(HipLP, 0, 0));
	HipR->SetRelativeRotation(FRotator(HipRP, 0, 0));
	KneeL->SetRelativeRotation(FRotator(KneeLP, 0, 0));
	KneeR->SetRelativeRotation(FRotator(KneeRP, 0, 0));
	Spine->SetRelativeRotation(FRotator(SpineLean, 0, 0));
	const bool bBreathing = bFireFlyer && FireBreath.Glow() > 0.f;
	Head->SetRelativeRotation(FRotator(bBreathing ? FMath::Clamp(FireBreath.Aim.Rotation().Pitch - SpineLean, -60.f, 60.f) : -SpineLean * 0.6f - Sp * 8.f, 0, 0));
	ShoulderL->SetRelativeRotation(FRotator(ShL, 0, -8.f));
	ElbowL->SetRelativeRotation(FRotator(ElL, 0, 0));
	ShoulderR->SetRelativeRotation(FRotator(ShR, 0, 8.f));
	ElbowR->SetRelativeRotation(FRotator(ElR, 0, 0));
	USceneComponent* Held = HandSpear ? HandSpear.Get() : Club.Get();
	if (Held)
	{
		Held->SetRelativeRotation(FRotator(HeldPitch - SpineLean - ShR - ElR, 0, 0));
	}
}

void AEnemyCreature::SetBowString(float Pull, bool bArrow)
{
	// From both tips to the nocking point.
	const FVector TipA(-72.f, 0.f, 18.f), TipB(72.f, 0.f, 18.f), Nock(0.f, 0.f, 18.f + Pull);
	for (int32 i = 0; i < BowString.Num(); ++i)
	{
		const FVector& Tip = i == 0 ? TipA : TipB;
		BowString[i]->SetRelativeLocation(Tip);
		BowString[i]->SetRelativeRotation(CreatureAnim::AlongZ(Tip, Nock));
		BowString[i]->SetRelativeScale3D(FVector(1.f, 1.f, FVector::Dist(Tip, Nock) / 100.f));
	}
	if (NockedArrow)
	{
		NockedArrow->SetRelativeLocation(Nock);
		if (NockedArrow->IsVisible() != bArrow)
		{
			NockedArrow->SetVisibility(bArrow, true);
		}
	}
}

void AEnemyCreature::AnimateBow(float DeltaSeconds, const FPose& P)
{
	// The bow is in his fist (HoldWeapon); the string follows the fingers that draw it.
	const float Nocked = BowNocked(P);
	SetBowString(Nocked > 0.5f ? BowPull() : 0.f, Nocked > 0.5f);
	if (!bBowGiant)
	{
		return;
	}
	const bool bEating = BowBrain.State == FBowGiantBrain::EState::Eat;
	const int32 OnBelt = BowBrain.Drumsticks - (bEating ? 1 : 0);
	for (int32 i = 0; i < BeltDrumsticks.Num(); ++i)
	{
		if (BeltDrumsticks[i]->IsVisible() != (i < OnBelt))
		{
			BeltDrumsticks[i]->SetVisibility(i < OnBelt, true);
		}
	}
	if (HeldDrumstick)
	{
		if (HeldDrumstick->IsVisible() != bEating)
		{
			HeldDrumstick->SetVisibility(bEating, true);
		}
		if (bEating)
		{
			// Held by the bone, the meat at his mouth: smaller with every bite.
			HeldDrumstick->SetRelativeScale3D(FVector(BodyScale * FMath::Lerp(1.25f, 0.7f, BowBrain.Progress())));
		}
	}
}
