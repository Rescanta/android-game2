#include "Enemy/MeshyModel.h"

#include "Enemy/CreatureAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"

USkeletalMesh* MeshyModel::Load(const TCHAR* Name)
{
	return LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Models/%s/SK_%s.SK_%s"), Name, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

FVector MeshyModel::BindLocation(const USkeletalMesh* Mesh, FName Bone)
{
	if (!Mesh)
	{
		return FVector::ZeroVector;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	FTransform T = FTransform::Identity;
	for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
	{
		T = T * Ref.GetRefBonePose()[i];
	}
	return T.GetLocation();
}

float MeshyModel::ForwardYaw(const USkeletalMesh* Mesh)
{
	const FVector Forward = (BindLocation(Mesh, TEXT("Front")) - BindLocation(Mesh, TEXT("Root"))).GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return 0.f;
	}
	return -90.f * FMath::RoundToFloat(FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)) / 90.f);
}

MeshyModel::FSpawned MeshyModel::Spawn(AActor* Owner, USceneComponent* Parent, const TCHAR* Name)
{
	FSpawned Out;
	USkeletalMesh* Mesh = Load(Name);
	if (!Mesh || !Owner || !Parent)
	{
		return Out;
	}
	Out.Yaw = ForwardYaw(Mesh);
	// Size in the model's own frame: turn the imported box by the yaw so X is across and Y front to back.
	const FVector Box = Mesh->GetImportedBounds().GetBox().GetSize();
	const bool bQuarter = FMath::Abs(FMath::Fmod(FMath::Abs(Out.Yaw), 180.f) - 90.f) < 1.f;
	Out.Size = bQuarter ? FVector(Box.X, Box.Y, Box.Z) : FVector(Box.Y, Box.X, Box.Z); // forward along the mesh's Y / X
	Out.Size = Out.Size.ComponentMax(FVector(1.f));

	USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(Owner);
	C->SetupAttachment(Parent);
	C->SetSkeletalMeshAsset(Mesh);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Models/%s/MI_%s.MI_%s"), Name, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); ++i)
		{
			C->SetMaterial(i, Mat);
		}
	}
	C->SetRelativeRotation(FRotator(0.f, Out.Yaw, 0.f));
	C->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	C->SetAnimInstanceClass(UCreatureAnimInstance::StaticClass());
	C->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->RegisterComponent();
	Out.Mesh = C;
	Out.Anim = Cast<UCreatureAnimInstance>(C->GetAnimInstance());
	if (Out.Anim)
	{
		Out.Anim->SetMeshYaw(Out.Yaw);
	}
	return Out;
}
