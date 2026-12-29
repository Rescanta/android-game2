#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "World/GrassRing.h"
#include "GrassField.generated.h"

/** The flat 2D grass seen through a scope: how it is laid out (plain C++). */
struct ANDROIDGAME2_API FGrassFieldRules
{
	/** One instanced mesh per tile: only those in the (narrow) scope view are drawn. */
	static constexpr int32 CellsPerTile = 4;
	static constexpr float CellM = 10.f;
	static constexpr float Density = 0.9f; // per m2, as the 2D ring round the camera has at its edge
	static constexpr float Scale = 1.7f;   // the same
	/** Work per frame while the field is being laid out. */
	static constexpr double BudgetSeconds = 0.0012;

	static FGrassPatchSpec Spec();
};

/**
 * Flat 2D grass on every grass spot of the map, for aiming with any gun (user's wish: nothing may appear where the sniper
 * rifle points, and no bare green ground beyond the grass). Laid out once, a little every frame from the start of the map on (also while the menus pause it), and then
 * never touched again; it is only DRAWN while the player aims, so it costs nothing otherwise. It begins where
 * the grass round the camera ends (M_GrassFar's InStart..InEnd).
 */
UCLASS()
class ANDROIDGAME2_API UGrassFieldComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrassFieldComponent();

	/** HalfM: the map's half size in metres round the owner. */
	void Init(USceneComponent* AttachTo, UStaticMesh* Card, UMaterialInterface* InMaterial, FGrassCellGenerator InGenerator, const FVector2D& HalfM);
	/** The grass round the camera ends here: metres from Ring's centre between which the field rises. */
	void SetInner(UGrassRingComponent* InRing, float InStartM, float InEndM);
	/** Lays out more of the field for up to this long; true once all of it is there. */
	bool Build(double Seconds);
	bool IsBuilt() const { return NextTile >= NumTiles.X * NumTiles.Y; }
	int32 GetCount() const { return Count; }
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& GetTiles() const { return Tiles; }
	class UMaterialInstanceDynamic* GetMaterialInstance() const { return Material; }
	bool IsShown() const { return bShown; }

	/** Enable/disable the aiming 2D grass field (disabled when Grass quality is Off). */
	void SetEnabled(bool bInEnabled) { bEnabled = bInEnabled; }
	bool IsEnabled() const { return bEnabled; }

	/** For measurements: -1 = as in the game, 0 = never, 1 = always drawn. */
	int32 ForceShown = -1;

	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Show(class APlayerController* PC, bool bShow);

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Tiles;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Material;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Parent;
	TWeakObjectPtr<UGrassRingComponent> Ring;
	TWeakObjectPtr<class APlayerController> ShownFor;
	FGrassCellGenerator Generator;
	FIntPoint FirstCell = FIntPoint::ZeroValue;
	FIntPoint NumTiles = FIntPoint::ZeroValue;
	int32 NextTile = 0;
	int32 NextCell = 0; // in that tile
	TArray<FTransform> Pending;
	TArray<FGrassCandidate> Scratch;
	FVector Center = FVector(1e9f);
	int32 Count = 0;
	bool bShown = false;
	bool bEnabled = true;
};
