#include "Enemy/CrocodileEnemy.h"

#include "Audio/GameAudio.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/FPSCharacter.h"
#include "World/CinematicShadows.h"
#include "World/Crocodile.h"
#include "World/LakeWorld.h"

namespace CrocodileEnemyLocal
{
	constexpr float Scale = 1.35f;     // ~5.5 m from the snout to the tip of the tail
	constexpr float HalfHeight = 55.f;
	constexpr float BackZ = 40.f;      // middle of the body over the ground (before Scale)
	constexpr float Afloat = 45.f;     // this deep a dead one lies in the water
}

ACrocodileEnemy::ACrocodileEnemy()
{
	Kind = EEnemyKind::Crocodile;
	MaxHealth = Health = CrocodileRules::LandHealth;
	GetCapsuleComponent()->InitCapsuleSize(50.f, CrocodileEnemyLocal::HalfHeight);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = CrocodileRules::LandSpeedCmS;
	Move->RotationRate = FRotator(0.f, 260.f, 0.f);
	Move->MaxFlySpeed = CrocodileRules::SwimSpeedCmS; // (swimming)
	Move->BrakingDecelerationFlying = 900.f;
	Move->MaxStepHeight = 50.f;
	Move->Mass = 900.f;
}

void ACrocodileEnemy::BeginPlay()
{
	Super::BeginPlay();
	BuildBody();
}

void ACrocodileEnemy::BuildBody()
{
	using namespace CrocodileEnemyLocal;
	const CrocodileModel::FMaterials Mats = CrocodileModel::MakeMaterials(this);
	bool bHead = false;
	auto Add = [&](USceneComponent* Parent, const TCHAR* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& Size, const FRotator& Rot, bool bSolid)
	{
		UStaticMeshComponent* C = Part(Parent, Shape(Mesh), Mat, Loc, Size, Rot, bSolid);
		if (bHead && bSolid)
		{
			HeadHitboxes.Add(C);
		}
	};
	const FRotator None = FRotator::ZeroRotator;
	Body = Pivot(GetCapsuleComponent(), FVector(0, 0, -HalfHeight)); // on the ground
	Body->SetRelativeScale3D(FVector(Scale));
	// Low, broad body with a pale belly and scutes along the back.
	Add(Body, TEXT("Sphere"), Mats.Scales, FVector(-65.f, 0, BackZ), FVector(210.f, 88.f, 56.f), None, true);
	Add(Body, TEXT("Sphere"), Mats.Belly, FVector(-65.f, 0, BackZ - 9.f), FVector(190.f, 80.f, 46.f), None, false);
	for (int32 i = 0; i < 6; ++i)
	{
		for (const float Side : { -1.f, 1.f })
		{
			const float X = -5.f - i * 25.f, Up = 26.f * FMath::Sqrt(1.f - FMath::Square((X + 65.f) / 105.f));
			Add(Body, TEXT("Cone"), Mats.Scales, FVector(X, Side * 12.f, BackZ + Up), FVector(18.f, 12.f, 16.f), None, false);
		}
	}
	// Tail: three tapering pieces, each hanging on the one before.
	USceneComponent* Parent = Body;
	FVector At(-145.f, 0, BackZ);
	const struct { float Length, Width, Height; } Pieces[] = { { 75.f, 46.f, 38.f }, { 70.f, 30.f, 28.f }, { 70.f, 16.f, 20.f } };
	for (const auto& P : Pieces)
	{
		USceneComponent* Joint = Pivot(Parent, At);
		Tail.Add(Joint);
		Add(Joint, TEXT("Sphere"), Mats.Scales, FVector(-P.Length * 0.45f, 0, 0), FVector(P.Length * 1.35f, P.Width, P.Height), None, true);
		for (int32 i = 0; i < 3; ++i)
		{
			Add(Joint, TEXT("Cone"), Mats.Scales, FVector(-P.Length * (0.15f + 0.3f * i), 0, P.Height * 0.42f), FVector(16.f, 6.f, 16.f), None, false);
		}
		Parent = Joint;
		At = FVector(-P.Length * 0.9f, 0, -5.f);
	}
	// Four short legs, spread out to the sides.
	for (const float X : { -10.f, -120.f })
	{
		for (const float Side : { -1.f, 1.f })
		{
			USceneComponent* Hip = Pivot(Body, FVector(X, Side * 34.f, BackZ - 4.f));
			Legs.Add(Hip);
			Add(Hip, TEXT("Sphere"), Mats.Scales, FVector(0, Side * 14.f, -2.f), FVector(32.f, 46.f, 24.f), None, true);
			Add(Hip, TEXT("Cylinder"), Mats.Scales, FVector(2.f, Side * 30.f, -18.f), FVector(17.f, 17.f, 34.f), None, true);
			Add(Hip, TEXT("Sphere"), Mats.Scales, FVector(10.f, Side * 31.f, -32.f), FVector(34.f, 24.f, 9.f), None, false);
			for (int32 Toe = -1; Toe <= 1; ++Toe)
			{
				Add(Hip, TEXT("Cone"), Mats.Teeth, FVector(28.f, Side * 31.f + Toe * 8.f, -32.f), FVector(4.f, 4.f, 10.f), FRotator(-90.f, 0, 0), false);
			}
		}
	}
	Head = Pivot(Body, FVector(45.f, 0, BackZ + 6.f));
	LowerJaw = Pivot(Head, CrocodileModel::JawHinge);
	Add(Head, TEXT("Sphere"), Mats.Scales, FVector(-28.f, 0, -4.f), FVector(80.f, 62.f, 42.f), None, true); // neck
	bHead = true;
	CrocodileModel::BuildHead(Head, LowerJaw, Mats, Add);
}

void ACrocodileEnemy::UpdateSwimming(float DeltaSeconds, const APawn* Victim)
{
	using namespace CrocodileRules;
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	if (!Lake)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Half = CrocodileEnemyLocal::HalfHeight, WaterZ = Lake->GetWaterZ();
	const FVector L = GetActorLocation();
	auto Bed = [&](const FVector& At) { return FMath::Max(Lake->GetGroundZ(FVector2D(At)), WaterZ - FLakeTerrain::LakeFloorDepth * 100.f); };
	const float Depth = WaterZ - Bed(L);
	const bool bInIt = L.Z - Half < WaterZ; // (not on the pier)
	if (!bSwimming && Depth > SwimFromCm && bInIt)
	{
		bSwimming = true;
		Move->SetMovementMode(MOVE_Flying);
	}
	else if (bSwimming && Depth < SwimUntilCm)
	{
		bSwimming = false;
		SwimClimb = 0.f;
		Move->SetMovementMode(MOVE_Falling); // finds its feet on the bank
	}
	if (!bSwimming)
	{
		return;
	}
	// Hidden under water; near its victim up (or down) at them. Never into the bed or the rising bank ahead.
	float WantZ = WaterZ - SwimDepthCm + Half;
	if (Victim && FVector::Dist2D(Victim->GetActorLocation(), L) < RiseWithinCm)
	{
		WantZ = FMath::Min(Victim->GetActorLocation().Z - 30.f, WaterZ);
	}
	WantZ = FMath::Max(WantZ, FMath::Max(Bed(L), Bed(L + GetActorForwardVector() * 80.f)) + Half + 12.f);
	const float Z = FMath::FInterpConstantTo(L.Z, WantZ, DeltaSeconds, 260.f);
	SwimClimb = DeltaSeconds > 0.f ? (Z - L.Z) / DeltaSeconds : 0.f;
	SetActorLocation(FVector(L.X, L.Y, Z), true);
	Move->Velocity.Z = 0.f;
}

FVector ACrocodileEnemy::GetAimPoint() const
{
	return Body ? Body->GetComponentTransform().TransformPosition(FVector(0, 0, CrocodileEnemyLocal::BackZ)) : GetActorLocation();
}

void ACrocodileEnemy::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this);
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		Animate(DeltaSeconds);
		return;
	}
	FlinchTime = 0.f; // far too heavy to be stopped by a shot
	BiteCooldown = FMath::Max(0.f, BiteCooldown - DeltaSeconds);
	SnapAnim = FMath::Max(0.f, SnapAnim - DeltaSeconds * 2.f);
	UpdateSense(DeltaSeconds, 30.f, true); // straight at them, across the lake too
	RouteThroughLakeCastle();
	APawn* Victim = GetTarget();
	UpdateSwimming(DeltaSeconds, Victim);
	const FEnemySense In = SensePlayer();
	if (Victim && In.bPlayerAlive)
	{
		if (In.HorizontalDistance < CrocodileRules::BiteReachCm && In.VerticalDistance < CrocodileRules::BiteHeightCm)
		{
			TurnTowardsPlayer(DeltaSeconds, 6.f);
			if (BiteCooldown <= 0.f && PlayerInFront(0.2f) && HasClearReach(Victim))
			{
				Bite(Victim);
			}
		}
		else
		{
			WalkToWaypoint(DeltaSeconds, 2.f);
		}
	}
	Animate(DeltaSeconds);
}

void ACrocodileEnemy::Bite(APawn* Victim)
{
	BiteCooldown = CrocodileRules::RearmSeconds; // (only matters to an invincible player)
	SnapAnim = 1.f;
	if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Flesh, Victim->GetActorLocation());
	}
	if (AFPSCharacter* Player = Cast<AFPSCharacter>(Victim))
	{
		Player->EatenByCrocodile(this);
	}
	else
	{
		UGameplayStatics::ApplyDamage(Victim, 5000.f, GetController(), this, UDamageType::StaticClass()); // an ally, or (confused) another enemy
	}
}

void ACrocodileEnemy::Animate(float DeltaSeconds)
{
	using namespace CrocodileEnemyLocal;
	if (!Body)
	{
		return;
	}
	if (IsDead())
	{
		// Rolls over onto its back, legs up, jaws open.
		const float T = FMath::SmoothStep(0.f, 1.f, float(GetWorld()->GetTimeSeconds() - DeathTime) / 0.9f);
		Body->SetRelativeRotation(FRotator(Pitch, 0.f, 172.f * T));
		// (Killed in the lake: drifts up to the surface.)
		const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
		const float Up = Lake ? FMath::Max(0.f, Lake->GetWaterZ() - Afloat - (GetActorLocation().Z - HalfHeight)) * T : 0.f;
		Body->SetRelativeLocation(FVector(0, 0, -HalfHeight + Up + FMath::Sin(T * UE_PI) * 25.f + T * BackZ * 1.6f * Scale));
		LowerJaw->SetRelativeRotation(FRotator(-28.f * T, 0.f, 0.f));
		return;
	}
	const float Speed = GetVelocity().Size2D();
	const float Moving = FMath::Clamp(Speed / 300.f, 0.f, 1.f);
	Stride += DeltaSeconds * (Speed / 48.f + 1.f);
	// Its body along the slope of the ground; in the water the way it swims.
	float WantPitch = 0.f;
	if (bSwimming)
	{
		WantPitch = FMath::Clamp(SwimClimb * 0.1f, -20.f, 25.f);
	}
	else if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		const FVector L = GetActorLocation(), F = GetActorForwardVector();
		if (FMath::Abs(L.Z - HalfHeight - Lake->GetGroundZ(FVector2D(L))) < 80.f) // (not on a floor or a stone)
		{
			constexpr float Span = 130.f;
			const float Front = Lake->GetGroundZ(FVector2D(L + F * Span)), Back = Lake->GetGroundZ(FVector2D(L - F * Span));
			WantPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Front - Back, 2.f * Span)), -35.f, 35.f);
		}
	}
	Pitch = FMath::FInterpTo(Pitch, WantPitch, DeltaSeconds, 8.f);
	const float Sway = FMath::Sin(Stride);
	Body->SetRelativeLocation(FVector(0, 0, -HalfHeight + (bSwimming ? 0.f : FMath::Abs(FMath::Cos(Stride)) * 5.f * Moving)));
	Body->SetRelativeRotation(FRotator(Pitch, Sway * 5.f * Moving, Sway * 3.f * Moving));
	Head->SetRelativeRotation(FRotator(4.f + SnapAnim * 14.f, -Sway * 8.f * Moving, 0.f));
	LowerJaw->SetRelativeRotation(FRotator(-(16.f + 14.f * FMath::Abs(FMath::Sin(Stride * 0.6f))) * (1.f - SnapAnim), 0.f, 0.f));
	for (int32 i = 0; i < Tail.Num(); ++i)
	{
		Tail[i]->SetRelativeRotation(FRotator(0.f, FMath::Sin(Stride - 0.9f * (i + 1)) * (5.f + (bSwimming ? 17.f : 11.f) * Moving), 0.f));
	}
	for (int32 i = 0; i < Legs.Num(); ++i)
	{
		if (bSwimming)
		{
			// Laid back along its sides: the tail does the work.
			Legs[i]->SetRelativeRotation(FRotator(0.f, (i % 2 == 0 ? -1.f : 1.f) * 55.f, 0.f));
			continue;
		}
		// Diagonal pairs together, like a trotting lizard.
		const float Phase = Stride + ((i == 0 || i == 3) ? 0.f : UE_PI);
		const float Side = i % 2 == 0 ? -1.f : 1.f;
		Legs[i]->SetRelativeRotation(FRotator(0.f, -Side * FMath::Sin(Phase) * 28.f * Moving, Side * -FMath::Max(0.f, FMath::Cos(Phase)) * 16.f * Moving));
	}
}
