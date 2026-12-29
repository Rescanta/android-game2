#pragma once

#include "CoreMinimal.h"
#include "Enemy/CreatureBrain.h"
#include "Game/SpawnRules.h"

/**
 * Stronger / faster takes on the spear creature, for the big waves (plain data, unit tested):
 *  - Brute ("very strong"): 1.45x as big, 15x the health, hits 2.5x as hard; runs as fast as the player walks and walks on
 *    while it attacks (user's wish).
 *  - Runner ("very fast and weak"): 0.75x as big, 30% of the health, twice as fast, quick attacks at a run.
 */
enum class EEnemyVariant : uint8 { Normal, Brute, Runner };

namespace VariantRules
{
	/** Its run (cm/s): the player's walk (AFPSCharacter::WalkSpeed); just what a body 1.45x as big does by nature (the square
	 *  root of its size). */
	constexpr float BruteRunSpeed = 770.f;
	constexpr float RunnerRunSpeed = 1386.f;
	inline float Scale(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 1.45f : V == EEnemyVariant::Runner ? 0.75f : 1.f; }
	inline float HealthFactor(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 15.f : V == EEnemyVariant::Runner ? 0.3f : 1.f; }
	/** Walk and run x this (FCreatureBrain::WalkSpeed / ChaseSpeed). */
	inline float SpeedFactor(EEnemyVariant V) { return (V == EEnemyVariant::Brute ? BruteRunSpeed : V == EEnemyVariant::Runner ? RunnerRunSpeed : FCreatureBrain::ChaseSpeed) / FCreatureBrain::ChaseSpeed; }
	inline float DamageFactor(EEnemyVariant V) { return V == EEnemyVariant::Brute ? 2.5f : 1.f; }
}

/** One thing to spawn: a single enemy, or a group of 3 flyers whose lowest carries a passenger (spear creature or snake). */
struct FSpawnUnit
{
	EEnemyKind Kind = EEnemyKind::Spear;
	EEnemyVariant Variant = EEnemyVariant::Normal;
	int32 Count = 1;
	/** Flyers: what the lowest of the group carries (EEnemyKind::Count = nothing). */
	EEnemyKind Passenger = EEnemyKind::Count;
	/** Comes out of the fog anywhere round the lake (SpawnRules::ChooseAroundEntry), not only across it from the starting point. */
	bool bAround = false;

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
	 *  at set times (SpawnRules::OpeningSpawns). */
	bool bOpening = false;
	/** The next wave comes once this many or fewer of the enemies are left (0 = all dead). */
	int32 NextAt = 0;
	/** While this is the newest wave no more than so many enemies of the waves live at once, the others wait (0 = no limit). */
	int32 MaxAlive = 0;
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
	/** The Meshy fighter fights on the far side of the lake this level (FLakeAllies; set by the game mode). */
	bool bFighter = false;
	/** True for levels the user wrote down; false = computed from the old 7-minute spawns. */
	bool bCustom = false;
	/** Archers holding the hut on chicken legs (HutArcherRules), on top of the waves. */
	int32 HutArchers = 0;
	/** The waves come round again and again until something else ends the day (the last day: its main enemy's death). */
	bool bEndless = false;

	/** All to be killed: the waves and the hut's archers. */
	int32 Total() const;
	/** How many of a kind (and variant) are to be killed, passengers included (the waves only). */
	int32 CountOf(EEnemyKind Kind, EEnemyVariant Variant = EEnemyVariant::Normal) const;
	/** "40 enemies with spears", "12 flying enemies", ... (only what the level holds, biggest first). */
	TArray<FString> ObjectiveLines() const;
	/** The whole objective in one line: "Kill 40 enemies with spears" / "Kill 45 enemies with spears, 13 archers". */
	FString ObjectiveText() const;
	int32 NumBigWaves() const;
	/** "the next comes when 6 or fewer are left, from wave 4 on when all are dead" (FWave::NextAt). */
	FString NextWaveText() const;
};

/**
 * The two allies who help for one mission each: the fighter (AAllyFighter) and the machine gunner (AAllyGunner), each in a random one of
 * missions 5-8, never the same, and on no other (user's wish). Drawn at every new game and kept in the save.
 */
struct ANDROIDGAME2_API FLakeAllies
{
	static constexpr int32 First = 5, Last = 8;
	int32 FighterMission = 0;
	int32 GunnerMission = 0;

	/** False for saves from before they were drawn: draw them now. */
	bool IsSet() const { return FighterMission >= First && FighterMission <= Last && GunnerMission >= First && GunnerMission <= Last && FighterMission != GunnerMission; }
	static FLakeAllies Draw(FRandomStream& Rng);
	bool FighterHelps(int32 Level) const { return Level == FighterMission; }
	/** All level long. Once he has fallen he is gone for the rest of that play, until one starts again from day 1. */
	bool GunnerHelps(int32 Level, bool bFallen = false) const { return !bFallen && Level == GunnerMission; }
};

/** How levels are made (plain C++, unit tested). */
namespace LevelPlans
{
	/** Last day of the Lake campaign (day 12 has the giant with the bow, then the brute with the axe, then the crocodile (FLakeFinale)). */
	constexpr int32 MaxLakeDays = 12;
	/** Every enemy of every mode (bosses too) has this many times the health written in its rules, on the Lake days that much
	 *  again (user's wish; ALakeGameMode::EnemyHealthFactor, AEnemyBase::ApplyDifficultyHealth). */
	constexpr float EnemyHealthFactor = 1.5f;
	constexpr float LakeHealthFactor = EnemyHealthFactor * 1.5f;
	/** Levels 1-8 are the user's own list, wave by wave (Custom); 9-11 are computed; the last day is Custom too. */
	constexpr int32 ListedLevels = 8;
	/** Computed levels come in waves of this many. */
	constexpr int32 WaveSize = 10;
	/** Every 3rd wave of a computed level is a big one (BigWave). */
	constexpr int32 BigWaveEvery = 3;
	/** No computed level has more waves than this, the big ones included. */
	constexpr int32 MaxWaves = 6;
	/** A computed level holds what used to come in a 7-minute level: spawns stopped 2 minutes before its end. */
	constexpr float SpawnWindowSeconds = 420.f - 120.f;
	constexpr int32 FighterShells = 58;
	/** The old day whose enemies a computed level has. */
	inline int32 OldDay(int32 Level) { return FMath::Max(1, Level - 3); }

	/** How many of a kind came (at most) in the old 7-minute level: the ones placed at the start plus every reinforcement
	 *  in SpawnWindowSeconds (the old SpawnRules clocks, as if each was killed at once). Never snakes (they come on their
	 *  own). */
	ANDROIDGAME2_API int32 SevenMinuteCount(EEnemyKind Kind, int32 OldDay);
	/** The big wave: lots of flyers (carrying spear creatures and snakes), brutes, runners and walking trees. */
	ANDROIDGAME2_API FWave BigWave();
	/** Groups in exactly this order, cut into waves of WaveSize (a flyer group is never split). */
	ANDROIDGAME2_API TArray<FWave> InOrder(const TArray<FSpawnUnit>& Groups, int32 Size = WaveSize);
	/**
	 * Waves in the user's shorthand: "8 3y, 1z 9y, 20t2 1a": waves apart by commas, in each how many of what: just a number = with a spear,
	 * x archer, y flyer, z giant, t1 walking tree, t2 twisted tree, a golden anaconda, e brute, s spider. The kinds of a wave are mixed evenly.
	 */
	ANDROIDGAME2_API TArray<FWave> Parse(const TCHAR* List);
	/** Every three flyers carry somebody: every other group one of the spear creatures of its own wave (while there are any), the rest a
	 *  snake (one enemy more). Group counts them through the whole level. */
	ANDROIDGAME2_API void AddPassengers(FWave& Wave, int32& Group);
	/** The user's own levels; false when the level is not one of them. */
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
 * comes once no more than FWave::NextAt enemies are left (0: every one is placed and dead), however long that takes, and then at once (user's wish). The
 * level is won when all are dead.
 */
struct ANDROIDGAME2_API FWaveRun
{
	FLevelPlan Plan;
	/** Which wave (-1 = not started); past the end of Plan.Waves on an endless day, which starts them over. */
	int32 Wave = -1;
	int32 Killed = 0;
	/** Killed since this wave began. */
	int32 KilledInWave = 0;
	/** Seconds since this wave began. */
	float WaveElapsed = 0.f;

	void Start(const FLevelPlan& InPlan);
	void Tick(float DeltaSeconds) { WaveElapsed += Wave >= 0 ? DeltaSeconds : 0.f; }
	/** True when the next wave should be placed now (Wave moves on to it). AliveCounted = living enemies of the plan,
	 *  Queued = those still waiting to be placed. */
	bool Advance(int32 AliveCounted, int32 Queued);
	bool Advance(int32 AliveCounted, bool) = delete;
	/** There is room for this group now (FWave::MaxAlive). */
	bool CanPlace(const FSpawnUnit& Unit, int32 AliveCounted) const;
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
	/** The minimap shows the enemies once this many or fewer of a wave are left, and all through day 1's opening wave. */
	static constexpr int32 RevealMaxLeft = 3;
	bool RevealsEnemies(int32 AliveCounted, bool bQueueEmpty) const
	{
		return Wave >= 0 && ((bQueueEmpty && AliveCounted <= RevealMaxLeft) || (Current() && Current()->bOpening));
	}
};
