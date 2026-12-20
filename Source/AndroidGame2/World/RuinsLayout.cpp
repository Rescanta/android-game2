#include "World/RuinsLayout.h"

namespace RuinsLayout
{
	float TerrainHeight(float X, float Y)
	{
		const float R = FMath::Sqrt(X * X + Y * Y);
		const float Ang = FMath::Atan2(Y, X);
		if (R <= ArenaRadius - 0.5f)
		{
			// Gently battle-scarred concrete floor: totally flat near centre spawn, subtle undulations toward the rim.
			const float Flat = FMath::SmoothStep(4.f, 14.f, R);
			const float Ripple = 0.08f * FMath::Sin(X * 0.22f + Y * 0.17f) + 0.05f * FMath::Cos(X * 0.31f - Y * 0.27f);
			return GroundZ + Flat * Ripple;
		}
		// Rising collapsed stadium rubble banks encircling the combat pit (R = 34.5..58 m -> up to Z ~ 9..13 m).
		const float T = FMath::SmoothStep(ArenaRadius - 0.5f, 56.f, R);
		const float Mound = 1.f
			+ 0.22f * FMath::Sin(Ang * 5.f + 0.4f)
			+ 0.15f * FMath::Cos(Ang * 9.f - 1.1f)
			+ 0.10f * FMath::Sin(X * 0.18f - Y * 0.21f);
		const float Bank = T * 10.5f * Mound;
		// Gentle outer plateau past the stadium rim.
		const float OuterDip = R > 62.f ? FMath::SmoothStep(62.f, 88.f, R) * 2.8f : 0.f;
		return GroundZ + Bank - OuterDip;
	}

	float TerrainRubbleWeight(float X, float Y)
	{
		const float R = FMath::Sqrt(X * X + Y * Y);
		const float Ang = FMath::Atan2(Y, X);
		const float Jitter = 2.5f * FMath::Sin(Ang * 7.f + 0.6f) + 1.5f * FMath::Cos(Ang * 13.f);
		return FMath::SmoothStep(29.f, 38.5f, R + Jitter);
	}

	TArray<FCoverSlab> CoverSlabs()
	{
		// 8 broken tilted concrete slabs arranged in a wide mid-ring (R = 17..23.5 m), leaving the centre pit
		// wide open and giving clean sightlines & tactical cover against thrown spears.
		const struct { float Deg; float Rad; float Yaw; float Tilt; float L; float W; float H; } Specs[] = {
			{  18.f, 20.5f, 105.f, 22.f, 3.6f, 1.5f, 1.9f },
			{  64.f, 22.0f, 158.f, 18.f, 3.2f, 1.4f, 1.6f },
			{ 112.f, 19.0f,  25.f, 26.f, 3.8f, 1.6f, 2.1f },
			{ 156.f, 23.0f,  72.f, 16.f, 3.0f, 1.4f, 1.5f },
			{ 204.f, 20.0f, 118.f, 24.f, 3.5f, 1.5f, 2.0f },
			{ 248.f, 22.5f, 165.f, 19.f, 3.3f, 1.5f, 1.7f },
			{ 294.f, 18.5f,  20.f, 28.f, 3.7f, 1.6f, 2.2f },
			{ 338.f, 21.5f,  68.f, 20.f, 3.1f, 1.4f, 1.6f },
		};
		TArray<FCoverSlab> Out;
		Out.Reserve(UE_ARRAY_COUNT(Specs));
		for (const auto& S : Specs)
		{
			const float A = FMath::DegreesToRadians(S.Deg);
			FCoverSlab C;
			C.XY = FVector2D(FMath::Cos(A), FMath::Sin(A)) * S.Rad;
			C.YawDeg = S.Yaw;
			C.TiltDeg = S.Tilt;
			C.LengthM = S.L;
			C.WidthM = S.W;
			C.HeightM = S.H;
			Out.Add(C);
		}
		return Out;
	}

	bool IsClearOfCover(const FVector2D& XY, float ClearanceM)
	{
		for (const FCoverSlab& C : CoverSlabs())
		{
			const float MinDist = FMath::Max(C.LengthM, C.WidthM) * 0.5f + ClearanceM;
			if (FVector2D::DistSquared(XY, C.XY) < MinDist * MinDist)
			{
				return false;
			}
		}
		return true;
	}

	TArray<FPillar> InnerRingPillars()
	{
		// 26 weathered concrete pillars around the shattered stadium rim (R ~ 43 m), matching the iconic jagged
		// broken colonnade encircling the combat pit in the reference video.
		constexpr int32 Count = 26;
		TArray<FPillar> Out;
		Out.Reserve(Count);
		FRandomStream Rng(20261221);
		for (int32 i = 0; i < Count; ++i)
		{
			const float A = UE_TWO_PI * float(i) / float(Count) + Rng.FRandRange(-0.025f, 0.025f);
			const float Rad = 42.5f + Rng.FRandRange(-1.2f, 1.4f);
			FPillar P;
			P.XY = FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rad;
			P.BaseZ = GroundZ + 0.5f;
			// Varied shattered heights: some snapped short (9 m), many standing tall (14..20 m) against the storm sky!
			const bool bSnappedShort = (i % 7 == 3);
			P.HeightM = bSnappedShort ? Rng.FRandRange(8.5f, 11.2f) : Rng.FRandRange(13.5f, 19.5f);
			P.WidthM = Rng.FRandRange(1.85f, 2.45f);
			P.YawDeg = FMath::RadiansToDegrees(A) + Rng.FRandRange(-10.f, 10.f);
			P.LeanPitchDeg = Rng.FRandRange(-4.5f, 4.5f);
			P.LeanRollDeg = Rng.FRandRange(-4.5f, 4.5f);
			P.Variant = i % 2;
			Out.Add(P);
		}
		return Out;
	}

	TArray<FPillar> OuterRingPillars()
	{
		// 18 taller outer concrete piers / shattered wall ribs behind the main colonnade for deep layered ruin depth.
		constexpr int32 Count = 18;
		TArray<FPillar> Out;
		Out.Reserve(Count);
		FRandomStream Rng(9021077);
		for (int32 i = 0; i < Count; ++i)
		{
			const float A = UE_TWO_PI * (float(i) + 0.35f) / float(Count) + Rng.FRandRange(-0.04f, 0.04f);
			const float Rad = 54.f + Rng.FRandRange(-2.5f, 3.0f);
			FPillar P;
			P.XY = FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rad;
			P.BaseZ = GroundZ + 2.f;
			P.HeightM = Rng.FRandRange(14.f, 24.5f);
			P.WidthM = Rng.FRandRange(2.4f, 3.6f);
			P.YawDeg = FMath::RadiansToDegrees(A) + Rng.FRandRange(-16.f, 16.f);
			P.LeanPitchDeg = Rng.FRandRange(-6.f, 6.f);
			P.LeanRollDeg = Rng.FRandRange(-6.f, 6.f);
			P.Variant = (i + 1) % 2;
			Out.Add(P);
		}
		return Out;
	}

	TArray<FRingBeam> RingBeams()
	{
		// Curved broken horizontal concrete ring-beams spanning between adjacent inner pillars,
		// with authentic collapsed gaps and occasional slanted broken sections dipping toward the rubble!
		const TArray<FPillar> Pillars = InnerRingPillars();
		const int32 N = Pillars.Num();
		TArray<FRingBeam> Out;
		FRandomStream Rng(5512389);
		for (int32 i = 0; i < N; ++i)
		{
			const FPillar& A = Pillars[i];
			const FPillar& B = Pillars[(i + 1) % N];
			// Lower gallery ring beam (~8.2 m high): mostly intact, with 4 dramatic collapsed breaches around the ring.
			const bool bLowerBreach = (i % 6 == 4);
			if (!bLowerBreach)
			{
				const float ZA = FMath::Min(A.BaseZ + A.HeightM - 1.2f, 8.2f + Rng.FRandRange(-0.45f, 0.45f));
				const float ZB = FMath::Min(B.BaseZ + B.HeightM - 1.2f, 8.2f + Rng.FRandRange(-0.45f, 0.45f));
				const bool bDip = (i % 6 == 3); // sagging broken end right next to a breach!
				FRingBeam Beam;
				Beam.StartM = FVector(A.XY.X, A.XY.Y, ZA);
				Beam.EndM = FVector(B.XY.X, B.XY.Y, bDip ? ZB - 2.1f : ZB);
				Beam.ThicknessM = 1.25f;
				Beam.HeightM = 1.35f;
				Out.Add(Beam);
			}
			// Upper stadium ring beam (~13.2 m high): half-collapsed jagged silhouette spanning taller pillars!
			const bool bUpperPresent = (i % 3 != 1) && A.HeightM >= 13.f && B.HeightM >= 13.f;
			if (bUpperPresent)
			{
				const float ZA = 13.0f + Rng.FRandRange(-0.6f, 0.5f);
				const float ZB = 13.0f + Rng.FRandRange(-0.6f, 0.5f);
				FRingBeam Beam;
				Beam.StartM = FVector(A.XY.X, A.XY.Y, ZA);
				Beam.EndM = FVector(B.XY.X, B.XY.Y, (i % 5 == 0) ? ZB - 1.6f : ZB);
				Beam.ThicknessM = 1.1f;
				Beam.HeightM = 1.2f;
				Out.Add(Beam);
			}
		}
		return Out;
	}
}
