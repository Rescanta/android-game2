#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Enemy/CreatureBrain.h"
#include "EnemyCreature.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * The spear creature (from the user's concept picture): olive-green scaly skin, huge round eyes, big ears,
 * a wide grin full of pointed teeth, on a skinny body with hardly any muscle. Built from primitives and
 * animated procedurally (walk cycle, throw, draw, stab, fall). Getting hit makes it pull a surprised,
 * wide-eyed face. Shots to the head do double damage.
 */
UCLASS()
class ANDROIDGAME2_API AEnemyCreature : public ACharacter
{
	GENERATED_BODY()

public:
	AEnemyCreature();

	/** Body parts this big (cm) get a dark outline shell; small bits (fingers, hems, teeth) don't. */
	static bool WantsOutline(const FVector& SizeCm) { return SizeCm.GetMin() >= 4.f; }
	int32 NumOutlines() const { return Outlines.Num(); }

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	bool IsDead() const { return Health <= 0.f; }
	float GetHealth() const { return Health; }
	/** 0..1 how surprised the face currently looks. */
	float GetSurprise() const { return Surprise; }
	const FCreatureBrain& GetBrain() const { return Brain; }

	UPROPERTY(EditAnywhere, Category = "Creature")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, Category = "Creature")
	float StabDamage = 18.f;

	UPROPERTY(EditAnywhere, Category = "Creature")
	float ThrowSpeed = 2300.f;

	/** Width/depth multiplier of torso, limbs and clothes over the original slim build (head unchanged). */
	static constexpr float BodyThickness = 2.f;

protected:
	virtual void BeginPlay() override;

private:
	void BuildBody();
	void Animate(float DeltaSeconds);
	void ThrowSpear();
	void Die();
	void UpdateSense(float DeltaSeconds);

	USceneComponent* Pivot(USceneComponent* Parent, const FVector& Loc, const FRotator& Rot = FRotator::ZeroRotator);
	void BuildFaceMask(USceneComponent* Parent);
	UStaticMeshComponent* Part(USceneComponent* Parent, UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& Loc, const FVector& SizeCm, const FRotator& Rot = FRotator::ZeroRotator, bool bHitbox = false);

	FCreatureBrain Brain;
	float Health = 100.f;
	float Surprise = 0.f;
	float SurpriseHold = 0.f;
	float WalkPhase = 0.f;
	float DeathTime = -1.f;
	float SenseTimer = 0.f;
	float StuckTime = 0.f;
	float SidestepTime = 0.f;
	float SidestepSign = 1.f;
	float FlinchTime = 0.f;
	bool bLineOfSight = false;
	FVector2D Waypoint = FVector2D::ZeroVector;
	float PrevShoulderR = 15.f;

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
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> HeadHitboxes;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Hitboxes;
	/** Dark contour round head and body so the creature stands out from far away (see M_Outline). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OutlineMaterial;
	/** Parts in these materials (skin, clothes) form the silhouette and get outlined. */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> OutlinedMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Outlines;
	UPROPERTY(Transient) TObjectPtr<UPrimitiveComponent> FaceOutline;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FaceOutlineNormal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FaceOutlineSurprised;
};
