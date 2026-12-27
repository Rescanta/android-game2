#pragma once

#include "CoreMinimal.h"
#include "Game/SpawnRules.h"

/**
 * Stronger / faster takes on the spear creature, for the big waves (plain data, unit tested):
 *  - Brute ("very strong"): 1.45x as big, 15x the health, hits 2.5x as hard, a little slower.
 *  - Runner ("very fast and weak"): 0.75x as big, 30% of the health, 1.8x as fast, a quarter of the damage (spear throw too; user's wish).
 */
enum class EEnemyVariant : uint8 { Normal, Brute, Runner };

namespace VariantRules
{
	/** The plain spear creature: 10% slower than FCreatureBrain's speeds (user's wish, Dec 2026), so the player outwalks it. */
	constexpr float NormalSpeedFactor = 0.9f;
	inline float Scale(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 1.45f : V == EEnemyVariant::Runner ? 0.75f : 1.f; }
	inline float HealthFactor(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 15.f : V == EEnemyVariant::Runner ? 0.3f : 1.f; }
	inline float SpeedFactor(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 0.8f : V == EEnemyVariant::Runner ? 1.8f : NormalSpeedFactor; }
	inline float DamageFactor(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 2.5f : V == EEnemyVariant::Runner ? 0.25f : 1.f; }
}

/** One thing to spawn: a single enemy, or a group of 3 flyers whose lowest carries a passenger (spear creature or snake). */
struct FSpawnUnit
{
	EEnemyKind Kind = EEnemyKind::Spear;
	EEnemyVariant Variant = EEnemyVariant::Normal;
	int32 Count = 1;
	/** Flyers: what the lowest of the group carries (EEnemyKind::Count = nothing). */
	EEnemyKind Passenger = EEnemyKind::Count;

	bool HasPassenger() const { return Passenger != EEnemyKind::Count; }
	/** Enemies to kill in it, passenger included. */
	int32 Enemies() const { return Count + (HasPassenger() ? 1 : 0); }
};

struct FWave
{
	TArray<FSpawnUnit> Units;
	/** Every 3rd wave of a computed level: many more and much harder enemies, and the machine gunner comes to help. */
	bool bBig = false;
	/** Day 1's first wave: already on the map when the player can first move, walking up from far enough away to arrive
	 *  at set times (SpawnRules::OpeningSpawns), and the next wave waits until every one of them is dead
	 *  and FWaveRun::AfterOpeningSeconds more have passed. */
	bool bOpening = false;
	int32 Enemies() const
	{
		int32 N = 0;
		for (const FSpawnUnit& U : Units)
		{
			N += U.Enemies();
		}
		return N;
	}
};

/** What a level holds: its waves in order (when each comes: FWaveRun). Snakes from the forest and the
 *  lake come on their own as always and are not part of it. */
struct ANDROIDGAME2_API FLevelPlan
{
	int32 Level = 1;
	TArray<FWave> Waves;
	/** The Meshy fighter fights on the far side of the lake this level (level 4). */
	bool bFighter = false;
	/** True for levels the user wrote down (an exact order of groups); false = computed from the old 7-minute spawns. */
	bool bCustom = false;
	/** Archers holding the hut on chicken legs (HutArcherRules, days 2-11), on top of the waves. */
	int32 HutArchers = 0;
	/** Spiders of a night day (NightSpiderRules), on top of the waves. */
	int32 NightSpiders = 0;
	/** ... after them walking trees, then twisted trees. */
	int32 NightWalkingTrees = 0;
	int32 NightTwistedTrees = 0;
	int32 NightExtras() const { return NightSpiders + NightWalkingTrees + NightTwistedTrees; }
	/** The waves come round again and again until something else ends the day (the last day: its main enemy's death). */
	bool bEndless = false;

	/** All to be killed: the waves, the hut's archers and the night's spiders and trees. */
	int32 Total() const;
	/** How many of a kind (and variant) are to be killed, passengers included (the waves only). */
	int32 CountOf(EEnemyKind Kind, EEnemyVariant Variant = EEnemyVariant::Normal) const;
	/** "40 enemies with spears", "12 flying enemies", ... (only what the level holds, biggest first). */
	TArray<FString> ObjectiveLines() const;
	/** The whole objective in one line: "Kill 40 enemies with spears" / "Kill 45 enemies with spears, 13 archers". */
	FString ObjectiveText() const;
	int32 NumBigWaves() const;
};

/** How levels are made (plain C++, unit tested). */
namespace LevelPlans
{
	/** Last day of the Lake campaign (day 12 has the giant with the bow, then the brute with the axe, then the crocodile (FLakeFinale)). */
	constexpr int32 MaxLakeDays = 12;
	/** On the Lake days every enemy (bosses too) has this many times its normal health (AEnemyBase::ApplyDifficultyHealth). */
	constexpr float LakeHealthFactor = 1.f; // (was 2, then 1.5; back to the original, user's wish)
	/** Computed levels come in waves of this many (a level with "2x spawn speed" in waves twice as big). */
	constexpr int32 WaveSize = 10;
	/** Day 1 opens with this many enemies with spears, before its waves (FWave::bOpening). */
	constexpr int32 OpeningEnemies = 4;
	/** ... and its second wave is a small one (user's wish); two of WaveSize follow. */
	constexpr int32 SecondWaveEnemies = 6;
	/** Every 3rd wave of a computed level is a big one (BigWave). */
	constexpr int32 BigWaveEvery = 3;
	/** No day has more waves than this, the big ones included (but the last day, whose waves never end). */
	constexpr int32 MaxWaves = 6;
	/** This day has one giant, the last enemy of its last wave. */
	constexpr int32 FirstGiantLevel = 2;
	/** This level's brutes come as plain spear creatures (user's wish). */
	constexpr int32 NoBruteLevel = 2;
	/** This level's big waves come without their walking trees (user's wish). */
	constexpr int32 NoTreeLevel = 2;
	/** A computed level holds what used to come in a 7-minute level: spawns stopped 2 minutes before its end. */
	constexpr float SpawnWindowSeconds = 420.f - 120.f;
	/** The machine gunner joins from the start of level 3 (and is gone at the start of level 4). */
	constexpr int32 GunnerLevel = 3;
	/** The old level 3 (now level 4): the fighter ally (58 shotgun shells), waves twice as big ("2x spawn speed"),
	 *  and one giant. */
	constexpr int32 FighterLevel = 4;
	constexpr int32 FighterShells = 58;

	/** A copy of level 4 with no allies (unless bought): no fighter, no machine gunner. */
	constexpr int32 NoAllyLevel = 5;
	/** Level 6 is level 7 again (the old day 4) with the machine gunner all level. */
	constexpr int32 GunnerCopyLevel = 6;
	/** The old day whose enemies a level has: levels 1-2 as before, then the old day 3 three times (levels 3, 4 and 5,
	 *  all the harder take: IsHard), the old day 4 twice (levels 6 and 7), old day 5 = level 8 and so on. */
	inline int32 OldDay(int32 Level)
	{
		return Level <= 2 ? FMath::Max(1, Level) : Level <= NoAllyLevel ? 3 : Level <= GunnerCopyLevel + 1 ? 4 : Level - 3;
	}
	/** Levels 3-5: the old day 3 made harder (waves twice as big, one extra giant); the fighter only on level 4. */
	inline bool IsHard(int32 Level) { return Level >= 3 && Level <= NoAllyLevel; }
	/** The machine gunner (watching the player's back) is there all level on every 3rd level: 3, 6, 9, 12...
	 *  Once he has fallen he is gone for the rest of that play, until one starts again from day 1. */
	constexpr int32 GunnerEvery = 3;
	inline bool GunnerHelps(int32 Level, bool bFallen = false) { return !bFallen && Level > 0 && Level % GunnerEvery == 0; }
	inline int32 WaveSizeFor(int32 Level) { return IsHard(Level) ? WaveSize * 2 : WaveSize; }

	/** How many of a kind came (at most) in the old 7-minute level: the ones placed at the start plus every reinforcement
	 *  in SpawnWindowSeconds (the old SpawnRules clocks, as if each was killed at once). Never snakes (they come on their
	 *  own). */
	ANDROIDGAME2_API int32 SevenMinuteCount(EEnemyKind Kind, int32 OldDay);
	/** The big wave: lots of flyers (carrying spear creatures and snakes), brutes, runners and walking trees. */
	ANDROIDGAME2_API FWave BigWave();
	/** Groups in exactly this order, cut into waves of WaveSize (a flyer group is never split). */
	ANDROIDGAME2_API TArray<FWave> InOrder(const TArray<FSpawnUnit>& Groups, int32 Size = WaveSize);
	/** The user's own levels (exact groups in order); false when the level is not one of them. */
	ANDROIDGAME2_API bool Custom(int32 Level, FLevelPlan& Out);
	ANDROIDGAME2_API FLevelPlan Make(int32 Level);
	/** The same waves with Scale x as many enemies in each (never none), the same mix in the same order (the main menu's
	 *  ENEMY COUNT, FGameSettings::EnemyCountScale). */
	ANDROIDGAME2_API FLevelPlan Scaled(const FLevelPlan& Plan, float Scale);
	/** "enemy with a spear" / "enemies with spears" etc. */
	ANDROIDGAME2_API FString Name(EEnemyKind Kind, EEnemyVariant Variant, int32 Count);
}

/**
 * A level being played (plain C++, unit tested): which wave is on, how many of its enemies were killed. The next wave
 * comes once every enemy of the waves so far is dead, or once EarlyNextWaveSeconds have passed since this one began and
 * at most EarlyNextWaveMaxRemaining of them live (all of it placed in both cases). Those left stay and count towards the
 * next wave's limit too, so never more than that many + one wave are alive. After an opening wave (FWave::bOpening) the
 * next one never comes early, but AfterOpeningSeconds after its last enemy died. The level is won when all are dead.
 */
struct ANDROIDGAME2_API FWaveRun
{
	FLevelPlan Plan;
	/** Which wave (-1 = not started); past the end of Plan.Waves on an endless day, which starts them over. */
	int32 Wave = -1;
	int32 Killed = 0;
	/** Killed since this wave began (below 0 = enemies left over from the waves before, to be killed first). */
	int32 KilledInWave = 0;
	/** Seconds since this wave began. */
	float WaveElapsed = 0.f;
	/** WaveElapsed when the last enemy of the opening wave was found dead (-1 = some still live). */
	float OpeningClearedAt = -1.f;
	/** The quiet between the opening wave's last death and the next wave. */
	static constexpr float AfterOpeningSeconds = 20.f;
	static constexpr float EarlyNextWaveSeconds = 40.f;
	static constexpr int32 EarlyNextWaveMaxRemaining = 4;

	void Start(const FLevelPlan& InPlan);
	void Tick(float DeltaSeconds) { WaveElapsed += Wave >= 0 ? DeltaSeconds : 0.f; }
	/** True when the next wave should be placed now (Wave moves on to it). AliveCounted = living enemies of the plan,
	 *  bQueueEmpty = nothing of the current wave still waiting to be placed. */
	bool Advance(int32 AliveCounted, bool bQueueEmpty);
	bool IsComplete(int32 AliveCounted, bool bQueueEmpty) const;
	const FWave* Current() const
	{
		const int32 I = Plan.bEndless && Plan.Waves.Num() > 0 && Wave >= 0 ? Wave % Plan.Waves.Num() : Wave;
		return Plan.Waves.IsValidIndex(I) ? &Plan.Waves[I] : nullptr;
	}
	bool IsBigWave() const { return Current() && Current()->bBig; }
	int32 Total() const { return Plan.Total(); }
	/** Enemies of the level (endless: of this wave) still to kill (placed or not). */
	int32 Remaining() const
	{
		return Plan.bEndless ? FMath::Max(0, (Current() ? Current()->Enemies() : 0) - KilledInWave) : FMath::Max(0, Total() - Killed);
	}
	void OnKilled()
	{
		Killed = Plan.bEndless ? Killed + 1 : FMath::Min(Killed + 1, Total());
		++KilledInWave;
	}
	/** The minimap shows the enemies once fewer than this are left to kill, and all through day 1's opening wave. */
	static constexpr int32 RevealBelow = 4;
	bool RevealsEnemies() const { return Wave >= 0 && (Remaining() < RevealBelow || (Current() && Current()->bOpening)); }
};
