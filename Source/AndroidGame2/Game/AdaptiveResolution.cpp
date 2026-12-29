#include "Game/AdaptiveResolution.h"

int32 FAdaptiveResolution::LastStep(float Lines)
{
	int32 Last = 0;
	while (Last + 1 < int32(UE_ARRAY_COUNT(Steps)) && Lines * Steps[Last + 1] >= MinLines)
	{
		++Last;
	}
	return Last;
}

void FAdaptiveResolution::Reset()
{
	*this = FAdaptiveResolution();
}

void FAdaptiveResolution::Tick(float DeltaSeconds, float GpuMs, float Lines)
{
	Step = FMath::Min(Step, LastStep(Lines));
	if (GpuMs <= 0.f || GpuMs > HitchMs)
	{
		return;
	}
	Seconds += DeltaSeconds;
	SumMs += GpuMs;
	++Frames;
	if (Seconds < DownAfter || Frames < 4)
	{
		return;
	}
	const float Average = SumMs / Frames;
	const float Past = Seconds;
	Seconds = SumMs = 0.f;
	Frames = 0;
	if (Average > GoalMs)
	{
		Calm = 0.f;
		// Much too slow: two steps at once.
		Step = FMath::Min(Step + (Average > GoalMs * 1.4f ? 2 : 1), LastStep(Lines));
		return;
	}
	// The time goes with the number of pixels (a little less, in truth: this guess is on the safe side).
	const bool bRoom = Step > 0 && Average * FMath::Square(Steps[Step - 1] / Steps[Step]) < GoalMs * UpMargin;
	Calm = bRoom ? Calm + Past : 0.f;
	if (Calm >= UpAfter)
	{
		Calm = 0.f;
		--Step;
	}
}
