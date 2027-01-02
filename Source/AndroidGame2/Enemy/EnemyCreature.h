#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/BowGiant.h"
#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyBrains.h"
#include "Enemy/FireBreath.h"
#include "Enemy/HandGrip.h"
#include "Game/CastleSurvivalRules.h"
#include "Game/LabyrinthFoes.h"
#include "Game/LevelPlan.h"
#include "Enemy/CreatureShape.h"
#include "EnemyCreature.generated.h"

/** Which Meshy clip moves the legs, and how fast it plays (plain numbers, unit tested). */
namespace CreatureAnimRules
{
	/** Ground speed (cm/s) at which each clip plays at 1x. */
	constexpr float RunClipSpeed = 650.f;
	/** The runner's own faster run (A_Swampling_RunFast: longer strides, quicker cycle, ~1.6x the run's pace). */
	constexpr float RunFastClipSpeed = 1000.f;
	constexpr float WalkClipSpeed = 300.f;
	/** Slower than this the walk clip is used (walking up at FCreatureBrain::WalkSpeed); faster, the run. */
	constexpr float WalkClipBelow = 550.f;
	/** A bigger body (BodyScale) takes longer steps, and it changes from a walk to a run only at a higher speed (by nature the
	 *  square root of its size: the boss brute strides where a man would run). */
	inline bool PlaysWalk(float Speed, float Scale) { return Speed < WalkClipBelow * FMath::Sqrt(Scale); }
	inline float ClipRate(float Speed, float Scale, bool bWalk) { return Speed / ((bWalk ? WalkClipSpeed : RunClipSpeed) * Scale); }
	/** Swampling (spear creature, brute, runner) bind pose has arms splayed ~39 deg out; tuck upper arm to a natural
	 *  shoulder-to-elbow angle (~18 deg) and forearm straight down (~4 deg), matching the relaxed "no pose" model. */
	constexpr float SpearUpperArmTuckDeg = 21.f;
	constexpr float SpearForeArmTuckDeg = 14.f;
	inline float ArmTuckDeg(EEnemyKind Kind) { return Kind == EEnemyKind::Spear ? SpearUpperArmTuckDeg : 0.f; }
	inline float ForeArmTuckDeg(EEnemyKind Kind) { return Kind == EEnemyKind::Spear ? SpearForeArmTuckDeg : 0.f; }
	/** Actor-space upper-arm rotation: tuck inward from bind pose first (Side -1 left, +1 right), then pitch forward/back. */
	inline FQuat UpperArmRotation(float PitchDeg, float Side, float TuckDeg)
	{
		const FQuat Tuck(FVector::ForwardVector, FMath::DegreesToRadians(-Side * TuckDeg));
		return FRotator(PitchDeg, 0.f, 0.f).Quaternion() * Tuck;
	}
	/** Actor-space forearm rotation (compensated for UpperTuckDeg so elbow pitch bends straight forward, never outward). */
	inline FQuat ForeArmRotation(float PitchDeg, float Side, float UpperTuckDeg, float ForeTuckDeg)
	{
		const FQuat UpperTuck(FVector::ForwardVector, FMath::DegreesToRadians(-Side * UpperTuckDeg));
		const FQuat ForeTuck(FVector::ForwardVector, FMath::DegreesToRadians(-Side * ForeTuckDeg));
		return UpperTuck.Inverse() * FRotator(PitchDeg, 0.f, 0.f).Quaternion() * UpperTuck * ForeTuck;
	}
}

/**
 * Where the hands go on the enemies' weapons (weapon cm; HandGrip.h closes the fists round them). The hand pivots:
 * spear, axe and club along +Z (the axe's edge +X), the bow upright along X with its string towards +Z.
 */
namespace WeaponGripRules
{
	const FHandle Spear{ FVector::ZeroVector, FVector::UpVector, FVector::ForwardVector, 1.6f };
	/** Thrown from above the head: the thumb's side towards the butt, as a javelin is held. */
	const FHandle SpearOverhand{ FVector::ZeroVector, FVector::DownVector, FVector::ForwardVector, 1.6f };
	const FHandle Club{ FVector::ZeroVector, FVector::UpVector, FVector::ForwardVector, 3.5f };
	const FHandle Axe{ FVector::ZeroVector, FVector::UpVector, FVector::ForwardVector, 3.2f };
	const FHandle Bow{ FVector::ZeroVector, FVector::ForwardVector, FVector::DownVector, 3.4f };
	/** The fingers on the string, at the arrow's end; they pull it back along +Z. */
	const FHandle BowString{ FVector(0.f, 0.f, 18.f), FVector::ForwardVector, FVector::DownVector, 0.8f };
	const FHandle Drumstick{ FVector(0.f, 0.f, 3.5f), FVector::DownVector, FVector::ForwardVector, 1.6f };
	constexpr float MaxPull = 62.f;
	/** The second hand holds a haft at least this far from the first (weapon cm). */
	constexpr float HandsApart = 13.f;
	/** Carried, a bow is turned this much (towards his body) so that its string runs beside the forearm, not through it. */
	constexpr float BowCarryYaw = -52.f;
	/** A spear pointing forward lies askew in the fist (its tip towards the knuckles), so the wrist needn't bend all the way. */
	constexpr float SpearCantDeg = 18.f;
	/** The club leans out to the right, off his face. */
	constexpr float ClubRollDeg = 14.f;
	/** The boss brute's axe, carried upright beside his head, clear of his face: from the right shoulder (cm at body scale 1), and its lean to the right. */
	const FVector BossAxeAt(30.f, 9.f, -36.f);
	constexpr float BossAxeRollDeg = 20.f;
}

class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class USkeletalMeshComponent;
class UAnimSequence;
class UCreatureAnimInstance;

/**
 * The creature (from the user's concept picture): olive-green scaly skin, huge round eyes, big ears, a wide
 * grin full of pointed teeth. Built from primitives and animated procedurally (walk cycle, attacks, fall).
 * Getting hit makes it pull a surprised, wide-eyed face. Shots to the head do double damage.
 * The same body comes in four kinds (SetKind before it finishes spawning):
 *  - Spear: throws a spear, draws a second from its back and stabs (FCreatureBrain).
 *  - Archer: bow in the left hand, quiver of arrows at its side; stands and shoots (FArcherBrain).
 *  - Giant: 4-8 m tall (random), grey, with a spiked club it smashes down (FGiantBrain).
 *  - Flyer: big bat wings as long as itself and hand-sized curved claws; flies 4-22 m up and swoops (FFlyerBrain).
 */
/**
 * Foot placement on uneven ground (plain C++, unit tested): given the ground height under each foot and the floor the
 * capsule stands on (all world cm), how far to lower the body (Drop <= 0, so the lower foot reaches its ground even
 * when the capsule rides up on a stone) and how far to lift each foot (>= 0). A lift is made by bending the knee:
 * thigh forward by KneeBend, shin back by twice that, which keeps the foot under the hip.
 */
struct ANDROIDGAME2_API FFootPlacement
{
	float Drop = 0.f;
	float Lift[2] = { 0.f, 0.f };

	static FFootPlacement Solve(float GroundL, float GroundR, float CapsuleFloor, float MaxStep)
	{
		FFootPlacement F;
		F.Drop = FMath::Clamp(FMath::Min(GroundL, GroundR) - CapsuleFloor, -MaxStep, 0.f);
		const float Feet = CapsuleFloor + F.Drop;
		F.Lift[0] = FMath::Clamp(GroundL - Feet, 0.f, MaxStep);
		F.Lift[1] = FMath::Clamp(GroundR - Feet, 0.f, MaxStep);
		return F;
	}
	/** Thigh angle (degrees) that lifts the foot by Lift with thigh and shin both SegmentLength long. */
	static float KneeBendDegrees(float Lift, float SegmentLength)
	{
		if (SegmentLength <= 1.f || Lift <= 0.f)
		{
			return 0.f;
		}
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(1.f - Lift / (2.f * SegmentLength), 0.f, 1.f)));
	}
};

/**
 * Giant jumping over a big stone (plain C++, unit tested): the user's Meshy clip A_Titan_Jump ("Jump Over Obstacle",
 * made in place at import: the hips keep only their rise). It starts when a big stone lies on the giant's path so
 * that he reaches it as he is in the air (TakeoffS..LandS seconds ahead at his speed), across about his feet's width.
 */
struct ANDROIDGAME2_API FGiantJump
{
	static constexpr float StoneRadiusCm = 70.f;  // big stones are ~1.1-1.4 m across
	static constexpr float ReachMinS = 0.2f;      // the stone is reached this soon at the earliest...
	static constexpr float ReachMaxS = 0.45f;     // ...and at the latest (the feet are up around then)
	static constexpr float CooldownS = 1.2f;

	/** Pos / Forward / Stone in world cm (2D); HeightCm = the giant's height. */
	static bool StoneAhead(const FVector2D& Pos, const FVector2D& Forward, float SpeedCmS, const FVector2D& Stone, float HeightCm)
	{
		if (SpeedCmS < 100.f)
		{
			return false;
		}
		const FVector2D F = Forward.GetSafeNormal();
		const FVector2D To = Stone - Pos;
		const float Along = FVector2D::DotProduct(To, F) - StoneRadiusCm;
		const float Side = FMath::Abs(FVector2D::CrossProduct(F, To));
		const float Seconds = Along / SpeedCmS;
		return Seconds >= ReachMinS && Seconds <= ReachMaxS && Side <= StoneRadiusCm + HeightCm * 0.12f;
	}
	/** The clip at Seconds into the jump, faded in / out at the ends. */
	static float Weight(float Seconds, float ClipLength)
	{
		if (Seconds < 0.f || Seconds > ClipLength)
		{
			return 0.f;
		}
		return FMath::Min(FMath::SmoothStep(0.f, 0.08f, Seconds), 1.f - FMath::SmoothStep(ClipLength - 0.15f, ClipLength, Seconds));
	}
};

/**
 * The user's Meshy action clips laid over the coded pose (plain C++, unit tested): which moment of the clip to show
 * and how strongly, from the brain's state and progress.
 *  - Giant (A_Titan_Attack, 2.8 s two-handed overhead smash): the club is up by RaisedS and lands at LandS; the
 *    windup plays 0..RaisedS, the smash RaisedS..LandS (so the club lands as the hit is dealt), the recovery the
 *    rest, sped up to fit. Fades in at the start of the windup and out at the end of the recovery.
 *  - Archer (A_Grimwing_Shoot, 1 s: reach back for an arrow, nock, raise the bow to the left, draw): the draw plays
 *    the whole clip (it looses at full draw), then the nock fades back to the coded pose. The shot is side-on (bow
 *    arm to the creature's left), so the body turns ArcherTurnDeg while it shoots.
 *  - Boss brute with the axe (the user's file): A_Swampling_AxeChop (overhead chop, standing still) and
 *    A_Swampling_AxeLeap (the same blow out of a jump: his pounce), see AxeChop / AxeLeap.
 *  - Bow giant: A_BowGiant_ShootNear (quick) and _ShootFar (slow, long range), see BowGiant.
 *  - Spear creature + archer dying (A_Swampling_Death / _DeathForward, A_Grimwing_Death) instead of toppling over stiffly.
 */
struct ANDROIDGAME2_API FActionClip
{
	float Time = 0.f;   // seconds into the clip
	float Weight = 0.f; // 0 = coded pose only, 1 = clip only
	float TurnDeg = 0.f; // extra model yaw (archer side-on)

	static constexpr float GiantRaisedS = 57.f / 60.f;
	static constexpr float GiantLandS = 67.f / 60.f;
	static constexpr float ArcherTurnDeg = 90.f;

	/**
	 * Which way the club points as the user's clip swings it (the line from the left hand to the right one in it): its tilt
	 * (0 = upright, + = back over the shoulder, -90 = pointing forward), always straight ahead of him, never to a side. The
	 * wrists alone can't tell: they twist through the swing, and the club, fixed in the fist, came down to his left.
	 */
	static constexpr float GiantLandPitch = -104.f; // the thick end on the ground
	static float GiantClubPitch(float Time)
	{
		static constexpr float Keys[][2] = { { 0.f, -35.f }, { 20.f, -30.f }, { 28.f, 28.f }, { 36.f, 53.f }, { 44.f, 75.f }, { 50.f, 90.f }, { 57.f, 85.f }, { 60.f, 72.f },
			{ 64.f, -20.f }, { 67.f, GiantLandPitch }, { 105.f, GiantLandPitch }, { 140.f, -35.f } };
		const float F = Time * 60.f; // clip frame
		for (int32 i = 1; i < UE_ARRAY_COUNT(Keys); ++i)
		{
			if (F < Keys[i][0])
			{
				return FMath::Lerp(Keys[i - 1][1], Keys[i][1], FMath::Clamp((F - Keys[i - 1][0]) / (Keys[i][0] - Keys[i - 1][0]), 0.f, 1.f));
			}
		}
		return Keys[UE_ARRAY_COUNT(Keys) - 1][1];
	}
	/** His hands come down a little left of his middle: the club points this much to the right then, so that it lands right in front. */
	static constexpr float GiantLandYaw = 4.f;
	static float GiantClubYaw(float Time)
	{
		const float F = Time * 60.f;
		return GiantLandYaw * FMath::SmoothStep(60.f, 67.f, F) * (1.f - FMath::SmoothStep(105.f, 140.f, F));
	}

	/** While the club is down his right elbow points down and back (in the clip outwards: the wrist couldn't bend that far). */
	static float GiantRebend(float Time)
	{
		const float F = Time * 60.f;
		return FMath::SmoothStep(64.f, 67.f, F) * (1.f - FMath::SmoothStep(105.f, 140.f, F));
	}

	static FActionClip Giant(FGiantBrain::EState State, float Progress, float ClipLength)
	{
		FActionClip A;
		const float P = FMath::Clamp(Progress, 0.f, 1.f);
		switch (State)
		{
		case FGiantBrain::EState::Windup:
			A.Time = P * GiantRaisedS;
			A.Weight = FMath::SmoothStep(0.f, 0.25f, P);
			break;
		case FGiantBrain::EState::Smash:
			A.Time = FMath::Lerp(GiantRaisedS, GiantLandS, P);
			A.Weight = 1.f;
			break;
		case FGiantBrain::EState::Recover:
			A.Time = FMath::Lerp(GiantLandS, FMath::Max(ClipLength, GiantLandS), P);
			A.Weight = 1.f - FMath::SmoothStep(0.8f, 1.f, P);
			break;
		default:
			break;
		}
		return A;
	}

	/** Death (A_Swampling_Death 3.5 s backwards / _DeathForward 2.2 s on its face, A_Grimwing_Death 4.4 s): plays once from the moment of
	 * death and stays on its last frame (lying on the ground), faded in quickly from the pose it died in. */
	static FActionClip Death(float SecondsDead, float ClipLength)
	{
		FActionClip A;
		A.Time = FMath::Clamp(SecondsDead, 0.f, ClipLength);
		A.Weight = FMath::SmoothStep(0.f, 0.2f, SecondsDead);
		return A;
	}

	/** Boss brute, chop: the axe is raised while he winds up and is on the ground (AxeLandS) as the blow is dealt. */
	static constexpr float AxeStartS = 12.f / 60.f;
	static constexpr float AxeUpS = 58.f / 60.f;
	static constexpr float AxeLandS = 66.f / 60.f;
	static constexpr float AxeDoneS = 140.f / 60.f;
	static FActionClip AxeChop(FCreatureBrain::EState State, float Progress)
	{
		FActionClip A;
		const float P = FMath::Clamp(Progress, 0.f, 1.f);
		switch (State)
		{
		case FCreatureBrain::EState::StabWindup:
			A.Time = P < 0.75f ? FMath::Lerp(AxeStartS, AxeUpS, P / 0.75f) : FMath::Lerp(AxeUpS, AxeLandS, (P - 0.75f) / 0.25f);
			A.Weight = FMath::SmoothStep(0.f, 0.2f, P);
			break;
		case FCreatureBrain::EState::Stab:
			A.Time = FMath::Lerp(AxeLandS, AxeLandS + 6.f / 60.f, P);
			A.Weight = 1.f;
			break;
		case FCreatureBrain::EState::Recover:
			A.Time = FMath::Lerp(AxeLandS + 6.f / 60.f, AxeDoneS, P);
			A.Weight = 1.f - FMath::SmoothStep(0.6f, 1.f, P);
			break;
		default:
			break;
		}
		return A;
	}

	/** Boss brute, the pounce: Air = 0..1 through the flight (the axe strikes as he lands), then Landed seconds after. */
	static constexpr float LeapOffS = 99.f / 60.f;
	static constexpr float LeapLandS = 148.f / 60.f;
	static constexpr float LeapDoneS = 212.f / 60.f;
	static constexpr float LeapRecoverSeconds = 0.8f;
	static FActionClip AxeLeap(float Air, float Landed)
	{
		FActionClip A;
		if (Landed < 0.f)
		{
			const float P = FMath::Clamp(Air, 0.f, 1.f);
			A.Time = FMath::Lerp(LeapOffS, LeapLandS, P);
			A.Weight = FMath::SmoothStep(0.f, 0.12f, P);
			return A;
		}
		const float P = FMath::Clamp(Landed / LeapRecoverSeconds, 0.f, 1.f);
		A.Time = FMath::Lerp(LeapLandS, LeapDoneS, P);
		A.Weight = 1.f - FMath::SmoothStep(0.7f, 1.f, P);
		return A;
	}

	/**
	 * Bow giant: the draw plays the clip up to the loose, then the arm comes down. Both shots are side-on (bow arm out to
	 * his left: TurnDeg brings it round to the target). bFar: which of the two clips.
	 */
	static constexpr float BowNearLooseS = 1.f;             // the quick clip ends at full draw
	static constexpr float BowNearTurnDeg = 90.f;
	static constexpr float BowFarStartS = 60.f / 60.f;      // reaching for the arrow
	static constexpr float BowFarLooseS = 358.f / 60.f;
	static constexpr float BowFarEndS = 470.f / 60.f;
	static constexpr float BowFarTurnDeg = 59.f;
	/** The small archer: the part of the draw in which the arrow goes onto the string (0..1 of it). */
	static constexpr float ArcherNockFrom = 0.45f;
	static constexpr float ArcherNockTo = 0.58f;
	/** The string hand holds the arrow on the string from these moments on (seconds into each clip). */
	static constexpr float BowNearNockS = 32.f / 60.f;
	static constexpr float BowFarNockS = 175.f / 60.f;
	/** When the bow giant's death clip brings him down: the bow falls with him. */
	static constexpr float BowFallFromS = 98.f / 60.f;
	static constexpr float BowFallToS = 150.f / 60.f;
	static FActionClip BowGiant(FBowGiantBrain::EState State, float Progress)
	{
		FActionClip A;
		const float P = FMath::Clamp(Progress, 0.f, 1.f);
		switch (State)
		{
		case FBowGiantBrain::EState::DrawNear:
			A.Time = P * BowNearLooseS;
			A.Weight = FMath::SmoothStep(0.f, 0.2f, P);
			A.TurnDeg = BowNearTurnDeg * A.Weight;
			break;
		case FBowGiantBrain::EState::LooseNear:
			A.Time = BowNearLooseS;
			A.Weight = 1.f - FMath::SmoothStep(0.25f, 1.f, P);
			A.TurnDeg = BowNearTurnDeg * A.Weight;
			break;
		case FBowGiantBrain::EState::DrawFar:
			A.Time = FMath::Lerp(BowFarStartS, BowFarLooseS, P);
			A.Weight = FMath::SmoothStep(0.f, 0.12f, P);
			A.TurnDeg = BowFarTurnDeg * A.Weight;
			break;
		case FBowGiantBrain::EState::LooseFar:
			A.Time = FMath::Lerp(BowFarLooseS, BowFarEndS, P);
			A.Weight = 1.f - FMath::SmoothStep(0.6f, 1.f, P);
			A.TurnDeg = BowFarTurnDeg * A.Weight;
			break;
		default:
			break;
		}
		return A;
	}

	static FActionClip Archer(FArcherBrain::EState State, float Progress, float ClipLength)
	{
		FActionClip A;
		const float P = FMath::Clamp(Progress, 0.f, 1.f);
		switch (State)
		{
		case FArcherBrain::EState::Draw:
			A.Time = P * ClipLength;
			A.Weight = FMath::SmoothStep(0.f, 0.15f, P);
			A.TurnDeg = ArcherTurnDeg * FMath::SmoothStep(0.f, 0.3f, P);
			break;
		case FArcherBrain::EState::Nock:
			A.Time = ClipLength;
			A.Weight = 1.f - FMath::SmoothStep(0.f, 0.6f, P);
			A.TurnDeg = ArcherTurnDeg * A.Weight;
			break;
		default:
			break;
		}
		return A;
	}
};

/**
 * Where a 3D model's head is, for headshots: an ellipsoid in the model's own space (as modelled, bind pose), carried by
 * Bone. The models' physics assets have no body for the head at all (only a few big ones: the chest's covers it), so
 * a shot counts as a headshot when its line passes through this. Measured from the meshes (test Enemy.Headshots).
 */
struct ANDROIDGAME2_API FCreatureHead
{
	const TCHAR* Model;
	const TCHAR* Bone;
	FVector Centre;
	FVector Radii;

	/** nullptr = unknown model. */
	static const FCreatureHead* Find(const FString& Model);
	/** Does the line From -> To (the model's own space) pass through it? */
	bool IsCrossedBy(const FVector& From, const FVector& To) const;
};

/**
 * MULTIPLAYER: what a creature is, sent once to the joining phone, which builds the same body from it (Enemy/EnemyCreatureNet.cpp).
 * Everything that only the host needs (damage, speeds of the brain ...) isn't in it.
 */
USTRUCT()
struct FCreatureLook
{
	GENERATED_BODY()
	UPROPERTY() bool bSet = false;
	UPROPERTY() uint8 Kind = 0;
	UPROPERTY() uint8 Variant = 0;
	UPROPERTY() uint8 LabyrinthFoe = 0;
	UPROPERTY() uint8 Flags = 0;
	UPROPERTY() float GiantMetres = 0.f;
	UPROPERTY() float WingScale = 1.f;
	enum EFlag : uint8 { BigWings = 1, Swift = 2, Fire = 4, Boss = 8, Castle = 16, MeleeOnly = 32 };
};

/** MULTIPLAYER: what it is doing now; the joining phone's copy plays it with its own timers. */
USTRUCT()
struct FCreatureShow
{
	GENERATED_BODY()
	/** The state of its kind's brain. */
	UPROPERTY() uint8 State = 0;
	UPROPERTY() uint8 Flags = 0;
	/** FFireBreath::EState. */
	UPROPERTY() uint8 Fire = 0;
	/** The rock in a giant's hands: its size x 20 (0 = none). */
	UPROPERTY() uint8 Stone = 0;
	UPROPERTY() FVector_NetQuantizeNormal Aim = FVector::ForwardVector;
	enum EFlag : uint8 { Pounce = 1, Landed = 2, Stoop = 4, Jump = 8, AtGate = 16 };
	bool operator==(const FCreatureShow& O) const { return State == O.State && Flags == O.Flags && Fire == O.Fire && Stone == O.Stone && Aim.Equals(O.Aim, 0.02f); }
};

UCLASS()
class ANDROIDGAME2_API AEnemyCreature : public AEnemyBase
{
	GENERATED_BODY()

public:
	AEnemyCreature();

	/**
	 * Spear (default), Archer, Giant or Flyer. Call before FinishSpawning (sizes the capsule, sets health).
	 * GiantHeightMetres: how tall a giant is (SpawnRules::GiantMinHeight..GiantMaxHeight); health follows it.
	 */
	void SetKind(EEnemyKind NewKind, float GiantHeightMetres = 6.f);
	/** Spear creature only (after SetKind, before FinishSpawning): a brute or a runner (VariantRules). */
	void SetVariant(EEnemyVariant NewVariant);
	EEnemyVariant GetVariant() const { return Variant; }
	/** Walk / run speed x this (spear creatures by variant: VariantRules; every other kind 1). */
	float GetSpeedFactor() const { return Kind == EEnemyKind::Spear && !bCastleBossBrute ? VariantRules::SpeedFactor(Variant) * PaceFactor : 1.f; }
	/** It runs (alerted) instead of walking up: spear creature, giant. */
	bool IsRunning() const { return Kind == EEnemyKind::Giant ? bGiantRuns : Brain.IsRunning(); }
	const FCreatureBrain& GetSpearBrain() const { return Brain; }
	/** Paces to and fro there meanwhile (TickPatrol). */
	virtual void WaitToSee() override;
	/** Flyer: carries this enemy under it and drops it near the player (PassengerDropRange). */
	void CarryPassenger(AEnemyBase* InPassenger);
	AEnemyBase* GetPassenger() const { return Passenger.Get(); }
	/** A carrier lets its passenger go this close to its target (cm, horizontally). */
	static constexpr float PassengerDropRange = 1300.f;
	/** ...throwing it so it lands this far short of the target (cm). */
	static constexpr float PassengerLandShort = 350.f;
	/** Where a thrown passenger is let go at (velocity, cm/s): lands LandShort short of Target from FallHeight above the ground. */
	static FVector PassengerThrow(const FVector& From, const FVector& Target, float FallHeightCm);
	/** Screenshots (-lakeshots): freeze the giant / archer brain in a state (EState as uint8) at a progress 0..1. */
	/** The club / the axe has just come down (for pictures and tests). */
	bool IsBlowLanding() const
	{
		return Kind == EEnemyKind::Giant ? GiantBrain.State == FGiantBrain::EState::Recover && GiantBrain.Progress() < 0.1f
			: Brain.State == FCreatureBrain::EState::Stab && Brain.Progress() > 0.5f;
	}
	void HoldActionForShots(uint8 State, float Progress);
	/** ...as if walking / running at Speed (cm/s), Phase (0..1) through the leg clip. */
	void HoldGaitForShots(float Speed, float Phase) { HeldSpeed = Speed; HeldPhase = Phase; }
	/** Giant held Seconds into a jump over a stone (screenshots). */
	/** Screenshots: a giant with a rock lifted over his head. */
	void HoldStoneForShots();
	void HoldJumpForShots(float Seconds) { bHeldForShots = true; JumpTime = Seconds; }
	/** Flyer held at a specific wingbeat phase & bank angle (screenshots). */
	void HoldFlyerPhaseForShots(float PhaseRad, FFlyerBrain::EState State = FFlyerBrain::EState::Fly, float BankDeg = 0.f);
	static float MaxHealthFor(EEnemyKind K);
	/** Size multiplier over the normal creature (1, or a giant's height / HeightCm). */
	float GetBodyScale() const { return BodyScale; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FVector GetAimPoint() const override;
	/** The middle of the 3D model's head as it is held now, world (the aim point if there is no model). */
	FVector GetHeadCentre() const;

	/** 0..1 how surprised the face currently looks. */
	float GetSurprise() const { return Surprise; }
	const FCreatureBrain& GetBrain() const { return Brain; }
	const FFlyerBrain& GetFlyerBrain() const { return FlyerBrain; }
	/**
	 * SURVIVAL: a spear creature of that level's group: no spear to throw (melee only), health and damage scaled
	 * (SurvivalRules::HealthScale / Damage). Call before FinishSpawning, after SetKind.
	 */
	void MakeSurvivor(int32 Level);
	/** SURVIVAL 2: full spear creature (throws spear + melee) scaled by wave (+10% HP, +1% min +1 dmg). */
	void MakeSurvival2(int32 Wave);
	/** BIG CASTLE: with spear or bow, scaled by the wave (BigCastleRules; after SetKind). */
	void MakeBigCastle(int32 Wave);
	bool IsMeleeOnly() const { return bMeleeOnly; }
	float GetStabDamage() const { return StabDamage; }
	float GetArrowDamage() const { return ArrowDamage; }
	/**
	 * CASTLE DEFENCE: a flying creature coming over the North mountains.
	 * bInBigWings = true creates the big-winged variant (2x wings, ~20% more damage, more durable, improved multi-bone
	 * wingbeat animation). bSwift = a SWIFT wave's: big wings to look at only (IsBigWings false: half a small-winged
	 * one's health and damage, never grabs), 1.5x speed. Call before FinishSpawning, after SetKind(EEnemyKind::Flyer).
	 */
	void MakeCastleFlyer(bool bInBigWings, int32 Wave, float InApproachOffsetY = 0.f, bool bSwift = false);
	/** The same as rolled for a wave (RollWave), with its height. */
	void MakeCastleFlyer(const CastleSurvivalRules::FCastleFlyerSpawn& Spec, int32 Wave);
	bool IsSwiftFlyer() const { return bSwiftFlyer; }
	/** CASTLE DEFENCE days 7 and 8: the first creature of the game (built in code, with the face from the user's picture;
	 *  never the 3D model), winged, breathing fire. Call before FinishSpawning, after SetKind(EEnemyKind::Flyer). */
	void MakeFireFlyer(int32 Wave);
	/** Castle Defence's giant: fits under the gate, 3x the health of others his size. Before FinishSpawning. */
	void MakeCastleGiant();
	/** LABYRINTH: one of its five kinds (LabyrinthFoes; Number: of its group), sized and paced for the passages. Before FinishSpawning. */
	void MakeLabyrinthFoe(LabyrinthFoes::EFoe Foe, int32 Number = 0);
	LabyrinthFoes::EFoe GetLabyrinthFoe() const { return LabyrinthFoe; }
	/** GRAND CASTLE's survival: one of its kinds (GrandSurvival; not the spiders), HealthScale times its usual health, Number: which one of the game. Before FinishSpawning. */
	void MakeGrandFoe(GrandSurvival::EFoe Foe, float Danger, int32 Number = 0);
	/** BOMBER: the keg is lit and about to go off. */
	bool IsFuseLit() const { return FuseLeft >= 0.f; }
	/** GOLDEN THIEF: seconds until he is gone. */
	float GetThiefLeft() const { return ThiefLeft; }
	bool IsFireFlyer() const { return bFireFlyer; }
	/** LAKE day 14: a fire breather that comes in over the tops of the trees in the fog (FireFlyer::OverTreesM). After FinishSpawning, instead of EnterFromWoods. */
	void EnterOverTrees(const FVector2D& EntryXY);
	bool IsComingOverTrees() const { return bOverTrees; }
	/** Everything a fire breather is made of, loaded beforehand (its arrival would stutter otherwise). */
	static TArray<UObject*> LoadFireFlyer();
	void HoldFireForShots(const FVector& Aim);
	const FFireBreath& GetFireBreath() const { return FireBreath; }
	/** CASTLE DEFENCE: the day-4 giant waits outside the Great Hall's back gate, roaring and clubbing it (FaceDir: at
	 *  the gate); ReleaseFromGate (the gate gave way) roars louder and lets his brain go for the player. */
	void HoldAtGate(const FVector& FaceDir, const FVector& Spot);
	void ReleaseFromGate();
	/** He is the gate's giant and stands at it (not gone off to fight somebody out on the roof terrace). */
	bool IsHeldAtGate() const { return bAtGate && FVector::Dist2D(GetActorLocation(), GateSpot) < 200.f; }
	/** A terrifying close roar that shakes the player's view a little (bLoud: as he breaks / comes in). */
	void RoarAtGate(bool bLoud);
	/** Clear of the fog when this far inside the boundary (the thin sheets begin ~2 m inside), or this long after getting in (s). */
	static constexpr float ClearOfFogMetres = 5.f;
	static constexpr float ClearOfFogSeconds = 3.f;
	/** A boss of Lake day 14: one loud roar as he steps out of the fog, whether he sees anybody or not. */
	void RoarOnArrival() { bRoarsOnArrival = true; }
	/** Roars so far (tests); not those at the castle gate. */
	int32 NumRoars() const { return Roars; }
	/** Castle Defence Day 9 Boss: 2x-sized Super-Brute with 100x health, 60m sprint / 12s recovery, 3m x 5m pounce, 1-hit kill. */
	void MakeCastleBossBrute();
	bool IsCastleBossBrute() const { return bCastleBossBrute; }
	virtual bool CanBePushed() const override { return !bCastleBossBrute; }
	/** Lake day 14: the 6 m "Giant with bow" (BowGiantRules): blue trousers, brown boots, 5 drumsticks, no club. */
	void MakeBowGiant();
	bool IsBowGiant() const { return bBowGiant; }
	const FBowGiantBrain& GetBowBrain() const { return BowBrain; }
	/** Screenshots / tests: put him in a state of his brain. */
	void HoldBowForShots(FBowGiantBrain::EState State, float Progress);
	/** Screenshots: the boss brute held in his leap (Air 0..1), or Landed seconds after it. */
	void HoldLeapForShots(float Air, float Landed = -1.f);
	/**
	 * Lake days 5-14: this archer lives in the hut on chicken legs (HutArcherRules). It rides along with the hut, walks to its
	 * slot (0-1 the porch, 2-3 waiting inside) and shoots from the porch only (or at somebody who came in). Called once
	 * it is spawned; SetHutSlot sends it to another slot.
	 */
	void StationInHut(class AChickenHut* Hut, int32 Slot, const FVector2D& AtMetres);
	void SetHutSlot(int32 Slot) { HutSlot = Slot; }
	int32 GetHutSlot() const { return HutSlot; }
	bool IsStationedInHut() const { return HutHome.IsValid(); }
	/** Standing at its place on the porch (not on the way there). */
	bool IsAtHutPost() const;
	/** The jump to the player's place isn't a run: it must not tire the boss. */
	virtual void OnTeleported() override;
	/** Boss brute bent low (and his capsule with him) on his way through the castle's gate and the Great Hall. */
	bool IsStooping() const { return bStooping; }
	/** Capsule of the boss brute while he stoops: as big as the 4.2 m gate giant's, which fits the gate and the hall. */
	static constexpr float StoopCapsuleRadius = 76.f;
	static constexpr float StoopCapsuleHalfHeight = 189.f;
	/** Giant: how many stones he has thrown / may throw (FGiantStoneThrow). */
	const FGiantStoneThrow& GetStoneThrow() const { return StoneThrow; }
	bool IsHoldingStone() const;
	float GetFlySpeedFactor() const { return FlySpeedFactor; }
	bool IsBigWings() const { return bBigWings; }
	bool IsCastleFlyer() const { return bCastleFlyer; }
	/** CASTLE DEFENCE grab and throw (CastleSurvivalRules::Grab): the player / ally it is carrying off, if any. */
	APawn* GetGrabbedVictim() const { return GrabbedVictim.Get(); }
	/** Grab Victim now if the rules allow it (big wings, 400+ max health, 85%+ left, victim free); true if grabbed. */
	bool TryGrab(APawn* Victim);
	/** Actor tag on a pawn while a flyer carries it (allies stop walking / catching up). */
	static const FName& GrabbedTag() { static const FName N(TEXT("GrabbedByFlyer")); return N; }
	float GetWingScale() const { return WingScale; }
	float GetClawDamage() const { return ClawDamage; }
	/** Flyer: its own flying height (metres, 4-22) and whether it climbs back up after each swoop. */
	void SetFlyerStyle(float HeightMetres, bool bClimbsBack);
	/** True if it wears the user's Meshy model (spear creature, archer, flyer) instead of the primitive body. */
	bool UsesModel() const { return Model != nullptr; }
	int32 GetWingBodiesOff() const { return WingBodiesOff; }
	bool HasModelOutline() const { return ModelOutline != nullptr; }
	/**
	 * Always the 3D model, however far away (user's wish: the flat pictures it once turned into flickered as it came near).
	 * A spear creature far off (FGameSettings::EnemyFarMetres; not where a scope or a zoomed gun points) only moves its limbs
	 * a little less often. Is a new pose due this frame, and for how many seconds since the last one?
	 */
	bool PosesNow(const FVector& EyeCm, const FVector& AimDir, bool bAiming, float DeltaSeconds, float& OutSeconds);
	bool IsFar() const { return bFar; }
	static constexpr float FarPoseSeconds = 0.045f;
	static constexpr float FlatFromMetres = 60.f;
	USkeletalMeshComponent* GetModel() const { return Model; }
	USceneComponent* GetHeldWeaponPivot() const { return HandSpear ? HandSpear.Get() : Bow ? Bow.Get() : Axe ? Axe.Get() : Club.Get(); }
	const UAnimSequence* GetRunClip() const { return RunClip; }
	const UAnimSequence* GetDeathClip() const { return DeathClip; }
	/**
	 * The user's Meshy model for a kind (SourceArt/Meshy/<Name>, imported by tools/build-models.sh into
	 * /Game/Models/<Name>/SK_<Name>, MI_<Name>, A_<Name>_Run): "Swampling" for the spear creature (brutes and
	 * runners too), "Grimwing" for the archer and flyer, "Titan" for the giant.
	 */
	static const TCHAR* ModelName(EEnemyKind K)
	{
		return K == EEnemyKind::Giant ? TEXT("Titan") : K == EEnemyKind::Spear ? TEXT("Swampling") : TEXT("Grimwing");
	}
	static FString ModelAsset(const TCHAR* Name, const TCHAR* Prefix, const TCHAR* Suffix = TEXT(""))
	{
		const FString N = FString(Prefix) + Name + Suffix;
		return FString::Printf(TEXT("/Game/Models/%s/%s.%s"), Name, *N, *N);
	}
	/** This creature's model: its kind's, or the bow giant's own (the user's "Forest Sentinel" dressed, "BowGiant"), or the fire breather's (the Grimwing in black with a mouth that opens). */
	const TCHAR* MyModelName() const { return bBowGiant ? TEXT("BowGiant") : bFireFlyer ? TEXT("Firewing") : ModelName(Kind); }
	/** Archer (Grimwing): arms this long compared with the model's, fingers and nails this big. */
	/** The giant's club head, times its original size (user: 1.5x the original). */
	static constexpr float ClubHeadScale = 1.5f;
	static constexpr float ShortArmReach = 0.72f;
	static constexpr float SmallNailScale = 0.4f;
	/** Height of the feet above the ground or water below (cm). */
	float GetHeightAboveGround() const;

	float StabDamage = 18.f;
	float ThrowSpeed = 2300.f;
	float ArrowSpeed = 4200.f;
	float ArrowDamage = 14.f; // (ASpearProjectile::ArrowDamage; more in the BIG CASTLE's later waves)
	float BashDamage = 10.f;
	/** The smallest giant's club against an ally (x BigFight::Might); the PLAYER it always kills in one hit (ClubHitDamage). */
	float ClubDamage = 55.f;
	/** Club damage on a hit: enough to kill the player outright whatever their health (PlayerHealth < 0 = not the
	 * player, e.g. an ally: just Base). Invincibility (code) still saves the player. */
	static float ClubHitDamage(float Base, float PlayerHealth) { return PlayerHealth >= 0.f ? FMath::Max(Base, PlayerHealth + 1.f) : Base; }
	float ClawDamage = 16.f;

	/** Width/depth multiplier of torso, limbs and clothes over the original slim build (head unchanged). */
	static constexpr float BodyThickness = 2.f;
	/** Height of the normal creature, feet to the top of the head (cm). A giant is scaled up from it. */
	static constexpr float HeightCm = 200.f;
	/** Each wing is about as long as the creature is tall (cm, root to tip). */
	static constexpr float WingLength = 190.f;
	/** Claws (nails) are about as long as a hand (cm). */
	static constexpr float ClawLength = 20.f;

protected:
	virtual void BeginPlay() override;
	virtual void OnHurt(float Amount) override;
	virtual void OnAlerted() override;
	virtual void OnDeath() override;
	virtual bool IsHeadHit(const FHitResult& Hit) const override;
public:
	virtual bool IsBodyCrossed(const FVector& From, const FVector& To, float ExtraCm = 0.f, FVector* OutAt = nullptr) const override;
protected:
	/** The bow giant is after the player, not the allies, as long as the player lives. */
	virtual bool PrefersPlayer() const override { return bBowGiant || HutHome.IsValid(); }
	virtual bool FallsWhenKilled() const override { return Kind == EEnemyKind::Flyer; }
	virtual bool CanWade() const override { return Kind != EEnemyKind::Flyer && !HutHome.IsValid(); }

private:
	void BuildBody();
	/** The Meshy model with the kind's tweaks and weapons; false if the model asset is missing. */
	bool BuildModelBody();
	struct FPose
	{
		float SpineLean = 0.f, HeadPitch = 0.f, JawDeg = 0.f;
		float ShL = 0.f, ElL = 0.f, ShR = 0.f, ElR = 0.f;
		float HandIn = 0.f; // the right hand at his mouth (bow giant eating, 0..1)
		float HipL = 0.f, HipR = 0.f, KneeL = 0.f, KneeR = 0.f;
		float WingFlap = 0.f, WingSweep = 0.f; // flyer: tips out / swept back (degrees)
		bool bBigWingPose = false;
		CastleSurvivalRules::FBigWingFlightPose BigWing;
		bool bLegsFromClip = false;
		FActionClip Action; // the kind's action clip over all of the above
		UAnimSequence* ActionSeq = nullptr; // which clip that is
		float HeldPitch = 0.f;              // the held weapon's tilt (0 = upright, -90 = pointing forward)
		float SpineTurn = 0.f;              // the chest turned (degrees, > 0: the right shoulder back)
	};
	void PoseModel(const FPose& P, float DeltaSeconds);
	/** The hands on the weapon (after the arms and clips of PoseModel). ActionWeight: how much the action clip moves the arms. */
	void HoldWeapon(const FPose& P, float ActionWeight);
	/** Bow: is the arrow on the string (the right hand at it), and how far has it drawn it (last frame's pose)? */
	float BowNocked(const FPose& P) const;
	float BowPull() const;
	/** Giant: feet on the ground under them (stones): lower the body to the lower foot, bend the other knee up. */
	void UpdateFootPlacement(float DeltaSeconds);
	/** Giant: the ground shakes for a player near Where (GiantShake): a step as he runs, or his club coming down. */
	void ShakeGround(const FVector& Where, bool bStrike) const;
	void BuildFaceMask(USceneComponent* Parent);
	void BuildBow(USceneComponent* Hand, UMaterialInterface* Wood);
	void BuildClub(USceneComponent* Hand, UMaterialInterface* Wood, UMaterialInterface* Stone);
	/** Boss brute: a big axe along +Z of the hand pivot, its edge towards +X. */
	void BuildAxe(USceneComponent* Hand, UMaterialInterface* Wood);
	/** Bow giant: one chicken drumstick, the bone up along +Z, the meat hanging down. */
	void BuildDrumstick(USceneComponent* Parent);
	/** Bow giant: quiver on his back, the drumsticks round his belt (they follow the model's bones). */
	void BuildBowGiantGear();
	/** A pivot that follows Bone, placed at an actor-space spot of the bind pose (cm of a HeightCm creature, feet at 0). */
	USceneComponent* BonePivot(const TCHAR* Bone, const FVector& At, const FRotator& Rot);
	void SetBowString(float Pull, bool bArrow);
	void AnimateBow(float DeltaSeconds, const FPose& P);
	void BuildWing(USceneComponent* Parent, float Side, UMaterialInterface* Bone, UMaterialInterface* Membrane);
	void BuildClaws(USceneComponent* Hand, UMaterialInterface* Claw);
	void Animate(float DeltaSeconds);
	/** Animate, less often when far away (PosesNow). */
	void AnimateByDistance(float DeltaSeconds);
	void TickSpear(float DeltaSeconds, const FEnemySense& In);
	void TickCastleBossBrute(float DeltaSeconds, const FEnemySense& In);
	void TickFleeing(float DeltaSeconds);
	/** LABYRINTH, before it has seen anybody: a few steps down the corridor and back again, without end. */
	void TickPatrol(float DeltaSeconds);
	int32 PatrolEnds[2] = { INDEX_NONE, INDEX_NONE };
	int32 PatrolLeg = 0;
	float PatrolLegTime = 0.f;
	/** The giant's speed now: his walk or his run (GiantGait). */
	float GiantSpeed() const { return bGiantRuns ? GiantGait::RunSpeed(GiantMetres) : GiantGait::WalkSpeed(GiantMetres); }
	/** Running for good (GiantGait::RunWithinCm, hurt, somebody near him hurt or shot at). */
	bool bGiantRuns = false;
	void UpdateGiantPace(const FEnemySense& In);
	void TickBowGiant(float DeltaSeconds, const FEnemySense& In);
	void ShootGiantArrow();
	/** Boss brute's blow: kills the player and every ally for whom Hits(offset from him, his forward) says so (another enemy,
	 *  when one of the two is confused, is only hurt). */
	void StrikeWithAxe(bool (*Hits)(const FVector2D& Offset, const FVector2D& Forward));
	/** Boss brute: pushes whoever is too close for the axe out to where it lands, within Seconds. */
	void ShoveUnderAxe(float Seconds);
	/** A giant or the brute with the axe going for another enemy (BigFight): that one, else null. */
	AEnemyBase* FoeToFight() const;
	/** How far from Foe (centres, cm) its blow should fall. */
	float FightDistance(const AEnemyBase* Foe) const;
	/** Pushes a foe who is too near out to that distance within Seconds; one nobody can push: steps back itself. */
	void MakeRoomToStrike(float Seconds);
	/** Turns so that the weapon, which lands to its left, comes down on the foe. */
	void TurnToStrike(float DeltaSeconds, float Speed);
public:
	/** Moves Who along the ground by Way within Seconds, whatever they are doing. */
	static void Shove(ACharacter* Who, const FVector2D& Way, float Seconds);
private:
	/** Being pushed / stepping back until then (world time). */
	double ShovedUntil = -1.0;
	/** Everyone his axe is meant for: the target, the player, the allies (alive, at his height). */
	TArray<APawn*> AxeVictims() const;
	/** Boss brute landing from his leap: dust, a shake, whoever is under him or the axe. */
	void LandLeap();
	/** Boss brute in the castle: small enough for the gate and the hall while he is in them. */
	void UpdateStoop(float DeltaSeconds);
	/**
	 * Giants and the boss brute break what stands in their way: a wall-gun wall falls after WallRules::GiantStrikes blows,
	 * a tree after one (ALakeWorld::FellTree).
	 */
	struct FObstacle
	{
		TWeakObjectPtr<class AWallBlock> Wall;
		int32 Tree = INDEX_NONE;
		FVector Where = FVector::ZeroVector;
		bool IsSet() const { return Wall.IsValid() || Tree != INDEX_NONE; }
	};
	/** The first wall or tree within LookCm of his body in direction Dir (nothing else solid before it). */
	FObstacle FindObstacle(const FVector& Dir, float LookCm) const;
	/** One blow on the wall or tree in front of him, if there is one within LookCm. */
	void StrikeObstacle(float LookCm);
	/** Is something in the way that he should strike now? (checked a few times a second while he walks) */
	bool WantsToStrikeObstacle(float DeltaSeconds, bool bFree);
	void TickArcher(float DeltaSeconds, const FEnemySense& In);
	void TickHutArcher(float DeltaSeconds, const FEnemySense& In);
	void TickGiant(float DeltaSeconds, const FEnemySense& In);
	void TickFlyer(float DeltaSeconds, const FEnemySense& In);
	/** Up behind the fog, then across over its trees; false once it is in. */
	bool TickOverTrees(float DeltaSeconds);
	/** GRAND CASTLE's survival: outside the walls: up, and in over the battlements of the roof. False = it is inside. */
	bool TickOverBattlements(float DeltaSeconds);
	/** Fire flyer: true while it hangs in the air breathing in or blowing fire. */
	bool TickFireBreath(float DeltaSeconds, const FEnemySense& In);
	/** Its fire: the burning head (always, dead too) and the breath. */
	void UpdateFlames(float DeltaSeconds);
	FVector FireMouth() const;
	/** The head as it is held now: origin at the top of the neck, X = where it looks (world; scale = the creature's size). */
	FTransform HeadFrame() const;
	/** The 3D model's head for headshots, and its bone in the bind pose (the model's space). */
	const FCreatureHead* ModelHead = nullptr;
	const FCreatureShape* ModelShape = nullptr;
	FTransform ModelHeadBind = FTransform::Identity;
	/** The head frame in the Head bone's own space (3D model). */
	FTransform HeadInBone = FTransform::Identity;
	bool bFireFlyer = false;
	bool bOverTrees = false; // (until it has glided down to its own height)
	FFireBreath FireBreath;
	UPROPERTY(Transient) TObjectPtr<UFlameJetComponent> Flames;
	/** Giant: the stone throw (FGiantStoneThrow) while it runs; false = not busy, fight as usual. */
	bool TickGiantStone(float DeltaSeconds, const FEnemySense& In);
	void TickGiantAtGate(float DeltaSeconds);
	/** Let go of the held stone: thrown at Target (bThrow) or just dropped (killed while holding it). */
	void ReleaseHeldStone(bool bThrow);
	void ThrowSpear();
	void ShootArrow();
	float GroundBelowZ() const;

	FCreatureBrain Brain;
	bool bMeleeOnly = false;
	// Multiplayer (EnemyCreatureNet.cpp).
	UPROPERTY(Replicated)
	FCreatureLook NetLook;
	UPROPERTY(ReplicatedUsing = OnRep_NetShow)
	FCreatureShow NetShow;
	UFUNCTION()
	void OnRep_NetShow(const FCreatureShow& Old);
	/** Host: filled as it begins / the joining phone: made into the same creature, before its body is built. */
	void ApplyNetLook();
	/** Host, every frame. */
	void UpdateNetShow();
	/** The joining phone's copy, every frame: timers, the rock in his hands. */
	void TickNetCopy(float DeltaSeconds);
public:
	void FillNetLook();
	const FCreatureLook& GetNetLook() const { return NetLook; }
	FCreatureShow MakeNetShow() const;
	/** (tests: as if it had come from the host) */
	void ShowFromNet(const FCreatureLook& Look) { NetLook = Look; ApplyNetLook(); }
	void ShowFromNet(const FCreatureShow& Now) { const FCreatureShow Old = NetShow; NetShow = Now; OnRep_NetShow(Old); }
private:
	bool bCastleFlyer = false;
	LabyrinthFoes::EFoe LabyrinthFoe = LabyrinthFoes::EFoe::Count; // (Count: none of them)
	/** GRAND CASTLE: the bomber runs up and stops to blow itself up; the thief runs from the player until his time is over. */
	void TickBomber(float DeltaSeconds, const FEnemySense& In);
	void TickThief(float DeltaSeconds);
	/** The powder keg on its back goes off (bByPlayer: shot by the player, whose kills those standing round it are). */
	void BlowUpKeg(bool bByPlayer);
	void BuildKeg();
	void BuildSack();
	float PaceFactor = 1.f;
	/** What a blow of the giant or the axe does to the player; < 0 = it kills, as everywhere else. */
	float BlowOnPlayer = -1.f;
	float BigRunCmS = 700.f; // GRAND CASTLE: the giant and the red brute
	float FuseLeft = -1.f;
	/** Dead with the keg still whole: it goes off when this runs out. */
	float KegLeft = -1.f;
	bool bKegGone = false;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> KegSpark;
	float ThiefLeft = 0.f;
	FVector ThiefGoal = FVector::ZeroVector; // feet, castle metres
	float ThiefGoalTime = -1.f;
	/** LABYRINTH: under a roof lit like the rooms (lighting channel 1, which the sun isn't), on an open storey by the sun. */
	void UpdateRoomLight();
	int8 InRoom = -1;
	bool bBigWings = false;
	float WingScale = 1.f;
	float CastleApproachOffsetY = 0.f;
	float FlyerBankDeg = 0.f;
	float PrevFlyerYaw = 0.f;
	FArcherBrain ArcherBrain;
	FGiantBrain GiantBrain;
	FFlyerBrain FlyerBrain;
	float Surprise = 0.f;
	float SurpriseHold = 0.f;
	float WalkPhase = 0.f;
	float FlapPhase = 0.f;
	float DeathZ = 0.f;
	float BodyScale = 1.f;
	float GiantMetres = 0.f;
	/** Giants roar on first sight, when hurt past thresholds, and periodically while alive. */
	FGiantRoar GiantRoar;
	void PlayRoar(const FVector& Where, float Volume);
	int32 Roars = 0;
	/** Came out of the woods (EnterFromWoods) and isn't clear of the fog yet: no roaring. */
	bool bInFog = false;
	float FogEdgeTime = 0.f;
	bool bRoarsOnArrival = false;
	/** Flyer: time spent stuck against something (trees, the house) while trying to fly on; it then climbs over. */
	float FlyerBlocked = 0.f;
	EEnemyVariant Variant = EEnemyVariant::Normal;
	/** Castle SWIFT wave: flies this much faster (cruise, approach and dive). */
	float FlySpeedFactor = 1.f;
	bool bSwiftFlyer = false;
	TWeakObjectPtr<AEnemyBase> Passenger;
	/** Holds the passenger under it; lets it go (thrown towards the target) once close. */
	void UpdatePassenger(const FEnemySense& In);
	float FlyerClimbOver = 0.f;
	/** Grab and throw: who it carries (victim centre steered in castle metres by Grab::Step, the flyer above it),
	 *  which way, and the one it threw (killed once it has fallen off: Grab::FellOff). */
	TWeakObjectPtr<APawn> GrabbedVictim;
	bool bCarryingVictim = false; // (the victim vanished mid-carry: TickGrab still lets go cleanly)
	FVector2D GrabDir = FVector2D(1.f, 0.f);
	TWeakObjectPtr<APawn> ThrownVictim;
	float ThrownSeconds = 0.f;
	void TickGrab(float DeltaSeconds);
	/** Lets go of the carried victim: thrown outward (bThrow) or just dropped where it is. */
	void LetGoOfVictim(bool bThrow);
	void TickThrown(float DeltaSeconds);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Giant foot placement (cm, smoothed): body lowered by Drop, each foot lifted by FootLift (0 left, 1 right). */
	float FootDrop = 0.f;
	/** Giant: seconds into a jump over a stone (< 0 = not jumping), and the wait before the next one. */
	float JumpTime = -1.f;
	float JumpCooldown = 0.f;
	/** Giant: picking up and hurling big stones once below half health. */
	FGiantStoneThrow StoneThrow;
	bool bStoneFromGround = false; // the stone in his hands was ripped out of the ground
	FVector StoneHighPoint() const; // over his head (actor space)
	void HoldStone(UStaticMesh* Mesh, const FVector& Scale, UMaterialInterface* Material);
	int32 StoneTarget = INDEX_NONE;
	float StoneSeekTimer = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HeldStone;
	/** CASTLE DEFENCE gate giant. */
	bool bAtGate = false;
	FVector GateSpot = FVector::ZeroVector; // where he beats on it
	/** Somebody has come out to him on the roof terrace: he leaves the gate alone until they are gone (or dead). */
	bool bGateFight = false;
	bool FightsOutsideGate(const FEnemySense& In) const;
	/** CASTLE DEFENCE: walks through the castle by its rooms and stairs (a target on another storey): slower. */
	bool bCastleRoute = false;
	/** Flyer indoors, stuck on something: slips past it to this side for a moment (there is no flying over it). */
	float FlyerSlipTime = 0.f;
	float FlyerSlipSide = 1.f;
	bool bCastleBossBrute = false;
	bool bBowGiant = false;
	FBowGiantBrain BowBrain;
	TWeakObjectPtr<class AChickenHut> HutHome;
	int32 HutSlot = INDEX_NONE;
	float ObstacleTimer = 0.f;
	bool bStrikingObstacle = false;
	FVector ObstacleAt = FVector::ZeroVector;
	bool bStooping = false;
	float StoopAmount = 0.f;
	CastleSurvivalRules::BossBrute::FStamina BossStamina;
	bool bBossPouncing = false;
	bool bBossShoved = false; // this chop has pushed out whoever was too close
	float BossJumpCooldown = 0.f;
	float BossAirTime = 0.f;
	float BossAir = 0.f;       // 0..1 through the leap
	float BossLanded = -1.f;   // seconds since he landed (< 0: not just landed)
	FVector BossPrevLoc = FVector::ZeroVector;
	FVector GateFaceDir = FVector::ForwardVector;
	float GateRoarTimer = 0.f;
	float FootLift[2] = { 0.f, 0.f };

	// Skinned model.
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> ModelOutline;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> RunClip;
	float RunClipTime = 0.f;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkClip;
	/** Runner: RunClip is the model's fast run (A_<Name>_RunFast), played at RunFastClipSpeed. */
	bool bFastRunClip = false;
	/** Physics-asset bodies on the wings switched off for shots (see BuildModelBody). */
	int32 WingBodiesOff = 0;
	bool bWalkingClip = false;
	/** The kind's action clip (giant: A_Titan_Attack, archer: A_Grimwing_Shoot), null if not imported. */
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ActionClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> JumpClip;
	/** Boss brute: the overhead chop and the leap with the axe; bow giant: the quick and the long-range shot. */
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ChopClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> LeapClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ShootNearClip;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> ShootFarClip;
	/** Spear creature + archer + bow giant: the death fall (spear creature: one of its two, at random), null if not imported. */
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> DeathClip;
	float ModelYaw = 0.f;
	// The hands on the weapon: MainGrip holds it, OtherGrip is the second hand (club, axe, bow string).
	FWeaponGripPtr MainGrip, OverhandGrip, OtherGrip, DrumstickGrip;
	float ShownPitch = -15.f; // the held weapon's tilt, eased
	bool bHeldForShots = false;
	float HeldSpeed = 0.f, HeldPhase = 0.f;
	/** Spear creature far away: animates less often (PosesNow). */
	bool bFar = false;
	float PoseWait = 0.f;
	// Skeleton pivots.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> BodyRoot;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Spine;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Head;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HipL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HipR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KneeL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> KneeR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ShoulderL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ShoulderR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElbowL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> ElbowR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HandSpear;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> BackSpear;
	// Archer.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Bow;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BowString;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> NockedArrow;
	// Giant.
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Club;
	// Boss brute: the axe, and how it lies in the fist (the shaft's and the edge's direction in the hand bone's frame).
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Axe;
	// Bow giant: drumsticks on the belt and the one he is eating.
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BeltDrumsticks;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HeldDrumstick;
	// Flyer.
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Wings;
	// Face.
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Eyes;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Pupils;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Brows;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Mouth;
	/** The user's concept picture on a curved mask (normal / surprised copies of the picture). */
	UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> FaceMask;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FaceNormal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FaceSurprised;
	bool bShowingSurprised = false;
	UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> FaceOutline;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FaceOutlineNormal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FaceOutlineSurprised;
};
