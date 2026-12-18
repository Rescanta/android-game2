#pragma once

#include "CoreMinimal.h"

/** Frames per second averaged over a short window, so the on-screen number is readable (not flickering). */
struct FFpsCounter
{
	float Window = 0.5f;

	void Tick(float DeltaSeconds)
	{
		if (DeltaSeconds <= 0.f)
		{
			return;
		}
		Frames++;
		Time += DeltaSeconds;
		if (Time >= Window)
		{
			Fps = Frames / Time;
			Frames = 0;
			Time = 0.f;
		}
	}

	/** 0 until the first window has passed. */
	float Get() const { return Fps; }

private:
	int32 Frames = 0;
	float Time = 0.f;
	float Fps = 0.f;
};
