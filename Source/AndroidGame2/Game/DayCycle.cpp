#include "Game/DayCycle.h"

bool FDayClock::Tick(float DeltaSeconds)
{
	if (TimeLeft <= 0.f)
	{
		return false;
	}
	TimeLeft = FMath::Max(0.f, TimeLeft - DeltaSeconds);
	return TimeLeft <= 0.f;
}

void FDayClock::Skip(float Seconds)
{
	// Stop just short of the end, so the normal end-of-day check (all killed?) runs on the next tick.
	TimeLeft = FMath::Max(TimeLeft > 0.01f ? 0.01f : 0.f, TimeLeft - FMath::Max(0.f, Seconds));
}

void FDayClock::StartDay(int32 InDay)
{
	Day = FMath::Max(1, InDay);
	Length = LengthOf(Day);
	TimeLeft = Length;
}

FString FDayClock::Format(float Seconds)
{
	const int32 S = FMath::Max(0, FMath::CeilToInt(Seconds));
	return FString::Printf(TEXT("%d:%02d"), S / 60, S % 60);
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
