#pragma once

#include "CoreMinimal.h"

/**
 * Player settings from the SETTINGS screen: sounds on/off + volume, music on/off + volume, look sensitivity,
 * auto fire on/off.
 * Plain data + rules (unit tested); saved in the user settings ini so they survive restarts.
 */
struct ANDROIDGAME2_API FGameSettings
{
	bool bSounds = true;
	float SoundVolume = 0.8f;  // 0..1
	bool bMusic = true;
	float MusicVolume = 0.5f;  // 0..1
	float Sensitivity = 1.f;   // x the default look speed
	bool bAutoFire = true;     // guns fire by themselves while the aim is on an enemy; off = only with FIRE

	static constexpr float MinSensitivity = 0.2f;
	static constexpr float MaxSensitivity = 3.f;

	/** What sounds / music actually play at (0 when switched off). */
	float EffectiveSoundVolume() const { return bSounds ? FMath::Clamp(SoundVolume, 0.f, 1.f) : 0.f; }
	float EffectiveMusicVolume() const { return bMusic ? FMath::Clamp(MusicVolume, 0.f, 1.f) : 0.f; }

	/** Sensitivity <-> slider position 0..1. */
	float SensitivityToSlider() const { return (Sensitivity - MinSensitivity) / (MaxSensitivity - MinSensitivity); }
	void SetSensitivityFromSlider(float T);
	/** Shown next to the slider, e.g. "1.0". */
	FString SensitivityLabel() const { return FString::Printf(TEXT("%.1f"), Sensitivity); }

	void Clamp();

	/** The game's settings (loaded from disk on first use). */
	static FGameSettings& Get();
	/** Write to disk (call after a change). */
	void Save() const;

private:
	void Load();
};
