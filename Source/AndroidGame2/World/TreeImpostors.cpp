#include "World/TreeImpostors.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/FPSCharacter.h"

bool FTreeImpostorRules::Wants3D(const FVector& TargetCm, const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir, float NearMetres)
{
	const FVector To = TargetCm - EyeCm;
	if (To.SizeSquared() < FMath::Square(NearMetres * 100.f))
	{
		return true;
	}
	return bSniperInHand && FVector::DotProduct(To.GetSafeNormal(), AimDir) > FMath::Cos(FMath::DegreesToRadians(SniperConeDegrees));
}

int32 FTreeImpostorRules::PictureFor(const FString& MeshName)
{
	// Atlas order (tools/art/tree_cards.py via build-content.sh): Pine_1..5, Tree_1..5, TwistedTree_1..5.
	const TCHAR* Kinds[] = { TEXT("SM_QT_Pine_"), TEXT("SM_QT_Tree_"), TEXT("SM_QT_TwistedTree_") };
	for (int32 K = 0; K < 3; ++K)
	{
		if (MeshName.StartsWith(Kinds[K]))
		{
			const int32 N = FCString::Atoi(*MeshName.RightChop(FCString::Strlen(Kinds[K])));
			return N >= 1 && N <= 5 ? K * 5 + N - 1 : INDEX_NONE;
		}
	}
	return INDEX_NONE;
}

UTreeImpostorComponent::UTreeImpostorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	bTickInEditor = false;
}

void UTreeImpostorComponent::Init(const TArray<UInstancedStaticMeshComponent*>& InModels, const TArray<UInstancedStaticMeshComponent*>& InPictures, TArray<FTree>&& InTrees)
{
	Models.Reset();
	Pictures.Reset();
	for (UInstancedStaticMeshComponent* Model : InModels) { Models.Add(Model); }
	for (UInstancedStaticMeshComponent* Picture : InPictures) { Pictures.Add(Picture); }
	Trees = MoveTemp(InTrees);
	bFirst = true;
}

int32 UTreeImpostorComponent::Num3D() const
{
	int32 N = 0;
	for (const FTree& T : Trees)
	{
		N += T.b3D;
	}
	return N;
}

void UTreeImpostorComponent::Update(const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir)
{
	TBitArray<> DirtyModel(false, Models.Num());
	TBitArray<> DirtyPicture(false, Pictures.Num());
	for (FTree& T : Trees)
	{
		const bool b3D = FTreeImpostorRules::Wants3D(T.Transform.GetLocation() + FVector(0, 0, FTreeImpostorRules::TreeMiddleCm), EyeCm, bSniperInHand, AimDir);
		if (b3D != T.b3D || bFirst)
		{
			T.b3D = b3D;
			DirtyModel[T.Model] = true;
			DirtyPicture[T.Picture] = true;
		}
	}
	bFirst = false;
	TArray<FTransform> Scratch;
	for (int32 i = 0; i < Models.Num(); ++i)
	{
		if (!DirtyModel[i] || !Models[i])
		{
			continue;
		}
		Scratch.Reset();
		for (const FTree& T : Trees)
		{
			if (T.Model == i && T.b3D) { Scratch.Add(T.Transform); }
		}
		Models[i]->ClearInstances();
		Models[i]->AddInstances(Scratch, false, true, false);
	}
	for (int32 i = 0; i < Pictures.Num(); ++i)
	{
		if (!DirtyPicture[i] || !Pictures[i])
		{
			continue;
		}
		Scratch.Reset();
		for (const FTree& T : Trees)
		{
			if (T.Picture == i && !T.b3D) { Scratch.Add(T.CardTransform); }
		}
		Pictures[i]->ClearInstances();
		Pictures[i]->AddInstances(Scratch, false, true, false);
	}
}

void UTreeImpostorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Wait -= DeltaTime;
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const AFPSCharacter* Player = Cast<AFPSCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Cam || Wait > 0.f)
	{
		return;
	}
	const bool bSniper = Player && Player->GetArsenal().GetSpec().bScope;
	Wait = bSniper ? FTreeImpostorRules::SniperCheckInterval : FTreeImpostorRules::CheckInterval;
	Update(Cam->GetCameraLocation(), bSniper, Cam->GetCameraRotation().Vector());
}
