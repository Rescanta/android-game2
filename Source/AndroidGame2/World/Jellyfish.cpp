#include "World/Jellyfish.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/LakeWorld.h"

AJellyfishSwarm::AJellyfishSwarm()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AJellyfishSwarm::BeginPlay()
{
	Super::BeginPlay();
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Lake/Materials/M_Emissive.M_Emissive"));
	if (!Lake || !Sphere || !Cyl || !Emissive)
	{
		return;
	}
	UMaterialInstanceDynamic* Pink = UMaterialInstanceDynamic::Create(Emissive, this);
	Pink->SetVectorParameterValue(TEXT("Color"), FLinearColor(2.2f, 0.45f, 1.6f, 1.f));
	UMaterialInstanceDynamic* Pale = UMaterialInstanceDynamic::Create(Emissive, this);
	Pale->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.4f, 0.8f, 1.3f, 1.f));
	auto Part = [&](USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Parent);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, Mat);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(SizeCm / 100.f);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->RegisterComponent();
		return C;
	};

	// Spread over the deeper water (lake-local ellipse round the lake actor).
	FRandomStream Rng(4242);
	const FVector Centre = Lake->GetActorLocation();
	const FLakeTerrain& T = Lake->GetTerrain();
	const float WaterZ = Lake->GetWaterZ();
	for (int32 Try = 0; Try < 2000 && Jellies.Num() < JellyfishRules::Count; ++Try)
	{
		const FVector2D XY = FVector2D(Centre) + FVector2D(Rng.FRandRange(-1.f, 1.f) * T.LakeRadiusX, Rng.FRandRange(-1.f, 1.f) * T.LakeRadiusY) * 100.f;
		if (Lake->GetGroundZ(XY) > WaterZ - 150.f)
		{
			continue; // shallows or dry land
		}
		FJelly J;
		J.Home = FVector(XY.X, XY.Y, WaterZ - Rng.FRandRange(25.f, 70.f));
		J.Pos = J.Home;
		J.Phase = Rng.FRandRange(0.f, 2.f * UE_PI);
		Jellies.Add(J);

		USceneComponent* Body = NewObject<USceneComponent>(this);
		Body->SetupAttachment(RootComponent);
		Body->SetUsingAbsoluteLocation(true);
		Body->SetWorldLocation(J.Pos);
		Body->RegisterComponent();
		Part(Body, Sphere, Pink, FVector::ZeroVector, FVector(55, 55, 30));        // bell
		for (int32 k = 0; k < 4; ++k)
		{
			const float A = k * UE_HALF_PI + 0.4f;
			Part(Body, Cyl, Pale, FVector(FMath::Cos(A) * 14.f, FMath::Sin(A) * 14.f, -30.f), FVector(3, 3, 50)); // tentacles
		}
		Bodies.Add(Body);
	}
}

void AJellyfishSwarm::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const ALakeWorld* Lake = ALakeWorld::Find(GetWorld());
	const bool bPlayerIn = Player && Lake && Lake->IsOverWater(FVector2D(Player->GetActorLocation()))
		&& Player->GetActorLocation().Z - 90.f < Lake->GetWaterZ() - JellyfishRules::StingDepthCm;

	// The nearest few come for a player in the water.
	TArray<int32> Order;
	if (bPlayerIn)
	{
		for (int32 i = 0; i < Jellies.Num(); ++i)
		{
			Order.Add(i);
		}
		const FVector P = Player->GetActorLocation();
		Order.Sort([&](int32 A, int32 B) { return FVector::DistSquared2D(Jellies[A].Pos, P) < FVector::DistSquared2D(Jellies[B].Pos, P); });
		Order.SetNum(FMath::Min(Order.Num(), JellyfishRules::Hunters));
	}
	for (int32 i = 0; i < Jellies.Num(); ++i)
	{
		FJelly& J = Jellies[i];
		J.Phase += DeltaSeconds * 2.2f;
		FVector Goal = J.Home;
		if (Order.Contains(i))
		{
			const FVector P = Player->GetActorLocation();
			const FVector Away = FVector(J.Pos - P).GetSafeNormal2D();
			Goal = FVector(P.X, P.Y, Lake->GetWaterZ() - 45.f) + Away * 100.f;
		}
		J.Pos += (Goal - J.Pos).GetClampedToMaxSize(JellyfishRules::HuntSpeedCmS * DeltaSeconds);
		const float Pulse = FMath::Sin(J.Phase);
		Bodies[i]->SetWorldLocation(J.Pos + FVector(0, 0, Pulse * 8.f));
		Bodies[i]->SetRelativeScale3D(FVector(1.f + 0.12f * Pulse, 1.f + 0.12f * Pulse, 1.f - 0.15f * Pulse));
	}
}
