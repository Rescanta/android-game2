#include "World/FallenTree.h"

#include "Audio/GameAudio.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Player/FPSCharacter.h"
#include "Player/ShotEffects.h"

AFallenTree::AFallenTree()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Tree = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tree"));
	Tree->SetupAttachment(Root);
	Stump = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stump"));
	Stump->SetupAttachment(Root);
	for (UStaticMeshComponent* C : { Tree.Get(), Stump.Get() })
	{
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
	}
}

AFallenTree* AFallenTree::Fell(UWorld* World, UStaticMesh* Mesh, UMaterialInterface* Bark, UMaterialInterface* Leaves, const FTransform& TreeT, const FVector& Dir, float StumpRadiusCm)
{
	if (!World || !Mesh)
	{
		return nullptr;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFallenTree* F = World->SpawnActor<AFallenTree>(AFallenTree::StaticClass(), TreeT.GetLocation(), FRotator::ZeroRotator, P);
	if (!F)
	{
		return nullptr;
	}
	F->Standing = TreeT;
	F->FallDir = Dir.GetSafeNormal2D().IsNearlyZero() ? FVector::ForwardVector : Dir.GetSafeNormal2D();
	F->HeightCm = Mesh->GetBoundingBox().Max.Z * TreeT.GetScale3D().Z;
	F->Tree->SetStaticMesh(Mesh);
	F->Tree->SetMaterial(0, Bark);
	F->Tree->SetMaterial(1, Leaves);
	if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
	{
		F->Stump->SetStaticMesh(Cyl);
		F->Stump->SetMaterial(0, Bark);
		F->Stump->SetWorldLocation(TreeT.GetLocation() + FVector(0, 0, 20.f));
		F->Stump->SetWorldScale3D(FVector(StumpRadiusCm * 2.f / 100.f, StumpRadiusCm * 2.f / 100.f, 0.8f));
	}
	F->Place();
	if (AGameAudio* Audio = AGameAudio::Get(World))
	{
		Audio->PlayImpact(SoundSynth::EImpactSound::Wall, TreeT.GetLocation() + FVector(0, 0, 100.f)); // the crack of the trunk
	}
	if (AShotEffects* Fx = AShotEffects::Get(World))
	{
		FImpactInfo Chips;
		Chips.Kind = EImpactKind::Dust;
		Chips.Point = TreeT.GetLocation() + FVector(0, 0, 120.f);
		Chips.Normal = -F->FallDir;
		Chips.Color = FLinearColor(0.35f, 0.24f, 0.15f);
		Chips.Scale = 1.4f;
		Fx->SpawnImpact(Chips);
	}
	return F;
}

void AFallenTree::Place()
{
	const float Tilt = FMath::DegreesToRadians(GetTilt());
	const FQuat Fall(FVector::CrossProduct(FVector::UpVector, FallDir), Tilt);
	const float Sunk = FMath::Clamp((Age - FallenTreeRules::FallSeconds - FallenTreeRules::LieSeconds) / FallenTreeRules::SinkSeconds, 0.f, 1.f);
	// Snaps a little above the ground, on top of the stump.
	const FVector At = Standing.GetLocation() + FVector(0, 0, 40.f * FMath::Sin(Tilt) - Sunk * 450.f);
	Tree->SetWorldTransform(FTransform(Fall * Standing.GetRotation(), At, Standing.GetScale3D()));
	Stump->SetWorldLocation(Standing.GetLocation() + FVector(0, 0, 20.f - Sunk * 100.f));
}

void AFallenTree::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	using namespace FallenTreeRules;
	const float Before = Age;
	Age += DeltaSeconds;
	if (Age >= FallSeconds + LieSeconds + SinkSeconds)
	{
		Destroy();
		return;
	}
	// (lying still: nothing to move)
	if (Before < FallSeconds + 1.5f || Age > FallSeconds + LieSeconds)
	{
		Place();
	}
	if (!bLanded && Age >= FallSeconds)
	{
		bLanded = true;
		const FVector Crown = Standing.GetLocation() + FallDir * HeightCm * 0.7f;
		if (AGameAudio* Audio = AGameAudio::Get(GetWorld()))
		{
			Audio->PlayWallRise(Crown);
		}
		if (AShotEffects* Fx = AShotEffects::Get(GetWorld()))
		{
			for (const float Along : { 0.3f, 0.6f, 0.9f })
			{
				FImpactInfo Dust;
				Dust.Kind = EImpactKind::Dust;
				Dust.Point = Standing.GetLocation() + FallDir * HeightCm * Along + FVector(0, 0, 30.f);
				Dust.Color = FLinearColor(0.45f, 0.36f, 0.26f);
				Dust.Scale = 2.f;
				Fx->SpawnImpact(Dust);
			}
		}
		const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
		if (Player && FVector::Dist(Player->GetActorLocation(), Crown) < 3000.f)
		{
			AFPSCharacter::ShakeViews(GetWorld(), Crown, 0.4f);
		}
	}
}
