#pragma once

#include "CoreMinimal.h"
#include "Game/LevelPlan.h"

/**
 * TEST mode (main menu): choose any count (0 to whatever) of every enemy kind and fight ONLY those in a totally plain
 * flat square arena (no lake, grass, fog, trees, rocks, house, pickups, snakes or allies). Plain C++ (unit tested).
 */
namespace TestRules
{
	/** Half the side of the plain square (metres); invisible boundary stands at +-ArenaHalfMetres. */
	constexpr float ArenaHalfMetres = 60.f;
	/** Starting euros in Test mode so any weapon / upgrade can be bought in the shop. */
	constexpr int32 StartingEuros = 200000;
	/** Practical upper bound per enemy type to avoid integer overflow on huge typed numbers. */
	constexpr int32 MaxCount = 9999;

	struct FEnemyOption
	{
		const TCHAR* Key;
		const TCHAR* Label;
		EEnemyKind Kind;
		EEnemyVariant Variant;
	};

	/** The 8 level enemies, then the user's Meshy enemies of Dec 2026 (slime, anaconda, mosquito, twisted tree). */
	constexpr int32 NumOptions = 12;
	ANDROIDGAME2_API const FEnemyOption& Option(int32 Index);

	/** Chosen counts for each of the NumOptions enemy types (0 or more). */
	struct ANDROIDGAME2_API FTestConfig
	{
		int32 Counts[NumOptions] = {};

		int32 Get(int32 Index) const { return Index >= 0 && Index < NumOptions ? Counts[Index] : 0; }
		void Set(int32 Index, int32 Value);
		void Adjust(int32 Index, int32 Delta) { Set(Index, Get(Index) + Delta); }
		void Clear();
		int32 Total() const;

		/** Comma-separated counts for map URL options (?TestCounts=...). */
		FString ToOptionString() const;
		static FTestConfig FromOptionString(const FString& Str);
	};

	/** One concrete enemy placement in the plain square. */
	struct FTestSpawn
	{
		EEnemyKind Kind = EEnemyKind::Spear;
		EEnemyVariant Variant = EEnemyVariant::Normal;
		FVector2D XY = FVector2D::ZeroVector;
		float FlyHeightMetres = 0.f;
		bool bFlyerClimbsBack = true;
	};

	/** Spread Count spawn points inside the square, away from PlayerXY; small counts line up ahead of FacingYawDeg. */
	ANDROIDGAME2_API TArray<FVector2D> SpawnPositions(int32 Count, const FVector2D& PlayerXY, float FacingYawDeg, FRandomStream& Rng);

	/** Concrete spawns matching Config exactly (no extra enemies, no flyer passengers). */
	ANDROIDGAME2_API TArray<FTestSpawn> BuildSpawns(const FTestConfig& Config, const FVector2D& PlayerXY, float FacingYawDeg, FRandomStream& Rng);
}
