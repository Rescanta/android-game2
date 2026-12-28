#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrassRing.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/** How a grass patch is laid out round its centre (see FGrassRingRules / FGrassFarRules). */
struct ANDROIDGAME2_API FGrassPatchSpec
{
	float RadiusM = 18.f;
	/** No grass closer than this to the centre (the far 2D ring leaves the middle to the dense 3D tufts). */
	float InnerM = 0.f;
	float FadeM = 5.f;
	float CellM = 6.f;
	/** Full density from InnerM out to NearM, then thinning to FarDensity at RadiusM. */
	float NearM = 6.f;
	float NearDensity = 22.f;
	float FarDensity = 6.f;
	/** Size multiplier at NearM and at RadiusM. */
	float ScaleNear = 1.f;
	float ScaleFar = 1.6f;
	/** The heaviest variant (0) is only used this close. */
	float HeavyVariantM = 1e9f;
	float RebuildMoveM = 3.f;
	/** From here on a tuft is its simple version (the meshes after the first half: a third of the blades, each wider). */
	float SimpleFromM = 1e9f;

	/** The material sinks tufts between these distances from the centre: fully gone just before the edge. */
	float FadeEndM() const { return RadiusM - 0.5f; }
	float FadeStartM() const { return FadeEndM() - FadeM; }
	float Density(float DistM) const;
	float KeepChance(float DistM) const { return Density(DistM) / NearDensity; }
	float ScaleAt(float DistM) const;
	FIntPoint CellOf(const FVector2D& WorldMetres) const;
	/** Expected number of clumps in a patch fully on grass (for budgeting). */
	float ExpectedCount() const;
};

/**
 * "Looks like a meadow everywhere, but grass only exists round the camera": the rules of the dense 3D grass patch
 * that follows the camera (plain C++, unit tested).
 *  - grass only exists within RadiusM of a point AheadM in front of the camera (so it reaches further ahead
 *    than behind: the tufts sink away 18-23 m in front, 8-13 m behind), generated in CellM cells as you walk
 *    or turn (and cached),
 *  - dense up close, thinner further out (tufts there are bigger, so it still reads as full),
 *  - over the last FadeM the material sinks tufts into the ground, so the edge melts away instead of popping,
 *  - with the sniper rifle in hand a second patch lies where it points (even before aiming), so the zoomed-in
 *    ground already has grass the moment the scope comes up.
 * Further out (FGrassFarRules) flat 2D grass pictures cover a wide ring, fading in where the dense tufts fade out.
 */
struct ANDROIDGAME2_API FGrassRingRules
{
	static constexpr float RadiusM = 18.5f;
	static constexpr float FadeM = 5.f;
	static constexpr float CellM = 6.f;
	/** The patch (and the 2D ring round it) is centred this far in front of the camera, along the ground. */
	static constexpr float AheadM = 5.f;
	/** Centre of the camera's patches (world cm) for this eye position and view direction. */
	static FVector PatchCenter(const FVector& EyeCm, const FVector& ViewDir)
	{
		const FVector Fwd = FVector(ViewDir.X, ViewDir.Y, 0.f).GetSafeNormal();
		return EyeCm + Fwd * AheadM * 100.f;
	}
	/** Full density within this distance. */
	static constexpr float NearM = 6.f;
	/** Tufts per square metre up close, and at the edge of the patch. */
	static constexpr float NearDensity = 22.f;
	static constexpr float FarDensity = 6.f;
	/** The heaviest tuft variant (0, the thick carpet) is only used this close. */
	static constexpr float HeavyVariantM = 10.f;
	/** Tufts further than this from the centre are the simple ones (SM_GrassTuftFar_<n>): the blades are what costs the phone most. */
	static constexpr float SimpleFromM = 9.f;
	/** Re-place the patch after the camera moved this far. */
	static constexpr float RebuildMoveM = 3.f;
	/** The material sinks tufts between these distances from the patch centre: fully gone just before its edge. */
	static constexpr float FadeEndM = RadiusM - 0.5f;
	static constexpr float FadeStartM = FadeEndM - FadeM;
	/** The sniper's patch lies where the rifle points (up to this far). */
	static constexpr float ScopeReachM = 400.f;
	/** The sniper's patch leaves out what the camera's own patch (round PatchCenter) already covers (it fades out from FadeStartM). */
	static constexpr float AimSkipNearCameraM = FadeStartM + FadeM * 0.5f;

	static FGrassPatchSpec Spec();
	static float Density(float DistM) { return Spec().Density(DistM); }
	static float KeepChance(float DistM) { return Spec().KeepChance(DistM); }
	static float ScaleAt(float DistM) { return Spec().ScaleAt(DistM); }
	static FIntPoint CellOf(const FVector2D& WorldMetres) { return Spec().CellOf(WorldMetres); }
	static float ExpectedCount() { return Spec().ExpectedCount(); }
};

/** The wide ring of flat 2D grass (SM_GrassCard, M_GrassFar) past the dense 3D tufts. */
struct ANDROIDGAME2_API FGrassFarRules
{
	static constexpr float InnerM = 13.f;
	/** Cards rise out of the ground between these distances (where the dense tufts sink away). */
	static constexpr float InStartM = 13.f;
	static constexpr float InEndM = FGrassRingRules::FadeEndM;
	static constexpr float RadiusM = 45.f;
	static constexpr float FadeM = 5.5f;
	static constexpr float CellM = 9.f;
	static constexpr float NearDensity = 1.6f;
	static constexpr float FarDensity = 0.9f;
	static constexpr float RebuildMoveM = 4.f;

	static FGrassPatchSpec Spec();
};

/** One possible tuft in a cell (generated once per cell, deterministically). */
struct FGrassCandidate
{
	FVector Location = FVector::ZeroVector; // world cm, on the ground
	float Yaw = 0.f;
	float Scale = 1.f;
	float Keep = 0.f;   // 0..1: shown while KeepChance(distance) > Keep
	uint8 Variant = 0;
};

/** Fills a cell (world-metre cell coordinates, see FGrassPatchSpec::CellOf) with candidates at the spec's NearDensity. */
using FGrassCellGenerator = TFunction<void(const FIntPoint& Cell, TArray<FGrassCandidate>& Out)>;

enum class EGrassPatchMode : uint8
{
	Camera, // round the camera
	Aim,    // where the sniper rifle points, while it is in hand (nothing otherwise)
};

/** Keeps a grass patch up to date (one instanced mesh per clump variant). */
UCLASS()
class ANDROIDGAME2_API UGrassRingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrassRingComponent();

	static const FName LayerTag;

	void Init(USceneComponent* AttachTo, const TArray<UStaticMesh*>& Meshes, UMaterialInterface* InMaterial, FGrassCellGenerator InGenerator,
		const FGrassPatchSpec& InSpec = FGrassRingRules::Spec(), EGrassPatchMode InMode = EGrassPatchMode::Camera);
	/**
	 * Re-place the patch around this point (world cm) if it moved enough (or always, with bForce). SkipNear (world cm)
	 * + SkipRadiusM: leave out clumps that close to that point (0 = none).
	 */
	void Refresh(const FVector& Center, bool bForce = false, const FVector& SkipNear = FVector::ZeroVector, float SkipRadiusM = 0.f);
	/** Remove every clump (the sniper's patch while the rifle isn't in hand). */
	void Clear();
	/** Scale density in [0..1] (0 = grass off); updates the visible instances immediately. */
	void SetDensityScale(float InScale);
	/** The 2D ring: true = no hole in the middle for the 3D tufts, its pictures cover the ground right up to the camera. */
	void SetReachesIn(bool bIn);
	/** For measurements: the full tufts everywhere (false). */
	void SetSimpleTufts(bool bOn);
	float GetDensityScale() const { return DensityScale; }
	int32 GetVisibleCount() const { return Visible; }
	const FGrassPatchSpec& GetSpec() const { return Spec; }
	const FVector& GetCenter() const { return LastCenter; }
	EGrassPatchMode GetMode() const { return Mode; }
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetLayers() const { return Layers; }
	/** Its own material instance (the drawn shadows are set on it, ALakeWorld::SetSunStage). */
	class UMaterialInstanceDynamic* GetMaterialInstance() const { return Material; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	const TArray<FGrassCandidate>& GetCell(const FIntPoint& Cell);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Layers;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Material;

	FGrassPatchSpec Spec;
	EGrassPatchMode Mode = EGrassPatchMode::Camera;
	FGrassCellGenerator Generator;
	TMap<FIntPoint, TArray<FGrassCandidate>> Cache;
	FVector LastCenter = FVector::ZeroVector;
	FVector LastSkip = FVector::ZeroVector;
	float LastSkipRadiusM = 0.f;
	float DensityScale = 1.f;
	bool bSimpleTufts = true;
	bool bHasCenter = false;
	int32 Visible = 0;
	TArray<TArray<FTransform>> Scratch;
};
