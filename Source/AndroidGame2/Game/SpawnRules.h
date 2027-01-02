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
	Crocodile, // the Lake's very last enemy, out of the lake (ACrocodileEnemy)
	Count
};

/** Where in the fog round the Lake an enemy of the waves comes out (SpawnRules::ChooseEntry). */
enum class ESpawnFrom : uint8
{
	Start,         // across the lake from the starting point, wherever the player is
	AllRound,      // all round the map, well spread
	Player,        // of every 5 four from the fog near the player, one across the lake from them (SpawnRules::FCloseShare)
	PlayerAcross,  // across the lake from the player
	PlayerClose,   // from the fog near the player
	PlayerNearest, // from the fog nearest to the player
	AcrossFive,    // five at a time, one at each of five places across the lake from the starting point (SpawnRules::FiveAcross)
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
	/** A snake's health goes by its length (user's wish): 6 m = a spear creature's, 4 m = 1/3 less, 9 m = 1/2 more, in between in between. */
	inline float SnakeHealth(float LengthMetres) { return SpearCreatureHealth * FMath::Clamp(LengthMetres, SnakeMinLength, SnakeMaxLength) / 6.f; }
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
		bool Tick(EEnemyKind Kind, int32 Alive, float DeltaSeconds)
		{
			const FKindSpec& S = Spec(Kind);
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
	 * Every enemy that comes onto the Lake map (the last day's bosses too; not where ESpawnFrom says otherwise, nor the lake's own snake) comes from across the
	 * lake from the STARTING POINT, wherever the player is (user's wish; within ~35 degrees of straight across). It starts this far
	 * (metres) past the boundary: 9 m behind the last, solid fog sheet (FLakeTerrain::FogDepth), so that even the biggest giant isn't
	 * seen appearing by somebody who stands right at the fog there (user's wish). False if there is no place right now.
	 */
	constexpr float AcrossStart = 16.f;
	ANDROIDGAME2_API bool ChooseAcrossEntry(const FLakeTerrain& Terrain, FRandomStream& Rng, FWoodsEntry& Out);
	/** The same across the lake from somebody at FromXY. */
	ANDROIDGAME2_API bool ChooseAcrossEntry(const FLakeTerrain& Terrain, const FVector2D& FromXY, FRandomStream& Rng, FWoodsEntry& Out);
	/** Mission 10 (ESpawnFrom::AcrossFive, user's wish): five places across the lake from the starting point, as far apart as the free ones there allow, always the
	 *  same; its enemies walk out of the fog side by side, one at each, the next five FiveSeconds later (or once there is room for five again). */
	constexpr int32 FivePlaces = 5;
	constexpr float FiveSeconds = 1.5f;
	ANDROIDGAME2_API TArray<FWoodsEntry> FiveAcross(const FLakeTerrain& Terrain);
	/** Flyers start no higher than this (metres; the fog is solid up to FLakeTerrain::FogSolidMetres) and climb to their own height on the way. */
	constexpr float FlyStartMaxHeight = 9.f;

	/** Day 6's last waves (ESpawnFrom::AllRound) come out of the fog all round the map instead (user's wish): number Turn (0, 1, 2...) of them, well spread whatever their
	 *  number, at the nearest free place to its own direction that is AroundMinDistance or more from the player. */
	constexpr float AroundMinDistance = 40.f;
	ANDROIDGAME2_API bool ChooseAroundEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, int32 Turn, FWoodsEntry& Out);

	/** Out of the fog near the player, from any side with a clear run to them: this far (metres) away, or the nearest there is beyond that
	 *  (it is ~90 m from the yard). bNearest: as near as it gets, but at least AroundMinDistance away. False if there is none within CloseGiveUp, e.g. with
	 *  the player inside the house or the lake castle. */
	constexpr float CloseMin = 60.f;
	constexpr float CloseMax = 80.f;
	constexpr float CloseGiveUp = 110.f;
	ANDROIDGAME2_API bool ChooseCloseEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, bool bNearest, FRandomStream& Rng, FWoodsEntry& Out);
	/** ESpawnFrom::Player: whose turn it is. Of every CloseOf all but one come from the fog near the player (80%, user's wish); which one doesn't is random. */
	constexpr int32 CloseOf = 5;
	struct FCloseShare
	{
		ESpawnFrom Next(FRandomStream& Rng)
		{
			if (Turn == 0)
			{
				Across = Rng.RandRange(0, CloseOf - 1);
			}
			const bool bAcross = Turn == Across;
			Turn = (Turn + 1) % CloseOf;
			return bAcross ? ESpawnFrom::PlayerAcross : ESpawnFrom::PlayerClose;
		}

	private:
		int32 Turn = 0, Across = 0;
	};
	/** A place for an enemy that comes From there (not ESpawnFrom::Player: FCloseShare says which of the two); none near the player: across the lake from
	 *  them. CameAround counts those from all round the map (or from the five places). */
	ANDROIDGAME2_API bool ChooseEntry(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, ESpawnFrom From, int32& CameAround, FRandomStream& Rng, FWoodsEntry& Out);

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
