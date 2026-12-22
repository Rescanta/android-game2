// Running water in the Castle Defence fountain: small glowing droplets pour along the 4 arcs from the upper
// bowl into the pool, and a few leap up from the top and fall back. One instanced mesh, all instances moved
// once per frame (36 transforms: cheap; no particles, no materials beyond the jets' emissive one).
#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "FountainJets.generated.h"

namespace FountainJetRules
{
	constexpr int32 Streams = 4;
	constexpr int32 DropsPerStream = 7;
	constexpr int32 TopDrops = 8;
	constexpr int32 Total = Streams * DropsPerStream + TopDrops;
	/** Seconds a droplet takes from the bowl lip to the pool. */
	constexpr float PourSeconds = 0.9f;
	constexpr float TopSeconds = 1.1f;

	/** Droplet position (cm, relative to the fountain centre at ground 0) at phase T in [0, 1) along stream S. */
	FVector PourPoint(int32 Stream, float T, float RimZ0Cm, float RimZ1Cm);
	/** A top droplet: rises from the finial and falls into the upper bowl. */
	FVector TopPoint(int32 Index, float T, float RimZ0Cm);
}

UCLASS()
class ANDROIDGAME2_API UFountainJetsComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()
public:
	UFountainJetsComponent();
	void Setup(const FVector& CenterWorld, float RimZ0Cm, float RimZ1Cm);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Place(float Time);
	FVector Center = FVector::ZeroVector;
	float RimZ0 = 0.f;
	float RimZ1 = 0.f;
	float Clock = 0.f;
	TArray<FTransform> Xf;
};
