#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrassRing.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * "Looks like a meadow everywhere, but grass only exists round the camera": the rules of the grass patch that follows the camera
 * (plain C++, unit tested).
 *  - grass only exists within RadiusM of the camera, generated in CellM cells as you walk (and cached),
 *  - dense up close, thinner further out (tufts there are bigger, so it still reads as full),
 *  - over the last FadeM the material sinks tufts into the ground, so the edge melts away instead of popping,
 *  - looking through the sniper scope the patch jumps to where it points, so zoomed-in ground has grass too.
 */
struct ANDROIDGAME2_API FGrassRingRules
{
	static constexpr float RadiusM = 18.f;
	static constexpr float FadeM = 5.f;
	static constexpr float CellM = 6.f;
	/** Full density within this distance. */
	static constexpr float NearM = 6.f;
	/** Tufts per square metre up close, and at the edge of the patch. */
	static constexpr float NearDensity = 22.f;
	static constexpr float FarDensity = 6.f;
	/** The heaviest tuft variant (0, the thick carpet) is only used this close. */
	static constexpr float HeavyVariantM = 10.f;
	/** Re-place the patch after the camera moved this far. */
	static constexpr float RebuildMoveM = 3.f;
	/** The material sinks tufts between these distances from the patch centre: fully gone just before its edge. */
	static constexpr float FadeEndM = RadiusM - 0.5f;
	static constexpr float FadeStartM = FadeEndM - FadeM;
	/** Looking through a scope, the patch moves to where the scope points (up to this far). */
	static constexpr float ScopeReachM = 400.f;

	/** Clumps per square metre at this distance from the camera (0 beyond the radius). */
	static float Density(float DistM);
	/** Chance a candidate (generated at NearDensity) is shown at this distance. */
	static float KeepChance(float DistM) { return Density(DistM) / NearDensity; }
	/** Size multiplier: 1 near, growing towards the edge so sparse grass still covers the ground. */
	static float ScaleAt(float DistM);
	static FIntPoint CellOf(const FVector2D& WorldMetres);
	/** Expected number of clumps in a patch fully on grass (for budgeting). */
	static float ExpectedCount();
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

/** Fills a cell (world-metre cell coordinates, see FGrassRingRules::CellOf) with candidates at NearDensity. */
using FGrassCellGenerator = TFunction<void(const FIntPoint& Cell, TArray<FGrassCandidate>& Out)>;

/** Keeps the grass patch around the camera up to date (one instanced mesh per clump variant). */
UCLASS()
class ANDROIDGAME2_API UGrassRingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrassRingComponent();

	static const FName LayerTag;

	void Init(USceneComponent* AttachTo, const TArray<UStaticMesh*>& Meshes, UMaterialInterface* InMaterial, FGrassCellGenerator InGenerator);
	/** Re-place the patch around this point (world cm) if it moved enough (or always, with bForce). */
	void Refresh(const FVector& Center, bool bForce = false);
	int32 GetVisibleCount() const { return Visible; }
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetLayers() const { return Layers; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	const TArray<FGrassCandidate>& GetCell(const FIntPoint& Cell);
	/** Camera position, or the ground the scope points at while the player looks through one. */
	FVector PickCenter(bool& bOutScoped) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Layers;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Material;

	FGrassCellGenerator Generator;
	TMap<FIntPoint, TArray<FGrassCandidate>> Cache;
	FVector LastCenter = FVector::ZeroVector;
	bool bHasCenter = false;
	bool bWasScoped = false;
	int32 Visible = 0;
	TArray<TArray<FTransform>> Scratch;
};
