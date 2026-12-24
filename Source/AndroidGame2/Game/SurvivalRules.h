#pragma once

#include "CoreMinimal.h"

/**
 * SURVIVAL mode (main menu): a flat square field in fog, the player in the middle, WAVES of 6 spear creatures that
 * only fight up close, coming from in front of the player, spread out. Each wave has 10% more health and 1% more damage
 * (at least +1) than the one before. After every wave: +5% health and the shop. Highscore = creatures killed. Plain
 * C++ (tests). (The code counts waves in the level number, FDayClock::Day.)
 */
namespace SurvivalRules
{
	/** Half the side of the square field (metres); the invisible wall stands there. */
	constexpr float ArenaHalfMetres = 60.f;
	constexpr int32 GroupSize = 6;
	/** The shop opens after every wave. */
	constexpr int32 ShopEvery = 1;
	/** Health back after each wave (fraction of max health). */
	constexpr float HealAfterWave = 0.05f;
	/** A new survival game: a knife in hand and this much money in the start shop. */
	constexpr int32 StartingEuros = 20000;
	/** Saved survival games kept (separate from the lake's). */
	constexpr int32 MaxSaves = 2;
	/** Seconds from the last creature of a wave dying to the shop ("WAVE N CLEARED"). */
	constexpr float NextWaveDelay = 3.f;
	/** Base melee hit damages of a survival spear creature at level 1 (matches AEnemyCreature defaults). */
	constexpr float BaseStabDamage = 18.f;
	constexpr float BaseBashDamage = 10.f;

	/** Health multiplier of a level's group: x1.1 per level (level 1 = 1). */
	float HealthScale(int32 Level);
	/** A hit's damage at that level: +1% per level, at least +1 each level. */
	float Damage(float Base, int32 Level);
	/** The shop opens after this wave. */
	inline bool ShopAfter(int32 Level) { return Level > 0 && Level % ShopEvery == 0; }

	/**
	 * The fog: thin where the player starts (VisibleCentreMetres, 4x the old 20 m) within ClearRadiusMetres of the
	 * middle; moving away it thickens fast (by DenseFromMetres) to a fog where nothing can be seen (VisibleEdgeMetres).
	 * Clear for the first ClearFraction of the view distance.
	 */
	constexpr float VisibleCentreMetres = 80.f;
	constexpr float VisibleEdgeMetres = 3.f;
	constexpr float ClearRadiusMetres = 6.f;
	constexpr float DenseFromMetres = 16.f;
	constexpr float ClearFraction = 0.25f;
	/** How far one sees at (X, Y) metres from the centre. */
	float VisibleMetres(const FVector2D& XY);
	/** Exponential height fog settings for that view distance: start (cm) and FogDensity (UE units, 1/1000 per cm). */
	float FogStartCm(float VisibleM);
	float FogDensity(float VisibleM);

	/** Where the 6 of a wave appear: in front of the player (Forward = where they look), spread out in a wide arc
	 *  (~7 m apart: some to the left, some to the right, one further ahead), 21-31 m away, inside the field.
	 *  More than 6: further rows behind them; fewer: spread over the same arc. */
	TArray<FVector2D> GroupSpawn(const FVector2D& PlayerXY, const FVector2D& Forward, FRandomStream& Rng, int32 Count = GroupSize);

	/**
	 * The minimap shows the creatures blinking: they light up for BlinkOnSeconds every BlinkSeconds (the player's own
	 * dot always shows).
	 */
	constexpr float BlinkSeconds = 2.f;
	constexpr float BlinkOnSeconds = 0.6f;
	inline bool EnemiesBlinkOn(float Time) { return FMath::Fmod(FMath::Max(Time, 0.f), BlinkSeconds) < BlinkOnSeconds; }
}
