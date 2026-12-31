#include "Player/WeaponPickup.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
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
	Bullets = 0; // (what is left here when swapped comes with the usual)
	Weapon = InWeapon;
	LeftAmmo.Reset();
	if (HasActorBegunPlay())
	{
		Rebuild();
	}
}

namespace
{
	void DestroyPickupTree(USceneComponent* Top)
	{
		if (!Top)
		{
			return;
		}
		TArray<USceneComponent*> Children;
		Top->GetChildrenComponents(true, Children);
		for (USceneComponent* C : Children)
		{
			C->DestroyComponent();
		}
		Top->DestroyComponent();
	}
}

void AWeaponPickup::Rebuild()
{
	DestroyPickupTree(ModelRoot);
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
	}
	if (!Sign && Kit.Cyl)
	{
		// Plate facing the player along the sign's X: a white disc in a glowing blue rim.
		Sign = NewObject<USceneComponent>(this);
		Sign->SetupAttachment(Root);
		Sign->RegisterComponent();
		const float D = PickupRules::SignDiameter;
		const FRotator Facing(90.f, 0.f, 0.f); // cylinder axis (Z) -> X
		WeaponModels::AddPart(this, Sign, Kit.Cyl, Kit.Glow, FVector(-1.5f, 0, 0), FVector(D * 1.14f, D * 1.14f, 1.f), Facing);
		WeaponModels::AddPart(this, Sign, Kit.Cyl, Kit.White, FVector::ZeroVector, FVector(D, D, 2.f), Facing);
	}
	BuildPictogram(Kit);
}

void AWeaponPickup::BuildPictogram(const FWeaponModelKit& Kit)
{
	DestroyPickupTree(Pictogram);
	Pictogram = nullptr;
	if (!Sign || !Kit.Black)
	{
		return;
	}
	// The item's own model, all black and seen from the side = its silhouette, fitted into the plate.
	FWeaponModelKit Ink = Kit;
	Ink.Metal = Ink.Wood = Ink.Flash = Ink.Glow = Ink.Red = Ink.RedGlow = Ink.FireCore = Ink.FireOuter = Ink.White = Ink.Orange =
		Ink.Olive = Ink.Putty = Ink.Dynamite = Ink.Spark = Ink.PinkGlow = Ink.Purple = Ink.Meat = Ink.Crust =
		Ink.Steel = Ink.Polymer = Ink.Brass = Ink.Copper = Ink.OliveMetal = Kit.Black;
	Ink.Barrel = nullptr;
	Pictogram = NewObject<USceneComponent>(this);
	Pictogram->SetupAttachment(Sign);
	Pictogram->SetRelativeRotation(FRotator(0.f, 90.f, 0.f)); // model X (muzzle) -> along the plate, model Y -> towards the viewer
	Pictogram->RegisterComponent();
	USceneComponent* Model = NewObject<USceneComponent>(this);
	Model->SetupAttachment(Pictogram);
	Model->RegisterComponent();
	WeaponModels::Build(this, Model, Weapon, Ink);

	FBox Box(ForceInit);
	TArray<USceneComponent*> Parts;
	Model->GetChildrenComponents(true, Parts);
	const FTransform ModelXf = Model->GetComponentTransform();
	for (USceneComponent* C : Parts)
	{
		if (const UPrimitiveComponent* P = Cast<UPrimitiveComponent>(C))
		{
			Box += P->CalcBounds(P->GetComponentTransform().GetRelativeTransform(ModelXf)).GetBox();
		}
	}
	if (!Box.IsValid)
	{
		return;
	}
	const FVector Size = Box.GetSize();
	const float Fit = PickupRules::SignDiameter * 0.72f / FMath::Max(1.f, FMath::Max(Size.X, Size.Z));
	Pictogram->SetRelativeScale3D(FVector(Fit));
	Model->SetRelativeLocation(-Box.GetCenter());
	// Just in front of the plate (the model's depth is model Y, which now points along the sign's X).
	Pictogram->SetRelativeLocation(FVector(Size.Y * 0.5f * Fit + 1.5f, 0.f, 0.f));
}

void AWeaponPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Beacon)
	{
		Beacon->SetRelativeRotation(FRotator(0.f, Age * 30.f, 0.f));
	}
	if (Sign)
	{
		// Face the camera (yaw only) and grow with distance; the sign's bottom stays just above the beam.
		const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const FVector Here = GetActorLocation();
		const FVector Eye = Cam ? Cam->GetCameraLocation() : Here + FVector(500.f, 0, 0);
		const float Scale = PickupRules::SignScale(Eye, Here);
		const float Z = PickupRules::BeaconHeight + PickupRules::SignGap + PickupRules::SignDiameter * 0.57f * Scale;
		const FVector Centre = Here + FVector(0, 0, Z);
		FVector ToEye = Eye - Centre;
		ToEye.Z = 0.f;
		const float Yaw = ToEye.IsNearlyZero() ? Sign->GetComponentRotation().Yaw : ToEye.Rotation().Yaw;
		Sign->SetWorldLocationAndRotation(Centre, FRotator(0.f, Yaw, 0.f));
		Sign->SetWorldScale3D(FVector(Scale));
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
