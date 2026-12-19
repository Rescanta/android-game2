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
	};

	inline const FKindSpec& Spec(EEnemyKind Kind)
	{
		static const FKindSpec Specs[int32(EEnemyKind::Count)] = {
			{ TEXT("Spear creature"), 3, 8, 7.f },
			{ TEXT("Archer"), 3, 3, 30.f },
			{ TEXT("Snake"), 1, 2, 60.f },
			{ TEXT("Giant"), 1, 1, 300.f },
			{ TEXT("Flyer"), 1, 10, 30.f },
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
	inline float RandomGiantHeight(FRandomStream& Rng) { return Rng.FRandRange(GiantMinHeight, GiantMaxHeight); }
	inline float GiantHealth(float HeightMetres)
	{
		const float A = FMath::Clamp((HeightMetres - GiantMinHeight) / (GiantMaxHeight - GiantMinHeight), 0.f, 1.f);
		return SpearCreatureHealth * FMath::Lerp(20.f, 55.f, A);
	}
	/** Each flyer keeps its own height above the ground / water: random, 4 to 22 m. */
	constexpr float FlyMinHeight = 4.f;
	constexpr float FlyMaxHeight = 22.f;
	inline float RandomFlyHeight(FRandomStream& Rng) { return Rng.FRandRange(FlyMinHeight, FlyMaxHeight); }
	/** 1 in 3 flyers climb back up after each swoop; the others stay down and keep attacking. */
	constexpr int32 FlyClimberOneIn = 3;
	inline bool RandomFlyClimbsBack(FRandomStream& Rng) { return Rng.RandRange(1, FlyClimberOneIn) == 1; }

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
}
