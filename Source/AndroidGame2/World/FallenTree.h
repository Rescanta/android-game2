#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FallenTree.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

/** How a felled tree comes down (plain numbers, unit tested). */
namespace FallenTreeRules
{
	constexpr float FallSeconds = 1.5f;
	constexpr float LieDegrees = 86.f;
	/** Lies there this long, then sinks into the ground and is gone. */
	constexpr float LieSeconds = 30.f;
	constexpr float SinkSeconds = 3.f;
	/** Tilt from upright, faster and faster like a real one, with a small bounce as it lands. */
	inline float Tilt(float Seconds)
	{
		if (Seconds < FallSeconds)
		{
			return LieDegrees * FMath::Pow(FMath::Clamp(Seconds / FallSeconds, 0.f, 1.f), 2.4f);
		}
		const float After = Seconds - FallSeconds;
		return LieDegrees - 5.f * FMath::Exp(-After * 5.f) * FMath::Abs(FMath::Sin(After * 9.f));
	}
}

/**
 * A tree a giant has struck down (ALakeWorld::FellTree): the real tree is hidden and this copy of it topples over from
 * its foot, away from him, thuds down in dust, lies there and sinks into the ground. Nothing collides with it.
 */
UCLASS(NotPlaceable)
class ANDROIDGAME2_API AFallenTree : public AActor
{
	GENERATED_BODY()

public:
	AFallenTree();

	/** Tree = the standing tree's transform (its foot), Dir = which way it falls. */
	static AFallenTree* Fell(UWorld* World, UStaticMesh* Mesh, UMaterialInterface* Bark, UMaterialInterface* Leaves, const FTransform& Tree, const FVector& Dir, float StumpRadiusCm);

	virtual void Tick(float DeltaSeconds) override;

	float GetTilt() const { return FallenTreeRules::Tilt(Age); }

private:
	void Place();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Tree;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Stump;
	FTransform Standing;
	FVector FallDir = FVector::ForwardVector;
	float Age = 0.f;
	float HeightCm = 800.f;
	bool bLanded = false;
};
