#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;
struct FCompactPose;

/**
 * How the Meshy models hold things: a weapon is fixed inside a closed fist (never the other way round: a weapon that
 * points somewhere by itself while the hand does something else ends up beside, on top of or through the hand).
 *  - FHandle: where a hand goes on a weapon, in the weapon's own cm.
 *  - FWeaponGrip: one hand of one model closed round one handle, measured from the model's bones.
 *  - FWeaponHold: this frame's wish (where the weapon points / is, which hands are on it); UCreatureAnimInstance
 *    bends the wrists and arms to it after the clips.
 * Plain C++, unit tested (Tests/HandGripTests.cpp).
 */
struct FHandle
{
	FVector At = FVector::ZeroVector;             // the middle of the fist, on the handle's axis
	FVector Thumb = FVector::UpVector;            // along the handle, the way the thumb's side of the fist points
	FVector Knuckles = FVector::ForwardVector;    // across it: where the knuckles point (= away from the forearm)
	float Radius = 2.f;                           // half the handle's thickness
};

/** One hand of a model, measured in its bind pose (all in the hand bone's own frame and units). */
struct ANDROIDGAME2_API FFist
{
	struct FFinger
	{
		int32 Bone = INDEX_NONE;
		FQuat Closed = FQuat::Identity; // the bone's local rotation in the closed fist
		FQuat Askew = FQuat::Identity;  // the same round a handle lying CantDeg askew in it
	};

	bool bLeft = false;
	int32 Arm = INDEX_NONE, ForeArm = INDEX_NONE, Hand = INDEX_NONE; // mesh bones
	FVector Along = FVector::ForwardVector;  // wrist -> knuckles
	FVector Thumb = FVector::UpVector;       // to the thumb's side, square to Along
	FVector Palm = FVector::RightVector;     // out of the palm
	float PalmLen = 0.f;
	FVector Grip = FVector::ZeroVector;      // the middle of the handle in the closed fist
	TArray<FFinger> Fingers;
	float CantDeg = 0.f;

	bool IsValid() const { return Hand != INDEX_NONE && PalmLen > 0.f; }
	/** Radius: the handle's, in component units. FingerScale: the finger bones are shown this much smaller. CantDeg: see FWeaponGrip::Canted. */
	static FFist Measure(const FReferenceSkeleton& Ref, bool bLeft, float Radius, float FingerScale = 1.f, float CantDeg = 0.f);

	/** How far a joint bends for two phalanges to lie against a round handle, each touching it Tangent from the joint. */
	static float JointBendDeg(float Tangent, float HandleRadius);
	/** How far the first joint bends to lie against a handle whose axis is Ahead of it (along the hand) and Below it (out of the palm); OutTangent: where it touches. */
	static float FirstBendDeg(float Ahead, float Below, float HandleRadius, float& OutTangent);
};

struct ANDROIDGAME2_API FWeaponGrip
{
	FFist Fist;
	FHandle Handle;
	/** The weapon in the hand bone's frame (its scale included): the pivot's relative rotation and location. */
	FTransform WeaponInHand = FTransform::Identity;

	/** The same with a round handle lying askew in the fist: its thumb end leans this much towards the knuckles. */
	FTransform Canted(float CantDeg) const;

	/** WeaponScale: the weapon model's world scale; ModelScale: the skeletal mesh component's (cm per mesh unit). CantDeg: the most it is ever held askew. */
	static TSharedPtr<const FWeaponGrip> Make(const FReferenceSkeleton& Ref, bool bLeft, const FHandle& Handle, float WeaponScale, float ModelScale, float FingerScale = 1.f, float CantDeg = 0.f);
};
using FWeaponGripPtr = TSharedPtr<const FWeaponGrip>;

/** What the hands do with a weapon this frame. Directions and offsets are in the actor's frame (X forward, Z up). */
struct ANDROIDGAME2_API FWeaponHold
{
	FWeaponGripPtr Main;          // the hand the weapon is fixed in
	FWeaponGripPtr Other;         // the second hand on it (may be null)

	/** The weapon's wanted rotation, and how much the wrist follows it (0 = the clip's own hand decides). */
	FQuat Aim = FQuat::Identity;
	float Turn = 0.f;
	bool bFreeRoll = false;       // a round handle: only its direction counts
	float CantDeg = 0.f;          // the main hand holds it askew (FWeaponGrip::Canted; the weapon's pivot must be set to that)
	float MaxBendDeg = 65.f;      // the wrist gives up beyond this

	/** > 0: the whole arm reaches so that the weapon's origin is at the main shoulder + Offset (cm). */
	float Reach = 0.f;
	FVector Offset = FVector::ZeroVector;
	float Follow = 0.f;           // 0..1: Aim and Offset turn with the chest (leaning back in a kick)
	/** 0..1: the main hand goes up / down to the other hand's height (a bow drawn at the cheek). */
	float LevelWithOther = 0.f;

	/** 0..1: the main hand stays where the clip has it, but the elbow goes to MainElbow, so that the wrist can point the weapon there. */
	float Rebend = 0.f;

	/** The other hand: 0 = as the clip has it, 1 = on its handle, which it may slide along (weapon cm). */
	float OtherReach = 0.f;
	FVector SlideAxis = FVector::ZeroVector;
	float SlideMin = 0.f, SlideMax = 0.f;
	bool bOtherFreeRoll = false;
	bool bOtherKeepsTurn = false; // only its place changes, the clip turns it (the hand on a bow string)

	float MainFist = 0.f, OtherFist = 0.f;          // how closed the fists are
	FVector MainElbow = FVector(-0.4f, 0.5f, -1.f); // where the elbows point (right hand; the other side is mirrored)
	FVector OtherElbow = FVector(0.f, 0.35f, -1.f);

	// Set by UCreatureAnimInstance / its owner.
	FQuat ActorToMesh = FQuat::Identity;
	float ModelScale = 1.f;

	bool IsActive() const { return Main.IsValid() && Main->Fist.IsValid(); }
	/** Bends the pose to it (runs on the animation worker thread). */
	void Apply(FCompactPose& Pose) const;
	/** Where the elbow goes: a triangle of UpperLen / ForeLen from Shoulder to Wrist (moved into reach), bent towards Pole. */
	static FVector SolveElbow(const FVector& Shoulder, FVector& Wrist, float UpperLen, float ForeLen, const FVector& Pole);
};
