#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CastleTorches.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * Single-draw-call animated flame renderer for castle wall torches, standing fire braziers, and hearth fires.
 * Reuses the existing `/Game/Lake/Materials/M_Flame` 32-frame real-flame flipbook (zero new textures or downloads),
 * cylindrically billboarding upright flames toward the active camera and subtly flickering attached warm point lights.
 */
UCLASS()
class ANDROIDGAME2_API UCastleFlameComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UCastleFlameComponent();

	struct FFlameEmitter
	{
		FVector WorldPos = FVector::ZeroVector; // base of the flame in world cm
		float WidthCm = 34.f;
		float HeightCm = 62.f;
		float Speed = 24.f;     // flipbook frames per second
		float Phase = 0.f;      // staggered frame / sway phase
		float Hot = 0.88f;      // 0..1 (higher = brighter golden-yellow core, lower = deeper orange-red)
		float Strength = 1.f;
	};

	struct FFlickerLight
	{
		TWeakObjectPtr<UPointLightComponent> Light;
		float BaseIntensity = 100.f;
		float Phase = 0.f;
	};

	/** Add one flame quad (wall torch = 1-2 quads, standing brazier / hearth = 3 layered quads). Call before BuildMesh(). */
	void AddFlame(const FFlameEmitter& Emitter);
	/** Register a warm room point light for subtle organic torchlight flicker. */
	void AddFlickerLight(UPointLightComponent* Light, float BaseIntensity, float Phase);
	/** Builds the single static-topology ProceduralMeshComponent using existing M_Flame. */
	void BuildMesh();

	int32 NumFlames() const { return Emitters.Num(); }
	int32 NumFlickerLights() const { return Lights.Num(); }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void UpdateQuads(const FVector& Eye);

	TArray<FFlameEmitter> Emitters;
	TArray<FFlickerLight> Lights;
	float Clock = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Mesh;
};
