#pragma once

#include "CoreMinimal.h"
#include "Enemy/EnemyBase.h"
#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyBrains.h"
#include "EnemyCreature.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * The creature (from the user's concept picture): olive-green scaly skin, huge round eyes, big ears, a wide
 * grin full of pointed teeth. Built from primitives and animated procedurally (walk cycle, attacks, fall).
 * Getting hit makes it pull a surprised, wide-eyed face. Shots to the head do double damage.
 * The same body comes in four kinds (SetKind before it finishes spawning):
 *  - Spear: throws a spear, draws a second from its back and stabs (FCreatureBrain).
 *  - Archer: bow in the left hand, quiver of arrows at its side; stands and shoots (FArcherBrain).
 *  - Giant: 4-8 m tall (random), grey, with a spiked club it smashes down (FGiantBrain).
 *  - Flyer: big bat wings as long as itself and hand-sized curved claws; flies ~5 m up and swoops (FFlyerBrain).
 */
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

private:
	void BuildBody();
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
