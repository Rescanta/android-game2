#include "Enemy/MosquitoEnemy.h"
#include "Game/GameSettings.h"

#include "Audio/GameAudio.h"
#include "Enemy/CreatureAnimInstance.h"
#include "Enemy/MeshyModel.h"
#include "World/CinematicShadows.h"
#include "World/LakeWorld.h"

#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

DEFINE_LOG_CATEGORY_STATIC(LogMosquito, Log, All);

namespace MosquitoLocal
{
	constexpr float CruiseSpeed = 700.f;
	constexpr float DiveSpeed = 1300.f;
}

AMosquitoEnemy::AMosquitoEnemy()
{
	Kind = EEnemyKind::Mosquito;
	MaxHealth = Health = MosquitoRules::Health;
	GetCapsuleComponent()->InitCapsuleSize(40.f, 40.f);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DefaultLandMovementMode = MOVE_Flying;
	Move->bOrientRotationToMovement = false;
	Move->MaxFlySpeed = MosquitoLocal::CruiseSpeed;
	Move->BrakingDecelerationFlying = 1600.f;
	Move->MaxAcceleration = 3000.f;
	Brain.SlashRange = 170.f;
	SetFlyHeight(3.5f);
}

void AMosquitoEnemy::SetFlyHeight(float Metres)
{
	Brain.SetHeight(FMath::Clamp(Metres, MosquitoRules::MinFlyMetres, MosquitoRules::MaxFlyMetres) * 100.f);
	Brain.bClimbsBack = true;
}

void AMosquitoEnemy::BeginPlay()
{
	Super::BeginPlay();
	MaxHealth = Health = MosquitoRules::Health;
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	BuildBody();
}

FVector AMosquitoEnemy::GetAimPoint() const
{
	return Body ? Body->GetComponentLocation() : GetActorLocation();
}

void AMosquitoEnemy::BuildBody()
{
	Body = Pivot(GetCapsuleComponent(), FVector::ZeroVector); // the thorax, in the middle of the capsule
	const MeshyModel::FSpawned M = MeshyModel::Spawn(this, Body, TEXT("Mosquito"));
	Model = M.Mesh;
	ModelAnim = M.Anim;
	const float Scale = MosquitoRules::SizeCm / FMath::Max(M.Size.Y, 1.f);
	UMaterialInterface* Fallback = nullptr;
	if (Model)
	{
		Model->SetRelativeScale3D(FVector(Scale));
	}
	else
	{
		Fallback = Tinted(LakeMaterial(TEXT("MI_Skin")), FLinearColor(0.35f, 0.3f, 0.25f));
	}
	// Invisible hitboxes (the model's ~1.9 m: in cm of the model x Scale): thorax, the long abdomen hanging back and
	// down, and the head (a headshot) in front (in cm as it stands there, measured on the model's skin). The wings and the thin legs are never hit.
	const float K = Scale; // model cm -> actor cm
	UStaticMesh* Sphere = Shape(TEXT("Sphere"));
	UStaticMeshComponent* Thorax = Part(Body, Sphere, Fallback, FVector(0.f, 0.f, 12.f) * K, FVector(36.f, 32.f, 34.f) * K, FRotator::ZeroRotator, true);
	UStaticMeshComponent* Abdomen = Part(Body, Sphere, Fallback, FVector(-48.f, 0.f, -12.f) * K, FVector(78.f, 26.f, 26.f) * K, FRotator(20.f, 0.f, 0.f), true);
	UStaticMeshComponent* Head = Part(Body, Sphere, Fallback, FVector(38.f, 0.f, 8.f), FVector(22.f, 22.f, 21.f), FRotator::ZeroRotator, true);
	HeadHitboxes.Add(Head);
	if (Model)
	{
		Thorax->SetVisibility(false);
		Abdomen->SetVisibility(false);
		Head->SetVisibility(false);
	}
	UE_LOG(LogMosquito, Log, TEXT("%s: mosquito %.0f cm, flies %.1f m up, model %s"), *GetName(), MosquitoRules::SizeCm, Brain.FlyHeightCm / 100.f, Model ? TEXT("yes") : TEXT("missing"));
}

float AMosquitoEnemy::HeightAboveGround() const
{
	const float Feet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (const ALakeWorld* Lake = ALakeWorld::Find(GetWorld()))
	{
		return Feet - FMath::Max(Lake->GetGroundZ(FVector2D(GetActorLocation())), Lake->GetWaterZ());
	}
	return Brain.FlyHeightCm;
}

void AMosquitoEnemy::LatchOnto(APawn* Victim)
{
	if (!Victim || IsDead())
	{
		return;
	}
	bLatched = true;
	LatchedTarget = Victim;
	Drain.Reset();
	// Cling from the side we approached on (world-space direction so turning the camera aims right at it).
	FVector Dir = (GetActorLocation() - Victim->GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero())
	{
		Dir = Victim->GetActorForwardVector().GetSafeNormal2D();
	}
	LatchDir2D = Dir.IsNearlyZero() ? FVector::ForwardVector : Dir;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DisableMovement();
	Move->Velocity = FVector::ZeroVector;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	// Initial sting: -10 HP (scaled by difficulty).
	UGameplayStatics::ApplyDamage(Victim, FMath::Max(1.f, MosquitoRules::InitialStingDamage * FGameSettings::Get().DifficultyScale()), GetController(), this, UDamageType::StaticClass());
}

void AMosquitoEnemy::Unlatch()
{
	if (!bLatched)
	{
		return;
	}
	bLatched = false;
	LatchedTarget.Reset();
	Drain.Reset();
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	if (!IsDead())
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		Brain.State = FFlyerBrain::EState::Climb;
		Brain.Timer = Brain.ClimbTime;
	}
}

void AMosquitoEnemy::Tick(float DeltaSeconds)
{
	CinematicShadows::Mark(this);
	if (IsDead() && bLatched)
	{
		Unlatch();
	}
	Super::Tick(DeltaSeconds);
	if (!IsDead() && !IsCarried())
	{
		FlinchTime = FMath::Max(0.f, FlinchTime - DeltaSeconds);
		if (bLatched)
		{
			TickLatched(DeltaSeconds);
		}
		else
		{
			UpdateSense(DeltaSeconds, 0.f, true); // flies straight at the player, over the lake too
			Fly(DeltaSeconds, SensePlayer());
		}
	}
	Animate(DeltaSeconds);
	UpdateBuzz();
}

void AMosquitoEnemy::UpdateBuzz()
{
	if (IsDead() || !GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		if (Buzz)
		{
			Buzz->Stop();
			Buzz->DestroyComponent();
			Buzz = nullptr;
			BuzzWave = nullptr;
		}
		return;
	}
	AGameAudio* Audio = AGameAudio::Get(GetWorld());
	if (!Audio)
	{
		return;
	}
	const TArray<int16>& Pcm = Audio->GetMosquitoBuzz();
	if (Pcm.Num() == 0)
	{
		return;
	}
	if (!Buzz)
	{
		BuzzWave = NewObject<USoundWaveProcedural>(this);
		BuzzWave->SetSampleRate(SoundSynth::SampleRate);
		BuzzWave->NumChannels = 1;
		BuzzWave->Duration = INDEFINITELY_LOOPING_DURATION;
		BuzzWave->SoundGroup = SOUNDGROUP_Default;
		BuzzWave->bLooping = false; // fed one seamless loop after another below
		Buzz = NewObject<UAudioComponent>(this);
		Buzz->SetupAttachment(Body ? Body.Get() : GetRootComponent());
		Buzz->bAutoActivate = false;
		Buzz->bAllowSpatialization = true;
		Buzz->bOverrideAttenuation = true;
		FSoundAttenuationSettings& A = Buzz->AttenuationOverrides;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(MosquitoRules::BuzzNearCm, 0.f, 0.f);
		A.FalloffDistance = MosquitoRules::BuzzFalloffCm;
		Buzz->RegisterComponent();
		Buzz->SetSound(BuzzWave);
	}
	// Keep at least half a second queued: a whole loop more whenever it runs low.
	const int32 LoopBytes = Pcm.Num() * sizeof(int16);
	for (int32 Safety = 0; Safety < 2 && BuzzWave->GetAvailableAudioByteCount() < LoopBytes / 2; ++Safety)
	{
		BuzzWave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), LoopBytes);
	}
	Buzz->SetVolumeMultiplier(FMath::Max(AGameAudio::EffectVolume(MosquitoRules::BuzzVolume), 0.001f));
	Buzz->SetPitchMultiplier(MosquitoRules::BuzzPitch(GetVelocity().Size(), bLatched));
	if (!Buzz->IsPlaying())
	{
		Buzz->Play();
	}
}

void AMosquitoEnemy::TickLatched(float DeltaSeconds)
{
	APawn* Victim = LatchedTarget.Get();
	if (!Victim || !IsTargetAlive(Victim))
	{
		Unlatch();
		return;
	}
	// Stay glued to the victim at chest/shoulder height, proboscis pointed straight into them.
	const FVector Pos = Victim->GetActorLocation()
		+ LatchDir2D * MosquitoRules::LatchDistanceCm
		+ FVector(0.f, 0.f, MosquitoRules::LatchHeightOffsetCm);
	SetActorLocation(Pos);
	SetActorRotation((-LatchDir2D).Rotation());
	// Suck blood: -25 HP per second while latched.
	const float Dmg = Drain.Tick(DeltaSeconds);
	if (Dmg > 0.f)
	{
		UGameplayStatics::ApplyDamage(Victim, FMath::Max(0.5f, Dmg * FGameSettings::Get().DifficultyScale()), GetController(), this, UDamageType::StaticClass());
	}
}

void AMosquitoEnemy::Fly(float DeltaSeconds, const FEnemySense& In)
{
	const FFlyerBrain::FOutput Out = Brain.Update(DeltaSeconds, In);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	APawn* Player = GetTarget();
	// Hold its height above the ground (or the water), climbing / sinking smoothly.
	const float Climb = FMath::Clamp((Out.HeightCm - HeightAboveGround()) / 150.f, -1.f, 1.f);
	FVector Dir(0.f, 0.f, Climb);
	if (Out.bDive && Player)
	{
		Move->MaxFlySpeed = MosquitoLocal::DiveSpeed;
		Dir = (Player->GetActorLocation() + FVector(0, 0, 40.f) - GetActorLocation()).GetSafeNormal();
	}
	else if (Out.bMove)
	{
		Move->MaxFlySpeed = MosquitoLocal::CruiseSpeed;
		FVector Across = FVector(Waypoint - FVector2D(GetActorLocation()), 0.f).GetSafeNormal();
		if (Brain.State == FFlyerBrain::EState::Climb)
		{
			// Pull up and away after a sting, then turn back for the next one.
			Across *= -0.6f;
			Dir.Z = FMath::Max(Dir.Z, 0.f) * 1.5f;
		}
		Dir += Across;
		// Stuck against a tree or the house: climb over it.
		Blocked = FlinchTime <= 0.f && GetVelocity().Size2D() < MosquitoLocal::CruiseSpeed * 0.3f ? Blocked + DeltaSeconds : 0.f;
		if (Blocked > 0.3f)
		{
			ClimbOver = 1.2f;
		}
	}
	ClimbOver = FMath::Max(0.f, ClimbOver - DeltaSeconds);
	if (ClimbOver > 0.f && !Out.bDive)
	{
		Dir.Z = 1.f;
	}
	if (FlinchTime <= 0.f && !Dir.IsNearlyZero())
	{
		AddMovementInput(Dir.GetClampedToMaxSize(1.f), 1.f);
	}
	if (Out.bFacePlayer)
	{
		TurnTowardsPlayer(DeltaSeconds, 10.f);
	}
	else if (GetVelocity().Size2D() > 50.f)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), GetVelocity().GetSafeNormal2D().Rotation(), DeltaSeconds, 5.f));
	}
	if (Out.bSlashHit && Player && HasClearReach(Player))
	{
		LatchOnto(Player);
	}
}

void AMosquitoEnemy::Animate(float DeltaSeconds)
{
	if (!Body)
	{
		return;
	}
	const bool bAlive = !IsDead();
	FlapTime += DeltaSeconds;
	float Roll = 0.f;
	float WantPitch = 0.f;
	FVector Bob = FVector::ZeroVector;
	if (bAlive && bLatched)
	{
		// Clinging tight to the player, tilted nose-down as it sucks blood.
		WantPitch = -18.f;
		Bob.X = FMath::Sin(FlapTime * 16.f) * 2.5f;
		Bob.Z = FMath::Sin(FlapTime * 10.f) * 2.f;
	}
	else if (bAlive)
	{
		// Nose down into a dive, up as it climbs away; a little hover bob.
		const FVector V = GetVelocity();
		WantPitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(V.Z, FMath::Max(V.Size2D(), 200.f))), -35.f, 20.f);
		Bob.Z = FMath::Sin(FlapTime * 2.6f) * 6.f;
	}
	else if (!IsCorpseFalling())
	{
		// Lying on its back once it has dropped to the ground.
		const float T = FMath::Clamp((GetWorld()->GetTimeSeconds() - DeathTime) / 1.2f, 0.f, 1.f);
		Roll = 180.f * FMath::SmoothStep(0.f, 1.f, T);
		Bob.Z = -GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.6f * T;
	}
	Pitch = FMath::FInterpTo(Pitch, WantPitch, DeltaSeconds, 5.f);
	Body->SetRelativeLocationAndRotation(Bob, FRotator(Pitch, 0.f, Roll));
	if (!ModelAnim || !Model)
	{
		return;
	}
	ModelAnim->BeginPose();
	const float Beat = MosquitoRules::WingAngle(FlapTime, bAlive) * (bLatched ? 0.55f : 1.f);
	for (const TCHAR* Wing : { TEXT("WingL"), TEXT("WingR") })
	{
		// Which side the wing is on in the actor's frame decides which way "up" turns about the forward axis.
		const FVector Bind = FRotator(0.f, Model->GetRelativeRotation().Yaw, 0.f).RotateVector(MeshyModel::BindLocation(Model->GetSkeletalMeshAsset(), Wing));
		const float Side = Bind.Y >= 0.f ? 1.f : -1.f;
		ModelAnim->SetRotation(Wing, FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Side * Beat)));
	}
	// The abdomen pulses while sucking blood; the head stays plunged in while latched (or dips to stab).
	const float P = Brain.Progress();
	const float Stab = bAlive ? (bLatched ? 26.f : (Brain.State == FFlyerBrain::EState::Slash ? FMath::Sin(PI * P) * 25.f : 0.f)) : 0.f;
	const float AbdPitch = bLatched ? FMath::Sin(FlapTime * 11.f) * 10.f : FMath::Sin(FlapTime * 3.1f) * 6.f;
	ModelAnim->SetRotation(TEXT("Abdomen"), FRotator(AbdPitch, 0.f, 0.f));
	ModelAnim->SetScale(TEXT("Abdomen"), bLatched ? FVector(1.f + 0.14f * FMath::Sin(FlapTime * 10.f)) : FVector::OneVector);
	ModelAnim->SetRotation(TEXT("Head"), FRotator(-Stab, 0.f, 0.f));
}
