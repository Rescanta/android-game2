#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "World/BigCastleLayout.h"
#include "BigCastleTorches.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * Drives the Return to Castle Wolfenstein torchlight atmosphere inside BIG CASTLE without adding any new textures
 * or exceeding mobile forward-shading dynamic light budgets:
 *  - Reuses the existing cooked 8x4 animated flipbook fire material (/Game/Lake/Materials/M_Flame) in a single
 *    camera-billboarded procedural mesh for every wall sconce, iron brazier, hanging fire cage and fireplace hearth.
 *  - Maintains a mobile-friendly pool of 16 warm flickering PointLightComponents (lighting channel 1, shadowless)
 *    that dynamically follow the 16 torches closest to the active camera; a light fades out before another torch takes it over (test World.BigCastleTorchPop).
 */
UCLASS()
class ANDROIDGAME2_API UBigCastleTorchesComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 LightPoolSize = 16;
	static constexpr int32 MaxFlameQuads = 340;

	UBigCastleTorchesComponent();

	/** Initializes flame descriptors and creates the point-light pool + single M_Flame procedural mesh. */
	void Setup(const FVector& InOriginCm, const TArray<BigCastleLayout::FTorchSpec>& InTorches);

	/** Immediately updates the dynamic point lights and billboarded flame quads for a specific camera eye position
	 *  (used by TickComponent and by offscreen screenshots). */
	void UpdateForView(const FVector& EyeWorldCm, float DeltaSeconds);

	int32 GetTorchCount() const { return Torches.Num(); }
	int32 GetLightPoolCount() const { return LightPool.Num(); }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FFlameNode
	{
		FVector BaseWorldCm = FVector::ZeroVector;
		float TallCm = 55.f;
		float WidthCm = 34.f;
		float Phase = 0.f;
		float Speed = 22.f;
		float Hot = 0.85f;
		float Strength = 1.f;
		bool bMirror = false;
	};

	FVector OriginCm = FVector::ZeroVector;
	TArray<BigCastleLayout::FTorchSpec> Torches;
	TArray<FFlameNode> FlameNodes;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> FlameMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> LightPool;

	float Clock = 0.f;
};
