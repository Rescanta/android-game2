#include "Game/GameSettings.h"

#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* Section = TEXT("/Script/AndroidGame2.GameSettings");
}

void FGameSettings::SetSensitivityFromSlider(float T)
{
	// Steps of 0.1, so the number next to the slider reads cleanly.
	const float Raw = FMath::Lerp(MinSensitivity, MaxSensitivity, FMath::Clamp(T, 0.f, 1.f));
	Sensitivity = FMath::RoundToFloat(Raw * 10.f) / 10.f;
	Clamp();
}

void FGameSettings::SetDifficultyFromSlider(float T)
{
	// Steps of 0.1 from -10.0 to +10.0; snap very close to 0.0 to exact 0.0.
	const float Raw = FMath::Lerp(MinDifficulty, MaxDifficulty, FMath::Clamp(T, 0.f, 1.f));
	Difficulty = FMath::RoundToFloat(Raw * 10.f) / 10.f;
	if (FMath::Abs(Difficulty) < 0.05f)
	{
		Difficulty = 0.f;
	}
	Clamp();
}

FString FGameSettings::DifficultyLabel() const
{
	if (FMath::Abs(Difficulty) < 0.05f)
	{
		return TEXT("0.0");
	}
	return Difficulty > 0.f ? FString::Printf(TEXT("+%.1f"), Difficulty) : FString::Printf(TEXT("%.1f"), Difficulty);
}

const TCHAR* FGameSettings::GrassLabel(EGrassQuality Quality)
{
	switch (Quality)
	{
	case EGrassQuality::Off: return TEXT("OFF");
	case EGrassQuality::Low: return TEXT("LOW");
	case EGrassQuality::Medium: return TEXT("MEDIUM");
	default: return TEXT("HIGH");
	}
}

float FGameSettings::GrassDensityScale(EGrassQuality Quality)
{
	switch (Quality)
	{
	case EGrassQuality::Off: return 0.f;
	case EGrassQuality::Low: return 0.25f;
	case EGrassQuality::Medium: return 0.5f;
	default: return 1.f;
	}
}

float FGameSettings::FarGrassDensityScale(EGrassQuality Quality)
{
	switch (Quality)
	{
	case EGrassQuality::Off:
	case EGrassQuality::Low: return 0.f;
	case EGrassQuality::Medium: return 0.5f;
	default: return 1.f;
	}
}

const TCHAR* FGameSettings::GraphicsLabel(EGraphicsQuality Quality)
{
	switch (Quality)
	{
	case EGraphicsQuality::Low: return TEXT("LOW");
	case EGraphicsQuality::Medium: return TEXT("MEDIUM");
	default: return TEXT("HIGHEST");
	}
}

float FGameSettings::EnemyFlatMetres(EGraphicsQuality Quality)
{
	switch (Quality)
	{
	case EGraphicsQuality::Low: return 20.f;
	case EGraphicsQuality::Medium: return 35.f;
	default: return 60.f;
	}
}

float FGameSettings::TreeNearMetres(EGraphicsQuality Quality)
{
	switch (Quality)
	{
	case EGraphicsQuality::Low: return 15.f;
	case EGraphicsQuality::Medium: return 30.f;
	default: return 50.f;
	}
}

void FGameSettings::SetCustomMusic(const FString& InPath, const FString& InName)
{
	CustomMusicPath = InPath.TrimStartAndEnd();
	CustomMusicName = InName.TrimStartAndEnd();
	if (CustomMusicPath.IsEmpty())
	{
		CustomMusicName.Reset();
	}
}

void FGameSettings::ClearCustomMusic()
{
	CustomMusicPath.Reset();
	CustomMusicName.Reset();
}

void FGameSettings::Clamp()
{
	SoundVolume = FMath::Clamp(SoundVolume, 0.f, 1.f);
	MusicVolume = FMath::Clamp(MusicVolume, 0.f, 1.f);
	Sensitivity = FMath::Clamp(Sensitivity, MinSensitivity, MaxSensitivity);
	Difficulty = FMath::Clamp(Difficulty, MinDifficulty, MaxDifficulty);
	Grass = EGrassQuality(FMath::Clamp(int32(Grass), 0, int32(EGrassQuality::Count) - 1));
	Enemies = EGraphicsQuality(FMath::Clamp(int32(Enemies), 0, int32(EGraphicsQuality::Count) - 1));
	Trees = EGraphicsQuality(FMath::Clamp(int32(Trees), 0, int32(EGraphicsQuality::Count) - 1));
}

FGameSettings& FGameSettings::Get()
{
	static FGameSettings Settings;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		Settings.Load();
	}
	return Settings;
}

void FGameSettings::Load()
{
	if (!GConfig)
	{
		return;
	}
	GConfig->GetBool(Section, TEXT("bSounds"), bSounds, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("SoundVolume"), SoundVolume, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("bMusic"), bMusic, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("MusicVolume"), MusicVolume, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("Sensitivity"), Sensitivity, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("Difficulty"), Difficulty, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("bAutoFire"), bAutoFire, GGameUserSettingsIni);
	int32 GrassInt = int32(Grass);
	if (GConfig->GetInt(Section, TEXT("Grass"), GrassInt, GGameUserSettingsIni))
	{
		Grass = EGrassQuality(GrassInt);
	}
	int32 EnemiesInt = int32(Enemies);
	if (GConfig->GetInt(Section, TEXT("Enemies"), EnemiesInt, GGameUserSettingsIni))
	{
		Enemies = EGraphicsQuality(EnemiesInt);
	}
	int32 TreesInt = int32(Trees);
	if (GConfig->GetInt(Section, TEXT("Trees"), TreesInt, GGameUserSettingsIni))
	{
		Trees = EGraphicsQuality(TreesInt);
	}
	GConfig->GetString(Section, TEXT("CustomMusicPath"), CustomMusicPath, GGameUserSettingsIni);
	GConfig->GetString(Section, TEXT("CustomMusicName"), CustomMusicName, GGameUserSettingsIni);
	CustomMusicPath = CustomMusicPath.TrimStartAndEnd();
	CustomMusicName = CustomMusicName.TrimStartAndEnd();
	if (CustomMusicPath.IsEmpty())
	{
		CustomMusicName.Reset();
	}
	Clamp();
}

void FGameSettings::Save() const
{
	if (!GConfig)
	{
		return;
	}
	GConfig->SetBool(Section, TEXT("bSounds"), bSounds, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("SoundVolume"), SoundVolume, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("bMusic"), bMusic, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("MusicVolume"), MusicVolume, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Sensitivity"), Sensitivity, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Difficulty"), Difficulty, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("bAutoFire"), bAutoFire, GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Grass"), int32(Grass), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Enemies"), int32(Enemies), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Trees"), int32(Trees), GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("CustomMusicPath"), *CustomMusicPath, GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("CustomMusicName"), *CustomMusicName, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
