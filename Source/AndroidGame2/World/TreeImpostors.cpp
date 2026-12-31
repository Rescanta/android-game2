#include "World/TreeImpostors.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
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

bool FTreeImpostorRules::Wants3DWithHysteresis(const FVector& TargetCm, const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir, bool bCurrently3D, float NearMetres)
{
	const float DistM = bCurrently3D ? NearMetres + HysteresisMetres : NearMetres;
	const FVector To = TargetCm - EyeCm;
	if (To.SizeSquared() < FMath::Square(DistM * 100.f))
	{
		return true;
	}
	const float ConeDeg = bCurrently3D ? SniperConeDegrees + SniperHysteresisDegrees : SniperConeDegrees;
	return bSniperInHand && FVector::DotProduct(To.GetSafeNormal(), AimDir) > FMath::Cos(FMath::DegreesToRadians(ConeDeg));
}

int32 FTreeImpostorRules::PictureFor(const FString& MeshName)
{
	if (MeshName == TEXT("SM_OldTree"))
	{
		return 15;
	}
	// Order of the pictures (tools/build-tree-views.sh): Pine_1..5, Tree_1..5, TwistedTree_1..5, the old tree.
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

FString FTreeImpostorRules::FarMesh(int32 Picture)
{
	return Picture >= 0 && Picture < NumPictures ? FString::Printf(TEXT("/Game/Lake/Meshes/SM_TreeFar_%d.SM_TreeFar_%d"), Picture, Picture) : FString();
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

namespace TreeImpostorsLocal
{
	FTransform Hidden(const FTransform& T)
	{
		FTransform H = T;
		H.SetScale3D(T.GetScale3D() * UTreeImpostorComponent::HiddenScale);
		return H;
	}

	/** A scale-only change is done "in place" by a HISM: its cluster tree keeps the old (tiny) bounds, so a tree grown
	 *  back to full size was culled / LOD-ed as the speck it had been and vanished (user: "trees disappear, I walk
	 *  straight through them"). Rebuild the tree of each changed layer (async: the old one draws until it is ready). */
	void Refresh(UInstancedStaticMeshComponent* Layer)
	{
		if (UHierarchicalInstancedStaticMeshComponent* H = Cast<UHierarchicalInstancedStaticMeshComponent>(Layer))
		{
			H->BuildTreeIfOutdated(/*Async*/true, /*ForceUpdate*/true);
		}
		Layer->MarkRenderStateDirty();
	}
}

void UTreeImpostorComponent::SetGone(int32 Tree, bool bGone)
{
	if (!Trees.IsValidIndex(Tree) || Trees[Tree].bGone == bGone)
	{
		return;
	}
	FTree& T = Trees[Tree];
	T.bGone = bGone;
	if (T.ModelInstance != INDEX_NONE)
	{
		Models[T.Model]->UpdateInstanceTransform(T.ModelInstance, T.b3D && !bGone ? T.Transform : TreeImpostorsLocal::Hidden(T.Transform), true, false, true);
		TreeImpostorsLocal::Refresh(Models[T.Model]);
	}
	if (T.PictureInstance != INDEX_NONE)
	{
		Pictures[T.Picture]->UpdateInstanceTransform(T.PictureInstance, T.b3D || bGone ? TreeImpostorsLocal::Hidden(T.CardTransform) : T.CardTransform, true, false, true);
		TreeImpostorsLocal::Refresh(Pictures[T.Picture]);
	}
}

void UTreeImpostorComponent::Update(const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir)
{
	using TreeImpostorsLocal::Hidden;
	if (bFirst)
	{
		// Every tree gets its own instance in both layers once; from then on only their sizes change.
		bFirst = false;
		TArray<TArray<FTransform>> ModelT, PictureT;
		ModelT.SetNum(Models.Num());
		PictureT.SetNum(Pictures.Num());
		for (FTree& T : Trees)
		{
			T.b3D = FTreeImpostorRules::Wants3D(T.Transform.GetLocation() + FVector(0, 0, FTreeImpostorRules::TreeMiddleCm), EyeCm, bSniperInHand, AimDir, NearMetres);
			if (Models.IsValidIndex(T.Model) && Models[T.Model])
			{
				T.ModelInstance = Models[T.Model]->GetInstanceCount() + ModelT[T.Model].Num();
				ModelT[T.Model].Add(T.b3D ? T.Transform : Hidden(T.Transform));
			}
			if (Pictures.IsValidIndex(T.Picture) && Pictures[T.Picture])
			{
				T.PictureInstance = Pictures[T.Picture]->GetInstanceCount() + PictureT[T.Picture].Num();
				PictureT[T.Picture].Add(T.b3D ? Hidden(T.CardTransform) : T.CardTransform);
			}
		}
		for (int32 i = 0; i < Models.Num(); ++i)
		{
			if (Models[i] && ModelT[i].Num() > 0) { Models[i]->AddInstances(ModelT[i], false, true, false); }
		}
		for (int32 i = 0; i < Pictures.Num(); ++i)
		{
			if (Pictures[i] && PictureT[i].Num() > 0) { Pictures[i]->AddInstances(PictureT[i], false, true, false); }
		}
		for (const FTree& T : Trees)
		{
			const float Colour[] = { T.Leaves.R, T.Leaves.G, T.Leaves.B };
			for (const TPair<UInstancedStaticMeshComponent*, int32>& At : { TPair<UInstancedStaticMeshComponent*, int32>(Models.IsValidIndex(T.Model) ? Models[T.Model].Get() : nullptr, T.ModelInstance),
				TPair<UInstancedStaticMeshComponent*, int32>(Pictures.IsValidIndex(T.Picture) ? Pictures[T.Picture].Get() : nullptr, T.PictureInstance) })
			{
				if (At.Key && At.Value != INDEX_NONE && At.Key->NumCustomDataFloats == UE_ARRAY_COUNT(Colour))
				{
					At.Key->SetCustomData(At.Value, Colour, false);
				}
			}
		}
		for (const TArray<TObjectPtr<UInstancedStaticMeshComponent>>* Set : { &Models, &Pictures })
		{
			for (UInstancedStaticMeshComponent* Layer : *Set)
			{
				if (Layer && Layer->NumCustomDataFloats > 0) { Layer->MarkRenderStateDirty(); }
			}
		}
		Switched = Trees.Num();
		return;
	}
	TBitArray<> DirtyModel(false, Models.Num());
	TBitArray<> DirtyPicture(false, Pictures.Num());
	Switched = 0;
	for (FTree& T : Trees)
	{
		const bool b3D = FTreeImpostorRules::Wants3DWithHysteresis(T.Transform.GetLocation() + FVector(0, 0, FTreeImpostorRules::TreeMiddleCm), EyeCm, bSniperInHand, AimDir, T.b3D, NearMetres);
		if (b3D == T.b3D || T.bGone)
		{
			continue;
		}
		T.b3D = b3D;
		++Switched;
		if (T.ModelInstance != INDEX_NONE)
		{
			Models[T.Model]->UpdateInstanceTransform(T.ModelInstance, b3D ? T.Transform : Hidden(T.Transform), true, false, true);
			DirtyModel[T.Model] = true;
		}
		if (T.PictureInstance != INDEX_NONE)
		{
			Pictures[T.Picture]->UpdateInstanceTransform(T.PictureInstance, b3D ? Hidden(T.CardTransform) : T.CardTransform, true, false, true);
			DirtyPicture[T.Picture] = true;
		}
	}
	for (int32 i = 0; i < Models.Num(); ++i)
	{
		if (DirtyModel[i]) { TreeImpostorsLocal::Refresh(Models[i]); }
	}
	for (int32 i = 0; i < Pictures.Num(); ++i)
	{
		if (DirtyPicture[i]) { TreeImpostorsLocal::Refresh(Pictures[i]); }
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
