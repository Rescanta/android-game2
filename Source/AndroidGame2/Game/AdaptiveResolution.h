#pragma once

#include "CoreMinimal.h"

/**
 * SETTINGS -> ADAPTIVE: the 3D picture gets fewer lines while the graphics chip can't keep up, and gets them back once it can
 * (the buttons and texts stay as sharp as ever). Plain C++, unit tested; FGameSettings::ApplyResolution feeds and uses it.
 *  - goes by the time the GRAPHICS CHIP needs for a frame: when the processor is what is slow, a blurrier picture wouldn't help,
 *  - down quickly (a fight begins now), up slowly and only if the next step up is sure to be fast enough, so it never see-saws,
 *  - in a few steps, as every change makes the renderer set up new buffers.
 */
struct ANDROIDGAME2_API FAdaptiveResolution
{
	/** The graphics chip should be done with a frame in this time (ms). */
	static constexpr float GoalMs = 1000.f / 40.f;
	/** Shares of the chosen resolution's lines, from all to fewest. */
	static constexpr float Steps[] = { 1.f, 0.88f, 0.77f, 0.68f, 0.6f, 0.53f, 0.47f, 0.4f };
	/** Never fewer lines than this, whatever was chosen. */
	static constexpr float MinLines = 250.f;
	static constexpr float DownAfter = 0.35f, UpAfter = 2.5f; // seconds
	/** Up only if the next step is guessed to need less than this share of the goal. */
	static constexpr float UpMargin = 0.85f;
	/** A frame this long is the game loading something, not the picture being too big. */
	static constexpr float HitchMs = 250.f;

	/** Call every frame with the graphics chip's time for one (0 = not known: nothing changes). Lines = the chosen resolution's. */
	void Tick(float DeltaSeconds, float GpuMs, float Lines);
	void Reset();
	float GetShare() const { return Steps[Step]; }

	static int32 LastStep(float Lines);

private:
	int32 Step = 0;
	float Seconds = 0.f; // of the average below
	float SumMs = 0.f;
	int32 Frames = 0;
	float Calm = 0.f;    // how long there has been room for the next step up
};
