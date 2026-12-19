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
		};
		return Specs[FMath::Clamp(int32(Kind), 0, int32(EEnemyKind::Count) - 1)];
	}

	/**
	 * Day 1 is gentler at the start: no flyers in the first wave, the first group of 3 comes 3 minutes in (then the
	 * normal flyer clock takes over), and a giant arrives every 5 minutes whether the last one is still alive or not
	 * (one at the start as on every day). Other days use Spec() as is.
	 */
	constexpr float Day1FirstFlyers = 180.f;
	constexpr float Day1GiantEvery = 300.f;
	inline int32 InitialCount(EEnemyKind Kind, int32 Day)
	{
		return Day == 1 && Kind == EEnemyKind::Flyer ? 0 : Spec(Kind).Initial;
	}
	/** Whether the kind's normal clock (Spec().Interval, only below MaxAlive) runs at this many seconds into the day. */
	inline bool UsesNormalClock(EEnemyKind Kind, int32 Day, float Elapsed)
	{
		if (Day != 1)
		{
			return true;
		}
		if (Kind == EEnemyKind::Giant)
		{
			return false;
		}
		return Kind != EEnemyKind::Flyer || Elapsed >= Day1FirstFlyers;
	}
	/** Timed arrivals (groups) whose moment falls in (ElapsedBefore, ElapsedAfter] seconds into the day. */
	inline int32 ScheduledGroups(EEnemyKind Kind, int32 Day, float ElapsedBefore, float ElapsedAfter)
	{
		if (Day != 1 || ElapsedAfter <= ElapsedBefore)
		{
			return 0;
		}
		if (Kind == EEnemyKind::Flyer)
		{
			return ElapsedBefore < Day1FirstFlyers && ElapsedAfter >= Day1FirstFlyers ? 1 : 0;
		}
		if (Kind == EEnemyKind::Giant)
		{
			const int32 Before = ElapsedBefore < 0.f ? -1 : FMath::FloorToInt(ElapsedBefore / Day1GiantEvery);
			const int32 After = FMath::FloorToInt(ElapsedAfter / Day1GiantEvery);
			return FMath::Max(0, After - FMath::Max(Before, 0));
		}
		return 0;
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
	inline int32 GroupToSpawn(EEnemyKind Kind, int32 Alive)
	{
		const FKindSpec& S = Spec(Kind);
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

	/**
	 * A spawn point inside the dense forest edge on the far side of the lake from the player, out of the
	 * player's view (not within ~55 degrees of where they look). Returns false if nothing suitable was found.
	 */
	ANDROIDGAME2_API bool ChooseSpawn(const FLakeTerrain& Terrain, const FVector2D& PlayerXY, const FVector2D& PlayerForward, FRandomStream& Rng, FVector2D& OutXY);

	/** True if P is a valid spawn: inside the boundary but in the forest band, far enough and not in view. */
	ANDROIDGAME2_API bool IsValidSpawn(const FLakeTerrain& Terrain, const FVector2D& P, const FVector2D& PlayerXY, const FVector2D& PlayerForward);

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
	/** Where it comes up: this far out in the water (metres) from the shore point nearest the player (map metres). */
	constexpr float LakeSnakeOffshore = 6.f;
	inline FVector2D LakeSnakeSpawn(const FLakeTerrain& Terrain, const FVector2D& PlayerXY)
	{
		float Theta = 0.f;
		Terrain.ShoreDistance(PlayerXY.X, PlayerXY.Y, &Theta);
		return Terrain.PointAt(Theta, -LakeSnakeOffshore);
	}
}
