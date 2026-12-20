#pragma once

#include "CoreMinimal.h"

/**
 * SURVIVAL mode (main menu): a flat square field in fog, the player in the middle, waves ("levels") of 6 spear
 * creatures that only fight up close. Each level's group has 10% more health and 1% more damage (at least +1) than
 * the one before. The shop opens after every 6th level. Highscore = creatures killed. Plain C++ (tests).
 */
namespace SurvivalRules
{
	/** Half the side of the square field (metres); the invisible wall stands there. */
	constexpr float ArenaHalfMetres = 60.f;
	constexpr int32 GroupSize = 6;
	/** The shop opens after levels 6, 12, 18... */
	constexpr int32 ShopEvery = 6;
	/** A new survival game: a knife in hand and this much money in the start shop. */
	constexpr int32 StartingEuros = 20000;
	/** Saved survival games kept (separate from the lake's). */
	constexpr int32 MaxSaves = 2;
	/** Seconds between two creature waves (after the last one died, when no shop comes). */
	constexpr float NextWaveDelay = 3.f;
	/** Base melee hit damages of a survival spear creature at level 1 (matches AEnemyCreature defaults). */
	constexpr float BaseStabDamage = 18.f;
	constexpr float BaseBashDamage = 10.f;

	/** Health multiplier of a level's group: x1.1 per level (level 1 = 1). */
	float HealthScale(int32 Level);
	/** A hit's damage at that level: +1% per level, at least +1 each level. */
	float Damage(float Base, int32 Level);
	/** The shop opens after this level. */
	inline bool ShopAfter(int32 Level) { return Level > 0 && Level % ShopEvery == 0; }

	/**
	 * The fog: thinnest in the middle of the field (nothing seen past VisibleCentreMetres), thicker towards the edges
	 * (VisibleEdgeMetres). Clear for the first ClearFraction of that distance.
	 */
	constexpr float VisibleCentreMetres = 20.f;
	constexpr float VisibleEdgeMetres = 9.f;
	constexpr float ClearFraction = 0.25f;
	/** How far one sees at (X, Y) metres from the centre. */
	float VisibleMetres(const FVector2D& XY);
	/** Exponential height fog settings for that view distance: start (cm) and FogDensity (UE units, 1/1000 per cm). */
	float FogStartCm(float VisibleM);
	float FogDensity(float VisibleM);

	/** Where the 6 of a group appear: together, 22-28 m from the player in a random direction, inside the field. */
	TArray<FVector2D> GroupSpawn(const FVector2D& PlayerXY, FRandomStream& Rng);

	/**
	 * The minimap shows the creatures blinking: they light up for BlinkOnSeconds every BlinkSeconds (the player's own
	 * dot always shows).
	 */
	constexpr float BlinkSeconds = 2.f;
	constexpr float BlinkOnSeconds = 0.6f;
	inline bool EnemiesBlinkOn(float Time) { return FMath::Fmod(FMath::Max(Time, 0.f), BlinkSeconds) < BlinkOnSeconds; }
}
