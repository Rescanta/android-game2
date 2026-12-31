#include "Enemy/SnakeEnemy.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/MeshyModel.h"
#include "Enemy/EnemyCreature.h"
#include "Enemy/SnakeMotion.h"
#include "World/CinematicShadows.h"
#include "World/LakeWorld.h"

#include "Audio/GameAudio.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogSnake, Log, All);

namespace SnakeLocal
{
	constexpr float TrailStep = 8.f;

	inline float SnakeEase(float A)
	{
		return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f);
	}

	/** Body thickness along the length (0 = behind the head, 1 = tail tip): a neck, a fat middle, a long taper. */
	inline float Profile(float T)
	{
		if (T < 0.12f)
		{
			return FMath::Lerp(0.72f, 1.f, T / 0.12f);
		}
		if (T > 0.55f)
		{
			return FMath::Lerp(1.f, 0.14f, (T - 0.55f) / 0.45f);
		}
		return 1.f;
	}
}

ASnakeEnemy::ASnakeEnemy()
{
	Kind = EEnemyKind::Snake;
	GetCapsuleComponent()->InitCapsuleSize(30.f, 30.f);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->RotationRate = FRotator(0.f, 300.f, 0.f);
	Move->MaxAcceleration = 4000.f;
	Move->MaxStepHeight = 30.f;
	SetLength(6.f);
}

void ASnakeEnemy::SetLength(float Metres)
{
	LengthCm = FMath::Clamp(Metres, SpawnRules::SnakeMinLength, SpawnRules::SnakeMaxLength) * 100.f;
	Radius = RadiusForLength(LengthCm);
	Brain.LengthCm = LengthCm;
	GetCharacterMovement()->MaxWalkSpeed = Brain.Speed();
	MaxHealth = Health = AEnemyCreature::MaxHealthFor(EEnemyKind::Spear);
	// The capsule is the head: a ball as thick as the body, resting on the ground.
	GetCapsuleComponent()->SetCapsuleSize(Radius * 1.1f, Radius * 1.1f, false);
}

void ASnakeEnemy::MakeAnaconda(float Metres)
{
	Kind = EEnemyKind::Anaconda;
	// Not held to the forest snakes' 4-9 m: the anaconda is far longer (AnacondaMetres).
	LengthCm = FMath::Max(Metres, 1.f) * 100.f;
	Brain.LengthCm = LengthCm;
	GetCharacterMovement()->MaxWalkSpeed = Brain.Speed();
	MaxHealth = Health = AnacondaHealth(LengthCm);
	Radius = AnacondaRadius(LengthCm);
	GetCapsuleComponent()->SetCapsuleSize(Radius * 1.1f, Radius * 1.1f, false);
}

void ASnakeEnemy::BeginPlay()
{
	Super::BeginPlay();
	// Start stretched out straight behind the head.
	LayTrail(-GetActorForwardVector().GetSafeNormal2D());
	BuildBody();
	PlaceSegments();
}

void ASnakeEnemy::OnTeleported()
{
	LayTrail(-GetActorForwardVector().GetSafeNormal2D()); // the whole body goes along
	bHasLastHeadPos = false;
}

void ASnakeEnemy::LayTrail(const FVector& Dir)
{
	Trail.Reset();
	for (float D = SnakeLocal::TrailStep; D < LengthCm + 200.f; D += SnakeLocal::TrailStep)
	{
		Trail.Add(GetActorLocation() + Dir * D);
	}
}

FVector ASnakeEnemy::GetAimPoint() const
{
	return Model && HeadHitboxes.Num() > 0 ? HeadHitboxes[0]->GetComponentLocation() : Head ? Head->GetComponentLocation() : GetActorLocation();
}

void ASnakeEnemy::BuildBody()
{
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UMaterialInterface* BaseSkin = LakeMaterial(TEXT("MI_Skin"));
	if (!Sphere || !Cone || !Cyl || !BaseSkin)
	{
		return;
	}
	OutlineMaterial = LakeMaterial(TEXT("M_Outline"));
	OutlinedMaterials = { BaseSkin };
	// Dark olive-brown scales with bright yellow bands: easy to tell from the grass.
	UMaterialInterface* Dark = Tinted(BaseSkin, FLinearColor(0.2f, 0.22f, 0.07f));
	UMaterialInterface* Band = Tinted(BaseSkin, FLinearColor(1.2f, 0.9f, 0.12f));
	UMaterialInterface* EyeYellow = Tinted(LakeMaterial(TEXT("MI_Iris")), FLinearColor(1.4f, 1.0f, 0.05f));
	UMaterialInterface* Pupil = LakeMaterial(TEXT("MI_Pupil"));
	UMaterialInterface* MouthDark = LakeMaterial(TEXT("MI_MouthDark"));
	UMaterialInterface* Teeth = LakeMaterial(TEXT("MI_Teeth"));
	UMaterialInterface* Red = LakeMaterial(TEXT("MI_Lips"));

	const int32 N = FMath::Clamp(FMath::RoundToInt(LengthCm / (Radius * 0.85f)), 12, 40);
	Spacing = LengthCm / N;
	for (int32 i = 0; i < N; ++i)
	{
		const float T = (i + 0.5f) / N;
		const float R = Radius * SnakeLocal::Profile(T);
		USceneComponent* Seg = Pivot(GetCapsuleComponent(), FVector::ZeroVector);
		Seg->SetUsingAbsoluteLocation(true);
		Seg->SetUsingAbsoluteRotation(true);
		Part(Seg, Sphere, (i % 3 == 2) ? Band : Dark, FVector::ZeroVector, FVector(Spacing * 1.75f, 2.f * R, 1.8f * R), FRotator::ZeroRotator, true);
		Segments.Add(Seg);
	}

	// Head: wide flat skull, snout, eyes on the sides with slit pupils, hinged lower jaw, fangs, forked tongue.
	const float R = Radius;
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	Head = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half + R * 0.75f));
	HeadHitboxes.Add(Part(Head, Sphere, Dark, FVector(R * 0.3f, 0, R * 0.12f), FVector(R * 2.7f, R * 2.1f, R * 1.3f), FRotator::ZeroRotator, true));
	HeadHitboxes.Add(Part(Head, Sphere, Dark, FVector(R * 1.35f, 0, 0), FVector(R * 1.5f, R * 1.35f, R * 0.95f), FRotator::ZeroRotator, true));
	for (const float S : { -1.f, 1.f })
	{
		HeadHitboxes.Add(Part(Head, Sphere, EyeYellow, FVector(R * 0.85f, S * R * 0.78f, R * 0.42f), FVector(R * 0.55f), FRotator::ZeroRotator, true));
		Part(Head, Sphere, Pupil, FVector(R * 0.92f, S * R * 1.02f, R * 0.42f), FVector(R * 0.12f, R * 0.1f, R * 0.42f));
		Part(Head, Sphere, Band, FVector(R * 0.75f, S * R * 0.7f, R * 0.68f), FVector(R * 0.8f, R * 0.35f, R * 0.2f)); // brow scale
		Part(Head, Cone, Teeth, FVector(R * 1.6f, S * R * 0.38f, -R * 0.42f), FVector(R * 0.2f, R * 0.2f, R * 0.6f), FRotator(180.f, 0.f, 0.f));
	}
	Jaw = Pivot(Head, FVector(R * 0.1f, 0, -R * 0.3f));
	HeadHitboxes.Add(Part(Jaw, Sphere, Dark, FVector(R * 0.95f, 0, -R * 0.12f), FVector(R * 2.1f, R * 1.55f, R * 0.5f), FRotator::ZeroRotator, true));
	Part(Jaw, Sphere, MouthDark, FVector(R * 0.95f, 0, R * 0.1f), FVector(R * 1.9f, R * 1.35f, R * 0.18f));
	Tongue = Pivot(Head, FVector(R * 1.9f, 0, -R * 0.25f));
	for (const float S : { -1.f, 1.f })
	{
		Part(Tongue, Cyl, Red, FVector(R * 0.45f, S * R * 0.08f, 0), FVector(R * 0.08f, R * 0.08f, R * 0.9f), FRotator(-90.f, S * 12.f, 0.f));
	}
	for (UPrimitiveComponent* P : HeadHitboxes)
	{
		Hitboxes.AddUnique(P);
	}
	UE_LOG(LogSnake, Log, TEXT("%s: %.1f m snake, %d segments, radius %.0f cm, %d outline shells"), *GetName(), LengthCm / 100.f, N, Radius, Outlines.Num());
	if (Kind == EEnemyKind::Anaconda)
	{
		BuildModel();
	}
}

void ASnakeEnemy::BuildModel()
{
	const MeshyModel::FSpawned M = MeshyModel::Spawn(this, GetCapsuleComponent(), TEXT("Anaconda"));
	if (!M.Mesh)
	{
		return; // the primitive snake then
	}
	Model = M.Mesh;
	ModelAnim = M.Anim;
	// Warm, vivid golden-amber tint so the yellow bands gleam against the green meadow instead of washing out pale.
	Model->SetMaterial(0, Tinted(Model->GetMaterial(0), FLinearColor(1.08f, 0.78f, 0.24f)));
	const float Scale = LengthCm / M.Size.Y;
	Model->SetRelativeScale3D(FVector(Scale));
	// The 16 m sinuous body sweeps far outside its straight bind pose: keep bounds generous so it never culls early.
	Model->SetBoundsScale(2.5f);
	const FRotator Yaw(0.f, M.Yaw, 0.f);
	const USkeletalMesh* Mesh = M.Mesh->GetSkeletalMeshAsset();
	for (int32 i = 0;; ++i)
	{
		const FName Bone = i == 0 ? FName(TEXT("Root")) : FName(*FString::Printf(TEXT("B%02d"), i));
		if (Mesh->GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
		{
			break;
		}
		const FVector Bind = Yaw.RotateVector(MeshyModel::BindLocation(Mesh, Bone)) * Scale;
		ChainBones.Add(Bone);
		ChainAlong.Add(-Bind.X); // behind the head tip (actor -X)
		ChainZ = Bind.Z;
	}
	// The primitive body stays as the hitboxes, unseen.
	for (USceneComponent* Seg : Segments)
	{
		Seg->SetVisibility(false, true);
	}
	Head->SetVisibility(false, true);
	// Its head as the model has it: the snout and the skull, laid on the head's bones by PoseModel (the primitive head stays on the ground
	// while this one rears up 1.5 m: no shot at it was a headshot, test Enemy.EveryHead). The primitive's eyes and jaw go.
	while (HeadHitboxes.Num() > 2)
	{
		UPrimitiveComponent* Gone = HeadHitboxes.Pop();
		Hitboxes.Remove(Gone);
		Gone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (USceneComponent* Rough : Gone->GetAttachChildren())
		{
			CastChecked<UPrimitiveComponent>(Rough)->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	const float BaseR = Radius / AnacondaThickness;
	HeadHitboxes[0]->SetRelativeScale3D(FVector(1.64f * BaseR, 1.48f * Radius, 1.18f * Radius) / 100.f); // skull
	HeadHitboxes[1]->SetRelativeScale3D(FVector(1.18f * BaseR, 1.10f * Radius, 0.86f * Radius) / 100.f); // snout

	// Sleek forked crimson tongue at the anaconda's snout, placed in world space by PoseModel().
	if (UStaticMesh* Cyl = Shape(TEXT("Cylinder")))
	{
		if (UMaterialInterface* Red = LakeMaterial(TEXT("MI_Lips")))
		{
			UMaterialInterface* Crimson = Tinted(Red, FLinearColor(1.3f, 0.08f, 0.08f));
			AnacondaTongue = Pivot(GetCapsuleComponent(), FVector::ZeroVector);
			AnacondaTongue->SetUsingAbsoluteLocation(true);
			AnacondaTongue->SetUsingAbsoluteRotation(true);
			const float R = BaseR * 1.15f;
			Part(AnacondaTongue, Cyl, Crimson, FVector(R * 0.35f, 0.f, 0.f), FVector(R * 0.055f, R * 0.055f, R * 0.72f), FRotator(-90.f, 0.f, 0.f));
			for (const float S : { -1.f, 1.f })
			{
				Part(AnacondaTongue, Cyl, Crimson, FVector(R * 0.82f, S * R * 0.11f, 0.f), FVector(R * 0.042f, R * 0.042f, R * 0.42f), FRotator(-90.f, S * 24.f, 0.f));
			}
		}
	}
	UE_LOG(LogSnake, Log, TEXT("%s: anaconda model, %d bones, scale %.2f"), *GetName(), ChainBones.Num(), Scale);
}

FVector ASnakeEnemy::SampleSpineWorld(float AlongCm, float BellyOffsetCm, float ProwlLiftCm, float StrikeLiftCm, const ALakeWorld* Lake) const
{
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Prev = GetActorLocation();
	FVector P = Trail.Num() > 0 ? Trail.Last() : Prev;
	FVector BackDir = -GetActorForwardVector().GetSafeNormal2D();
	float Acc = 0.f;
	for (int32 K = 0; K < Trail.Num(); ++K)
	{
		const float D = FVector::Dist(Prev, Trail[K]);
		if (Acc + D >= AlongCm && D > KINDA_SMALL_NUMBER)
		{
			P = FMath::Lerp(Prev, Trail[K], FMath::Clamp((AlongCm - Acc) / D, 0.f, 1.f));
			BackDir = (Trail[K] - Prev).GetSafeNormal2D();
			break;
		}
		if (D > KINDA_SMALL_NUMBER)
		{
			BackDir = (Trail[K] - Prev).GetSafeNormal2D();
		}
		Acc += D;
		Prev = Trail[K];
	}
	if (BackDir.IsNearlyZero())
	{
		BackDir = -GetActorForwardVector().GetSafeNormal2D();
	}
	const float T = FMath::Clamp(AlongCm / FMath::Max(LengthCm, 1.f), 0.f, 1.f);
	// Superimpose graceful traveling S-waves perpendicular to the spine (skipped while hanging/falling).
	if (!bHung && !bDropped)
	{
		const FVector Side(-BackDir.Y, BackDir.X, 0.f);
		const float WaveScale = Kind == EEnemyKind::Anaconda ? 1.f : 0.45f;
		const float Lat = SnakeMotion::LateralWaveCm(T, LengthCm, SlitherPhase, SlitherActivity) * WaveScale;
		P.X += Side.X * Lat;
		P.Y += Side.Y * Lat;
	}
	// Hug the terrain contour along the full body, then lift the prowling/striking neck cleanly above it.
	const float Lift = (!bHung && !bDropped)
		? SnakeMotion::NeckLiftCm(T, ProwlLiftCm, StrikeLiftCm, SlitherPhase * 0.5f)
		: 0.f;
	if (!bHung && !bDropped && Lake)
	{
		const float GroundZ = FMath::Max(Lake->GetGroundZ(FVector2D(P)), Lake->GetWaterZ());
		P.Z = GroundZ + BellyOffsetCm + Lift;
	}
	else
	{
		P.Z = P.Z - Half + BellyOffsetCm + Lift;
	}
	return P;
}

void ASnakeEnemy::PoseModel()
{
	if (!Model || !ModelAnim || ChainBones.Num() < 2 || !Head)
	{
		return;
	}
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const float P = Brain.Progress();
	const bool bAlive = !IsDead();
	const float BaseR = Radius / AnacondaThickness;
	// Prowling head glides ~44 cm above the grass; coiling rears the front ~4.5 m up to ~175 cm in an S-arch.
	const float ProwlLift = bAlive && !bHung && !bDropped ? FMath::Min(Radius * 0.9f, 46.f) : 0.f;
	float StrikeLift = 0.f;
	float HeadBack = 0.f;
	if (bAlive)
	{
		switch (Brain.State)
		{
		case FSnakeBrain::EState::Coil:
			StrikeLift = SnakeLocal::SnakeEase(P) * 165.f;
			HeadBack = SnakeLocal::SnakeEase(P) * BaseR * 1.4f;
			break;
		case FSnakeBrain::EState::Lunge:
			StrikeLift = FMath::Lerp(165.f, 55.f, P);
			HeadBack = FMath::Lerp(BaseR * 1.4f, -BaseR * 0.8f, P);
			break;
		case FSnakeBrain::EState::Recover:
			StrikeLift = (1.f - SnakeLocal::SnakeEase(P)) * 55.f;
			break;
		default:
			break;
		}
	}
	// Sample every bone's world position along the serpentine, ground-hugging spine, then convert to actor space.
	const FTransform& Actor = GetActorTransform();
	const FVector Fwd2D = GetActorForwardVector().GetSafeNormal2D();
	const float NoseAhead = BaseR * 1.4f - HeadBack;
	TArray<FVector, TInlineAllocator<40>> PointsActor;
	PointsActor.Reserve(ChainBones.Num());
	FVector NoseWorld = FVector::ZeroVector;
	FVector NeckWorld = FVector::ZeroVector;
	for (int32 i = 0; i < ChainBones.Num(); ++i)
	{
		const float Along = ChainAlong[i];
		FVector W;
		if (Along <= NoseAhead && NoseAhead > KINDA_SMALL_NUMBER)
		{
			// Ahead of the capsule centre: project forward along the head's aim so the head stays level and locked on prey.
			const FVector Base = SampleSpineWorld(0.f, ChainZ, ProwlLift, StrikeLift, Lake);
			W = Base + Fwd2D * (NoseAhead - Along);
		}
		else
		{
			W = SampleSpineWorld(FMath::Max(0.f, Along - NoseAhead), ChainZ, ProwlLift, StrikeLift, Lake);
		}
		if (i == 0)
		{
			NoseWorld = W;
		}
		else if (i == 1)
		{
			NeckWorld = W;
		}
		PointsActor.Add(Actor.InverseTransformPositionNoScale(W));
	}
	Model->SetRelativeLocation(PointsActor[0] - FVector(0.f, 0.f, ChainZ));

	// Solve twist-free, up-stabilized bone rotations (never flips on U-turns; rolls smoothly onto its side when dead).
	const float DeathRoll = IsDead()
		? SnakeLocal::SnakeEase((GetWorld()->GetTimeSeconds() - DeathTime) / 0.7f)
		: 0.f;
	TArray<FQuat> Deltas;
	SnakeMotion::SolveBoneRotations(PointsActor, Deltas, DeathRoll);
	ModelAnim->BeginPose();
	for (int32 i = 0; i < ChainBones.Num(); ++i)
	{
		ModelAnim->SetRotation(ChainBones[i], Deltas[i]);
	}

	// The hitboxes on the same line.
	auto LayOn = [&](USceneComponent* Part, float FromTip)
	{
		int32 i = 1;
		while (i < ChainAlong.Num() - 1 && ChainAlong[i] < FromTip)
		{
			++i;
		}
		const float T = FMath::Clamp((FromTip - ChainAlong[i - 1]) / FMath::Max(ChainAlong[i] - ChainAlong[i - 1], 1.f), 0.f, 1.f);
		const FVector Forward = (PointsActor[i - 1] - PointsActor[i]).GetSafeNormal();
		Part->SetWorldLocationAndRotation(Actor.TransformPositionNoScale(FMath::Lerp(PointsActor[i - 1], PointsActor[i], T)),
			Actor.TransformVectorNoScale(Forward.IsNearlyZero() ? FVector::ForwardVector : Forward).Rotation());
	};
	if (HeadHitboxes.Num() >= 2)
	{
		LayOn(HeadHitboxes[0], BaseR * 1.21f);
		LayOn(HeadHitboxes[1], BaseR * 0.43f);
	}
	for (int32 i = 0; i < Segments.Num(); ++i)
	{
		// Start segments behind the skull (Radius * 2.1 accounts for the thicker segment sphere's forward reach).
		LayOn(Segments[i], FMath::Min(Radius * 2.1f + i * Spacing, LengthCm));
	}

	// Position and flick the forked crimson tongue emerging right from the mouth.
	if (AnacondaTongue)
	{
		const FVector HeadFwd = (NoseWorld - NeckWorld).GetSafeNormal();
		const FVector Snout = NoseWorld - HeadFwd * (BaseR * 0.18f) - FVector(0.f, 0.f, ChainZ * 0.32f);
		const bool bStrike = Brain.State == FSnakeBrain::EState::Coil || Brain.State == FSnakeBrain::EState::Lunge;
		const float Period = bStrike ? 0.65f : 1.7f;
		const float Active = bStrike ? 0.45f : 0.6f;
		const float Flick = bAlive ? FMath::Max(0.f, FMath::Sin(TongueTime * 14.f)) * (FMath::Fmod(TongueTime, Period) < Active ? 1.f : 0.f) : 0.f;
		const float Wig = FMath::Sin(TongueTime * 36.f) * 14.f;
		AnacondaTongue->SetVisibility(Flick > 0.08f, true);
		AnacondaTongue->SetWorldLocationAndRotation(Snout, HeadFwd.Rotation() + FRotator(Wig, 0.f, 0.f));
		AnacondaTongue->SetWorldScale3D(FVector(FMath::Max(0.05f, Flick), 1.f, 1.f));
	}
}

void ASnakeEnemy::RecordTrail()
{
	const FVector P = GetActorLocation();
	if (Trail.Num() == 0 || FVector::Dist(P, Trail[0]) >= SnakeLocal::TrailStep)
	{
		Trail.Insert(P, 0);
	}
	// Forget what lies beyond the tail.
	float Len = 0.f;
	for (int32 i = 1; i < Trail.Num(); ++i)
	{
		Len += FVector::Dist(Trail[i - 1], Trail[i]);
		if (Len > LengthCm + 200.f)
		{
			Trail.SetNum(i + 1);
			break;
		}
	}
}

void ASnakeEnemy::PlaceSegments()
{
	if (Segments.Num() == 0 || !Head)
	{
		return;
	}
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float HeadRise = Head->GetRelativeLocation().Z - (-Half + Radius * 0.75f);
	const bool bAlive = !IsDead();
	const float ProwlLift = (Kind == EEnemyKind::Anaconda && bAlive && !bHung && !bDropped) ? FMath::Min(Radius * 0.9f, 46.f) : 0.f;
	FVector Ahead = Head->GetComponentLocation();
	for (int32 i = 0; i < Segments.Num(); ++i)
	{
		const float Want = Radius * 0.9f + i * Spacing;
		const float R = Radius * SnakeLocal::Profile((i + 0.5f) / Segments.Num());
		const float ExtraLift = Kind == EEnemyKind::Anaconda ? FMath::Max(HeadRise, 0.f) : HeadRise * FMath::Max(0.f, 1.f - i / 4.f);
		FVector P = SampleSpineWorld(Want, R * 0.9f, ProwlLift, ExtraLift, Lake);
		const FVector Dir = (Ahead - P).GetSafeNormal();
		Segments[i]->SetWorldLocationAndRotation(P, FRotationMatrix::MakeFromX(Dir.IsNearlyZero() ? GetActorForwardVector() : Dir).Rotator());
		Ahead = P;
	}
	PoseModel();
}

void ASnakeEnemy::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this); // the sun's real shadows: creatures and allies only
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		SlitherActivity = FMath::FInterpTo(SlitherActivity, 0.f, DeltaSeconds, 3.f);
		Animate(DeltaSeconds);
		if (bHung)
		{
			// Killed in the air: the body lies out straight behind the head as it drops.
			LayTrail(-GetActorForwardVector().GetSafeNormal2D());
		}
		PlaceSegments();
		return;
	}
	if (IsCarried())
	{
		// Held by the head under a flyer, the body hanging straight down.
		bHung = true;
		LayTrail(FVector::DownVector);
		Animate(DeltaSeconds);
		PlaceSegments();
		return;
	}
	if (bDropped)
	{
		if (!GetCharacterMovement()->IsMovingOnGround() && !IsWading())
		{
			LayTrail(FVector::UpVector); // falling head first, the tail above
			Animate(DeltaSeconds);
			PlaceSegments();
			return;
		}
		// Landed: stretched out behind the head, then off it goes.
		bDropped = false;
		bHung = false;
		LayTrail(-GetActorForwardVector().GetSafeNormal2D());
	}
	UpdateSense(DeltaSeconds, Radius * 1.5f);
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (IsEntering())
	{
		bInFog = true;
		FogEdgeTime = 0.f;
	}
	else if (bInFog)
	{
		FogEdgeTime += DeltaSeconds;
		const FVector At = Lake ? (GetActorLocation() - Lake->GetActorLocation()) / 100.f : FVector::ZeroVector;
		bInFog = Lake && FogEdgeTime < AEnemyCreature::ClearOfFogSeconds
			&& Lake->GetTerrain().DistanceInsideBoundary(At.X, At.Y) < AEnemyCreature::ClearOfFogMetres;
	}
	FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
	const FEnemySense In = SensePlayer();
	const FSnakeBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Kind == EEnemyKind::Anaconda && !bInFog && In.bPlayerAlive
		&& AnacondaRoar.Tick(DeltaSeconds, In.bLineOfSight, Health / FMath::Max(MaxHealth, 1.f), FMath::FRand()))
	{
		HissTimer = FMath::Max(HissTimer, 4.5f);
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayAnacondaRoar(GetAimPoint(), 1.6f);
		}
	}
	HissTimer -= DeltaSeconds;
	const bool bRearing = Brain.State == FSnakeBrain::EState::Coil && LastState != FSnakeBrain::EState::Coil;
	const bool bNear = In.bPlayerAlive && In.DistanceToPlayer < 2500.f && HissTimer <= 0.f;
	if (bRearing || bNear)
	{
		HissTimer = FMath::FRandRange(4.f, 7.f);
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayHiss(GetAimPoint());
		}
	}
	LastState = Brain.State;
	if (Brain.State == FSnakeBrain::EState::Lunge)
	{
		// The whole body surges forward at the player (the segments follow the head's path).
		Move->MaxWalkSpeed = Brain.LungeRange() / Brain.LungeTime * 0.7f;
		if (const APawn* Player = GetTarget())
		{
			AddMovementInput((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 1.f);
		}
	}
	else if (Out.bMove)
	{
		Move->MaxWalkSpeed = Brain.Speed();
		WeaveTime += DeltaSeconds;
		// Anaconda glides with a broad, smooth predator sway (the lush S-curves travel down its 36-bone spine);
		// the smaller primitive forest snakes keep their tighter weave.
		const float Sway = Kind == EEnemyKind::Anaconda
			? FMath::Sin(WeaveTime * 2.2f) * 14.f
			: FMath::Sin(WeaveTime * 6.f) * 35.f;
		WalkToWaypoint(DeltaSeconds, 1.5f, Sway);
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 6.f);
	}
	if (Out.bBiteHit && PlayerInFront(0.3f))
	{
		HurtPlayer(Kind == EEnemyKind::Anaconda ? AnacondaBiteDamage : Brain.BiteDamage());
	}
	// Advance traveling S-wave phase from actual forward travel + a gentle living idle drift so it never freezes.
	const FVector CurPos = GetActorLocation();
	const float TravelCm = bHasLastHeadPos ? FVector::Dist2D(CurPos, LastHeadPos) : 0.f;
	LastHeadPos = CurPos;
	bHasLastHeadPos = true;
	const float WaveLenCm = FMath::Max(LengthCm * 0.38f, 150.f);
	const float PhaseFromMove = (TravelCm / WaveLenCm) * UE_TWO_PI;
	const float LivingDrift = (Out.bMove ? 0.6f : 1.4f) * DeltaSeconds;
	SlitherPhase += PhaseFromMove + LivingDrift;
	const float TargetActivity = Out.bMove ? 1.f : (Brain.State == FSnakeBrain::EState::Coil ? 0.72f : 0.6f);
	SlitherActivity = FMath::FInterpTo(SlitherActivity, TargetActivity, DeltaSeconds, 3.f);

	RecordTrail();
	Animate(DeltaSeconds);
	PlaceSegments();
}

void ASnakeEnemy::OnHurt(float Amount)
{
	FlinchTime = 0.1f;
}

void ASnakeEnemy::Animate(float DeltaSeconds)
{
	if (!Head)
	{
		return;
	}
	const float R = Radius;
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	float Rise = 0.f, Pitch = 0.f, Back = 0.f, JawOpen = 0.f;
	const float P = Brain.Progress();
	if (IsDead())
	{
		const float A = SnakeLocal::SnakeEase((GetWorld()->GetTimeSeconds() - DeathTime) / 0.6f);
		Head->SetRelativeLocation(FVector(0, 0, -Half + R * 0.75f - A * R * 0.3f));
		Head->SetRelativeRotation(FRotator(0.f, 0.f, A * 80.f)); // rolls onto its side
		Jaw->SetRelativeRotation(FRotator(-25.f, 0.f, 0.f));
		return;
	}
	switch (Brain.State)
	{
	case FSnakeBrain::EState::Coil:
		// Rear up, pull the head back, open the mouth.
		Rise = SnakeLocal::SnakeEase(P) * R * 2.2f;
		Pitch = SnakeLocal::SnakeEase(P) * 20.f;
		Back = SnakeLocal::SnakeEase(P) * R * 0.8f;
		JawOpen = SnakeLocal::SnakeEase(P) * 35.f;
		break;
	case FSnakeBrain::EState::Lunge:
		Rise = (1.f - P) * R * 2.2f;
		Pitch = FMath::Lerp(20.f, -10.f, P);
		Back = (1.f - P) * R * 0.8f;
		JawOpen = 55.f;
		break;
	case FSnakeBrain::EState::Recover:
		JawOpen = (1.f - P) * 40.f;
		break;
	default:
		break;
	}
	Head->SetRelativeLocation(FVector(-Back, 0, -Half + R * 0.75f + Rise));
	Head->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
	Jaw->SetRelativeRotation(FRotator(-JawOpen, 0.f, 0.f));
	// Tongue flicks out and back every second or so.
	TongueTime += DeltaSeconds;
	const float Flick = FMath::Max(0.f, FMath::Sin(TongueTime * 9.f)) * (FMath::Fmod(TongueTime, 1.6f) < 0.7f ? 1.f : 0.f);
	Tongue->SetRelativeScale3D(FVector(FMath::Max(0.05f, Flick), 1.f, 1.f));
}
