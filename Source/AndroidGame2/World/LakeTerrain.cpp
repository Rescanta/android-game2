#include "World/LakeTerrain.h"

#include "Game/TestRules.h"
#include "World/ChickenHutRules.h"
#include "World/ChickenHutWalk.h"
#include "World/LakeCastleRules.h"
#include "Game/MultiRules.h"
#include "World/CastleLayout.h"
#include "World/LabyrinthLayout.h"
#include "World/RuinsLayout.h"
#include "World/BigCastleLayout.h"
#include "World/GrandCastleLayout.h"

namespace
{
	float WrapAngle(float A)
	{
		while (A > UE_PI) A -= UE_TWO_PI;
		while (A < -UE_PI) A += UE_TWO_PI;
		return A;
	}
}

float FLakeTerrain::Noise2(float X, float Y)
{
	return FMath::PerlinNoise2D(FVector2D(X, Y));
}

float FLakeTerrain::AngleNoise(float Theta, float Frequency, float Seed)
{
	// Sampling 2D noise on a circle makes it periodic in Theta (no seam at +-PI).
	return Noise2(FMath::Cos(Theta) * Frequency + Seed, FMath::Sin(Theta) * Frequency + Seed * 1.7f);
}

float FLakeTerrain::EdgeFactor(float Theta) const
{
	// Egg: broad at the east end, narrower at the west (slightly turned), plus bays and points of several sizes.
	const float Egg = 0.11f * FMath::Cos(Theta - 0.35f);
	return 1.f + Egg + 0.05f * AngleNoise(Theta, 1.3f, 11.f) + 0.03f * AngleNoise(Theta, 3.1f, 3.f) + 0.015f * AngleNoise(Theta, 7.f, 5.f);
}

float FLakeTerrain::ShoreWidth(float Theta) const
{
	const float Delta = WrapAngle(Theta - YardAngle);
	const float YardBump = 90.f * FMath::Exp(-FMath::Square(Delta / 0.42f));
	const float CastleDelta = WrapAngle(Theta - (YardAngle + LakeCastleRules::AngleFromYard));
	const float CastleBump = HasLakeCastle()
		? LakeCastleRules::ShoreBumpMetres * FMath::Exp(-FMath::Square(CastleDelta / LakeCastleRules::ShoreBumpSigma))
		: 0.f;
	return FMath::Max(32.f, 42.f + 12.f * AngleNoise(Theta, 1.7f, 21.f) + YardBump + CastleBump);
}

float FLakeTerrain::ShoreDistance(float X, float Y, float* OutTheta) const
{
	if (bArena || bCastle || bRuins || bGrandCastle || bBigCastle || bLabyrinth)
	{
		// No lake: "far from any water" everywhere.
		if (OutTheta)
		{
			*OutTheta = FMath::Atan2(Y, X);
		}
		return 1000.f;
	}
	const float NX = X / LakeRadiusX;
	const float NY = Y / LakeRadiusY;
	const float Theta = FMath::Atan2(NY, NX);
	const float D = FMath::Sqrt(NX * NX + NY * NY);
	const float LocalRadius = FMath::Sqrt(FMath::Square(LakeRadiusX * FMath::Cos(Theta)) + FMath::Square(LakeRadiusY * FMath::Sin(Theta)));
	if (OutTheta)
	{
		*OutTheta = Theta;
	}
	return (D - EdgeFactor(Theta)) * LocalRadius;
}

FVector2D FLakeTerrain::ShorePoint(float Theta) const
{
	const float E = EdgeFactor(Theta);
	return FVector2D(LakeRadiusX * FMath::Cos(Theta) * E, LakeRadiusY * FMath::Sin(Theta) * E);
}

FVector2D FLakeTerrain::InlandNormal(float X, float Y) const
{
	const float Eps = 0.5f;
	const FVector2D G(ShoreDistance(X + Eps, Y) - ShoreDistance(X - Eps, Y), ShoreDistance(X, Y + Eps) - ShoreDistance(X, Y - Eps));
	return G.GetSafeNormal();
}

float FLakeTerrain::PathOffset(float Theta) const
{
	return FMath::Min(13.f + 4.f * AngleNoise(Theta, 2.3f, 7.f), ShoreWidth(Theta) - 7.f);
}

float FLakeTerrain::DistanceInsideBoundary(float X, float Y) const
{
	if (bBigCastle)
	{
		return BigCastleLayout::IsInsideCastle(X, Y) ? 10.f : -10.f;
	}
	if (bLabyrinth)
	{
		const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(LabyrinthLevel);
		return FMath::Min(Maze.HalfX() - FMath::Abs(X), Maze.HalfY() - FMath::Abs(Y));
	}
	if (bGrandCastle)
	{
		return GrandCastleLayout::DistanceInsideCastle(X, Y);
	}
	if (bRuins)
	{
		return RuinsLayout::ArenaRadius - FMath::Sqrt(X * X + Y * Y);
	}
	if (bCastle)
	{
		return CastleLayout::DistanceInsideCastle(X, Y);
	}
	if (bArena)
	{
		return ArenaHalf - FMath::Max(FMath::Abs(X), FMath::Abs(Y));
	}
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	return ShoreWidth(Theta) + BoundaryInset - S;
}

FVector2D FLakeTerrain::BoundaryInward(const FVector2D& P, float& OutClear) const
{
	// DistanceInsideBoundary is measured from the lake's middle outwards: where the edge runs at a slant, the way straight to the wall is shorter.
	constexpr float Eps = 0.5f;
	const FVector2D G(DistanceInsideBoundary(P.X + Eps, P.Y) - DistanceInsideBoundary(P.X - Eps, P.Y), DistanceInsideBoundary(P.X, P.Y + Eps) - DistanceInsideBoundary(P.X, P.Y - Eps));
	OutClear = DistanceInsideBoundary(P.X, P.Y) / FMath::Max(1.f, float(G.Size()) / (2.f * Eps));
	return G.GetSafeNormal();
}

float FLakeTerrain::ClearOfBoundary(const FVector2D& P) const
{
	float Clear = 0.f;
	BoundaryInward(P, Clear);
	return Clear;
}

FVector2D FLakeTerrain::MovedInside(FVector2D P, float Metres) const
{
	for (int32 i = 0; i < 12; ++i)
	{
		float Clear = 0.f;
		const FVector2D In = BoundaryInward(P, Clear);
		if (Clear >= Metres)
		{
			break;
		}
		P += In * (Metres - Clear + 0.1f);
	}
	return P;
}

float FLakeTerrain::LocalRadius(float Theta) const
{
	return FMath::Sqrt(FMath::Square(LakeRadiusX * FMath::Cos(Theta)) + FMath::Square(LakeRadiusY * FMath::Sin(Theta)));
}

FVector2D FLakeTerrain::PointAt(float Theta, float S) const
{
	// ShoreDistance = (K - EdgeFactor) * LocalRadius along the ray (Rx cos, Ry sin) * K.
	const float K = EdgeFactor(Theta) + S / LocalRadius(Theta);
	return FVector2D(LakeRadiusX * FMath::Cos(Theta) * K, LakeRadiusY * FMath::Sin(Theta) * K);
}

float FLakeTerrain::MaxShoreDistance(float Theta) const
{
	const float CX = FMath::Abs(LakeRadiusX * FMath::Cos(Theta));
	const float CY = FMath::Abs(LakeRadiusY * FMath::Sin(Theta));
	const float KMax = FMath::Min(CX > 1e-3f ? HalfX / CX : 1e6f, CY > 1e-3f ? HalfY / CY : 1e6f);
	return (KMax - EdgeFactor(Theta)) * LocalRadius(Theta);
}

bool FLakeTerrain::IsWalkable(float X, float Y) const
{
	if (bGrandCastle)
	{
		return GrandCastleLayout::IsWalkableXY(X, Y);
	}
	return !IsUnderWater(X, Y) && DistanceInsideBoundary(X, Y) > 0.f;
}

FLakeTerrain::FFrame FLakeTerrain::HutFrame() const
{
	FFrame F;
	F.Origin = PointAt(YardAngle + ChickenHutRules::AngleFromYard, ChickenHutRules::HutShoreMetres);
	F.AxisY = -InlandNormal(F.Origin.X, F.Origin.Y);
	F.AxisX = FVector2D(F.AxisY.Y, -F.AxisY.X);
	return F;
}

bool FLakeTerrain::IsNearHut(float X, float Y, float Margin) const
{
	if (!HasHut())
	{
		return false;
	}
	const float Theta0 = YardAngle + ChickenHutRules::AngleFromYard;
	const FVector2D Centre = PointAt(Theta0, ChickenHutRules::HutShoreMetres);
	if (FVector2D::DistSquared(Centre, FVector2D(X, Y)) <= FMath::Square(40.f + Margin)
		&& ChickenHutRules::OutsideClear(HutFrame().ToLocal(FVector2D(X, Y))) <= Margin)
	{
		return true;
	}
	// The band the hut walks along (ChickenHutWalk::FHutRoute): round the lake away from its stair.
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	const float Half = ChickenHutWalk::CorridorHalfWidth + Margin;
	const float Ends = Half / FMath::Max(LocalRadius(Theta0), 1.f);
	const float D = WrapAngle(Theta - Theta0);
	return FMath::Abs(S - ChickenHutRules::HutShoreMetres) <= Half && D <= Ends && D >= -ChickenHutWalk::WalkAngle - Ends;
}

float FLakeTerrain::HutFlatten(float X, float Y, float& OutFlatHeight) const
{
	using namespace ChickenHutRules;
	OutFlatHeight = 0.f;
	if (!HasHut())
	{
		return 0.f;
	}
	const float Theta = YardAngle + AngleFromYard;
	const FVector2D Centre = PointAt(Theta, ChickenHutRules::HutShoreMetres);
	// Cheap test first: Height() is called for every terrain vertex and grass tuft.
	if (FVector2D::DistSquared(Centre, FVector2D(X, Y)) > FMath::Square(40.f))
	{
		return 0.f;
	}
	const float Out = OutsideClear(HutFrame().ToLocal(FVector2D(X, Y)));
	if (Out >= FlattenMargin)
	{
		return 0.f;
	}
	OutFlatHeight = RawHeight(Centre.X, Centre.Y, ChickenHutRules::HutShoreMetres, Theta);
	return 1.f - FMath::SmoothStep(0.f, FlattenMargin, Out);
}

FLakeTerrain::FFrame FLakeTerrain::LakeCastleFrame() const
{
	FFrame F;
	F.Origin = PointAt(YardAngle + LakeCastleRules::AngleFromYard, LakeCastleRules::CastleShoreMetres);
	F.AxisY = -InlandNormal(F.Origin.X, F.Origin.Y);
	F.AxisX = FVector2D(F.AxisY.Y, -F.AxisY.X);
	return F;
}

bool FLakeTerrain::IsNearLakeCastle(float X, float Y, float Margin) const
{
	if (!HasLakeCastle())
	{
		return false;
	}
	const FFrame F = LakeCastleFrame();
	if (FVector2D::DistSquared(F.Origin, FVector2D(X, Y)) > FMath::Square(42.f + Margin))
	{
		return false;
	}
	return LakeCastleRules::OutsideClear(F.ToLocal(FVector2D(X, Y))) <= Margin;
}

bool FLakeTerrain::IsInsideLakeCastle(float X, float Y, float Margin) const
{
	if (!HasLakeCastle())
	{
		return false;
	}
	const FFrame F = LakeCastleFrame();
	if (FVector2D::DistSquared(F.Origin, FVector2D(X, Y)) > FMath::Square(32.f + Margin))
	{
		return false;
	}
	return LakeCastleRules::IsInFootprint(F.ToLocal(FVector2D(X, Y)), Margin);
}

bool FLakeTerrain::IsInLakeCastleVista(float X, float Y) const
{
	if (!HasLakeCastle())
	{
		return false;
	}
	const FFrame F = LakeCastleFrame();
	if (FVector2D::DistSquared(F.Origin, FVector2D(X, Y)) > FMath::Square(55.f))
	{
		return false;
	}
	const FVector2D L = F.ToLocal(FVector2D(X, Y));
	// Clear lawn vista in front of the mossy castle down to the shoreline so the castle stands grandly visible across the lake.
	return FMath::Abs(L.X) <= LakeCastleRules::HalfW + LakeCastleRules::TowerRadius + 4.f && L.Y >= 0.f && L.Y <= LakeCastleRules::CastleShoreMetres + 2.f;
}

float FLakeTerrain::LakeCastleBaseZ() const
{
	const float Theta = YardAngle + LakeCastleRules::AngleFromYard;
	const FVector2D Centre = PointAt(Theta, LakeCastleRules::CastleShoreMetres);
	return RawHeight(Centre.X, Centre.Y, LakeCastleRules::CastleShoreMetres, Theta);
}

float FLakeTerrain::CastleFlatten(float X, float Y, float& OutFlatHeight) const
{
	using namespace LakeCastleRules;
	OutFlatHeight = 0.f;
	if (!HasLakeCastle())
	{
		return 0.f;
	}
	const float Theta = YardAngle + AngleFromYard;
	const FVector2D Centre = PointAt(Theta, CastleShoreMetres);
	if (FVector2D::DistSquared(Centre, FVector2D(X, Y)) > FMath::Square(42.f))
	{
		return 0.f;
	}
	const float Out = OutsideClear(LakeCastleFrame().ToLocal(FVector2D(X, Y)));
	if (Out >= FlattenMargin)
	{
		return 0.f;
	}
	OutFlatHeight = RawHeight(Centre.X, Centre.Y, CastleShoreMetres, Theta);
	return 1.f - FMath::SmoothStep(0.f, FlattenMargin, Out);
}

FLakeTerrain::FFrame FLakeTerrain::YardFrame() const
{
	FFrame F;
	F.Origin = ShorePoint(YardAngle);
	F.AxisY = InlandNormal(F.Origin.X, F.Origin.Y);
	// Right-handed in Unreal's left-handed sense: (X, Y, Z) must be a rotation, not a mirror.
	F.AxisX = FVector2D(F.AxisY.Y, -F.AxisY.X);
	return F;
}

TArray<FVector2D> FLakeTerrain::BigStones() const
{
	if (bArena || bCastle || bRuins || bGrandCastle || bBigCastle || bLabyrinth)
	{
		return {};
	}
	TArray<FVector2D> Out;
	// Round the house (yard frame: house front-centre at HouseLocal, the house 10 x 8 m behind it).
	const FFrame F = YardFrame();
	const FVector2D H = HouseLocal();
	for (const FVector2D& L : { FVector2D(-9.f, -3.f), FVector2D(9.5f, -4.f), FVector2D(-8.5f, 5.f), FVector2D(8.f, 9.f), FVector2D(7.f, -6.5f) })
	{
		Out.Add(F.ToWorld(H.X + L.X, H.Y + L.Y));
	}
	// Groups on the meadow: the far side of the lake (4 stones), then 3 spots of 3 (angles from the yard).
	struct FGroup { float Angle; int32 Count; };
	const FGroup Groups[] = { { UE_PI, 4 }, { 1.25f, 3 }, { -1.45f, 3 }, { 2.35f, 3 } };
	const FVector2D Offsets[] = { { 0.f, 0.f }, { 2.2f, 0.8f }, { -0.6f, 2.4f }, { 1.4f, -2.1f } };
	for (const FGroup& G : Groups)
	{
		const float Theta = YardAngle + G.Angle;
		// Halfway between the footpath and the forest edge.
		const float S = (PathOffset(Theta) + ShoreWidth(Theta)) * 0.5f;
		const FVector2D C = PointAt(Theta, S);
		const FVector2D In = InlandNormal(C.X, C.Y);
		const FVector2D Along(-In.Y, In.X);
		for (int32 i = 0; i < G.Count; ++i)
		{
			Out.Add(C + Along * Offsets[i].X + In * Offsets[i].Y);
		}
	}
	return Out;
}

float FLakeTerrain::YardFlatten(float X, float Y, float& OutFlatHeight) const
{
	const FFrame F = YardFrame();
	const FVector2D L = F.ToLocal(FVector2D(X, Y));
	const float Q = FMath::Sqrt(FMath::Square((L.X + 4.f) / 36.f) + FMath::Square((L.Y - 40.f) / 46.f));
	OutFlatHeight = 0.55f + 0.02f * FMath::Max(L.Y, 0.f);
	return (1.f - FMath::SmoothStep(0.75f, 1.f, Q)) * FMath::SmoothStep(2.f, 9.f, float(L.Y));
}

float FLakeTerrain::RawHeight(float X, float Y, float S, float Theta) const
{
	if (S < 0.f)
	{
		// Steep: the water's edge ~1 m out, 35 cm deep (the crocodile's reach) ~0.5 m further, the flat floor at 5 m.
		const float Out = -S;
		return 0.35f - (0.35f + LakeFloorDepth) * FMath::SmoothStep(0.f, ShoreBandMetres, Out);
	}
	float H = 0.35f + 0.9f * FMath::SmoothStep(0.f, 14.f, S);
	// Gentle rolling meadow, never below the shore lip.
	H += 1.6f * (0.5f + 0.5f * Noise2(X / 70.f, Y / 70.f)) * FMath::SmoothStep(8.f, 30.f, S);
	// Small bumps all over the land (the yard and house stay flat, YardFlatten); none at the waterline. Bumps are
	// several grid cells wide (ALakeWorld::GridSpacing 3 m), so they cost no extra terrain triangles.
	H += BumpMetres * (0.7f * Noise2(X / 13.f + 31.7f, Y / 13.f - 8.3f) + 0.3f * Noise2(X / 7.5f - 4.1f, Y / 7.5f + 17.9f))
		* FMath::SmoothStep(2.f, 9.f, S);
	const float Beyond = S - ShoreWidth(Theta);
	// Beyond the walkable ring the forest floor rises only a little: it is hidden in the fog, and hills would
	// show through the fading top of the fog bank.
	if (Beyond > 0.f)
	{
		H += FMath::SmoothStep(0.f, 40.f, Beyond) * 2.f;
	}
	return H;
}

float FLakeTerrain::Height(float X, float Y) const
{
	if (bBigCastle)
	{
		return BigCastleLayout::GroundZAt(X, Y);
	}
	if (bLabyrinth)
	{
		return 0.f;
	}
	if (bGrandCastle)
	{
		return GrandCastleLayout::FloorHeightAt(X, Y);
	}
	if (bRuins)
	{
		return RuinsLayout::TerrainHeight(X, Y);
	}
	if (bCastle)
	{
		return CastleLayout::TerrainHeight(X, Y);
	}
	if (bArena)
	{
		return ArenaGround; // perfectly flat, above the (absent) water level
	}
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	float H = RawHeight(X, Y, S, Theta);
	float Flat = 0.f;
	const float W = YardFlatten(X, Y, Flat);
	H = FMath::Lerp(H, Flat, W);
	const float HW = HutFlatten(X, Y, Flat);
	H = HW > 0.f ? FMath::Lerp(H, Flat, HW) : H;
	const float CW = CastleFlatten(X, Y, Flat);
	return CW > 0.f ? FMath::Lerp(H, Flat, CW) : H;
}

float FLakeTerrain::FPathStrip::EdgeMetres(const FVector2D& P) const
{
	const FVector2D D = P - Origin;
	const double Y = D | Along;
	return float(FMath::Min3(Half - FMath::Abs(D ^ Along), Y - From, To - Y));
}

TStaticArray<FLakeTerrain::FPathStrip, 2> FLakeTerrain::PathStrips() const
{
	// Half widths = where each path's dirt in SurfaceWeights is GrassMaxDirt (test Lake.PathEdge).
	const FFrame Yard = YardFrame();
	const FVector2D House = HouseLocal();
	const FVector2D Door = Yard.ToWorld(House.X, 0.f);
	const FFrame Castle = LakeCastleFrame();
	const float CastleEnd = LakeCastleRules::CastleShoreMetres - PathOffset(YardAngle + LakeCastleRules::AngleFromYard) + 2.f;
	TStaticArray<FPathStrip, 2> Out;
	Out[0] = { Door, Yard.ToWorld(House.X, 1.f) - Door, 1.17f, 1.f, float(House.Y) };
	Out[1] = { Castle.Origin, Castle.ToWorld(0.f, 1.f) - Castle.Origin, 2.3f, float(LakeCastleRules::GateFrontY) - 0.5f, CastleEnd };
	return Out;
}

float FLakeTerrain::PathAlpha(float X, float Y) const
{
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	return FMath::Clamp(0.5f + (S - PathOffset(Theta)) / PathAlphaMetres, 0.f, 1.f);
}

float FLakeTerrain::PathEdgeMetres(float X, float Y) const
{
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	float Edge = PathHalfMetres - FMath::Abs(S - PathOffset(Theta));
	for (const FPathStrip& Strip : PathStrips())
	{
		Edge = FMath::Max(Edge, Strip.EdgeMetres(FVector2D(X, Y)));
	}
	return Edge;
}

FLinearColor FLakeTerrain::SurfaceWeights(float X, float Y) const
{
	if (bLabyrinth || bGrandCastle || bBigCastle)
	{
		return FLinearColor(0.f, 0.f, 0.f, 1.f);
	}
	if (bRuins)
	{
		return FLinearColor(RuinsLayout::TerrainRubbleWeight(X, Y), 0.f, 0.f, 1.f);
	}
	if (bCastle)
	{
		return CastleLayout::TerrainSurfaceWeights(X, Y);
	}
	if (bArena)
	{
		return FLinearColor(0.f, 0.f, 0.f, 0.f); // all grass
	}
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	const float Width = ShoreWidth(Theta);
	float R = 0.f;
	float B = 0.f;
	if (S < 0.f)
	{
		R = 1.f - FMath::SmoothStep(3.f, 7.f, -S);
		B = FMath::SmoothStep(4.f, 9.f, -S);
	}
	else
	{
		R = 1.f - FMath::SmoothStep(1.f, 3.5f, S);
	}
	// Footpath around the lake.
	const float PathMask = 1.f - FMath::SmoothStep(1.f, 2.3f, FMath::Abs(S - PathOffset(Theta)));
	B = FMath::Max(B, PathMask * 0.85f);
	// Its photo ground reaches a little under the grass (~1 m ground grid); the material trims it to the bare strip (PathEdgeMetres).
	float G = 1.f - FMath::SmoothStep(1.6f, 2.8f, FMath::Abs(S - PathOffset(Theta)));
	// Forest floor.
	B = FMath::Max(B, FMath::SmoothStep(Width - 5.f, Width + 4.f, S));
	// Worn path from the house door down to the yard shore.
	const FFrame F = YardFrame();
	const FVector2D L = F.ToLocal(FVector2D(X, Y));
	const FVector2D House = HouseLocal();
	if (L.Y > 1.f && L.Y < House.Y)
	{
		const float M = 1.f - FMath::SmoothStep(0.8f, 1.7f, float(FMath::Abs(L.X - House.X)));
		B = FMath::Max(B, M * 0.8f);
		G = FMath::Max(G, 1.f - FMath::SmoothStep(1.4f, 2.6f, float(FMath::Abs(L.X - House.X))));
	}
	// Worn stone/gravel approach path from the footpath up to the Lake castle's grand front gate.
	if (HasLakeCastle())
	{
		const FFrame CF = LakeCastleFrame();
		if (FVector2D::DistSquared(CF.Origin, FVector2D(X, Y)) < FMath::Square(32.f))
		{
			const FVector2D CL = CF.ToLocal(FVector2D(X, Y));
			if (CL.Y > LakeCastleRules::GateFrontY - 0.5f && CL.Y < LakeCastleRules::CastleShoreMetres - PathOffset(YardAngle + LakeCastleRules::AngleFromYard) + 2.f)
			{
				const float CM = 1.f - FMath::SmoothStep(1.8f, 3.0f, float(FMath::Abs(CL.X)));
				B = FMath::Max(B, CM * 0.8f);
				G = FMath::Max(G, 1.f - FMath::SmoothStep(2.2f, 3.4f, float(FMath::Abs(CL.X))));
			}
		}
	}
	return FLinearColor(FMath::Clamp(R, 0.f, 1.f), FMath::Clamp(G, 0.f, 1.f), FMath::Clamp(B, 0.f, 1.f), 1.f);
}

TArray<FVector2D> FLakeTerrain::FirePlaces() const
{
	if (bCastle)
	{
		return CastleLayout::PrimaryFirePlaces();
	}
	if (bArena || bRuins || bGrandCastle || bBigCastle || bLabyrinth)
	{
		return {};
	}
	TArray<FVector2D> Out;
	// Yard: to the side of the spawn, clear of the tank / tripod / boards / stones (BuildYard), near a yard tree.
	Out.Add(YardFrame().ToWorld(9.5f, 12.f));
	// Across the lake: on the grass 9 m up from the water, a little along the shore from the fighter's spot.
	float Theta = 0.f;
	const FVector2D Spawn = PlayerSpawnXY();
	ShoreDistance(Spawn.X, Spawn.Y, &Theta);
	const float Across = Theta + UE_PI + 0.06f;
	Out.Add(PointAt(Across, 9.f));
	return Out;
}

FVector2D FLakeTerrain::PlayerSpawnXY() const
{
	if (bBigCastle)
	{
		return BigCastleLayout::PlayerSpawnXY();
	}
	if (bLabyrinth)
	{
		const FVector P = LabyrinthLayout::GetMaze(LabyrinthLevel).PlayerSpawnMetres();
		return FVector2D(P.X, P.Y);
	}
	if (bGrandCastle)
	{
		return GrandCastleLayout::PlayerSpawnXY();
	}
	if (bRuins)
	{
		return RuinsLayout::PlayerSpawnXY();
	}
	if (bCastle)
	{
		return CastleLayout::PlayerSpawnXY();
	}
	if (bArena)
	{
		return FVector2D::ZeroVector; // the middle of the field
	}
	return YardFrame().ToWorld(2.f, 10.f);
}

float FLakeTerrain::PlayerSpawnYawDegrees() const
{
	if (bBigCastle)
	{
		return BigCastleLayout::PlayerSpawnYawDeg;
	}
	if (bLabyrinth)
	{
		return LabyrinthLayout::GetMaze(LabyrinthLevel).PlayerSpawnYawDeg();
	}
	if (bGrandCastle)
	{
		return GrandCastleLayout::PlayerSpawnYawDeg;
	}
	if (bRuins)
	{
		return RuinsLayout::PlayerSpawnYawDeg;
	}
	if (bCastle)
	{
		return CastleLayout::PlayerSpawnYawDeg;
	}
	if (bArena)
	{
		return 0.f;
	}
	const FVector2D Look = -YardFrame().AxisY;
	return FMath::RadiansToDegrees(FMath::Atan2(Look.Y, Look.X));
}

FLakeTerrain FLakeTerrain::MakeArena(float HalfMetres)
{
	FLakeTerrain T;
	T.bArena = true;
	T.ArenaHalf = HalfMetres;
	// The ground (and the drawn-shadow texture) covers the field and a margin round it.
	T.HalfX = T.HalfY = HalfMetres + 30.f;
	return T;
}

FLakeTerrain FLakeTerrain::MakePlainArena(float HalfMetres)
{
	FLakeTerrain T = MakeArena(HalfMetres);
	T.bPlainArena = true;
	T.HalfX = T.HalfY = HalfMetres;
	return T;
}

FLakeTerrain FLakeTerrain::MakeTutorial()
{
	FLakeTerrain T = MakePlainArena(TestRules::ArenaHalfMetres);
	T.bScenery = true;
	T.HalfX = T.HalfY = 160.f; // the meadow goes on under the trees past the invisible wall
	return T;
}

FLakeTerrain FLakeTerrain::MakeMultiArena()
{
	FLakeTerrain T = MakePlainArena(MultiRules::WalkHalfMetres);
	T.bEdgeFog = true;
	T.HalfX = T.HalfY = MultiRules::FloorHalfMetres;
	return T;
}

FLakeTerrain FLakeTerrain::MakeCastle()
{
	FLakeTerrain T;
	T.bCastle = true;
	T.HalfX = T.HalfY = CastleLayout::WorldHalfM;
	return T;
}

FLakeTerrain FLakeTerrain::MakeRuins()
{
	FLakeTerrain T;
	T.bRuins = true;
	T.HalfX = T.HalfY = RuinsLayout::WorldHalfM;
	return T;
}

FLakeTerrain FLakeTerrain::MakeBigCastle()
{
	FLakeTerrain T;
	T.bBigCastle = true;
	T.HalfX = T.HalfY = BigCastleLayout::WorldHalfM;
	return T;
}

FLakeTerrain FLakeTerrain::MakeLabyrinth(int32 Level)
{
	FLakeTerrain T;
	T.bLabyrinth = true;
	T.LabyrinthLevel = FMath::Max(1, Level);
	const LabyrinthLayout::FMaze& Maze = LabyrinthLayout::GetMaze(T.LabyrinthLevel);
	T.HalfX = Maze.HalfX() + LabyrinthLayout::WorldMarginM;
	T.HalfY = Maze.HalfY() + LabyrinthLayout::WorldMarginM;
	return T;
}

FLakeTerrain FLakeTerrain::MakeGrandCastle()
{
	FLakeTerrain T;
	T.bGrandCastle = true;
	T.HalfX = T.HalfY = GrandCastleLayout::WorldHalfM;
	return T;
}

bool FLakeTerrain::IsOnPier(const FVector2D& MetresXY) const
{
	if (bArena || bPlainArena || bCastle || bRuins || bGrandCastle || bBigCastle || bLabyrinth)
	{
		return false;
	}
	const FVector2D Shore = ShorePoint(YardAngle + PierAngleOffset);
	const FVector2D In = InlandNormal(Shore.X, Shore.Y);
	const FVector2D Along(In.Y, -In.X);
	const FVector2D Delta = MetresXY - Shore;
	const float DistAlongPier = PierInlandMetres - FVector2D::DotProduct(Delta, In);
	const float Lateral = FMath::Abs(FVector2D::DotProduct(Delta, Along));
	return DistAlongPier >= 0.5f && DistAlongPier <= PierLengthMetres + 0.3f && Lateral <= PierHalfWidthMetres;
}

float FLakeTerrain::HouseBaseZ() const
{
	const FFrame Yard = YardFrame();
	const FVector2D HouseL = HouseLocal();
	const float HalfW = HouseWidth * 0.5f;
	float BaseZ = -1000.f;
	for (float X : { -HalfW, 0.f, HalfW })
	{
		for (float Y : { -2.2f, 0.f, HouseDepth * 0.5f, HouseDepth })
		{
			const FVector2D P = Yard.ToWorld(HouseL.X + X, HouseL.Y + Y);
			BaseZ = FMath::Max(BaseZ, Height(P.X, P.Y));
		}
	}
	return BaseZ;
}

bool FLakeTerrain::IsOnHouseRoof(const FVector& MetresXYZ) const
{
	if (bArena || bPlainArena || bCastle || bRuins || bGrandCastle || bBigCastle || bLabyrinth)
	{
		return false;
	}
	if (MetresXYZ.Z < HouseBaseZ() + HouseRoofMinZMetres)
	{
		return false;
	}
	const FVector2D Local = YardFrame().ToLocal(FVector2D(MetresXYZ.X, MetresXYZ.Y)) - HouseLocal();
	const float HalfW = HouseWidth * 0.5f;
	// Main gable roof (including 0.52 m X / 0.62 m Y overhangs + small margin).
	const bool bMainRoof = FMath::Abs(Local.X) <= HalfW + 0.6f && Local.Y >= -0.7f && Local.Y <= HouseDepth + 0.7f;
	// Front balcony portico gable roof (PorchW 2.30 + 0.30 overhang, PorchY -2.05 - 0.32 overhang).
	const bool bPorticoRoof = FMath::Abs(Local.X) <= 2.7f && Local.Y >= -2.45f && Local.Y <= 0.5f;
	return bMainRoof || bPorticoRoof;
}
