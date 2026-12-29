#pragma once

#include "CoreMinimal.h"

/**
 * Pure math description of the lake map (no engine objects, so automation tests can cover it).
 * All distances are in METRES; the lake centre is the origin and the water surface is Z = 0.
 *
 * Layout: an irregular oval lake, a walkable ring of grass around it (wide on the south side, where the
 * yard from the reference video and the brick house are), then a dense forest band that rises into hills.
 * The player can walk the ring all the way round; a blocker just inside the forest stops them going further.
 */
struct ANDROIDGAME2_API FLakeTerrain
{
	// Egg-shaped (see EdgeFactor); 25% more area than the previous 99 x 76 m lake (radii x sqrt(1.25)).
	float LakeRadiusX = 111.f;
	float LakeRadiusY = 85.f;
	/** Direction (radians, lake-centred) of the yard seen in the reference video: the south shore. */
	float YardAngle = -UE_HALF_PI;
	/**
	 * SURVIVAL: a flat square field (ArenaHalf metres each way from the origin) with no lake, no yard, no stones.
	 * The map functions answer for it: flat ground at ArenaGround, walkable inside the square, spawn in the middle.
	 */
	bool bArena = false;
	/** TEST mode: a totally plain flat square floor (no grass, no fog, no props at all). */
	bool bPlainArena = false;
	/** SURVIVAL MULTIPLAYER: the plain square (no grass) with a fog band only at its edges (MultiRules). */
	bool bEdgeFog = false;
	/** CASTLE DEFENCE: an open hilltop 3D castle courtyard overlooking an alpine valley (World/CastleLayout). */
	bool bCastle = false;
	/** SURVIVAL 2: shattered circular ruined concrete colosseum pit from the reference video (World/RuinsLayout). */
	bool bRuins = false;
	/** LABYRINTH: 3-storey 4-zone helical braided stone labyrinth (World/LabyrinthLayout). */
	bool bLabyrinth = false;
	int32 LabyrinthLevel = 1;
	/** GRAND CASTLE (Survival map): full 4/4 First Floor (16,384 m²) of a huge castle (World/GrandCastleLayout). */
	bool bGrandCastle = false;
	/** SURVIVAL -> BIG CASTLE: 14,400 m² torchlit fortress (Floor 1, all 4 quarters, World/BigCastleLayout). */
	bool bBigCastle = false;
	float ArenaHalf = 60.f;
	static constexpr float ArenaGround = 0.5f;
	static FLakeTerrain MakeArena(float HalfMetres);
	static FLakeTerrain MakePlainArena(float HalfMetres);
	/** SURVIVAL MULTIPLAYER: plain grey square, walkable to MultiRules::WalkHalfMetres, fog band at the edges. */
	static FLakeTerrain MakeMultiArena();
	static FLakeTerrain MakeCastle();
	static FLakeTerrain MakeRuins();
	static FLakeTerrain MakeLabyrinth(int32 Level = 1);
	static FLakeTerrain MakeGrandCastle();
	static FLakeTerrain MakeBigCastle();

	/** Half extents of the generated terrain rectangle. */
	// Shrunk by as much as the lake, so the grass ring, forest and hills around it keep their widths.
	float HalfX = 282.f;
	float HalfY = 300.f;
	/** How far past the walkable edge the invisible boundary sits (metres into the forest). */
	float BoundaryInset = 6.f;

	/** Lake edge multiplier for the ellipse at angle Theta (wobbly shoreline). */
	float EdgeFactor(float Theta) const;
	/** Width of the walkable grass ring at angle Theta (wide at the yard, >= MinShoreWidth elsewhere). */
	float ShoreWidth(float Theta) const;
	/** Signed distance from the shoreline: negative in the lake, positive on land. */
	float ShoreDistance(float X, float Y, float* OutTheta = nullptr) const;
	/** Ground height (lake bed under water). */
	float Height(float X, float Y) const;
	/** Unit vector pointing inland (direction of increasing ShoreDistance). */
	FVector2D InlandNormal(float X, float Y) const;
	/** Point on the shoreline at angle Theta. */
	FVector2D ShorePoint(float Theta) const;
	/** Where the dirt footpath runs (ShoreDistance of its centre line) at angle Theta. */
	float PathOffset(float Theta) const;

	bool IsUnderWater(float X, float Y) const { return !bCastle && !bRuins && !bGrandCastle && !bBigCastle && !bLabyrinth && Height(X, Y) < 0.f; }
	/** Inside the area the player may walk (on land, inside the boundary). */
	bool IsWalkable(float X, float Y) const;
	/** Distance (metres) from (X, Y) to the boundary along the inland direction; < 0 means outside. */
	float DistanceInsideBoundary(float X, float Y) const;
	/** Metres from P straight to the boundary wall (negative outside). */
	float ClearOfBoundary(const FVector2D& P) const;
	/** P itself, or moved in just far enough to be that many metres inside the boundary wall. */
	FVector2D MovedInside(FVector2D P, float Metres) const;

	/** Lake radius of the base ellipse in direction Theta (metres). */
	float LocalRadius(float Theta) const;
	/** The direction in from the boundary at P, and how far inside it P is. */
	FVector2D BoundaryInward(const FVector2D& P, float& OutClear) const;
	/**
	 * Point at shore distance S along the ray at angle Theta. ShoreDistance() is linear along these rays, so a
	 * grid of (Theta, S) never folds over itself (used for the forest shell mesh).
	 */
	FVector2D PointAt(float Theta, float S) const;
	/** Largest S along Theta that is still inside the terrain rectangle. */
	float MaxShoreDistance(float Theta) const;

	/**
	 * Fog round the map: the forest past the invisible boundary stands in a fog bank that hides everything
	 * FogDepth metres past the boundary (a few real trees close to the walkable area, flat tree pictures further
	 * in). FogLayers = metres past the boundary of the see-through fog sheets and how much each hides; the last
	 * one (at FogDepth) is solid.
	 */
	static constexpr float FogDepth = 7.f;
	// The first two thin sheets stand a little INSIDE the walkable area, so the fog thickens gradually from ~2 m
	// before the boundary instead of starting all at once; everything still vanishes at FogDepth.
	static constexpr int32 NumFogLayers = 4;
	static constexpr float FogLayerDistance[NumFogLayers] = { -2.f, 1.f, 4.f, FogDepth };
	static constexpr float FogLayerOpacity[NumFogLayers] = { 0.08f, 0.30f, 0.55f, 1.f };
	/** Fog sheets are solid up to this height above the ground, then fade out up to FogTopMetres. */
	static constexpr float FogSolidMetres = 16.f;
	static constexpr float FogTopMetres = 30.f;
	/**
	 * Trees in the fog: real 3D trees (downloaded models, drawn as pictures only when far away) stand between
	 * FogTreesFrom and FogTreesTo metres past the boundary, every FogTreeSpacing* metres along it; behind them,
	 * rows of pictures of dense 5-tree clumps (T_TreeClumps, tools/art/tree_clumps.py: 8 pictures, each framing
	 * ClumpCardWidth x ClumpCardHeight metres) at ClumpRows metres, ClumpSpacing* metres apart (they overlap).
	 */
	static constexpr float FogTreesFrom = 0.4f;
	static constexpr float FogTreesTo = 3.6f;
	static constexpr float FogTreeSpacingMin = 1.8f;
	static constexpr float FogTreeSpacingMax = 3.f;
	static constexpr int32 NumClumpRows = 2;
	static constexpr float ClumpRows[NumClumpRows] = { 4.6f, 6.2f };
	static constexpr int32 NumClumpPictures = 8;
	static constexpr float ClumpCardWidth = 32.f;
	static constexpr float ClumpCardHeight = 16.f;
	/** No tree in the fog is higher than this above its ground (test LastDay.FireBreathers): lower than the fog's own top. */
	static constexpr float FogTreeTopMetres = 18.5f;
	static constexpr float ClumpSpacingMin = 8.f;
	static constexpr float ClumpSpacingMax = 12.f;
	/**
	 * The lake drops off steeply: from the shore lip it reaches LakeFloorDepth within ShoreBandMetres of the shoreline
	 * and stays there (flat). Only that band has a real lake bed and detailed water; further out the water is one flat
	 * surface with nothing under it but an invisible floor (ALakeWorld::BuildWater / BuildTerrain).
	 */
	static constexpr float ShoreBandMetres = 5.f;
	static constexpr float LakeFloorDepth = 3.f;
	/** Height of the small bumps on the land (metres, roughly +-; Perlin noise peaks near 1). */
	static constexpr float BumpMetres = 0.55f;
	/** Shore distance of the boundary (the walkable edge) at angle Theta. */
	float BoundaryDistance(float Theta) const { return ShoreWidth(Theta) + BoundaryInset; }

	/**
	 * Ground material weights: R = gravel/sand (shore), G = the Lake's footpaths (their own photo ground on top; B is set there too),
	 * B = dirt (path, forest floor, lake bed). Grass where all are 0.
	 */
	FLinearColor SurfaceWeights(float X, float Y) const;
	/** Grass tufts grow where gravel (R) and dirt (B) are at most this (ALakeWorld::IsGrassSpot). The ground material gets the same
	 * numbers on the Lake: up to them it shows the photo grass alone, gravel, dirt and footpaths only blend in past them. */
	static constexpr float GrassMaxGravel = 0.3f;
	static constexpr float GrassMaxDirt = 0.5f;
	/**
	 * The Lake's footpaths: metres from here to the edge of the bare strip (where SurfaceWeights' dirt falls to GrassMaxDirt and the
	 * tufts begin), + on the path, - beside it. M_Terrain draws the same per pixel (the ~1.5 m ground grid can't): the path round
	 * the lake from the distance to its middle in the vertex alpha (PathAlpha), the straight ones from PathStrips.
	 */
	float PathEdgeMetres(float X, float Y) const;
	/** A straight path: Half metres to both sides of the line from Origin along Along, between From and To metres. */
	struct FPathStrip
	{
		FVector2D Origin, Along;
		float Half, From, To;
		float EdgeMetres(const FVector2D& P) const;
	};
	TStaticArray<FPathStrip, 2> PathStrips() const; // house door -> shore, Lake castle gate -> footpath
	static constexpr float PathHalfMetres = 1.57f;
	/** The path round the lake: signed distance to its middle, as vertex alpha. */
	float PathAlpha(float X, float Y) const;
	static constexpr float PathAlphaMetres = 12.f;

	/**
	 * Local frame of the yard: origin on the shoreline, +Y inland (away from the lake), +X along the shore,
	 * Z up. Lengths in metres.
	 */
	struct FFrame
	{
		FVector2D Origin;
		FVector2D AxisX;
		FVector2D AxisY;
		FVector2D ToWorld(float U, float V) const { return Origin + AxisX * U + AxisY * V; }
		FVector2D ToLocal(const FVector2D& P) const { const FVector2D D = P - Origin; return FVector2D(FVector2D::DotProduct(D, AxisX), FVector2D::DotProduct(D, AxisY)); }
		/** Yaw (degrees) of the frame's +X axis. */
		float YawDegrees() const { return FMath::RadiansToDegrees(FMath::Atan2(AxisX.Y, AxisX.X)); }
	};
	FFrame YardFrame() const;

	/** Yard-local position of the brick house's front-centre (front wall faces the lake). */
	static FVector2D HouseLocal() { return FVector2D(-6.f, 58.f); }
	static constexpr float HouseWidth = 10.f;
	static constexpr float HouseDepth = 8.f;
	/** Feet height above HouseBaseZ() that counts as standing on top of the brick house roof (eaves ~6.2 m, 2nd-floor balcony 3.56 m). */
	static constexpr float HouseRoofMinZMetres = 5.8f;
	/** Ground reference height (metres) used by BuildHouseIntact for the brick house. */
	float HouseBaseZ() const;
	/** True when MetresXYZ (feet position in metres) is on top of the brick house roof (not the wooden chicken hut). */
	bool IsOnHouseRoof(const FVector& MetresXYZ) const;

	/** The small wooden pier jutting out into the lake (BuildPier). */
	static constexpr float PierAngleOffset = 0.75f;
	static constexpr float PierInlandMetres = 3.f;
	static constexpr float PierLengthMetres = 18.f;
	static constexpr float PierHalfWidthMetres = 1.15f;
	static constexpr float PierDeckZMetres = 0.45f;
	/** The deck is one box with the boards drawn on it (T_PierDeck, tools/art/pier_deck.py): how many boards one picture shows, and how far apart they are. */
	static constexpr int32 PierBoardsPerPicture = 8;
	static constexpr float PierBoardMetres = 0.24f;
	/** True when MetresXY is on the wooden pier deck (from 0.5 m past its inland start out to its far tip). */
	bool IsOnPier(const FVector2D& MetresXY) const;

	/**
	 * Big (~1 m) stones: a few round the brick house, a group on the far side of the lake and 3 more spots of
	 * 3 here and there on the meadow (all on walkable land, off the footpath, clear of the house).
	 */
	TArray<FVector2D> BigStones() const;

	/** The Lake map has the hut on chicken legs (not the survival / castle / ruins / castle survival / labyrinth maps). */
	bool HasHut() const { return !bArena && !bCastle && !bRuins && !bGrandCastle && !bBigCastle && !bLabyrinth; }
	/**
	 * Frame of the hut on chicken legs (World/ChickenHutRules.h): origin on the ground under the cabin, +Y towards
	 * the lake (its front), +X along the shore (the way its stair runs down).
	 */
	FFrame HutFrame() const;
	/** Within Margin metres of the hut's cleared ground (legs, stair) or the band it walks along: no trees or stones. */
	bool IsNearHut(float X, float Y, float Margin = 0.f) const;

	/** The Lake map has the big old mossy-stone castle across the lake (not survival / castle-defence / ruins / castle survival / labyrinth). */
	bool HasLakeCastle() const { return !bArena && !bCastle && !bRuins && !bGrandCastle && !bBigCastle && !bLabyrinth; }
	/**
	 * Frame of the big old castle across the lake (World/LakeCastleRules.h): origin on the ground under its centre,
	 * +Y towards the lake (grand front gatehouse), +X along the shore.
	 */
	FFrame LakeCastleFrame() const;
	/** Within Margin metres of the Lake castle's cleared ground (no trees, bushes or boss spawns). */
	bool IsNearLakeCastle(float X, float Y, float Margin = 0.f) const;
	/** Inside the Lake castle's stone masonry footprint (grass tufts stay outside). */
	bool IsInsideLakeCastle(float X, float Y, float Margin = 0.f) const;
	/** In the open sightline corridor between the Lake castle's front facade and the water (kept clear of trees). */
	bool IsInLakeCastleVista(float X, float Y) const;
	/** Flattened ground reference height (metres) under the Lake castle. */
	float LakeCastleBaseZ() const;

	/** The two night fires: one in the yard near the spawn, one on the grass across the lake. */
	TArray<FVector2D> FirePlaces() const;

	/** Player spawn: in the yard, looking out over the lake like the reference video. */
	FVector2D PlayerSpawnXY() const;
	float PlayerSpawnYawDegrees() const;

private:
	float RawHeight(float X, float Y, float S, float Theta) const;
	/** 0..1 how strongly the yard/house flattening applies at (X, Y). */
	float YardFlatten(float X, float Y, float& OutFlatHeight) const;
	/** 0..1 how strongly the ground under the hut on chicken legs is flattened (to the height at its middle). */
	float HutFlatten(float X, float Y, float& OutFlatHeight) const;
	/** 0..1 how strongly the ground under the Lake castle is flattened (to the height at its middle). */
	float CastleFlatten(float X, float Y, float& OutFlatHeight) const;
	static float Noise2(float X, float Y);
	/** Smooth periodic noise around the lake (angle in radians). */
	static float AngleNoise(float Theta, float Frequency, float Seed);
};
