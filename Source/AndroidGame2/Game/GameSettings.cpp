#include "Game/GameSettings.h"

#include "DynamicRHI.h"
#include "Game/AdaptiveResolution.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "UnrealEngine.h"

#if PLATFORM_ANDROID
#include "Android/AndroidJavaEnv.h"
#include "Android/AndroidJNI.h"
#include "Android/AndroidPlatformMisc.h"
#endif

namespace
{
	const TCHAR* Section = TEXT("/Script/AndroidGame2.GameSettings");

	/** On the PC the picture stays as it is (the screenshots too), but with -mobileperf. */
	bool UsesPhonePicture()
	{
#if PLATFORM_ANDROID
		return true;
#else
		static const bool bPreview = FParse::Param(FCommandLine::Get(), TEXT("mobileperf"));
		return bPreview;
#endif
	}
}

void FGameSettings::SetSensitivityFromSlider(float T)
{
	// Steps of 0.1, so the number next to the slider reads cleanly.
	const float Raw = FMath::Lerp(MinSensitivity, MaxSensitivity, FMath::Clamp(T, 0.f, 1.f));
	Sensitivity = FMath::RoundToFloat(Raw * 10.f) / 10.f;
	Clamp();
}

namespace
{
	/** Steps of 0.1 from -2.0 to +2.0; very close to 0.0 = exactly 0.0. */
	float OffsetFromSlider(float T)
	{
		const float Raw = FMath::Lerp(FGameSettings::MinDifficulty, FGameSettings::MaxDifficulty, FMath::Clamp(T, 0.f, 1.f));
		const float V = FMath::RoundToFloat(Raw * 10.f) / 10.f;
		return FMath::Abs(V) < 0.05f ? 0.f : V;
	}
}

void FGameSettings::SetDifficultyFromSlider(float T)
{
	Difficulty = OffsetFromSlider(T);
	Clamp();
}

void FGameSettings::SetEnemyCountFromSlider(float T)
{
	EnemyCount = FMath::RoundToFloat(FMath::Clamp(T, 0.f, 1.f) * MaxEnemyCount * 10.f) / 10.f;
	Clamp();
}

void FGameSettings::SetMoneyFromSlider(float T)
{
	const float V = FMath::Lerp(MinMoneyGain, MaxMoneyGain, FMath::Clamp(T, 0.f, 1.f));
	MoneyGain = FMath::RoundToFloat(V * 10.f) / 10.f;
	Clamp();
}

FString FGameSettings::OffsetLabel(float V)
{
	if (FMath::Abs(V) < 0.05f)
	{
		return TEXT("0.0");
	}
	return V > 0.f ? FString::Printf(TEXT("+%.1f"), V) : FString::Printf(TEXT("%.1f"), V);
}

const TCHAR* FGameSettings::GrassLabel(EGrassQuality Quality)
{
	switch (Quality)
	{
	case EGrassQuality::Off: return TEXT("OFF");
	case EGrassQuality::Lowest: return TEXT("LOWEST");
	case EGrassQuality::Low: return TEXT("LOW");
	case EGrassQuality::Medium: return TEXT("MEDIUM");
	default: return TEXT("HIGH");
	}
}

float FGameSettings::GrassDensityScale(EGrassQuality Quality)
{
	switch (Quality)
	{
	case EGrassQuality::Off:
	case EGrassQuality::Lowest: return 0.f;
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

namespace
{
	/** Parse the first decimal integer after Prefix (case-insensitive) in Text; -1 if not found. */
	int32 ParseNumberAfter(const FString& Lower, const TCHAR* Prefix)
	{
		const int32 Pos = Lower.Find(Prefix, ESearchCase::CaseSensitive);
		if (Pos == INDEX_NONE)
		{
			return -1;
		}
		int32 i = Pos + FCString::Strlen(Prefix);
		while (i < Lower.Len() && !FChar::IsDigit(Lower[i]))
		{
			// Skip "(tm)", spaces, hyphens, etc. before the model digits (stop if another word starts).
			if (Lower.Mid(i, 2) == TEXT("tm"))
			{
				i += 2;
				continue;
			}
			if (FChar::IsAlpha(Lower[i]))
			{
				return -1;
			}
			++i;
		}
		int32 Val = 0;
		bool bHasDigit = false;
		while (i < Lower.Len() && FChar::IsDigit(Lower[i]))
		{
			Val = Val * 10 + (Lower[i] - TEXT('0'));
			bHasDigit = true;
			++i;
		}
		return bHasDigit ? Val : -1;
	}
}

bool FGameSettings::IsWeakestPhoneGpu(const FString& GpuName)
{
	const FString Lower = GpuName.ToLower();
	if (Lower.IsEmpty())
	{
		return false;
	}
	// Qualcomm Adreno: 3xx, 4xx, 5xx, entry-level 6xx (< 620, e.g. 610/612/616/618/619), and entry-level 702.
	if (const int32 Adreno = ParseNumberAfter(Lower, TEXT("adreno")); Adreno > 0)
	{
		return Adreno < 620 || Adreno == 702;
	}
	// ARM Mali: legacy 4xx / T-series, and entry-level G31 / G51 / G52 / G57.
	if (Lower.Contains(TEXT("mali")))
	{
		if (Lower.Contains(TEXT("mali-t")) || Lower.Contains(TEXT("mali-4")))
		{
			return true;
		}
		if (const int32 G = ParseNumberAfter(Lower, TEXT("mali-g")); G > 0)
		{
			return G == 31 || G == 51 || G == 52 || G == 57;
		}
	}
	// Imagination PowerVR (entry-level GE/GM/Rogue/IMG BXM/AXE).
	if (Lower.Contains(TEXT("powervr")) || Lower.Contains(TEXT("rogue ge")) || Lower.Contains(TEXT("rogue gm"))
		|| Lower.Contains(TEXT("img bxm")) || Lower.Contains(TEXT("img axe")))
	{
		return true;
	}
	return false;
}

EGrassQuality FGameSettings::DefaultGrassQuality()
{
#if PLATFORM_ANDROID
	FString Gpu = FAndroidMisc::GetGPUFamily();
	if (Gpu.IsEmpty())
	{
		Gpu = FPlatformMisc::GetPrimaryGPUBrand();
	}
	return IsWeakestPhoneGpu(Gpu) ? EGrassQuality::Off : EGrassQuality::High;
#else
	return EGrassQuality::High;
#endif
}

const TCHAR* FGameSettings::GraphicsLabel(EGraphicsQuality Quality)
{
	switch (Quality)
	{
	case EGraphicsQuality::Low: return TEXT("LOW");
	case EGraphicsQuality::Medium: return TEXT("MEDIUM");
	case EGraphicsQuality::Higher: return TEXT("HIGHER");
	default: return TEXT("HIGHEST");
	}
}

FString FGameSettings::ResolutionLabel(EResolution R, const FIntPoint& Screen)
{
	switch (R)
	{
	case EResolution::P360: return TEXT("360p");
	case EResolution::P504: return TEXT("504p");
	case EResolution::P720: return TEXT("720p");
	case EResolution::P1080: return TEXT("1080p");
	default: break;
	}
	return Screen.GetMin() > 0 ? FString::Printf(TEXT("%dx%d"), Screen.GetMax(), Screen.GetMin()) : FString(TEXT("FULL"));
}

FIntPoint FGameSettings::ScreenPixels()
{
#if PLATFORM_ANDROID
	// Not the game's window: that is already scaled down by the resolution chosen here.
	static const FIntPoint Pixels = []() -> FIntPoint
	{
		FIntPoint Out = FIntPoint::ZeroValue;
		JNIEnv* Env = AndroidJavaEnv::GetJavaEnv();
		if (!Env || Env->PushLocalFrame(16) != 0)
		{
			return Out;
		}
		// getWindowManager().getDefaultDisplay().getRealSize(new Point())
		auto Failed = [Env]()
		{
			const bool bFailed = Env->ExceptionCheck();
			if (bFailed)
			{
				Env->ExceptionClear();
			}
			return bFailed;
		};
		auto Call = [Env, &Failed](jobject On, const char* Name, const char* Signature) -> jobject
		{
			const jmethodID Method = On ? Env->GetMethodID(Env->GetObjectClass(On), Name, Signature) : nullptr;
			jobject Result = !Failed() && Method ? Env->CallObjectMethod(On, Method) : nullptr;
			return Failed() ? nullptr : Result;
		};
		jobject Manager = Call(FJavaWrapper::GameActivityThis, "getWindowManager", "()Landroid/view/WindowManager;");
		jobject Display = Call(Manager, "getDefaultDisplay", "()Landroid/view/Display;");
		jclass PointClass = Env->FindClass("android/graphics/Point");
		if (!Failed() && Display && PointClass)
		{
			jobject Point = Env->NewObject(PointClass, Env->GetMethodID(PointClass, "<init>", "()V"));
			const jmethodID RealSize = Env->GetMethodID(Env->GetObjectClass(Display), "getRealSize", "(Landroid/graphics/Point;)V");
			if (!Failed() && Point && RealSize)
			{
				Env->CallVoidMethod(Display, RealSize, Point);
				if (!Failed())
				{
					Out.X = Env->GetIntField(Point, Env->GetFieldID(PointClass, "x", "I"));
					Out.Y = Env->GetIntField(Point, Env->GetFieldID(PointClass, "y", "I"));
				}
			}
		}
		Env->PopLocalFrame(nullptr);
		UE_LOG(LogTemp, Display, TEXT("Screen pixels: %d x %d"), Out.X, Out.Y);
		return Out;
	}();
	return Pixels;
#else
	return FIntPoint(GSystemResolution.ResX, GSystemResolution.ResY);
#endif
}

float FGameSettings::ResolutionScale(EResolution R)
{
	switch (R)
	{
	case EResolution::P360: // (see PicturePercent)
	case EResolution::P504: return 0.7f;
	case EResolution::P720: return 1.f;
	case EResolution::P1080: return 1.5f;
	default: return 0.f;
	}
}

float FGameSettings::PicturePercent(EResolution R)
{
	return R == EResolution::P360 ? 100.f * 360.f / 504.f : 100.f;
}

float FGameSettings::PictureLines(EResolution R, const FIntPoint& Screen)
{
	const float Scale = ResolutionScale(R);
	const float ScreenLines = Screen.GetMin() > 0 ? float(Screen.GetMin()) : 1080.f;
	return (Scale > 0.f ? FMath::Min(720.f * Scale, ScreenLines) : ScreenLines) * PicturePercent(R) / 100.f;
}

TConstArrayView<EResolution> FGameSettings::ResolutionOrder()
{
	static const EResolution Order[] = { EResolution::P360, EResolution::P504, EResolution::P720, EResolution::P1080, EResolution::Full };
	return Order;
}

void FGameSettings::ApplyResolution(float DeltaSeconds) const
{
	static FAdaptiveResolution Adaptive;
	static EResolution AdaptiveFor = Resolution;
	if (!bAdaptive || AdaptiveFor != Resolution)
	{
		AdaptiveFor = Resolution;
		Adaptive.Reset();
	}
	else
	{
		Adaptive.Tick(DeltaSeconds, FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)), PictureLines(Resolution, ScreenPixels()));
	}
	static IConsoleVariable* Percent = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	const float Want = PicturePercent(Resolution) * Adaptive.GetShare();
	if (Percent && UsesPhonePicture() && !FMath::IsNearlyEqual(Percent->GetFloat(), Want, 0.01f))
	{
		Percent->Set(*FString::SanitizeFloat(Want), ECVF_SetByCode);
	}
#if PLATFORM_ANDROID
	ScreenPixels(); // asked once, at the start, so it is ready (and in the log) before SETTINGS is opened
	static IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MobileContentScaleFactor"));
	const float Scale = ResolutionScale(Resolution);
	if (Var && !FMath::IsNearlyEqual(Var->GetFloat(), Scale, 0.001f))
	{
		// The engine resizes the window only for changes made "by console" (FAppEventManager::OnScaleFactorChanged).
		Var->Set(*FString::SanitizeFloat(Scale), ECVF_SetByConsole);
	}
#endif
}

float FGameSettings::EnemyFarMetres(EGraphicsQuality Quality)
{
	switch (Quality)
	{
	case EGraphicsQuality::Low: return 35.f;
	case EGraphicsQuality::Medium: return 45.f;
	default: return 60.f;
	}
}

float FGameSettings::TreeNearMetres(EGraphicsQuality Quality, bool bLake)
{
	switch (Quality)
	{
	case EGraphicsQuality::Low: return 15.f;
	case EGraphicsQuality::Medium: return 30.f;
	case EGraphicsQuality::Higher: return bLake ? 125.f : 50.f;
	default: return bLake ? WholeMapMetres : 50.f;
	}
}

const TCHAR* FGameSettings::ShadowLabel(EShadowQuality Quality)
{
	switch (Quality)
	{
	case EShadowQuality::Off: return TEXT("OFF");
	case EShadowQuality::Low: return TEXT("LOW");
	default: return TEXT("HIGH");
	}
}

int32 FGameSettings::ShadowQualityCVar(EShadowQuality Quality)
{
	return Quality == EShadowQuality::Off ? 0 : 1;
}

int32 FGameSettings::ShadowResolutionCVar(EShadowQuality Quality)
{
	return Quality == EShadowQuality::Low ? 256 : 512;
}

float FGameSettings::ShadowDistanceScaleCVar(EShadowQuality Quality)
{
	return Quality == EShadowQuality::Low ? 0.35f : 0.5f;
}

const TCHAR* FGameSettings::PostLabel(EPostQuality Quality)
{
	return Quality == EPostQuality::Fast ? TEXT("FAST") : TEXT("HIGH");
}

int32 FGameSettings::TonemapperQualityCVar(EPostQuality Quality)
{
	return Quality == EPostQuality::Fast ? 0 : 1;
}

int32 FGameSettings::MaxAnisotropyCVar(EPostQuality Quality)
{
	return Quality == EPostQuality::Fast ? 1 : 4;
}

void FGameSettings::ApplyGraphicsCVars() const
{
	auto SetInt = [](const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (Var->GetInt() != Value)
			{
				Var->Set(Value, ECVF_SetByConsole);
			}
		}
	};
	auto SetFloat = [](const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (!FMath::IsNearlyEqual(Var->GetFloat(), Value, 0.001f))
			{
				Var->Set(Value, ECVF_SetByConsole);
			}
		}
	};
	SetInt(TEXT("r.ShadowQuality"), ShadowQualityCVar(Shadows));
	SetInt(TEXT("r.Shadow.MaxCSMResolution"), ShadowResolutionCVar(Shadows));
	SetFloat(TEXT("r.Shadow.DistanceScale"), ShadowDistanceScaleCVar(Shadows));
	SetInt(TEXT("r.Tonemapper.Quality"), TonemapperQualityCVar(Post));
	SetInt(TEXT("r.MaxAnisotropy"), MaxAnisotropyCVar(Post));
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
	EnemyCount = FMath::Clamp(EnemyCount, 0.f, MaxEnemyCount);
	MoneyGain = FMath::Clamp(MoneyGain, MinMoneyGain, MaxMoneyGain);
	Grass = EGrassQuality(FMath::Clamp(int32(Grass), 0, int32(EGrassQuality::Count) - 1));
	Enemies = EGraphicsQuality(FMath::Clamp(int32(Enemies), 0, int32(EGraphicsQuality::Count) - 1));
	if (Enemies == EGraphicsQuality::Higher) { Enemies = EGraphicsQuality::Highest; } // (they have no HIGHER)
	Trees = EGraphicsQuality(FMath::Clamp(int32(Trees), 0, int32(EGraphicsQuality::Count) - 1));
	Resolution = EResolution(FMath::Clamp(int32(Resolution), 0, int32(EResolution::Count) - 1));
	Shadows = EShadowQuality(FMath::Clamp(int32(Shadows), 0, int32(EShadowQuality::Count) - 1));
	Post = EPostQuality(FMath::Clamp(int32(Post), 0, int32(EPostQuality::Count) - 1));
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
	GConfig->GetFloat(Section, TEXT("EnemyCount"), EnemyCount, GGameUserSettingsIni);
	GConfig->GetFloat(Section, TEXT("MoneyGain"), MoneyGain, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("bAdaptive"), bAdaptive, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("bAutoFire"), bAutoFire, GGameUserSettingsIni);
	GConfig->GetBool(Section, TEXT("bRelay"), bRelay, GGameUserSettingsIni);
	int32 GrassInt = int32(Grass);
	if (GConfig->GetInt(Section, TEXT("Grass"), GrassInt, GGameUserSettingsIni))
	{
		Grass = EGrassQuality(GrassInt);
	}
	else
	{
		Grass = DefaultGrassQuality();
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
	int32 ResolutionInt = int32(Resolution);
	if (GConfig->GetInt(Section, TEXT("Resolution"), ResolutionInt, GGameUserSettingsIni))
	{
		Resolution = EResolution(ResolutionInt);
	}
#if PLATFORM_ANDROID
	else if (const IConsoleVariable* ScaleVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MobileContentScaleFactor")))
	{
		// First launch on a phone: match the tier chosen by DefaultDeviceProfiles.ini (0.7 = 504p, 1.0 = 720p, 1.5 = 1080p).
		const float Scale = ScaleVar->GetFloat();
		Resolution = Scale <= 0.f ? EResolution::Full
			: Scale <= 0.85f ? EResolution::P504
			: Scale <= 1.25f ? EResolution::P720
			: EResolution::P1080;
	}
#endif
	int32 ShadowsInt = int32(Shadows);
	if (GConfig->GetInt(Section, TEXT("Shadows"), ShadowsInt, GGameUserSettingsIni))
	{
		Shadows = EShadowQuality(ShadowsInt);
	}
	int32 PostInt = int32(Post);
	if (GConfig->GetInt(Section, TEXT("Post"), PostInt, GGameUserSettingsIni))
	{
		Post = EPostQuality(PostInt);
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
	GConfig->SetFloat(Section, TEXT("EnemyCount"), EnemyCount, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("MoneyGain"), MoneyGain, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("bAdaptive"), bAdaptive, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("bAutoFire"), bAutoFire, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("bRelay"), bRelay, GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Grass"), int32(Grass), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Enemies"), int32(Enemies), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Trees"), int32(Trees), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Resolution"), int32(Resolution), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Shadows"), int32(Shadows), GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Post"), int32(Post), GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("CustomMusicPath"), *CustomMusicPath, GGameUserSettingsIni);
	GConfig->SetString(Section, TEXT("CustomMusicName"), *CustomMusicName, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
