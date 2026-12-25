#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/ChickenHutRules.h"
#include "World/ChickenHutHunt.h"
#include "World/ChickenHutWalk.h"
#include "ChickenHut.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The hut: cabin (walkable inside; invisible boxes collide, ChickenHutRules::CollisionBoxes), two legs of 3 parts each
 * (thigh / shin / foot hung on joint components at the hip, knee and ankle) and the stair. Spawned by ALakeWorld on the
 * Lake map. It WALKS (ChickenHutWalk): rests at its stair, walks off along the meadow and comes back; the stair stays
 * on the ground (absolute transforms), the cabin with its porch and the legs move (feet planted, IK on the joints).
 * Anyone standing inside rides along. The cabin and legs cast real sun shadows (the room is shaded), a warm light
 * glows inside.
 */
UCLASS()
class ANDROIDGAME2_API AChickenHut : public AActor
{
	GENERATED_BODY()

public:
	AChickenHut();

	/** Whether the /Game/Hut meshes exist (tools/build-hut.sh). */
	bool HasModel() const { return Body != nullptr; }

	/** Start walking its route on this map (ALakeWorld::BuildChickenHut). */
	void StartWalking(class ALakeWorld* InLake);
	/** Lake Day 12 boss killed: freeze the chicken-leg hut in place so it stops walking. */
	void StopWalkingForever();
	bool IsWalking() const { return bWalking; }
	/** Lake day 12 (true): stands where its archers can shoot the player and walks there if they can't (FHutHunt), from its
	 *  usual starting place. False: its usual walk to and fro (starts it again if it was hunting or stopped). */
	void SetHunting(bool bHunt);
	bool IsHunting() const { return bHunting; }
	const ChickenHutWalk::FHutHunt& GetHunt() const { return Hunt; }
	/** How many archers' places on the porch have a free line to the player with the hut at Pos (lake metres) / Yaw; bNow: as
	 *  it stands now, its own walls included. */
	int32 PostsSeeing(const class AFPSCharacter* Player, const FVector2D& Pos, float YawDeg, bool bNow) const;
	/** Take the hut off the map (hidden, no collision, standing still) or bring it back, starting its walk afresh. */
	void SetPresent(bool bPresent);
	bool IsPresent() const { return !IsHidden(); }
	/** True when WorldLoc is inside (or on the porch of) the cabin. */
	bool IsInsideHut(const FVector& WorldLoc) const;
	/** Interior center spot (world cm) where enemies inside the hut hide. */
	FVector GetInteriorHideSpot() const;
	/** Run the walk on (fixed steps) until the route clock reads Seconds (offscreen shots). */
	void FastForwardTo(float Seconds);
	const ChickenHutWalk::FHutRoute& GetRoute() const { return Route; }
	const ChickenHutWalk::FHutGait& GetGait() const { return Gait; }
	/** Where the stair is (it never moves). */
	FTransform GetStairTransform() const { return Stair ? Stair->GetComponentTransform() : FTransform::Identity; }

	/** Screenshots: the walk run to this time (restarted if that is earlier than now), then held still there. */
	void ShowAt(float Seconds);
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void PostInitializeComponents() override;

private:
	void Build();
	UStaticMeshComponent* AddPart(USceneComponent* Parent, const TCHAR* MeshName, const FVector& LocalM, bool bCollide);
	/** Collision capsule along a leg bone from its joint to the next one (metres). */
	void AddBone(USceneComponent* Joint, const FVector& ToNextM, float RadiusM);
	/** Pin a component where it is now in the world (the stair: the hut walks off without it). */
	void LeaveOnGround(USceneComponent* C);
	void Step(float Dt);
	/** Lake XY (metres) -> ground height (metres, world). */
	float GroundAt(const FVector2D& LakeXY) const;
	void PoseLegs();

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Stair;
	/** Joints: [0] left hip, [1] left knee, [2] left ankle, [3..5] right. */
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Joints;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> InsideLight;
	UPROPERTY(Transient) TWeakObjectPtr<class ALakeWorld> Lake;
	ChickenHutWalk::FHutRoute Route;
	ChickenHutWalk::FHutGait Gait;
	ChickenHutWalk::FHutHunt Hunt;
	bool bHunting = false;
	void StepHunt(float Dt);
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> StairParts; // left on the ground by StartWalking
	bool bWalking = false;
	bool bBuilt = false;
};
