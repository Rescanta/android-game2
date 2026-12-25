#include "Ally/AllyFighter.h"
#include "Ally/AllyLook.h"
#include "Game/Cover.h"
#include "Ally/AllyGunner.h"
#include "World/CinematicShadows.h"

#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/EnemyNav.h"
#include "Game/Friendly.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ShotEffects.h"
#include "Player/WeaponModels.h"
#include "World/CastleNav.h"
#include "World/LakeWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogAllyFighter, Log, All);

namespace AllyModel
{
	const TCHAR* const Folder = TEXT("/Game/Models/Shadow/");

	template <typename T>
	T* Load(const TCHAR* Name)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Folder, Name, Name));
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

	FVector BindPos(const FReferenceSkeleton& Ref, FName Bone)
	{
		FTransform T = FTransform::Identity;
		for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
		{
			T = T * Ref.GetRefBonePose()[i];
		}
		return T.GetLocation();
	}
}

AAllyFighter::AAllyFighter()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	Tags.Add(Friendly::Tag);
	GetCapsuleComponent()->InitCapsuleSize(34.f, FighterRules::HeightCm * 0.5f);
	// Shots (and the crosshair check) hit the model's physics bodies, not the capsule.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->MaxWalkSpeed = FighterRules::RunSpeed;
}

void AAllyFighter::BeginPlay()
{
	Super::BeginPlay();
	Health = FighterRules::MaxHealth;
	if (!BuildModel())
	{
		UE_LOG(LogAllyFighter, Warning, TEXT("Ally model /Game/Models/Shadow missing"));
	}
	BuildGear();
}

AAllyFighter* AAllyFighter::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAllyFighter> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (!It->IsDead())
		{
			return *It;
		}
	}
	return nullptr;
}

bool AAllyFighter::IsFromEnemy(const AActor* Causer)
{
	if (!Causer)
	{
		return false;
	}
	return Causer->IsA<AEnemyBase>() || (Causer->GetInstigator() && Causer->GetInstigator()->IsA<AEnemyBase>())
		|| (Causer->GetOwner() && Causer->GetOwner()->IsA<AEnemyBase>());
}

bool AAllyFighter::BuildModel()
{
	USkeletalMesh* Mesh = AllyModel::Load<USkeletalMesh>(TEXT("SK_Shadow"));
	if (!Mesh)
	{
		return false;
	}
	RunClip = AllyModel::Load<UAnimSequence>(TEXT("A_Shadow_Run"));
	WalkClip = AllyModel::Load<UAnimSequence>(TEXT("A_Shadow_Walk"));
	RunShootClip = AllyModel::Load<UAnimSequence>(TEXT("A_Shadow_RunShoot"));
	AttackClip = AllyModel::Load<UAnimSequence>(TEXT("A_Shadow_Attack"));
	DeathClip = AllyModel::Load<UAnimSequence>(TEXT("A_Shadow_Death"));
	// Bones the idle look-about moves (names differ a little between rigs: first one found).
	auto First = [&Ref = Mesh->GetRefSkeleton()](std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* N : Names)
		{
			const FName B = AllyModel::FindBone(Ref, N);
			if (B != NAME_None)
			{
				return B;
			}
		}
		return FName(NAME_None);
	};
	BoneHips = First({ TEXT("Hips"), TEXT("Pelvis") });
	BoneSpine = First({ TEXT("Spine"), TEXT("Spine01"), TEXT("Spine1") });
	BoneChest = First({ TEXT("Spine02"), TEXT("Spine2"), TEXT("Chest") });
	BoneHead = First({ TEXT("Head") });

	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	// Facing: heel -> toe in the bind pose, snapped to 90 degrees (as the creatures do).
	const FName LFoot = AllyModel::FindBone(Ref, TEXT("LeftFoot")), LToe = AllyModel::FindBone(Ref, TEXT("LeftToeBase"));
	const FName RFoot = AllyModel::FindBone(Ref, TEXT("RightFoot")), RToe = AllyModel::FindBone(Ref, TEXT("RightToeBase"));
	const FVector Forward = (AllyModel::BindPos(Ref, LToe) - AllyModel::BindPos(Ref, LFoot) + AllyModel::BindPos(Ref, RToe) - AllyModel::BindPos(Ref, RFoot)).GetSafeNormal2D();
	const float Yaw = Forward.IsNearlyZero() ? 0.f : -90.f * FMath::RoundToFloat(FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)) / 90.f);
	const float ModelHeight = FMath::Max(Mesh->GetImportedBounds().GetBox().GetSize().Z, 50.f);

	Model = NewObject<USkeletalMeshComponent>(this);
	Model->SetupAttachment(GetCapsuleComponent());
	Model->SetSkeletalMeshAsset(Mesh);
	if (UMaterialInterface* Skin = AllyModel::Load<UMaterialInterface>(TEXT("MI_Shadow")))
	{
		// Hardly lit by the sun (no shine), self-lit instead; still casts its sun shadow.
		UMaterialInterface* Look = AllyLook::SunProofSkin(this, Skin, GetWorld());
		Model->SetMaterial(0, Look ? Look : Skin);
	}
	Model->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	Model->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	Model->SetRelativeScale3D(FVector(FighterRules::HeightCm / ModelHeight));
	Model->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Model->SetAnimInstanceClass(UCreatureAnimInstance::StaticClass());
	Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Model->bEnableUpdateRateOptimizations = true;
	// Visibility only: the player's shots and the crosshair check find him (green crosshair, no damage).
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
	UE_LOG(LogAllyFighter, Log, TEXT("Ally model: %d bones, yaw %.0f, height %.0f cm (model %.0f)"), Ref.GetNum(), Yaw, FighterRules::HeightCm, ModelHeight);
	return true;
}

void AAllyFighter::BuildGear()
{
	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	FName Hand = NAME_None, Spine = NAME_None;
	FVector FistOffset = FVector::ZeroVector;
	if (Model && Model->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Ref = Model->GetSkeletalMeshAsset()->GetRefSkeleton();
		Hand = AllyModel::FindBone(Ref, TEXT("RightHand"));
		Spine = AllyModel::FindBone(Ref, TEXT("Spine2"));
		// In the fist: halfway from the hand bone to the middle finger's knuckle (in the hand bone's space).
		const FName Knuckle = AllyModel::FindBone(Ref, TEXT("RightHandMiddle1"));
		if (Hand != NAME_None && Knuckle != NAME_None)
		{
			FTransform HandCS = FTransform::Identity;
			for (int32 i = Ref.FindBoneIndex(Hand); i != INDEX_NONE; i = Ref.GetParentIndex(i))
			{
				HandCS = HandCS * Ref.GetRefBonePose()[i];
			}
			FistOffset = HandCS.InverseTransformPosition((HandCS.GetLocation() + AllyModel::BindPos(Ref, Knuckle)) * 0.5f);
		}
	}
	auto MakePivot = [&](FName Bone, const FVector& Offset)
	{
		USceneComponent* C = NewObject<USceneComponent>(this);
		if (Model && Bone != NAME_None)
		{
			C->SetupAttachment(Model, Bone);
			C->SetRelativeLocation(Offset);
		}
		else
		{
			C->SetupAttachment(GetCapsuleComponent());
			C->SetRelativeLocation(FVector(30.f, 20.f, 10.f));
		}
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true); // the skeleton carries the FBX unit scale; gear keeps its own size
		C->RegisterComponent();
		return C;
	};
	// Shotgun: the game's own model (grip at the origin, muzzle along +X).
	GunPivot = MakePivot(Hand, FistOffset);
	GunPivot->SetWorldScale3D(FVector(1.3f));
	WeaponModels::Build(this, GunPivot, EWeapon::Shotgun, Kit);

	// Axe: wooden haft along +X from the fist, steel head with a pale edge at the far end.
	auto BuildAxe = [&](USceneComponent* Root)
	{
		const FRotator AlongX(-90.f, 0.f, 0.f);
		WeaponModels::AddPart(this, Root, Kit.Cyl, Kit.Wood, FVector(22.f, 0, 0), FVector(4.f, 4.f, 70.f), AlongX);
		WeaponModels::AddPart(this, Root, Kit.Cube, Kit.Metal, FVector(52.f, 0, 7.f), FVector(10.f, 2.5f, 16.f));
		WeaponModels::AddPart(this, Root, Kit.Cube, Kit.White, FVector(52.f, 0, 15.5f), FVector(11.f, 1.2f, 1.6f));
		WeaponModels::AddPart(this, Root, Kit.Cube, Kit.Metal, FVector(52.f, 0, -3.f), FVector(6.f, 3.f, 5.f));
	};
	AxePivot = MakePivot(Hand, FistOffset);
	BuildAxe(AxePivot);
	AxePivot->SetVisibility(false, true);
	BackAxe = MakePivot(Spine, FVector::ZeroVector);
	BuildAxe(BackAxe);
}

// ------------------------------------------------------------------ damage

float AAllyFighter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// Friendly fire never hurts him: only enemies (their bodies, spears and arrows) do.
	if (IsDead() || DamageAmount <= 0.f || bShowcase || !FighterRules::AcceptsDamage(IsFromEnemy(DamageCauser)))
	{
		return 0.f;
	}
	Health = FMath::Max(0.f, Health - DamageAmount);
	if (IsDead())
	{
		DeathTime = GetWorld()->GetTimeSeconds();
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
		UE_LOG(LogAllyFighter, Log, TEXT("Ally fell"));
	}
	return DamageAmount;
}

// ------------------------------------------------------------------ brain

void AAllyFighter::UpdateSense(float DeltaSeconds)
{
	SenseTimer -= DeltaSeconds;
	if (SenseTimer > 0.f)
	{
		return;
	}
	SenseTimer = 0.25f;
	// The nearest living enemy he can notice.
	AEnemyBase* Best = nullptr;
	float BestDist = bCastleAlly ? 7500.f : FighterRules::SightCm;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsConfused())
		{
			continue;
		}
		const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (D < BestDist)
		{
			Best = *It;
			BestDist = D;
		}
	}
	Enemy = Best;
	bEnemyVisible = false;
	if (Best)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AllySight), false, this);
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			Params.AddIgnoredActor(Player);
		}
		if (AAllyGunner* G = AAllyGunner::Find(GetWorld()))
		{
			Params.AddIgnoredActor(G);
		}
		bEnemyVisible = !GetWorld()->LineTraceSingleByChannel(Hit, MuzzleLocation(), Best->GetAimPoint(), ECC_Visibility, Params) || Hit.GetActor() == Best;
	}
	// Route to whatever he is heading for (round the lake: he can't swim).
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const AActor* Goal = Best && (!Player || FVector::Dist(Player->GetActorLocation(), GetActorLocation()) < FighterRules::LeashCm) ? static_cast<const AActor*>(Best) : Player;
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()); Lake && Goal)
	{
		const FVector2D Origin(Lake->GetActorLocation());
		if (!Lake->IsCastle()) // (the castle: RouteInCastle, every frame)
		{
			const FVector2D Me = (FVector2D(GetActorLocation()) - Origin) / 100.f;
			const FVector2D To = (FVector2D(Goal->GetActorLocation()) - Origin) / 100.f;
			Waypoint = Origin + EnemyNav::NextWaypoint(Lake->GetTerrain(), Me, To) * 100.f;
		}
	}
	else if (Goal)
	{
		Waypoint = FVector2D(Goal->GetActorLocation());
	}
}

float AAllyFighter::RouteInCastle(const ALakeWorld& Castle, const APawn* Player, const AEnemyBase* Foe)
{
	auto Feet = [](const AActor* A) { return A->GetActorLocation() - FVector(0, 0, A->GetSimpleCollisionHalfHeight()); };
	const FVector Me = Feet(this);
	float ToPlayer = 0.f;
	const FVector2D Follow = Player ? Castle.CastleWalkPoint(Me, Feet(Player), &ToPlayer) : FVector2D(Me);
	const CastleNav::EZone Here = CastleNav::ZoneAt(Castle.ToMetres(Me));
	const bool bSameStorey = !Player || CastleNav::StoreyOf(Here) == CastleNav::StoreyOf(CastleNav::ZoneAt(Castle.ToMetres(Feet(Player))));
	if (!Foe || !bSameStorey || ToPlayer > FighterRules::LeashCm)
	{
		Waypoint = Follow;
		return ToPlayer;
	}
	const FVector FoeM = Castle.ToMetres(Foe->GetActorLocation());
	const CastleNav::EZone FoeZone = CastleNav::FlyZoneAt(FoeM);
	const bool bInTheSky = Foe->GetKind() == EEnemyKind::Flyer && (FoeZone == CastleNav::EZone::SkyN || FoeZone == CastleNav::EZone::SkyS);
	// Something in the air: he keeps to the part of the castle he is in, as near under it as he gets. On its feet (or in
	// the rooms): he goes there.
	Waypoint = bInTheSky ? FVector2D(Castle.GetActorLocation()) + CastleNav::ClampToZone(Here, FVector2D(FoeM)) * 100.f : Castle.CastleWalkPoint(Me, Feet(Foe));
	return ToPlayer;
}

void AAllyFighter::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this); // the sun's real shadows: creatures and allies only
	Super::Tick(DeltaSeconds);
	if (!IsDead() && !bShowcase)
	{
		UpdateSense(DeltaSeconds);
	}
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	AEnemyBase* Target = Enemy.Get();
	if (Target && Target->IsDead())
	{
		Target = nullptr;
	}
	FFighterBrain::FInput In;
	In.bAlive = !IsDead();
	In.DistanceToPlayer = Player && !bShowcase ? FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) : 0.f;
	In.bHasEnemy = Target != nullptr;
	if (const ALakeWorld* Castle = bShowcase || IsDead() ? nullptr : ALakeWorld::Find(GetWorld()); Castle && Castle->IsCastle())
	{
		// The way to the player, up and down stairs, counts; an enemy he can't see doesn't keep him on another storey.
		In.DistanceToPlayer = RouteInCastle(*Castle, Player, Target);
	}
	const float RawEnemyDist = Target ? FVector::Dist(Target->GetActorLocation(), GetActorLocation()) - Target->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
	// In Castle Defence, let the shotgun ally open fire on approaching airborne flyers up to 50 m out!
	In.DistanceToEnemy = (bCastleAlly && RawEnemyDist > FighterRules::AxeRange && RawEnemyDist <= 5000.f)
		? FMath::Min(RawEnemyDist, FighterRules::ShotgunRange) : RawEnemyDist;
	In.bEnemyVisible = bEnemyVisible;
	In.bHasAmmo = bCastleAlly || Shells > 0;
	const FFighterBrain::FOutput Out = Brain.Update(DeltaSeconds, In);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!IsDead())
	{
		Move->bOrientRotationToMovement = !Out.bFaceEnemy;
		if ((Out.bMoveToPlayer || Out.bMoveToEnemy) && Out.Speed > 0.f)
		{
			Move->MaxWalkSpeed = Out.Speed;
			FVector Dir = FVector(Waypoint - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
			// Unstick from trunks and walls with a short sidestep.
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
		// Nothing to do: look about (FFighterIdle) instead of standing frozen.
		const bool bIdle = Brain.State == FFighterBrain::EState::Follow && !Out.bMoveToPlayer && !Out.bMoveToEnemy && GetVelocity().Size2D() < 30.f;
		Idle.Tick(DeltaSeconds, bIdle);
		if (!bIdle)
		{
			IdleFacing = NAN;
		}
		else
		{
			if (const float Turn = Idle.TakeTurn(); Turn != 0.f)
			{
				IdleFacing = GetActorRotation().Yaw + Turn;
			}
			if (!FMath::IsNaN(IdleFacing))
			{
				const FRotator Want(0.f, IdleFacing, 0.f);
				SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Want, DeltaSeconds, 70.f));
				if (FMath::Abs(FRotator::NormalizeAxis(GetActorRotation().Yaw - IdleFacing)) < 1.f)
				{
					IdleFacing = NAN;
				}
			}
		}
		if (Out.bFaceEnemy && Target)
		{
			const FRotator Want = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation();
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), Want, DeltaSeconds, 10.f));
		}
		if (Out.bFire && Target)
		{
			FireShotgun();
		}
		if (Out.bSwingHit)
		{
			LandAxe();
		}
	}
	Animate(DeltaSeconds, GetVelocity().Size2D());
}

FVector AAllyFighter::MuzzleLocation() const
{
	return Cover::ClearStart(this, GetActorLocation() + GetActorForwardVector() * 60.f + FVector(0, 0, 35.f));
}

void AAllyFighter::FireShotgun()
{
	const AEnemyBase* Target = Enemy.Get();
	if (!Target || (!bCastleAlly && Shells <= 0))
	{
		return;
	}
	if (!bCastleAlly)
	{
		--Shells;
	}
	const FVector Start = MuzzleLocation();
	const FVector Aim = (Target->GetAimPoint() - Start).GetSafeNormal();
	AShotEffects* Fx = AShotEffects::Get(GetWorld());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AllyShot), true, this);
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Params.AddIgnoredActor(Player); // never in the way of his own side
	}
	if (AAllyGunner* G = AAllyGunner::Find(GetWorld()))
	{
		Params.AddIgnoredActor(G);
	}
	const float Cone = FMath::DegreesToRadians(FighterRules::SpreadDegrees);
	const float Range = bCastleAlly ? 5500.f : FighterRules::ShotgunRange;
	for (int32 i = 0; i < FighterRules::Pellets; ++i)
	{
		const FVector Dir = FMath::VRandCone(Aim, Cone);
		const FVector End = Start + Dir * Range;
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
		if (bHit && Cast<AEnemyBase>(Hit.GetActor()))
		{
			UGameplayStatics::ApplyPointDamage(Hit.GetActor(), FighterRules::PelletDamage, Dir, Hit, GetController(), this, UDamageType::StaticClass());
		}
		AEnemyBase::AlertAlongShot(GetWorld(), Start, bHit ? FVector(Hit.ImpactPoint) : End);
		if (Fx && i % 3 == 0) // a few tracers are enough to read
		{
			FVector TracerEnd;
			const FImpactInfo Impact = AShotEffects::Classify(GetWorld(), Hit, bHit, Start, End, TracerEnd);
			Fx->FireTracer(Start, TracerEnd, Impact);
		}
	}
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayGunShotAt(EWeapon::Shotgun, Start);
	}
}

void AAllyFighter::LandAxe()
{
	AEnemyBase* Target = Enemy.Get();
	if (Target && !Target->IsDead()
		&& FVector::Dist(Target->GetActorLocation(), GetActorLocation()) - Target->GetCapsuleComponent()->GetScaledCapsuleRadius() <= FighterRules::AxeRange * 1.4f
		&& Cover::CanReach(this, Target))
	{
		UGameplayStatics::ApplyDamage(Target, FighterRules::AxeDamage, GetController(), this, UDamageType::StaticClass());
	}
}

// ------------------------------------------------------------------ pose

void AAllyFighter::Animate(float DeltaSeconds, float Speed)
{
	const bool bSwing = Brain.State == FFighterBrain::EState::Melee && Brain.SwingLeft > 0.f;
	// Gear: shotgun in the fist (axe on his back), the axe instead while swinging; pointed by the actor's facing.
	if (GunPivot && AxePivot && BackAxe)
	{
		const bool bShowGun = !IsDead() && !bSwing && Shells > 0;
		if (GunPivot->IsVisible() != bShowGun)
		{
			GunPivot->SetVisibility(bShowGun, true);
		}
		// Out of shells: the axe stays in his hand.
		const bool bAxeOut = !IsDead() && (bSwing || Shells <= 0);
		if (AxePivot->IsVisible() != bAxeOut)
		{
			AxePivot->SetVisibility(bAxeOut, true);
			BackAxe->SetVisibility(!bAxeOut, true);
		}
		const FRotator Facing = GetActorRotation();
		float GunPitch = 0.f;
		if (const AEnemyBase* Target = Enemy.Get(); Target && Brain.State == FFighterBrain::EState::Fight)
		{
			GunPitch = FMath::Clamp((Target->GetAimPoint() - MuzzleLocation()).Rotation().Pitch, -40.f, 60.f);
		}
		GunPivot->SetWorldRotation(FRotator(GunPitch, Facing.Yaw, 0.f));
		// Axe: raised over the shoulder, then chopped down through the swing.
		const float P = Brain.SwingProgress();
		const float Chop = P < FighterRules::AxeHitFraction ? FMath::Lerp(70.f, 100.f, P / FighterRules::AxeHitFraction)
			: FMath::Lerp(-40.f, -60.f, (P - FighterRules::AxeHitFraction) / (1.f - FighterRules::AxeHitFraction));
		AxePivot->SetWorldRotation(FRotator(Chop, Facing.Yaw, 0.f));
		// On the back: head up behind the shoulder, haft slanting down.
		BackAxe->SetWorldRotation(FRotator(-70.f, Facing.Yaw + 180.f, 20.f));
	}
	if (!ModelAnim)
	{
		return;
	}
	ModelAnim->BeginPose();
	if (IsDead())
	{
		const float T = GetWorld()->GetTimeSeconds() - DeathTime;
		ModelAnim->SetClip(nullptr, 0.f);
		ModelAnim->SetOverlay(DeathClip, T, 1.f);
		return;
	}
	// Legs: run / walk clips paced by the speed; standing = the walk clip held still.
	UAnimSequence* Legs = WalkClip;
	float Rate = 0.f;
	const bool bShooting = Brain.State == FFighterBrain::EState::Fight;
	if (Speed > 420.f)
	{
		Legs = bShooting && RunShootClip ? RunShootClip.Get() : RunClip.Get();
		Rate = Speed / FighterRules::RunSpeed;
	}
	else if (Speed > 30.f)
	{
		Legs = WalkClip;
		Rate = Speed / FighterRules::WalkSpeed;
	}
	const bool bTurning = !FMath::IsNaN(IdleFacing);
	if (Speed <= 30.f && bTurning)
	{
		Rate = 0.45f; // turning on the spot: slow steps
	}
	ClipTime += DeltaSeconds * Rate;
	ModelAnim->SetClip(Legs, ClipTime);
	if (Speed <= 30.f && !bSwing)
	{
		// Standing: breathing, a slow weight shift and glances with the head (never a frozen statue).
		const float Breath = Idle.Breath(), Sway = Idle.Sway();
		auto Turn = [this](FName Bone, const FRotator& R)
		{
			if (Bone != NAME_None)
			{
				ModelAnim->SetRotation(Bone, R);
			}
		};
		Turn(BoneSpine, FRotator(-1.8f * Breath, 0.f, 1.5f * Sway));
		Turn(BoneChest, FRotator(-1.2f * Breath, Idle.HeadYaw * 0.25f, 0.f));
		Turn(BoneHead, FRotator(2.f * Breath, Idle.HeadYaw * 0.75f, -1.f * Sway));
		Turn(BoneHips, FRotator(0.f, 0.f, -2.f * Sway));
	}
	if (bSwing && AttackClip)
	{
		// The axe blow (Meshy "Attack" clip), stretched over the swing, faded in and out.
		const float P = Brain.SwingProgress();
		const float Weight = FMath::Min(1.f, FMath::Min(P, 1.f - P) * 6.f);
		ModelAnim->SetOverlay(AttackClip, P * AttackClip->GetPlayLength(), Weight);
	}
	else
	{
		ModelAnim->SetOverlay(nullptr, 0.f, 0.f);
	}
}
