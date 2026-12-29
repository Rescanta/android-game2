#include "World/GrassField.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/FPSCharacter.h"

FGrassPatchSpec FGrassFieldRules::Spec()
{
	FGrassPatchSpec S;
	S.CellM = CellM;
	S.NearDensity = S.FarDensity = Density;
	return S;
}

UGrassFieldComponent::UGrassFieldComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true; // laid out behind the menus (no TickInterval: the engine wouldn't wake it up)
	bTickInEditor = false;
}

void UGrassFieldComponent::Init(USceneComponent* AttachTo, UStaticMesh* Card, UMaterialInterface* InMaterial, FGrassCellGenerator InGenerator, const FVector2D& HalfM)
{
	Parent = AttachTo;
	Mesh = Card;
	Generator = MoveTemp(InGenerator);
	Material = UMaterialInstanceDynamic::Create(InMaterial, this);
	Material->SetScalarParameterValue(TEXT("FadeStart"), 1.e8f); // no outer edge
	Material->SetScalarParameterValue(TEXT("FadeEnd"), 2.e8f);
	const FVector2D Origin(GetOwner()->GetActorLocation() / 100.0);
	const FGrassPatchSpec Spec = FGrassFieldRules::Spec();
	FirstCell = Spec.CellOf(Origin - HalfM);
	const FIntPoint Cells = Spec.CellOf(Origin + HalfM) - FirstCell + FIntPoint(1, 1);
	NumTiles = FIntPoint(FMath::DivideAndRoundUp(Cells.X, FGrassFieldRules::CellsPerTile), FMath::DivideAndRoundUp(Cells.Y, FGrassFieldRules::CellsPerTile));
}

void UGrassFieldComponent::SetInner(UGrassRingComponent* InRing, float InStartM, float InEndM)
{
	Ring = InRing;
	if (Material)
	{
		Material->SetScalarParameterValue(TEXT("InStart"), InStartM * 100.f);
		Material->SetScalarParameterValue(TEXT("InEnd"), InEndM * 100.f);
	}
}

void UGrassFieldComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	for (UInstancedStaticMeshComponent* L : Tiles)
	{
		if (IsValid(L))
		{
			L->DestroyComponent();
		}
	}
	Tiles.Reset();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

bool UGrassFieldComponent::Build(double Seconds)
{
	constexpr int32 Per = FGrassFieldRules::CellsPerTile;
	const double Until = FPlatformTime::Seconds() + Seconds;
	while (!IsBuilt() && FPlatformTime::Seconds() < Until)
	{
		if (NextCell < Per * Per)
		{
			const FIntPoint Tile(NextTile % NumTiles.X, NextTile / NumTiles.X);
			Scratch.Reset();
			Generator(FirstCell + Tile * Per + FIntPoint(NextCell % Per, NextCell / Per), Scratch);
			for (const FGrassCandidate& G : Scratch)
			{
				Pending.Add(FTransform(FRotator(0.f, G.Yaw, 0.f), G.Location, FVector(G.Scale * FGrassFieldRules::Scale)));
			}
			++NextCell;
			continue;
		}
		if (Pending.Num() > 0)
		{
			UInstancedStaticMeshComponent* L = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			L->SetupAttachment(Parent);
			L->SetStaticMesh(Mesh);
			L->SetMaterial(0, Material);
			L->SetMobility(EComponentMobility::Movable);
			L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			L->SetCastShadow(false);
			L->RegisterComponent();
			L->AddInstances(Pending, false, true, false);
			Tiles.Add(L);
			Count += Pending.Num();
			Pending.Reset();
			ShownFor.Reset(); // the new tile must be hidden too
		}
		NextCell = 0;
		++NextTile;
	}
	return IsBuilt();
}

void UGrassFieldComponent::Show(APlayerController* PC, bool bShow)
{
	// Hidden per view, not by the components' own visibility: that would hand all of it to the renderer again at every look
	// through the scope (a stutter).
	bShown = bShow;
	ShownFor = PC;
	for (UInstancedStaticMeshComponent* L : Tiles)
	{
		if (bShow)
		{
			PC->HiddenPrimitiveComponents.RemoveSwap(L);
		}
		else
		{
			PC->HiddenPrimitiveComponents.AddUnique(L);
		}
	}
}

void UGrassFieldComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsBuilt())
	{
		Build(FGrassFieldRules::BudgetSeconds);
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}
	const AFPSCharacter* Player = Cast<AFPSCharacter>(PC->GetPawn());
	const bool bWant = ForceShown >= 0 ? ForceShown > 0 : (bEnabled && Player && Player->IsZoomedIn() && PC->GetViewTarget() == Player);
	if (bWant != bShown || ShownFor.Get() != PC)
	{
		Show(PC, bWant);
	}
	if (bShown && Ring.IsValid() && Ring->GetCenter() != Center)
	{
		Center = Ring->GetCenter();
		Material->SetVectorParameterValue(TEXT("FadeCenter"), FLinearColor(Center.X, Center.Y, Center.Z, 0.f));
	}
}
