#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TreeImpostors.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * Far trees are flat pictures (plain C++, unit tested): a downloaded tree is drawn as its real 3D model only within
 * Near3DMetres of the camera, or while the sniper rifle is in hand and points near it (with or without aiming, so the
 * scope always shows real trees); otherwise as a flat picture of it that faces the camera (SM_TreeCard_<n>, 8 views, M_TreeView), which is far cheaper.
 */
struct ANDROIDGAME2_API FTreeImpostorRules
{
	static constexpr float Near3DMetres = 50.f;
	/** Extra distance before a 3D tree drops back to a 2D picture (stops HISM rebuild thrashing when strafing near the cutoff). */
	static constexpr float HysteresisMetres = 4.f;
	/** Half-angle of the cone round where the sniper points (its scope shows 16 degrees across) that keeps 3D trees. */
	static constexpr float SniperConeDegrees = 13.f;
	static constexpr float SniperHysteresisDegrees = 2.f;
	/** Re-check this often (seconds), faster while the sniper is in hand (the cone moves with the view). */
	static constexpr float CheckInterval = 0.25f;
	static constexpr float SniperCheckInterval = 0.1f;

	/**
	 * Should this thing be drawn in 3D? Target: the point to test (a tree's middle, a creature's chest), AimDir: unit
	 * view direction (only used with the sniper in hand). Also used for the spear creatures (NearMetres 60).
	 */
	static bool Wants3D(const FVector& TargetCm, const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir, float NearMetres = Near3DMetres);
	/** Same as Wants3D, with a buffer band so a tree already in 3D stays 3D until HysteresisMetres further out. */
	static bool Wants3DWithHysteresis(const FVector& TargetCm, const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir, bool bCurrently3D, float NearMetres = Near3DMetres);
	/** Trees are tested at this height above their base (their middle). */
	static constexpr float TreeMiddleCm = 400.f;
	/** Picture (SM_TreeCard_<n>) of a downloaded tree mesh by name (SM_QT_Pine_3 -> 2), INDEX_NONE if none. */
	static int32 PictureFor(const FString& MeshName);
	static constexpr int32 NumPictures = 16;
	/** The Lake's trees outside the fog never turn into pictures: the simple 3D model of the tree with this picture number (tools/art/tree_far.py). */
	static constexpr int32 FarTriangles = 100;
	static FString FarMesh(int32 Picture);
};

/** Every downloaded tree, as a 3D model near the camera / where the sniper points and as a picture (the Lake's outside the fog: a simple 3D model) elsewhere. */
UCLASS()
class ANDROIDGAME2_API UTreeImpostorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTreeImpostorComponent();

	struct FTree
	{
		int32 Model = 0;        // index into the 3D layers
		int32 Picture = 0;      // index into the 2D layers
		FTransform Transform;   // the 3D model's
		FTransform CardTransform;
		FLinearColor Leaves = FLinearColor(0.f, 0.f, 0.f); // FTreeColours::InstanceData (layers with custom data only)
		bool b3D = false;
		bool bGone = false;     // struck down: neither of its two instances shows
		int32 ModelInstance = INDEX_NONE;   // this tree's own instance in its 3D layer / picture layer: both
		int32 PictureInstance = INDEX_NONE; // always exist, the unused one is shrunk to nothing (HiddenScale)
	};

	/** Scale of the hidden copy (tiny, not 0: a zero scale breaks the normals). */
	static constexpr float HiddenScale = 1e-3f;

	/** Layers: one instanced component per 3D model (materials set by the caller) and per picture. */
	void Init(const TArray<UInstancedStaticMeshComponent*>& InModels, const TArray<UInstancedStaticMeshComponent*>& InPictures, TArray<FTree>&& InTrees);
	/**
	 * Re-sort every tree for this view. Only the trees that switch change (their two instances swap sizes); the layers
	 * are never rebuilt, so the other trees never blink.
	 */
	void Update(const FVector& EyeCm, bool bSniperInHand, const FVector& AimDir);
	/** Struck down (both its instances hidden) / standing again. */
	void SetGone(int32 Tree, bool bGone);
	int32 Num3D() const;
	/** Graphics setting (SETTINGS -> TREES): real 3D trees within this many metres; re-sorted at the next update. */
	void SetNearMetres(float InMetres) { NearMetres = FMath::Max(InMetres, 1.f); Wait = 0.f; }
	float GetNearMetres() const { return NearMetres; }
	int32 NumTrees() const { return Trees.Num(); }
	const TArray<FTree>& GetTrees() const { return Trees; }
	const UInstancedStaticMeshComponent* GetModelLayer(int32 Model) const { return Models.IsValidIndex(Model) ? Models[Model].Get() : nullptr; }
	const UInstancedStaticMeshComponent* GetPictureLayer(int32 Picture) const { return Pictures.IsValidIndex(Picture) ? Pictures[Picture].Get() : nullptr; }
	/** Trees that switched in the last Update (for tests). */
	int32 LastSwitched() const { return Switched; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Models;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pictures;
	TArray<FTree> Trees;
	bool bFirst = true;
	float Wait = 0.f;
	float NearMetres = FTreeImpostorRules::Near3DMetres;
	int32 Switched = 0;
};
