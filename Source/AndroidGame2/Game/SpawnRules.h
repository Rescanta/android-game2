#pragma once

#include "CoreMinimal.h"
#include "World/LakeTerrain.h"

/** The kinds of enemies on the lake. */
enum class EEnemyKind : uint8
{
	Spear,  // the original creature: throws a spear, stabs with the second one
	Archer, // same creature with a bow and a quiver of arrows at his side
	Snake,  // very big snake, 4-9 m long
	Giant,  // giant with a club
	Flyer,  // same creature with big wings and big curved nails, flies ~5 m up and swoops down to claw
	Tree,   // walking tree (big waves only): slow, very tough, smashes with its branches
	// The user's Meshy models (Dec 2026), not in any level yet (TEST mode only):
	Slime,    // green slime blob: hops at the player, splits into 3 small slimes when killed (ASlimeEnemy)
	Anaconda, // golden anaconda: the snake's brain with the Meshy body (ASnakeEnemy::MakeAnaconda)
	Mosquito, // giant mosquito: flies, dives and stings (AMosquitoEnemy)
	Sentinel, // twisted walking tree: two crossed trunks for legs (ATreeEnemy::MakeSentinel)
	Spider,   // giant black tarantula (ASpiderEnemy)
	Crocodile, // Lake day 12's last enemy, out of the lake (ACrocodileEnemy)
	Count
};

/** Where and when enemies appear (pure logic, unit tested). Distances in metres, lake-local coordinates. */
namespace SpawnRules
{
	struct FKindSpec
	{
		const TCHAR* Name;
		/** Placed when a new game starts. */
		int32 Initial;
		/** Never more than this many of the kind alive at the same time. */
		int32 MaxAlive;
		/** Seconds between reinforcements; the clock only runs while the kind is below MaxAlive. */
		float Interval;
		/** They arrive this many at a time (never past MaxAlive). */
		int32 GroupSize = 1;
	};

	inline const FKindSpec& Spec(EEnemyKind Kind)
	{
		static const FKindSpec Specs[int32(EEnemyKind::Count)] = {
			{ TEXT("Spear creature"), 3, 8, 7.f },
			{ TEXT("Archer"), 3, 3, 30.f },
			{ TEXT("Snake"), 1, 2, 60.f },
			{ TEXT("Giant"), 1, 1, 300.f },
			{ TEXT("Flyer"), 3, 10, 30.f, 3 },
			{ TEXT("Walking tree"), 0, 0, 1e9f },
			{ TEXT("Slime"), 0, 0, 1e9f },
			{ TEXT("Anaconda"), 0, 0, 1e9f },
			{ TEXT("Mosquito"), 0, 0, 1e9f },
			{ TEXT("Twisted tree"), 0, 0, 1e9f },
			{ TEXT("Spider"), 0, 0, 1e9f },
			{ TEXT("Crocodile"), 0, 0, 1e9f },
		};
		return Specs[FMath::Clamp(int32(Kind), 0, int32(EEnemyKind::Count) - 1)];
	}

	/**
	 * Which enemies come on which day (snakes, also the ones climbing out of the lake, come every day):
	 * day 1 spear creatures, day 2 + archers, day 3 flyers instead of archers (and the ally joins the player),
	 * day 4 + giants, day 5 only giants, flyers and snakes; day 6 on everything.
	 */
	inline bool AppearsOn(EEnemyKind Kind, int32 Day)
	{
		switch (Kind)
		{
		case EEnemyKind::Spear: return Day != 5;
		case EEnemyKind::Archer: return Day == 2 || Day >= 6;
		case EEnemyKind::Flyer: return Day >= 3;
		case EEnemyKind::Giant: return Day >= 4;
		case EEnemyKind::Tree: return false; // only in the big waves (LevelPlans::BigWave)
		case EEnemyKind::Slime:
		case EEnemyKind::Anaconda:
		case EEnemyKind::Mosquito:
		case EEnemyKind::Sentinel:
		case EEnemyKind::Crocodile:
		case EEnemyKind::Spider: return false; // not in the waves (spiders come at night: NightSpiderRules)
		default: return true;
		}
	}
	/** Giants: one every 5 minutes whether the last one is still alive or not (one at the start). Day 5 is the giants'
	 *  day: one every 30 s instead, up to 7 at the same time. */
	constexpr float GiantEvery = 300.f;
	constexpr int32 GiantDay = 5;
	/**
	 * The spec of a kind on a day: Spec() with nothing at all on days it doesn't appear (MaxAlive 0) and the day-5
	 * giants. Day 0 = the plain Spec().
	 */
	inline FKindSpec DaySpec(EEnemyKind Kind, int32 Day)
	{
		FKindSpec S = Spec(Kind);
		if (Day <= 0)
		{
			return S;
		}
		if (!AppearsOn(Kind, Day))
		{
			S.Initial = 0;
			S.MaxAlive = 0;
		}
		else if (Kind == EEnemyKind::Giant && Day == GiantDay)
		{
			S.MaxAlive = 7;
			S.Interval = 30.f;
		}
		return S;
	}
	inline int32 InitialCount(EEnemyKind Kind, int32 Day) { return DaySpec(Kind, Day).Initial; }
	/** Whether the kind's normal clock (Interval, only below MaxAlive) runs on that day. Giants are on the 5-minute
	 *  schedule instead (ScheduledGroups), except on day 5. */
	inline bool UsesNormalClock(EEnemyKind Kind, int32 Day)
	{
		return AppearsOn(Kind, Day) && (Kind != EEnemyKind::Giant || Day == GiantDay);
	}
	/** Timed arrivals (groups) whose moment falls in (ElapsedBefore, ElapsedAfter] seconds into the day. */
	inline int32 ScheduledGroups(EEnemyKind Kind, int32 Day, float ElapsedBefore, float ElapsedAfter)
	{
		if (Kind != EEnemyKind::Giant || UsesNormalClock(Kind, Day) || !AppearsOn(Kind, Day) || ElapsedAfter <= ElapsedBefore)
		{
			return 0;
		}
		const int32 Before = ElapsedBefore < 0.f ? 0 : FMath::FloorToInt(ElapsedBefore / GiantEvery);
		const int32 After = FMath::FloorToInt(ElapsedAfter / GiantEvery);
		return FMath::Max(0, After - Before);
	}

	/** Minimum distance from the player for a spawn point. */
	constexpr float MinDistance = 110.f;
	/** Snakes come in random lengths (metres). */
	constexpr float SnakeMinLength = 4.f;
	constexpr float SnakeMaxLength = 9.f;
	inline float RandomSnakeLength(FRandomStream& Rng) { return Rng.FRandRange(SnakeMinLength, SnakeMaxLength); }
	/** Giants come in random heights (metres); health grows with height from 20x to 55x a spear creature's. */
	constexpr float GiantMinHeight = 4.f;
	constexpr float GiantMaxHeight = 8.f;
	constexpr float SpearCreatureHealth = 100.f;
	inline float RandomGiantHeight(FRandomStream& Rng) { return Rng.FRandRange(GiantMinHeight, GiantMaxHeight); }
	inline float GiantHealth(float HeightMetres)
	{
		const float A = FMath::Clamp((HeightMetres - GiantMinHeight) / (GiantMaxHeight - GiantMinHeight), 0.f, 1.f);
		return SpearCreatureHealth * FMath::Lerp(20.f, 55.f, A);
	}
	/** Giants this tall (metres) or taller wade straight across the lake (it is ~4 m deep) instead of walking round. */
	constexpr float GiantWadeMinHeight = 7.f;
	inline bool GiantWadesLake(float HeightMetres) { return HeightMetres >= GiantWadeMinHeight; }
	/** Each flyer keeps its own height above the ground / water: random, 4 to 22 m. */
	constexpr float FlyMinHeight = 4.f;
	constexpr float FlyMaxHeight = 22.f;
	inline float RandomFlyHeight(FRandomStream& Rng) { return Rng.FRandRange(FlyMinHeight, FlyMaxHeight); }
	/** How many of a kind to spawn when its clock fires (a group, but never past MaxAlive). */
	inline int32 GroupToSpawn(EEnemyKind Kind, int32 Day, int32 Alive)
	{
		const FKindSpec S = DaySpec(Kind, Day);
		return FMath::Clamp(S.MaxAlive - Alive, 0, S.GroupSize);
	}
	/**
	 * Flyers come in threes, each at its own height: the highest and the lowest of a group climb back up after
	 * each swoop, the one in between stays down and keeps attacking. (A group cut short by the cap: its highest
	 * and lowest still climb.)
	 */
	inline TArray<bool> FlyersClimbBack(const TArray<float>& Heights)
	{
		TArray<bool> Climbs;
		Climbs.Init(false, Heights.Num());
		int32 Hi = INDEX_NONE, Lo = INDEX_NONE;
		for (int32 i = 0; i < Heights.Num(); ++i)
		{
			if (Hi == INDEX_NONE || Heights[i] > Heights[Hi]) { Hi = i; }
			if (Lo == INDEX_NONE || Heights[i] < Heights[Lo]) { Lo = i; }
		}
		if (Hi != INDEX_NONE) { Climbs[Hi] = true; }
		if (Lo != INDEX_NONE) { Climbs[Lo] = true; }
		return Climbs;
	}

	/**
	 * Reinforcement clock of one kind. Advance it every frame with how many of the kind are alive; true means
	 * spawn one now (and the clock restarts). At the cap the clock holds at zero, so a replacement arrives one
	 * full Interval after a kill.
	 */
	struct FClock
	{
		float Time = 0.f;
		bool Tick(EEnemyKind Kind, int32 Day, int32 Alive, float DeltaSeconds)
		{
			const FKindSpec S = DaySpec(Kind, Day);
			if (Alive >= S.MaxAlive)
			{
				Time = 0.f;
				return false;
			}
			Time += DeltaSeconds;
			if (Time >= S.Interval)
			{
				Time = 0.f;
				return true;
			}
			return false;
		}
	};

	/** Day 1's opening wave (FWave::bOpening): the first of every four enemies reaches a player who stays at the spawn
	 *  after about this many seconds, the other three this many. */
	constexpr float OpeningFirstArrival = 30.f;
	constexpr float OpeningRestArrival = 60.f;
	/** Seconds a spear creature takes from From to within reach of a player standing at To: round the lake on EnemyNav's
	 *  route, walking until it sees them (FCreatureBrain::AlertSightRange), then running. */
	ANDROIDGAME2_API float ArrivalSeconds(const FLakeTerrain& Terrain, const FVector2D& From, const FVector2D& To);
	/** Where Count enemies of the opening wave stand (on and beside the footpath round the lake, all on the same side,
	 *  Side = +1 / -1), the early ones first. */
	ANDROIDGAME2_API TArray<FVector2D> OpeningSpawns(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, int32 Count, float Side);

	/** Enemies come out of the fog: they start hidden in it, straight behind the spot on the grass they come out at, this far (metres) inside the
	 *  invisible boundary. */
	constexpr float WoodsEntryInside = 4.f;
	struct FWoodsEntry
	{
		FVector2D From = FVector2D::ZeroVector;  // in the fog
		FVector2D Entry = FVector2D::ZeroVector; // on the grass
	};
	/**
	 * Every enemy that comes onto the Lake map (day 12's bosses too; not day 6's 40 trees nor the lake's own snake) comes from across the
	 * lake from the STARTING POINT, wherever the player is (user's wish; within ~35 degrees of straight across). It starts this far
	 * (metres) past the boundary: 9 m behind the last, solid fog sheet (FLakeTerrain::FogDepth), so that even the biggest giant isn't
	 * seen appearing by somebody who stands right at the fog there (user's wish). False if there is no place right now.
	 */
	constexpr float AcrossStart = 16.f;
	ANDROIDGAME2_API bool ChooseAcrossEntry(const FLakeTerrain& Terrain, FRandomStream& Rng, FWoodsEntry& Out);
	/** Flyers start no higher than this (metres; the fog is solid up to FLakeTerrain::FogSolidMetres) and climb to their own height on the way. */
	constexpr float FlyStartMaxHeight = 9.f;

	/** Day 6's trees come out of the fog all round the map instead (user's wish): number Turn (0, 1, 2...) of them, well spread whatever their
	 *  number, at the nearest free place to its own direction that is AroundMinDistance or more from the player. */
	constexpr float AroundMinDistance = 40.f;
	ANDROIDGAME2_API bool ChooseAroundEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, int32 Turn, FWoodsEntry& Out);

	/** How far either side of straight across the lake a spawn may be (radians, round the lake). */
	constexpr float AcrossSpread = 0.6f;

	/** Besides the forest spawns, a snake climbs out of the lake every 2 minutes - but only while the player stands on
	 *  the ground (not swimming, jumping or falling); otherwise it waits for that. */
	struct FLakeSnakeClock
	{
		static constexpr float Interval = 120.f;
		float Time = 0.f;
		bool Tick(float DeltaSeconds, bool bPlayerOnGround)
		{
			Time = FMath::Min(Time + DeltaSeconds, Interval);
			if (Time >= Interval && bPlayerOnGround)
			{
				Time = 0.f;
				return true;
			}
			return false;
		}
	};
	/** At night on the Lake map a giant mosquito comes every 1.5-3 minutes (a fresh random wait each time), flying in
	 *  from the forest across the lake like the other spawns. The clock only runs while it is night. */
	struct FNightMosquitoClock
	{
		static constexpr float MinInterval = 90.f;
		static constexpr float MaxInterval = 180.f;
		float Time = 0.f;
		/** Seconds until the next one (rolled by Tick on first use and after each mosquito). */
		float Wait = -1.f;
		bool Tick(float DeltaSeconds, bool bNight, FRandomStream& Rng)
		{
			if (Wait < 0.f)
			{
				Wait = Rng.FRandRange(MinInterval, MaxInterval);
			}
			if (!bNight)
			{
				return false;
			}
			Time += FMath::Max(DeltaSeconds, 0.f);
			if (Time >= Wait)
			{
				Time = 0.f;
				Wait = Rng.FRandRange(MinInterval, MaxInterval);
				return true;
			}
			return false;
		}
	};

	/** Where it comes up: this far out in the water (metres) from the shore point nearest the player (map metres). */
	constexpr float LakeSnakeOffshore = 6.f;
	inline FVector2D LakeSnakeSpawn(const FLakeTerrain& Terrain, const FVector2D& PlayerXY)
	{
		float Theta = 0.f;
		Terrain.ShoreDistance(PlayerXY.X, PlayerXY.Y, &Theta);
		return Terrain.PointAt(Theta, -LakeSnakeOffshore);
	}
}
