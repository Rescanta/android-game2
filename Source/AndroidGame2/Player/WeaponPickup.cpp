#include "Player/WeaponPickup.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WeaponModels.h"

AWeaponPickup::AWeaponPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AWeaponPickup::BeginPlay()
{
	Super::BeginPlay();
	Rebuild();
}

void AWeaponPickup::SetWeapon(EWeapon InWeapon)
{
	Weapon = InWeapon;
	if (HasActorBegunPlay())
	{
		Rebuild();
	}
}

void AWeaponPickup::Rebuild()
{
	if (ModelRoot)
	{
		TArray<USceneComponent*> Children;
		ModelRoot->GetChildrenComponents(true, Children);
		for (USceneComponent* C : Children)
		{
			C->DestroyComponent();
		}
		ModelRoot->DestroyComponent();
	}
	ModelRoot = NewObject<USceneComponent>(this);
	ModelRoot->SetupAttachment(Root);
	ModelRoot->SetRelativeScale3D(FVector(WeaponModels::DisplayScale));
	ModelRoot->RegisterComponent();
	const FWeaponModelKit Kit = FWeaponModelKit::Load(this);
	// Centre the model over the pivot (models have the grip at the origin, muzzle forward) and lay it on its side.
	USceneComponent* Model = NewObject<USceneComponent>(this);
	Model->SetupAttachment(ModelRoot);
	Model->SetRelativeLocation(FVector(-WeaponModels::MuzzleOffset(Weapon).X * 0.4f, 0.f, 0.f));
	Model->RegisterComponent();
	WeaponModels::Build(this, Model, Weapon, Kit);
	// A faint glowing disc under it, so it can be spotted in the grass.
	if (!Disc && Kit.Cyl && Kit.Glow)
	{
		Disc = WeaponModels::AddPart(this, Root, Kit.Cyl, Kit.Glow, FVector(0, 0, 3.f), FVector(70, 70, 0.6f));
	}
	if (!Beacon && Kit.Cyl)
	{
		Beacon = NewObject<USceneComponent>(this);
		Beacon->SetupAttachment(Root);
		Beacon->RegisterComponent();
		const float H = PickupRules::BeaconHeight, R = PickupRules::BeaconDiameter * 0.5f;
		WeaponModels::AddPart(this, Beacon, Kit.Cyl, Kit.FireCore, FVector(0, 0, H * 0.5f), FVector(6, 6, H));           // centre beam
		WeaponModels::AddPart(this, Beacon, Kit.Cyl, Kit.Glow, FVector(0, 0, 2.f), FVector(2 * R, 2 * R, 1.f));         // bright foot
		for (int32 i = 0; i < 10; ++i)
		{
			const float A = UE_TWO_PI * i / 10.f;
			const float Tall = H * (i % 2 ? 0.8f : 1.f);
			WeaponModels::AddPart(this, Beacon, Kit.Cyl, i % 2 ? Kit.Glow : Kit.FireCore,
				FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Tall * 0.5f), FVector(2.5f, 2.5f, Tall));                     // rays round the edge
		}
		Beacon->SetVisibility(false, true);
	}
}

void AWeaponPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Beacon)
	{
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		const bool bShow = Player && PickupRules::ShowBeacon(Player->GetActorLocation(), GetActorLocation());
		if (Beacon->IsVisible() != bShow)
		{
			Beacon->SetVisibility(bShow, true);
		}
		if (bShow)
		{
			Beacon->SetRelativeRotation(FRotator(0.f, Age * 30.f, 0.f));
		}
	}
	if (ModelRoot)
	{
		// Hover a little above the grass, lying on its side, turning slowly.
		ModelRoot->SetRelativeLocation(FVector(0, 0, 30.f + FMath::Sin(Age * 2.f) * 4.f));
		ModelRoot->SetRelativeRotation(FRotator(0.f, Age * 40.f, 90.f));
	}
}

AWeaponPickup* AWeaponPickup::FindInReach(const UWorld* World, const FVector& Location)
{
	AWeaponPickup* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AWeaponPickup> It(World); It; ++It)
	{
		const FVector P = It->GetActorLocation();
		const float D = FVector::DistSquared2D(P, Location);
		if (PickupRules::InReach(Location, P) && D < BestDist)
		{
			Best = *It;
			BestDist = D;
		}
	}
	return Best;
}
