#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/LakeTerrain.h"
#include "LakeWorld.generated.h"

class UGrassRingComponent;
class UProceduralMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * Builds the whole lake map procedurally from FLakeTerrain: terrain, water, forest, rocks, the yard from the
 * reference video (IBC tank, hydrangeas, wooden tripod, planks, stone bank), the two-storey dark red brick house,
 * a small pier and the invisible boundary inside the forest.
 *
 * Generated at load (PostInitializeComponents) in game worlds and in OnConstruction for the editor preview.
 * Nothing generated is saved, so the map file stays tiny and the layout can be changed in code.
 */
UCLASS()
class ANDROIDGAME2_API ALakeWorld : public AActor
{
	GENERATED_BODY()

public:
	ALakeWorld();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;

	const FLakeTerrain& GetTerrain() const { return Terrain; }

	/** Water surface height in world units (cm). */
	float GetWaterZ() const { return GetActorLocation().Z; }
	/** Ground height (cm, world) at a world XY position. */
	float GetGroundZ(const FVector2D& WorldXY) const;
	/** True if a world XY position is over the lake (ground below the water surface). */
	bool IsOverWater(const FVector2D& WorldXY) const;
	FTransform GetPlayerSpawnTransform() const;

	/**
	 * Cheaper rendering for phones (on Android, or with -mobileperf to preview it on the PC): lower resolution,
	 * one shadow cascade, sky lighting captured once instead of every frame. Measured on a Redmi Note 11
	 * (Adreno 610): GPU-bound by pixels, 14 fps at 1536x720 -> ~30 fps at 70 % resolution.
	 */
	static bool UseLowEndRendering();
	static void ApplyLowEndRenderingSettings();

	/** Finds the lake world in a world (nullptr if the level has none). */
	static ALakeWorld* Find(const UWorld* World);
	/** Moves the sun along its daily circle (DayRules): 0 = start of the day, 1 = back where it started. */
	void SetSunProgress(float Progress);

	/** Rebuild everything (also callable from the editor details panel). */
	UFUNCTION(CallInEditor, Category = "Lake")
	void Rebuild();

	/** Random seed for tree/rock placement. */
	UPROPERTY(EditAnywhere, Category = "Lake")
	int32 Seed = 1337;

	/** Terrain grid spacing in metres. */
	UPROPERTY(EditAnywhere, Category = "Lake", meta = (ClampMin = "1.0"))
	float GridSpacing = 3.f;

	/** Build in the editor viewport too (slower editing, but you see the map). */
	UPROPERTY(EditAnywhere, Category = "Lake")
	bool bPreviewInEditor = true;

	/** Density multiplier for the separate trees, rocks and bushes in the meadow (the dense forest is one mesh). */
	UPROPERTY(EditAnywhere, Category = "Lake", meta = (ClampMin = "0.2", ClampMax = "2.0"))
	float ForestDensity = 1.f;

	/**
	 * Close-up detail (grass tufts, extra leaf clumps and branches on trees, trunks and foliage on the forest edge)
	 * is only drawn within this distance of the camera; further away the map looks as before.
	 */
	static constexpr float NearDetailMetres = 30.f;

	/** The grass: procedural tufts (SM_GrassTuft_<n>, M_Grass with wind) in a dense patch that follows the camera. */
	UGrassRingComponent* GetGrassRing() const { return GrassRing; }
	class UTreeImpostorComponent* GetTreeSwap() const { return TreeSwap; }
	UGrassRingComponent* GetAimGrass() const { return AimGrass; }
	UGrassRingComponent* GetFarGrass() const { return FarGrass; }

	/** Around-the-lake resolution of the fog sheets round the map (columns). */
	UPROPERTY(EditAnywhere, Category = "Lake", meta = (ClampMin = "64"))
	int32 ForestColumns = 960;

private:
	void Build();
	void ClearGenerated();
	void LoadAssets();
	void BuildTerrain();
	void BuildWater();
	void BuildVegetation();
	void BuildForest();
	/** The camera-following patch of grass (UGrassRingComponent): dense near, sparse further, sinking at the edge. */
	void BuildGrassRing();
	/** Grass may grow here (terrain metres): meadow, not water/gravel/paths/forest floor/inside the house. */
	bool IsGrassSpot(const FVector2D& P) const;
	void GenerateGrassCell(const FIntPoint& Cell, const struct FGrassPatchSpec& Spec, int32 Variants, uint32 Salt, TArray<struct FGrassCandidate>& Out) const;
	void BuildShoreStones();
	void BuildYard();
	void BuildHouse();
	void BuildPier();
	void BuildBoundary();
	/** Sky dome with M_Sky (IsSky): the mobile renderer draws the SkyAtmosphere only on such a mesh. */
	void BuildSky();

	/** World-space (cm) point on the ground at a metre-space XY. */
	FVector GroundPoint(const FVector2D& MetresXY, float ZOffsetMetres = 0.f) const;

	UHierarchicalInstancedStaticMeshComponent* MakeFoliage(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide, bool bShadows, float CullStartMetres);
	/** Box from the engine cube: Center/Size in world cm, rotation in world space. Batched per material. */
	void AddBox(UMaterialInterface* Material, const FVector& Center, const FVector& Size, const FQuat& Rotation = FQuat::Identity);
	/** Cylinder from the engine cylinder between two world-space points (cm). */
	void AddCylinder(UMaterialInterface* Material, const FVector& A, const FVector& B, float Radius);
	UInstancedStaticMeshComponent* GetBatch(UStaticMesh* Mesh, UMaterialInterface* Material);

	FLakeTerrain Terrain;

	UPROPERTY(VisibleAnywhere, Category = "Lake")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActorComponent>> Generated;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Batches;

	// Assets (resolved by path at build time; see LoadAssets).
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> TrunkMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CanopyRoundMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CanopyTallMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CanopyFarMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> BushMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> RockMeshes;

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatTerrain;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatWater;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatBark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatLeaves;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatLeavesFar;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatGrass;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> GrassMeshes;
	/** Downloaded trees (Quaternius MegaKit, SM_QT_*; slot 0 bark, 1 leaves): leafy, pine, twisted (blossom). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> NiceLeafy;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> NicePine;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> NiceTwisted;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceBark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceBarkTwisted;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceLeaves;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNicePine;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceBlossom;
	UPROPERTY(Transient) TObjectPtr<UGrassRingComponent> GrassRing;
	/** Downloaded trees: 3D near the camera / where the sniper points, pictures elsewhere. */
	UPROPERTY(Transient) TObjectPtr<class UTreeImpostorComponent> TreeSwap;
	/** The same dense grass where the sniper rifle points (while it is in hand). */
	UPROPERTY(Transient) TObjectPtr<UGrassRingComponent> AimGrass;
	/** Flat 2D grass in a wide ring past the dense tufts. */
	UPROPERTY(Transient) TObjectPtr<UGrassRingComponent> FarGrass;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> GrassCardMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatGrassFar;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatHydrangea;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRock;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatBrick;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRoof;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatWood;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatPlaster;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatConcrete;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatPlastic;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatMetal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatGlass;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatWhitePaint;

	bool bBuilt = false;
};
