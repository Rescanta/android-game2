#include "Enemy/EnemyNav.h"

bool EnemyNav::IsDryLine(const FLakeTerrain& Terrain, const FVector2D& A, const FVector2D& B)
{
	const float Len = FVector2D::Distance(A, B);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Len / 3.f));
	for (int32 i = 0; i <= Steps; ++i)
	{
		const FVector2D P = FMath::Lerp(A, B, float(i) / Steps);
		if (Terrain.Height(P.X, P.Y) < 0.05f)
		{
			return false;
		}
	}
	return true;
}

float EnemyNav::AngleOf(const FLakeTerrain& Terrain, const FVector2D& P)
{
	return FMath::Atan2(P.Y / Terrain.LakeRadiusY, P.X / Terrain.LakeRadiusX);
}

FVector2D EnemyNav::NextWaypoint(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To)
{
	if (IsDryLine(Terrain, From, To))
	{
		return To;
	}
	const float A = AngleOf(Terrain, From);
	float Delta = AngleOf(Terrain, To) - A;
	while (Delta > UE_PI) Delta -= UE_TWO_PI;
	while (Delta < -UE_PI) Delta += UE_TWO_PI;
	const float Step = FMath::Sign(Delta) * FMath::Min(FMath::Abs(Delta), 0.22f);
	const float Theta = A + Step;
	const FVector2D Shore = Terrain.ShorePoint(Theta);
	const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
	return Shore + In * Terrain.PathOffset(Theta);
}
