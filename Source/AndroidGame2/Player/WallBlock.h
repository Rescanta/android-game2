#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/Weapons.h"
#include "WallBlock.generated.h"

class UStaticMeshComponent;

/** A white brick wall raised by the wall gun (WallRules: 5.5 m wide, 3 m tall). Rises out of the ground, blocks
 *  creatures and shots; the oldest of more than WallRules::MaxWalls crumbles away. */
UCLASS()
class ANDROIDGAME2_API AWallBlock : public AActor
{
	GENERATED_BODY()

public:
	AWallBlock();

	/** Raise a wall standing on BaseLocation (bottom centre), turned by Yaw, after Delay seconds (the brick's flight),
	 *  WidthCm wide (WallRules::WidthWith: longer with the WALL LENGTH upgrade). More than MaxWalls standing: the oldest
	 *  crumbles (of the same Builder's: in multiplayer each player has their own). */
	static AWallBlock* Raise(UWorld* World, const FVector& BaseLocation, float YawDegrees, float Delay, float WidthCm = WallRules::WidthCm,
		int32 MaxWalls = WallRules::MaxWalls, AActor* Builder = nullptr);

	virtual void Tick(float DeltaSeconds) override;

	/** A giant's blow at Where: dust and a slam; the WallRules::GiantStrikes'th brings the wall down (true);
	 *  bAtOnce (the bow giant's arrow): this one does. */
	bool Strike(const FVector& Where, bool bAtOnce = false);
	/** A rocket went off at Where: every wall within ReachCm of it comes down at once. Returns how many. */
	static int32 BlastNear(UWorld* World, const FVector& Where, float ReachCm);
	int32 GetStrikes() const { return Strikes; }
	bool IsCrumbling() const { return bCrumbling; }
	/** Where it stands (bottom centre) and how wide it is (cm). */
	const FVector& GetBase() const { return Base; }
	float GetWidth() const { return Width; }
	/** Multiplayer, the joined phone: the host's creatures have broken this builder's wall down. */
	static void CrumbleOf(UWorld* World, const AActor* Builder);

private:
	void ApplyRise(float Fraction);
	void Crumble();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	FVector Base = FVector::ZeroVector;
	float Width = WallRules::WidthCm;
	float Delay = 0.f;
	float Age = 0.f;
	float Rise = 0.f;
	bool bCrumbling = false;
	int32 Strikes = 0;
	double BornTime = 0.0;
};
