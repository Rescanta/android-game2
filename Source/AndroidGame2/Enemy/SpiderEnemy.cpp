#include "Enemy/SpiderEnemy.h"

#include "Game/GrandSurvivalRules.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/CinematicShadows.h"

ASpiderEnemy::ASpiderEnemy()
{
	Kind = EEnemyKind::Spider;
	MaxHealth = Health = SpiderRules::BaseHealth;
	GetCapsuleComponent()->InitCapsuleSize(62.f, 44.f);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = SpiderRules::RunSpeedCmS;
	Move->MaxAcceleration = 2600.f;
	Move->RotationRate = FRotator(0.f, 460.f, 0.f);
	Move->bOrientRotationToMovement = false;
	Move->MaxStepHeight = 42.f;
}

void ASpiderEnemy::BeginPlay()
{
	Super::BeginPlay();
	BuildBody();
}

void ASpiderEnemy::BuildBody()
{
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
	UStaticMesh* Cone = Shape(TEXT("Cone"));
	if (!Sphere || !Cyl || !Cone)
	{
		return;
	}

	UMaterialInterface* BaseSkin = LakeMaterial(TEXT("MI_Skin"));
	UMaterialInterface* BlackFur = Tinted(BaseSkin, FLinearColor(0.025f, 0.025f, 0.03f));
	UMaterialInterface* DarkCharcoal = Tinted(BaseSkin, FLinearColor(0.05f, 0.048f, 0.055f));
	UMaterialInterface* JointTint = Tinted(BaseSkin, FLinearColor(0.08f, 0.065f, 0.06f));
	UMaterialInterface* EyeGloss = nullptr;
	if (UMaterialInterface* Emissive = LakeMaterial(TEXT("M_Emissive")))
	{
		UMaterialInstanceDynamic* E = UMaterialInstanceDynamic::Create(Emissive, this);
		E->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.35f, 0.22f, 0.12f, 1.f));
		EyeGloss = E;
	}

	// Body sits low to the ground inside the capsule.
	BodyRoot = Pivot(GetRootComponent(), FVector(0.f, 0.f, -14.f));

	// Cephalothorax (front body dome) — hitbox (also head hitbox for headshots!)
	UStaticMeshComponent* Cephalo = Part(BodyRoot, Sphere, BlackFur, FVector(16.f, 0.f, 4.f), FVector(56.f, 52.f, 34.f), FRotator::ZeroRotator, true);
	HeadDepthCm = 70.f; // (its legs stand in front of the head on both sides)
	if (Cephalo)
	{
		HeadHitboxes.Add(Cephalo);
	}

	// Bulbous furry abdomen behind cephalothorax + 2 tiny rear spinnerets
	Abdomen = Pivot(BodyRoot, FVector(-14.f, 0.f, 6.f));
	Part(Abdomen, Sphere, BlackFur, FVector(-34.f, 0.f, 6.f), FVector(78.f, 66.f, 54.f), FRotator(8.f, 0.f, 0.f), true);
	for (const float Sy : { -8.f, 8.f })
	{
		Part(Abdomen, Cone, DarkCharcoal, FVector(-72.f, Sy, 16.f), FVector(6.f, 6.f, 16.f), FRotator(-72.f, Sy > 0.f ? 14.f : -14.f, 0.f));
	}

	// 2 chunky front chelicerae (fang bases) + curved black fangs
	for (const float Sy : { -10.f, 10.f })
	{
		HeadHitboxes.Add(Part(BodyRoot, Sphere, DarkCharcoal, FVector(43.f, Sy, -4.f), FVector(20.f, 15.f, 22.f), FRotator(-18.f, 0.f, 0.f), true));
		HeadHitboxes.Add(Part(BodyRoot, Cone, JointTint, FVector(49.f, Sy * 0.7f, -16.f), FVector(5.f, 5.f, 14.f), FRotator(165.f, 0.f, 0.f), true));
	}

	// 2 front pedipalps (short feeler legs right beside the fangs)
	for (const float Sy : { -1.f, 1.f })
	{
		Part(BodyRoot, Cyl, BlackFur, FVector(46.f, Sy * 21.f, -4.f), FVector(11.f, 11.f, 36.f), FRotator(-58.f, Sy * 22.f, 0.f));
		Part(BodyRoot, Cyl, DarkCharcoal, FVector(62.f, Sy * 26.f, -20.f), FVector(9.f, 9.f, 32.f), FRotator(-15.f, Sy * 12.f, 0.f));
	}

	// Cluster of 6 tiny glossy tarantula eyes on the front ridge
	const FVector EyeOffsets[] = {
		{ 40.f, -6.5f, 15.f }, { 41.f, -2.2f, 16.f }, { 41.f, 2.2f, 16.f }, { 40.f, 6.5f, 15.f },
		{ 37.f, -4.5f, 18.f }, { 37.f, 4.5f, 18.f },
	};
	for (const FVector& E : EyeOffsets)
	{
		HeadHitboxes.Add(Part(BodyRoot, Sphere, EyeGloss ? EyeGloss : DarkCharcoal, E, FVector(4.f, 4.f, 4.f), FRotator::ZeroRotator, true));
	}

	// 8 thick articulated tarantula legs (4 left, 4 right), fanning out like the reference image.
	const float LegYaw[4] = { 54.f, 22.f, -14.f, -52.f };
	const float LegLen[4] = { 1.05f, 1.12f, 1.08f, 1.0f };
	const float AttachX[4] = { 28.f, 18.f, 8.f, -2.f };
	LegHips.Reset();
	LegKnees.Reset();
	for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
	{
		const float Side = SideIdx == 0 ? -1.f : 1.f;
		for (int32 i = 0; i < 4; ++i)
		{
			const float YawDeg = Side * (90.f - LegYaw[i]);
			USceneComponent* Hip = Pivot(BodyRoot, FVector(AttachX[i], Side * 22.f, 2.f), FRotator(0.f, YawDeg, 0.f));
			LegHips.Add(Hip);
			const float L = LegLen[i];
			// Femur: arches upward and outward (+X in Hip space)
			Part(Hip, Cyl, BlackFur, FVector(22.f * L, 0.f, 16.f * L), FVector(13.f, 13.f, 54.f * L), FRotator(-54.f, 0.f, 0.f), true);
			Part(Hip, Sphere, JointTint, FVector(43.f * L, 0.f, 32.f * L), FVector(13.5f, 13.5f, 13.5f));
			// Knee pivot -> tibia + tarsus reaching down to the ground
			USceneComponent* Knee = Pivot(Hip, FVector(43.f * L, 0.f, 32.f * L));
			LegKnees.Add(Knee);
			Part(Knee, Cyl, DarkCharcoal, FVector(20.f * L, 0.f, -18.f * L), FVector(11.f, 11.f, 54.f * L), FRotator(48.f, 0.f, 0.f));
			Part(Knee, Cyl, BlackFur, FVector(42.f * L, 0.f, -46.f * L), FVector(8.5f, 8.5f, 36.f * L), FRotator(22.f, 0.f, 0.f));
		}
	}

	CinematicShadows::Mark(this);
}

void ASpiderEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		Animate(DeltaSeconds);
		return;
	}
	if (IsFleeing())
	{
		if (IsHidingInHut())
		{
			const FVector To = HutHideTarget - GetActorLocation();
			if (To.Size2D() > 60.f)
			{
				const FVector Dir = To.GetSafeNormal2D();
				AddMovementInput(Dir, 1.f);
				SetActorRotation(FMath::RInterpTo(GetActorRotation(), Dir.Rotation(), DeltaSeconds, 6.f));
			}
		}
		else
		{
			FVector Away = (GetActorLocation() - FleeOrigin).GetSafeNormal2D();
			if (Away.IsNearlyZero())
			{
				Away = FVector::ForwardVector;
			}
			AddMovementInput(Away, 1.f);
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), Away.Rotation(), DeltaSeconds, 7.f));
		}
		Animate(DeltaSeconds);
		return;
	}

	FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
	BiteCooldown = FMath::Max(0.f, BiteCooldown - DeltaSeconds);
	LungeAnim = FMath::Max(0.f, LungeAnim - DeltaSeconds * 3.f);

	UpdateSense(DeltaSeconds, 25.f, false);
	const FEnemySense In = SensePlayer();
	if (In.bPlayerAlive)
	{
		// (close, but on the other side of a wall or a floor: on it goes)
		if (In.DistanceToPlayer > SpiderRules::BiteReachCm * 0.85f || !In.bLineOfSight)
		{
			RouteThroughLakeCastle();
			WalkToWaypoint(DeltaSeconds);
		}
		TurnTowardsPlayer(DeltaSeconds, 10.f);
		if (In.DistanceToPlayer <= SpiderRules::BiteReachCm && BiteCooldown <= 0.f && PlayerInFront(0.2f))
		{
			BiteCooldown = SpiderRules::BiteCooldownS;
			LungeAnim = 1.f;
			HurtPlayer(GetGrandFoe() == GrandSurvival::EFoe::Spider ? GrandSurvival::SpiderBite : SpiderRules::BiteDamage);
		}
	}
	Animate(DeltaSeconds);
}

void ASpiderEnemy::Animate(float DeltaSeconds)
{
	if (!BodyRoot)
	{
		return;
	}
	if (IsDead())
	{
		// Classic dead spider: flip onto back and curl legs inward.
		const float T = FMath::Clamp(float(GetWorld()->GetTimeSeconds() - DeathTime) / 0.45f, 0.f, 1.f);
		BodyRoot->SetRelativeRotation(FRotator(0.f, 0.f, T * 180.f));
		BodyRoot->SetRelativeLocation(FVector(0.f, 0.f, -14.f + T * 18.f));
		for (int32 i = 0; i < LegKnees.Num(); ++i)
		{
			LegKnees[i]->SetRelativeRotation(FRotator(-T * 68.f, 0.f, 0.f));
		}
		return;
	}

	const float Speed = GetVelocity().Size2D();
	StridePhase += (Speed * 0.028f + 1.2f) * DeltaSeconds;
	const float MoveAmp = FMath::Clamp(Speed / 300.f, 0.f, 1.f);
	const float LungePitch = FMath::Sin(LungeAnim * UE_PI) * 16.f;
	BodyRoot->SetRelativeLocation(FVector(FMath::Sin(LungeAnim * UE_PI) * 18.f, 0.f, -14.f + FMath::Sin(StridePhase * 2.f) * 3.f * MoveAmp));
	BodyRoot->SetRelativeRotation(FRotator(LungePitch, 0.f, FMath::Sin(StridePhase) * 3.5f * MoveAmp));

	// Alternating wave gait across all 8 legs
	const float LegYaw[4] = { 54.f, 22.f, -14.f, -52.f };
	for (int32 i = 0; i < LegHips.Num() && i < 8; ++i)
	{
		const int32 SideIdx = i / 4;
		const int32 LegIdx = i % 4;
		const float Side = SideIdx == 0 ? -1.f : 1.f;
		const float Phase = StridePhase + (LegIdx * 1.4f) + (SideIdx * UE_PI);
		const float Swing = FMath::Sin(Phase) * 20.f * MoveAmp;
		const float Lift = FMath::Max(0.f, FMath::Cos(Phase)) * 22.f * MoveAmp;
		LegHips[i]->SetRelativeRotation(FRotator(Lift, Side * (90.f - LegYaw[LegIdx]) + Swing, 0.f));
		if (LegKnees.IsValidIndex(i))
		{
			LegKnees[i]->SetRelativeRotation(FRotator(-Lift * 0.6f, 0.f, 0.f));
		}
	}
}
