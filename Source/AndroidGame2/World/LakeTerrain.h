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
	// Egg-shaped (see EdgeFactor); 2.3x less area than the previous 150 x 115 m lake (radii / sqrt(2.3)).
	float LakeRadiusX = 99.f;
	float LakeRadiusY = 76.f;
	/** Direction (radians, lake-centred) of the yard seen in the reference video: the south shore. */
	float YardAngle = -UE_HALF_PI;
	/** Half extents of the generated terrain rectangle. */
	// Shrunk by as much as the lake, so the grass ring, forest and hills around it keep their widths.
	float HalfX = 270.f;
	float HalfY = 290.f;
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

	bool IsUnderWater(float X, float Y) const { return Height(X, Y) < 0.f; }
	/** Inside the area the player may walk (on land, inside the boundary). */
	bool IsWalkable(float X, float Y) const;
	/** Distance (metres) from (X, Y) to the boundary along the inland direction; < 0 means outside. */
	float DistanceInsideBoundary(float X, float Y) const;

	/** Lake radius of the base ellipse in direction Theta (metres). */
	float LocalRadius(float Theta) const;
	/**
	 * Point at shore distance S along the ray at angle Theta. ShoreDistance() is linear along these rays, so a
	 * grid of (Theta, S) never folds over itself (used for the forest shell mesh).
	 */
	FVector2D PointAt(float Theta, float S) const;
	/** Largest S along Theta that is still inside the terrain rectangle. */
	float MaxShoreDistance(float Theta) const;

	/**
	 * Shore distance of the solid forest wall (one mesh all round the lake), just behind the invisible boundary
	 * so the player can never walk into it.
	 */
	float ForestWallDistance(float Theta) const { return ShoreWidth(Theta) + BoundaryInset + ForestWallGap; }
	static constexpr float ForestWallGap = 0.9f;
	/**
	 * Height (metres above the ground) of the forest canopy at (X, Y): a field of round tree crowns.
	 * OutShade (optional) is 0 in the gaps between crowns and 1 on their tops.
	 */
	static float CanopyHeight(float X, float Y, float* OutShade = nullptr);

	/**
	 * Ground material weights: R = gravel/sand (shore), G = rock (unused for now),
	 * B = dirt (path, forest floor, lake bed). Grass where all are 0.
	 */
	FLinearColor SurfaceWeights(float X, float Y) const;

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

	/** Player spawn: in the yard, looking out over the lake like the reference video. */
	FVector2D PlayerSpawnXY() const;
	float PlayerSpawnYawDegrees() const;

private:
	float RawHeight(float X, float Y, float S, float Theta) const;
	/** 0..1 how strongly the yard/house flattening applies at (X, Y). */
	float YardFlatten(float X, float Y, float& OutFlatHeight) const;
	static float Noise2(float X, float Y);
	/** Smooth periodic noise around the lake (angle in radians). */
	static float AngleNoise(float Theta, float Frequency, float Seed);
};
