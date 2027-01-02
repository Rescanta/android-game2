#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/MultiRules.h"
#include "World/BakedLight.h"
#include "World/BigCastleNav.h"
#include "World/GrandCastleNav.h"
#include "World/LabyrinthNav.h"
#include "World/LabyrinthLayout.h"
#include "World/LakeTerrain.h"
#include "World/ShadowPainter.h"
#include "LakeWorld.generated.h"

class UGrassRingComponent;
class UProceduralMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * Builds the whole lake map procedurally from FLakeTerrain: terrain, water, forest, rocks, the yard from the
 * reference video (IBC tank, mossy boulders, wooden tripod, planks, stone bank), the two-storey dark red brick house,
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
	float GetWaterZ() const;
	/** Ground height (cm, world) at a world XY position. */
	float GetGroundZ(const FVector2D& WorldXY) const;
	/** True if a world XY position is over the lake (ground below the water surface). */
	bool IsOverWater(const FVector2D& WorldXY) const;
	/** True if a world XY position is on the lake's wooden pier. */
	bool IsOnPier(const FVector2D& WorldXY) const;
	/** True if a world feet position is on top of the brick house roof (triggers landmine explosion). */
	bool IsOnHouseRoof(const FVector& WorldFeetPos) const;
	FTransform GetPlayerSpawnTransform() const;

	/**
	 * Cheaper rendering for phones (on Android, or with -mobileperf to preview it on the PC): lower resolution,
	 * one shadow cascade, sky lighting captured once instead of every frame. Measured on a Redmi Note 11
	 * (Adreno 610): GPU-bound by pixels, 14 fps at 1536x720 -> ~30 fps at 70 % resolution.
	 */
	static bool UseLowEndRendering();
	/**
	 * How many lamps may light one 64 px tile of the screen on the phone. Unreal's Android default is 8 and DROPS the rest, so in the
	 * Grand Castle (97 lamps then, none since its torch light is baked) whole tiles of far halls turned black, others at every step. Only lamps that reach the tile are added up, so near views cost the same.
	 */
	static constexpr int32 MaxLightsPerTile = 32;
	static void ApplyLowEndRenderingSettings();

	/** Finds the lake world in a world (nullptr if the level has none). */
	static ALakeWorld* Find(const UWorld* World);
	/**
	 * Sets the time of day for a level (DayRules::Stage; the sun then stays put): the sun (or the moon), the drawn
	 * shadows for it (World/ShadowPainter, drawn once per stage and kept), how bright the unlit grass / fog / tree
	 * pictures are, and at night the two fires (AFireplace) and a darker exposure.
	 */
	void SetSunStage(int32 StageIndex);
	int32 GetSunStage() const { return CurrentStage; }
	bool IsNight() const { return bNight; }
	/** The shared material parameters (MPC_Lake: Unlit, Night, ShadowRect, fires, the torch); nullptr without content. */
	static class UMaterialParameterCollection* GetLakeParameters();
	/** The drawn-shadow picture of a stage (made on first use). */
	class UTexture2D* GetShadowTexture(int32 StageIndex);
	/** Pixels of the drawn-shadow picture (Size x Size, see ShadowMapSize), for tests. */
	TArray<uint8> PaintShadows(int32 StageIndex) const;
	static constexpr int32 ShadowMapSize = 2048;
	/** Moonlight (the night stage's directional light). */
	static constexpr float MoonIntensity = 0.35f;
	/** The exposure held at night (EV100; see NightExposure). */
	static constexpr float NightExposureEV100 = 2.5f;
	static float NightExposure();
	/** The compass direction the sunlight travels in for a stage (degrees, world). */
	float SunYawFor(int32 StageIndex) const;
	const TArray<struct FShadowCaster>& GetShadowCasters() const { return ShadowCasters; }

	/** SURVIVAL: the flat square field in fog (FLakeTerrain::bArena) instead of the lake. */
	bool IsArena() const { return Terrain.bArena; }
	/** TEST: totally plain flat square floor (no grass, no fog, nothing else at all). */
	bool IsPlainArena() const { return Terrain.bPlainArena; }
	/** SURVIVAL MULTIPLAYER on NOTHINGNESS: the plain square with the fog band only at its edges. */
	bool IsMultiArena() const { return Terrain.bEdgeFog; }
	/** A SURVIVAL MULTIPLAYER game, whichever map (known on both phones). */
	bool IsMultiplayer() const { return bMultiplayer; }
	/** The map of the multiplayer game this world is loaded for: the host's own "?MultiMap=", on the joining phone what
	 *  the host told it (ALakeGameMode::GameWelcomePlayer). */
	static MultiRules::EMap MultiMapOf(const UWorld& World);
	/** The same with the labyrinth's maze in it (MultiRules::OptionOf). */
	static FString MultiOptionOf(const UWorld& World);
	/** The multiplayer map being shown. */
	MultiRules::EMap GetMultiMap() const;
	/** CASTLE DEFENCE: open 3D hilltop castle courtyard overlooking an alpine valley. */
	bool IsCastle() const { return Terrain.bCastle; }
	/** SURVIVAL 2: shattered circular concrete ruined arena from the reference video. */
	bool IsRuins() const { return Terrain.bRuins; }
	/** LABYRINTH: the stone mazes of World/LabyrinthLayout, one per level. */
	bool IsLabyrinth() const { return Terrain.bLabyrinth; }
	/** Which MAZE it is (the level it is in the menu: LabyrinthRules::LevelOf). */
	int32 GetLabyrinthLevel() const { return Terrain.LabyrinthLevel; }
	/** One frame of a labyrinth being played: keys, doors and one-way gates for a player whose feet are here (world cm). */
	LabyrinthLayout::FRun::FEvents TickLabyrinth(const FVector& PlayerFeet, float DeltaSeconds) { return TickLabyrinth(MakeArrayView(&PlayerFeet, 1), DeltaSeconds); }
	LabyrinthLayout::FRun::FEvents TickLabyrinth(TArrayView<const FVector> PlayersFeet, float DeltaSeconds);
	/** The joined phone: shows what the host's labyrinth has open and taken (bits). */
	void ShowLabyrinth(uint32 Keys, uint32 OpenGates, float DeltaSeconds);
	const LabyrinthLayout::FRun& GetLabyrinthRun() const { return LabyrinthRun; }
	/** GRAND CASTLE (Survival map): full 4/4 First Floor (16,384 m², 36 torchlit halls) of a huge medieval castle. */
	bool IsGrandCastle() const { return Terrain.bGrandCastle; }
	/** SURVIVAL -> BIG CASTLE: 18,000 m² torchlit fortress (Floor 1 + Floor 2 Q1, no enemies yet). */
	bool IsBigCastle() const { return Terrain.bBigCastle; }
	class UBigCastleTorchesComponent* GetBigCastleTorches() const { return BigCastleTorches; }
	/** The torch light worked out beforehand for this map's rooms (IsUsed() false: it has none). */
	const FBakedLight& GetBakedLight() const { return BakedLight; }
	/** GRAND CASTLE: nothing there is lit by a lamp, so the "sun" plays the torch light around the camera for everything that moves. */
	void UpdateMoversLight(const FVector& Eye, float DeltaSeconds);
	/** Labyrinth levels after 13: switches the torches' lamps for somebody looking from here (world cm). A lamp comes on a cell before
	 *  anything it lights could be seen, so nothing pops. */
	void UpdateLabyrinthLamps(const FVector& Eye);
	const TArray<TObjectPtr<UPointLightComponent>>& GetLabyrinthLamps() const { return LabyrinthLamps; }
	static constexpr float LabyrinthLampRadiusM = 10.5f;
	/** CASTLE DEFENCE: invisible outer cliff rail (blocks player/ground allies; flyers ignore it). */
	UInstancedStaticMeshComponent* GetCastleBoundary() const { return CastleBoundary; }
	/** SURVIVAL: the fog for a viewer there (thinnest in the middle of the field, SurvivalRules::VisibleMetres). */
	void UpdateArenaFog(const FVector& ViewLocation);
	/** The colour of the survival fog. */
	static inline const FLinearColor ArenaFogColor = FLinearColor(0.62f, 0.66f, 0.7f);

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

	/** Density multiplier for the separate trees and rocks in the meadow (the dense forest is one mesh). */
	UPROPERTY(EditAnywhere, Category = "Lake", meta = (ClampMin = "0.2", ClampMax = "2.0"))
	float ForestDensity = 1.f;

	/**
	 * Close-up detail (grass tufts, extra leaf clumps and branches on trees, trunks and foliage on the forest edge)
	 * is only drawn within this distance of the camera; further away the map looks as before.
	 */
	static constexpr float NearDetailMetres = 30.f;

	/** The grass: procedural tufts (SM_GrassTuft_<n>, M_Grass with wind) in a dense patch that follows the camera. */
	UGrassRingComponent* GetGrassRing() const { return GrassRing; }
	/** User's wish: trees closer to the edge than CloseToFogMetres are moved to at least FarFromFogMetres from it, all but TreesLeftAtFog. */
	static constexpr float CloseToFogMetres = 14.f;
	static constexpr float FarFromFogMetres = 20.f;
	static constexpr int32 TreesLeftAtFog = 3;
	/** Green spruces on the meadow (user's wish). */
	static constexpr int32 NumSpruces = 10;
	/** Which version of their model the bare trees in the fog use: 0 = by distance (100 triangles near, 21 from ~37 m, tools/art/dead_trees.py), 1 = always the simple one. */
	static constexpr int32 FogTreeLod = 0;
	void SetFogTreeLod(int32 Lod);
	const TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& GetFogTreeLayers() const { return FogTreeLayers; }
	/** The second row of them, deep in the fog: flat pictures that turn to the camera. */
	const TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& GetFogPictureLayers() const { return FogPictureLayers; }
	class UTreeImpostorComponent* GetTreeSwap() const { return TreeSwap; }
	UGrassRingComponent* GetFarGrass() const { return FarGrass; }
	class UGrassFieldComponent* GetGrassField() const { return GrassField; }
	/** Applies FGameSettings::Get().Grass to the 3D/2D grass patches immediately (SETTINGS -> GRASS). */
	void ApplyGrassQuality();

	/** Applies FGameSettings::Get().Trees to the downloaded trees (3D model distance). */
	void ApplyTreeQuality();

	/**
	 * The big (~1 m) stones a hurt giant can pick up and throw (FGiantStoneThrow): the map's FLakeTerrain::BigStones
	 * plus stones that were thrown and now lie where they landed. Each has an invisible box collider (as do all the
	 * bigger rocks: their mesh hulls didn't stop the player on the phone).
	 */
	struct FBigStone
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UPrimitiveComponent> Collider;
		FVector Location = FVector::ZeroVector; // world cm (its base)
		float RadiusCm = 60.f;
		bool bTaken = false;
	};
	const TArray<FBigStone>& GetBigStones() const { return BigStones; }
	/** Nearest big stone not yet taken within MaxDistCm (to its edge, 2D) of Near; INDEX_NONE if none. */
	int32 FindFreeBigStone(const FVector& Near, float MaxDistCm, float* OutDistCm = nullptr) const;
	/** Distance (2D, to the edge) from Near to that stone; < 0 if it is gone. */
	float DistanceToBigStone(int32 Index, const FVector& Near) const;
	/** Picked up: hidden and no longer solid. Returns false if someone took it first. */
	bool TakeBigStone(int32 Index, UStaticMesh*& OutMesh, FTransform& OutTransform);
	/** A thrown stone has landed: it can be picked up again. */
	int32 AddBigStone(UStaticMeshComponent* Mesh, UPrimitiveComponent* Collider, float RadiusCm);
	UMaterialInterface* GetRockMaterial() const { return MatRock; }
	/** A random rock (what a giant rips out of the ground); null without the assets. */
	UStaticMesh* GetRandomRockMesh() const { return RockMeshes.Num() ? RockMeshes[FMath::RandHelper(RockMeshes.Num())].Get() : nullptr; }
	/** An invisible solid box round a rock mesh instance (world transform); Owner = whose component it is. */
	static class UBoxComponent* MakeStoneCollider(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FTransform& WorldT, bool bMovable);

	/** Metres in the map's own frame (CastleLayout, FLakeTerrain). */
	FVector ToMetres(const FVector& World) const { return (World - GetActorLocation()) / 100.f; }
	/** The floor (world Z) under a point: like GetGroundZ, but CASTLE DEFENCE has three storeys (feet or anything above the
	 *  floor it stands on; CastleLayout::FloorBelow). */
	float GetFloorZ(const FVector& World) const;
	/** CASTLE DEFENCE: where (world XY) somebody walking from FromFeet to ToFeet goes next: through doors, up and down
	 *  stairs (CastleNav). The goal is first moved to the nearest spot of its room one can stand on. OutLengthCm: the
	 *  whole way. */
	FVector2D CastleWalkPoint(const FVector& FromFeet, const FVector& ToFeet, float* OutLengthCm = nullptr) const;
	/** GRAND CASTLE: the way through its halls (made on first use; ALakeGameMode asks for it while the map loads), with the
	 *  wall-gun walls standing now. */
	FGrandCastleNav& GetGrandCastleNav() const;
	/** BIG CASTLE: the same for its halls. */
	FBigCastleNav& GetBigCastleNav() const;
	/** LABYRINTH: the enemies' way through it (made on first use), with the doors opened so far. */
	const FLabyrinthNav& GetLabyrinthNav() const;
	/** The invisible wall round the lake map just inside the fog (bosses coming out of the woods walk through it). */
	UInstancedStaticMeshComponent* GetBoundary() const { return Boundary; }

	/**
	 * Trees the giants and the boss brute can strike down in one blow: every tree with a solid trunk (meadow, yard, in
	 * front of the forest; the castle's four courtyard trees). FellTree hides the tree and its trunk, takes its drawn
	 * shadow away and lets an AFallenTree topple over in its place. They stand again on the next day (RestoreTrees).
	 */
	struct FFellableTree
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Trunk; // the invisible solid trunks
		int32 TrunkInstance = INDEX_NONE;
		FTransform TrunkT;
		int32 Swap = INDEX_NONE;                             // its index in TreeSwap, or
		TWeakObjectPtr<UInstancedStaticMeshComponent> Layer; // its own always-3D instance
		int32 LayerInstance = INDEX_NONE;
		TWeakObjectPtr<UStaticMesh> Mesh;
		FTransform MeshT;
		TWeakObjectPtr<UMaterialInterface> Bark, Leaves;
		FLinearColor LeafColour = FLinearColor(0.f, 0.f, 0.f); // FTreeColours::InstanceData
		bool bFelled = false;
	};
	/** Where the old tree with the bark from the user's photo (SM_OldTree) stands: yard frame, metres. */
	static FVector2D OldTreeLocal() { return FVector2D(4.f, 17.f); }
	const TArray<FFellableTree>& GetFellableTrees() const { return FellableTrees; }
	/** The standing tree whose trunk (Comp) was hit at Where; INDEX_NONE if that is no tree. */
	int32 FindTree(const UPrimitiveComponent* Comp, const FVector& Where) const;
	bool FellTree(int32 Index, const FVector& Dir);
	/** The first standing tree (trunk, branches or leaves) a straight wire from Start along Dir meets between Near and Range. */
	bool TraceTrees(const FVector& Start, const FVector& Dir, float Near, float Range, FVector& OutHook) const;
	/** All felled trees stand again (a new day). */
	void RestoreTrees();

	/** CASTLE DEFENCE: the Great Hall's back gate is smashed open by the day-4 giant (hidden, no longer solid). */
	void BreakCastleGate();
	/** Quietly shows the gate whole or already broken (a day starts, a save is loaded). */
	void SetCastleGateBroken(bool bBroken);
	bool IsCastleGateBroken() const { return bCastleGateBroken; }

	/** Lake map house: always stands intact on every day (never turns into ruins). */
	static bool IsHouseRuinedOnDay(int32 Day) { return false; }
	void SetHouseRuined(bool bRuined);
	/** The hut on chicken legs is there only on days with archers in it (HutArcherRules::IsHutOnDay). */
	static bool IsChickenHutOnDay(int32 Day);
	void SetChickenHutPresent(bool bPresent);
	bool IsHouseRuined() const { return bHouseRuined; }

	/** Around-the-lake resolution of the fog sheets round the map (columns). */
	UPROPERTY(EditAnywhere, Category = "Lake", meta = (ClampMin = "64"))
	int32 ForestColumns = 960;

private:
	/** One stage's drawn shadows as plain data, so they can be painted on another thread. */
	struct FShadowJob
	{
		TArray<FShadowCaster> Casters;
		TArray<FVector2D> Fires;
		FVector2D Half = FVector2D(100.f, 100.f);
		FVector2D Mid = FVector2D::ZeroVector;
		TArray<FShadowCaster> YardCasters; // the castle's closed yard, two storeys lower: a picture of its own set into the big one
		float Elevation = 45.f, Yaw = 0.f;
		bool bNight = false;
		int32 Blur = 1;
	};
	FShadowJob MakeShadowJob(int32 StageIndex) const;
	static TArray<uint8> PaintShadowJob(const FShadowJob& Job);
	/** Paints the current stage's shadows again in the background and swaps them in (a tree fell). */
	void RepaintShadows();
	int32 ShadowSerial = 0;
	void SetTreeStanding(FFellableTree& Tree, bool bStanding);
	TArray<FFellableTree> FellableTrees;
	/** Notes a downloaded tree by the spot it stands on; RegisterTrunks then pairs the trunks with them. */
	TMap<FIntVector, FFellableTree> TreesByFoot;
	static FIntVector FootKey(const FVector& P) { return FIntVector(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z)); }
	void RegisterTrunks(UInstancedStaticMeshComponent* Trunks, const TArray<FTransform>& TrunkTransforms);

	void Build();
	void ClearGenerated();
	/** Loads the scenery of the map being built, and of no other map. */
	void LoadAssets();
	void LoadNatureAssets();
	void BuildTerrain();
	void BuildWater();
	void BuildVegetation();
	/** Puts downloaded trees up: full models near the camera, simple ones further away (TreeSwap), in their leaf colours, with solid trunks. */
	void PlaceTrees(const TMap<UStaticMesh*, TArray<FTransform>>& NiceT, const TMap<const UStaticMesh*, TArray<FLinearColor>>& NiceColour,
		const TArray<FTransform>& TrunkCollideT, const UStaticMesh* OldTree);
	/** Its drawn shadow. */
	void AddTreeShadow(const UStaticMesh& Mesh, const FTransform& T, bool bPine, bool bOldTree);
	void BuildForest();
	/** The camera-following patch of grass (UGrassRingComponent): dense near, sparse further, sinking at the edge. */
	void BuildGrassRing();
	/** Grass may grow here (terrain metres): meadow, not water/gravel/paths/forest floor/inside the house. */
	bool IsGrassSpot(const FVector2D& P) const;
	void GenerateGrassCell(const FIntPoint& Cell, const struct FGrassPatchSpec& Spec, int32 Variants, uint32 Salt, TArray<struct FGrassCandidate>& Out) const;
	void BuildShoreStones();
	void BuildYard();
	void BuildHouse();
	void BuildHouseIntact();
	void BuildHouseRuins();
	void ClearHouse();
	/** Box/cylinder helpers that batch into the house's own ISM map so the house can swap intact <-> ruins cleanly. */
	void AddHouseBox(UMaterialInterface* Material, const FVector& Center, const FVector& Size, const FQuat& Rotation = FQuat::Identity);
	void AddHouseCylinder(UMaterialInterface* Material, const FVector& A, const FVector& B, float Radius);
	UInstancedStaticMeshComponent* GetHouseBatch(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide = true);
	/** The hut on chicken legs (AChickenHut, World/ChickenHutRules.h), spawned in game worlds only. */
	void BuildChickenHut();
	/** The big old 3+ storey mossy-stone castle across the lake (World/LakeWorldLakeCastle.cpp). */
	void BuildLakeCastle();
public:
	class AChickenHut* GetChickenHut() const { return ChickenHut; }
private:
	void BuildPier();
	void BuildBoundary();
	/** Sky dome with M_Sky (IsSky): the mobile renderer draws the SkyAtmosphere only on such a mesh. */
	void BuildSky();
	/** The Lake's photo sky (M_LakeSky) in the light of the current sun stage. */
	void ApplySkyStage();
	/** SURVIVAL: invisible walls round the square field, the fog and a dome for it to cover. */
	void BuildArena();
	/** Survival floor: plain grey (no grass texture). */
	UMaterialInterface* ArenaFloorMaterial();
	/** TEST: totally plain flat square floor with invisible walls at its edge, no fog or grass. */
	void BuildPlainArena();
	/** TUTORIAL: something else to see in every direction (World/LakeWorldTutorial.cpp). */
	void BuildTutorialScenery();
	static bool IsInTutorialRuin(const FVector2D& MetresXY);
	/** SURVIVAL MULTIPLAYER: see-through fog sheets round the square's edges (MultiRules::FogLayer*), the last solid. */
	void BuildEdgeFog();
	/** CASTLE DEFENCE: full 3D hilltop castle courtyard, keep, towers, battlements and outside valley panorama (World/LakeWorldCastle.cpp). */
	void BuildCastle();
	void BuildCastleOutsideTerrain();
	void BuildCastleValleyWater();
	void BuildCastleOutsideScenery();
	void BuildCastleCourtyard();
	void BuildCastleNorthTerrace();
	void BuildCastleCurtainWalls();
	void BuildCastleTowers();
	void BuildCastleKeep();
	void BuildCastleStairs();
	void BuildCastleBoundary();
	/** The two storeys under it and the closed yard with its wings (World/LakeWorldCastleLower.cpp). */
	void BuildCastleLowerWalls();
	void BuildCastleYard();
	void BuildCastleLowerRooms();
	/** Metres, castle frame: a box; the same box on the West and the East side (A0..A1 = |Y|); a mesh. */
	void CastleBox(UMaterialInterface* Mat, float X0, float X1, float Y0, float Y1, float Z0, float Z1);
	void CastleBoxPair(UMaterialInterface* Mat, float X0, float X1, float A0, float A1, float Z0, float Z1);
	void CastleMesh(UStaticMesh* Mesh, UMaterialInterface* Mat, const FVector& AtM, const FVector& Scale, float YawDegrees, bool bCollide);
	/** The indoor version of a material: what wears it gets no sunlight, only the sky's and the baked torch light. */
	UMaterialInterface* Shade(UMaterialInterface* Mat);
	static constexpr const TCHAR* ShadeSuffix = TEXT("_Shade");
	/** SURVIVAL -> BIG CASTLE: Floor 1 (4/4) + Floor 2 (1/4) torchlit medieval fortress (World/LakeWorldBigCastle.cpp). */
	void BuildBigCastle();
	/** Torch light's colour in the baked materials (parameter BakedColor). */
	static const FLinearColor BakedTorchColor;
	/** Torch light worked out beforehand (World/BakedLight.h): the box it covers in this map, in metres from the actor (turned by
	 *  YawDegrees about its lowest corner). Call before the first Shade / Torchlit of the rooms. */
	void UseBakedLight(const FString& Name, const FVector& CornerM, const FVector& SizeM, const FVector& CellM, float Gain, float YawDegrees = 0.f);
	/** -bakelight (tools/bake-light.sh): works the light out for this map, writes its file and quits. */
	void BakeLightIfAsked();
	/** The version of a material that is lit by the baked torch light and by no lamp (needs UseBakedLight). */
	class UMaterialInstanceDynamic* Torchlit(UMaterialInterface* Mat, const FString& NewName);
	/** A burning wall torch or fire: AtM = the foot of its flame (metres from the actor), LightM = where its light starts. Power 0 = no light. */
	void AddTorchFire(const FVector& AtM, const FVector& LightM, float Power, float WidthCm = 42.f, float HeightCm = 76.f);
	/** The map's flames, made on first use (BuildMesh once all are added). */
	class UCastleFlameComponent* GetFlames();
	/** SURVIVAL 2: shattered concrete ruined colosseum pit from the reference video (World/LakeWorldRuins.cpp). */
	void BuildRuins();
	void BuildRuinsTerrain();
	void BuildRuinsSkyAndFog();
	void BuildRuinsArchitecture();
	void BuildRuinsRubbleAndDust();
	void BuildRuinsBoundary();
	/** LABYRINTH: the level's maze in the level's own materials (World/LakeWorldLabyrinth.cpp, World/LabyrinthThemes). */
	void LoadLabyrinthAssets();
	void BuildLabyrinth();
	void BuildLabyrinthGates();
	void MoveLabyrinthGates();
	void BuildLabyrinthProps(int32 TorchStoreys);
	UPointLightComponent* AddLabyrinthLamp(const FVector& AtM, bool bIndoors, float Candelas, const FLinearColor& Color, float RadiusCm);
	/** What moves (LabyrinthLayout::FRun), and per gate / key the parts that show it. */
	LabyrinthLayout::FRun LabyrinthRun;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> LabyrinthGateMovers;
	UPROPERTY(Transient) TArray<TObjectPtr<class UBoxComponent>> LabyrinthGateBlocks;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> LabyrinthKeyMovers;
	float LabyrinthClock = 0.f;
	/** Levels after 13: their torches are real lamps, on only where their light could be seen (UpdateLabyrinthLamps). */
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> LabyrinthLamps;
	int32 LabyrinthLampsCell = INDEX_NONE;
	void AddLabyrinthTorchLamp(const FVector& AtM, float Candelas);
	/** GRAND CASTLE (Survival map): Southwest 1/4 (~4,096 m²) of a colossal castle's first floor (World/LakeWorldGrandCastle.cpp). */
	void BuildGrandCastle();

	/** World-space (cm) point on the ground at a metre-space XY. */
	FVector GroundPoint(const FVector2D& MetresXY, float ZOffsetMetres = 0.f) const;

	UHierarchicalInstancedStaticMeshComponent* MakeFoliage(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide, bool bShadows, float CullStartMetres);
	/** Box from the engine cube: Center/Size in world cm, rotation in world space. Batched per material. */
	void AddBox(UMaterialInterface* Material, const FVector& Center, const FVector& Size, const FQuat& Rotation = FQuat::Identity);
	/** Cylinder from the engine cylinder between two world-space points (cm). */
	void AddCylinder(UMaterialInterface* Material, const FVector& A, const FVector& B, float Radius);
	/** Adds one instance of an arbitrary static mesh (batched by mesh+material, optional collision). */
	void AddMeshInstance(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& WorldTransform, bool bCollide = true);
	UInstancedStaticMeshComponent* GetBatch(UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollide = true);

	FLakeTerrain Terrain;
	bool bMultiplayer = false;
	/** The wall-gun walls standing now, as the two castles' ways want them. */
	TArray<FGrandCastleNav::FWall> StandingWalls() const;
	mutable FGrandCastleNav GrandCastleNav;
	mutable FBigCastleNav BigCastleNav;
	mutable FLabyrinthNav LabyrinthNav;

	UPROPERTY(VisibleAnywhere, Category = "Lake")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActorComponent>> Generated;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> Batches;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UActorComponent>> HouseComponents;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UInstancedStaticMeshComponent>> HouseBatches;

	bool bHouseBuilt = false;
	bool bHouseRuined = false;
	int32 HouseShadowCasterIndex = INDEX_NONE;

	// Assets (resolved by path at build time; see LoadAssets).
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> TrunkMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CanopyRoundMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CanopyTallMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> RockMeshes;

	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatTerrain;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ArenaFloorMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatWater;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatBark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatLeaves;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatGrass;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> GrassMeshes; // SM_GrassTuft_<n>, then as many SM_GrassTuftFar_<n>
	/** Downloaded trees (Quaternius MegaKit, SM_QT_*; slot 0 bark, 1 leaves): leafy, pine, twisted (blossom). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> NiceLeafy;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> NicePine;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> NiceTwisted;
	/** The fog's bare, dead trees (/Game/DeadTree, the Lake map only). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> DeadTrees;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> DeadTreeCards;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceBark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceBarkTwisted;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceLeaves;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNicePine;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatNiceBlossom;
	UPROPERTY(Transient) TObjectPtr<UGrassRingComponent> GrassRing;
	/** Downloaded trees: 3D near the camera / where the sniper points, pictures elsewhere. */
	UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> FogTreeLayers;
	UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> FogPictureLayers;
	UPROPERTY(Transient) TObjectPtr<class UTreeImpostorComponent> TreeSwap;
	/** The same dense grass where the sniper rifle points (while it is in hand). */
	/** Flat 2D grass in a wide ring past the dense tufts. */
	UPROPERTY(Transient) TObjectPtr<UGrassRingComponent> FarGrass;
	/** Flat 2D grass on the whole map, drawn only through a scope. */
	UPROPERTY(Transient) TObjectPtr<class UGrassFieldComponent> GrassField;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> GrassCardMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatGrassFar;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatHydrangea;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRock;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatBrick;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRoof;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatWood;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatPierDeck;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatPlaster;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatConcrete;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatPlastic;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatMetal;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatGlass;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatWhitePaint;
	// Castle Defence meshes & materials (World/LakeWorldCastle.cpp).
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleRoofConeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleArchMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleColumnMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleCrenelMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleBrazierMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleFinialMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CastleBannerMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> MountainMeshes;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleFloor;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleStone;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleStoneTrim;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleStoneDark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleCobble;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleSteps;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleRailStone; // the stairs' handrails and their side away from the middle of the castle
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleTower;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleTowerBox;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleSlateRoof;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleSlateCone;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleWood;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleGold;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleIron;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleGlass;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleBannerRed;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatCastleBannerBlue;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatMountain;
	/** Lake map's big old castle walls (M_LakeCastleStone: the user's mossy stone block wall photo). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatLakeCastleStone;
	/** The labyrinth level's walls and floors (LabyrinthThemes) and what stands in its dead ends (materials: one per mesh). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatLabyrinthWall;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatLabyrinthFloor;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> LabyrinthPropMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> LabyrinthPropMaterials;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> LabyrinthPropLeaves;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> TexCastleGrass;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> CastleBoundary;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Boundary;
	// Survival 2 (Ruined Arena) meshes & materials (World/LakeWorldRuins.cpp).
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> RuinsPillarMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> RuinsSlabMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> RuinsRubbleMeshes;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> RuinsBeamMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SpriteQuadMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRuinsFloor;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRuinsConcrete;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRuinsConcreteDark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatRuinsRubble;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatStormSky;
	/** The Lake's photo sky; none on the other maps. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MatLakeSky;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MatDustWisp;

	bool bBuilt = false;

	TArray<struct FShadowCaster> ShadowCasters;
	/** CASTLE DEFENCE: the closed yard lies 13 m lower than the rest, so its shadows are drawn on their own. */
	TArray<struct FShadowCaster> YardShadowCasters;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UMaterialInterface>> ShadeMaterials;
	FBakedLight BakedLight;
	UPROPERTY(Transient) TObjectPtr<class UVolumeTexture> BakedLightTexture;
	UPROPERTY(Transient) TObjectPtr<class UCastleFlameComponent> TorchFlames;
	FVector3f MoversFrom = FVector3f(0.f, 0.f, 1.f);
	FVector LastMoversEye = FVector::ZeroVector;
	float MoversLight = -1.f;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<class UTexture2D>> ShadowTextures;
	/** SURVIVAL: the view distance the fog is set for now (metres). */
	float ArenaVisible = -1.f;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Fires;
	UPROPERTY(Transient) TObjectPtr<class AChickenHut> ChickenHut;
	TArray<FBigStone> BigStones;
	/** CASTLE DEFENCE: the back gate's oak doors + iron bars (own components so they can be smashed). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CastleGateParts;
	/** Splintered stumps and planks on the floor, shown once the gate is broken (nothing collides with them). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CastleGateWreck;
	bool bCastleGateBroken = false;
	/** The castle fountain's running water (droplets along the jets, moved every frame). */
	UPROPERTY(Transient) TObjectPtr<class UFountainJetsComponent> FountainJets;
	/** SURVIVAL -> BIG CASTLE: animated M_Flame torches & mobile-safe flickering point light pool. */
	UPROPERTY(Transient) TObjectPtr<class UBigCastleTorchesComponent> BigCastleTorches;
	UPROPERTY(VisibleAnywhere, Category = "Lake") TObjectPtr<class UPostProcessComponent> PostProcess;
	int32 CurrentStage = INDEX_NONE;
	bool bNight = false;
};
