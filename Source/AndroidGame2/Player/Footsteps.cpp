#include "Player/Footsteps.h"

namespace FootstepsLocal
{
	/** Simple one-pole filters and envelopes for the step synthesis. */
	struct FOnePole
	{
		float A = 0.f, Y = 0.f;
		FOnePole(float CutoffHz) { A = FMath::Exp(-2.f * UE_PI * CutoffHz / Footsteps::SampleRate); }
		float Low(float X) { Y = (1.f - A) * X + A * Y; return Y; }
	};

	float Env(float T, float Attack, float Decay)
	{
		return T < Attack ? T / Attack : FMath::Exp(-(T - Attack) / Decay);
	}
}

TArray<int16> Footsteps::Synthesize(ESurface Surface, int32 Variant)
{
	using namespace FootstepsLocal;
	FRandomStream Rng(1000 * int32(Surface) + Variant + 7);
	const float Pitch = Rng.FRandRange(0.88f, 1.12f);
	float Seconds = 0.2f;
	float Gain = 0.5f;
	switch (Surface)
	{
	case ESurface::Grass: Seconds = 0.24f; Gain = 0.32f; break;
	case ESurface::Floor: Seconds = 0.18f; Gain = 0.55f; break;
	case ESurface::Ruins: Seconds = 0.22f; Gain = 0.28f; break;
	default: Seconds = 0.22f; Gain = 0.5f; break;
	}
	const int32 N = int32(Seconds * SampleRate);
	TArray<float> Out;
	Out.SetNumZeroed(N);
	FOnePole LowA(Surface == ESurface::Grass ? 5500.f : Surface == ESurface::Ruins ? 1450.f * Pitch : 1600.f * Pitch);
	FOnePole LowB(Surface == ESurface::Grass ? 1400.f : Surface == ESurface::Ruins ? 380.f : 300.f);
	FOnePole SmoothDust(1800.f);
	// Heel then toe: two hits a few tens of ms apart.
	const float Toe = Rng.FRandRange(0.045f, 0.07f);
	// Dirt: random grit grains over the step.
	TArray<float> Grains;
	for (int32 i = 0; i < 26; ++i)
	{
		Grains.Add(Rng.FRandRange(0.f, 0.14f));
	}
	float Phase = 0.f;
	for (int32 i = 0; i < N; ++i)
	{
		const float T = float(i) / SampleRate;
		const float Noise = Rng.FRandRange(-1.f, 1.f);
		const float Hit = FootstepsLocal::Env(T, 0.004f, 0.03f) + 0.7f * (T > Toe ? FootstepsLocal::Env(T - Toe, 0.004f, 0.035f) : 0.f);
		float S = 0.f;
		switch (Surface)
		{
		case ESurface::Grass:
		{
			// Swishing blades: bright noise (band between the two low-passes) with a softer, longer envelope.
			const float Band = LowA.Low(Noise) - LowB.Low(Noise);
			const float Swish = FootstepsLocal::Env(T, 0.02f, 0.05f) + 0.8f * (T > Toe ? FootstepsLocal::Env(T - Toe, 0.025f, 0.06f) : 0.f);
			S = Band * Swish * 2.2f;
			break;
		}
		case ESurface::Floor:
		{
			// A knock: low thump plus a short woody ring and a click.
			Phase += 2.f * UE_PI * (110.f * Pitch) / SampleRate;
			const float Thump = FMath::Sin(Phase) * Hit;
			const float Ring = FMath::Sin(Phase * 2.7f) * 0.45f * Hit;
			const float Click = LowA.Low(Noise) * FootstepsLocal::Env(T, 0.001f, 0.006f) * 1.5f;
			S = Thump + Ring + Click;
			break;
		}
		case ESurface::Ruins:
		{
			// Survival 2 arena: warm, smooth, ear-pleasing dusty-stone step — soft low boot cushion settling gently
			// (no harsh woody knock or sharp click) blended with a silky band-limited sand/dust brush.
			const float Freq = FMath::Lerp(72.f, 48.f, FMath::Min(T / 0.09f, 1.f)) * Pitch;
			Phase += 2.f * UE_PI * Freq / SampleRate;
			const float SoftPad = FootstepsLocal::Env(T, 0.012f, 0.042f) + 0.55f * (T > Toe ? FootstepsLocal::Env(T - Toe, 0.014f, 0.046f) : 0.f);
			const float Cushion = FMath::Sin(Phase) * SoftPad * 0.85f;
			const float DustBand = SmoothDust.Low(LowA.Low(Noise) - LowB.Low(Noise));
			const float Brush = FootstepsLocal::Env(T, 0.018f, 0.050f) + 0.65f * (T > Toe ? FootstepsLocal::Env(T - Toe, 0.020f, 0.055f) : 0.f);
			S = Cushion + DustBand * Brush * 1.15f;
			break;
		}
		default:
		{
			// Crunch: muffled noise under the foot plus little grains of grit cracking.
			float Grit = 0.f;
			for (const float G : Grains)
			{
				const float D = T - G;
				if (D >= 0.f && D < 0.006f)
				{
					Grit += FMath::Exp(-D / 0.0015f);
				}
			}
			Phase += 2.f * UE_PI * (70.f * Pitch) / SampleRate;
			S = LowA.Low(Noise) * Hit * 1.6f + Noise * Grit * 0.35f + FMath::Sin(Phase) * Hit * 0.5f;
			break;
		}
		}
		// Fade the last 10 ms so there is no click at the end.
		const float Tail = FMath::Clamp((Seconds - T) / 0.01f, 0.f, 1.f);
		Out[i] = S * Tail;
	}
	float Peak = 0.f;
	for (const float V : Out)
	{
		Peak = FMath::Max(Peak, FMath::Abs(V));
	}
	const float Norm = Gain / FMath::Max(Peak, 1e-4f) * Rng.FRandRange(0.85f, 1.f);
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i)
	{
		Pcm[i] = int16(FMath::Clamp(Out[i] * Norm, -1.f, 1.f) * 32767.f);
	}
	return Pcm;
}

Footsteps::ESurface Footsteps::SurfaceFor(bool bTerrain, const FLinearColor& W)
{
	if (!bTerrain)
	{
		return ESurface::Floor;
	}
	return W.R + W.B > 0.5f ? ESurface::Dirt : ESurface::Grass;
}
