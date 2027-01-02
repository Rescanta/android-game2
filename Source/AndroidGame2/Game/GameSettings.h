#pragma once

#include "CoreMinimal.h"

/** Grass density / draw level on the Lake and Castle maps (SETTINGS -> GRASS). */
enum class EGrassQuality : uint8
{
	Lowest = 0, // no 3D tufts, only the flat grass pictures (HIGH shows them further away)
	Low = 1,
	Medium = 2,
	High = 3,
	Off = 4, // no 3D tufts and no 2D grass cards (ground texture only); last: saved by number
	Count
};

/** Graphics level for the enemies and for the trees (SETTINGS -> ENEMIES / TREES). */
enum class EGraphicsQuality : uint8
{
	Low = 0,
	Medium = 1,
	Highest = 2,
	Higher = 3, // only for the trees, between Medium and Highest (last because it is saved by number)
	Count
};

/** How many lines the picture has (SETTINGS -> RESOLUTION); Full = the screen's own. Never more than the screen has. */
enum class EResolution : uint8
{
	P504 = 0,
	P720 = 1,
	P1080 = 2,
	Full = 3,
	P360 = 4, // (last: settings are saved by number)
	Count
};

/** Real-time sun shadow quality (SETTINGS -> GRAPHICS -> SHADOWS). Drawn ground shadows stay on either way. */
enum class EShadowQuality : uint8
{
	Off = 0,
	Low = 1,
	High = 2,
	Count
};

/** Tonemapper + texture filtering (SETTINGS -> GRAPHICS -> FILTERING): Fast = cheaper tonemapper & 1x anisotropy. */
enum class EPostQuality : uint8
{
	Fast = 0,
	High = 1,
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
	/** Enemy health and damage, -2.0..+2.0 (0.0 = default; +2 = +200% enemy HP & dmg = 3x; -2 = 1/3x). This and EnemyCount are chosen
	 *  only on the DIFFICULTY screen every new game begins with (user's wish), never in a game; saves keep both. */
	float Difficulty = 0.f;
	/** How many more enemies come in every wave (Lake, Castle Defence): 0 (default) .. +2 (max, 3x as many), steps of 0.1. */
	float EnemyCount = 0.f;
	/** Money per kill, -2.0..+1.0 (user's wish): -2 = a third, 0 = as ever, +1 = twice as much. Chosen on the same screen. */
	float MoneyGain = 0.f;
	/** Only the Lake and Castle Defence have a difficulty (user's wish): everywhere else both scales stay 1x, whatever was chosen
	 *  last. Not saved; set by ALakeGameMode::InitGame for the mode being played. */
	bool bDifficultyApplies = true;
	bool bAutoFire = false;    // guns fire by themselves while the aim is on an enemy; off = only with FIRE
	/** Internet games open to anyone go over Epic's relay, so that strangers don't see this phone's IP address (user's wish: can be switched off). On on either phone = relay. */
	bool bRelay = true;
	EGrassQuality Grass = EGrassQuality::High;
	EGraphicsQuality Enemies = EGraphicsQuality::Highest;
	EGraphicsQuality Trees = EGraphicsQuality::Highest;
	EResolution Resolution = EResolution::P504; // what a slow phone manages (DefaultDeviceProfiles.ini starts with it)
	/** The 3D picture gets fewer lines than chosen while the phone can't keep up (FAdaptiveResolution). */
	bool bAdaptive = true;
	EShadowQuality Shadows = EShadowQuality::High;
	EPostQuality Post = EPostQuality::High;
	/** User-added custom music WAV path (replaces built-in music when non-empty). */
	FString CustomMusicPath;
	/** Friendly display filename of the user-added track (shown in Settings). */
	FString CustomMusicName;

	static constexpr float MinSensitivity = 0.2f;
	static constexpr float MaxSensitivity = 3.f;
	static constexpr float MinDifficulty = -2.f;
	static constexpr float MaxDifficulty = 2.f;
	static constexpr float MinMoneyGain = -2.f;
	static constexpr float MaxMoneyGain = 1.f;
	static constexpr float MaxEnemyCount = 2.f; // from 0 = the default: never fewer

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
	/** True for entry-level / weakest mobile GPUs (e.g. Adreno 610/5xx/4xx, Mali-G31/G51/G52/G57/T-series, PowerVR GE/GM). */
	static bool IsWeakestPhoneGpu(const FString& GpuName);
	/** Default grass quality for a new install on this device (Off on weakest phones, High otherwise). */
	static EGrassQuality DefaultGrassQuality();

	static const TCHAR* GraphicsLabel(EGraphicsQuality Quality);
	/** ENEMIES: spear creatures further than this animate a little less often (60 / 45 / 35 m). */
	static float EnemyFarMetres(EGraphicsQuality Quality);
	/** ENEMIES: creatures and allies cast real sun shadows (not on LOW). */
	static bool EnemyShadows(EGraphicsQuality Quality) { return Quality != EGraphicsQuality::Low; }
	/** ENEMIES: the 3D creature models animate every frame up close, less often further off on lower settings. */
	static bool EnemyAnimThrottle(EGraphicsQuality Quality) { return Quality != EGraphicsQuality::Highest; }
	static constexpr float WholeMapMetres = 1000.f; // (the Lake map is 564 x 600 m)
	/** TREES: downloaded trees are real 3D models within this many metres (user's wish on the Lake: HIGHEST the whole map, HIGHER 125; both 50 in Castle Defence; 30 / 15), simple models (Lake) or pictures further. */
	static float TreeNearMetres(EGraphicsQuality Quality, bool bLake = true);

	/** Button text; Full shows the screen's own numbers ("2400x1080"), or FULL while they aren't known. */
	static FString ResolutionLabel(EResolution R, const FIntPoint& Screen);
	/** The whole screen of this phone in pixels, long side first (desktop: the screen or window); zero if unknown. */
	static FIntPoint ScreenPixels();
	/** r.MobileContentScaleFactor: x 720 lines, 0 = the screen's own resolution. */
	static float ResolutionScale(EResolution R);
	/** The 3D picture's lines, in % of the window's (r.ScreenPercentage): 360p is a 504p window with a smaller picture in it, so the
	 *  buttons and texts stay readable. */
	static float PicturePercent(EResolution R);
	/** Lines of the 3D picture at this setting on that screen. */
	static float PictureLines(EResolution R, const FIntPoint& Screen);
	/** From the fewest to the most, as the settings screen shows them. */
	static TConstArrayView<EResolution> ResolutionOrder();
	/** Phone: resize the picture if it isn't at the chosen resolution yet (called every tick, cheap; game thread, not while drawing).
	 *  Also the picture inside it: 360p, and ADAPTIVE. */
	void ApplyResolution(float DeltaSeconds) const;

	static const TCHAR* ShadowLabel(EShadowQuality Quality);
	static int32 ShadowQualityCVar(EShadowQuality Quality);
	static int32 ShadowResolutionCVar(EShadowQuality Quality);
	static float ShadowDistanceScaleCVar(EShadowQuality Quality);

	static const TCHAR* PostLabel(EPostQuality Quality);
	static int32 TonemapperQualityCVar(EPostQuality Quality);
	static int32 MaxAnisotropyCVar(EPostQuality Quality);

	/** Push live rendering CVars (shadows, tonemapper, anisotropy) to the engine. Safe on game thread. */
	void ApplyGraphicsCVars() const;

	/** Sensitivity <-> slider position 0..1. */
	float SensitivityToSlider() const { return (Sensitivity - MinSensitivity) / (MaxSensitivity - MinSensitivity); }
	void SetSensitivityFromSlider(float T);
	/** Shown next to the slider, e.g. "1.0". */
	FString SensitivityLabel() const { return FString::Printf(TEXT("%.1f"), Sensitivity); }

	/** Difficulty <-> slider position 0..1 (0.5 = 0.0 default). */
	float DifficultyToSlider() const { return (Difficulty - MinDifficulty) / (MaxDifficulty - MinDifficulty); }
	void SetDifficultyFromSlider(float T);
	/** The DEFAULT button next to the slider. */
	void ResetDifficulty() { Difficulty = 0.f; }
	bool IsDefaultDifficulty() const { return FMath::IsNearlyZero(Difficulty, 0.05f); }
	/** Enemy health & damage multiplier: +2 -> 3x (+200% more), 0 -> 1x, -2 -> 1/3x. */
	float DifficultyScale() const { return bDifficultyApplies ? ScaleOf(Difficulty) : 1.f; }
	/** The -2..+2 scale both settings use. */
	static float ScaleOf(float V) { return V >= 0.f ? (1.f + V) : (1.f / (1.f - V)); }
	/** Formatted label: "0.0", "+1.3", "-1.5". */
	FString DifficultyLabel() const { return OffsetLabel(Difficulty); }
	static FString OffsetLabel(float V);

	/** Slider position: 0 = default, 1 = max. */
	float EnemyCountToSlider() const { return EnemyCount / MaxEnemyCount; }
	void SetEnemyCountFromSlider(float T);
	/** "0.0" .. "2.0", never a % (user's wish). */
	FString EnemyCountLabel() const { return FString::Printf(TEXT("%.1f"), EnemyCount); }
	/** Enemies per wave multiplier: +2 -> 3x, 0 -> 1x. */
	float EnemyCountScale() const { return bDifficultyApplies ? ScaleOf(EnemyCount) : 1.f; }

	/** Money gained: slider position 0..1 (two thirds of the way = 0.0, the default). */
	float MoneyToSlider() const { return (MoneyGain - MinMoneyGain) / (MaxMoneyGain - MinMoneyGain); }
	void SetMoneyFromSlider(float T);
	void ResetMoney() { MoneyGain = 0.f; }
	bool IsDefaultMoney() const { return FMath::IsNearlyZero(MoneyGain, 0.05f); }
	/** What a kill pays, times this: 1/3 .. 2. */
	float MoneyScale() const { return bDifficultyApplies ? ScaleOf(MoneyGain) : 1.f; }
	FString MoneyLabel() const { return OffsetLabel(MoneyGain); }
	/** N enemies of a wave at that multiplier (never none). */
	static int32 ScaledCount(int32 N, float Scale) { return N <= 0 ? 0 : FMath::Max(1, FMath::RoundToInt(N * Scale)); }

	void Clamp();

	/** The game's settings (loaded from disk on first use). */
	static FGameSettings& Get();
	/** Write to disk (call after a change). */
	void Save() const;

private:
	void Load();
};
