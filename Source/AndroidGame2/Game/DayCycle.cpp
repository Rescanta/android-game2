#include "Game/DayCycle.h"

void FDayClock::StartDay(int32 InDay)
{
	Day = FMath::Max(1, InDay);
	Time = 0.f;
}

FString FDayClock::Format(float Seconds)
{
	const int32 S = FMath::Max(0, FMath::CeilToInt(Seconds));
	return FString::Printf(TEXT("%d:%02d"), S / 60, S % 60);
}

void FRunStats::Tick(float DeltaSeconds, int32 Day)
{
	const double Delta = FMath::Max(0.f, DeltaSeconds);
	Seconds += IsKnown() ? Delta : 0.0;
	if (Day >= 1 && Day <= 1000) // (skipDay can go absurdly far)
	{
		if (DaySeconds.Num() < Day)
		{
			DaySeconds.SetNumZeroed(Day);
		}
		DaySeconds[Day - 1] += Delta;
	}
}

bool FRunStats::IsWhole(int32 Days) const
{
	for (int32 Day = 1; Day <= Days; ++Day)
	{
		if (SecondsOfDay(Day) <= 0.0)
		{
			return false;
		}
	}
	return IsKnown();
}

double FRunStats::CountedSeconds() const
{
	double Sum = 0.0;
	for (const double Day : DaySeconds)
	{
		Sum += Day;
	}
	return IsKnown() ? Seconds : Sum;
}

FString FRunStats::FormatExact(double InSeconds)
{
	const int64 Hundredths = FMath::Max<int64>(0, FMath::FloorToInt64(InSeconds * 100.0 + 1.e-6));
	const int32 Rest = int32(Hundredths % 6000), Minutes = int32(Hundredths / 6000);
	return Minutes >= 60 ? FString::Printf(TEXT("%d:%02d:%02d.%02d"), Minutes / 60, Minutes % 60, Rest / 100, Rest % 100)
		: FString::Printf(TEXT("%d:%02d.%02d"), Minutes, Rest / 100, Rest % 100);
}

const DayRules::FSunStage& DayRules::Stage(int32 Index)
{
	static const FSunStage Stages[NumStages] = {
		{ TEXT("Noon"), 82.f, 0.f },
		{ TEXT("Afternoon"), 58.f, 45.f },
		{ TEXT("Late afternoon"), 34.f, 75.f },
		{ TEXT("Evening"), 16.f, 95.f },
		{ TEXT("Sunset"), 8.f, 110.f },
		{ TEXT("Night"), 38.f, -150.f, true },
		{ TEXT("Sunrise"), 9.f, -105.f },
		{ TEXT("Morning"), 42.f, -60.f },
	};
	return Stages[((Index % NumStages) + NumStages) % NumStages];
}

float DayRules::UnlitBrightness(const FSunStage& S)
{
	if (S.bNight)
	{
		return 0.07f;
	}
	return FMath::Lerp(0.55f, 1.f, FMath::Clamp((S.Elevation - 6.f) / 30.f, 0.f, 1.f));
}

float DayRules::SunBrightness(float Elevation)
{
	return FMath::Lerp(0.45f, 1.f, FMath::Clamp((Elevation - 4.f) / 36.f, 0.f, 1.f));
}

DayRules::FPhotoSky DayRules::PhotoSky(const FSunStage& Stage)
{
	FPhotoSky Out;
	if (Stage.bNight)
	{
		Out.Day = 0.f;
		Out.CloudTint = FLinearColor(0.045f, 0.055f, 0.085f); // faint in the moonlight
		return Out;
	}
	Out.Day = FMath::SmoothStep(8.f, 26.f, Stage.Elevation);
	Out.CloudTint = FMath::Lerp(FLinearColor(0.62f, 0.34f, 0.22f), FLinearColor(1.5f, 1.5f, 1.5f), Out.Day);
	return Out;
}

Codes::FCode Codes::Parse(const FString& Typed)
{
	FString S = Typed.ToLower();
	S.ReplaceInline(TEXT(" "), TEXT(""));
	FCode C;
	if (S == TEXT("invincibility10"))
	{
		C.Kind = EKind::Invincibility;
		C.Value = Duration;
	}
	else if (S == TEXT("skiptime5") || S == TEXT("skiptime8"))
	{
		C.Kind = EKind::SkipTime;
		C.Value = (S.EndsWith(TEXT("5")) ? 5.f : 8.f) * 60.f;
	}
	else if (S == TEXT("moneyadd10000"))
	{
		C.Kind = EKind::AddMoney;
		C.Value = 10000.f;
	}
	else if ((S.StartsWith(TEXT("skipday")) && S.Len() > 7) || (S.StartsWith(TEXT("skiplevel")) && S.Len() > 9))
	{
		const FString Num = S.Mid(S.StartsWith(TEXT("skiplevel")) ? 9 : 7);
		bool bDigits = Num.Len() <= 9;
		for (const TCHAR Ch : Num)
		{
			bDigits &= FChar::IsDigit(Ch);
		}
		const int32 N = bDigits ? FCString::Atoi(*Num) : 0;
		if (N > 0)
		{
			C.Kind = EKind::SkipDays;
			C.Value = float(N);
		}
	}
	else if (S.StartsWith(TEXT("addhealth10")) && S.Len() > 11)
	{
		const FString Num = S.Mid(11);
		bool bDigits = Num.Len() <= 7;
		for (const TCHAR Ch : Num)
		{
			bDigits &= FChar::IsDigit(Ch);
		}
		const int32 N = bDigits ? FCString::Atoi(*Num) : 0;
		if (N > 0)
		{
			C.Kind = EKind::AddHealth;
			C.Value = float(N);
		}
	}
	return C;
}
