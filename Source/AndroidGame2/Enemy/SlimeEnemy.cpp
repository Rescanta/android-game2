#include "Enemy/SlimeEnemy.h"

#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/MeshyModel.h"
#include "Game/LakeGameMode.h"
#include "World/CinematicShadows.h"
#include "World/LakeWorld.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogSlime, Log, All);

namespace SlimeLocal
{
	/** The model is about 0.6 times as tall as it is wide. */
	constexpr float HeightPerWidth = 0.6f;
	/** How high a hop goes, times the width. */
	constexpr float HopPeakPerWidth = 0.45f;
}

ASlimeEnemy::ASlimeEnemy()
{
	Kind = EEnemyKind::Slime;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxAcceleration = 5000.f;
	Move->BrakingDecelerationWalking = 2600.f; // stops dead between hops
	Move->RotationRate = FRotator(0.f, 360.f, 0.f);
	Move->MaxStepHeight = 30.f;
	SetGeneration(0);
}

void ASlimeEnemy::SetGeneration(int32 InGeneration)
{
	Generation = FMath::Clamp(InGeneration, 0, SlimeRules::MaxGeneration);
	MaxHealth = Health = SlimeRules::Health(Generation);
	const float W = SlimeRules::WidthCm(Generation);
	const float H = W * SlimeLocal::HeightPerWidth;
	GetCapsuleComponent()->SetCapsuleSize(W * 0.3f, H * 0.5f, false);
	GetCharacterMovement()->MaxWalkSpeed = SlimeRules::HopSpeed(Generation);
	// Not all in step: each starts its hops at its own moment.
	HopTime = FMath::FRandRange(0.f, SlimeRules::CycleS);
}

void ASlimeEnemy::BeginPlay()
{
	Super::BeginPlay();
	MaxHealth = Health = SlimeRules::Health(Generation);
	BuildBody();
}

FVector ASlimeEnemy::GetAimPoint() const
{
	return Body ? Body->GetComponentLocation() + FVector(0, 0, SlimeRules::WidthCm(Generation) * SlimeLocal::HeightPerWidth * 0.45f) : GetActorLocation();
}

void ASlimeEnemy::BuildBody()
{
	const float W = SlimeRules::WidthCm(Generation);
	const float H = W * SlimeLocal::HeightPerWidth;
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	Body = Pivot(GetCapsuleComponent(), FVector(0, 0, -Half)); // on the ground, under the middle

	const MeshyModel::FSpawned M = MeshyModel::Spawn(this, Body, TEXT("Slime"));
	Model = M.Mesh;
	ModelAnim = M.Anim;
	ModelScale = W / M.Size.X;
	UMaterialInterface* Fallback = nullptr;
	if (Model)
	{
		Model->SetRelativeScale3D(FVector(ModelScale));
	}
	else
	{
		// No model imported: a plain green blob.
		Fallback = Tinted(LakeMaterial(TEXT("MI_Skin")), FLinearColor(0.25f, 1.1f, 0.2f));
	}
	// Invisible hitboxes (the model has no collision): the blob, and its face (eyes, front top) for headshots.
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMeshComponent* Blob = Part(Body, Sphere, Fallback, FVector(0, 0, H * 0.45f), FVector(W * 0.85f, W * 0.8f, H * 0.9f), FRotator::ZeroRotator, true);
	UStaticMeshComponent* Face = Part(Body, Sphere, Fallback, FVector(W * 0.22f, 0, H * 0.62f), FVector(W * 0.42f, W * 0.55f, H * 0.5f), FRotator::ZeroRotator, true);
	HeadHitboxes.Add(Face);
	if (Model)
	{
		Blob->SetVisibility(false);
		Face->SetVisibility(false);
	}
	UE_LOG(LogSlime, Log, TEXT("%s: %s slime (%.0f cm wide), model %s"), *GetName(), Generation == 0 ? TEXT("big") : TEXT("small"), W, Model ? TEXT("yes") : TEXT("missing"));
}

void ASlimeEnemy::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this);
	Super::Tick(DeltaSeconds);
	if (IsDead() || IsCarried())
	{
		Animate(DeltaSeconds);
		return;
	}
	const float W = SlimeRules::WidthCm(Generation);
	UpdateSense(DeltaSeconds, W * SlimeLocal::HeightPerWidth * 0.6f);
	FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
	const FEnemySense In = SensePlayer();
	const SlimeRules::EPhase Before = SlimeRules::PhaseAt(HopTime);
	HopTime += DeltaSeconds;
	const SlimeRules::EPhase Phase = SlimeRules::PhaseAt(HopTime);
	if (Phase == SlimeRules::EPhase::Squash && Before != SlimeRules::EPhase::Squash)
	{
		bBitThisHop = false;
	}
	const float Reach = W * 0.5f + 110.f;
	if (In.bPlayerAlive && Phase == SlimeRules::EPhase::Air && FlinchTime <= 0.f)
	{
		// Only moves while in the air; right next to the player it hops on the spot (and bites when it lands).
		if (In.DistanceToPlayer > Reach * 0.6f)
		{
			WalkToWaypoint(DeltaSeconds, 1.5f);
		}
	}
	if (In.bPlayerAlive && In.DistanceToPlayer < Reach * 2.f)
	{
		TurnTowardsPlayer(DeltaSeconds, 6.f);
	}
	if (Phase == SlimeRules::EPhase::Land && !bBitThisHop)
	{
		bBitThisHop = true;
		if (In.bPlayerAlive && In.DistanceToPlayer < Reach && PlayerInFront(0.2f))
		{
			HurtPlayer(SlimeRules::BiteDamage(Generation));
		}
	}
	Animate(DeltaSeconds);
}

void ASlimeEnemy::Animate(float DeltaSeconds)
{
	if (!Body)
	{
		return;
	}
	const float W = SlimeRules::WidthCm(Generation);
	const float Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	FVector Scale(1.f);
	float Rise = 0.f;
	if (IsDead())
	{
		// Splat into a puddle (a big one bursts into the small ones and is gone).
		const float T = FMath::Clamp((GetWorld()->GetTimeSeconds() - DeathTime) / (SlimeRules::Splits(Generation) ? 0.18f : 0.4f), 0.f, 1.f);
		const float Flat = FMath::Lerp(1.f, 0.12f, T * T);
		Scale = FVector(FMath::Lerp(1.f, 1.5f, T), FMath::Lerp(1.f, 1.5f, T), Flat);
		if (SlimeRules::Splits(Generation) && T >= 1.f && Model && Model->IsVisible())
		{
			Model->SetVisibility(false);
		}
	}
	else
	{
		const float S = SlimeRules::Stretch(HopTime);
		Scale = FVector(1.f / FMath::Sqrt(S), 1.f / FMath::Sqrt(S), S);
		Rise = SlimeRules::HopHeight(HopTime) * W * SlimeLocal::HopPeakPerWidth;
	}
	Body->SetRelativeLocation(FVector(0, 0, -Half + Rise));
	Body->SetRelativeScale3D(Scale); // (its hitboxes with it: half the shots at the face of a stretched one flew through)
	if (ModelAnim)
	{
		// The top half lags behind: leans back as it springs off, forward as it lands; quivers when hit.
		WobbleTime += DeltaSeconds;
		Quiver = FMath::Max(0.f, Quiver - DeltaSeconds * 2.f);
		const float T = FMath::Fmod(HopTime, SlimeRules::CycleS);
		const float Lean = IsDead() ? 0.f : T < SlimeRules::SquashS ? 0.f : T < SlimeRules::SquashS + SlimeRules::AirS ? -8.f * FMath::Sin(PI * (T - SlimeRules::SquashS) / SlimeRules::AirS) : 10.f * FMath::Sin(PI * (T - SlimeRules::SquashS - SlimeRules::AirS) / SlimeRules::LandS);
		const float Jiggle = Quiver * 9.f * FMath::Sin(WobbleTime * 38.f);
		ModelAnim->BeginPose();
		ModelAnim->SetRotation(TEXT("Top"), FRotator(Lean + Jiggle, 0.f, Jiggle * 0.7f + 2.f * FMath::Sin(WobbleTime * 2.3f)));
	}
}

void ASlimeEnemy::OnDeath()
{
	if (HasAuthority() && SlimeRules::Splits(Generation))
	{
		Split();
	}
}

void ASlimeEnemy::Split()
{
	UWorld* World = GetWorld();
	ALakeGameMode* GM = World ? World->GetAuthGameMode<ALakeGameMode>() : nullptr;
	const ALakeWorld* Lake = ALakeWorld::Find(World);
	const int32 Child = Generation + 1;
	for (int32 i = 0; i < SlimeRules::SplitCount; ++i)
	{
		const FVector2D Dir = SlimeRules::SplitDir(i, GetActorRotation().Yaw);
		FVector At = GetActorLocation() + FVector(Dir, 0.f) * SlimeRules::SplitOffsetCm(Generation);
		const float Ground = Lake ? Lake->GetGroundZ(FVector2D(At)) : At.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FTransform Where(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)), 0.f), At);
		ASlimeEnemy* Small = World->SpawnActorDeferred<ASlimeEnemy>(ASlimeEnemy::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (!Small)
		{
			continue;
		}
		Small->SetGeneration(Child);
		// Not part of a level's count (the level counts the big one); the game mode still tracks them (TEST mode
		// waits for every slime).
		Small->bCountsForLevel = false;
		At.Z = FMath::Max(At.Z, Ground + Small->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 20.f);
		Small->FinishSpawning(FTransform(Where.GetRotation(), At));
		// Bursts out of the dying blob.
		Small->LaunchCharacter(FVector(Dir * 520.f, 480.f), true, true);
		if (GM)
		{
			GM->RegisterEnemy(Small);
		}
	}
	UE_LOG(LogSlime, Log, TEXT("%s split into %d small slimes"), *GetName(), SlimeRules::SplitCount);
}
