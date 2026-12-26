#include "World/Crocodile.h"
#include "Audio/GameAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Enemy/EnemyBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/FPSCharacter.h"
#include "World/LakeWorld.h"

FVector2D CrocodileRules::ChooseAmbush(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, const FVector2D& Look, FRandomStream& Rng)
{
	constexpr int32 Points = 360;
	constexpr float Offshore = 1.5f, MinMetres = 8.f;
	TArray<FVector2D> Shore;
	float Nearest = TNumericLimits<float>::Max();
	for (int32 i = 0; i < Points; ++i)
	{
		Shore.Add(Terrain.PointAt(UE_TWO_PI * i / Points, -Offshore));
		Nearest = FMath::Min(Nearest, float(FVector2D::Distance(Shore.Last(), PlayerXY)));
	}
	const float MaxMetres = FMath::Max(50.f, Nearest + 25.f);
	const FVector2D Forward = Look.GetSafeNormal();
	const float MaxDot = FMath::Cos(FMath::DegreesToRadians(AmbushMinAngleDeg)), BehindDot = FMath::Cos(FMath::DegreesToRadians(BehindAngleDeg));
	TArray<FVector2D> Good, Behind;
	FVector2D Best = Shore[0];
	float BestDot = 2.f;
	for (const FVector2D& P : Shore)
	{
		const float Dist = FVector2D::Distance(P, PlayerXY);
		if (Dist < MinMetres || Dist > MaxMetres)
		{
			continue;
		}
		const float Dot = FVector2D::DotProduct((P - PlayerXY) / Dist, Forward);
		if (Dot <= BehindDot)
		{
			Behind.Add(P);
		}
		if (Dot <= MaxDot)
		{
			Good.Add(P);
		}
		if (Dot < BestDot)
		{
			BestDot = Dot;
			Best = P;
		}
	}
	if (Behind.Num() > 0)
	{
		return Behind[Rng.RandRange(0, Behind.Num() - 1)];
	}
	return Good.Num() > 0 ? Good[Rng.RandRange(0, Good.Num() - 1)] : Best;
}

ACrocodileAttack::ACrocodileAttack()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ACrocodileAttack* ACrocodileAttack::Strike(AFPSCharacter* Victim, float WaterZ)
{
	if (!Victim)
	{
		return nullptr;
	}
	// Facing the camera, from under the water ~2.5 m ahead, lunging up so the open jaws fill the view.
	const FVector Eye = Victim->GetPawnViewLocation();
	const float Yaw = Victim->GetControlRotation().Yaw;
	const FVector Fwd = FRotator(0.f, Yaw, 0.f).Vector();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACrocodileAttack* Croc = Victim->GetWorld()->SpawnActor<ACrocodileAttack>(Eye + Fwd * 250.f, FRotator(0.f, Yaw + 180.f, 0.f), Params);
	if (!Croc)
	{
		return nullptr;
	}
	Croc->Victim = Victim;
	Croc->Start = FVector(Eye.X, Eye.Y, WaterZ) + Fwd * 260.f - FVector(0, 0, 90.f);
	Croc->End = Eye + Fwd * 95.f - FVector(0, 0, 25.f);
	Croc->SetActorLocation(Croc->Start);
	Croc->Build();
	// Frozen: no running, jumping or swimming away.
	UCharacterMovementComponent* Move = Victim->GetCharacterMovement();
	Move->StopMovementImmediately();
	Move->DisableMovement();
	if (AGameAudio* Audio = AGameAudio::Get(Victim->GetWorld()))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Water, Croc->Start);
	}
	return Croc;
}

CrocodileModel::FMaterials CrocodileModel::MakeMaterials(UObject* Outer)
{
	auto Make = [Outer](const TCHAR* Base, const TCHAR* Param, const FLinearColor& Color) -> UMaterialInterface*
	{
		UMaterialInterface* M = AEnemyBase::LakeMaterial(Base);
		if (!M)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, Outer);
		D->SetVectorParameterValue(Param, Color);
		return D;
	};
	FMaterials Out;
	Out.Scales = Make(TEXT("MI_Skin"), TEXT("Tint"), FLinearColor(0.12f, 0.2f, 0.07f));
	Out.Belly = Make(TEXT("MI_Skin"), TEXT("Tint"), FLinearColor(0.45f, 0.42f, 0.22f));
	Out.Mouth = Make(TEXT("MI_Skin"), TEXT("Tint"), FLinearColor(0.6f, 0.12f, 0.12f));
	Out.Teeth = Make(TEXT("M_Emissive"), TEXT("Color"), FLinearColor(0.95f, 0.92f, 0.8f, 1.f));
	Out.Eyes = Make(TEXT("M_Emissive"), TEXT("Color"), FLinearColor(2.f, 1.6f, 0.1f, 1.f));
	return Out;
}

void CrocodileModel::BuildHead(USceneComponent* Head, USceneComponent* LowerJaw, const FMaterials& Mats, FAddPart Part)
{
	const FRotator None = FRotator::ZeroRotator;
	Part(Head, TEXT("Cube"), Mats.Scales, FVector(-5.f, 0, 0), FVector(50.f, 58.f, 34.f), None, true); // skull
	for (const float Y : { -20.f, 20.f })
	{
		Part(Head, TEXT("Sphere"), Mats.Scales, FVector(0.f, Y, 18.f), FVector(20.f, 18.f, 16.f), None, false); // eye bumps
		Part(Head, TEXT("Sphere"), Mats.Eyes, FVector(6.f, Y, 22.f), FVector(9.f, 9.f, 8.f), None, false);
	}
	// Upper jaw: long, flat snout with a row of teeth pointing down along both edges.
	Part(Head, TEXT("Cube"), Mats.Scales, FVector(55.f, 0, 4.f), FVector(100.f, 44.f, 16.f), None, true);
	Part(Head, TEXT("Cube"), Mats.Mouth, FVector(55.f, 0, -4.f), FVector(96.f, 38.f, 2.f), None, false);
	// Lower jaw hinges open under the skull.
	Part(LowerJaw, TEXT("Cube"), Mats.Scales, FVector(60.f, 0, -6.f), FVector(110.f, 42.f, 12.f), None, true);
	Part(LowerJaw, TEXT("Cube"), Mats.Mouth, FVector(58.f, 0, 1.f), FVector(104.f, 36.f, 2.f), None, false);
	for (int32 i = 0; i < 6; ++i)
	{
		for (const float Side : { -1.f, 1.f })
		{
			Part(Head, TEXT("Cone"), Mats.Teeth, FVector(15.f + i * 16.f, Side * 19.f, -10.f), FVector(5.f, 5.f, 10.f), FRotator(180.f, 0, 0), false);
			Part(LowerJaw, TEXT("Cone"), Mats.Teeth, FVector(22.f + i * 16.f, Side * 18.f, 7.f), FVector(5.f, 5.f, 10.f), None, false);
		}
	}
}

void ACrocodileAttack::Build()
{
	const CrocodileModel::FMaterials Mats = CrocodileModel::MakeMaterials(this);
	auto Part = [this](USceneComponent* Parent, const TCHAR* Shape, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot, bool)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(AEnemyBase::Shape(Shape));
		if (Mat)
		{
			C->SetMaterial(0, Mat);
		}
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(SizeCm / 100.f);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->RegisterComponent();
	};
	auto Pivot = [this](USceneComponent* Parent, const FVector& Loc)
	{
		USceneComponent* P = NewObject<USceneComponent>(this);
		P->SetupAttachment(Parent);
		P->SetRelativeLocation(Loc);
		P->RegisterComponent();
		return P;
	};
	// +X = towards the victim. The head pivots at the back of the skull; the body trails behind and below it.
	Head = Pivot(RootComponent, FVector::ZeroVector);
	LowerJaw = Pivot(Head, CrocodileModel::JawHinge);
	Part(Head, TEXT("Cube"), Mats.Scales, FVector(-140.f, 0, -20.f), FVector(220.f, 75.f, 50.f), FRotator(-14.f, 0, 0), false); // neck + body
	Part(Head, TEXT("Cube"), Mats.Belly, FVector(-140.f, 0, -45.f), FVector(200.f, 65.f, 12.f), FRotator(-14.f, 0, 0), false);
	for (int32 i = 0; i < 5; ++i) // ridge of scutes along the back
	{
		Part(Head, TEXT("Cube"), Mats.Scales, FVector(-40.f - i * 45.f, 0, 8.f + i * 9.f), FVector(16.f, 40.f, 14.f), FRotator(-14.f, 45.f, 0), false);
	}
	CrocodileModel::BuildHead(Head, LowerJaw, Mats, Part);
}

void ACrocodileAttack::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	using namespace CrocodileRules;
	Age += DeltaSeconds;
	const float Rise = CrocodileRules::Rise(Age);
	SetActorLocation(FMath::Lerp(Start, End, Rise));
	if (Head)
	{
		Head->SetRelativeRotation(FRotator(FMath::Lerp(-5.f, 25.f, Rise) - JawDeg(Age) * 0.35f, 0.f, 0.f)); // snout up as it bursts out
	}
	if (LowerJaw)
	{
		LowerJaw->SetRelativeRotation(FRotator(-JawDeg(Age), 0.f, 0.f));
	}
	if (!bSnapped && Age >= SnapSeconds)
	{
		bSnapped = true;
		if (Victim && !Victim->IsDead())
		{
			if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
			{
				Audio->PlayImpact(SoundSynth::EImpactSound::Flesh, Victim->GetActorLocation());
			}
			Victim->EatenByCrocodile(this);
		}
	}
	if (Age >= LifeSeconds)
	{
		Destroy();
	}
}
