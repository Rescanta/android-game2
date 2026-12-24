#include "Game/SurvivalRules.h"

float SurvivalRules::HealthScale(int32 Level)
{
	return FMath::Pow(1.1f, float(FMath::Max(Level, 1) - 1));
}

float SurvivalRules::Damage(float Base, int32 Level)
{
	float D = Base;
	for (int32 L = 2; L <= Level; ++L)
	{
		D = FMath::Max(D * 1.01f, D + 1.f);
	}
	return D;
}

float SurvivalRules::VisibleMetres(const FVector2D& XY)
{
	// Distance to the middle measured like the square field.
	const float Out = FMath::Max(FMath::Abs(XY.X), FMath::Abs(XY.Y));
	const float T = FMath::Clamp((Out - ClearRadiusMetres) / (DenseFromMetres - ClearRadiusMetres), 0.f, 1.f);
	return FMath::Lerp(VisibleCentreMetres, VisibleEdgeMetres, FMath::SmoothStep(0.f, 1.f, T));
}

float SurvivalRules::FogStartCm(float VisibleM)
{
	return VisibleM * ClearFraction * 100.f;
}

float SurvivalRules::FogDensity(float VisibleM)
{
	// Fog factor = exp2(-(FogDensity / 1000) * cm): 1% left (log2(100) = 6.64) where the clear part ends + the rest.
	const float FogCm = FMath::Max(VisibleM * (1.f - ClearFraction) * 100.f, 1.f);
	return FMath::Clamp(6.644f / FogCm * 1000.f, 0.f, 10.f);
}

TArray<FVector2D> SurvivalRules::GroupSpawn(const FVector2D& PlayerXY, const FVector2D& Forward, FRandomStream& Rng, int32 Count)
{
	const float Limit = ArenaHalfMetres - 3.f;
	const FVector2D Fwd = Forward.IsNearlyZero() ? FVector2D(1.f, 0.f) : Forward.GetSafeNormal();
	const float Base = FMath::Atan2(Fwd.Y, Fwd.X) + FMath::DegreesToRadians(Rng.FRandRange(-10.f, 10.f));
	// A wide arc in front: far left, left, middle, right, far right, and one more further ahead in the middle.
	static const float Angles[GroupSize] = { -38.f, -19.f, 0.f, 19.f, 38.f, 4.f };
	static const float Dists[GroupSize] = { 23.f, 22.f, 22.f, 22.f, 23.f, 30.f };
	TArray<FVector2D> Out;
	static const int32 Few[GroupSize] = { 2, 0, 4, 1, 3, 5 }; // which places a smaller group takes: middle, left, right...
	for (int32 n = 0; n < Count; ++n)
	{
		const int32 i = Count < GroupSize ? Few[n] : n % GroupSize;
		const int32 Row = n / GroupSize;
		// (every other row stands in the gaps of the one before)
		const float A = Base + FMath::DegreesToRadians(Angles[i] + (Row % 2) * 9.5f + Rng.FRandRange(-3.f, 3.f));
		const FVector2D D(FMath::Cos(A), FMath::Sin(A));
		const float Dist = Dists[i] + Row * 4.f + Rng.FRandRange(-1.f, 1.f);
		// In front; against a wall come from behind the player instead (mirrored), else from a side.
		FVector2D P;
		float Best = -1.f;
		for (const FVector2D& Dir : { D, -D, FVector2D(-D.Y, D.X), FVector2D(D.Y, -D.X) })
		{
			FVector2D Q = PlayerXY + Dir * Dist;
			Q = FVector2D(FMath::Clamp(Q.X, -Limit, Limit), FMath::Clamp(Q.Y, -Limit, Limit));
			const float Away = FVector2D::Distance(Q, PlayerXY);
			if (Away > Best)
			{
				Best = Away;
				P = Q;
			}
			if (Away >= 12.f)
			{
				break;
			}
		}
		Out.Add(P);
	}
	return Out;
}
