#include "Game/SpawnRules.h"

#include "Enemy/CreatureBrain.h"
#include "Enemy/EnemyNav.h"
#include "Game/LevelPlan.h"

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

namespace SpawnRulesLocal
{
	/** The way out of the woods at angle Theta. */
	SpawnRules::FWoodsEntry WoodsAt(const FLakeTerrain& Terrain, float Theta)
	{
		const float Edge = Terrain.BoundaryDistance(Theta);
		return { Terrain.PointAt(Theta, Edge + SpawnRules::AcrossStart), Terrain.PointAt(Theta, Edge - SpawnRules::WoodsEntryInside) };
	}

	FVector2D HouseXY(const FLakeTerrain& Terrain)
	{
		return Terrain.YardFrame().ToWorld(FLakeTerrain::HouseLocal().X, FLakeTerrain::HouseLocal().Y);
	}

	float DistToLine(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		return FMath::PointDistToSegment(FVector(P, 0.f), FVector(A, 0.f), FVector(B, 0.f));
	}

	/** Nothing in the way there: the hut, the lake castle, the house, big stones. */
	bool IsFree(const FLakeTerrain& Terrain, const SpawnRules::FWoodsEntry& E, const TArray<FVector2D>& Stones)
	{
		const FVector2D House = HouseXY(Terrain);
		if (!Terrain.IsWalkable(E.Entry.X, E.Entry.Y) || Terrain.IsNearHut(E.Entry.X, E.Entry.Y, 8.f) || Terrain.IsNearHut(E.From.X, E.From.Y, 8.f)
			|| Terrain.IsNearLakeCastle(E.Entry.X, E.Entry.Y, 8.f) || Terrain.IsNearLakeCastle(E.From.X, E.From.Y, 8.f)
			|| FVector2D::Distance(E.Entry, House) < 18.f || FVector2D::Distance(E.From, House) < 18.f)
		{
			return false;
		}
		for (const FVector2D& Stone : Stones)
		{
			if (DistToLine(Stone, E.From, E.Entry) < 4.f)
			{
				return false;
			}
		}
		return true;
	}

	/** The straight run from A to B doesn't end at a wall of the lake castle or the house. */
	bool IsClearRun(const FLakeTerrain& Terrain, const FVector2D& A, const FVector2D& B)
	{
		if (DistToLine(HouseXY(Terrain), A, B) < 13.f)
		{
			return false;
		}
		const int32 Steps = FMath::CeilToInt(FVector2D::Distance(A, B) / 3.f);
		for (int32 i = 0; i <= Steps; ++i)
		{
			const FVector2D P = FMath::Lerp(A, B, float(i) / FMath::Max(Steps, 1));
			if (Terrain.IsNearLakeCastle(P.X, P.Y, 1.f))
			{
				return false;
			}
		}
		return true;
	}
}

bool SpawnRules::ChooseAcrossEntry(const FLakeTerrain& Terrain, FRandomStream& Rng, FWoodsEntry& Out)
{
	return ChooseAcrossEntry(Terrain, Terrain.PlayerSpawnXY(), Rng, Out);
}

bool SpawnRules::ChooseAcrossEntry(const FLakeTerrain& Terrain, const FVector2D& Start, FRandomStream& Rng, FWoodsEntry& Out)
{
	const TArray<FVector2D> Stones = Terrain.BigStones();
	const float StartTheta = FMath::Atan2(Start.Y / Terrain.LakeRadiusY, Start.X / Terrain.LakeRadiusX);
	for (int32 Try = 0; Try < 80; ++Try)
	{
		const FWoodsEntry E = SpawnRulesLocal::WoodsAt(Terrain, StartTheta + UE_PI + Rng.FRandRange(-AcrossSpread, AcrossSpread));
		if (FVector2D::Distance(E.Entry, Start) > MinDistance && SpawnRulesLocal::IsFree(Terrain, E, Stones))
		{
			Out = E;
			return true;
		}
	}
	return false;
}

TArray<SpawnRules::FWoodsEntry> SpawnRules::FiveAcross(const FLakeTerrain& Terrain)
{
	const TArray<FVector2D> Stones = Terrain.BigStones();
	const FVector2D Start = Terrain.PlayerSpawnXY();
	const float StartTheta = FMath::Atan2(Start.Y / Terrain.LakeRadiusY, Start.X / Terrain.LakeRadiusX);
	TArray<FWoodsEntry> Free, Out;
	constexpr int32 Steps = 240;
	for (int32 i = 0; i <= Steps; ++i)
	{
		const FWoodsEntry E = SpawnRulesLocal::WoodsAt(Terrain, StartTheta + UE_PI + FMath::Lerp(-AcrossSpread, AcrossSpread, float(i) / Steps));
		if (FVector2D::Distance(E.Entry, Start) > MinDistance && SpawnRulesLocal::IsFree(Terrain, E, Stones))
		{
			Free.Add(E);
		}
	}
	for (int32 k = 0; k < FivePlaces && Free.Num() >= FivePlaces; ++k)
	{
		Out.Add(Free[k * (Free.Num() - 1) / (FivePlaces - 1)]);
	}
	return Out;
}

bool SpawnRules::ChooseAroundEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, int32 Turn, FWoodsEntry& Out)
{
	const TArray<FVector2D> Stones = Terrain.BigStones();
	const float Theta = UE_TWO_PI * FMath::Frac(Turn * 0.618034f); // (the golden ratio: each one falls into the widest gap)
	constexpr int32 Steps = 120;
	for (int32 i = 0; i <= Steps; ++i)
	{
		// Its own direction, then ever further to either side.
		const float Off = ((i + 1) / 2) * (i % 2 ? 1.f : -1.f) * UE_TWO_PI / Steps;
		const FWoodsEntry E = SpawnRulesLocal::WoodsAt(Terrain, FMath::UnwindRadians(Theta + Off));
		if (FMath::Min(FVector2D::Distance(E.Entry, PlayerXY), FVector2D::Distance(E.From, PlayerXY)) >= AroundMinDistance && SpawnRulesLocal::IsFree(Terrain, E, Stones))
		{
			Out = E;
			return true;
		}
	}
	return false;
}

bool SpawnRules::ChooseCloseEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, bool bNearest, FRandomStream& Rng, FWoodsEntry& Out)
{
	// Every place all round the map that would do, then one of the close ones.
	constexpr int32 Places = 360;
	const TArray<FVector2D> Stones = Terrain.BigStones();
	const float Min = bNearest ? AroundMinDistance : CloseMin;
	const float Phase = Rng.FRand();
	TArray<TPair<float, FWoodsEntry>> Found;
	float Nearest = CloseGiveUp;
	for (int32 i = 0; i < Places; ++i)
	{
		const FWoodsEntry E = SpawnRulesLocal::WoodsAt(Terrain, -UE_PI + (i + Phase) * UE_TWO_PI / Places);
		const float Dist = FVector2D::Distance(E.Entry, PlayerXY);
		if (FMath::Min(Dist, FVector2D::Distance(E.From, PlayerXY)) >= Min && Dist < CloseGiveUp && SpawnRulesLocal::IsFree(Terrain, E, Stones) && SpawnRulesLocal::IsClearRun(Terrain, E.Entry, PlayerXY))
		{
			Found.Add({ Dist, E });
			Nearest = FMath::Min(Nearest, Dist);
		}
	}
	const float Max = bNearest ? Nearest + 2.f : FMath::Max(CloseMax, Nearest + 10.f);
	Found.RemoveAll([Max](const TPair<float, FWoodsEntry>& F) { return F.Key > Max; });
	if (Found.Num() == 0)
	{
		return false;
	}
	Out = Found[Rng.RandRange(0, Found.Num() - 1)].Value;
	return true;
}

bool SpawnRules::ChooseEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, ESpawnFrom From, int32& CameAround, FRandomStream& Rng, FWoodsEntry& Out)
{
	switch (From)
	{
	case ESpawnFrom::Start:
		return ChooseAcrossEntry(Terrain, Rng, Out);
	case ESpawnFrom::AllRound:
		return ChooseAroundEntry(Terrain, PlayerXY, CameAround++, Out);
	case ESpawnFrom::AcrossFive:
	{
		const TArray<FWoodsEntry> Places = FiveAcross(Terrain);
		if (Places.Num() == 0)
		{
			return ChooseAcrossEntry(Terrain, Rng, Out);
		}
		Out = Places[CameAround++ % Places.Num()];
		return true;
	}
	case ESpawnFrom::PlayerClose:
	case ESpawnFrom::PlayerNearest:
		if (ChooseCloseEntry(Terrain, PlayerXY, From == ESpawnFrom::PlayerNearest, Rng, Out))
		{
			return true;
		}
		break;
	default:
		break;
	}
	return ChooseAcrossEntry(Terrain, PlayerXY, Rng, Out) || ChooseAcrossEntry(Terrain, Rng, Out);
}
