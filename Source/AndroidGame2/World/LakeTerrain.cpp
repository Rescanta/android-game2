#include "World/LakeTerrain.h"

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
	return FMath::Max(32.f, 42.f + 12.f * AngleNoise(Theta, 1.7f, 21.f) + YardBump);
}

float FLakeTerrain::ShoreDistance(float X, float Y, float* OutTheta) const
{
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
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	return ShoreWidth(Theta) + BoundaryInset - S;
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

float FLakeTerrain::CanopyHeight(float X, float Y, float* OutShade)
{
	// Jittered grid of crowns (one per cell); each crown is a dome, the canopy is the highest dome at (X, Y).
	constexpr float Cell = 9.f;
	auto Hash = [](int32 A, int32 B, int32 C)
	{
		uint32 H = uint32(A) * 73856093u ^ uint32(B) * 19349663u ^ uint32(C) * 83492791u;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		return float(H & 0xFFFFu) / 65535.f;
	};
	const int32 CI = FMath::FloorToInt(X / Cell);
	const int32 CJ = FMath::FloorToInt(Y / Cell);
	float Best = 0.f;
	float BestShade = 0.f;
	for (int32 J = CJ - 1; J <= CJ + 1; ++J)
	{
		for (int32 I = CI - 1; I <= CI + 1; ++I)
		{
			const float CX = (I + 0.15f + 0.7f * Hash(I, J, 1)) * Cell;
			const float CY = (J + 0.15f + 0.7f * Hash(I, J, 2)) * Cell;
			const float R = Cell * (0.6f + 0.25f * Hash(I, J, 3));
			const float Top = 13.f + 6.f * Hash(I, J, 4);
			const float D2 = (FMath::Square(X - CX) + FMath::Square(Y - CY)) / FMath::Square(R);
			if (D2 < 1.f)
			{
				const float Dome = FMath::Sqrt(1.f - D2);
				const float H = Top - R * 1.2f * (1.f - Dome);
				if (H > Best)
				{
					Best = H;
					BestShade = Dome;
				}
			}
		}
	}
	// Gaps between crowns sink to a lower layer of foliage.
	const float Floor = 7.5f + 1.f * Noise2(X / 23.f, Y / 23.f);
	if (Best < Floor)
	{
		Best = Floor;
		BestShade = 0.f;
	}
	if (OutShade)
	{
		*OutShade = BestShade;
	}
	return Best;
}

bool FLakeTerrain::IsWalkable(float X, float Y) const
{
	return !IsUnderWater(X, Y) && DistanceInsideBoundary(X, Y) > 0.f;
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
		const float Out = -S;
		return 0.35f * (1.f - FMath::SmoothStep(0.f, 4.f, Out)) - 0.3f * FMath::SmoothStep(0.f, 4.f, Out)
			- 3.8f * FMath::SmoothStep(0.f, 35.f, Out) + 0.25f * Noise2(X / 18.f, Y / 18.f) * FMath::SmoothStep(6.f, 20.f, Out);
	}
	float H = 0.35f + 0.9f * FMath::SmoothStep(0.f, 14.f, S);
	// Gentle rolling meadow, never below the shore lip.
	H += 1.6f * (0.5f + 0.5f * Noise2(X / 70.f, Y / 70.f)) * FMath::SmoothStep(8.f, 30.f, S);
	// Beyond the walkable ring the ground climbs into forested hills (seen across the lake in the video).
	const float Beyond = S - ShoreWidth(Theta);
	if (Beyond > 0.f)
	{
		H += FMath::SmoothStep(0.f, 90.f, Beyond) * (12.f + 10.f * Noise2(X / 120.f + 5.f, Y / 120.f + 9.f));
	}
	return H;
}

float FLakeTerrain::Height(float X, float Y) const
{
	float Theta = 0.f;
	const float S = ShoreDistance(X, Y, &Theta);
	float H = RawHeight(X, Y, S, Theta);
	float Flat = 0.f;
	const float W = YardFlatten(X, Y, Flat);
	return FMath::Lerp(H, Flat, W);
}

FLinearColor FLakeTerrain::SurfaceWeights(float X, float Y) const
{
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
	}
	return FLinearColor(FMath::Clamp(R, 0.f, 1.f), 0.f, FMath::Clamp(B, 0.f, 1.f), 1.f);
}

FVector2D FLakeTerrain::PlayerSpawnXY() const
{
	return YardFrame().ToWorld(2.f, 10.f);
}

float FLakeTerrain::PlayerSpawnYawDegrees() const
{
	const FVector2D Look = -YardFrame().AxisY;
	return FMath::RadiansToDegrees(FMath::Atan2(Look.Y, Look.X));
}
