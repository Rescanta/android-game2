#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyBrains.h"
#include "EnemyCreature.generated.h"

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
	static float MaxHealthFor(EEnemyKind K);
	/** Size multiplier over the normal creature (1, or a giant's height / HeightCm). */
	float GetBodyScale() const { return BodyScale; }

	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetAimPoint() const override;

	/** 0..1 how surprised the face currently looks. */
	float GetSurprise() const { return Surprise; }
	const FCreatureBrain& GetBrain() const { return Brain; }
	const FFlyerBrain& GetFlyerBrain() const { return FlyerBrain; }
	/** Flyer: its own flying height (metres, 4-22) and whether it climbs back up after each swoop. */
	void SetFlyerStyle(float HeightMetres, bool bClimbsBack);
	/** True if it wears the user's Meshy model (spear creature, archer, flyer) instead of the primitive body. */
	bool UsesModel() const { return Model != nullptr; }
	bool HasModelOutline() const { return ModelOutline != nullptr; }
	/**
	 * Spear creatures 60 m or further away (and not where the sniper rifle points, aimed or not) are drawn as a flat
	 * picture of themselves running (T_SpearSprite, two frames, always facing the camera) instead of the 3D model.
	 * Called every frame with the camera; returns true while flat.
	 */
	bool UpdateFlat(const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir, float DeltaSeconds);
	bool IsFlat() const { return bFlat; }
	bool HasSprite() const { return Sprite != nullptr; }
	static constexpr float FlatFromMetres = 60.f;
	USkeletalMeshComponent* GetModel() const { return Model; }
	/**
	 * The user's Meshy model for a kind (SourceArt/Meshy/<Name>, imported by tools/build-models.sh into
	 * /Game/Models/<Name>/SK_<Name>, MI_<Name>, A_<Name>_Run): "Grimwing" for the spear creature, archer and
	 * flyer, "Titan" for the giant.
	 */
	static const TCHAR* ModelName(EEnemyKind K) { return K == EEnemyKind::Giant ? TEXT("Titan") : TEXT("Grimwing"); }
	static FString ModelAsset(EEnemyKind K, const TCHAR* Prefix, const TCHAR* Suffix = TEXT(""))
	{
		const FString N = FString(Prefix) + ModelName(K) + Suffix;
		return FString::Printf(TEXT("/Game/Models/%s/%s.%s"), ModelName(K), *N, *N);
	}
	/** Spear creature and archer: arms this long compared with the model's, fingers and nails this big. */
	/** The giant's club head, times its original size (user: 1.5x the original). */
	static constexpr float ClubHeadScale = 1.5f;
	static constexpr float ShortArmReach = 0.72f;
	static constexpr float SmallNailScale = 0.4f;
	/** Height of the feet above the ground or water below (cm). */
	float GetHeightAboveGround() const;

	float StabDamage = 18.f;
	float ThrowSpeed = 2300.f;
	float ArrowSpeed = 4200.f;
	float BashDamage = 10.f;
	float ClubDamage = 55.f;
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
	virtual bool IsHeadHit(const FHitResult& Hit) const override;

private:
	void BuildBody();
	/** The Meshy model with the kind's tweaks and weapons; false if the model asset is missing. */
	bool BuildModelBody();
	struct FPose
	{
		float SpineLean = 0.f, HeadPitch = 0.f;
		float ShL = 0.f, ElL = 0.f, ShR = 0.f, ElR = 0.f;
		float HipL = 0.f, HipR = 0.f, KneeL = 0.f, KneeR = 0.f;
		float WingFlap = 0.f, WingSweep = 0.f; // flyer: tips out / swept back (degrees)
		bool bLegsFromClip = false;
	};
	void PoseModel(const FPose& P, float DeltaSeconds);
	/** Giant: feet on the ground under them (stones): lower the body to the lower foot, bend the other knee up. */
	void UpdateFootPlacement(float DeltaSeconds);
	void BuildFaceMask(USceneComponent* Parent);
	void BuildBow(USceneComponent* Hand, UMaterialInterface* Wood);
	void BuildClub(USceneComponent* Hand, UMaterialInterface* Wood, UMaterialInterface* Stone);
	void BuildWing(USceneComponent* Parent, float Side, UMaterialInterface* Bone, UMaterialInterface* Membrane);
	void BuildClaws(USceneComponent* Hand, UMaterialInterface* Claw);
	void Animate(float DeltaSeconds);
	void TickSpear(float DeltaSeconds, const FEnemySense& In);
	void TickArcher(float DeltaSeconds, const FEnemySense& In);
	void TickGiant(float DeltaSeconds, const FEnemySense& In);
	void TickFlyer(float DeltaSeconds, const FEnemySense& In);
	void ThrowSpear();
	void ShootArrow();
	float GroundBelowZ() const;

	FCreatureBrain Brain;
	FArcherBrain ArcherBrain;
	FGiantBrain GiantBrain;
	FFlyerBrain FlyerBrain;
	float Surprise = 0.f;
	float SurpriseHold = 0.f;
	float WalkPhase = 0.f;
	float FlapPhase = 0.f;
	float DeathZ = 0.f;
	float BodyScale = 1.f;
	float GiantSpeed = FGiantBrain::Speed;
	float GiantMetres = 0.f;
	/** Giants roar (heard across the map) the first time they see the player. */
	bool bRoared = false;
	/** Flyer: time spent stuck against something (trees, the house) while trying to fly on; it then climbs over. */
	float FlyerBlocked = 0.f;
	float FlyerClimbOver = 0.f;
	/** Giant foot placement (cm, smoothed): body lowered by Drop, each foot lifted by FootLift (0 left, 1 right). */
	float FootDrop = 0.f;
	float FootLift[2] = { 0.f, 0.f };

	// Skinned model.
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Model;
	UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> ModelOutline;
	UPROPERTY(Transient) TObjectPtr<UCreatureAnimInstance> ModelAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> RunClip;
	float RunClipTime = 0.f;
	/** Spear creature far away: a flat running picture instead of the 3D model (see UpdateFlat). */
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Sprite;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> SpriteMaterial;
	bool bFlat = false;
	float SpriteStride = 0.f;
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
