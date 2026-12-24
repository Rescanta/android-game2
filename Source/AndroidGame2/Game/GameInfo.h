#pragma once

#include "CoreMinimal.h"
#include "Game/LevelPlan.h"
#include "Player/Weapons.h"

/**
 * Data for the 3 INFO menu tables (plain C++, unit tested):
 *  1. Normal-mode waves: what enemies each wave of a level contains (direct from LevelPlans::Make).
 *  2. Survival waves: enemy health and damage at each wave (direct from SurvivalRules).
 *  3. Gun DPS: sustained DPS of every damaging weapon at each Damage upgrade level (only Damage leveled up).
 */
namespace GameInfo
{
	/** Distinct level templates in normal mode (levels 8+ share level 8's enemy composition). */
	constexpr int32 NumDistinctLevels = 9;

	struct FWaveInfoRow
	{
		int32 WaveNumber = 1;
		bool bBig = false;
		int32 Spear = 0;
		int32 Archer = 0;
		int32 Flyer = 0;
		int32 Giant = 0;
		int32 Snake = 0;
		int32 Brute = 0;
		int32 Runner = 0;
		int32 Tree = 0;
		int32 Total = 0;
	};

	struct FLevelWaveTable
	{
		int32 Level = 1;
		TArray<FWaveInfoRow> Rows;
		FWaveInfoRow Totals;
		FString Note;
	};

	/** Table 1: every wave of Level (1..8+) and its exact enemy breakdown (including flyer passengers). */
	ANDROIDGAME2_API FLevelWaveTable WaveTableForLevel(int32 Level, float Scale = 1.f);

	struct FSurvivalWaveRow
	{
		int32 Wave = 1;
		int32 Enemies = 6;
		float Health = 100.f;
		float StabDamage = 18.f;
		float BashDamage = 10.f;
		bool bShopAfter = false;
	};

	/** Table 2: survival enemy stats at a given wave (1-based) or a range of waves. */
	ANDROIDGAME2_API FSurvivalWaveRow SurvivalWave(int32 Wave, float Scale = 1.f);
	ANDROIDGAME2_API TArray<FSurvivalWaveRow> SurvivalTable(int32 StartWave, int32 Count, float Scale = 1.f);

	/** Table 3: weapon DPS with ONLY Damage upgraded to DamageLevel (0 = unupgraded). */
	ANDROIDGAME2_API float ShotDamageAtLevel(EWeapon Weapon, int32 DamageLevel);
	/** Time (seconds) to fire one full magazine and reload (or one melee swing) at base fire rate and reload speed. */
	ANDROIDGAME2_API float BaseCycleSeconds(EWeapon Weapon);
	/** Sustained DPS (including reload) at DamageLevel (only Damage leveled up). */
	ANDROIDGAME2_API float SustainedDps(EWeapon Weapon, int32 DamageLevel);
	/** All damaging weapons in display order (guns, melee, explosives). */
	ANDROIDGAME2_API const TArray<EWeapon>& DpsWeapons();
}
