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

void FGameSettings::Clamp()
{
	SoundVolume = FMath::Clamp(SoundVolume, 0.f, 1.f);
	MusicVolume = FMath::Clamp(MusicVolume, 0.f, 1.f);
	Sensitivity = FMath::Clamp(Sensitivity, MinSensitivity, MaxSensitivity);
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
	GConfig->GetBool(Section, TEXT("bAutoFire"), bAutoFire, GGameUserSettingsIni);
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
	GConfig->SetBool(Section, TEXT("bAutoFire"), bAutoFire, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
