#include "Enemy/CreatureAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

FAnimInstanceProxy* UCreatureAnimInstance::CreateAnimInstanceProxy()
{
	return new FCreatureAnimProxy(this);
}

void UCreatureAnimInstance::CacheBindPose()
{
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const TArray<FTransform>& Local = Ref.GetRefBonePose();
	TArray<FTransform> CompSpace;
	CompSpace.SetNum(Local.Num());
	ParentBind.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i)
	{
		const int32 Parent = Ref.GetParentIndex(i);
		CompSpace[i] = Parent == INDEX_NONE ? Local[i] : Local[i] * CompSpace[Parent];
		ParentBind[i] = Parent == INDEX_NONE ? FQuat::Identity : CompSpace[Parent].GetRotation();
	}
}

UCreatureAnimInstance::FEdit& UCreatureAnimInstance::EditFor(FName Bone)
{
	static FEdit Dummy;
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const USkeletalMesh* Mesh = Comp ? Comp->GetSkeletalMeshAsset() : nullptr;
	const int32 Index = Mesh ? Mesh->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
	if (Index == INDEX_NONE)
	{
		Dummy = FEdit();
		return Dummy;
	}
	for (FEdit& E : Edits)
	{
		if (E.Bone == Index)
		{
			return E;
		}
	}
	FEdit& E = Edits.AddDefaulted_GetRef();
	E.Bone = Index;
	return E;
}

void UCreatureAnimInstance::BeginPose()
{
	for (FEdit& E : Edits)
	{
		E.Rotation = FQuat::Identity;
		E.bReplace = false;
	}
}

void UCreatureAnimInstance::SetRotation(FName Bone, const FRotator& ActorRot, bool bReplace)
{
	SetRotation(Bone, ActorRot.Quaternion(), bReplace);
}

void UCreatureAnimInstance::SetRotation(FName Bone, const FQuat& ActorRot, bool bReplace)
{
	if (ParentBind.Num() == 0)
	{
		CacheBindPose();
	}
	FEdit& E = EditFor(Bone);
	if (E.Bone == INDEX_NONE || !ParentBind.IsValidIndex(E.Bone))
	{
		return;
	}
	// Actor frame -> mesh component frame -> the parent's bind-pose frame (where the bone's local rotation lives).
	const FQuat InMesh = MeshToActor.Inverse() * ActorRot * MeshToActor;
	const FQuat& P = ParentBind[E.Bone];
	E.Rotation = (P.Inverse() * InMesh * P) * E.Rotation;
	E.bReplace |= bReplace;
}

void UCreatureAnimInstance::SetScale(FName Bone, const FVector& Scale)
{
	EditFor(Bone).Scale = Scale;
}

void UCreatureAnimInstance::SetReach(FName Bone, float Reach)
{
	EditFor(Bone).Reach = Reach;
}

// ------------------------------------------------------------------ proxy

void FCreatureAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	if (const UCreatureAnimInstance* A = Cast<UCreatureAnimInstance>(InAnimInstance))
	{
		Clip = A->Clip;
		ClipTime = A->ClipTime;
		Edits = A->Edits;
	}
}

bool FCreatureAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (Clip && Clip->GetPlayLength() > 0.f)
	{
		FAnimationPoseData Data(Output);
		Clip->GetAnimationPose(Data, FAnimExtractContext(double(FMath::Fmod(ClipTime, Clip->GetPlayLength())), false));
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const UCreatureAnimInstance::FEdit& E : Edits)
	{
		if (E.Bone == INDEX_NONE)
		{
			continue;
		}
		const FCompactPoseBoneIndex C = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(E.Bone));
		if (!C.IsValid())
		{
			continue;
		}
		FTransform& T = Output.Pose[C];
		if (E.bReplace)
		{
			T = Output.Pose.GetRefPose(C);
		}
		T.SetRotation((E.Rotation * T.GetRotation()).GetNormalized());
		T.SetScale3D(T.GetScale3D() * E.Scale);
		T.SetTranslation(T.GetTranslation() * E.Reach);
	}
	return true;
}
