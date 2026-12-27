#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalRules.h"
#include "Player/Weapons.h"

/**
 * Pure-C++ gameplay rules for SURVIVAL 2 (the shattered ruined arena from the user's video):
 *  - 6 spear enemies spawn each wave.
 *  - Shop opens BEFORE wave 1 AND AFTER EVERY wave.
 *  - Starting money is 0 EUR (start with Handgun/Pistol + Knife, earn 100 EUR per kill).
 *  - No allies allowed (cannot hire soldier, no fighter or gunner).
 *  - Record = most enemies killed in one run (BestSurvival2Kills).
 */
namespace Survival2Rules
{
	/** 6 spear enemies per wave. */
	constexpr int32 GroupSize = 6;
	/** Starting money is 0 EUR (unlike Survival 1's 20000 EUR). */
	constexpr int32 StartingEuros = 0;
	/** Short beat after killing the 6th enemy before the shop opens. */
	constexpr float WaveClearDelay = 2.0f;

	/** Starting loadout: Handgun (Pistol, in hand) + Knife, two free slots for shop weapons. */
	inline FArsenal StartingArsenal()
	{
		FArsenal A = FArsenal::Empty();
		A.SetSlot(0, EWeapon::Pistol);
		A.SetSlot(1, EWeapon::Knife);
		A.SelectSlot(0);
		return A;
	}

	/** Shop opens before Wave 1 AND after EVERY wave (Wave 1, 2, 3...). */
	inline bool ShopBeforeWave1() { return true; }
	inline bool ShopAfter(int32 Wave) { return Wave >= 1; }
	/** No allies ever in Survival 2. */
	inline bool AllowsAllies() { return false; }

	/** Wave scaling: +10% HP and +1% damage (min +1) per wave (Wave 1 = 1x base). */
	inline float HealthScale(int32 Wave) { return SurvivalRules::HealthScale(Wave); }
	inline float Damage(float Base, int32 Wave) { return SurvivalRules::Damage(Base, Wave); }

	/**
	 * Where the 6 spear enemies of a wave spawn inside the circular ruined pit (metres):
	 * spread around the far rim (R = 23..32 m), at least 16 m from the player, clear of cover slabs.
	 */
	ANDROIDGAME2_API TArray<FVector2D> WaveSpawns(const FVector2D& PlayerXY, FRandomStream& Rng, int32 Count = GroupSize);
	/** Multiplayer: the same, at least MinMetres from every one of Players. */
	ANDROIDGAME2_API TArray<FVector2D> WaveSpawns(const TArray<FVector2D>& Players, float MinMetres, FRandomStream& Rng, int32 Count = GroupSize);
}
