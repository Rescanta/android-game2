#include "Ally/AllyGunner.h"
#include "Ally/AllyPlayers.h"
#include "Game/LakeGameState.h"
#include "Net/UnrealNetwork.h"
#include "Ally/AllyGrip.h"

#include "Game/Cover.h"
#include "Player/Landmine.h"
#include "Ally/AllyLook.h"
#include "AIController.h"
#include "Ally/AllyFighter.h"
#include "Animation/AnimSequence.h"
#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/EnemyNav.h"
#include "Game/Friendly.h"
#include "Game/LakeGameMode.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/Barrel.h"
#include "Player/ShotEffects.h"
#include "Player/WeaponModels.h"
#include "World/CastleNav.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogAllyGunner, Log, All);

namespace GunnerModel
{
	const TCHAR* const Folder = TEXT("/Game/Models/Gunner/");

	template <typename T>
	T* Load(const TCHAR* Name)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Folder, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** Mixamo bones may keep their "mixamorig:" prefix (or get it as "mixamorig_"): match on the short name. */
	FName FindBone(const FReferenceSkeleton& Ref, const TCHAR* Short)
	{
		const FString Want(Short);
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			const FString Name = Ref.GetBoneName(i).ToString();
			if (Name == Want || (Name.EndsWith(Want) && !FChar::IsAlnum(Name[Name.Len() - Want.Len() - 1])))
			{
				return Ref.GetBoneName(i);
			}
		}
		return NAME_None;
	}

	FTransform BindTransform(const FReferenceSkeleton& Ref, FName Bone)
	{
		FTransform T = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			T = T * Ref.GetRefBonePose()[i];
		}
		return T;
	}

	void BuildKnife(AActor* Owner, USceneComponent* Root, const FWeaponModelKit& Kit)
	{
		using WeaponModels::AddPart;
		AddPart(Owner, Root, Kit.Cube, Kit.Black ? Kit.Black : Kit.Wood, FVector(4.f, 0, 0), FVector(11.f, 2.2f, 2.8f)); // handle
		AddPart(Owner, Root, Kit.Cube, Kit.Metal, FVector(10.f, 0, 0), FVector(2.f, 6.f, 5.f));                         // guard
		AddPart(Owner, Root, Kit.Cube, Kit.Metal, FVector(22.f, 0, 0.5f), FVector(22.f, 1.f, 4.f));                    // blade
		AddPart(Owner, Root, Kit.Cube, Kit.White ? Kit.White : Kit.Metal, FVector(22.f, 0, -1.8f), FVector(22.f, 1.2f, 0.6f)); // edge
	}

	FVector MuzzleOffset()
	{
		return WeaponModels::MuzzleOffset(EWeapon::MachineGun);
	}
}

AAllyGunner::AAllyGunner()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(true);
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Tags.Add(Friendly::Tag);
	GetCapsuleComponent()->InitCapsuleSize(34.f, GunnerRules::HeightCm * 0.5f);
	// Shots (and the crosshair check) hit the model, not the capsule.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false; // faces his target, or away from the player (covering the back)
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->MaxWalkSpeed = GunnerRules::RunSpeed;
	Move->MaxAcceleration = 3000.f;
}

void AAllyGunner::BeginPlay()
{
	Super::BeginPlay();
	Health = GunnerRules::MaxHealth;
	if (!BuildModel())
	{
		UE_LOG(LogAllyGunner, Warning, TEXT("Gunner model /Game/Models/Gunner missing: plain body"));
		// Without the model: a simple camouflage-green body so he is still there.
		const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
		if (Kit.IsValid())
		{
			WeaponModels::AddPart(this, GetCapsuleComponent(), Kit.Cyl, Kit.Olive, FVector(0, 0, -10.f), FVector(50.f, 50.f, 150.f));
			WeaponModels::AddPart(this, GetCapsuleComponent(), Kit.Sphere, Kit.Wood, FVector(0, 0, 76.f), FVector(28.f, 28.f, 30.f));
		}
	}
	BuildGear();
}

AAllyGunner* AAllyGunner::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAllyGunner> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (!It->IsDead())
		{
			return *It;
		}
	}
	return nullptr;
}

bool AAllyGunner::BuildModel()
{
	USkeletalMesh* Mesh = GunnerModel::Load<USkeletalMesh>(TEXT("SK_Gunner"));
	if (!Mesh)
	{
		return false;
	}
	RunClip = GunnerModel::Load<UAnimSequence>(TEXT("A_Gunner_Run"));
	WalkClip = GunnerModel::Load<UAnimSequence>(TEXT("A_Gunner_Walk"));
	ShootWalkClip = GunnerModel::Load<UAnimSequence>(TEXT("A_Gunner_ShootWalk"));
	ShootBackClip = GunnerModel::Load<UAnimSequence>(TEXT("A_Gunner_ShootBack"));
	KnifeClip = GunnerModel::Load<UAnimSequence>(TEXT("A_Gunner_Knife"));
	for (const TCHAR* Kick : { TEXT("A_Gunner_Kick"), TEXT("A_Gunner_Kick2"), TEXT("A_Gunner_Kick3") })
	{
		if (UAnimSequence* Clip = GunnerModel::Load<UAnimSequence>(Kick))
		{
			KickClips.Add(Clip);
		}
	}

	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	// Facing: heel -> toe in the bind pose, snapped to 90 degrees (as the other models).
	auto Pos = [&Ref](const TCHAR* Bone) { return GunnerModel::BindTransform(Ref, GunnerModel::FindBone(Ref, Bone)).GetLocation(); };
	const FVector Forward = (Pos(TEXT("LeftToeBase")) - Pos(TEXT("LeftFoot")) + Pos(TEXT("RightToeBase")) - Pos(TEXT("RightFoot"))).GetSafeNormal2D();
	const float Yaw = Forward.IsNearlyZero() ? 0.f : -90.f * FMath::RoundToFloat(FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)) / 90.f);
	const float ModelHeight = FMath::Max(Mesh->GetImportedBounds().GetBox().GetSize().Z, 50.f);

	Model = NewObject<USkeletalMeshComponent>(this);
	Model->SetupAttachment(GetCapsuleComponent());
	Model->SetSkeletalMeshAsset(Mesh);
	if (UMaterialInterface* Skin = GunnerModel::Load<UMaterialInterface>(TEXT("MI_Gunner")))
	{
		// Hardly lit by the sun (no shine), self-lit instead; still casts its sun shadow.
		UMaterialInterface* Look = AllyLook::SunProofSkin(this, Skin, GetWorld());
		Model->SetMaterial(0, Look ? Look : Skin);
	}
	Model->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	Model->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	Model->SetRelativeScale3D(FVector(GunnerRules::HeightCm / ModelHeight));
	Model->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Model->SetAnimInstanceClass(UCreatureAnimInstance::StaticClass());
	Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Model->bEnableUpdateRateOptimizations = true;
	// Visibility only: the crosshair check finds him (green crosshair); friendly fire does nothing.
	Model->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Model->SetCollisionObjectType(ECC_WorldDynamic);
	Model->SetCollisionResponseToAllChannels(ECR_Ignore);
	Model->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Model->SetGenerateOverlapEvents(false);
	Model->RegisterComponent();
	ModelAnim = Cast<UCreatureAnimInstance>(Model->GetAnimInstance());
	if (ModelAnim)
	{
		ModelAnim->SetMeshYaw(Yaw);
	}
	UE_LOG(LogAllyGunner, Log, TEXT("Gunner model: %d bones, yaw %.0f, %d kick clips"), Ref.GetNum(), Yaw, KickClips.Num());
	return true;
}

void AAllyGunner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAllyGunner, NetBrain);
	DOREPLIFETIME(AAllyGunner, Target);
	DOREPLIFETIME(AAllyGunner, MaxHealth);
	DOREPLIFETIME(AAllyGunner, Health);
}

void AAllyGunner::OnRep_Health(float OldHealth)
{
	if (IsDead() && OldHealth > 0.f)
	{
		Fall();
	}
}

void AAllyGunner::OnRep_Net()
{
	Brain.State = FGunnerBrain::EState(NetBrain & 7);
	const bool bMelee = Brain.State == FGunnerBrain::EState::Knife || Brain.State == FGunnerBrain::EState::Kick;
	Brain.MeleeLeft = bMelee ? GunnerRules::MeleeTime : 0.f;
	CurrentKick = KickClips.Num() > 0 ? KickClips[(NetBrain >> 3) % KickClips.Num()] : nullptr;
}

void AAllyGunner::ShowFlash()
{
	if (Flash)
	{
		Flash->SetVisibility(true);
		FlashTime = 0.04f;
	}
}

void AAllyGunner::BuildGear()
{
	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	if (!Kit.IsValid())
	{
		return;
	}
	FName Hand = NAME_None;
	if (Model && Model->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Ref = Model->GetSkeletalMeshAsset()->GetRefSkeleton();
		Hand = GunnerModel::FindBone(Ref, TEXT("RightHand"));
		const float Scale = Model->GetRelativeScale3D().X;
		GunGrip = FWeaponGrip::Make(Ref, false, AllyGrip::MachineGunGrip, AllyGrip::MachineGunScale, Scale);
		GunForeEnd = FWeaponGrip::Make(Ref, true, AllyGrip::MachineGunForeEnd, AllyGrip::MachineGunScale, Scale);
		KnifeGrip = FWeaponGrip::Make(Ref, false, AllyGrip::Knife, AllyGrip::KnifeScale, Scale);
	}
	auto MakePivot = [&](const FWeaponGripPtr& Grip)
	{
		USceneComponent* C = NewObject<USceneComponent>(this);
		if (Model && Hand != NAME_None)
		{
			C->SetupAttachment(Model, Hand);
			if (Grip)
			{
				C->SetRelativeLocationAndRotation(Grip->WeaponInHand.GetLocation(), Grip->WeaponInHand.GetRotation());
			}
		}
		else
		{
			C->SetupAttachment(GetCapsuleComponent());
			C->SetRelativeLocation(FVector(30.f, 18.f, 20.f));
		}
		C->SetUsingAbsoluteScale(true); // the skeleton carries the FBX unit scale; gear keeps its own size
		C->RegisterComponent();
		return C;
	};
	GunPivot = MakePivot(GunGrip);
	GunPivot->SetWorldScale3D(FVector(AllyGrip::MachineGunScale));
	WeaponModels::Build(this, GunPivot, EWeapon::MachineGun, Kit);
	Flash = WeaponModels::AddPart(this, GunPivot, Kit.Sphere, Kit.Flash, GunnerModel::MuzzleOffset() + FVector(3.f, 0, 0), FVector(8.5f, 6.f, 6.f));
	Flash->SetVisibility(false);
	KnifePivot = MakePivot(KnifeGrip);
	KnifePivot->SetWorldScale3D(FVector(AllyGrip::KnifeScale));
	GunnerModel::BuildKnife(this, KnifePivot, Kit);
	KnifePivot->SetVisibility(false, true);
}

float AAllyGunner::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// Like the fighter: friendly fire never hurts him, only enemies do.
	if (IsDead() || DamageAmount <= 0.f || !HasAuthority() || !AAllyFighter::IsFromEnemy(DamageCauser))
	{
		return 0.f;
	}
	Health = FMath::Max(0.f, Health - DamageAmount);
	if (IsDead())
	{
		Fall();
		SetLifeSpan(8.f);
		if (ALakeGameMode* GM = GetWorld()->GetAuthGameMode<ALakeGameMode>(); GM && !bCastleAlly)
		{
			GM->OnGunnerFell();
		}
	}
	return DamageAmount;
}

void AAllyGunner::Fall()
{
	DeathTime = GetWorld()->GetTimeSeconds();
	Tags.Remove(Friendly::Tag);
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Model)
	{
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayDeathYell(EVoiceKind::Creature, GetActorLocation() + FVector(0, 0, 60.f));
	}
	UE_LOG(LogAllyGunner, Log, TEXT("Gunner fell"));
}

void AAllyGunner::HoldForShots(FGunnerBrain::EState State, float Progress, float Speed, float Phase)
{
	bHeldForShots = true;
	Health = 1.e9f;
	HeldSpeed = Speed;
	HeldPhase = Phase;
	Brain.State = State;
	const bool bMelee = State == FGunnerBrain::EState::Knife || State == FGunnerBrain::EState::Kick;
	Brain.MeleeLeft = bMelee ? (1.f - Progress) * GunnerRules::MeleeTime : 0.f;
	CurrentKick = KickClips.Num() > 0 ? KickClips[0] : nullptr;
	GetCharacterMovement()->DisableMovement();
}

FVector AAllyGunner::MuzzleLocation() const
{
	if (GunPivot)
	{
		return Cover::ClearStart(this, GunPivot->GetComponentTransform().TransformPosition(GunnerModel::MuzzleOffset()));
	}
	return Cover::ClearStart(this, GetActorLocation() + GetActorForwardVector() * 80.f + FVector(0, 0, 40.f));
}

void AAllyGunner::Sense()
{
	const APawn* Player = AllyPlayers::Lead(GetWorld(), 1);
	if (!Player)
	{
		return;
	}
	const FVector2D PlayerXY(Player->GetActorLocation());
	const FVector2D PlayerFwd(Player->GetControlRotation().Vector());
	Spot = GunnerRules::CoverSpot(PlayerXY, PlayerFwd.IsNearlyZero() ? FVector2D(Player->GetActorForwardVector()) : PlayerFwd);
	// Route round the lake to the spot (or stay safely inside the castle battlements).
	Waypoint = Spot;
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		const FVector2D Origin(Lake->GetActorLocation());
		if (Lake->IsCastle())
		{
			// In the room (or on the roof, the rampart...) the player is in.
			const FVector Feet = Lake->ToMetres(Player->GetActorLocation() - FVector(0, 0, Player->GetSimpleCollisionHalfHeight()));
			const CastleNav::EZone Zone = CastleNav::ZoneAt(Feet);
			Spot = Origin + CastleNav::ClampToZone(Zone, (Spot - Origin) / 100.f) * 100.f;
			SpotFloorZ = Lake->GetActorLocation().Z + CastleNav::FloorOf(Zone) * 100.f;
		}
		else
		{
			Waypoint = Origin + EnemyNav::NextWaypoint(Lake->GetTerrain(), (FVector2D(GetActorLocation()) - Origin) / 100.f, (Spot - Origin) / 100.f) * 100.f;
		}
	}
	// Who to shoot: behind the player first.
	const FVector Eye = GetActorLocation() + FVector(0, 0, 60.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GunnerSight), false, this);
	AllyPlayers::Ignore(GetWorld(), Params);
	if (AAllyFighter* F = AAllyFighter::Find(GetWorld()))
	{
		Params.AddIgnoredActor(F);
	}
	const float MaxRange = bCastleAlly ? 8500.f : GunnerRules::RangeCm;
	TArray<AEnemyBase*> Candidates;
	TArray<GunnerRules::FSeen> Seen;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		AEnemyBase* E = *It;
		if (!IsValid(E) || E->IsDead() || E->IsConfused())
		{
			continue;
		}
		GunnerRules::FSeen S;
		S.XY = FVector2D(E->GetActorLocation());
		const float RealDist = FVector::Dist(Eye, E->GetAimPoint());
		S.Distance = bCastleAlly ? FMath::Min(RealDist, GunnerRules::RangeCm) : RealDist;
		if (RealDist <= MaxRange)
		{
			FHitResult Hit;
			S.bVisible = !GetWorld()->LineTraceSingleByChannel(Hit, Eye, E->GetAimPoint(), ECC_Visibility, Params) || Hit.GetActor() == E;
		}
		Candidates.Add(E);
		Seen.Add(S);
	}
	const int32 Pick = GunnerRules::PickTarget(Seen, PlayerXY, PlayerFwd);
	Target = Candidates.IsValidIndex(Pick) ? Candidates[Pick] : nullptr;
}

void AAllyGunner::CatchUp(const FVector2D& To)
{
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	const float GroundZ = Lake->IsCastle() ? SpotFloorZ : Lake->GetGroundZ(To);
	if (GroundZ < Lake->GetWaterZ())
	{
		return; // that spot is in the lake: wait for a dry one
	}
	SetActorLocation(FVector(To.X, To.Y, GroundZ + GunnerRules::HeightCm * 0.5f + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
}

void AAllyGunner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bHeldForShots)
	{
		Animate(DeltaSeconds);
		return;
	}
	if (!HasAuthority())
	{
		Brain.MeleeLeft = FMath::Max(0.f, Brain.MeleeLeft - DeltaSeconds); // a joined phone only shows him
		if (!IsDead() && Brain.State == FGunnerBrain::EState::Shoot && Target.IsValid() && FlashTime <= 0.f && FMath::FRand() < DeltaSeconds * 10.f)
		{
			ShowFlash();
		}
		Animate(DeltaSeconds);
		return;
	}
	const APawn* Player = AllyPlayers::Lead(GetWorld(), 1);
	if (!IsDead())
	{
		SenseTimer -= DeltaSeconds;
		if (SenseTimer <= 0.f)
		{
			SenseTimer = 0.25f;
			Sense();
		}
	}
	AEnemyBase* Enemy = Target.Get();
	if (Enemy && Enemy->IsDead())
	{
		Target.Reset();
		Enemy = nullptr;
	}
	float ToSpot = FVector2D::Distance(Spot, FVector2D(GetActorLocation()));
	float CatchUpBeyond = GunnerRules::CatchUp;
	if (const ALakeWorld* Castle = !IsDead() && Player ? ALakeWorld::Find(GetWorld()) : nullptr; Castle && Castle->IsCastle())
	{
		// By the castle's rooms and stairs; the way there is what counts.
		float Way = 0.f;
		Waypoint = Castle->CastleWalkPoint(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight()), FVector(Spot, SpotFloorZ + 1.f), &Way);
		ToSpot = FMath::Max(ToSpot, Way);
		CatchUpBeyond = GunnerRules::CastleCatchUp;
	}
	if (!IsDead() && Player && !ActorHasTag(AEnemyCreature::GrabbedTag())) // carried off by a flyer: no catching up
	{
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		const bool bInWater = Lake && GetActorLocation().Z - GunnerRules::HeightCm * 0.5f < Lake->GetWaterZ() - 40.f;
		if (ToSpot > CatchUpBeyond || bInWater)
		{
			CatchUp(Spot);
		}
	}
	FGunnerBrain::FInput In;
	In.bAlive = !IsDead();
	In.DistanceToSpot = ToSpot;
	In.bHasTarget = Enemy != nullptr;
	In.DistanceToTarget = Enemy ? FVector::Dist2D(Enemy->GetActorLocation(), GetActorLocation()) - Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
	const FGunnerBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	const uint8 Strikes = (NetBrain >> 3) + (Brain.MeleeLeft > LastMeleeLeft ? 1 : 0);
	LastMeleeLeft = Brain.MeleeLeft;
	NetBrain = uint8(Strikes << 3) | uint8(Brain.State);
	if (!IsDead())
	{
		if (Out.bMove)
		{
			GetCharacterMovement()->MaxWalkSpeed = Out.Speed;
			FVector Dir = FVector(Waypoint - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
			if (SidestepTime > 0.f)
			{
				SidestepTime -= DeltaSeconds;
				Dir = (Dir + FVector::CrossProduct(FVector::UpVector, Dir) * SidestepSign * 1.5f).GetSafeNormal();
			}
			else if (GetVelocity().Size2D() < 40.f && (StuckTime += DeltaSeconds) > 0.6f)
			{
				StuckTime = 0.f;
				SidestepTime = 0.9f;
				SidestepSign = FMath::RandBool() ? 1.f : -1.f;
			}
			AddMovementInput(Dir, 1.f);
		}
		// Face the enemy, else away from the player (watching their back).
		FRotator Want = GetActorRotation();
		if (Out.bFaceTarget && Enemy)
		{
			Want = (Enemy->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation();
		}
		else if (Player)
		{
			Want = FRotator(0.f, Player->GetControlRotation().Yaw + 180.f, 0.f);
		}
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Want.Yaw, 0.f), DeltaSeconds, Enemy ? 12.f : 5.f));
		if (Out.bMeleeStart && Brain.State == FGunnerBrain::EState::Kick && KickClips.Num() > 0)
		{
			CurrentKick = KickClips[FMath::RandHelper(KickClips.Num())];
		}
		if (Out.bFire && Enemy)
		{
			Fire();
		}
		if (Out.bMeleeHit)
		{
			LandMelee();
		}
	}
	Animate(DeltaSeconds);
}

void AAllyGunner::Fire()
{
	const AEnemyBase* Enemy = Target.Get();
	if (!Enemy)
	{
		return;
	}
	const FVector Start = MuzzleLocation();
	const FVector Dir = FMath::VRandCone((Enemy->GetAimPoint() - Start).GetSafeNormal(), FMath::DegreesToRadians(GunnerRules::SpreadDegrees));
	const FVector End = Start + Dir * (bCastleAlly ? 9000.f : GunnerRules::RangeCm);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GunnerShot), true, this);
	AllyPlayers::Ignore(GetWorld(), Params); // never in the way of his own side
	if (AAllyFighter* F = AAllyFighter::Find(GetWorld()))
	{
		Params.AddIgnoredActor(F);
	}
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
	if (bHit && Cast<AEnemyBase>(Hit.GetActor()))
	{
		UGameplayStatics::ApplyPointDamage(Hit.GetActor(), GunnerRules::BulletDamage, Dir, Hit, GetController(), this, UDamageType::StaticClass());
	}
	else if (ABarrel* Barrel = bHit ? Cast<ABarrel>(Hit.GetActor()) : nullptr)
	{
		Barrel->Strike(); // one of the player's red barrels in the way
	}
	AEnemyBase::AlertAlongShot(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : End);
	ALandmine::ShotAlong(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : End);
	++ShotCount;
	if (AShotEffects* Fx = AShotEffects::Get(GetWorld()); Fx && ShotCount % 2 == 0)
	{
		FVector TracerEnd;
		const FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, Start, End, TracerEnd);
		Fx->FireTracer(Start, TracerEnd, Impact);
	}
	if (ShotCount % 2 == 0)
	{
		ALakeGameState::ShareAllyShot(GetWorld(), uint8(EWeapon::Pistol), Start, { bHit ? FVector(Hit.ImpactPoint) : End });
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()); Audio && ShotCount % 2 == 0)
	{
		Audio->PlayGunShotAt(EWeapon::Pistol, Start);
	}
	ShowFlash();
}

void AAllyGunner::LandMelee()
{
	AEnemyBase* Enemy = Target.Get();
	if (!Enemy || Enemy->IsDead()
		|| FVector::Dist2D(Enemy->GetActorLocation(), GetActorLocation()) - Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() > GunnerRules::MeleeRange * 1.5f
		|| !Cover::CanReach(this, Enemy))
	{
		return;
	}
	const bool bKick = Brain.State == FGunnerBrain::EState::Kick;
	UGameplayStatics::ApplyDamage(Enemy, bKick ? GunnerRules::KickDamage : GunnerRules::KnifeDamage, GetController(), this, UDamageType::StaticClass());
	if (bKick && !Enemy->IsDead() && Enemy->CanBePushed())
	{
		const FVector Push = (Enemy->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * GunnerRules::KickPush + FVector(0, 0, 350.f);
		Enemy->LaunchCharacter(Push, true, true);
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Flesh, Enemy->GetAimPoint());
	}
}

void AAllyGunner::Animate(float DeltaSeconds)
{
	const bool bKnife = !IsDead() && Brain.State == FGunnerBrain::EState::Knife && Brain.MeleeLeft > 0.f;
	if (GunPivot && KnifePivot)
	{
		if (GunPivot->IsVisible() == bKnife)
		{
			GunPivot->SetVisibility(!bKnife, true);
			if (Flash)
			{
				Flash->SetVisibility(false);
			}
			KnifePivot->SetVisibility(bKnife, true);
		}
	}
	if (Flash && FlashTime > 0.f)
	{
		FlashTime -= DeltaSeconds;
		if (FlashTime <= 0.f)
		{
			Flash->SetVisibility(false);
		}
	}
	if (IsDead())
	{
		// No death clip: topples over backwards.
		const float T = FMath::Clamp((GetWorld()->GetTimeSeconds() - DeathTime) / 0.8f, 0.f, 1.f);
		if (Model)
		{
			Model->SetRelativeRotation(FRotator(0.f, Model->GetRelativeRotation().Yaw, -85.f * T * T));
		}
		return;
	}
	if (!ModelAnim)
	{
		return;
	}
	ModelAnim->BeginPose();
	// Legs: forwards or backwards (he often walks backwards while watching the player's back), shooting or not.
	const FVector V = bHeldForShots ? GetActorForwardVector() * HeldSpeed : GetVelocity();
	const float Speed = V.Size2D();
	const float Along = FVector::DotProduct(V.GetSafeNormal2D(), GetActorForwardVector());
	const bool bShooting = Brain.State == FGunnerBrain::EState::Shoot;
	UAnimSequence* Legs = ShootBackClip ? ShootBackClip.Get() : WalkClip.Get(); // standing: the gun held up, feet still
	float Rate = 0.f;
	if (Speed > 30.f)
	{
		if (Along < -0.3f && ShootBackClip)
		{
			Legs = ShootBackClip;
			Rate = Speed / GunnerRules::WalkSpeed;
		}
		else if (Speed > 450.f && !bShooting && RunClip)
		{
			Legs = RunClip;
			Rate = Speed / GunnerRules::RunSpeed;
		}
		else
		{
			Legs = ShootWalkClip ? ShootWalkClip.Get() : WalkClip.Get();
			Rate = Speed / GunnerRules::WalkSpeed;
		}
	}
	LegTime = bHeldForShots && Legs ? HeldPhase * Legs->GetPlayLength() : LegTime + DeltaSeconds * Rate;
	ModelAnim->SetClip(Legs, LegTime);
	// Knife slash / kick over the top, faded in and out.
	UAnimSequence* Melee = Brain.MeleeLeft > 0.f ? (Brain.State == FGunnerBrain::EState::Kick ? CurrentKick.Get() : KnifeClip.Get()) : nullptr;
	float MeleeWeight = 0.f;
	if (Melee)
	{
		const float P = Brain.MeleeProgress();
		MeleeWeight = FMath::Min(1.f, FMath::Min(P, 1.f - P) * 6.f);
		ModelAnim->SetOverlay(Melee, P * Melee->GetPlayLength(), MeleeWeight);
	}
	else
	{
		ModelAnim->SetOverlay(nullptr, 0.f, 0.f);
	}
	HoldGear(DeltaSeconds, Speed, MeleeWeight);
}

void AAllyGunner::HoldGear(float DeltaSeconds, float Speed, float MeleeWeight)
{
	using AllyGrip::FPose;
	FWeaponHold Hold;
	Hold.ActorToMesh = Model->GetRelativeRotation().Quaternion().Inverse();
	Hold.ModelScale = Model->GetComponentScale().X;
	if (KnifePivot && KnifePivot->IsVisible())
	{
		Hold.Main = KnifeGrip; // the clip's hand cuts with it
		Hold.MainFist = 1.f;
		ModelAnim->SetHold(Hold);
		return;
	}
	const AEnemyBase* Enemy = Target.Get();
	const bool bAim = Brain.State == FGunnerBrain::EState::Shoot;
	const float Pitch = bAim && Enemy ? FMath::Clamp((Enemy->GetAimPoint() - GetActorLocation() - FVector(0, 0, 45.f)).Rotation().Pitch, -40.f, 60.f) : 0.f;
	const float Aim = bAim ? 1.f : 0.f, Run = Speed > 450.f && !bAim ? 1.f : 0.f;
	AimAlpha = bHeldForShots ? Aim : FMath::FInterpTo(AimAlpha, Aim, DeltaSeconds, 14.f);
	RunAlpha = bHeldForShots ? Run : FMath::FInterpTo(RunAlpha, Run, DeltaSeconds, 8.f);
	AimPitch = bHeldForShots ? Pitch : FMath::FInterpTo(AimPitch, Pitch, DeltaSeconds, 14.f);
	const FPose Ready{ FVector(24.f, -8.f, -30.f), FRotator(-12.f, -22.f, 0.f).Quaternion(), FMath::Max(0.3f, MeleeWeight) };
	const FPose Across{ FVector(26.f, -14.f, -30.f), FRotator(18.f, -58.f, 0.f).Quaternion(), 0.6f };
	FPose Pose = FPose::Mix(FPose::Mix(Ready, Across, RunAlpha), AllyGrip::Shouldered(FVector(37.f, 0.f, 1.f), AimPitch), AimAlpha);
	Hold.Main = GunGrip;
	Hold.Other = GunForeEnd;
	Pose.Put(Hold, 1.f);
	ModelAnim->SetHold(Hold);
}
