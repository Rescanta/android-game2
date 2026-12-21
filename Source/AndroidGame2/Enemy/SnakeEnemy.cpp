#include "Enemy/SnakeEnemy.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/MeshyModel.h"
#include "World/CinematicShadows.h"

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
	Move->MaxWalkSpeed = FSnakeBrain::Speed;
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
	MaxHealth = Health = HealthForLength(LengthCm);
	// The capsule is the head: a ball as thick as the body, resting on the ground.
	GetCapsuleComponent()->SetCapsuleSize(Radius * 1.1f, Radius * 1.1f, false);
}

void ASnakeEnemy::MakeAnaconda(float Metres)
{
	Kind = EEnemyKind::Anaconda;
	// Not held to the forest snakes' 4-9 m: the anaconda is far longer (AnacondaMetres).
	LengthCm = FMath::Max(Metres, 1.f) * 100.f;
	Brain.LengthCm = LengthCm;
	MaxHealth = Health = HealthForLength(LengthCm);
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
	return Head ? Head->GetComponentLocation() : GetActorLocation();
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
		Part(Head, Sphere, EyeYellow, FVector(R * 0.85f, S * R * 0.78f, R * 0.42f), FVector(R * 0.55f));
		Part(Head, Sphere, Pupil, FVector(R * 0.92f, S * R * 1.02f, R * 0.42f), FVector(R * 0.12f, R * 0.1f, R * 0.42f));
		Part(Head, Sphere, Band, FVector(R * 0.75f, S * R * 0.7f, R * 0.68f), FVector(R * 0.8f, R * 0.35f, R * 0.2f)); // brow scale
		Part(Head, Cone, Teeth, FVector(R * 1.6f, S * R * 0.38f, -R * 0.42f), FVector(R * 0.2f, R * 0.2f, R * 0.6f), FRotator(180.f, 0.f, 0.f));
	}
	Jaw = Pivot(Head, FVector(R * 0.1f, 0, -R * 0.3f));
	Part(Jaw, Sphere, Dark, FVector(R * 0.95f, 0, -R * 0.12f), FVector(R * 2.1f, R * 1.55f, R * 0.5f));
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
	// Its sunlit cream sides washed out white in the grass: a warm gold tint keeps it a golden anaconda.
	Model->SetMaterial(0, Tinted(Model->GetMaterial(0), FLinearColor(0.95f, 0.72f, 0.32f)));
	const float Scale = LengthCm / M.Size.Y;
	Model->SetRelativeScale3D(FVector(Scale));
	// The body bends far from its straight bind pose: bounds from the posed bones, kept generous.
	Model->SetBoundsScale(1.5f);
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
	UE_LOG(LogSnake, Log, TEXT("%s: anaconda model, %d bones, scale %.2f"), *GetName(), ChainBones.Num(), Scale);
}

void ASnakeEnemy::PoseModel()
{
	if (!Model || !ModelAnim || ChainBones.Num() < 2 || !Head)
	{
		return;
	}
	// The path of the body's centre line: the head tip, the back of the head, then where the head has been (on the
	// ground at bone height; the neck rises with a reared head).
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float HeadRise = Head->GetRelativeLocation().Z - (-Half + Radius * 0.75f);
	const FVector HeadBase = Head->GetComponentLocation() + FVector(0, 0, ChainZ - Radius * 0.75f);
	TArray<FVector, TInlineAllocator<160>> Path;
	Path.Add(HeadBase + Head->GetForwardVector() * Radius * 1.6f);
	Path.Add(HeadBase);
	float Dist = 0.f;
	FVector Prev = GetActorLocation();
	for (const FVector& T : Trail)
	{
		Dist += FVector::Dist(Prev, T);
		Prev = T;
		const float Lift = HeadRise * FMath::Max(0.f, 1.f - Dist / (4.f * Spacing + Radius));
		Path.Add(FVector(T.X, T.Y, T.Z - Half + ChainZ + Lift));
	}
	// Each bone at its distance behind the head tip.
	TArray<FVector, TInlineAllocator<32>> Points;
	int32 K = 1;
	float Acc = 0.f;
	for (const float Along : ChainAlong)
	{
		FVector P = Path.Last();
		while (K < Path.Num())
		{
			const float D = FVector::Dist(Path[K - 1], Path[K]);
			if (Acc + D >= Along && D > KINDA_SMALL_NUMBER)
			{
				P = FMath::Lerp(Path[K - 1], Path[K], FMath::Clamp((Along - Acc) / D, 0.f, 1.f));
				break;
			}
			Acc += D;
			++K;
		}
		Points.Add(P);
	}
	// The model's origin sits under the head bone; each bone turns its part of the body from the straight bind pose
	// (pointing back, actor -X) to the direction of the next bone, relative to the turn of the one before.
	const FTransform& Actor = GetActorTransform();
	Model->SetRelativeLocation(Actor.InverseTransformPositionNoScale(Points[0]) - FVector(0, 0, ChainZ));
	ModelAnim->BeginPose();
	FQuat Before = FQuat::Identity;
	FVector LastDir = -FVector::ForwardVector;
	for (int32 i = 0; i < ChainBones.Num(); ++i)
	{
		FVector Dir = i + 1 < Points.Num() ? Actor.InverseTransformVectorNoScale(Points[i + 1] - Points[i]).GetSafeNormal() : LastDir;
		if (Dir.IsNearlyZero())
		{
			Dir = LastDir;
		}
		LastDir = Dir;
		const FQuat Want = FQuat::FindBetweenNormals(-FVector::ForwardVector, Dir);
		ModelAnim->SetRotation(ChainBones[i], Before.Inverse() * Want);
		Before = Want;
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
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float HeadRise = Head->GetRelativeLocation().Z - (-Half + Radius * 0.75f);
	FVector Prev = GetActorLocation();
	FVector Ahead = Head->GetComponentLocation();
	float Acc = 0.f;
	int32 K = 0;
	for (int32 i = 0; i < Segments.Num(); ++i)
	{
		const float Want = Radius * 0.9f + i * Spacing;
		FVector P = Trail.Num() > 0 ? Trail.Last() : Prev;
		while (K < Trail.Num())
		{
			const float D = FVector::Dist(Prev, Trail[K]);
			if (Acc + D >= Want && D > KINDA_SMALL_NUMBER)
			{
				P = FMath::Lerp(Prev, Trail[K], (Want - Acc) / D);
				break;
			}
			Acc += D;
			Prev = Trail[K];
			++K;
		}
		const float R = Radius * SnakeLocal::Profile((i + 0.5f) / Segments.Num());
		// Rest on the ground (the trail is the head capsule's centre); the neck lifts with a raised head.
		P.Z += -Half + R * 0.9f + HeadRise * FMath::Max(0.f, 1.f - i / 4.f);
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
		Animate(DeltaSeconds);
		if (bHung)
		{
			// Killed in the air: the body lies out straight behind the head as it drops.
			LayTrail(-GetActorForwardVector().GetSafeNormal2D());
			PlaceSegments();
		}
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
		if (!GetCharacterMovement()->IsMovingOnGround())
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
	FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
	const FEnemySense In = SensePlayer();
	const FSnakeBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	UCharacterMovementComponent* Move = GetCharacterMovement();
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
		// Weave from side to side: the trail (and so the body) forms S-curves.
		Move->MaxWalkSpeed = FSnakeBrain::Speed;
		WeaveTime += DeltaSeconds;
		WalkToWaypoint(DeltaSeconds, 1.5f, FMath::Sin(WeaveTime * 6.f) * 35.f);
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 6.f);
	}
	if (Out.bBiteHit && PlayerInFront(0.3f))
	{
		HurtPlayer(Kind == EEnemyKind::Anaconda ? AnacondaBiteDamage : Brain.BiteDamage());
	}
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
