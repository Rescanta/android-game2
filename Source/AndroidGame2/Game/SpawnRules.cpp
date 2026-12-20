#include "Game/SpawnRules.h"

bool SpawnRules::IsValidSpawn(const FLakeTerrain& Terrain, const FVector2D& P, const FVector2D& PlayerXY, const FVector2D& PlayerForward, bool bNeedHidden)
{
	float Theta = 0.f;
	const float S = Terrain.ShoreDistance(P.X, P.Y, &Theta);
	const bool bInForestEdge = S > Terrain.ShoreWidth(Theta) + 0.5f;
	const bool bInsideBoundary = Terrain.DistanceInsideBoundary(P.X, P.Y) > 1.2f;
	const FVector2D ToSpawn = P - PlayerXY;
	const float Dist = ToSpawn.Size();
	const bool bFar = Dist > MinDistance;
	const bool bInView = FVector2D::DotProduct(ToSpawn / FMath::Max(Dist, 1.f), PlayerForward.GetSafeNormal()) > 0.57f;
	return bInForestEdge && bInsideBoundary && bFar && (!bNeedHidden || !bInView);
}

bool SpawnRules::ChooseSpawn(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, const FVector2D& PlayerForward, FRandomStream& Rng, FVector2D& OutXY)
{
	const float PlayerTheta = FMath::Atan2(PlayerXY.Y / Terrain.LakeRadiusY, PlayerXY.X / Terrain.LakeRadiusX);
	for (int32 Try = 0; Try < 80; ++Try)
	{
		// Always across the lake from wherever the player is now (never round the side); out of view if possible (the
		// player may be looking straight across).
		const float Theta = PlayerTheta + UE_PI + Rng.FRandRange(-AcrossSpread, AcrossSpread);
		const FVector2D Shore = Terrain.ShorePoint(Theta);
		const FVector2D In = Terrain.InlandNormal(Shore.X, Shore.Y);
		FVector2D P = Shore + In * (Terrain.ShoreWidth(Theta) + Rng.FRandRange(1.5f, 4.f));
		if (IsValidSpawn(Terrain, P, PlayerXY, PlayerForward, Try < 40))
		{
			OutXY = P;
			return true;
		}
	}
	return false;
}
