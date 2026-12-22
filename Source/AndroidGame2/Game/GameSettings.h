#pragma once

#include "CoreMinimal.h"

/** Grass density / draw level on the Lake and Castle maps (SETTINGS -> GRASS). */
enum class EGrassQuality : uint8
{
	Off = 0,
	Low = 1,
	Medium = 2,
	High = 3,
	Count
};

/** Graphics level for the enemies and for the trees (SETTINGS -> ENEMIES / TREES). */
enum class EGraphicsQuality : uint8
{
	Low = 0,
	Medium = 1,
	Highest = 2,
	Count
};

/**
 * Player settings from the SETTINGS screen: sounds on/off + volume, music on/off + volume, look sensitivity,
 * auto fire on/off, grass quality (high / medium / low / off).
 * Plain data + rules (unit tested); saved in the user settings ini so they survive restarts.
 */
struct ANDROIDGAME2_API FGameSettings
{
	bool bSounds = true;
	float SoundVolume = 0.8f;  // 0..1
	bool bMusic = true;
	float MusicVolume = 0.5f;  // 0..1
	float Sensitivity = 1.f;   // x the default look speed
	/** Difficulty offset -10.0..+10.0 (0.0 = default; +10 = +1000% enemy HP & dmg = 11x; -10 = 1/11x). */
	float Difficulty = 0.f;
	bool bAutoFire = true;     // guns fire by themselves while the aim is on an enemy; off = only with FIRE
	EGrassQuality Grass = EGrassQuality::High;
	EGraphicsQuality Enemies = EGraphicsQuality::Highest;
	EGraphicsQuality Trees = EGraphicsQuality::Highest;
	/** User-added custom music WAV path (replaces built-in Sega music when non-empty). */
	FString CustomMusicPath;
	/** Friendly display filename of the user-added track (shown in Settings). */
	FString CustomMusicName;

	static constexpr float MinSensitivity = 0.2f;
	static constexpr float MaxSensitivity = 3.f;
	static constexpr float MinDifficulty = -10.f;
	static constexpr float MaxDifficulty = 10.f;

	/** What sounds / music actually play at (0 when switched off). */
	float EffectiveSoundVolume() const { return bSounds ? FMath::Clamp(SoundVolume, 0.f, 1.f) : 0.f; }
	float EffectiveMusicVolume() const { return bMusic ? FMath::Clamp(MusicVolume, 0.f, 1.f) : 0.f; }

	bool HasCustomMusic() const { return !CustomMusicPath.IsEmpty(); }
	void SetCustomMusic(const FString& InPath, const FString& InName);
	void ClearCustomMusic();

	/** Display name and density multipliers for 3D grass tufts and 2D far grass cards. */
	static const TCHAR* GrassLabel(EGrassQuality Quality);
	static float GrassDensityScale(EGrassQuality Quality);
	static float FarGrassDensityScale(EGrassQuality Quality);

	static const TCHAR* GraphicsLabel(EGraphicsQuality Quality);
	/** ENEMIES: spear creatures further than this are drawn as a flat running picture (60 / 35 / 20 m). */
	static float EnemyFlatMetres(EGraphicsQuality Quality);
	/** ENEMIES: creatures and allies cast real sun shadows (not on LOW). */
	static bool EnemyShadows(EGraphicsQuality Quality) { return Quality != EGraphicsQuality::Low; }
	/** ENEMIES: the 3D creature models animate every frame up close, less often further off on lower settings. */
	static bool EnemyAnimThrottle(EGraphicsQuality Quality) { return Quality != EGraphicsQuality::Highest; }
	/** TREES: downloaded trees are real 3D models within this many metres, pictures further (50 / 30 / 15 m). */
	static float TreeNearMetres(EGraphicsQuality Quality);

	/** Sensitivity <-> slider position 0..1. */
	float SensitivityToSlider() const { return (Sensitivity - MinSensitivity) / (MaxSensitivity - MinSensitivity); }
	void SetSensitivityFromSlider(float T);
	/** Shown next to the slider, e.g. "1.0". */
	FString SensitivityLabel() const { return FString::Printf(TEXT("%.1f"), Sensitivity); }

	/** Difficulty <-> slider position 0..1 (0.5 = 0.0 default). */
	float DifficultyToSlider() const { return (Difficulty - MinDifficulty) / (MaxDifficulty - MinDifficulty); }
	void SetDifficultyFromSlider(float T);
	/** Enemy health & damage multiplier: +10 -> 11x (+1000% more), 0 -> 1x, -10 -> 1/11x. */
	float DifficultyScale() const { return Difficulty >= 0.f ? (1.f + Difficulty) : (1.f / (1.f - Difficulty)); }
	/** Formatted label: "0.0", "+7.3", "-8.5". */
	FString DifficultyLabel() const;

	void Clamp();

	/** The game's settings (loaded from disk on first use). */
	static FGameSettings& Get();
	/** Write to disk (call after a change). */
	void Save() const;

private:
	void Load();
};
