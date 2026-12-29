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

UCreatureAnimInstance::FEdit& UCreatureAnimInstance::EditFor(FName Bone, TArray<FEdit>& List)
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
	for (FEdit& E : List)
	{
		if (E.Bone == Index)
		{
			return E;
		}
	}
	FEdit& E = List.AddDefaulted_GetRef();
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
	PostEdits.Reset();
}

void UCreatureAnimInstance::SetRotation(FName Bone, const FRotator& ActorRot, bool bReplace)
{
	SetRotation(Bone, ActorRot.Quaternion(), bReplace);
}

FQuat UCreatureAnimInstance::ToParentFrame(int32 Bone, const FQuat& ActorRot)
{
	// Actor frame -> mesh component frame -> the parent's bind-pose frame (where the bone's local rotation lives).
	const FQuat InMesh = MeshToActor.Inverse() * ActorRot * MeshToActor;
	const FQuat& P = ParentBind[Bone];
	return P.Inverse() * InMesh * P;
}

void UCreatureAnimInstance::SetRotation(FName Bone, const FQuat& ActorRot, bool bReplace)
{
	if (ParentBind.Num() == 0)
	{
		CacheBindPose();
	}
	FEdit& E = EditFor(Bone, Edits);
	if (E.Bone == INDEX_NONE || !ParentBind.IsValidIndex(E.Bone))
	{
		return;
	}
	E.Rotation = ToParentFrame(E.Bone, ActorRot) * E.Rotation;
	E.bReplace |= bReplace;
}

void UCreatureAnimInstance::SetPostRotation(FName Bone, const FRotator& ActorRot)
{
	if (ParentBind.Num() == 0)
	{
		CacheBindPose();
	}
	FEdit& E = EditFor(Bone, PostEdits);
	if (E.Bone == INDEX_NONE || !ParentBind.IsValidIndex(E.Bone))
	{
		return;
	}
	E.Rotation = ToParentFrame(E.Bone, ActorRot.Quaternion()) * E.Rotation;
}

void UCreatureAnimInstance::SetScale(FName Bone, const FVector& Scale)
{
	EditFor(Bone, Edits).Scale = Scale;
}

void UCreatureAnimInstance::SetReach(FName Bone, float Reach)
{
	EditFor(Bone, Edits).Reach = Reach;
}

FVector UCreatureAnimInstance::HipsTravel(const UAnimSequence* InClip) const
{
	const USkeleton* Bones = InClip ? InClip->GetSkeleton() : nullptr;
	const int32 Hips = Bones ? Bones->GetReferenceSkeleton().FindBoneIndex(TEXT("Hips")) : INDEX_NONE;
	if (Hips == INDEX_NONE)
	{
		return FVector::ZeroVector;
	}
	FTransform First, Last;
	InClip->GetBoneTransform(First, FSkeletonPoseBoneIndex(Hips), FAnimExtractContext(0.0, false), false);
	InClip->GetBoneTransform(Last, FSkeletonPoseBoneIndex(Hips), FAnimExtractContext(double(InClip->GetPlayLength()), false), false);
	return Last.GetTranslation() - First.GetTranslation();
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
		Overlay = A->Overlay;
		OverlayTime = A->OverlayTime;
		OverlayWeight = A->OverlayWeight;
		PostEdits = A->PostEdits;
		ClipTravel = A->ClipTravel;
		Holds[0] = A->Holds[0];
		Holds[1] = A->Holds[1];
	}
}

namespace CreatureAnimPose
{
	/** Clip pose at Time (clamped to the clip, not looped) into Pose. */
	static void Sample(UAnimSequence* Clip, float Time, FPoseContext& Pose)
	{
		Pose.ResetToRefPose();
		FAnimationPoseData Data(Pose);
		Clip->GetAnimationPose(Data, FAnimExtractContext(double(FMath::Clamp(Time, 0.f, Clip->GetPlayLength())), false));
	}

	static void Blend(FCompactPose& Into, const FCompactPose& Other, float Alpha)
	{
		for (const FCompactPoseBoneIndex I : Into.ForEachBoneIndex())
		{
			Into[I].BlendWith(Other[I], Alpha);
		}
	}
}

bool FCreatureAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (Clip && Clip->GetPlayLength() > 0.f)
	{
		FAnimationPoseData Data(Output);
		const float Time = FMath::Fmod(ClipTime, Clip->GetPlayLength());
		Clip->GetAnimationPose(Data, FAnimExtractContext(double(Time), false));
		if (!ClipTravel.IsZero())
		{
			const FBoneContainer& B = Output.Pose.GetBoneContainer();
			const FCompactPoseBoneIndex Hips = B.MakeCompactPoseIndex(FMeshPoseBoneIndex(B.GetReferenceSkeleton().FindBoneIndex(TEXT("Hips"))));
			if (Hips.IsValid())
			{
				Output.Pose[Hips].AddToTranslation(-ClipTravel * (Time / Clip->GetPlayLength()));
			}
		}
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	auto Compact = [&](int32 Bone) { return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bone)); };
	for (const UCreatureAnimInstance::FEdit& E : Edits)
	{
		const FCompactPoseBoneIndex C = E.Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Compact(E.Bone);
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
	}
	if (Overlay && OverlayWeight > 0.f && Overlay->GetPlayLength() > 0.f)
	{
		FPoseContext Action(Output);
		CreatureAnimPose::Sample(Overlay, OverlayTime, Action);
		CreatureAnimPose::Blend(Output.Pose, Action.Pose, OverlayWeight);
	}
	for (const UCreatureAnimInstance::FEdit& E : PostEdits)
	{
		const FCompactPoseBoneIndex C = E.Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Compact(E.Bone);
		if (C.IsValid())
		{
			FTransform& T = Output.Pose[C];
			T.SetRotation((E.Rotation * T.GetRotation()).GetNormalized());
		}
	}
	// Scales and reaches last: they hold under any clip (hidden wings, short arms).
	for (const UCreatureAnimInstance::FEdit& E : Edits)
	{
		const FCompactPoseBoneIndex C = E.Bone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Compact(E.Bone);
		if (C.IsValid())
		{
			FTransform& T = Output.Pose[C];
			T.SetScale3D(T.GetScale3D() * E.Scale);
			T.SetTranslation(T.GetTranslation() * E.Reach);
		}
	}
	for (const FWeaponHold& Hold : Holds)
	{
		Hold.Apply(Output.Pose);
	}
	return true;
}
