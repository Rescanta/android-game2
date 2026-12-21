#pragma once

#include "CoreMinimal.h"
#include "World/ChickenHutRules.h"

struct FLakeTerrain;

/**
 * The hut on chicken legs walks (plain C++, unit tested; driven by AChickenHut::Tick). Metres, lake coordinates
 * (FLakeTerrain), yaw in degrees as Unreal's (the hut's local +Y = its front, where its toes point, faces
 * (-sin Yaw, cos Yaw)).
 *
 * - FHutRoute: where the cabin is. It rests docked at its stair (which stays on the ground), then turns, walks along
 *   the meadow away from the stair, turns round, walks back, turns to face the lake and docks exactly where it was,
 *   so the stair meets the porch again. Forever.
 * - FHutGait: where the two feet are. A planted foot stays put on the ground; when the body has moved on (or turned)
 *   far enough from it, the foot is lifted in an arc and put down ahead, one foot at a time.
 * - SolveLeg: hip / knee / ankle joint turns so the ankle reaches a point (2-bone IK in the leg's plane, the knee
 *   bending backwards like a bird's).
 */
namespace ChickenHutWalk
{
	constexpr float WalkSpeed = 1.6f;      // m/s
	constexpr float TurnSpeed = 20.f;      // deg/s
	constexpr float DockRestSeconds = 40.f; // docked at the stair (time to climb in)
	constexpr float FirstRestSeconds = 30.f;
	constexpr float FarRestSeconds = 6.f;  // a pause at the far end of the walk
	/** The walk: along the meadow at the hut's shore distance, this far round the lake (radians), away from the stair. */
	constexpr float WalkAngle = 0.4f;
	constexpr int32 WalkPoints = 24;
	/** Trees / stones are kept off this band round the walk (metres either side of the path). */
	constexpr float CorridorHalfWidth = 8.f;

	constexpr float SwingSeconds = 0.9f;
	constexpr float LiftMetres = 1.4f;
	/** A foot steps once it is this far from where it should stand (walking / standing still). */
	constexpr float StepTriggerWalking = 0.8f;
	constexpr float StepTriggerStill = 0.25f;
	constexpr float StepTriggerYaw = 18.f;
	/** How far ahead of its neutral spot a foot is put down, in seconds of the body's speed. */
	constexpr float LeadSeconds = 0.8f;
	/** The body rides this much lower while walking (more reach for the legs). */
	constexpr float WalkCrouch = 0.3f;

	inline float ThighLength() { return ChickenHutRules::HipToKnee().Size(); }
	inline float ShinLength() { return ChickenHutRules::KneeToAnkle().Size(); }

	/** Yaw (degrees) that turns the hut's front (+Y) towards Dir. */
	inline float YawFacing(const FVector2D& Dir) { return FMath::RadiansToDegrees(FMath::Atan2(-Dir.X, Dir.Y)); }
	/** The hut's front direction for a yaw. */
	inline FVector2D FrontOf(float YawDeg)
	{
		const float R = FMath::DegreesToRadians(YawDeg);
		return FVector2D(-FMath::Sin(R), FMath::Cos(R));
	}
	/** Hut-local (X, Y) metres -> lake XY for a body at Pos turned by Yaw. */
	inline FVector2D ToWorld(const FVector2D& Pos, float YawDeg, const FVector2D& Local)
	{
		const float R = FMath::DegreesToRadians(YawDeg);
		const float C = FMath::Cos(R), S = FMath::Sin(R);
		return Pos + FVector2D(Local.X * C - Local.Y * S, Local.X * S + Local.Y * C);
	}

	/** Joint turns of one leg, each relative to its parent (hip: to the hut, knee: to the hip, ankle: to the knee). */
	struct FLegPose
	{
		FQuat Hip = FQuat::Identity;
		FQuat Knee = FQuat::Identity;
		/** The thigh + shin turn together (ankle's parent frame, hut-local). */
		FQuat Shin = FQuat::Identity;
		bool bReached = true;
	};
	/** Turn the leg so the ankle lands at AnkleFromHip (hut-local metres from the hip joint). */
	ANDROIDGAME2_API FLegPose SolveLeg(const FVector& AnkleFromHip);
	/** Where the ankle ends up for a pose (forward kinematics, for tests). */
	ANDROIDGAME2_API FVector AnkleOf(const FLegPose& Pose);

	class ANDROIDGAME2_API FHutRoute
	{
	public:
		enum class EPhase : uint8 { Rest, Turn, Walk };
		struct FStage
		{
			EPhase Phase = EPhase::Rest;
			float Seconds = 0.f;           // Rest
			float Yaw = 0.f;               // Turn: to this yaw
			TArray<FVector2D> Path;        // Walk: along these points
			bool bDocked = false;          // Rest at the stair
		};

		/** The hut's route on this map, starting docked at the stair (HutFrame). */
		static FHutRoute Make(const FLakeTerrain& Terrain);
		void Advance(float Dt);

		FVector2D GetPos() const { return Pos; }
		float GetYaw() const { return Yaw; }
		bool IsDocked() const;
		bool IsMoving() const;
		float GetTime() const { return Time; }
		const TArray<FStage>& GetStages() const { return Stages; }

	private:
		void Begin(int32 NewIndex);

		TArray<FStage> Stages;
		int32 Index = 0;
		float StageTime = 0.f;
		float Dist = 0.f;
		float Time = 0.f;
		FVector2D Pos = FVector2D::ZeroVector;
		float Yaw = 0.f;
		bool bFirstRest = true;
	};

	class ANDROIDGAME2_API FHutGait
	{
	public:
		struct FFoot
		{
			FVector Planted = FVector::ZeroVector;  // on the ground (metres, Z = ground height)
			float PlantedYaw = 0.f;
			FVector From = FVector::ZeroVector;
			FVector To = FVector::ZeroVector;
			float FromYaw = 0.f;
			float ToYaw = 0.f;
			float SwingT = -1.f;                    // < 0: planted
			FVector Pos = FVector::ZeroVector;      // where it is now (ground + lift)
			float Yaw = 0.f;
			float Curl = 0.f;                        // 0..1 toes curled (in the air)
			bool IsSwinging() const { return SwingT >= 0.f; }
		};

		/** Feet at their neutral spots under a body at Pos / Yaw. */
		void Reset(const FVector2D& Pos, float YawDeg, TFunctionRef<float(const FVector2D&)> Ground);
		/** Move the feet for the body now at Pos / Yaw (Dt seconds after the last call). */
		void Update(float Dt, const FVector2D& Pos, float YawDeg, TFunctionRef<float(const FVector2D&)> Ground);

		const FFoot& Foot(int32 I) const { return Feet[I]; }
		/** Height (metres) the hut's root should be at: on the ground between the feet, a little lower while walking. */
		float BodyZ() const { return BodyHeight; }
		/** 0..1 how much it is walking (eased). */
		float Walking() const { return WalkBlend; }
		/** Neutral foot spot (lake XY) of leg I (0 = left, X < 0) for a body at Pos / Yaw. */
		static FVector2D Neutral(int32 I, const FVector2D& Pos, float YawDeg);

	private:
		FFoot Feet[2];
		FVector2D LastPos = FVector2D::ZeroVector;
		FVector2D Velocity = FVector2D::ZeroVector;
		float BodyHeight = 0.f;
		float WalkBlend = 0.f;
		int32 NextFoot = 0;
	};
}
