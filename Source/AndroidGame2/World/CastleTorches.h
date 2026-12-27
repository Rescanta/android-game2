#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CastleTorches.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * Animated flame renderer for castle wall torches, standing fire braziers, and hearth fires. The flames are split into groups
 * (GroupCm squares, per storey), one mesh each, so the renderer leaves out those off screen; only the groups and lights that could
 * be in the picture are animated each frame (IsInView), and groups hidden behind walls every HiddenEvery-th frame.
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
	/** Builds the groups' meshes using existing M_Flame. */
	void BuildMesh();

	int32 NumFlames() const { return Emitters.Num(); }
	int32 NumFlickerLights() const { return Lights.Num(); }
	int32 NumGroups() const { return Groups.Num(); }
	/** How many flames / lights the last Animate moved (tests). */
	int32 NumFlamesAnimated() const { return FlamesAnimated; }
	int32 NumLightsAnimated() const { return LightsAnimated; }

	static constexpr float GroupCm = 3200.f;
	static constexpr float StoreyCm = 660.f;
	/** Half the angle that counts as in view: wider than the picture, so a quick turn never shows a flame standing still. */
	static constexpr float ViewHalfAngleDeg = 75.f;
	/** Always in view this close, whichever way the camera looks. */
	static constexpr float AlwaysWithinCm = 800.f;
	static constexpr int32 HiddenEvery = 4;
	/** Could any of this ball be in the picture of a camera at Eye looking along Forward (unit)? */
	static bool IsInView(const FVector& Center, float RadiusCm, const FVector& Eye, const FVector& Forward);

	/** One frame: flicker and turn what could be seen from Eye (all of it if Forward is zero = no camera yet). */
	void Animate(float DeltaTime, const FVector& Eye, const FVector& Forward);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FGroup
	{
		TArray<int32> Flames; // into Emitters
		FVector Center = FVector::ZeroVector;
		float RadiusCm = 0.f;
	};

	void UpdateQuads(int32 GroupIndex, const FVector& Eye);

	TArray<FFlameEmitter> Emitters;
	TArray<FGroup> Groups;
	TArray<FFlickerLight> Lights;
	float Clock = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes; // one per group

	int32 FrameNumber = 0;
	int32 FlamesAnimated = 0;
	int32 LightsAnimated = 0;
};
