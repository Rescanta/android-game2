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
	// Distance to the middle measured like the square field: 0 in the middle, 1 at the wall.
	const float Out = FMath::Clamp(FMath::Max(FMath::Abs(XY.X), FMath::Abs(XY.Y)) / ArenaHalfMetres, 0.f, 1.f);
	return FMath::Lerp(VisibleCentreMetres, VisibleEdgeMetres, Out);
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

TArray<FVector2D> SurvivalRules::GroupSpawn(const FVector2D& PlayerXY, FRandomStream& Rng)
{
	const float Limit = ArenaHalfMetres - 3.f;
	FVector2D Centre = PlayerXY;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		const float A = Rng.FRandRange(0.f, UE_TWO_PI);
		const FVector2D C = PlayerXY + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Rng.FRandRange(22.f, 28.f);
		Centre = FVector2D(FMath::Clamp(C.X, -Limit + 3.f, Limit - 3.f), FMath::Clamp(C.Y, -Limit + 3.f, Limit - 3.f));
		if (FVector2D::Distance(Centre, PlayerXY) >= 18.f)
		{
			break;
		}
	}
	TArray<FVector2D> Out;
	for (int32 i = 0; i < GroupSize; ++i)
	{
		// A loose ring of 6, ~2.5 m apart.
		const float A = UE_TWO_PI * i / GroupSize;
		const FVector2D P = Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 2.5f;
		Out.Add(FVector2D(FMath::Clamp(P.X, -Limit, Limit), FMath::Clamp(P.Y, -Limit, Limit)));
	}
	return Out;
}
