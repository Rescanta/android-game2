#include "Audio/SoundSynth.h"

namespace SoundSynthLocal
{
	constexpr float Fs = float(SoundSynth::SampleRate);

	struct FLowPass
	{
		float A = 0.f, Y = 0.f;
		explicit FLowPass(float CutoffHz) { Set(CutoffHz); }
		void Set(float CutoffHz) { A = FMath::Exp(-2.f * UE_PI * FMath::Max(CutoffHz, 10.f) / Fs); }
		float Run(float X) { Y = (1.f - A) * X + A * Y; return Y; }
	};

	/** Two-pole resonator (a formant / a ringing body), centre frequency may change every sample. */
	struct FResonator
	{
		float Y1 = 0.f, Y2 = 0.f;
		float Run(float X, float Hz, float BandwidthHz)
		{
			const float R = FMath::Exp(-UE_PI * BandwidthHz / Fs);
			const float A1 = 2.f * R * FMath::Cos(2.f * UE_PI * Hz / Fs);
			const float A2 = -R * R;
			const float Y = (1.f - R) * X + A1 * Y1 + A2 * Y2;
			Y2 = Y1;
			Y1 = Y;
			return Y;
		}
	};

	/** Oscillator with a running phase (so pitch sweeps stay smooth). */
	struct FOsc
	{
		float Phase = 0.f; // 0..1
		float Step(float Hz) { Phase += Hz / Fs; Phase -= FMath::FloorToFloat(Phase); return Phase; }
		float Sine(float Hz) { return FMath::Sin(2.f * UE_PI * Step(Hz)); }
		float Square(float Hz) { return Step(Hz) < 0.5f ? 1.f : -1.f; }
		float Saw(float Hz) { return 2.f * Step(Hz) - 1.f; }
	};

	float Env(float T, float Attack, float Decay)
	{
		return T < Attack ? T / Attack : FMath::Exp(-(T - Attack) / Decay);
	}

	/** Exponential sweep From -> To over Seconds (then holds). */
	float Sweep(float T, float From, float To, float Seconds)
	{
		const float A = FMath::Clamp(T / Seconds, 0.f, 1.f);
		return From * FMath::Pow(To / From, A);
	}

	/** Normalise to Gain (0..1 of full scale), fade the last 8 ms, convert to 16 bit. */
	TArray<int16> Finish(TArray<float>& Buf, float Gain)
	{
		const int32 Fade = int32(0.008f * Fs);
		for (int32 i = 0; i < Fade && i < Buf.Num(); ++i)
		{
			Buf[Buf.Num() - 1 - i] *= float(i) / Fade;
		}
		float Peak = 0.f;
		for (const float V : Buf)
		{
			Peak = FMath::Max(Peak, FMath::Abs(V));
		}
		const float K = Gain / FMath::Max(Peak, 1e-5f);
		TArray<int16> Out;
		Out.SetNumUninitialized(Buf.Num());
		for (int32 i = 0; i < Buf.Num(); ++i)
		{
			Out[i] = int16(FMath::Clamp(Buf[i] * K, -1.f, 1.f) * 32767.f);
		}
		return Out;
	}

	TArray<float> Blank(float Seconds)
	{
		TArray<float> B;
		B.SetNumZeroed(FMath::Max(1, int32(Seconds * Fs)));
		return B;
	}
}
using namespace SoundSynthLocal;

TArray<int16> SoundSynth::GunShot(EWeapon Weapon)
{
	Weapon = LooksLike(Weapon); // the special versions sound like the ordinary ones
	FRandomStream Rng(31 + int32(Weapon == EWeapon::Laser ? EWeapon::Pistol : Weapon)); // the laser keeps the pistol's old sound exactly
	FOsc O1, O2;
	switch (Weapon)
	{
	case EWeapon::Confusion:
	{
		// "Wowowowoo": a dizzy tone wobbling up and down as it dies away.
		TArray<float> B = Blank(0.55f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float F = 620.f + 330.f * FMath::Sin(T * 2.f * UE_PI * 11.f) - 300.f * T;
			B[i] = (O1.Sine(F) * 0.8f + O2.Square(F * 0.5f) * 0.15f) * Env(T, 0.01f, 0.25f);
		}
		return Finish(B, 0.6f);
	}
	case EWeapon::WireGun:
	{
		// "Tschk-zzzing": a sharp click, then the wire singing off the drum.
		TArray<float> B = Blank(0.4f);
		FLowPass Lp(3500.f);
		FResonator Ring;
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Click = Lp.Run(N) * Env(T, 0.0005f, 0.012f) * 2.5f + O2.Sine(180.f) * Env(T, 0.001f, 0.03f);
			const float Zing = (O1.Saw(Sweep(T, 700.f, 1900.f, 0.3f)) * 0.25f + Ring.Run(N, Sweep(T, 1800.f, 4200.f, 0.3f), 400.f) * 2.f) * Env(T, 0.03f, 0.13f);
			B[i] = Click + Zing;
		}
		return Finish(B, 0.55f);
	}
	case EWeapon::SwapGun:
	{
		// "Bwoo-OOP-pop": one tone falling while another rises through it, then a pop.
		TArray<float> B = Blank(0.42f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float Cross = (O1.Sine(Sweep(T, 900.f, 160.f, 0.24f)) + O2.Sine(Sweep(T, 160.f, 900.f, 0.24f))) * 0.5f * Env(T, 0.005f, 0.16f);
			const float P = T - 0.26f;
			const float Pop = P > 0.f ? FMath::Sin(2.f * UE_PI * 420.f * P * (1.f + 3.f * P)) * Env(P, 0.001f, 0.035f) : 0.f;
			B[i] = Cross + Pop;
		}
		return Finish(B, 0.65f);
	}
	case EWeapon::Thighs:
	{
		// A bite: a crisp crackle of the skin, then a soft chew.
		TArray<float> B = Blank(0.4f);
		FLowPass Lp(700.f), Hi(5200.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Crack = (Rng.FRand() < 0.03f ? N * 3.f : 0.f) + Hi.Run(N) * 0.35f;
			const float C = T - 0.2f;
			const float Chew = C > 0.f ? Lp.Run(N) * Env(C, 0.03f, 0.05f) * 1.6f : 0.f;
			B[i] = Hi.Run(Crack) * Env(T, 0.002f, 0.06f) * 2.f + Chew;
		}
		return Finish(B, 0.55f);
	}
	case EWeapon::Dash:
	{
		// "Fwoosh": air rushing past, up and away.
		TArray<float> B = Blank(0.36f);
		FLowPass Hi(900.f), Lo(300.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			Hi.Set(Sweep(T, 900.f, 5200.f, 0.22f));
			const float N = Rng.FRandRange(-1.f, 1.f);
			B[i] = (Hi.Run(N) - Lo.Run(N)) * Env(T, 0.03f, 0.1f) * 1.5f + O1.Sine(Sweep(T, 140.f, 60.f, 0.2f)) * Env(T, 0.004f, 0.07f) * 0.7f;
		}
		return Finish(B, 0.55f);
	}
	case EWeapon::Barrels:
	{
		// "Donk": a full steel drum set down: a dull thud, the sheet metal ringing low, a little slosh.
		TArray<float> B = Blank(0.6f);
		FLowPass Thud(260.f), Slosh(900.f);
		FResonator R1, R2, R3;
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Hit = N * Env(T, 0.0005f, 0.006f);
			const float Ring = R1.Run(Hit, 185.f, 7.f) * 1.3f + R2.Run(Hit, 412.f, 11.f) + R3.Run(Hit, 890.f, 22.f) * 0.6f;
			const float Low = (O1.Sine(Sweep(T, 120.f, 62.f, 0.12f)) + Thud.Run(N) * 2.f) * Env(T, 0.002f, 0.07f);
			const float S = T - 0.16f;
			B[i] = Low * 1.2f + Ring * 6.f * Env(T, 0.001f, 0.16f) + (S > 0.f ? Slosh.Run(N) * Env(S, 0.05f, 0.09f) * 0.35f : 0.f);
		}
		return Finish(B, 0.6f);
	}
	case EWeapon::Rage:
	{
		// "Grraah": a short low growl.
		TArray<float> B = Blank(0.5f);
		FLowPass Lp(900.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float Voice = O1.Sine(Sweep(T, 95.f, 150.f, 0.3f)) * (0.6f + 0.4f * FMath::Sin(T * 2.f * UE_PI * 31.f));
			B[i] = FMath::Tanh((Voice * 2.4f + Lp.Run(Rng.FRandRange(-1.f, 1.f)) * 1.2f) * Env(T, 0.03f, 0.2f));
		}
		return Finish(B, 0.55f);
	}
	case EWeapon::JumpBoots:
	{
		// "Boi-oing": a spring.
		TArray<float> B = Blank(0.4f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			B[i] = O1.Sine(Sweep(T, 170.f, 420.f, 0.3f) * (1.f + 0.18f * FMath::Sin(T * 2.f * UE_PI * 26.f))) * Env(T, 0.004f, 0.15f);
		}
		return Finish(B, 0.5f);
	}
	case EWeapon::Pistol:
	{
		// A real handgun report: a hard supersonic crack, the low punch of the blast, a short ringing slap of the
		// slide and a noisy tail dying away (like an echo off the trees).
		TArray<float> B = Blank(0.6f);
		FLowPass Body(1800.f), Tail(900.f), Sub(140.f);
		FResonator Ring;
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Crack = N * Env(T, 0.0002f, 0.0035f) * 2.4f;
			Body.Set(Sweep(T, 5000.f, 700.f, 0.06f));
			const float Blast = Body.Run(N) * Env(T, 0.0008f, 0.035f) * 3.2f;
			const float Punch = (O1.Sine(Sweep(T, 150.f, 48.f, 0.09f)) + Sub.Run(N) * 3.f) * Env(T, 0.001f, 0.06f) * 1.5f;
			const float Slap = Ring.Run(N, 2300.f, 260.f) * Env(T, 0.001f, 0.02f) * 4.f;
			const float Echo = Tail.Run(N) * (Env(T, 0.02f, 0.18f) * 0.45f + Env(FMath::Max(T - 0.13f, 0.f), 0.01f, 0.12f) * 0.25f * (T > 0.13f));
			B[i] = Crack + Blast + Punch + Slap + Echo;
		}
		return Finish(B, 0.85f);
	}
	case EWeapon::Laser:
	{
		// "Pew!": a square chirp diving from high to low, with a click on top (the pistol's old cartoon sound).
		TArray<float> B = Blank(0.2f);
		FLowPass Lp(4000.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float F = Sweep(T, 1500.f, 260.f, 0.18f);
			B[i] = Lp.Run(O1.Square(F)) * Env(T, 0.002f, 0.07f) + Rng.FRandRange(-1.f, 1.f) * Env(T, 0.001f, 0.006f) * 0.8f;
		}
		return Finish(B, 0.55f);
	}
	case EWeapon::Shotgun:
	{
		// "Ka-BLOOF": a fat noise burst, then a big rubbery boing dropping down.
		TArray<float> B = Blank(0.42f);
		FLowPass Lp(2500.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			Lp.Set(Sweep(T, 3500.f, 300.f, 0.2f));
			const float Burst = Lp.Run(Rng.FRandRange(-1.f, 1.f)) * Env(T, 0.002f, 0.09f) * 2.2f;
			const float Boing = O1.Sine(Sweep(T, 240.f, 70.f, 0.35f) * (1.f + 0.06f * FMath::Sin(T * 2.f * UE_PI * 18.f))) * Env(T, 0.01f, 0.14f);
			B[i] = Burst + Boing;
		}
		return Finish(B, 0.7f);
	}
	case EWeapon::MachineGun:
	{
		// A short hard "tak": a crack, a low thump and a quick tail (it repeats ~11 times a second).
		TArray<float> B = Blank(0.16f);
		FLowPass Body(1500.f), Sub(160.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			Body.Set(Sweep(T, 4200.f, 600.f, 0.05f));
			B[i] = N * Env(T, 0.0002f, 0.003f) * 1.8f + Body.Run(N) * Env(T, 0.0006f, 0.025f) * 2.6f
				+ (O1.Sine(Sweep(T, 130.f, 55.f, 0.06f)) + Sub.Run(N) * 2.f) * Env(T, 0.001f, 0.035f) * 1.2f;
		}
		return Finish(B, 0.6f);
	}
	case EWeapon::Rifle:
	{
		// A sharp crack, a deep punch and a long rolling tail: a bigger, drier report than the pistol's.
		TArray<float> B = Blank(0.6f);
		FLowPass Body(2600.f), Tail(1100.f), Sub(120.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			Body.Set(Sweep(T, 5200.f, 500.f, 0.08f));
			const float Crack = N * Env(T, 0.0002f, 0.005f) * 2.6f;
			const float Blast = Body.Run(N) * Env(T, 0.0006f, 0.045f) * 2.4f;
			const float Punch = (O1.Sine(Sweep(T, 120.f, 42.f, 0.1f)) + Sub.Run(N) * 3.f) * Env(T, 0.001f, 0.08f) * 1.6f;
			B[i] = Crack + Blast + Punch + Tail.Run(N) * Env(T, 0.03f, 0.2f) * 0.55f;
		}
		return Finish(B, 0.8f);
	}
	case EWeapon::Sniper:
	{
		// "Pt-CHEWWW": a sharp crack and a long laser-y whistle sliding down.
		TArray<float> B = Blank(0.5f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float F = Sweep(T, 3200.f, 180.f, 0.45f);
			const float Tone = (O1.Sine(F) * 0.7f + O2.Square(F * 0.5f) * 0.3f) * Env(T, 0.003f, 0.16f);
			B[i] = Tone + Rng.FRandRange(-1.f, 1.f) * Env(T, 0.0005f, 0.012f) * 1.3f;
		}
		return Finish(B, 0.65f);
	}
	case EWeapon::Blaster:
	{
		// "BWAAAMP": a buzzy wobbling sawtooth sliding down, with a whoosh of noise.
		TArray<float> B = Blank(0.48f);
		FLowPass Lp(1800.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float Wobble = 1.f + 0.12f * FMath::Sin(T * 2.f * UE_PI * 22.f);
			const float F = Sweep(T, 220.f, 55.f, 0.42f) * Wobble;
			B[i] = Lp.Run(O1.Saw(F) + O2.Saw(F * 1.01f) + Rng.FRandRange(-0.4f, 0.4f)) * Env(T, 0.005f, 0.18f);
		}
		return Finish(B, 0.7f);
	}
	case EWeapon::Shock:
	{
		// "Bzzzzt-zap": a harsh buzzing square, chopped and crackling.
		TArray<float> B = Blank(0.34f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float Chop = O2.Square(38.f) > 0.f ? 1.f : 0.45f;
			const float Crackle = Rng.FRand() < 0.04f ? Rng.FRandRange(-1.f, 1.f) : 0.f;
			B[i] = (O1.Square(Sweep(T, 140.f, 95.f, 0.3f)) * 0.6f * Chop + Crackle) * Env(T, 0.003f, 0.12f);
		}
		return Finish(B, 0.5f);
	}
	case EWeapon::Knife:
	{
		// "Fwoosh": a breathy swish rising and falling.
		TArray<float> B = Blank(0.22f);
		FLowPass Lo(600.f), Hi(600.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			Hi.Set(Sweep(T, 1200.f, 5000.f, 0.1f));
			const float N = Rng.FRandRange(-1.f, 1.f);
			B[i] = (Hi.Run(N) - Lo.Run(N)) * FMath::Sin(UE_PI * FMath::Clamp(T / 0.2f, 0.f, 1.f));
		}
		return Finish(B, 0.4f);
	}
	case EWeapon::Rocket:
	{
		// "FWOOOSH-thump": a launch thump and a roaring hiss rushing away.
		TArray<float> B = Blank(0.55f);
		FLowPass Lp(3000.f), Lo(200.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			Lp.Set(Sweep(T, 4500.f, 700.f, 0.6f));
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Roar = (Lp.Run(N) - Lo.Run(N)) * FMath::Min(T / 0.03f, 1.f) * FMath::Exp(-T / 0.3f) * 1.6f;
			const float Thump = O1.Sine(Sweep(T, 110.f, 45.f, 0.15f)) * Env(T, 0.002f, 0.07f) * 1.4f;
			B[i] = Roar + Thump;
		}
		return Finish(B, 0.8f);
	}
	case EWeapon::C4:
	case EWeapon::Grenade:
	case EWeapon::LongGrenade:
	case EWeapon::Dynamite:
	{
		// A throw: a quick airy "fwip" (plus a pin "tink" for the grenades).
		TArray<float> B = Blank(0.25f);
		FLowPass Lo(500.f), Hi(500.f);
		const bool bPin = Weapon == EWeapon::Grenade || Weapon == EWeapon::LongGrenade;
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			Hi.Set(Sweep(T, 900.f, 3500.f, 0.12f));
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Swish = (Hi.Run(N) - Lo.Run(N)) * FMath::Sin(UE_PI * FMath::Clamp((T - 0.03f) / 0.2f, 0.f, 1.f));
			const float Tink = bPin ? O1.Sine(3100.f) * Env(T, 0.001f, 0.03f) * 0.5f : 0.f;
			B[i] = Swish + Tink;
		}
		return Finish(B, 0.45f);
	}
	case EWeapon::WallGun:
	default:
	{
		// "BLOOP... thunk": a rising cartoon bloop as the brick launches.
		TArray<float> B = Blank(0.36f);
		FLowPass Lp(900.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float Bloop = O1.Sine(Sweep(T, 120.f, 700.f, 0.16f)) * Env(T, 0.01f, 0.1f);
			const float Thunk = Lp.Run(Rng.FRandRange(-1.f, 1.f)) * Env(T, 0.001f, 0.03f) * 2.f + O2.Sine(65.f) * Env(T, 0.001f, 0.06f);
			B[i] = Bloop + Thunk;
		}
		return Finish(B, 0.7f);
	}
	}
}

TArray<int16> SoundSynth::Impact(EImpactSound Sound, int32 Variant)
{
	FRandomStream Rng(9100 + int32(Sound) * 31 + Variant);
	const float Pitch = Rng.FRandRange(0.88f, 1.14f);
	FOsc O1, O2, O3;
	switch (Sound)
	{
	case EImpactSound::Flesh:
	{
		// "Thwap-squish": a meaty slap, then a wet squelch sliding down.
		TArray<float> B = Blank(0.2f);
		FLowPass Lp(900.f);
		FResonator Wet;
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Slap = Lp.Run(N) * Env(T, 0.001f, 0.025f) * 2.f + O1.Sine(110.f * Pitch) * Env(T, 0.001f, 0.04f);
			const float Squish = Wet.Run(N, Sweep(T, 700.f, 280.f, 0.15f) * Pitch, 120.f) * Env(T - 0.02f, 0.02f, 0.05f) * (T > 0.02f ? 1.f : 0.f) * 4.f;
			B[i] = Slap + Squish;
		}
		return Finish(B, 0.6f);
	}
	case EImpactSound::Dirt:
	{
		// "Thup": a dull thud with a spray of grit.
		TArray<float> B = Blank(0.2f);
		FLowPass Lp(500.f * Pitch);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Grit = Rng.FRand() < 0.03f * Env(T, 0.01f, 0.06f) ? Rng.FRandRange(-0.6f, 0.6f) : 0.f;
			B[i] = Lp.Run(N) * Env(T, 0.002f, 0.045f) * 2.5f + O1.Sine(75.f * Pitch) * Env(T, 0.002f, 0.05f) + Grit;
		}
		return Finish(B, 0.55f);
	}
	case EImpactSound::Wall:
	{
		// "Tchak": a hard crack ringing briefly, then a little crumble.
		TArray<float> B = Blank(0.26f);
		FLowPass Lp(2200.f);
		FResonator R1, R2;
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Click = N * Env(T, 0.0003f, 0.004f) * 1.5f;
			const float Knock = (R1.Run(N, 950.f * Pitch, 60.f) + R2.Run(N, 1900.f * Pitch, 90.f) * 0.6f) * Env(T, 0.001f, 0.03f) * 6.f;
			const float Crumble = Lp.Run(N) * (Rng.FRand() < 0.25f ? 1.f : 0.2f) * Env(T - 0.03f, 0.02f, 0.06f) * (T > 0.03f ? 0.6f : 0.f);
			B[i] = Click + Knock + Crumble;
		}
		return Finish(B, 0.55f);
	}
	case EImpactSound::Water:
	{
		// "Plip-bloop": a splash of spray and the classic rising bubble plop.
		TArray<float> B = Blank(0.32f);
		FLowPass Lo(1500.f), Hi(7000.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			const float Spray = (Hi.Run(N) - Lo.Run(N)) * Env(T, 0.003f, 0.07f) * 1.2f;
			const float Pt = T - 0.025f;
			const float Plop = Pt > 0.f ? O1.Sine(Sweep(Pt, 380.f * Pitch, 1500.f * Pitch, 0.07f)) * Env(Pt, 0.004f, 0.05f) : 0.f;
			const float Pt2 = T - 0.12f;
			const float Drip = Pt2 > 0.f ? O2.Sine(Sweep(Pt2, 700.f * Pitch, 1900.f * Pitch, 0.04f)) * Env(Pt2, 0.003f, 0.03f) * 0.4f : 0.f;
			B[i] = Spray + Plop + Drip;
		}
		return Finish(B, 0.55f);
	}
	case EImpactSound::Glass:
	default:
	{
		// "Tink-tinkle": a sharp crack and bright inharmonic rings from falling shards.
		TArray<float> B = Blank(0.55f);
		TArray<float> Onsets = { 0.f };
		for (int32 k = 0; k < 4; ++k)
		{
			Onsets.Add(Rng.FRandRange(0.04f, 0.3f));
		}
		TArray<float> Freqs;
		for (int32 k = 0; k < Onsets.Num(); ++k)
		{
			Freqs.Add(Rng.FRandRange(2600.f, 6200.f));
		}
		TArray<FOsc> Oscs;
		Oscs.SetNum(Onsets.Num() * 2);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			float S = Rng.FRandRange(-1.f, 1.f) * Env(T, 0.0003f, 0.006f) * 1.2f;
			for (int32 k = 0; k < Onsets.Num(); ++k)
			{
				const float D = T - Onsets[k];
				if (D >= 0.f)
				{
					const float Gain = k == 0 ? 1.f : 0.45f;
					S += (Oscs[2 * k].Sine(Freqs[k]) + 0.5f * Oscs[2 * k + 1].Sine(Freqs[k] * 2.76f)) * Env(D, 0.001f, k == 0 ? 0.09f : 0.05f) * Gain;
				}
			}
			B[i] = S;
		}
		return Finish(B, 0.45f);
	}
	}
}

TArray<int16> SoundSynth::MineClick()
{
	FRandomStream Rng(9700);
	TArray<float> B = Blank(0.22f);
	FOsc High, Low;
	FLowPass Hiss(5200.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float Noise = Hiss.Run(Rng.FRandRange(-1.f, 1.f));
		const float H = High.Sine(2700.f), L = Low.Sine(1450.f);
		// The plate goes down, a moment later the pin catches, lower and harder.
		for (const float At : { 0.f, 0.075f })
		{
			if (T >= At)
			{
				const float D = T - At;
				B[i] += (At > 0.f ? 1.f : 0.6f) * (1.4f * Noise * FMath::Exp(-D * 420.f) + 0.55f * H * FMath::Exp(-D * 130.f) + (At > 0.f ? 0.7f : 0.25f) * L * FMath::Exp(-D * 95.f));
			}
		}
	}
	return Finish(B, 0.9f);
}

TArray<int16> SoundSynth::WallRise()
{
	FRandomStream Rng(5150);
	FOsc O;
	FLowPass Lp(400.f);
	TArray<float> B = Blank(0.5f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float Rumble = Lp.Run(Rng.FRandRange(-1.f, 1.f)) * 3.f * FMath::Sin(UE_PI * FMath::Clamp(T / 0.45f, 0.f, 1.f));
		const float Thud = O.Sine(Sweep(T, 90.f, 45.f, 0.2f)) * Env(T, 0.002f, 0.08f);
		B[i] = Rumble + Thud;
	}
	return Finish(B, 0.75f);
}

SoundSynth::FVoice SoundSynth::CreatureVoice(int32 Variant)
{
	FRandomStream Rng(700 + Variant);
	FVoice V;
	V.PitchHz = Rng.FRandRange(200.f, 290.f); // goblin-ish, a bit squeaky
	V.ThroatScale = Rng.FRandRange(1.0f, 1.15f);
	V.Seconds = Rng.FRandRange(0.7f, 0.95f);
	V.Rasp = 0.25f;
	return V;
}

SoundSynth::FVoice SoundSynth::GiantVoice(int32 Variant)
{
	FRandomStream Rng(800 + Variant);
	FVoice V;
	V.PitchHz = Rng.FRandRange(55.f, 75.f); // much deeper
	V.ThroatScale = 0.62f;
	V.Seconds = Rng.FRandRange(1.2f, 1.5f);
	V.Rasp = 0.35f;
	return V;
}

SoundSynth::FVoice SoundSynth::SnakeVoice(int32 Variant)
{
	FRandomStream Rng(900 + Variant);
	FVoice V;
	V.PitchHz = Rng.FRandRange(150.f, 190.f);
	V.ThroatScale = 0.9f;
	V.Seconds = Rng.FRandRange(0.9f, 1.1f);
	V.Rasp = 0.8f; // half hiss
	return V;
}

TArray<int16> SoundSynth::DeathYell(const FVoice& Voice, int32 Variant)
{
	FRandomStream Rng(4242 + Variant * 13 + int32(Voice.PitchHz));
	TArray<float> B = Blank(Voice.Seconds);
	FOsc Glottis, Vibrato;
	FResonator F1, F2, F3;
	FLowPass Breath(3000.f * Voice.ThroatScale);
	const float Dur = Voice.Seconds;
	const float Crack = Rng.FRandRange(1.12f, 1.3f); // pitch jumps up as it starts screaming
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float A = T / Dur; // 0..1 through the yell
		// Pitch: quick rise to the scream, then falling away as it dies; a little wobble and roughness.
		const float Contour = A < 0.15f ? FMath::Lerp(1.f, Crack, A / 0.15f) : FMath::Lerp(Crack, 0.55f, FMath::Pow((A - 0.15f) / 0.85f, 1.4f));
		const float F0 = Voice.PitchHz * Contour * (1.f + 0.025f * Vibrato.Sine(6.5f) + Rng.FRandRange(-0.015f, 0.015f));
		// Glottal pulse: a sawtooth (bright and buzzy), plus breath noise growing into the "gh".
		const float Src = Glottis.Saw(F0);
		const float Gh = FMath::SmoothStep(0.55f, 0.85f, A);
		const float Noise = Breath.Run(Rng.FRandRange(-1.f, 1.f));
		const float Voiced = Src * (1.f - 0.7f * Gh);
		const float Rasp = Noise * (Voice.Rasp + 1.2f * Gh);
		// Formants: "aa" (open mouth) closing towards "gh" (back of the throat).
		const float S = Voice.ThroatScale;
		const float Fm1 = FMath::Lerp(780.f, 380.f, Gh) * S;
		const float Fm2 = FMath::Lerp(1200.f, 950.f, Gh) * S;
		const float Fm3 = 2550.f * S;
		const float X = Voiced + Rasp;
		const float Y = F1.Run(X, Fm1, 90.f) * 1.f + F2.Run(X, Fm2, 110.f) * 0.6f + F3.Run(X, Fm3, 160.f) * 0.25f;
		// Loudness: hits hard, holds, fades out with the breath.
		const float Amp = FMath::Min(T / 0.03f, 1.f) * (A < 0.6f ? 1.f : FMath::Lerp(1.f, 0.f, (A - 0.6f) / 0.4f));
		B[i] = Y * Amp;
	}
	return Finish(B, 0.8f);
}

TArray<int16> SoundSynth::HurtGrunt(const FVoice& Voice, int32 Variant)
{
	FRandomStream Rng(5353 + Variant * 7 + int32(Voice.PitchHz));
	const float Dur = FMath::Clamp(Voice.Seconds * 0.38f, 0.22f, 0.55f);
	TArray<float> B = Blank(Dur);
	FOsc Glottis;
	FResonator F1, F2, F3;
	FLowPass Breath(2500.f * Voice.ThroatScale);
	const float Start = Rng.FRandRange(1.05f, 1.25f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float A = T / Dur;
		// "Uh!" pushed out hard, pitch dropping, closing to a grunt.
		const float F0 = Voice.PitchHz * FMath::Lerp(Start, 0.75f, A) * (1.f + Rng.FRandRange(-0.02f, 0.02f));
		const float Close = FMath::SmoothStep(0.4f, 0.9f, A);
		const float X = Glottis.Saw(F0) * (1.f - 0.5f * Close) + Breath.Run(Rng.FRandRange(-1.f, 1.f)) * (Voice.Rasp + 0.6f * Close);
		const float S = Voice.ThroatScale;
		const float Y = F1.Run(X, FMath::Lerp(620.f, 400.f, Close) * S, 100.f) + F2.Run(X, FMath::Lerp(1050.f, 850.f, Close) * S, 120.f) * 0.55f
			+ F3.Run(X, 2450.f * S, 170.f) * 0.2f;
		B[i] = Y * FMath::Min(T / 0.012f, 1.f) * FMath::Exp(-FMath::Max(0.f, A - 0.3f) * 3.5f);
	}
	return Finish(B, 0.7f);
}

TArray<int16> SoundSynth::Hiss(int32 Variant)
{
	FRandomStream Rng(6000 + Variant);
	const float Seconds = Rng.FRandRange(0.7f, 1.0f);
	TArray<float> B = Blank(Seconds);
	FLowPass Lo(Rng.FRandRange(2800.f, 3600.f)), Top(9000.f);
	FResonator Sibilant;
	const float Centre = Rng.FRandRange(5200.f, 6400.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float N = Rng.FRandRange(-1.f, 1.f);
		const float High = Top.Run(N) - Lo.Run(N); // "sss" band
		const float Ss = High + Sibilant.Run(N, Centre, 1800.f) * 2.f;
		// Swells in, wavers, tails off.
		const float Amp = FMath::Min(T / 0.1f, 1.f) * FMath::Clamp((Seconds - T) / 0.25f, 0.f, 1.f) * (1.f + 0.15f * FMath::Sin(T * 2.f * UE_PI * 7.f));
		B[i] = Ss * Amp;
	}
	return Finish(B, 0.5f);
}

TArray<int16> SoundSynth::MosquitoBuzz()
{
	// Two slightly detuned buzzing voices (they beat 7 times a second) with a nasal formant, a wavering pitch and the
	// 13 Hz wingbeat throb (MosquitoRules::WingHz). All rates are whole Hz over a 1 s loop: it repeats seamlessly.
	const int32 N = FMath::RoundToInt(MosquitoBuzzSeconds * Fs);
	TArray<float> B;
	B.SetNumZeroed(N);
	const double F0[2] = { MosquitoBuzzHz, MosquitoBuzzHz + 7.0 };
	double Phase[2] = { 0.0, 0.31 };
	for (int32 i = 0; i < N; ++i)
	{
		const double T = double(i) / Fs;
		// Pitch wavers (whole cycles per loop: the phase lands back where it started).
		const double Wobble = 0.035 * FMath::Sin(2.0 * UE_DOUBLE_PI * 3.0 * T) + 0.015 * FMath::Sin(2.0 * UE_DOUBLE_PI * 1.0 * T);
		float V = 0.f;
		for (int32 k = 0; k < 2; ++k)
		{
			const double Hz = F0[k] * (1.0 + Wobble);
			// Band-limited sawtooth: harmonics up to ~9 kHz, the 3rd-6th lifted (the thin, nasal whine).
			const double P = 2.0 * UE_DOUBLE_PI * Phase[k];
			for (int32 h = 1; h * Hz < 9000.0; ++h)
			{
				const float Formant = (h >= 3 && h <= 6) ? 1.8f : 1.f;
				V += float(FMath::Sin(P * h) / h) * Formant;
			}
			Phase[k] += Hz / Fs;
		}
		const float Throb = 0.75f + 0.25f * float(FMath::Sin(2.0 * UE_DOUBLE_PI * 13.0 * T));
		B[i] = V * Throb;
	}
	// Normalise (no fade: it loops).
	float Peak = 0.f;
	for (const float V : B)
	{
		Peak = FMath::Max(Peak, FMath::Abs(V));
	}
	const float K = 0.7f / FMath::Max(Peak, 1e-5f);
	TArray<int16> Out;
	Out.SetNumUninitialized(N);
	for (int32 i = 0; i < N; ++i)
	{
		Out[i] = int16(FMath::Clamp(B[i] * K, -1.f, 1.f) * 32767.f);
	}
	return Out;
}

int32 SoundSynth::Peak(const TArray<int16>& Pcm)
{
	int32 P = 0;
	for (const int16 S : Pcm)
	{
		P = FMath::Max(P, FMath::Abs(int32(S)));
	}
	return P;
}

float SoundSynth::ZeroCrossingRate(const TArray<int16>& Pcm)
{
	int32 Crossings = 0;
	for (int32 i = 1; i < Pcm.Num(); ++i)
	{
		Crossings += (Pcm[i - 1] < 0) != (Pcm[i] < 0) ? 1 : 0;
	}
	return Pcm.Num() > 0 ? Crossings * float(SampleRate) / Pcm.Num() : 0.f;
}

TArray<int16> SoundSynth::GiantRoar(int32 Variant)
{
	// A colossal creature far away: a very low, slow "AAAAAGGHHAA" from a huge throat, its highs muffled by the
	// distance (air eats them), then echoes rolling back off the forest and the lake and a long hazy tail.
	FRandomStream Rng(6100 + Variant);
	const float Voice = 3.0f;
	const float Tail = 2.2f;
	TArray<float> Dry = Blank(Voice);
	FOsc Glottis, Wobble, Sub, Flutter;
	FResonator F1, F2, F3;
	FLowPass Breath(900.f), Air(700.f), Air2(700.f);
	const float Pitch = Rng.FRandRange(34.f, 42.f);
	for (int32 i = 0; i < Dry.Num(); ++i)
	{
		const float T = i / Fs;
		const float A = T / Voice;
		// Pitch: a slow swell, a growly dip ("GGHH"), up again for the final "AA" sinking away.
		const float Contour = A < 0.45f ? FMath::Lerp(0.8f, 1.3f, A / 0.45f) : A < 0.62f ? FMath::Lerp(1.3f, 0.85f, (A - 0.45f) / 0.17f)
			: FMath::Lerp(1.1f, 0.65f, (A - 0.62f) / 0.38f);
		const float F0 = Pitch * Contour * (1.f + 0.05f * Wobble.Sine(3.2f) + Rng.FRandRange(-0.04f, 0.04f));
		const float Gh = FMath::Clamp(1.f - FMath::Abs(A - 0.53f) / 0.1f, 0.f, 1.f); // the throaty middle
		// Rough, rattling vocal folds the size of sails: a slow flutter in the loudness.
		const float Rattle = 1.f + 0.3f * Flutter.Sine(F0 * 0.25f);
		const float X = Glottis.Saw(F0) * Rattle * (1.f - 0.4f * Gh) + Breath.Run(Rng.FRandRange(-1.f, 1.f)) * (0.5f + 1.4f * Gh);
		const float S = 0.38f; // a vast throat: every formant low
		const float Y = F1.Run(X, FMath::Lerp(800.f, 420.f, Gh) * S, 90.f) + F2.Run(X, FMath::Lerp(1250.f, 950.f, Gh) * S, 110.f) * 0.6f
			+ F3.Run(X, 2500.f * S, 160.f) * 0.2f;
		const float Rumble = Sub.Sine(F0 * 0.5f) * 0.5f; // chest rumble under it
		const float Amp = FMath::Min(T / 0.35f, 1.f) * (A < 0.7f ? 1.f : FMath::Lerp(1.f, 0.f, (A - 0.7f) / 0.3f));
		// Far away: the highs are gone (two gentle low-passes).
		Dry[i] = Air2.Run(Air.Run(Y + Rumble)) * Amp;
	}
	// Echoes off the treeline / far shore, each later one fainter and duller, then a diffuse tail.
	TArray<float> B = Blank(Voice + Tail);
	static const float Delays[] = { 0.f, 0.29f, 0.53f, 0.84f, 1.21f, 1.67f };
	static const float Gains[] = { 1.f, 0.45f, 0.33f, 0.24f, 0.16f, 0.1f };
	for (int32 e = 0; e < 6; ++e)
	{
		const int32 Off = int32((Delays[e] + Rng.FRandRange(0.f, 0.03f)) * Fs);
		FLowPass Dull(FMath::Max(700.f - 90.f * e, 220.f));
		for (int32 i = 0; i < Dry.Num() && Off + i < B.Num(); ++i)
		{
			const float V = e == 0 ? Dry[i] : Dull.Run(Dry[i]);
			B[Off + i] += V * Gains[e];
		}
	}
	// Diffuse haze: two feedback combs at prime-ish lengths.
	const int32 L1 = int32(0.113f * Fs), L2 = int32(0.171f * Fs);
	TArray<float> C1, C2;
	C1.SetNumZeroed(B.Num());
	C2.SetNumZeroed(B.Num());
	for (int32 i = 0; i < B.Num(); ++i)
	{
		C1[i] = B[i] + (i >= L1 ? C1[i - L1] * 0.62f : 0.f);
		C2[i] = B[i] + (i >= L2 ? C2[i - L2] * 0.58f : 0.f);
	}
	FLowPass Haze(450.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		B[i] = B[i] + Haze.Run(C1[i] + C2[i]) * 0.18f;
	}
	return Finish(B, 0.95f);
}

TArray<int16> SoundSynth::AnacondaRoar(int32 Variant)
{
	// A colossal 16 m serpent's roar: deep, guttural reptilian bellow fused with a ferocious rushing hiss,
	// pushed with saturation and mid-band presence so it carries menacingly even on a phone speaker.
	FRandomStream Rng(6200 + Variant);
	const float Voice = 2.4f;
	const float Tail = 1.5f;
	TArray<float> Dry = Blank(Voice);
	FOsc Glottis, Wobble, Sub, Flutter;
	FResonator F1, F2, F3, Sibilant;
	FLowPass Breath(1800.f), HissLo(1800.f), HissHi(6800.f);
	const float Pitch = Rng.FRandRange(56.f, 66.f);
	const float SibCentre = Rng.FRandRange(3400.f, 4200.f);
	for (int32 i = 0; i < Dry.Num(); ++i)
	{
		const float T = i / Fs;
		const float A = T / Voice;
		// Pitch swells up into a fierce snarl, then drops into a low, hissing exhale.
		const float Contour = A < 0.28f ? FMath::Lerp(0.85f, 1.35f, A / 0.28f)
			: A < 0.62f ? FMath::Lerp(1.35f, 0.95f, (A - 0.28f) / 0.34f)
			: FMath::Lerp(0.95f, 0.58f, (A - 0.62f) / 0.38f);
		const float F0 = Pitch * Contour * (1.f + 0.06f * Wobble.Sine(5.5f) + Rng.FRandRange(-0.04f, 0.04f));
		const float Snarl = FMath::Clamp(1.f - FMath::Abs(A - 0.42f) / 0.24f, 0.f, 1.f);
		const float Rattle = 1.f + 0.42f * Flutter.Sine(F0 * 0.35f);
		const float N = Rng.FRandRange(-1.f, 1.f);
		// Guttural reptilian throat + breathy rasp.
		const float X = Glottis.Saw(F0) * Rattle * (0.85f + 0.35f * Snarl) + Breath.Run(N) * (0.65f + 0.85f * Snarl);
		const float Throat = F1.Run(X, FMath::Lerp(320.f, 560.f, Snarl), 110.f)
			+ F2.Run(X, FMath::Lerp(820.f, 1280.f, Snarl), 160.f) * 0.7f
			+ F3.Run(X, 2100.f, 240.f) * 0.3f;
		const float Rumble = Sub.Sine(F0 * 0.5f) * 0.55f;
		// Ferocious high-pressure serpent hiss surging at the start and tailing out at the end.
		const float HissBand = (HissHi.Run(N) - HissLo.Run(N)) + Sibilant.Run(N, SibCentre, 1400.f) * 1.4f;
		const float HissEnv = 0.38f + 0.45f * FMath::SmoothStep(0.55f, 0.85f, A) + 0.35f * (1.f - FMath::SmoothStep(0.f, 0.25f, A));
		const float BellowAmp = FMath::Min(T / 0.14f, 1.f) * (A < 0.65f ? 1.f : FMath::Lerp(1.f, 0.12f, (A - 0.65f) / 0.35f));
		const float OverallAmp = FMath::Min(T / 0.10f, 1.f) * (A < 0.78f ? 1.f : FMath::Lerp(1.f, 0.f, (A - 0.78f) / 0.22f));
		Dry[i] = ((Throat + Rumble) * BellowAmp + HissBand * HissEnv * 0.42f) * OverallAmp;
	}
	// Saturate & lift mid-highs slightly so the reptilian roar punches through clearly on mobile speakers.
	float DryPeak = 1e-5f;
	for (const float V : Dry)
	{
		DryPeak = FMath::Max(DryPeak, FMath::Abs(V));
	}
	for (float& V : Dry)
	{
		V = FMath::Tanh(V / DryPeak * 2.1f);
	}
	// Outdoor echoes across the lake and treeline.
	TArray<float> B = Blank(Voice + Tail);
	static const float Delays[] = { 0.f, 0.24f, 0.49f, 0.82f };
	static const float Gains[] = { 1.f, 0.36f, 0.22f, 0.12f };
	for (int32 e = 0; e < 4; ++e)
	{
		const int32 Off = int32((Delays[e] + Rng.FRandRange(0.f, 0.025f)) * Fs);
		FLowPass Dull(FMath::Max(1600.f - 320.f * e, 420.f));
		for (int32 i = 0; i < Dry.Num() && Off + i < B.Num(); ++i)
		{
			const float V = e == 0 ? Dry[i] : Dull.Run(Dry[i]);
			B[Off + i] += V * Gains[e];
		}
	}
	return Finish(B, 0.95f);
}

float SoundSynth::Loudness(const TArray<int16>& Pcm)
{
	double Sum = 0.0;
	for (const int16 S : Pcm)
	{
		Sum += double(S) * S;
	}
	return Pcm.Num() > 0 ? float(FMath::Sqrt(Sum / Pcm.Num())) : 0.f;
}

namespace SoundSynthLocal
{
	/** Scales the loudest sample to Drive, then squashes the peaks (tanh): denser and much louder at the same peak. */
	void Saturate(TArray<float>& B, float Drive)
	{
		float Peak = 1e-5f;
		for (const float V : B)
		{
			Peak = FMath::Max(Peak, FMath::Abs(V));
		}
		for (float& V : B)
		{
			V = FMath::Tanh(V / Peak * Drive);
		}
	}

	/** Lifts everything above CutoffHz by 1 + Amount (what a small speaker can play). */
	void Presence(TArray<float>& B, float CutoffHz, float Amount)
	{
		FLowPass Lo(CutoffHz);
		for (float& V : B)
		{
			V += (V - Lo.Run(V)) * Amount;
		}
	}

	/** A big stone hall: a few hard early reflections and a dull ringing tail (4 feedback combs), mixed in by Wet. */
	void StoneHall(TArray<float>& B, float Wet, float Feedback)
	{
		static const float Lengths[] = { 0.0437f, 0.0591f, 0.0733f, 0.0971f };
		const TArray<float> Dry = B;
		for (const float Seconds : Lengths)
		{
			const int32 L = int32(Seconds * Fs);
			TArray<float> C = Dry;
			FLowPass Dull(1500.f);
			for (int32 i = L; i < C.Num(); ++i)
			{
				C[i] += Dull.Run(C[i - L]) * Feedback;
			}
			for (int32 i = L; i < B.Num(); ++i)
			{
				B[i] += C[i - L] * Wet * 0.25f;
			}
		}
	}

	/** One splitting timber: a sharp click and a short woody ring. */
	void AddCrack(TArray<float>& B, float At, float Hz, float Gain, FRandomStream& Rng)
	{
		const int32 Start = int32(At * Fs);
		const int32 Len = int32(0.12f * Fs);
		FResonator Wood, Wood2;
		for (int32 k = 0; k < Len && Start + k < B.Num(); ++k)
		{
			const float T = k / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f) * FMath::Exp(-T / 0.012f);
			B[Start + k] += (N * 0.6f + Wood.Run(N, Hz, 90.f) * 5.f + Wood2.Run(N, Hz * 2.3f, 200.f) * 3.f) * Gain;
		}
	}

	/** Iron bars jumping in their frame: inharmonic clangs. */
	void AddClang(TArray<float>& B, float At, float Hz, float Gain, float Decay)
	{
		static const float Ratios[] = { 1.f, 1.52f, 2.31f, 3.17f, 4.43f };
		const int32 Start = int32(At * Fs);
		const int32 Len = int32(Decay * 5.f * Fs);
		for (int32 k = 0; k < Len && Start + k < B.Num(); ++k)
		{
			const float T = k / Fs;
			float V = 0.f;
			for (int32 p = 0; p < 5; ++p)
			{
				V += FMath::Sin(2.f * UE_PI * Hz * Ratios[p] * T) * FMath::Exp(-T * (1.f + 0.5f * p) / Decay) / (1.f + 0.6f * p);
			}
			B[Start + k] += V * Gain;
		}
	}

	/** The blow itself: a deep falling boom with a punch in the middle a small speaker can play. */
	void AddBoom(TArray<float>& B, float Gain, float Decay, FRandomStream& Rng)
	{
		FOsc Deep, Punch;
		FLowPass Body(420.f), Snap(2600.f);
		for (int32 i = 0; i < B.Num(); ++i)
		{
			const float T = i / Fs;
			const float N = Rng.FRandRange(-1.f, 1.f);
			B[i] += (Deep.Sine(Sweep(T, 92.f, 31.f, 0.5f)) * Env(T, 0.002f, Decay) * 0.9f
				+ Punch.Sine(Sweep(T, 310.f, 95.f, 0.16f)) * Env(T, 0.001f, Decay * 0.5f) * 1.7f
				+ Body.Run(N) * 3.2f * Env(T, 0.002f, Decay * 0.5f)
				+ Snap.Run(N) * 1.4f * Env(T, 0.001f, 0.03f)) * Gain;
		}
	}
}

namespace SoundSynthLocal
{
	/** Two metal parts meeting: a sharp tick and a short inharmonic ring. */
	void AddClick(TArray<float>& B, float At, float Hz, float Gain, float Decay, FRandomStream& Rng)
	{
		static const float Ratios[] = { 1.f, 1.83f, 2.71f };
		const int32 Start = int32(At * Fs), Len = int32(FMath::Max(Decay * 5.f, 0.02f) * Fs);
		FLowPass Lp(5500.f);
		for (int32 k = 0; k < Len && Start + k < B.Num(); ++k)
		{
			const float T = k / Fs;
			float V = Lp.Run(Rng.FRandRange(-1.f, 1.f)) * FMath::Exp(-T / 0.004f) * 2.f;
			for (int32 p = 0; p < 3; ++p)
			{
				V += FMath::Sin(2.f * UE_PI * Hz * Ratios[p] * T) * FMath::Exp(-T * (1.f + p) / Decay) * 0.5f / (1.f + p);
			}
			B[Start + k] += V * Gain;
		}
	}

	/** Something heavy seating: a dull knock. */
	void AddThump(TArray<float>& B, float At, float Hz, float Gain, float Decay, FRandomStream& Rng)
	{
		const int32 Start = int32(At * Fs), Len = int32(Decay * 5.f * Fs);
		FLowPass Lp(Hz * 4.f);
		FOsc O;
		for (int32 k = 0; k < Len && Start + k < B.Num(); ++k)
		{
			const float T = k / Fs;
			B[Start + k] += (O.Sine(Sweep(T, Hz * 1.6f, Hz, 0.03f)) + Lp.Run(Rng.FRandRange(-1.f, 1.f)) * 1.5f) * Env(T, 0.001f, Decay) * Gain;
		}
	}

	/** A part sliding along another (or gas, or a match being struck): a band of noise moving From -> To. */
	void AddSlide(TArray<float>& B, float At, float Len, float From, float To, float Gain, FRandomStream& Rng)
	{
		const int32 Start = int32(At * Fs), Num = int32(Len * Fs);
		FLowPass Hi(From), Lo(From * 0.4f);
		for (int32 k = 0; k < Num && Start + k < B.Num(); ++k)
		{
			const float T = k / Fs, F = Sweep(T, From, To, Len);
			Hi.Set(F);
			Lo.Set(F * 0.4f);
			const float N = Rng.FRandRange(-1.f, 1.f);
			B[Start + k] += (Hi.Run(N) - Lo.Run(N)) * FMath::Sin(UE_PI * k / float(Num)) * Gain;
		}
	}

	/** Electronics: a tone sweeping From -> To. Buzz 0 = a pure tone, 1 = a harsh square. */
	void AddTone(TArray<float>& B, float At, float Len, float From, float To, float Gain, float Buzz)
	{
		const int32 Start = int32(At * Fs), Num = int32(Len * Fs);
		FOsc O;
		for (int32 k = 0; k < Num && Start + k < B.Num(); ++k)
		{
			const float P = O.Step(Sweep(k / Fs, From, To, Len));
			const float Edge = FMath::Clamp(FMath::Min(k, Num - k) / (0.01f * Fs), 0.f, 1.f);
			B[Start + k] += FMath::Lerp(FMath::Sin(2.f * UE_PI * P), P < 0.5f ? 0.6f : -0.6f, Buzz) * Edge * Gain;
		}
	}
}

TArray<int16> SoundSynth::Reload(EWeapon Weapon, float Seconds)
{
	Weapon = LooksLike(Weapon);
	Seconds = FMath::Clamp(Seconds, 0.2f, 6.f);
	const float S = Seconds; // everything happens at a part of the whole, so a faster reload is a faster sound
	FRandomStream Rng(9100 + int32(Weapon));
	TArray<float> B = Blank(Seconds);
	float Gain = 0.55f;
	switch (Weapon)
	{
	case EWeapon::Pistol:
		// Magazine out, a new one slapped in, the slide let go: "tick-shff ... shk-CLACK ... ch-CHAK".
		AddClick(B, 0.16f * S, 2100.f, 0.6f, 0.012f, Rng);
		AddSlide(B, 0.18f * S, 0.12f * S, 2600.f, 1500.f, 0.8f, Rng);
		AddSlide(B, 0.46f * S, 0.1f * S, 1500.f, 3000.f, 0.8f, Rng);
		AddThump(B, 0.56f * S, 210.f, 0.7f, 0.02f, Rng);
		AddClick(B, 0.56f * S, 1500.f, 0.9f, 0.018f, Rng);
		AddSlide(B, 0.72f * S, 0.07f * S, 3000.f, 4200.f, 0.9f, Rng);
		AddClick(B, 0.8f * S, 1750.f, 1.3f, 0.025f, Rng);
		break;
	case EWeapon::Shotgun:
		// Six shells pushed in one by one, then the pump: "shup shup shup ... CHK-CHAK".
		for (int32 i = 0; i < 6; ++i)
		{
			const float At = (0.13f + i * 0.1f) * S;
			AddSlide(B, At, 0.05f * S, 1100.f, 2000.f, 0.7f, Rng);
			AddThump(B, At + 0.05f * S, 260.f + 12.f * i, 0.55f, 0.014f, Rng);
			AddClick(B, At + 0.05f * S, 1200.f, 0.4f, 0.01f, Rng);
		}
		AddSlide(B, 0.76f * S, 0.05f * S, 1500.f, 900.f, 1.6f, Rng);
		AddClick(B, 0.8f * S, 700.f, 1.4f, 0.03f, Rng);
		AddThump(B, 0.8f * S, 150.f, 0.9f, 0.03f, Rng);
		AddSlide(B, 0.85f * S, 0.04f * S, 900.f, 1700.f, 1.6f, Rng);
		AddClick(B, 0.89f * S, 920.f, 1.6f, 0.035f, Rng);
		AddThump(B, 0.89f * S, 180.f, 1.f, 0.03f, Rng);
		break;
	case EWeapon::Sniper:
		// A long bolt drawn back, five thin rounds pressed down, the bolt home and turned shut.
		AddClick(B, 0.12f * S, 2600.f, 0.9f, 0.03f, Rng);
		AddSlide(B, 0.14f * S, 0.11f * S, 3800.f, 1800.f, 1.f, Rng);
		AddClick(B, 0.25f * S, 1300.f, 1.f, 0.04f, Rng);
		for (int32 i = 0; i < 5; ++i)
		{
			AddClick(B, (0.36f + i * 0.065f) * S, 3000.f + 130.f * i, 0.5f, 0.02f, Rng);
		}
		AddSlide(B, 0.74f * S, 0.1f * S, 1800.f, 4000.f, 1.f, Rng);
		AddClick(B, 0.84f * S, 1450.f, 1.2f, 0.04f, Rng);
		AddClick(B, 0.89f * S, 2300.f, 0.9f, 0.05f, Rng);
		break;
	case EWeapon::Rifle:
		// Heavier than the pistol: a big magazine rocked in, the charging handle pulled and let go.
		AddClick(B, 0.13f * S, 1150.f, 0.8f, 0.02f, Rng);
		AddSlide(B, 0.15f * S, 0.12f * S, 1700.f, 900.f, 1.f, Rng);
		AddThump(B, 0.42f * S, 130.f, 0.6f, 0.03f, Rng);
		AddClick(B, 0.5f * S, 820.f, 1.2f, 0.03f, Rng);
		AddThump(B, 0.5f * S, 150.f, 1.f, 0.03f, Rng);
		AddSlide(B, 0.68f * S, 0.1f * S, 1400.f, 2800.f, 1.2f, Rng);
		AddClick(B, 0.79f * S, 1050.f, 1.1f, 0.03f, Rng);
		AddClick(B, 0.85f * S, 780.f, 1.5f, 0.04f, Rng);
		break;
	case EWeapon::MachineGun:
		// The lid up, the belt rattling across, the lid slammed down, the bolt racked twice.
		AddClang(B, 0.12f * S, 620.f, 0.45f, 0.05f);
		for (float At = 0.24f * S; At < 0.58f * S; At += Rng.FRandRange(0.03f, 0.055f))
		{
			AddClick(B, At, Rng.FRandRange(1700.f, 3000.f), Rng.FRandRange(0.35f, 0.7f), 0.014f, Rng);
		}
		AddThump(B, 0.65f * S, 105.f, 1.4f, 0.05f, Rng);
		AddClang(B, 0.65f * S, 480.f, 0.7f, 0.06f);
		for (const float At : { 0.77f, 0.86f })
		{
			AddSlide(B, At * S, 0.04f * S, 1200.f, 2200.f, 1.4f, Rng);
			AddClick(B, (At + 0.045f) * S, 640.f, 1.5f, 0.04f, Rng);
		}
		break;
	case EWeapon::Blaster:
		// Hot gas let out, a new cell dropped in, and it hums back to life.
		AddSlide(B, 0.1f * S, 0.32f * S, 5200.f, 1600.f, 1.1f, Rng);
		AddThump(B, 0.52f * S, 95.f, 1.5f, 0.05f, Rng);
		AddClick(B, 0.52f * S, 540.f, 0.8f, 0.04f, Rng);
		AddTone(B, 0.6f * S, 0.32f * S, 70.f, 260.f, 0.6f, 0.7f);
		AddTone(B, 0.9f * S, 0.06f * S, 520.f, 520.f, 0.5f, 0.3f);
		break;
	case EWeapon::Laser:
		// Power falls away, a crystal clicks in, a thin whine climbs, "bi-bip".
		AddTone(B, 0.1f * S, 0.2f * S, 1500.f, 180.f, 0.35f, 0.f);
		AddClick(B, 0.38f * S, 3400.f, 1.f, 0.05f, Rng);
		AddTone(B, 0.44f * S, 0.4f * S, 260.f, 2300.f, 0.35f, 0.15f);
		AddTone(B, 0.86f * S, 0.04f * S, 1900.f, 1900.f, 0.5f, 0.2f);
		AddTone(B, 0.92f * S, 0.05f * S, 2500.f, 2500.f, 0.5f, 0.2f);
		break;
	case EWeapon::Shock:
		// A heavy switch, sparks spitting faster and faster over a rising buzz, a switch again.
		AddClick(B, 0.12f * S, 900.f, 1.1f, 0.03f, Rng);
		AddTone(B, 0.2f * S, 0.62f * S, 55.f, 170.f, 0.45f, 1.f);
		for (float At = 0.22f; At < 0.8f; At += 0.075f - 0.06f * At)
		{
			AddSlide(B, At * S, 0.012f, 6500.f, 3500.f, 1.6f, Rng);
		}
		AddThump(B, 0.86f * S, 170.f, 1.f, 0.03f, Rng);
		AddClick(B, 0.86f * S, 1000.f, 1.2f, 0.03f, Rng);
		break;
	case EWeapon::Rocket:
		// The lid, a rocket sliding a long way down the tube, a deep stop, the catch.
		AddClang(B, 0.12f * S, 340.f, 0.4f, 0.06f);
		AddSlide(B, 0.26f * S, 0.36f * S, 500.f, 1300.f, 1.7f, Rng);
		AddThump(B, 0.62f * S, 70.f, 2.f, 0.07f, Rng);
		AddClang(B, 0.62f * S, 260.f, 0.4f, 0.07f);
		AddClick(B, 0.84f * S, 1100.f, 1.2f, 0.04f, Rng);
		break;
	case EWeapon::WallGun:
		// A brick set in the breech: stone on stone, then the lever.
		AddSlide(B, 0.2f * S, 0.24f * S, 700.f, 420.f, 2.f, Rng);
		AddCrack(B, 0.5f * S, 330.f, 0.5f, Rng);
		AddThump(B, 0.5f * S, 85.f, 1.4f, 0.05f, Rng);
		AddClick(B, 0.82f * S, 750.f, 1.f, 0.04f, Rng);
		break;
	case EWeapon::C4:
		// Two beeps: armed.
		AddTone(B, 0.25f * S, 0.15f * S, 1250.f, 1250.f, 0.7f, 0.25f);
		AddTone(B, 0.6f * S, 0.25f * S, 1650.f, 1650.f, 0.7f, 0.25f);
		Gain = 0.3f;
		break;
	case EWeapon::Grenade:
		// The pin: "tink-shing".
		AddClick(B, 0.35f * S, 3600.f, 1.f, 0.03f, Rng);
		AddClang(B, 0.55f * S, 2400.f, 0.35f, 0.03f);
		Gain = 0.4f;
		break;
	case EWeapon::LongGrenade:
		// The cap unscrewed (a quick ratchet), then its cord.
		for (int32 i = 0; i < 4; ++i)
		{
			AddClick(B, (0.2f + i * 0.09f) * S, 1300.f + 90.f * i, 0.7f, 0.008f, Rng);
		}
		AddThump(B, 0.7f * S, 320.f, 0.9f, 0.018f, Rng);
		Gain = 0.4f;
		break;
	case EWeapon::Dynamite:
		// A match struck, the fuse fizzing.
		AddSlide(B, 0.12f * S, 0.25f * S, 2200.f, 6500.f, 1.6f, Rng);
		AddSlide(B, 0.35f * S, 0.62f * S, 7000.f, 5200.f, 0.7f, Rng);
		Gain = 0.4f;
		break;
	default:
		AddClick(B, 0.3f * S, 1500.f, 0.8f, 0.02f, Rng);
		AddClick(B, 0.75f * S, 1100.f, 1.f, 0.03f, Rng);
		break;
	}
	return Finish(B, Gain);
}

TArray<int16> SoundSynth::BowShot()
{
	FRandomStream Rng(9400);
	TArray<float> B = Blank(0.9f);
	FOsc String, Second, Third;
	FLowPass Air(2600.f), AirLow(500.f), Knock(1500.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		// The string: drops in pitch as it goes slack, its overtones die first.
		const float F0 = 92.f * (1.f + 0.5f * FMath::Exp(-T * 22.f));
		const float Twang = 0.9f * String.Sine(F0) * FMath::Exp(-T * 6.f) + 0.6f * Second.Sine(F0 * 2.01f) * FMath::Exp(-T * 10.f)
			+ 0.45f * Third.Saw(F0 * 3.02f) * FMath::Exp(-T * 18.f);
		const float Noise = Rng.FRandRange(-1.f, 1.f);
		const float Slap = Knock.Run(Noise) * 2.2f * FMath::Exp(-T * 60.f);
		const float Band = Air.Run(Noise);
		const float Whoosh = (Band - AirLow.Run(Band)) * 1.3f * FMath::Clamp(T / 0.05f, 0.f, 1.f) * FMath::Exp(-T * 5.5f);
		B[i] += Twang + Slap + Whoosh;
	}
	Saturate(B, 2.f);
	return Finish(B, 0.95f);
}

TArray<int16> SoundSynth::FireBreath()
{
	FRandomStream Rng(9410);
	TArray<float> B = Blank(2.2f);
	FOsc Whoomp, Flutter, Flutter2;
	FLowPass Roar(900.f), Body(260.f), Hiss(4200.f), HissLow(1500.f), Wander(7.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float Noise = Rng.FRandRange(-1.f, 1.f);
		const float Amp = FMath::Min(T / 0.07f, 1.f) * (T < 1.55f ? 1.f : FMath::Exp(-(T - 1.55f) * 7.f));
		const float Unsteady = 0.75f + 0.17f * Flutter.Sine(13.f) + 0.12f * Flutter2.Sine(21.7f) + 3.f * Wander.Run(Noise);
		const float High = Hiss.Run(Noise);
		const float Jet = 2.6f * Roar.Run(Noise) + 3.f * Body.Run(Noise) + 0.8f * (High - HissLow.Run(High));
		B[i] += Jet * Unsteady * Amp + 1.1f * Whoomp.Sine(48.f + 70.f * FMath::Exp(-T * 14.f)) * FMath::Exp(-T * 7.f);
	}
	for (float T = 0.1f; T < 1.7f; T += Rng.FRandRange(0.03f, 0.11f))
	{
		AddCrack(B, T, Rng.FRandRange(700.f, 1900.f), Rng.FRandRange(0.15f, 0.4f), Rng);
	}
	Saturate(B, 1.6f);
	return Finish(B, 0.95f);
}

TArray<int16> SoundSynth::GateSlam(int32 Variant)
{
	FRandomStream Rng(9100 + Variant);
	TArray<float> B = Blank(2.4f);
	AddBoom(B, 1.f, 0.34f, Rng);
	for (int32 i = 0; i < 7; ++i)
	{
		AddCrack(B, 0.01f + 0.05f * i + Rng.FRandRange(0.f, 0.04f), Rng.FRandRange(380.f, 950.f), 2.4f * FMath::Exp(-i / 3.f), Rng);
	}
	for (int32 i = 0; i < 5; ++i)
	{
		AddClang(B, 0.02f + 0.085f * i + Rng.FRandRange(0.f, 0.03f), Rng.FRandRange(240.f, 420.f), 0.4f * FMath::Exp(-i / 2.5f), 0.16f);
	}
	Presence(B, 500.f, 1.f);
	StoneHall(B, 1.1f, 0.72f);
	Saturate(B, 8.f);
	return Finish(B, 0.97f);
}

TArray<int16> SoundSynth::GateRoar(int32 Variant)
{
	FRandomStream Rng(9200 + Variant);
	const float Voice = 2.9f;
	TArray<float> B = Blank(Voice + 1.1f);
	FOsc Low, High, Sub, Growl, Shake;
	FResonator F1, F2, F3, F4;
	FLowPass Breath(3200.f), Jitter(35.f);
	const float Pitch = Rng.FRandRange(62.f, 74.f);
	const int32 VoiceSamples = int32(Voice * Fs);
	for (int32 i = 0; i < VoiceSamples; ++i)
	{
		const float T = i / Fs;
		const float A = T / Voice;
		// Rises from a growl, tears open into a scream, holds it trembling, then sinks into a gurgling growl.
		const float Rise = A < 0.22f ? FMath::Lerp(0.7f, 1.75f, FMath::Pow(A / 0.22f, 1.6f)) : A < 0.6f ? FMath::Lerp(1.75f, 1.5f, (A - 0.22f) / 0.38f)
			: FMath::Lerp(1.5f, 0.55f, (A - 0.6f) / 0.4f);
		const float Scream = FMath::Clamp(1.f - FMath::Abs(A - 0.4f) / 0.26f, 0.f, 1.f);
		const float F0 = Pitch * Rise * (1.f + 0.035f * Shake.Sine(6.5f) + 2.2f * Jitter.Run(Rng.FRandRange(-0.1f, 0.1f)));
		// Two throats a sour interval apart (a tritone), chopped up by a slow, uneven growl.
		const float Chop = 0.55f + 0.45f * Growl.Sine(FMath::Lerp(24.f, 38.f, Scream));
		const float Src = (Low.Saw(F0) + 0.75f * High.Saw(F0 * 1.414f)) * FMath::Lerp(Chop, 0.75f + 0.25f * Chop, Scream)
			+ Breath.Run(Rng.FRandRange(-1.f, 1.f)) * (0.7f + 1.3f * Scream);
		const float Open = FMath::Lerp(0.62f, 1.f, FMath::Max(Scream, A < 0.22f ? A / 0.22f : 0.f));
		const float Y = F1.Run(Src, 560.f * Open, 95.f) + 0.85f * F2.Run(Src, 1020.f * Open, 130.f) + 1.3f * F3.Run(Src, 2150.f * Open, 220.f)
			+ Scream * 1.3f * F4.Run(Src, 3050.f, 320.f);
		const float Amp = FMath::Min(T / 0.12f, 1.f) * (A < 0.72f ? 1.f : FMath::Lerp(1.f, 0.f, (A - 0.72f) / 0.28f));
		B[i] = (Y + 0.35f * Sub.Sine(F0 * 0.5f)) * Amp;
	}
	Presence(B, 900.f, 3.5f);
	Saturate(B, 2.6f);
	StoneHall(B, 0.8f, 0.7f);
	Saturate(B, 2.2f);
	return Finish(B, 0.97f);
}

TArray<int16> SoundSynth::GateBurst()
{
	FRandomStream Rng(9301);
	TArray<float> B = Blank(4.2f);
	AddBoom(B, 1.5f, 0.6f, Rng);
	// A storm of splitting timber, thinning out as the pieces land.
	for (float T = 0.f; T < 2.4f; T += Rng.FRandRange(0.015f, 0.05f) * (1.f + T * 2.2f))
	{
		AddCrack(B, T, Rng.FRandRange(260.f, 1100.f), 1.9f * FMath::Exp(-T / 0.9f), Rng);
	}
	// The iron bars torn out and tumbling over the stone floor.
	for (float T = 0.05f; T < 2.2f; T += Rng.FRandRange(0.11f, 0.24f))
	{
		AddClang(B, T, Rng.FRandRange(170.f, 460.f), 0.55f * FMath::Exp(-T / 1.1f), 0.22f);
	}
	// Two heavy door leaves slamming down after the blow.
	for (const float At : { 0.42f, 0.78f })
	{
		const int32 Start = int32(At * Fs);
		TArray<float> Thud = Blank(1.f);
		AddBoom(Thud, 0.9f, 0.25f, Rng);
		for (int32 k = 0; k < Thud.Num() && Start + k < B.Num(); ++k)
		{
			B[Start + k] += Thud[k];
		}
	}
	Presence(B, 500.f, 1.2f);
	StoneHall(B, 1.2f, 0.78f);
	Saturate(B, 8.f);
	return Finish(B, 0.98f);
}

TArray<int16> SoundSynth::Explosion(int32 Variant)
{
	// "KA-BOOM": a sharp crack, a huge low thump and a long rumbling tail of noise.
	FRandomStream Rng(7300 + Variant);
	const float Dur = 1.6f;
	TArray<float> B = Blank(Dur);
	FOsc Thump;
	FLowPass Lp(3000.f), Rumble(180.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		Lp.Set(Sweep(T, 5000.f, 250.f, 0.5f));
		const float N = Rng.FRandRange(-1.f, 1.f);
		const float Crack = Lp.Run(N) * Env(T, 0.001f, 0.12f) * 2.f;
		const float Boom = Thump.Sine(Sweep(T, 85.f, 28.f, 0.6f)) * Env(T, 0.004f, 0.35f) * 1.6f;
		const float Tail = Rumble.Run(N) * 4.f * Env(T, 0.05f, 0.5f);
		B[i] = Crack + Boom + Tail;
	}
	return Finish(B, 0.95f);
}

namespace SoundSynthLocal
{
	/** One gold coin hitting the others: two bright inharmonic rings with a tiny click. */
	void AddCoin(TArray<float>& B, float At, float Pitch, float Gain, FRandomStream& Rng)
	{
		const int32 Start = int32(At * Fs);
		const int32 Len = int32(0.35f * Fs);
		const float P2 = Pitch * Rng.FRandRange(2.6f, 2.9f);
		for (int32 k = 0; k < Len && Start + k < B.Num(); ++k)
		{
			const float T = k / Fs;
			const float Ring = FMath::Sin(2.f * UE_PI * Pitch * T) * FMath::Exp(-T / 0.09f) + 0.6f * FMath::Sin(2.f * UE_PI * P2 * T) * FMath::Exp(-T / 0.05f);
			const float Click = T < 0.002f ? Rng.FRandRange(-1.f, 1.f) : 0.f;
			B[Start + k] += (Ring + Click) * Gain;
		}
	}
}

TArray<int16> SoundSynth::CoinsSell()
{
	FRandomStream Rng(8101);
	TArray<float> B = Blank(0.75f);
	const float Times[] = { 0.f, 0.13f, 0.24f, 0.33f };
	for (int32 i = 0; i < 4; ++i)
	{
		AddCoin(B, Times[i], Rng.FRandRange(2300.f, 3300.f), 1.f - i * 0.12f, Rng);
	}
	return Finish(B, 0.6f);
}

TArray<int16> SoundSynth::CoinsPour()
{
	// A rush of many coins: dense at first, thinning out as the bag empties, with a cloth rustle under it.
	FRandomStream Rng(8202);
	const float Dur = 1.3f;
	TArray<float> B = Blank(Dur);
	FLowPass Lo(900.f), Hi(900.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float N = Rng.FRandRange(-1.f, 1.f);
		B[i] += (Hi.Run(N) - Lo.Run(N) * 0.5f) * 0.12f * FMath::Exp(-T / 0.5f);
	}
	float T = 0.02f;
	while (T < Dur - 0.3f)
	{
		AddCoin(B, T, Rng.FRandRange(1900.f, 3600.f), Rng.FRandRange(0.35f, 0.8f) * FMath::Exp(-T / 0.7f), Rng);
		T += Rng.FRandRange(0.012f, 0.03f) + T * 0.05f;
	}
	return Finish(B, 0.65f);
}

TArray<int16> SoundSynth::UpgradeDone()
{
	// "Clank!" then a rising three-note sparkle.
	FRandomStream Rng(8303);
	TArray<float> B = Blank(0.8f);
	FLowPass Lp(2500.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		const float Clank = (FMath::Sin(2.f * UE_PI * 420.f * T) + 0.7f * FMath::Sin(2.f * UE_PI * 1130.f * T) + Lp.Run(Rng.FRandRange(-1.f, 1.f)) * 2.f)
			* Env(T, 0.001f, 0.06f);
		float Sparkle = 0.f;
		const float Notes[] = { 1046.5f, 1318.5f, 1568.f };
		for (int32 n = 0; n < 3; ++n)
		{
			const float Tn = T - 0.12f - n * 0.1f;
			if (Tn > 0.f)
			{
				Sparkle += (FMath::Sin(2.f * UE_PI * Notes[n] * Tn) + 0.3f * FMath::Sin(4.f * UE_PI * Notes[n] * Tn)) * Env(Tn, 0.004f, 0.18f) * 0.5f;
			}
		}
		B[i] = Clank + Sparkle;
	}
	return Finish(B, 0.6f);
}

TArray<int16> SoundSynth::VictoryFanfare()
{
	// ~5.0 s heroic brass + timpani + bell fanfare:
	// 0.00-1.15s: rising brass call (C4 -> E4 -> G4 -> C5)
	// 1.15-2.05s: dramatic lift (G4 -> A4 -> B4)
	// 2.05-5.00s: triumphant sustained C major chord (C4+G4+C5+E5+G5+C6) with timpani hits & bell shimmer.
	FRandomStream Rng(9401);
	const float Dur = 5.0f;
	TArray<float> B = Blank(Dur);

	auto Brass = [](float Freq, float LocalT, float NoteDur) -> float
	{
		if (LocalT < 0.f || LocalT > NoteDur + 0.35f)
		{
			return 0.f;
		}
		const float Attack = FMath::Min(1.f, LocalT / 0.035f);
		const float Release = LocalT > NoteDur ? FMath::Exp(-(LocalT - NoteDur) / 0.14f) : 1.f;
		const float Vib = 1.f + 0.004f * FMath::Sin(2.f * UE_PI * 5.2f * LocalT) * FMath::Clamp(LocalT * 2.f, 0.f, 1.f);
		const float Ph = 2.f * UE_PI * Freq * Vib * LocalT;
		const float Horn = FMath::Sin(Ph) + 0.55f * FMath::Sin(2.f * Ph) + 0.32f * FMath::Sin(3.f * Ph) + 0.16f * FMath::Sin(4.f * Ph) + 0.08f * FMath::Sin(5.f * Ph);
		return Horn * Attack * Release;
	};

	struct FNote { float Start, Dur, Hz, Gain; };
	const FNote Melody[] = {
		// Opening fanfare call
		{ 0.00f, 0.24f, 261.63f, 0.40f }, // C4
		{ 0.25f, 0.24f, 329.63f, 0.42f }, // E4
		{ 0.50f, 0.24f, 392.00f, 0.45f }, // G4
		{ 0.75f, 0.42f, 523.25f, 0.52f }, // C5
		// Bridge lift
		{ 1.22f, 0.24f, 392.00f, 0.45f }, // G4
		{ 1.48f, 0.24f, 440.00f, 0.48f }, // A4
		{ 1.74f, 0.32f, 493.88f, 0.50f }, // B4
		// Final heroic C-major chord (sustained to 5s)
		{ 2.08f, 2.40f, 130.81f, 0.35f }, // C3 bass
		{ 2.08f, 2.40f, 261.63f, 0.34f }, // C4
		{ 2.08f, 2.40f, 392.00f, 0.32f }, // G4
		{ 2.08f, 2.40f, 523.25f, 0.42f }, // C5
		{ 2.08f, 2.40f, 659.25f, 0.36f }, // E5
		{ 2.08f, 2.40f, 783.99f, 0.28f }, // G5
		{ 2.35f, 2.10f, 1046.5f, 0.22f }, // C6 high shimmer
	};

	const float TimpaniAt[] = { 0.00f, 0.75f, 1.74f, 2.08f };
	FLowPass DrumLp(220.f);
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		float S = 0.f;
		for (const FNote& N : Melody)
		{
			S += Brass(N.Hz, T - N.Start, N.Dur) * N.Gain;
		}
		// Kettle drum hits
		for (const float At : TimpaniAt)
		{
			const float Lt = T - At;
			if (Lt >= 0.f && Lt < 0.6f)
			{
				const float Pitch = 98.f + 45.f * FMath::Exp(-Lt / 0.04f);
				const float Skin = FMath::Sin(2.f * UE_PI * Pitch * Lt) + 0.35f * DrumLp.Run(Rng.FRandRange(-1.f, 1.f));
				S += Skin * FMath::Exp(-Lt / 0.16f) * 0.55f;
			}
		}
		// Bell sparkle on the final chord
		const float BellT = T - 2.08f;
		if (BellT >= 0.f)
		{
			const float Bell = FMath::Sin(2.f * UE_PI * 1046.5f * BellT) * FMath::Exp(-BellT / 0.9f)
				+ 0.5f * FMath::Sin(2.f * UE_PI * 1567.98f * BellT) * FMath::Exp(-BellT / 0.7f);
			S += Bell * 0.18f;
		}
		B[i] = S;
	}
	return Finish(B, 0.85f);
}

TArray<int16> SoundSynth::KillConfirm(bool bAssist)
{
	// Crisp, punchy kill / assist confirmation chime (~0.26 s).
	const float Dur = 0.26f;
	TArray<float> B = Blank(Dur);
	const float F1 = bAssist ? 659.25f : 880.f;   // E5 (assist) vs A5 (kill)
	const float F2 = bAssist ? 880.f : 1318.51f;  // A5 (assist) vs E6 (kill)
	for (int32 i = 0; i < B.Num(); ++i)
	{
		const float T = i / Fs;
		float S = 0.f;
		// Crisp transient tick
		if (T < 0.018f)
		{
			S += FMath::Sin(2.f * UE_PI * 2400.f * T) * (1.f - T / 0.018f) * 0.45f;
		}
		// First bright ping
		S += (FMath::Sin(2.f * UE_PI * F1 * T) + 0.3f * FMath::Sin(4.f * UE_PI * F1 * T)) * Env(T, 0.002f, 0.075f) * 0.65f;
		// Second rising ping
		const float T2 = T - 0.065f;
		if (T2 > 0.f)
		{
			S += (FMath::Sin(2.f * UE_PI * F2 * T2) + 0.25f * FMath::Sin(4.f * UE_PI * F2 * T2)) * Env(T2, 0.002f, 0.14f) * 0.75f;
		}
		B[i] = S;
	}
	return Finish(B, bAssist ? 0.45f : 0.58f);
}
