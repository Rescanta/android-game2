#include "Game/SpawnRules.h"

#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyNav.h"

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

float SpawnRules::ArrivalSeconds(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To)
{
	constexpr float Step = 0.5f, Reach = 2.f, GiveUp = 300.f;
	FVector2D P = From;
	for (float T = 0.f; T < GiveUp; T += Step)
	{
		const float Left = FVector2D::Distance(P, To);
		const float Speed = (Left * 100.f <= FCreatureBrain::AlertSightRange ? FCreatureBrain::ChaseSpeed : FCreatureBrain::WalkSpeed) / 100.f;
		if (Left - Reach <= Speed * Step)
		{
			return T + FMath::Max(0.f, Left - Reach) / Speed;
		}
		P += (EnemyNav::NextWaypoint(Terrain, P, To) - P).GetSafeNormal() * Speed * Step;
	}
	return GiveUp;
}

TArray<FVector2D> SpawnRules::OpeningSpawns(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, int32 Count, float Side)
{
	const float PlayerTheta = EnemyNav::AngleOf(Terrain, PlayerXY);
	auto OnPath = [&](float Away) { return Terrain.PointAt(PlayerTheta + Side * Away, Terrain.PathOffset(PlayerTheta + Side * Away)); };
	// How far round the lake (radians) the walk takes that long.
	auto AwayFor = [&](float Seconds)
	{
		float Lo = 0.f, Hi = UE_PI * 0.95f; // (short of straight across, where they would come the other way round)
		for (int32 i = 0; i < 10; ++i)
		{
			const float Mid = (Lo + Hi) * 0.5f;
			(ArrivalSeconds(Terrain, OnPath(Mid), PlayerXY) < Seconds ? Lo : Hi) = Mid;
		}
		return (Lo + Hi) * 0.5f;
	};
	const int32 Early = FMath::Min(Count, FMath::Max(1, Count / 4));
	TArray<FVector2D> Out;
	auto Place = [&](int32 N, float Seconds)
	{
		if (N <= 0)
		{
			return;
		}
		const FVector2D C = OnPath(AwayFor(Seconds));
		const FVector2D In = Terrain.InlandNormal(C.X, C.Y);
		const FVector2D Back = FVector2D(-In.Y, In.X) * Side; // away from the player along the path
		for (int32 i = 0; i < N; ++i)
		{
			// One behind the other, 3 m apart, a little to either side (side by side they held each other up).
			Out.Add(C + In * (i % 2 ? 0.8f : -0.8f) + Back * i * 3.f);
		}
	};
	Place(Early, OpeningFirstArrival);
	Place(Count - Early, OpeningRestArrival);
	return Out;
}

bool SpawnRules::ChooseWoodsEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, const FVector2D& PlayerForward, float MinDist, float MaxDist, FRandomStream& Rng, FWoodsEntry& Out)
{
	const TArray<FVector2D> Stones = Terrain.BigStones();
	const FVector2D House = Terrain.YardFrame().ToWorld(FLakeTerrain::HouseLocal().X, FLakeTerrain::HouseLocal().Y);
	const FVector2D Forward = PlayerForward.GetSafeNormal();
	for (int32 Try = 0; Try < 240; ++Try)
	{
		const float Theta = Rng.FRandRange(-UE_PI, UE_PI);
		const float Edge = Terrain.BoundaryDistance(Theta);
		FWoodsEntry E;
		E.From = Terrain.PointAt(Theta, Edge + WoodsStart);
		E.Entry = Terrain.PointAt(Theta, Edge - WoodsEntryInside);
		const FVector2D To = E.Entry - PlayerXY;
		const float Dist = To.Size();
		// (in the middle of the picture first, then anywhere, then nearer or further than asked)
		const float Slack = Try < 160 ? 0.f : (Try - 160) * 1.f;
		if (Dist < FMath::Max(15.f, MinDist - Slack) || Dist > MaxDist + Slack || (Try < 80 && FVector2D::DotProduct(To / Dist, Forward) < 0.8f))
		{
			continue;
		}
		if (!Terrain.IsWalkable(E.Entry.X, E.Entry.Y) || Terrain.IsNearHut(E.Entry.X, E.Entry.Y, 8.f) || Terrain.IsNearHut(E.From.X, E.From.Y, 8.f)
			|| Terrain.IsNearLakeCastle(E.Entry.X, E.Entry.Y, 8.f) || Terrain.IsNearLakeCastle(E.From.X, E.From.Y, 8.f)
			|| FVector2D::Distance(E.Entry, House) < 18.f || FVector2D::Distance(E.From, House) < 18.f)
		{
			continue;
		}
		bool bStone = false;
		for (const FVector2D& Stone : Stones)
		{
			bStone |= FMath::PointDistToSegment(FVector(Stone, 0.f), FVector(E.From, 0.f), FVector(E.Entry, 0.f)) < 4.f;
		}
		if (!bStone)
		{
			Out = E;
			return true;
		}
	}
	return false;
}
