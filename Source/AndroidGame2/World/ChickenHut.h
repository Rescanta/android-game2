#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/ChickenHutRules.h"
#include "ChickenHut.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The hut: cabin (walkable inside; invisible boxes collide, ChickenHutRules::CollisionBoxes), two legs of 3 parts each (thigh / shin / foot hung on
 * joint components at the hip, knee and ankle, so they can walk later) and the stair. Spawned by ALakeWorld on the
 * Lake map. The cabin and legs cast real sun shadows (so the inside is in shade), a warm light glows inside.
 */
UCLASS()
class ANDROIDGAME2_API AChickenHut : public AActor
{
	GENERATED_BODY()

public:
	AChickenHut();

	/** Whether the /Game/Hut meshes exist (tools/build-hut.sh). */
	bool HasModel() const { return Body != nullptr; }

protected:
	virtual void PostInitializeComponents() override;

private:
	void Build();
	UStaticMeshComponent* AddPart(USceneComponent* Parent, const TCHAR* MeshName, const FVector& LocalM, bool bCollide);
	/** Collision capsule along a leg bone from its joint to the next one (metres). */
	void AddBone(USceneComponent* Joint, const FVector& ToNextM, float RadiusM);

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Stair;
	/** Joints: [0] left hip, [1] left knee, [2] left ankle, [3..5] right. */
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Joints;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> InsideLight;
	bool bBuilt = false;
};
