#include "World/ChickenHut.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"

AChickenHut::AChickenHut()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable); // it will walk one day
}

void AChickenHut::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Built as it spawns (like ALakeWorld), so it collides before anyone walks into it.
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		Build();
	}
}

UStaticMeshComponent* AChickenHut::AddPart(USceneComponent* Parent, const TCHAR* MeshName, const FVector& LocalM, bool bCollide)
{
	const FString Path = FString::Printf(TEXT("/Game/Hut/Meshes/%s.%s"), MeshName, MeshName);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Parent);
	C->SetStaticMesh(Mesh);
	C->SetRelativeLocation(LocalM * 100.f);
	// The meshes don't collide themselves: invisible boxes / capsules do (Build), cheap and the same everywhere.
	C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	// Real sun shadows (the sun only casts them from "cinematic" objects): the roof shades the room.
	C->SetCastShadow(true);
	C->bCastCinematicShadow = true;
	C->RegisterComponent();
	return C;
}

void AChickenHut::AddBone(USceneComponent* Joint, const FVector& ToNextM, float RadiusM)
{
	UCapsuleComponent* C = NewObject<UCapsuleComponent>(this);
	C->SetupAttachment(Joint);
	const float Len = ToNextM.Size() * 100.f;
	C->InitCapsuleSize(RadiusM * 100.f, Len * 0.5f + RadiusM * 100.f);
	C->SetRelativeLocation(ToNextM * 50.f);
	C->SetRelativeRotation(FRotationMatrix::MakeFromZ(ToNextM.GetSafeNormal()).Rotator());
	C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	C->RegisterComponent();
}

void AChickenHut::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	using namespace ChickenHutRules;
	Body = AddPart(RootComponent, TEXT("SM_Hut_Body"), FVector(0.f, 0.f, HipHeight), false);
	if (!Body)
	{
		UE_LOG(LogTemp, Warning, TEXT("ChickenHut: no /Game/Hut meshes (tools/build-hut.sh)"));
		return;
	}
	Stair = AddPart(RootComponent, TEXT("SM_Hut_Stair"), FVector::ZeroVector, false);
	// Legs: hip -> knee -> ankle joints (scene components), one mesh hung on each, so a walk only turns the joints.
	Joints.Reset();
	for (const float Side : { -1.f, 1.f })
	{
		USceneComponent* Hip = NewObject<USceneComponent>(this);
		Hip->SetupAttachment(RootComponent);
		Hip->SetRelativeLocation(FVector(Side * HipX, HipY, HipHeight) * 100.f);
		Hip->RegisterComponent();
		USceneComponent* Knee = NewObject<USceneComponent>(this);
		Knee->SetupAttachment(Hip);
		Knee->SetRelativeLocation(HipToKnee() * 100.f);
		Knee->RegisterComponent();
		USceneComponent* Ankle = NewObject<USceneComponent>(this);
		Ankle->SetupAttachment(Knee);
		Ankle->SetRelativeLocation(KneeToAnkle() * 100.f);
		Ankle->RegisterComponent();
		AddPart(Hip, TEXT("SM_Hut_Thigh"), FVector::ZeroVector, false);
		AddPart(Knee, TEXT("SM_Hut_Shin"), FVector::ZeroVector, false);
		AddPart(Ankle, TEXT("SM_Hut_Foot"), FVector::ZeroVector, false);
		Joints.Append({ Hip, Knee, Ankle });
		// Leg collision: a capsule along each bone, hung on its joint (it moves with the leg).
		AddBone(Hip, HipToKnee(), ThighRadius);
		AddBone(Knee, KneeToAnkle(), ShinRadius);
	}
	for (const FHutBox& Box : CollisionBoxes())
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(RootComponent);
		B->SetBoxExtent(Box.Half * 100.f);
		B->SetRelativeLocation(Box.Centre * 100.f);
		B->SetRelativeRotation(FRotator(Box.PitchDeg, 0.f, 0.f));
		B->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		B->SetCanEverAffectNavigation(false);
		B->RegisterComponent();
	}
	// A warm glow inside (no shadows: cheap on the phone), like the lit windows.
	InsideLight = NewObject<UPointLightComponent>(this);
	InsideLight->SetupAttachment(RootComponent);
	InsideLight->SetRelativeLocation(FVector(0.3f, 0.f, FloorHeight + 2.4f) * 100.f);
	InsideLight->SetMobility(EComponentMobility::Movable);
	InsideLight->SetIntensityUnits(ELightUnits::Candelas);
	InsideLight->SetIntensity(12.f);
	InsideLight->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
	InsideLight->SetAttenuationRadius(650.f);
	InsideLight->SetCastShadows(false);
	InsideLight->RegisterComponent();
}
