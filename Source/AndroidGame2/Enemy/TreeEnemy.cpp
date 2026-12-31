#include "Enemy/TreeEnemy.h"

#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/MeshyModel.h"
#include "World/CinematicShadows.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace TreeEnemyLocal
{
	constexpr float HipZ = 105.f;      // from the feet
	constexpr float ShoulderZ = 300.f;
}

ATreeEnemy::ATreeEnemy()
{
	Kind = EEnemyKind::Tree;
	MaxHealth = Health = MaxHealthValue;
	GetCapsuleComponent()->InitCapsuleSize(55.f, HeightCm * 0.5f);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = Speed;
	Move->MaxStepHeight = 60.f;
	Move->RotationRate = FRotator(0.f, 180.f, 0.f);
	Move->Mass = 1500.f;
	Brain.Reach = Reach;
	Brain.WindupTime = 0.7f;
	Brain.SmashTime = 0.2f;
	Brain.RecoverTime = 0.9f;
}

void ATreeEnemy::MakeSentinel()
{
	Kind = EEnemyKind::Sentinel;
	MaxHealth = Health = SentinelHealth;
	GetCapsuleComponent()->SetCapsuleSize(60.f, SentinelHeightCm * 0.5f, false);
	GetCharacterMovement()->MaxWalkSpeed = SentinelSpeed;
	Brain.Reach = 360.f;
	Brain.WindupTime = 0.8f;
	Brain.SmashTime = 0.22f;
	Brain.RecoverTime = 0.9f;
}

void ATreeEnemy::BeginPlay()
{
	Super::BeginPlay();
	MaxHealth = Health = IsSentinel() ? SentinelHealth : MaxHealthValue;
	if (IsSentinel() && BuildSentinelBody())
	{
		return;
	}
	BuildBody();
}

bool ATreeEnemy::BuildSentinelBody()
{
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	Body = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half)); // between the feet
	const MeshyModel::FSpawned M = MeshyModel::Spawn(this, Body, TEXT("Sentinel"));
	if (!M.Mesh)
	{
		Body->DestroyComponent();
		Body = nullptr;
		return false;
	}
	Model = M.Mesh;
	ModelAnim = M.Anim;
	const float H = SentinelHeightCm;
	Model->SetRelativeScale3D(FVector(H / M.Size.Z));
	// Invisible hitboxes (shapes as in the model: feet ~0.18 H out to the sides, the fork at 0.45 H, the crown a bare
	// tangle of twigs that shots pass through): the two crossed trunks, the trunk, and the fork (headshots).
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	for (const float Side : { -1.f, 1.f })
	{
		const FVector Hip(0.f, 0.f, 0.45f * H), Foot(0.f, Side * 0.18f * H, 0.03f * H);
		Part(Body, Cyl, nullptr, (Hip + Foot) * 0.5f, FVector(0.09f * H, 0.09f * H, FVector::Dist(Hip, Foot)), FRotationMatrix::MakeFromZ(Hip - Foot).Rotator(), true)->SetVisibility(false);
	}
	Part(Body, Cyl, nullptr, FVector(0.f, 0.f, 0.52f * H), FVector(0.13f * H, 0.13f * H, 0.16f * H), FRotator::ZeroRotator, true)->SetVisibility(false);
	UStaticMeshComponent* Fork = Part(Body, Cyl, nullptr, FVector(0.f, 0.f, 0.66f * H), FVector(0.12f * H, 0.16f * H, 0.14f * H), FRotator::ZeroRotator, true);
	Fork->SetVisibility(false);
	HeadHitboxes.Add(Fork);
	return true;
}

FVector ATreeEnemy::GetAimPoint() const
{
	return GetActorLocation() + FVector(0, 0, IsSentinel() ? 0.1f * SentinelHeightCm : 40.f);
}

void ATreeEnemy::BuildBody()
{
	using namespace TreeEnemyLocal;
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cube = Shape(TEXT("Cube"));
	if (!Cyl || !Sphere || !Cube)
	{
		return;
	}
	UMaterialInterface* Bark = LakeMaterial(TEXT("MI_QT_Bark"));
	if (!Bark)
	{
		Bark = LakeMaterial(TEXT("MI_Bark"));
	}
	UMaterialInterface* Leaves = LakeMaterial(TEXT("MI_QT_Leaves"));
	if (!Leaves)
	{
		Leaves = LakeMaterial(TEXT("MI_Leaves"));
	}
	UMaterialInterface* Mouth = LakeMaterial(TEXT("MI_MouthDark"));
	UMaterialInterface* Eye = nullptr;
	if (UMaterialInterface* Emissive = LakeMaterial(TEXT("M_Emissive")))
	{
		UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(Emissive, this);
		Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(6.f, 2.2f, 0.2f, 1.f));
		Eye = Glow;
	}

	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	Body = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half)); // between the feet
	// Root legs.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USceneComponent* Hip = Pivot(Body, FVector(0, Side * 24.f, HipZ));
		Part(Hip, Cyl, Bark, FVector(0, 0, -52.f), FVector(30, 30, 110), FRotator::ZeroRotator, true);
		Part(Hip, Sphere, Bark, FVector(12.f, 0, -100.f), FVector(58, 34, 20));                // spreading roots
		Part(Hip, Cyl, Bark, FVector(24.f, Side * 10.f, -102.f), FVector(10, 10, 40), FRotator(-70.f, Side * 20.f, 0.f));
		(Side < 0 ? LegL : LegR) = Hip;
	}
	// Trunk: the lower part a body hitbox, the upper part (with the face) the head.
	Part(Body, Cyl, Bark, FVector(0, 0, 170.f), FVector(78, 78, 150), FRotator::ZeroRotator, true);
	UStaticMeshComponent* Upper = Part(Body, Cyl, Bark, FVector(0, 0, 290.f), FVector(70, 70, 100), FRotator::ZeroRotator, true);
	HeadHitboxes.Add(Upper);
	HeadDepthCm = 110.f; // (the crown's leaves hang down in front of the face)
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Part(Body, Sphere, Eye, FVector(33.f, Side * 14.f, 300.f), FVector(10, 14, 12));
	}
	Part(Body, Cube, Mouth, FVector(34.f, 0, 268.f), FVector(6, 30, 9));
	// Crown.
	const FVector Crown[] = { { 0, 0, 380 }, { 30, 45, 360 }, { -25, -50, 365 }, { -35, 30, 395 }, { 25, -30, 405 } };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Crown); ++i)
	{
		const float D = i == 0 ? 200.f : 130.f;
		Part(Body, Sphere, Leaves, Crown[i], FVector(D, D, D * 0.8f), FRotator::ZeroRotator, i == 0);
	}
	// Branch arms, hanging down at the sides, a leafy tuft at each end.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USceneComponent* Shoulder = Pivot(Body, FVector(0, Side * 42.f, ShoulderZ));
		Part(Shoulder, Cyl, Bark, FVector(0, Side * 12.f, -65.f), FVector(18, 18, 135), FRotator(0.f, 0.f, Side * -10.f), true);
		Part(Shoulder, Cyl, Bark, FVector(8.f, Side * 26.f, -120.f), FVector(9, 9, 45), FRotator(-35.f, 0.f, Side * -30.f));
		Part(Shoulder, Sphere, Leaves, FVector(0, Side * 24.f, -140.f), FVector(55, 55, 45));
		(Side < 0 ? ArmL : ArmR) = Shoulder;
	}
}

void ATreeEnemy::Tick(float DeltaSeconds)
{
	if (Model)
	{
		CinematicShadows::Mark(this);
	}
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		Animate(DeltaSeconds);
		return;
	}
	UpdateSense(DeltaSeconds, 300.f);
	FlinchTime = 0.f; // far too heavy to be pushed around
	const FEnemySense In = SensePlayer();
	const FGiantBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	GetCharacterMovement()->MaxWalkSpeed = IsSentinel() ? SentinelSpeed : Speed;
	if (Out.bMove)
	{
		WalkToWaypoint(DeltaSeconds, 2.f);
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 3.f);
	}
	if (Out.bSmashHit && PlayerInFront(0.2f))
	{
		HurtPlayer(IsSentinel() ? SentinelSmashDamage : SmashDamage);
	}
	Animate(DeltaSeconds);
}

void ATreeEnemy::Animate(float DeltaSeconds)
{
	if (!Body)
	{
		return;
	}
	if (IsDead())
	{
		// Falls over like a felled tree.
		const float T = FMath::Clamp((GetWorld()->GetTimeSeconds() - DeathTime) / 1.4f, 0.f, 1.f);
		Body->SetRelativeRotation(FRotator(-88.f * T * T, 0.f, 0.f));
		return;
	}
	const float Speed2D = GetVelocity().Size2D();
	const float Amount = FMath::Clamp(Speed2D / Speed, 0.f, 1.f);
	WalkPhase += DeltaSeconds * Speed2D / (Model ? 75.f : 55.f);
	const float Swing = FMath::Sin(WalkPhase) * 26.f * Amount;
	if (Model)
	{
		AnimateSentinel(Amount, Swing);
		return;
	}
	if (LegL && LegR)
	{
		LegL->SetRelativeRotation(FRotator(Swing, 0.f, 0.f));
		LegR->SetRelativeRotation(FRotator(-Swing, 0.f, 0.f));
	}
	// Arms: swing as it walks; both raised high in the windup, slammed forward and down in the smash.
	float ArmPitch = -Swing * 0.6f;
	const float P = Brain.Progress();
	switch (Brain.State)
	{
	case FGiantBrain::EState::Windup: ArmPitch = FMath::Lerp(0.f, 150.f, FMath::SmoothStep(0.f, 1.f, P)); break;
	case FGiantBrain::EState::Smash: ArmPitch = FMath::Lerp(150.f, 70.f, P); break;
	case FGiantBrain::EState::Recover: ArmPitch = FMath::Lerp(70.f, 0.f, P); break;
	default: break;
	}
	if (ArmL && ArmR)
	{
		ArmL->SetRelativeRotation(FRotator(ArmPitch, 0.f, 0.f));
		ArmR->SetRelativeRotation(FRotator(Brain.State == FGiantBrain::EState::Approach ? -ArmPitch : ArmPitch, 0.f, 0.f));
	}
	Body->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + FMath::Abs(FMath::Cos(WalkPhase)) * 6.f * Amount));
}

void ATreeEnemy::AnimateSentinel(float Amount, float Swing)
{
	// Each step rocks the whole tree onto the foot that is down; the body bobs at every step.
	Sway = FMath::Sin(WalkPhase) * 4.f * Amount;
	Body->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() + FMath::Abs(FMath::Cos(WalkPhase)) * 8.f * Amount));
	if (!ModelAnim)
	{
		return;
	}
	// Lean back with the branches raised, then slam the crown forward and down; straighten up again.
	float Lean = 0.f, Raise = 0.f;
	const float P = Brain.Progress();
	switch (Brain.State)
	{
	case FGiantBrain::EState::Windup: Lean = 22.f * FMath::SmoothStep(0.f, 1.f, P); Raise = 35.f * FMath::SmoothStep(0.f, 1.f, P); break;
	case FGiantBrain::EState::Smash: Lean = FMath::Lerp(22.f, -42.f, P); Raise = FMath::Lerp(35.f, -10.f, P); break;
	case FGiantBrain::EState::Recover: Lean = FMath::Lerp(-42.f, 0.f, FMath::SmoothStep(0.f, 1.f, P)); Raise = FMath::Lerp(-10.f, 0.f, P); break;
	default: break;
	}
	ModelAnim->BeginPose();
	ModelAnim->SetRotation(TEXT("LegL"), FRotator(Swing, 0.f, 0.f));
	ModelAnim->SetRotation(TEXT("LegR"), FRotator(-Swing, 0.f, 0.f));
	ModelAnim->SetRotation(TEXT("Hips"), FRotator(0.f, 0.f, Sway));
	ModelAnim->SetRotation(TEXT("Trunk"), FRotator(Lean, 0.f, -Sway * 0.6f));
	ModelAnim->SetRotation(TEXT("Crown"), FRotator(Lean * 0.35f + FMath::Sin(WalkPhase * 0.5f) * 2.f * Amount, 0.f, 0.f));
	const FRotator Yaw(0.f, Model->GetRelativeRotation().Yaw, 0.f);
	for (const TCHAR* Branch : { TEXT("BranchL"), TEXT("BranchR") })
	{
		const float Side = Yaw.RotateVector(MeshyModel::BindLocation(Model->GetSkeletalMeshAsset(), Branch)).Y >= 0.f ? 1.f : -1.f;
		ModelAnim->SetRotation(Branch, FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Side * Raise)));
	}
}
