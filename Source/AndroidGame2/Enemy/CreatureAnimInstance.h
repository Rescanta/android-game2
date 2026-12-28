#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Enemy/HandGrip.h"
#include "CreatureAnimInstance.generated.h"

class UAnimSequence;

/**
 * Pose of a skinned enemy model, written from C++ every frame (no Animation Blueprint): an optional clip
 * (e.g. the Meshy "Running" animation) sampled at a time, then per-bone edits on top:
 *  - rotate a bone (and everything below it) about an axis given in the actor's frame (X forward, Z up),
 *    on top of the clip pose or replacing it (bReplace: start from the bind pose),
 *  - scale a bone (hide the wings, shrink fingers and nails),
 *  - move a bone closer to its parent (shorter arms).
 * An action clip (the giant's club swing, the archer's shot) can be laid over all of that with a weight (fading
 * in / out). Scales and reaches stay on top (the
 * wings stay hidden); SetPostRotation edits (feet on stones) go on after the overlay, and the hands on the weapons (SetHold)
 * last of all.
 */
UCLASS(Transient, NotBlueprintable)
class ANDROIDGAME2_API UCreatureAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	struct FEdit
	{
		int32 Bone = INDEX_NONE;   // mesh bone index
		FQuat Rotation = FQuat::Identity; // in the parent's bind-pose component frame (see SetRotation)
		bool bReplace = false;
		FVector Scale = FVector::OneVector;
		float Reach = 1.f;          // translation from the parent x Reach
	};

	/** Clip to sample (null: bind pose) at Time seconds (looped). */
	void SetClip(UAnimSequence* InClip, float InTime) { Clip = InClip; ClipTime = InTime; ClipTravel = FVector::ZeroVector; }
	/** The same for a clip whose hips travel (it was not made on the spot): Travel = HipsTravel(Clip), taken out again. */
	void SetClipInPlace(UAnimSequence* InClip, float InTime, const FVector& Travel) { SetClip(InClip, InTime); ClipTravel = Travel; }
	/** How far the hips are from where they started at the end of the clip (in their parent bone's frame). */
	FVector HipsTravel(const UAnimSequence* InClip) const;
	/** Clears last frame's rotations (scales and reaches are kept). */
	void BeginPose();
	/** Rotate Bone by ActorRot (actor frame). bReplace: ignore the clip for this bone. */
	void SetRotation(FName Bone, const FRotator& ActorRot, bool bReplace = false);
	void SetRotation(FName Bone, const FQuat& ActorRot, bool bReplace = false);
	/** Rotation applied after the overlay (e.g. foot placement), actor frame. */
	void SetPostRotation(FName Bone, const FRotator& ActorRot);
	/** Lay Clip at Time (seconds, clamped) over the pose with Weight (0 = off). */
	void SetOverlay(UAnimSequence* InClip, float Time, float Weight)
	{
		Overlay = Weight > 0.f ? InClip : nullptr;
		OverlayTime = Time;
		OverlayWeight = FMath::Clamp(Weight, 0.f, 1.f);
	}
	void SetScale(FName Bone, const FVector& Scale);
	void SetReach(FName Bone, float Reach);
	/** The hands on a weapon this frame (Slot 1: a second thing, held by the other hand). An empty hold lets go. */
	void SetHold(const FWeaponHold& Hold, int32 Slot = 0) { Holds[Slot] = Hold; }

	/** Yaw of the mesh component relative to the actor (the model's forward turned to the actor's +X). */
	void SetMeshYaw(float Degrees) { MeshToActor = FRotator(0.f, Degrees, 0.f).Quaternion(); }

	// Read by the proxy (worker thread) in PreUpdate.
	TObjectPtr<UAnimSequence> Clip;
	float ClipTime = 0.f;
	TArray<FEdit> Edits;
	TObjectPtr<UAnimSequence> Overlay;
	float OverlayTime = 0.f, OverlayWeight = 0.f;
	TArray<FEdit> PostEdits;
	FVector ClipTravel = FVector::ZeroVector;
	FWeaponHold Holds[2];

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

private:
	FEdit& EditFor(FName Bone, TArray<FEdit>& List);
	FQuat ToParentFrame(int32 Bone, const FQuat& ActorRot);
	/** Bind-pose component-space rotation of each bone's parent (cached once). */
	void CacheBindPose();
	TArray<FQuat> ParentBind;
	FQuat MeshToActor = FQuat::Identity;
};

/** Evaluates UCreatureAnimInstance's pose (runs on the animation worker thread). */
struct FCreatureAnimProxy : public FAnimInstanceProxy
{
	FCreatureAnimProxy() = default;
	explicit FCreatureAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	TObjectPtr<UAnimSequence> Clip;
	float ClipTime = 0.f;
	TArray<UCreatureAnimInstance::FEdit> Edits;
	TObjectPtr<UAnimSequence> Overlay;
	float OverlayTime = 0.f, OverlayWeight = 0.f;
	TArray<UCreatureAnimInstance::FEdit> PostEdits;
	FVector ClipTravel = FVector::ZeroVector;
	FWeaponHold Holds[2];
};
