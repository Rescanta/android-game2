#include "World/Fireplace.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Enemy/EnemyBase.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "World/LakeWorld.h"

AFireplace::AFireplace()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(FVector(0, 0, FireRules::LightHeightM * 100.f));
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(FireRules::IntensityCd);
	Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.22f));
	Light->SetAttenuationRadius(FireRules::LightRadiusM * 100.f);
	Light->SetCastShadows(false); // drawn instead (ShadowPainter::PaintPoint)
}

void AFireplace::SetIndex(int32 InIndex)
{
	Index = InIndex;
	Seed = 1.7f + InIndex * 4.3f;
}

void AFireplace::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AFireplace::EndPlay(const EEndPlayReason::Type Reason)
{
	PublishToMaterials(0.f);
	Super::EndPlay(Reason);
}

void AFireplace::Build()
{
	UStaticMesh* Sphere = AEnemyBase::Shape(TEXT("Sphere"));
	UStaticMesh* Cyl = AEnemyBase::Shape(TEXT("Cylinder"));
	UStaticMesh* Cone = AEnemyBase::Shape(TEXT("Cone"));
	UMaterialInterface* Stone = AEnemyBase::LakeMaterial(TEXT("MI_Rock"));
	UMaterialInterface* Wood = AEnemyBase::LakeMaterial(TEXT("MI_Wood"));
	UMaterialInterface* Emissive = AEnemyBase::LakeMaterial(TEXT("M_Emissive"));
	auto Glow = [&](const FLinearColor& C) -> UMaterialInterface*
	{
		if (!Emissive)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Emissive, this);
		D->SetVectorParameterValue(TEXT("Color"), C);
		return D;
	};
	auto Part = [&](UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Mesh);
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
		return C;
	};
	// Ring of stones.
	for (int32 i = 0; i < 9; ++i)
	{
		const float A = UE_TWO_PI * i / 9.f;
		Part(Sphere, Stone, FVector(FMath::Cos(A) * 55.f, FMath::Sin(A) * 55.f, 6.f), FVector(26.f, 22.f, 18.f), FRotator(0.f, i * 37.f, 0.f));
	}
	// Logs leaning together (a small tipi) and two lying across.
	for (int32 i = 0; i < 4; ++i)
	{
		const float Yaw = i * 90.f + 20.f;
		const FVector Out = FRotator(0.f, Yaw, 0.f).Vector();
		// Pitch tips the top of the (upright) log inwards, towards the middle.
		Part(Cyl, Wood, Out * 14.f + FVector(0, 0, 22.f), FVector(9.f, 9.f, 55.f), FRotator(30.f, Yaw, 0.f));
	}
	Part(Cyl, Wood, FVector(0, 0, 6.f), FVector(10.f, 10.f, 80.f), FRotator(90.f, 30.f, 0.f));
	Part(Cyl, Wood, FVector(0, 0, 8.f), FVector(10.f, 10.f, 75.f), FRotator(90.f, -50.f, 0.f));
	// Embers and flames.
	Part(Sphere, Glow(FLinearColor(6.f, 1.4f, 0.25f)), FVector(0, 0, 4.f), FVector(60.f, 60.f, 12.f));
	const FLinearColor FlameColors[] = { FLinearColor(9.f, 2.4f, 0.3f), FLinearColor(10.f, 4.5f, 0.6f), FLinearColor(12.f, 7.5f, 1.5f) };
	for (int32 i = 0; i < 6; ++i)
	{
		const float A = UE_TWO_PI * i / 6.f + 0.3f;
		const float R = i == 0 ? 0.f : 16.f;
		const FVector Size(i == 0 ? 34.f : 22.f, i == 0 ? 34.f : 22.f, i == 0 ? 85.f : 55.f);
		UStaticMeshComponent* F = Part(Cone, Glow(FlameColors[i % 3]), FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Size.Z * 0.5f + 4.f), Size);
		Flames.Add(F);
		FlameScales.Add(Size / 100.f);
	}
}

void AFireplace::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const float F = FireRules::FlickerAt(Time, Seed);
	const float Power = 1.f - FireRules::Flicker + 2.f * FireRules::Flicker * F;
	Light->SetIntensity(FireRules::IntensityCd * Power);
	for (int32 i = 0; i < Flames.Num(); ++i)
	{
		const float W = FireRules::FlickerAt(Time * 1.3f + i * 0.9f, Seed + i);
		const FVector Base = FlameScales[i];
		const float H = Base.Z * (0.75f + 0.5f * W);
		Flames[i]->SetRelativeScale3D(FVector(Base.X * (1.1f - 0.2f * W), Base.Y * (1.1f - 0.2f * W), H));
		const FVector L = Flames[i]->GetRelativeLocation();
		Flames[i]->SetRelativeLocation(FVector(L.X, L.Y, H * 50.f + 4.f));
	}
	PublishToMaterials(Power);
}

void AFireplace::PublishToMaterials(float Power)
{
	UMaterialParameterCollection* MPC = ALakeWorld::GetLakeParameters();
	if (!MPC || !GetWorld())
	{
		return;
	}
	const FVector P = GetActorLocation() + FVector(0, 0, FireRules::LightHeightM * 100.f);
	const TCHAR* Pos = Index == 0 ? TEXT("FireA") : TEXT("FireB");
	const TCHAR* Pow = Index == 0 ? TEXT("FireAPower") : TEXT("FireBPower");
	UKismetMaterialLibrary::SetVectorParameterValue(this, MPC, Pos, FLinearColor(P.X, P.Y, P.Z, FireRules::LightRadiusM * 100.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, Pow, Power);
}
