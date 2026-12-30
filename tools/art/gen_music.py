#!/usr/bin/env python3
"""
Procedural 16-bit console (YM2612 FM + SN76489 PSG + DAC drums)
instrumental music generator for AndroidGame2.

No singing or lyrics. Produces 11 distinct, seamlessly looping 32 kHz 16-bit PCM WAV files:
  - S_Music_Menu.wav           (Main Menu: classic upbeat 128 BPM D-major 16-bit adventure)
  - S_Music_Lake.wav           (Lake Map: fast 150 BPM A-minor action combat soundtrack)
  - S_Music_Lake_Intense.wav   (Lake Map Intense <30% HP: blistering 174 BPM hyper-action chase)
  - S_Music_Castle.wav         (Castle Defence: serious 112 BPM D-minor gothic war-march — organ, dark strings, timpani, bells)
  - S_Music_Castle_Intense.wav (Castle Defence Intense <30% HP: urgent 156 BPM dark gothic siege crisis)
  - S_Music_Fog.wav            (FOG survival map: creeping 96 BPM C-minor suspense — heartbeat, cold pads, lost bells)
  - S_Music_Nothingness.wav    (NOTHINGNESS, the plain grey square: sparse hypnotic 108 BPM E-Dorian pulse in empty space)
  - S_Music_Ruins.wav          (RUINS arena: heavy 138 BPM E-Phrygian pit-fight — toms, power chords, grim lead)
  - S_Music_Lake_Briefing.wav  (screen before each Lake day: very calm 75 BPM A minor = the Lake theme at half speed, no drums)
  - S_Music_Labyrinth.wav      (Labyrinth mode: slow catchy 88 BPM G-minor 16-bit FM groove — fretless bass, crystal chime, warm lead, lush 7th/9th keys)
  - S_Music_GrandCastle.wav    (Grand Castle 4-floor survival: energetic 144 BPM E-minor Sega/Tekken arcade fighter — stereo breakbeats, distorted guitars, acid synth, brass & castle strings)

Usage: gen_music.py [out_dir] [track names without .wav ...]   (no names = all of them)

All tails wrap around the exact loop length so every track loops cleanly with zero clicks.
Deterministic output (fixed RNG seeds).
"""

import math
import os
import sys
import wave
import numpy as np

SR = 32000


def midi_hz(note: float) -> float:
	return 440.0 * (2.0 ** ((note - 69.0) / 12.0))


def add_wrapped(buf: np.ndarray, start: int, sig: np.ndarray, gain: float = 1.0) -> None:
	"""Mix `sig * gain` into `buf` at `start`, wrapping seamlessly across the loop boundary."""
	n = len(buf)
	m = len(sig)
	if m == 0 or gain == 0.0:
		return
	start = start % n
	if start + m <= n:
		buf[start:start + m] += sig * gain
	else:
		first = n - start
		buf[start:] += sig[:first] * gain
		rem = m - first
		if rem <= n:
			buf[:rem] += sig[first:] * gain
		else:
			off = first
			while off < m:
				chunk = min(n, m - off)
				buf[:chunk] += sig[off:off + chunk] * gain
				off += chunk


def adsr_env(n: int, dur_samples: int, a: float, d: float, s: float, r: float) -> np.ndarray:
	"""Linear-attack / exponential-decay / sustain / exponential-release envelope."""
	env = np.zeros(n, dtype=np.float64)
	na = max(1, int(a * SR))
	nd = max(1, int(d * SR))
	nr = max(1, int(r * SR))
	gate = min(n, max(na, dur_samples))

	a_end = min(na, gate)
	env[:a_end] = np.linspace(0.0, 1.0, a_end, endpoint=False)

	if gate > a_end:
		k = np.arange(gate - a_end, dtype=np.float64)
		env[a_end:gate] = s + (1.0 - s) * np.exp(-3.5 * k / nd)

	if n > gate:
		rel_len = min(nr, n - gate)
		start_lvl = env[gate - 1] if gate > 0 else 0.0
		k = np.arange(rel_len, dtype=np.float64)
		env[gate:gate + rel_len] = start_lvl * np.exp(-5.0 * k / nr)
	return env


def quantize_dac(sig: np.ndarray, hold: int = 3, bits: int = 8) -> np.ndarray:
	"""Authentic 16-bit DAC grit."""
	if hold > 1:
		dec = sig[::hold]
		sig = np.repeat(dec, hold)[:len(sig)]
	levels = float(1 << (bits - 1))
	return np.round(np.clip(sig, -1.0, 1.0) * levels) / levels


# ---------------------------------------------------------------------------
# YM2612 FM + SN76489 PSG Voices (distinct palettes per gamemode!)
# ---------------------------------------------------------------------------

def fm_slap_bass(freq: float, dur_s: float, vel: float = 1.0, bright: float = 1.0) -> np.ndarray:
	"""Iconic upbeat 16-bit metallic slap bass (Main Menu)."""
	rel = 0.055
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	mod_idx = 0.7 + 4.4 * bright * np.exp(-t / 0.048)
	phase_m = 2.0 * np.pi * (freq * 2.0) * t
	mod = np.sin(phase_m + 0.55 * np.sin(phase_m))
	mod3 = 1.4 * bright * np.exp(-t / 0.018) * np.sin(2.0 * np.pi * (freq * 3.0) * t)

	carrier = np.sin(2.0 * np.pi * freq * t + mod_idx * mod + mod3)
	sub = 0.35 * np.sin(2.0 * np.pi * freq * t)
	env = adsr_env(n, dur_n, 0.002, 0.09, 0.62, rel)
	return np.tanh((carrier * 0.85 + sub) * env * vel * 1.25) * 0.85


def fm_action_bass(freq: float, dur_s: float, vel: float = 1.0, grit: float = 1.0) -> np.ndarray:
	"""Tight, aggressive, punchy FM saw/synth action bass (Streets of Rage / Contra style for Lake)."""
	rel = 0.035
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	ph = 2.0 * np.pi * freq * t
	# Saw-like FM feedback + tight filter decay
	m_idx = (1.3 + 2.6 * np.exp(-t / 0.035)) * grit
	mod = np.sin(ph + 0.7 * np.sin(ph * 2.0))
	sig = np.sin(ph + m_idx * mod) + 0.45 * np.sin(ph * 0.5)
	env = adsr_env(n, dur_n, 0.001, 0.06, 0.72, rel)
	return np.tanh(sig * env * vel * 1.45) * 0.85


def fm_brass_lead(freq: float, dur_s: float, vel: float = 1.0, vib_depth: float = 0.007) -> np.ndarray:
	"""Bright 16-bit 16-bit FM brass / synth lead (Main Menu)."""
	rel = 0.09
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	vib_ramp = np.clip((t - 0.08) / 0.14, 0.0, 1.0)
	inst_f = freq * (1.0 + vib_depth * vib_ramp * np.sin(2.0 * np.pi * 5.6 * t))
	ph1 = 2.0 * np.pi * np.cumsum(inst_f) / SR
	ph2 = 2.0 * np.pi * np.cumsum(inst_f * 1.0045) / SR

	mod_env = 1.35 + 2.6 * (1.0 - np.exp(-t / 0.025)) * np.exp(-t / 0.28)
	v1 = np.sin(ph1 + mod_env * np.sin(ph1 + 0.45 * np.sin(ph1 * 2.0)))
	v2 = np.sin(ph2 + (mod_env * 0.85) * np.sin(ph2 * 2.0))
	env = adsr_env(n, dur_n, 0.008, 0.12, 0.72, rel)
	return (0.58 * v1 + 0.42 * v2) * env * vel


def fm_action_lead(freq: float, dur_s: float, vel: float = 1.0, overdrive: float = 1.5) -> np.ndarray:
	"""Razor-sharp 16-bit FM synth-guitar / action lead."""
	rel = 0.06
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	vib_ramp = np.clip((t - 0.05) / 0.09, 0.0, 1.0)
	inst_f = freq * (1.0 + 0.011 * vib_ramp * np.sin(2.0 * np.pi * 6.8 * t))
	ph = 2.0 * np.pi * np.cumsum(inst_f) / SR
	ph2 = 2.0 * np.pi * np.cumsum(inst_f * 1.007) / SR

	m_env = 2.2 + 3.4 * np.exp(-t / 0.075)
	m = np.sin(ph * 2.0 + 0.9 * np.sin(ph * 3.0))
	raw = np.sin(ph + m_env * m) + 0.52 * np.sin(ph2 + 1.9 * np.sin(ph2))
	dist = np.tanh(raw * overdrive) * 0.80
	env = adsr_env(n, dur_n, 0.003, 0.08, 0.80, rel)
	return dist * env * vel


def fm_power_chord(notes, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Crunchy 16-bit FM distorted power-chord stab for fast action."""
	rel = 0.07
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)
	mix = np.zeros(n, dtype=np.float64)
	m_env = 1.8 + 2.2 * np.exp(-t / 0.05)
	for midi in notes:
		ph = 2.0 * np.pi * midi_hz(midi) * t
		mix += np.sin(ph + m_env * np.sin(ph * 2.0))
	mix /= max(1, len(notes))
	env = adsr_env(n, dur_n, 0.003, 0.08, 0.65, rel)
	return np.tanh(mix * 2.0) * env * vel * 0.72


def fm_cathedral_organ(notes, dur_s: float, vel: float = 1.0, dark: bool = True) -> np.ndarray:
	"""Deep, serious, solemn YM2612 gothic cathedral pipe organ (Castle Defence)."""
	rel = 0.22
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	mix = np.zeros(n, dtype=np.float64)
	# Subtle pipe breath vibrato
	breath = 1.0 + 0.0025 * np.sin(2.0 * np.pi * 4.4 * t)
	for midi in notes:
		f = midi_hz(midi)
		ph = 2.0 * np.pi * np.cumsum(np.full(n, f) * breath) / SR
		# Pipe ranks: 16' sub + 8' principal + 4' octave + FM reed harmonic
		v = (0.45 * np.sin(ph * 0.5)
		     + 0.60 * np.sin(ph + (0.95 if dark else 1.45) * np.sin(ph * 2.0))
		     + 0.28 * np.sin(ph * 2.0 + 0.6 * np.sin(ph * 3.0))
		     + (0.12 if dark else 0.22) * np.sin(ph * 4.0))
		mix += v
	mix /= max(1, len(notes))
	env = adsr_env(n, dur_n, 0.032 if dark else 0.014, 0.20, 0.85, rel)
	return np.tanh(mix * 1.15) * env * vel * 0.75


def fm_dark_strings(freq: float, dur_s: float, vel: float = 1.0, intense: bool = False) -> np.ndarray:
	"""Serious bowed FM cello / gothic string section lead (Castle Defence)."""
	rel = 0.16
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	vib_delay = 0.05 if intense else 0.11
	vib_ramp = np.clip((t - vib_delay) / 0.14, 0.0, 1.0)
	inst_f = freq * (1.0 + (0.009 if intense else 0.0065) * vib_ramp * np.sin(2.0 * np.pi * 5.2 * t))
	ph1 = 2.0 * np.pi * np.cumsum(inst_f) / SR
	ph2 = 2.0 * np.pi * np.cumsum(inst_f * 1.004) / SR
	ph3 = 2.0 * np.pi * np.cumsum(inst_f * 0.9965) / SR

	# Bowed saw-like FM harmonic richness (darker when solemn, sharper when intense)
	m_idx = (1.65 if intense else 1.15) + (1.1 if intense else 0.55) * (1.0 - np.exp(-t / 0.05))
	v1 = np.sin(ph1 + m_idx * np.sin(ph1 + 0.45 * np.sin(ph1 * 2.0)))
	v2 = np.sin(ph2 + (m_idx * 0.8) * np.sin(ph2))
	v3 = np.sin(ph3 + (m_idx * 0.7) * np.sin(ph3))
	raw = 0.44 * v1 + 0.30 * v2 + 0.26 * v3
	if intense:
		raw = np.tanh(raw * 1.65) * 0.82
	env = adsr_env(n, dur_n, 0.012 if intense else 0.042, 0.15, 0.82, rel)
	return raw * env * vel


def fm_pedal_bass(freq: float, dur_s: float, vel: float = 1.0, heavy: bool = True) -> np.ndarray:
	"""Deep, serious orchestral/organ pedal contrabass (zero slap-pop!)."""
	rel = 0.14
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	ph = 2.0 * np.pi * freq * t
	m_idx = 0.75 + (0.95 if heavy else 1.55) * np.exp(-t / 0.12)
	sig = 0.55 * np.sin(ph) + 0.55 * np.sin(ph + m_idx * np.sin(ph * 2.0))
	env = adsr_env(n, dur_n, 0.014 if heavy else 0.005, 0.16, 0.78, rel)
	return np.tanh(sig * 1.15) * env * vel * 0.85


def fm_harpsichord(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Dark baroque YM2612 harpsichord pluck (Castle Defence ostinato)."""
	rel = 0.10
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	ph = 2.0 * np.pi * freq * t
	mod_env = 0.85 + 3.4 * np.exp(-t / 0.058)
	sig = np.sin(ph + mod_env * np.sin(ph * 3.0 + 0.45 * np.sin(ph * 4.0)))
	env = adsr_env(n, dur_n, 0.0015, 0.12, 0.25, rel)
	return sig * env * vel * 0.72


def fm_tubular_bell(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Ominous gothic cathedral tubular bell / war-chime (FM inharmonic ratio 1 : 2.76)."""
	rel = 0.65
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	ph = 2.0 * np.pi * freq * t
	m_idx = 2.8 * np.exp(-t / 0.22)
	sig = np.sin(ph + m_idx * np.sin(ph * 2.756)) + 0.35 * np.sin(ph * 2.0 + 1.2 * np.exp(-t / 0.14) * np.sin(ph * 5.404))
	env = np.exp(-t / 0.45) * np.minimum(1.0, t / 0.004)
	return sig * env * vel * 0.58


def fm_organ_chord(notes, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Warm 16-bit synth brass / e-piano poly chord (Main Menu)."""
	rel = 0.12
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)
	mix = np.zeros(n, dtype=np.float64)
	mod_env = 1.1 + 1.4 * np.exp(-t / 0.12)
	for midi in notes:
		ph = 2.0 * np.pi * midi_hz(midi) * t
		mix += np.sin(ph + mod_env * np.sin(ph * 2.0)) + 0.25 * np.sin(ph * 1.003 + 0.8 * np.sin(ph * 3.0))
	mix /= max(1, len(notes))
	env = adsr_env(n, dur_n, 0.008, 0.15, 0.58, rel)
	return mix * env * vel


def psg_square(freq: float, dur_s: float, vel: float = 1.0, duty: float = 0.25) -> np.ndarray:
	"""SN76489-style crisp PSG pulse/square wave."""
	rel = 0.025
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	frac = (freq * t) % 1.0
	wave_sq = np.where(frac < duty, 1.0, -1.0)
	alpha = 0.42
	out = np.empty_like(wave_sq)
	y = 0.0
	for i in range(n):
		y += alpha * (wave_sq[i] - y)
		out[i] = y
	env = adsr_env(n, dur_n, 0.001, 0.055, 0.45, rel)
	return out * env * vel


# ---------------------------------------------------------------------------
# Percussion Kits: Standard 16-bit Action Kit vs Serious War/Castle Timpani Kit
# ---------------------------------------------------------------------------

def make_drum_kit(rng: np.random.Generator, heavy: bool = False):
	"""Punchy 16-bit DAC + PSG drum kit (Main Menu & Lake Action)."""
	n_k = int(0.18 * SR)
	t = np.arange(n_k, dtype=np.float64) / SR
	f_k = (50.0 if heavy else 58.0) + (195.0 if heavy else 175.0) * np.exp(-t / 0.020)
	ph_k = 2.0 * np.pi * np.cumsum(f_k) / SR
	click = np.exp(-t / 0.004) * rng.uniform(-1.0, 1.0, n_k) * 0.48
	kick = quantize_dac(np.tanh((np.sin(ph_k) * np.exp(-t / (0.095 if heavy else 0.075)) + click) * 1.9) * 0.95, hold=2, bits=9)

	n_s = int(0.17 * SR)
	t = np.arange(n_s, dtype=np.float64) / SR
	f_s = 185.0 + 125.0 * np.exp(-t / 0.014)
	body = np.sin(2.0 * np.pi * np.cumsum(f_s) / SR) * np.exp(-t / 0.042)
	hp = np.diff(rng.uniform(-1.0, 1.0, n_s), prepend=0.0)
	snare = quantize_dac(np.tanh((0.58 * body + 0.75 * hp * np.exp(-t / (0.068 if heavy else 0.055))) * 1.55), hold=3, bits=8)

	n_ch = int(0.042 * SR)
	t = np.arange(n_ch, dtype=np.float64) / SR
	ch = quantize_dac(np.diff(rng.uniform(-1.0, 1.0, n_ch), prepend=0.0) * np.exp(-t / 0.012) * 0.65, hold=2, bits=7)

	n_oh = int(0.19 * SR)
	t = np.arange(n_oh, dtype=np.float64) / SR
	oh = quantize_dac(np.diff(rng.uniform(-1.0, 1.0, n_oh), prepend=0.0) * np.exp(-t / 0.070) * 0.60, hold=2, bits=7)

	n_cr = int(0.55 * SR)
	t = np.arange(n_cr, dtype=np.float64) / SR
	nc = np.diff(rng.uniform(-1.0, 1.0, n_cr), prepend=0.0)
	metal = (np.sin(2.0 * np.pi * 3140.0 * t) + np.sin(2.0 * np.pi * 4720.0 * t)) * 0.15
	crash = quantize_dac((nc * 0.75 + metal) * np.exp(-t / 0.22) * 0.55, hold=2, bits=8)

	toms = []
	for base_f in (210.0, 155.0, 108.0):
		n_tm = int(0.16 * SR)
		t = np.arange(n_tm, dtype=np.float64) / SR
		ft = base_f + base_f * 0.85 * np.exp(-t / 0.028)
		ph = 2.0 * np.pi * np.cumsum(ft) / SR
		tm = np.sin(ph + 1.1 * np.exp(-t / 0.03) * np.sin(ph * 1.5)) * np.exp(-t / 0.075)
		toms.append(quantize_dac(np.tanh(tm * 1.3), hold=2, bits=8))

	return {"K": kick, "S": snare, "H": ch, "O": oh, "C": crash, "T1": toms[0], "T2": toms[1], "T3": toms[2]}


def make_war_drum_kit(rng: np.random.Generator):
	"""Serious medieval fortress percussion: booming pitched timpani, war-taiko, military field snare, dark gong."""
	def timpani(freq: float) -> np.ndarray:
		n = int(0.38 * SR)
		t = np.arange(n, dtype=np.float64) / SR
		f = freq * (1.0 + 0.18 * np.exp(-t / 0.024))
		ph = 2.0 * np.pi * np.cumsum(f) / SR
		mallet = rng.uniform(-1.0, 1.0, n) * np.exp(-t / 0.008) * 0.22
		sig = (np.sin(ph) + 0.35 * np.sin(ph * 1.50) * np.exp(-t / 0.14) + mallet) * np.exp(-t / 0.19)
		return quantize_dac(np.tanh(sig * 1.6), hold=2, bits=9)

	# Heavy low war-drum / siege kick
	n_w = int(0.28 * SR)
	t = np.arange(n_w, dtype=np.float64) / SR
	fw = 46.0 + 95.0 * np.exp(-t / 0.030)
	war = np.sin(2.0 * np.pi * np.cumsum(fw) / SR) * np.exp(-t / 0.14) + rng.uniform(-1.0, 1.0, n_w) * np.exp(-t / 0.010) * 0.25
	war = quantize_dac(np.tanh(war * 1.8), hold=2, bits=9)

	# Crisp military field snare (tight wire buzz)
	n_ms = int(0.16 * SR)
	t = np.arange(n_ms, dtype=np.float64) / SR
	body = np.sin(2.0 * np.pi * 215.0 * t) * np.exp(-t / 0.032)
	wires = np.diff(rng.uniform(-1.0, 1.0, n_ms), prepend=0.0) * np.exp(-t / 0.060)
	msnare = quantize_dac(np.tanh((0.45 * body + 0.72 * wires) * 1.45), hold=2, bits=8)

	# Dark iron cymbal / battle clash
	n_cl = int(0.75 * SR)
	t = np.arange(n_cl, dtype=np.float64) / SR
	nc = np.diff(rng.uniform(-1.0, 1.0, n_cl), prepend=0.0)
	gong = (np.sin(2.0 * np.pi * 240.0 * t) + 0.6 * np.sin(2.0 * np.pi * 381.0 * t) + 0.4 * np.sin(2.0 * np.pi * 612.0 * t)) * 0.28
	clash = quantize_dac((nc * 0.55 + gong) * np.exp(-t / 0.32) * 0.60, hold=2, bits=9)

	return {
		"W": war,
		"TD": timpani(midi_hz(38)),  # D2 timpani
		"TA": timpani(midi_hz(45)),  # A2 timpani
		"TF": timpani(midi_hz(41)),  # F2 timpani
		"MS": msnare,
		"CL": clash,
	}


def render_melody(buf: np.ndarray, events, step_samples: int, voice_fn, gain: float = 1.0):
	step_s = step_samples / SR
	for step, note, length, vel in events:
		if note is None or note <= 0:
			continue
		sig = voice_fn(midi_hz(note), max(0.02, length * step_s * 0.92), vel)
		add_wrapped(buf, int(round(step * step_samples)), sig, gain)


def master_track(buf: np.ndarray, target_rms: float = 0.22) -> np.ndarray:
	buf = buf - np.mean(buf)
	rms = float(np.sqrt(np.mean(buf * buf)) + 1e-9)
	buf = buf * (target_rms / rms)
	buf = np.tanh(buf * 0.92) / math.tanh(0.92)
	peak = float(np.max(np.abs(buf)) + 1e-9)
	if peak > 0.94:
		buf = buf * (0.94 / peak)
	seam = 32
	if len(buf) > seam * 4:
		jump = buf[0] - buf[-1]
		if abs(jump) > 1e-5:
			ramp = np.linspace(0.5, 0.0, seam)
			buf[:seam] -= jump * ramp
			buf[-seam:] += jump * ramp[::-1]
	return np.clip(np.round(buf * 32767.0), -32768, 32767).astype(np.int16)


def write_wav(path: str, samples: np.ndarray) -> None:
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with wave.open(path, "wb") as wf:
		wf.setnchannels(2 if samples.ndim == 2 else 1)
		wf.setsampwidth(2)
		wf.setframerate(SR)
		wf.writeframes(samples.tobytes())


# ---------------------------------------------------------------------------
# Track 1: Main Menu Music (kept from original upbeat 128 BPM D-major 16-bit theme!)
# ---------------------------------------------------------------------------

def compose_menu_theme() -> np.ndarray:
	rng = np.random.default_rng(19910623)
	bpm = 128.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32
	buf = np.zeros(bars * 16 * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=False)

	chords = [
		(50, [62, 66, 69]), (45, [61, 64, 69]), (47, [62, 66, 71]), (43, [62, 67, 71]),
		(50, [62, 66, 69]), (45, [61, 64, 69]), (43, [62, 67, 71]), (45, [61, 64, 69]),
		(50, [62, 66, 69]), (45, [61, 64, 69]), (47, [62, 66, 71]), (43, [62, 67, 71]),
		(40, [64, 67, 71]), (45, [61, 64, 69]), (50, [62, 66, 69]), (45, [61, 64, 67]),
		(47, [62, 66, 71]), (43, [62, 67, 71]), (50, [62, 66, 69]), (45, [61, 64, 69]),
		(47, [62, 66, 71]), (43, [62, 67, 71]), (40, [64, 67, 71]), (45, [61, 64, 67]),
		(43, [62, 67, 71]), (45, [61, 64, 69]), (42, [61, 66, 69]), (47, [62, 66, 71]),
		(40, [64, 67, 71]), (43, [62, 67, 71]), (45, [61, 64, 69]), (45, [61, 64, 67]),
	]

	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		oct_up, fifth = root + 12, root + 7
		if b < 16:
			pat = [(0, root, 2, 1.0), (3, root, 1, 0.8), (4, oct_up, 2, 0.95), (6, root, 2, 0.85),
			       (8, fifth, 2, 0.9), (10, root, 2, 0.85), (12, oct_up, 2, 1.0), (14, fifth, 2, 0.9)]
		elif b < 24:
			pat = [(0, root, 2, 1.0), (2, oct_up, 2, 0.9), (4, root, 2, 0.95), (6, oct_up, 2, 0.9),
			       (8, root, 2, 1.0), (10, fifth, 2, 0.9), (12, oct_up, 2, 1.0), (14, oct_up - 2, 2, 0.85)]
		else:
			pat = [(0, root, 3, 1.0), (3, oct_up, 1, 0.85), (4, root, 2, 0.9), (6, fifth, 2, 0.9),
			       (8, oct_up, 2, 1.0), (10, fifth, 2, 0.85), (12, root, 2, 0.95), (14, root + 2, 2, 0.9)]
		for off, note, ln, vel in pat:
			bass_events.append((s + off, note, ln, vel))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_slap_bass(f, d, v, bright=1.0), gain=0.40)

	mel = [
		(0, 74, 3, 1.0), (3, 76, 1, 0.9), (4, 78, 3, 1.0), (7, 74, 1, 0.85), (8, 81, 4, 1.0), (12, 78, 2, 0.95), (14, 76, 2, 0.9),
		(16, 73, 3, 1.0), (19, 74, 1, 0.9), (20, 76, 4, 1.0), (24, 69, 4, 0.95), (28, 73, 2, 0.9), (30, 76, 2, 0.95),
		(32, 74, 3, 1.0), (35, 71, 1, 0.85), (36, 74, 2, 0.95), (38, 78, 2, 1.0), (40, 76, 3, 0.95), (43, 74, 1, 0.85), (44, 71, 4, 0.95),
		(48, 71, 2, 0.95), (50, 74, 2, 0.95), (52, 79, 4, 1.0), (56, 78, 2, 0.95), (58, 76, 2, 0.9), (60, 74, 4, 0.95),
		(64, 74, 3, 1.0), (67, 76, 1, 0.9), (68, 78, 3, 1.0), (71, 81, 1, 0.95), (72, 86, 4, 1.0), (76, 83, 2, 0.95), (78, 81, 2, 0.95),
		(80, 76, 3, 1.0), (83, 78, 1, 0.9), (84, 81, 4, 1.0), (88, 76, 4, 0.95), (92, 73, 4, 0.9),
		(96, 79, 3, 1.0), (99, 78, 1, 0.9), (100, 76, 2, 0.95), (102, 74, 2, 0.95), (104, 71, 4, 0.95), (108, 74, 4, 0.95),
		(112, 76, 6, 1.0), (118, 78, 2, 0.95), (120, 76, 2, 0.9), (122, 73, 2, 0.9), (124, 69, 4, 0.9),
		(128, 74, 3, 1.0), (131, 76, 1, 0.9), (132, 78, 3, 1.0), (135, 74, 1, 0.85), (136, 81, 4, 1.0), (140, 83, 2, 1.0), (142, 81, 2, 0.95),
		(144, 76, 3, 1.0), (147, 78, 1, 0.9), (148, 81, 4, 1.0), (152, 76, 2, 0.95), (154, 73, 2, 0.9), (156, 76, 4, 0.95),
		(160, 78, 3, 1.0), (163, 76, 1, 0.9), (164, 74, 2, 0.95), (166, 71, 2, 0.9), (168, 74, 4, 0.95), (172, 78, 4, 1.0),
		(176, 79, 3, 1.0), (179, 81, 1, 0.95), (180, 83, 4, 1.0), (184, 79, 2, 0.95), (186, 78, 2, 0.9), (188, 74, 4, 0.95),
		(192, 76, 3, 1.0), (195, 74, 1, 0.9), (196, 71, 4, 0.95), (200, 76, 4, 1.0), (204, 79, 4, 1.0),
		(208, 81, 3, 1.0), (211, 79, 1, 0.9), (212, 76, 4, 0.95), (216, 73, 4, 0.95), (220, 76, 4, 0.95),
		(224, 74, 6, 1.0), (230, 78, 2, 0.95), (232, 81, 4, 1.0), (236, 78, 4, 0.95),
		(240, 76, 4, 0.95), (244, 74, 2, 0.9), (246, 73, 2, 0.9), (248, 76, 4, 1.0), (252, 73, 4, 0.9),
		(256, 83, 4, 1.0), (260, 81, 2, 0.95), (262, 78, 2, 0.95), (264, 74, 4, 1.0), (268, 78, 4, 0.95),
		(272, 79, 4, 1.0), (276, 78, 2, 0.95), (278, 74, 2, 0.9), (280, 71, 4, 0.95), (284, 74, 4, 0.95),
		(288, 81, 4, 1.0), (292, 78, 2, 0.95), (294, 74, 2, 0.95), (296, 78, 4, 1.0), (300, 81, 4, 1.0),
		(304, 76, 6, 1.0), (310, 78, 2, 0.95), (312, 81, 4, 1.0), (316, 76, 4, 0.9),
		(320, 83, 4, 1.0), (324, 86, 4, 1.0), (328, 83, 2, 0.95), (330, 81, 2, 0.95), (332, 78, 4, 1.0),
		(336, 79, 4, 1.0), (340, 83, 4, 1.0), (344, 81, 2, 0.95), (346, 79, 2, 0.95), (348, 74, 4, 0.95),
		(352, 76, 3, 1.0), (355, 79, 1, 0.95), (356, 83, 4, 1.0), (360, 79, 4, 0.95), (364, 76, 4, 0.95),
		(368, 81, 6, 1.0), (374, 79, 2, 0.95), (376, 76, 4, 0.95), (380, 73, 4, 0.95),
		(384, 79, 2, 1.0), (386, 78, 2, 0.95), (388, 74, 2, 0.95), (390, 79, 2, 1.0), (392, 78, 4, 0.95), (396, 74, 4, 0.9),
		(400, 81, 2, 1.0), (402, 78, 2, 0.95), (404, 76, 2, 0.95), (406, 81, 2, 1.0), (408, 76, 4, 0.95), (412, 73, 4, 0.9),
		(416, 78, 2, 1.0), (418, 76, 2, 0.95), (420, 73, 2, 0.95), (422, 78, 2, 1.0), (424, 81, 4, 1.0), (428, 78, 4, 0.95),
		(432, 74, 3, 1.0), (435, 76, 1, 0.9), (436, 78, 2, 0.95), (438, 81, 2, 1.0), (440, 83, 6, 1.0), (446, 81, 2, 0.95),
		(448, 79, 3, 1.0), (451, 76, 1, 0.9), (452, 74, 4, 0.95), (456, 76, 4, 0.95), (460, 79, 4, 1.0),
		(464, 83, 3, 1.0), (467, 81, 1, 0.95), (468, 79, 4, 0.95), (472, 78, 4, 0.95), (476, 74, 4, 0.95),
		(480, 76, 4, 1.0), (484, 78, 4, 1.0), (488, 81, 4, 1.0), (492, 76, 4, 0.95),
		(496, 73, 2, 0.95), (498, 76, 2, 0.95), (500, 79, 2, 1.0), (502, 81, 2, 1.0), (504, 76, 4, 0.95), (508, 73, 4, 0.9),
	]
	render_melody(buf, mel, step_samples, fm_brass_lead, gain=0.33)

	step_s = step_samples / SR
	arp_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		for off, ln, vel in [(0, 3, 0.8), (6, 2, 0.65), (10, 3, 0.75)]:
			add_wrapped(buf, (s + off) * step_samples, fm_organ_chord(triad, ln * step_s * 0.9, vel), 0.16)
		arp_vel = 0.45 if b < 8 else 0.72
		arp_notes = [triad[0] + 12, triad[1] + 12, triad[2] + 12, triad[1] + 12]
		for st in range(0, 16, 2):
			arp_events.append((s + st, arp_notes[(st // 2) % 4], 1, arp_vel))
	render_melody(buf, arp_events, step_samples, lambda f, d, v: psg_square(f, d, v, duty=0.25), gain=0.14)

	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.36)
		if b % 8 == 7:
			for st, name, g in [(0, "K", 0.50), (4, "S", 0.45), (8, "T1", 0.42), (10, "T1", 0.42),
			                    (12, "T2", 0.44), (13, "T2", 0.40), (14, "T3", 0.46), (15, "S", 0.48)]:
				add_wrapped(buf, (s + st) * step_samples, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 6, 10) or (b >= 16 and st == 8):
				add_wrapped(buf, pos, kit["K"], 0.50)
			if st in (4, 12):
				add_wrapped(buf, pos, kit["S"], 0.45)
			if st == 14 and b % 2 == 1:
				add_wrapped(buf, pos, kit["O"], 0.24)
			elif st % 2 == 0:
				add_wrapped(buf, pos, kit["H"], 0.22 if st % 4 == 0 else 0.16)

	return master_track(buf, target_rms=0.22)


# ---------------------------------------------------------------------------
# Track 2: Lake Map — Fast Action 16-bit Soundtrack (150 BPM, A Minor)
# ---------------------------------------------------------------------------

def compose_lake_action() -> np.ndarray:
	rng = np.random.default_rng(19930910)  # Gunstar Heroes seed
	bpm = 150.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32
	buf = np.zeros(bars * 16 * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=True)

	# High-energy minor action progression (A minor: Am - G - F - E7 / C - G - Dm - E7)
	chords = [
		# A (0-7): Driving action riff
		(45, [57, 60, 64]), (45, [57, 60, 64]), (43, [55, 59, 62]), (41, [53, 57, 60]),
		(45, [57, 60, 64]), (48, [60, 64, 67]), (50, [62, 65, 69]), (40, [56, 59, 64]),
		# A' (8-15)
		(45, [57, 60, 64]), (43, [55, 59, 62]), (41, [53, 57, 60]), (43, [55, 59, 62]),
		(41, [53, 57, 60]), (50, [62, 65, 69]), (40, [56, 59, 64]), (40, [56, 59, 62]),
		# B (16-23): Heroic fast-action chorus
		(41, [53, 57, 60]), (43, [55, 59, 62]), (45, [57, 60, 64]), (48, [60, 64, 67]),
		(50, [62, 65, 69]), (45, [57, 60, 64]), (41, [53, 57, 60]), (40, [56, 59, 64]),
		# C (24-31): Syncopated pursuit breakdown + climb back to A
		(45, [57, 60, 64]), (41, [53, 57, 60]), (43, [55, 59, 62]), (45, [57, 60, 64]),
		(50, [62, 65, 69]), (48, [60, 64, 67]), (43, [55, 59, 62]), (40, [56, 59, 64]),
	]

	# 1. Driving 8th/16th FM action saw-bass (tight, pumping, zero lazy bounce)
	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		r = root if root >= 40 else root + 12
		for st in range(0, 16, 2):
			note = r + (12 if st in (6, 14) else (7 if st == 10 else 0))
			bass_events.append((s + st, note, 1.65, 1.0 if st % 4 == 0 else 0.84))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_action_bass(f, d, v, grit=1.15), gain=0.40)

	# 2. Punchy FM Synth-Guitar Action Lead (A minor: A=69 B=71 C=72 D=74 E=76 F=77 G=79 G#=80 A5=81 B5=83 C6=84)
	mel = [
		# A (0-7): Snappy staccato built-in action hook
		(0, 81, 2, 1.0), (2, 81, 1, 0.9), (4, 84, 2, 1.0), (6, 83, 2, 0.95), (8, 81, 2, 1.0), (10, 79, 2, 0.95), (12, 76, 4, 1.0),
		(16, 76, 2, 0.95), (18, 79, 2, 1.0), (20, 81, 3, 1.0), (23, 83, 1, 0.95), (24, 84, 4, 1.0), (28, 81, 4, 0.95),
		(32, 79, 2, 1.0), (34, 79, 1, 0.9), (36, 83, 2, 1.0), (38, 81, 2, 0.95), (40, 79, 4, 1.0), (44, 74, 4, 0.95),
		(48, 77, 2, 1.0), (50, 76, 2, 0.95), (52, 72, 2, 0.95), (54, 77, 2, 1.0), (56, 81, 4, 1.0), (60, 77, 4, 0.95),
		(64, 81, 2, 1.0), (66, 83, 2, 1.0), (68, 84, 4, 1.0), (72, 81, 2, 0.95), (74, 79, 2, 0.95), (76, 76, 4, 1.0),
		(80, 84, 2, 1.0), (82, 83, 2, 0.95), (84, 79, 4, 1.0), (88, 84, 4, 1.0), (92, 88, 4, 1.0),
		(96, 86, 3, 1.0), (99, 84, 1, 0.95), (100, 81, 4, 1.0), (104, 86, 4, 1.0), (108, 81, 4, 0.95),
		(112, 83, 4, 1.0), (116, 80, 4, 1.0), (120, 76, 4, 1.0), (124, 80, 4, 0.95),

		# A' (8-15): Tighter call-and-response
		(128, 81, 2, 1.0), (130, 84, 2, 1.0), (132, 88, 4, 1.0), (136, 86, 2, 0.95), (138, 84, 2, 0.95), (140, 81, 4, 1.0),
		(144, 83, 2, 1.0), (146, 86, 2, 1.0), (148, 83, 4, 1.0), (152, 79, 4, 0.95), (156, 83, 4, 1.0),
		(160, 81, 2, 1.0), (162, 77, 2, 0.95), (164, 72, 2, 0.95), (166, 77, 2, 1.0), (168, 81, 4, 1.0), (172, 84, 4, 1.0),
		(176, 83, 2, 1.0), (178, 81, 2, 0.95), (180, 79, 4, 1.0), (184, 83, 4, 1.0), (188, 86, 4, 1.0),
		(192, 84, 2, 1.0), (194, 81, 2, 0.95), (196, 77, 4, 1.0), (200, 81, 4, 1.0), (204, 84, 4, 1.0),
		(208, 86, 2, 1.0), (210, 84, 2, 0.95), (212, 81, 4, 1.0), (216, 86, 4, 1.0), (220, 89, 4, 1.0),
		(224, 88, 4, 1.0), (228, 83, 4, 1.0), (232, 80, 4, 1.0), (236, 83, 4, 1.0),
		(240, 88, 2, 1.0), (242, 86, 2, 0.95), (244, 83, 2, 0.95), (246, 80, 2, 0.95), (248, 76, 4, 1.0), (252, 80, 4, 0.95),

		# B (16-23): Soaring Heroic Action Chorus
		(256, 84, 4, 1.0), (260, 81, 2, 0.95), (262, 77, 2, 0.95), (264, 81, 4, 1.0), (268, 84, 4, 1.0),
		(272, 86, 4, 1.0), (276, 83, 2, 0.95), (278, 79, 2, 0.95), (280, 83, 4, 1.0), (284, 86, 4, 1.0),
		(288, 88, 6, 1.0), (294, 86, 2, 0.95), (296, 84, 4, 1.0), (300, 81, 4, 1.0),
		(304, 84, 4, 1.0), (308, 88, 4, 1.0), (312, 91, 4, 1.0), (316, 88, 4, 1.0),
		(320, 89, 4, 1.0), (324, 86, 2, 0.95), (326, 81, 2, 0.95), (328, 86, 4, 1.0), (332, 89, 4, 1.0),
		(336, 88, 4, 1.0), (340, 84, 2, 0.95), (342, 81, 2, 0.95), (344, 84, 4, 1.0), (348, 81, 4, 0.95),
		(352, 84, 4, 1.0), (356, 81, 2, 0.95), (358, 77, 2, 0.95), (360, 76, 4, 1.0), (364, 77, 4, 0.95),
		(368, 83, 6, 1.0), (374, 80, 2, 0.95), (376, 76, 4, 1.0), (380, 80, 4, 1.0),

		# C (24-31): Fast pursuit riff + turnaround
		(384, 81, 2, 1.0), (386, 76, 2, 0.95), (388, 81, 2, 1.0), (390, 84, 2, 1.0), (392, 83, 2, 0.95), (394, 81, 2, 0.95), (396, 79, 4, 1.0),
		(400, 77, 2, 1.0), (402, 72, 2, 0.95), (404, 77, 2, 1.0), (406, 81, 2, 1.0), (408, 79, 4, 1.0), (412, 77, 4, 0.95),
		(416, 79, 2, 1.0), (418, 74, 2, 0.95), (420, 79, 2, 1.0), (422, 83, 2, 1.0), (424, 86, 4, 1.0), (428, 83, 4, 1.0),
		(432, 81, 2, 1.0), (434, 83, 2, 1.0), (436, 84, 2, 1.0), (438, 88, 2, 1.0), (440, 84, 4, 1.0), (444, 81, 4, 1.0),
		(448, 86, 3, 1.0), (451, 84, 1, 0.95), (452, 81, 4, 1.0), (456, 86, 4, 1.0), (460, 89, 4, 1.0),
		(464, 88, 3, 1.0), (467, 84, 1, 0.95), (468, 79, 4, 1.0), (472, 84, 4, 1.0), (476, 88, 4, 1.0),
		(480, 86, 2, 1.0), (482, 83, 2, 0.95), (484, 79, 2, 0.95), (486, 83, 2, 1.0), (488, 86, 4, 1.0), (492, 83, 4, 1.0),
		(496, 80, 2, 1.0), (498, 83, 2, 1.0), (500, 86, 2, 1.0), (502, 88, 2, 1.0), (504, 83, 4, 1.0), (508, 80, 4, 1.0),
	]
	render_melody(buf, mel, step_samples, lambda f, d, v: fm_action_lead(f, d, v, overdrive=1.55), gain=0.33)

	# 3. Crunchy FM Power-Chord Stabs + Energetic PSG 16th Arpeggios
	step_s = step_samples / SR
	arp_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		for off, ln, vel in [(0, 2, 0.9), (6, 2, 0.8), (10, 2, 0.85), (14, 2, 0.75)]:
			add_wrapped(buf, (s + off) * step_samples, fm_power_chord([triad[0], triad[2]], ln * step_s * 0.85, vel), 0.16)
		seq = [triad[0] + 12, triad[2] + 12, triad[1] + 12, triad[0] + 24]
		for st in range(0, 16, 2):
			arp_events.append((s + st, seq[(st // 2) % 4], 1.0, 0.60 if st % 4 == 0 else 0.44))
	render_melody(buf, arp_events, step_samples, lambda f, d, v: psg_square(f, d, v, duty=0.5), gain=0.13)

	# 4. Fast Action 16-bit Drums (driving kick + punchy snare + crisp 8th/16th hats + fills)
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.40)
		if b % 8 == 7:
			for st, name, g in [(0, "K", 0.54), (2, "K", 0.44), (4, "S", 0.50), (6, "K", 0.46),
			                    (8, "T1", 0.46), (10, "T2", 0.48), (12, "T3", 0.50), (14, "S", 0.52), (15, "S", 0.55)]:
				add_wrapped(buf, (s + st) * step_samples, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 3, 6, 8, 10) or (b >= 16 and st == 14):
				add_wrapped(buf, pos, kit["K"], 0.52 if st in (0, 8) else 0.42)
			if st in (4, 12):
				add_wrapped(buf, pos, kit["S"], 0.50)
			if st == 14 and b % 2 == 1:
				add_wrapped(buf, pos, kit["O"], 0.24)
			elif st % 2 == 0:
				add_wrapped(buf, pos, kit["H"], 0.22 if st % 4 == 0 else 0.16)

	return master_track(buf, target_rms=0.23)


# ---------------------------------------------------------------------------
# Track 3: Lake Map Intense (<30% HP) — Blistering 174 BPM Hyper-Action Boss Rush!
# ---------------------------------------------------------------------------

def compose_lake_intense() -> np.ndarray:
	rng = np.random.default_rng(19921121)
	bpm = 174.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32
	buf = np.zeros(bars * 16 * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=True)

	# Hyper-urgent A minor / Phrygian Bb drive (Am - Bb - Am - E7 / F - G - Am - E7)
	chords = [
		(45, [57, 60, 64]), (46, [58, 62, 65]), (45, [57, 60, 64]), (40, [56, 59, 64]),
		(41, [53, 57, 60]), (43, [55, 59, 62]), (45, [57, 60, 64]), (40, [56, 59, 64]),
		(45, [57, 60, 64]), (46, [58, 62, 65]), (48, [60, 64, 67]), (40, [56, 59, 64]),
		(50, [62, 65, 69]), (46, [58, 62, 65]), (40, [56, 59, 64]), (40, [56, 59, 62]),
		(41, [53, 57, 60]), (43, [55, 59, 62]), (45, [57, 60, 64]), (45, [57, 60, 64]),
		(41, [53, 57, 60]), (43, [55, 59, 62]), (46, [58, 62, 65]), (40, [56, 59, 64]),
		(45, [57, 60, 64]), (46, [58, 62, 65]), (45, [57, 60, 64]), (40, [56, 59, 64]),
		(50, [62, 65, 69]), (41, [53, 57, 60]), (46, [58, 62, 65]), (40, [56, 59, 64]),
	]

	# 1. Blistering 16th-note machine-gun FM action bass
	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		r = root if root >= 40 else root + 12
		for st in range(0, 16, 2):
			note = r + (12 if st in (2, 6, 10, 14) else 0)
			bass_events.append((s + st, note, 1.5, 1.0 if st % 4 == 0 else 0.86))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_action_bass(f, d, v, grit=1.45), gain=0.40)

	# 2. Screaming Overdriven Hyper-Action Shred Lead
	mel = [
		# A (0-7): Panic Phrygian riff
		(0, 81, 2, 1.0), (2, 82, 2, 1.0), (4, 81, 2, 1.0), (6, 84, 2, 1.0), (8, 88, 4, 1.0), (12, 84, 2, 0.95), (14, 81, 2, 0.95),
		(16, 82, 2, 1.0), (18, 86, 2, 1.0), (20, 89, 4, 1.0), (24, 86, 2, 0.95), (26, 82, 2, 0.95), (28, 86, 4, 1.0),
		(32, 88, 2, 1.0), (34, 84, 2, 0.95), (36, 81, 2, 0.95), (38, 84, 2, 1.0), (40, 88, 4, 1.0), (44, 93, 4, 1.0),
		(48, 92, 2, 1.0), (50, 88, 2, 0.95), (52, 83, 2, 0.95), (54, 80, 2, 0.95), (56, 83, 4, 1.0), (60, 88, 4, 1.0),
		(64, 89, 2, 1.0), (66, 88, 2, 0.95), (68, 84, 4, 1.0), (72, 89, 4, 1.0), (76, 84, 4, 0.95),
		(80, 91, 2, 1.0), (82, 89, 2, 0.95), (84, 86, 4, 1.0), (88, 91, 4, 1.0), (92, 86, 4, 0.95),
		(96, 93, 6, 1.0), (102, 91, 2, 0.95), (104, 88, 4, 1.0), (108, 84, 4, 0.95),
		(112, 92, 2, 1.0), (114, 88, 2, 0.95), (116, 92, 2, 1.0), (118, 88, 2, 0.95), (120, 83, 4, 1.0), (124, 80, 4, 1.0),

		# A' (8-15)
		(128, 93, 2, 1.0), (130, 88, 2, 0.95), (132, 84, 2, 0.95), (134, 88, 2, 1.0), (136, 93, 4, 1.0), (140, 91, 2, 0.95), (142, 88, 2, 0.95),
		(144, 94, 2, 1.0), (146, 93, 2, 0.95), (148, 89, 4, 1.0), (152, 86, 4, 1.0), (156, 89, 4, 1.0),
		(160, 91, 2, 1.0), (162, 88, 2, 0.95), (164, 84, 4, 1.0), (168, 88, 4, 1.0), (172, 91, 4, 1.0),
		(176, 92, 4, 1.0), (180, 88, 2, 0.95), (182, 83, 2, 0.95), (184, 88, 4, 1.0), (188, 92, 4, 1.0),
		(192, 93, 2, 1.0), (194, 89, 2, 0.95), (196, 86, 4, 1.0), (200, 89, 4, 1.0), (204, 93, 4, 1.0),
		(208, 94, 2, 1.0), (210, 89, 2, 0.95), (212, 86, 4, 1.0), (216, 89, 4, 1.0), (220, 94, 4, 1.0),
		(224, 92, 4, 1.0), (228, 88, 4, 1.0), (232, 83, 4, 1.0), (236, 88, 4, 1.0),
		(240, 92, 2, 1.0), (242, 91, 2, 0.95), (244, 88, 2, 0.95), (246, 83, 2, 0.95), (248, 80, 4, 1.0), (252, 83, 4, 1.0),

		# B (16-23): Desperate full-throttle chorus
		(256, 89, 4, 1.0), (260, 88, 2, 0.95), (262, 84, 2, 0.95), (264, 81, 4, 1.0), (268, 84, 4, 1.0),
		(272, 91, 4, 1.0), (276, 89, 2, 0.95), (278, 86, 2, 0.95), (280, 83, 4, 1.0), (284, 86, 4, 1.0),
		(288, 93, 6, 1.0), (294, 91, 2, 0.95), (296, 88, 4, 1.0), (300, 84, 4, 1.0),
		(304, 81, 2, 1.0), (306, 84, 2, 1.0), (308, 88, 2, 1.0), (310, 93, 2, 1.0), (312, 88, 4, 1.0), (316, 84, 4, 1.0),
		(320, 89, 4, 1.0), (324, 93, 4, 1.0), (328, 89, 4, 1.0), (332, 84, 4, 1.0),
		(336, 91, 4, 1.0), (340, 95, 4, 1.0), (344, 91, 4, 1.0), (348, 86, 4, 1.0),
		(352, 94, 4, 1.0), (356, 93, 2, 0.95), (358, 89, 2, 0.95), (360, 86, 4, 1.0), (364, 89, 4, 1.0),
		(368, 92, 4, 1.0), (372, 88, 4, 1.0), (376, 83, 4, 1.0), (380, 80, 4, 1.0),

		# C (24-31): Frantic chase + chromatic climb
		(384, 81, 2, 1.0), (386, 82, 2, 1.0), (388, 81, 2, 1.0), (390, 84, 2, 1.0), (392, 81, 2, 1.0), (394, 86, 2, 1.0), (396, 84, 4, 1.0),
		(400, 82, 2, 1.0), (402, 86, 2, 1.0), (404, 89, 4, 1.0), (408, 86, 2, 0.95), (410, 82, 2, 0.95), (412, 86, 4, 1.0),
		(416, 81, 2, 1.0), (418, 84, 2, 1.0), (420, 88, 4, 1.0), (424, 93, 4, 1.0), (428, 88, 4, 1.0),
		(432, 92, 2, 1.0), (434, 88, 2, 1.0), (436, 86, 2, 0.95), (438, 83, 2, 0.95), (440, 80, 4, 1.0), (444, 83, 4, 1.0),
		(448, 86, 2, 1.0), (450, 89, 2, 1.0), (452, 93, 4, 1.0), (456, 89, 4, 1.0), (460, 86, 4, 0.95),
		(464, 84, 2, 1.0), (466, 88, 2, 1.0), (468, 93, 4, 1.0), (472, 89, 4, 1.0), (476, 84, 4, 0.95),
		(480, 86, 2, 1.0), (482, 89, 2, 1.0), (484, 94, 4, 1.0), (488, 89, 4, 1.0), (492, 86, 4, 1.0),
		(496, 83, 2, 1.0), (498, 84, 2, 1.0), (500, 86, 2, 1.0), (502, 88, 2, 1.0), (504, 89, 2, 1.0), (506, 91, 2, 1.0), (508, 92, 4, 1.0),
	]
	render_melody(buf, mel, step_samples, lambda f, d, v: fm_action_lead(f, d, v, overdrive=2.1), gain=0.33)

	# 3. Urgent 16th-note PSG Alarm Arpeggios + Heavy Power Stabs
	step_s = step_samples / SR
	arp_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		for off, ln, vel in [(0, 2, 0.95), (4, 2, 0.85), (8, 2, 0.95), (12, 2, 0.88)]:
			add_wrapped(buf, (s + off) * step_samples, fm_power_chord([triad[0], triad[2]], ln * step_s * 0.80, vel), 0.15)
		seq = [triad[0] + 12, triad[2] + 12, triad[1] + 12, triad[0] + 24]
		for st in range(16):
			arp_events.append((s + st, seq[st % 4], 0.82, 0.68 if st % 4 == 0 else 0.50))
	render_melody(buf, arp_events, step_samples, lambda f, d, v: psg_square(f, d, v, duty=0.5), gain=0.14)

	# 4. Relentless Double-Kick + Double-Time Snare Assault
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.44)
		if b % 8 == 7:
			for st, name, g in [(0, "K", 0.56), (2, "K", 0.50), (4, "S", 0.54), (6, "K", 0.50),
			                    (8, "T1", 0.48), (9, "T1", 0.44), (10, "T2", 0.48), (11, "T2", 0.46),
			                    (12, "T3", 0.50), (13, "S", 0.50), (14, "S", 0.54), (15, "S", 0.58)]:
				add_wrapped(buf, (s + st) * step_samples, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 2, 3, 6, 8, 10, 11, 14):
				add_wrapped(buf, pos, kit["K"], 0.54 if st in (0, 8) else 0.40)
			if st in (4, 12):
				add_wrapped(buf, pos, kit["S"], 0.54)
			if st % 2 == 1:
				add_wrapped(buf, pos, kit["H"], 0.25)
			elif st in (0, 8):
				add_wrapped(buf, pos, kit["O"], 0.22)

	return master_track(buf, target_rms=0.25)


# ---------------------------------------------------------------------------
# Track 4: Castle Defence — Serious Gothic Fortress War-March (112 BPM, D Harmonic Minor)
# Completely different palette: Pipe Organ, Bowed Dark Strings, War Timpani, Field Snare, Cathedral Bells!
# ---------------------------------------------------------------------------

def compose_castle_serious() -> np.ndarray:
	rng = np.random.default_rng(19940317)
	bpm = 112.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 24  # ~51.4 s solemn serious seamless loop
	buf = np.zeros(bars * 16 * step_samples, dtype=np.float64)
	war = make_war_drum_kit(rng)

	# Serious dark medieval progression (D harmonic minor):
	# A (0-7): Dm - Bb - Gm - A7 | Dm - C - Bb - A7
	# B (8-15): Gm - Dm - Bb - A7 | Gm - Eb - Dm - A7 (Grim Phrygian shadow!)
	# C (16-23): Dm - F - Gm - A7 | Bb - Gm - A7 - A7 (Solemn Citadel Oath)
	chords = [
		(38, [50, 53, 57, 62]), (46, [50, 53, 58, 62]), (43, [50, 55, 58, 62]), (45, [49, 52, 57, 61]),
		(38, [50, 53, 57, 62]), (48, [48, 52, 55, 60]), (46, [50, 53, 58, 62]), (45, [49, 52, 57, 61]),

		(43, [50, 55, 58, 62]), (38, [50, 53, 57, 62]), (46, [50, 53, 58, 62]), (45, [49, 52, 57, 61]),
		(43, [50, 55, 58, 62]), (39, [51, 55, 58, 63]), (38, [50, 53, 57, 62]), (45, [49, 52, 57, 61]),

		(38, [50, 53, 57, 62]), (41, [53, 57, 60, 65]), (43, [50, 55, 58, 62]), (45, [49, 52, 57, 61]),
		(46, [50, 53, 58, 62]), (43, [50, 55, 58, 62]), (45, [49, 52, 57, 61]), (45, [49, 52, 55, 61]),
	]

	step_s = step_samples / SR

	# 1. Deep Solemn Organ Pedal Bass (long serious sustained roots, NO bouncy pop!)
	bass_events = []
	for b, (root, voicing) in enumerate(chords):
		s = b * 16
		r = root if root >= 36 else root + 12
		bass_events.append((s + 0, r, 7.5, 1.0))
		bass_events.append((s + 8, r, 5.5, 0.90))
		bass_events.append((s + 14, r + 7 if b % 2 == 0 else r, 2.0, 0.85))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_pedal_bass(f, d, v, heavy=True), gain=0.36)

	# 2. Heavy Gothic Cathedral Pipe Organ Chords + Tolling Cathedral Bell on major pillars
	for b, (root, voicing) in enumerate(chords):
		s = b * 16
		add_wrapped(buf, s * step_samples, fm_cathedral_organ(voicing, 15.2 * step_s, 0.85, dark=True), 0.25)
		if b % 4 == 0:
			# Deep ominous cathedral bell tolling every 4 bars
			bell_note = voicing[-1] + 12
			add_wrapped(buf, s * step_samples, fm_tubular_bell(midi_hz(bell_note), 1.4, 0.85), 0.20)

	# 3. Serious Bowed Dark FM Strings Melody (D harmonic minor: D=62 E=64 F=65 G=67 A=69 Bb=70 C#=73 D5=74)
	mel = [
		# A (0-7): Grim, noble fortress theme
		(0, 62, 6, 1.0), (6, 65, 2, 0.95), (8, 69, 6, 1.0), (14, 67, 2, 0.90),
		(16, 65, 6, 1.0), (22, 62, 2, 0.90), (24, 70, 8, 1.0),
		(32, 67, 6, 1.0), (38, 65, 2, 0.95), (40, 64, 4, 0.95), (44, 67, 4, 1.0),
		(48, 69, 8, 1.0), (56, 61, 8, 0.95),
		(64, 74, 6, 1.0), (70, 72, 2, 0.95), (72, 69, 6, 1.0), (78, 65, 2, 0.90),
		(80, 67, 6, 1.0), (86, 64, 2, 0.90), (88, 60, 8, 0.95),
		(96, 70, 6, 1.0), (102, 69, 2, 0.95), (104, 65, 4, 0.95), (108, 62, 4, 0.95),
		(112, 64, 6, 1.0), (118, 65, 2, 0.95), (120, 69, 4, 1.0), (124, 61, 4, 0.95),

		# B (8-15): Dark brooding ascent (with Eb Phrygian dread!)
		(128, 70, 6, 1.0), (134, 67, 2, 0.95), (136, 74, 8, 1.0),
		(144, 77, 6, 1.0), (150, 76, 2, 0.95), (152, 74, 4, 1.0), (156, 69, 4, 0.95),
		(160, 70, 6, 1.0), (166, 74, 2, 0.95), (168, 77, 4, 1.0), (172, 74, 4, 0.95),
		(176, 73, 8, 1.0), (184, 69, 8, 0.95),
		(192, 79, 6, 1.0), (198, 77, 2, 0.95), (200, 74, 4, 1.0), (204, 70, 4, 0.95),
		(208, 75, 6, 1.0), (214, 74, 2, 0.95), (216, 70, 4, 1.0), (220, 67, 4, 0.95),
		(224, 74, 8, 1.0), (232, 69, 8, 0.95),
		(240, 73, 6, 1.0), (246, 74, 2, 0.95), (248, 76, 4, 1.0), (252, 73, 4, 0.95),

		# C (16-23): Solemn Citadel Oath (octave strength)
		(256, 74, 6, 1.0), (262, 77, 2, 1.0), (264, 81, 6, 1.0), (270, 79, 2, 0.95),
		(272, 77, 6, 1.0), (278, 76, 2, 0.95), (280, 72, 8, 1.0),
		(288, 79, 6, 1.0), (294, 77, 2, 0.95), (296, 74, 4, 1.0), (300, 70, 4, 0.95),
		(304, 73, 6, 1.0), (310, 69, 2, 0.95), (312, 76, 8, 1.0),
		(320, 77, 6, 1.0), (326, 74, 2, 0.95), (328, 70, 8, 1.0),
		(336, 74, 6, 1.0), (342, 70, 2, 0.95), (344, 67, 8, 1.0),
		(352, 69, 6, 1.0), (358, 70, 2, 0.95), (360, 73, 8, 1.0),
		(368, 76, 4, 1.0), (372, 73, 4, 1.0), (376, 69, 4, 0.95), (380, 61, 4, 0.95),
	]
	render_melody(buf, mel, step_samples, lambda f, d, v: fm_dark_strings(f, d, v, intense=False), gain=0.36)

	# 4. Subtle Dark Baroque Harpsichord Ostinato (keeps serious medieval pulse without pop feel)
	harp_events = []
	for b, (root, voicing) in enumerate(chords):
		s = b * 16
		pat = [voicing[0] + 12, voicing[1] + 12, voicing[2] + 12, voicing[1] + 12]
		for st in range(0, 16, 2):
			harp_events.append((s + st, pat[(st // 2) % 4], 1.5, 0.55 if st % 4 == 0 else 0.38))
	render_melody(buf, harp_events, step_samples, fm_harpsichord, gain=0.15)

	# 5. Serious War Timpani & Military Field Snare March (NO pop hi-hats!)
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, war["CL"], 0.36)
		# Heavy war-drum + timpani march
		add_wrapped(buf, (s + 0) * step_samples, war["W"], 0.55)
		add_wrapped(buf, (s + 0) * step_samples, war["TD"], 0.42)
		add_wrapped(buf, (s + 8) * step_samples, war["W"], 0.48)
		add_wrapped(buf, (s + 8) * step_samples, war["TA"] if b % 2 == 0 else war["TF"], 0.38)
		# Military field-snare cadence
		add_wrapped(buf, (s + 4) * step_samples, war["MS"], 0.40)
		add_wrapped(buf, (s + 12) * step_samples, war["MS"], 0.42)
		add_wrapped(buf, (s + 14) * step_samples, war["MS"], 0.28)
		add_wrapped(buf, (s + 15) * step_samples, war["MS"], 0.34)
		if b % 4 == 3:
			# Dramatic timpani turnaround roll
			for st, name, g in [(10, "TD", 0.40), (12, "TA", 0.44), (14, "TD", 0.48), (15, "W", 0.50)]:
				add_wrapped(buf, (s + st) * step_samples, war[name], g)

	return master_track(buf, target_rms=0.22)


# ---------------------------------------------------------------------------
# Track 5: Castle Defence Intense (<30% HP) — Serious Dark Siege Crisis (156 BPM, D Harmonic Minor)
# Thundering double timpani, urgent cathedral organ, fierce dark strings, frantic baroque harpsichord!
# ---------------------------------------------------------------------------

def compose_castle_intense() -> np.ndarray:
	rng = np.random.default_rng(19940808)
	bpm = 156.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32  # ~49.2 s intense gothic siege loop
	buf = np.zeros(bars * 16 * step_samples, dtype=np.float64)
	war = make_war_drum_kit(rng)

	# Fierce dark siege progression (D harmonic minor + Phrygian Eb!)
	chords = [
		(38, [50, 53, 57, 62]), (39, [51, 55, 58, 63]), (38, [50, 53, 57, 62]), (45, [49, 52, 57, 61]),
		(46, [50, 53, 58, 62]), (48, [48, 52, 55, 60]), (38, [50, 53, 57, 62]), (45, [49, 52, 57, 61]),

		(38, [50, 53, 57, 62]), (39, [51, 55, 58, 63]), (43, [50, 55, 58, 62]), (45, [49, 52, 57, 61]),
		(46, [50, 53, 58, 62]), (39, [51, 55, 58, 63]), (45, [49, 52, 57, 61]), (45, [49, 52, 55, 61]),

		(46, [50, 53, 58, 62]), (48, [48, 52, 55, 60]), (38, [50, 53, 57, 62]), (38, [50, 53, 57, 62]),
		(43, [50, 55, 58, 62]), (39, [51, 55, 58, 63]), (45, [49, 52, 57, 61]), (45, [49, 52, 57, 61]),

		(38, [50, 53, 57, 62]), (45, [49, 52, 57, 61]), (38, [50, 53, 57, 62]), (39, [51, 55, 58, 63]),
		(43, [50, 55, 58, 62]), (46, [50, 53, 58, 62]), (45, [49, 52, 57, 61]), (45, [49, 52, 55, 61]),
	]

	step_s = step_samples / SR

	# 1. Urgent pounding dark contrabass / organ pedal (8th-note relentless march)
	bass_events = []
	for b, (root, voicing) in enumerate(chords):
		s = b * 16
		r = root if root >= 36 else root + 12
		for st in range(0, 16, 2):
			note = r + (12 if st in (6, 14) else 0)
			bass_events.append((s + st, note, 1.7, 1.0 if st % 4 == 0 else 0.85))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_pedal_bass(f, d, v, heavy=False), gain=0.38)

	# 2. Urgent Cathedral Pipe Organ Chords + Ominous War Bell every 8 bars
	for b, (root, voicing) in enumerate(chords):
		s = b * 16
		for off, ln, vel in [(0, 6, 0.92), (8, 6, 0.88)]:
			add_wrapped(buf, (s + off) * step_samples, fm_cathedral_organ(voicing, ln * step_s * 0.92, vel, dark=False), 0.22)
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, fm_tubular_bell(midi_hz(voicing[-1] + 12), 1.2, 0.95), 0.22)

	# 3. Fierce Urgent Bowed Gothic Strings Lead (D harmonic minor + Phrygian Eb)
	mel = [
		# A (0-7): Siege breach alarm
		(0, 74, 2, 1.0), (2, 74, 1, 0.9), (4, 77, 2, 1.0), (6, 76, 2, 0.95), (8, 81, 4, 1.0), (12, 77, 2, 0.95), (14, 74, 2, 0.95),
		(16, 75, 2, 1.0), (18, 74, 2, 0.95), (20, 75, 2, 1.0), (22, 79, 2, 1.0), (24, 82, 4, 1.0), (28, 79, 4, 0.95),
		(32, 81, 2, 1.0), (34, 77, 2, 0.95), (36, 74, 2, 0.95), (38, 77, 2, 1.0), (40, 81, 4, 1.0), (44, 86, 4, 1.0),
		(48, 85, 2, 1.0), (50, 81, 2, 0.95), (52, 76, 2, 0.95), (54, 73, 2, 0.95), (56, 76, 4, 1.0), (60, 81, 4, 1.0),
		(64, 82, 4, 1.0), (68, 81, 2, 0.95), (70, 77, 2, 0.95), (72, 74, 4, 1.0), (76, 77, 4, 0.95),
		(80, 84, 4, 1.0), (84, 82, 2, 0.95), (86, 79, 2, 0.95), (88, 76, 4, 1.0), (92, 79, 4, 0.95),
		(96, 86, 6, 1.0), (102, 84, 2, 0.95), (104, 81, 4, 1.0), (108, 77, 4, 0.95),
		(112, 85, 2, 1.0), (114, 81, 2, 0.95), (116, 85, 2, 1.0), (118, 81, 2, 0.95), (120, 76, 4, 1.0), (124, 73, 4, 1.0),

		# A' (8-15)
		(128, 86, 2, 1.0), (130, 81, 2, 0.95), (132, 77, 2, 0.95), (134, 81, 2, 1.0), (136, 86, 4, 1.0), (140, 84, 2, 0.95), (142, 81, 2, 0.95),
		(144, 87, 2, 1.0), (146, 86, 2, 0.95), (148, 82, 4, 1.0), (152, 79, 4, 1.0), (156, 82, 4, 1.0),
		(160, 86, 2, 1.0), (162, 82, 2, 0.95), (164, 79, 4, 1.0), (168, 82, 4, 1.0), (172, 86, 4, 1.0),
		(176, 85, 4, 1.0), (180, 81, 2, 0.95), (182, 76, 2, 0.95), (184, 81, 4, 1.0), (188, 85, 4, 1.0),
		(192, 86, 4, 1.0), (196, 82, 2, 0.95), (198, 77, 2, 0.95), (200, 74, 4, 1.0), (204, 77, 4, 1.0),
		(208, 87, 4, 1.0), (212, 82, 2, 0.95), (214, 79, 2, 0.95), (216, 82, 4, 1.0), (220, 87, 4, 1.0),
		(224, 85, 4, 1.0), (228, 81, 4, 1.0), (232, 76, 4, 1.0), (236, 81, 4, 1.0),
		(240, 85, 2, 1.0), (242, 84, 2, 0.95), (244, 81, 2, 0.95), (246, 76, 2, 0.95), (248, 73, 4, 1.0), (252, 76, 4, 1.0),

		# B (16-23): Desperate Last Stand on the Ramparts
		(256, 82, 6, 1.0), (262, 81, 2, 0.95), (264, 77, 4, 1.0), (268, 74, 4, 1.0),
		(272, 84, 6, 1.0), (278, 82, 2, 0.95), (280, 79, 4, 1.0), (284, 76, 4, 1.0),
		(288, 86, 6, 1.0), (294, 84, 2, 0.95), (296, 81, 4, 1.0), (300, 77, 4, 1.0),
		(304, 74, 2, 1.0), (306, 77, 2, 1.0), (308, 81, 2, 1.0), (310, 86, 2, 1.0), (312, 81, 4, 1.0), (316, 77, 4, 1.0),
		(320, 86, 4, 1.0), (324, 82, 4, 1.0), (328, 79, 4, 1.0), (332, 82, 4, 1.0),
		(336, 87, 4, 1.0), (340, 82, 4, 1.0), (344, 79, 4, 1.0), (348, 75, 4, 1.0),
		(352, 85, 6, 1.0), (358, 81, 2, 0.95), (360, 76, 4, 1.0), (364, 81, 4, 1.0),
		(368, 85, 4, 1.0), (372, 81, 4, 1.0), (376, 76, 4, 1.0), (380, 73, 4, 1.0),

		# C (24-31): Gothic Crisis Climax -> Turnaround
		(384, 74, 2, 1.0), (386, 77, 2, 1.0), (388, 81, 2, 1.0), (390, 77, 2, 1.0), (392, 86, 4, 1.0), (396, 81, 4, 1.0),
		(400, 73, 2, 1.0), (402, 76, 2, 1.0), (404, 81, 2, 1.0), (406, 76, 2, 1.0), (408, 85, 4, 1.0), (412, 81, 4, 1.0),
		(416, 74, 2, 1.0), (418, 77, 2, 1.0), (420, 81, 2, 1.0), (422, 86, 2, 1.0), (424, 84, 4, 1.0), (428, 81, 4, 1.0),
		(432, 82, 2, 1.0), (434, 79, 2, 1.0), (436, 75, 2, 1.0), (438, 79, 2, 1.0), (440, 82, 4, 1.0), (444, 87, 4, 1.0),
		(448, 86, 2, 1.0), (450, 82, 2, 1.0), (452, 79, 2, 1.0), (454, 82, 2, 1.0), (456, 86, 4, 1.0), (460, 82, 4, 1.0),
		(464, 86, 2, 1.0), (466, 82, 2, 1.0), (468, 77, 2, 1.0), (470, 82, 2, 1.0), (472, 86, 4, 1.0), (476, 82, 4, 1.0),
		(480, 85, 4, 1.0), (484, 81, 4, 1.0), (488, 76, 4, 1.0), (492, 81, 4, 1.0),
		(496, 81, 2, 1.0), (498, 82, 2, 1.0), (500, 84, 2, 1.0), (502, 85, 2, 1.0), (504, 81, 4, 1.0), (508, 73, 4, 1.0),
	]
	render_melody(buf, mel, step_samples, lambda f, d, v: fm_dark_strings(f, d, v, intense=True), gain=0.35)

	# 4. Frantic 16th-note Baroque Harpsichord Cascade
	harp_events = []
	for b, (root, voicing) in enumerate(chords):
		s = b * 16
		seq = [voicing[0] + 12, voicing[2] + 12, voicing[1] + 12, voicing[3] + 12]
		for st in range(16):
			harp_events.append((s + st, seq[st % 4], 0.88, 0.72 if st % 4 == 0 else 0.52))
	render_melody(buf, harp_events, step_samples, fm_harpsichord, gain=0.18)

	# 5. Thundering War-Drums, Double Timpani & Relentless Field Snare Assault
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, war["CL"], 0.42)
		if b % 8 == 7:
			for st, name, g in [(0, "W", 0.58), (2, "TD", 0.48), (4, "MS", 0.54), (6, "TA", 0.48),
			                    (8, "TD", 0.50), (9, "MS", 0.46), (10, "TA", 0.50), (11, "MS", 0.48),
			                    (12, "TF", 0.52), (13, "MS", 0.50), (14, "MS", 0.54), (15, "W", 0.58)]:
				add_wrapped(buf, (s + st) * step_samples, war[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 2, 6, 8, 10, 14):
				add_wrapped(buf, pos, war["W"], 0.54 if st in (0, 8) else 0.42)
			if st in (0, 3, 8, 11):
				add_wrapped(buf, pos, war["TD"] if st < 8 else war["TA"], 0.36)
			if st in (4, 12) or (st == 15 and b % 2 == 1):
				add_wrapped(buf, pos, war["MS"], 0.52)

	return master_track(buf, target_rms=0.25)


# ---------------------------------------------------------------------------
# Tracks 6-8: the survival maps and the plain square
# ---------------------------------------------------------------------------

def fm_cold_pad(notes, dur_s: float, vel: float = 1.0, bright: float = 0.6) -> np.ndarray:
	"""Slow-swelling detuned FM pad: mist (Fog) / empty space (Nothingness)."""
	rel = 1.1
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	mix = np.zeros(n, dtype=np.float64)
	idx = bright * (0.7 + 0.3 * np.sin(2.0 * np.pi * 0.21 * t))
	for k, midi in enumerate(notes):
		f = midi_hz(midi)
		for det in (0.9972, 1.0031):
			ph = 2.0 * np.pi * f * det * t + 0.9 * k
			mix += np.sin(ph + idx * np.sin(ph * 2.0))
	mix /= max(1, 2 * len(notes))
	env = np.minimum(1.0, t / (0.35 * dur_s)) * np.where(t < dur_s, 1.0, np.exp(-3.0 * (t - dur_s) / rel))
	env *= np.clip((n - np.arange(n)) / (0.05 * SR), 0.0, 1.0)
	return mix * env * vel


def fm_glass(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Small clean FM glass / electric-piano drop."""
	n = int((dur_s + 0.7) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	ph = 2.0 * np.pi * freq * t
	sig = np.sin(ph + 1.5 * np.exp(-t / 0.10) * np.sin(ph * 4.0)) + 0.25 * np.sin(ph * 2.0) * np.exp(-t / 0.2)
	fade = np.clip((n - np.arange(n)) / (0.05 * SR), 0.0, 1.0)
	return sig * np.exp(-t / 0.38) * np.minimum(1.0, t / 0.003) * fade * vel * 0.7


def echo_wrapped(buf: np.ndarray, delay: int, feedback: float, repeats: int) -> np.ndarray:
	"""Echoes that wrap round the loop, so the seam stays clean."""
	out = buf.copy()
	for k in range(1, repeats + 1):
		out += np.roll(buf, delay * k) * feedback ** k
	return out


def bars_to_events(phrases):
	"""[(bar, [(step, note, length, vel), ...]), ...] -> events with absolute steps."""
	return [(bar * 16 + st, note, ln, vel) for bar, notes in phrases for st, note, ln, vel in notes]


def compose_fog() -> np.ndarray:
	"""FOG: something is out there. Heartbeat, cold pads, a far bell, a creeping bass, a lonely string line."""
	rng = np.random.default_rng(19931031)
	step = int(round(SR * 60.0 / 96.0 / 4.0))
	step_s = step / SR
	bars = 24  # 60 s
	n = bars * 16 * step
	dry, wet = np.zeros(n), np.zeros(n)
	war = make_war_drum_kit(rng)
	kit = make_drum_kit(rng, heavy=True)
	# C minor with the flat second (Db) as the shiver: one chord every 2 bars.
	chords = [
		(36, [48, 55, 60, 63]), (44, [48, 56, 60, 63]), (41, [53, 56, 60, 65]), (43, [50, 55, 59, 65]),
		(36, [48, 55, 60, 63]), (37, [49, 56, 61, 65]), (44, [48, 56, 60, 63]), (43, [50, 55, 59, 65]),
		(41, [53, 56, 60, 68]), (37, [49, 56, 61, 65]), (36, [48, 55, 60, 67]), (43, [50, 55, 59, 62]),
	]
	bass = []
	for c, (root, voicing) in enumerate(chords):
		b = c * 2
		add_wrapped(wet, b * 16 * step, fm_cold_pad(voicing, 30.0 * step_s, 1.0, 0.7), 0.42)
		add_wrapped(wet, (b * 16 + (6 if c % 2 else 0)) * step, fm_tubular_bell(midi_hz(voicing[-1] + 12), 1.4, 0.8), 0.17)
		# Creeping bass: steps, a pause, steps...
		for bar in (b, b + 1):
			s = bar * 16
			bass += [(s, root, 3, 1.0), (s + 6, root, 2, 0.8), (s + 10, root + 12, 1.5, 0.6)]
			bass.append((s + 13, root + (1 if bar % 4 == 3 else 7), 2, 0.75))
	render_melody(dry, bass, step, lambda f, d, v: fm_pedal_bass(f, d, v, heavy=True), 0.30)

	mel = bars_to_events([
		(4, [(0, 72, 6, 0.9), (6, 75, 2, 0.8), (8, 74, 8, 0.9)]), (5, [(0, 72, 4, 0.8), (4, 68, 12, 0.9)]),
		(6, [(0, 67, 6, 0.9), (6, 71, 2, 0.8), (8, 74, 8, 0.95)]), (7, [(0, 71, 14, 0.85)]),
		(8, [(0, 75, 6, 1.0), (6, 74, 2, 0.85), (8, 72, 8, 0.95)]), (9, [(0, 67, 14, 0.9)]),
		(10, [(0, 73, 6, 1.0), (6, 72, 2, 0.85), (8, 68, 8, 0.95)]), (11, [(0, 65, 14, 0.9)]),
		(12, [(0, 68, 4, 0.9), (4, 72, 4, 0.95), (8, 75, 8, 1.0)]), (13, [(0, 74, 4, 0.9), (4, 72, 10, 0.95)]),
		(14, [(0, 71, 6, 0.95), (6, 74, 2, 0.9), (8, 77, 8, 1.0)]), (15, [(0, 74, 14, 0.9)]),
		(16, [(0, 80, 6, 1.0), (6, 79, 2, 0.9), (8, 77, 8, 0.95)]), (17, [(0, 72, 14, 0.9)]),
		(18, [(0, 77, 6, 1.0), (6, 75, 2, 0.9), (8, 73, 8, 0.95)]), (19, [(0, 68, 14, 0.9)]),
		(20, [(0, 67, 6, 0.9), (6, 72, 2, 0.85), (8, 75, 8, 0.95)]), (21, [(0, 72, 14, 0.85)]),
	])
	render_melody(wet, mel, step, lambda f, d, v: fm_dark_strings(f, d, v, intense=False), 0.27)
	# Nervous plucks that come and go.
	pluck = []
	for b in range(bars):
		if b % 8 < 2:
			continue
		v = chords[b // 2][1]
		for st, k in ((2, 1), (5, 2), (8, 3), (11, 2), (14, 1)):
			pluck.append((b * 16 + st, v[k] + 12, 1.2, 0.45 + 0.2 * (b >= 12)))
	render_melody(wet, pluck, step, fm_harpsichord, 0.15)

	for b in range(bars):
		s = b * 16
		# The heartbeat: lub-dub.
		for st, g in ((0, 0.42), (2, 0.29), (8, 0.38), (10, 0.26)):
			add_wrapped(dry, (s + st) * step, war["W"], g)
		if b >= 4:
			add_wrapped(wet, (s + 12) * step, war["MS"], 0.20)
			for st in range(2, 16, 4):
				add_wrapped(dry, (s + st) * step, kit["H"], 0.13)
		if b >= 12:
			add_wrapped(dry, (s + 4) * step, war["MS"], 0.24)
		if b % 4 == 3:
			for st, g in ((12, 0.24), (13, 0.28), (14, 0.33), (15, 0.38)):
				add_wrapped(wet, (s + st) * step, war["TA"], g)
		if b % 8 == 0:
			add_wrapped(wet, s * step, war["CL"], 0.22)
	return master_track(dry + echo_wrapped(wet, 3 * step, 0.42, 5), target_rms=0.20)


def compose_nothingness() -> np.ndarray:
	"""NOTHINGNESS: an empty grey square. One pulse, a few glass drops with long echoes, much air."""
	rng = np.random.default_rng(19950101)
	step = int(round(SR * 60.0 / 108.0 / 4.0))
	step_s = step / SR
	bars = 32  # 71 s
	n = bars * 16 * step
	dry, wet = np.zeros(n), np.zeros(n)
	kit = make_drum_kit(rng, heavy=False)
	# E Dorian, wide open voicings, 4 bars each.
	chords = [
		(40, [52, 59, 66, 67]), (45, [57, 61, 64, 71]), (43, [55, 59, 62, 69]), (45, [57, 61, 64, 66]),
		(40, [52, 59, 66, 71]), (38, [50, 57, 62, 66]), (43, [55, 59, 62, 69]), (47, [54, 59, 62, 69]),
	]
	bass = []
	for c, (root, voicing) in enumerate(chords):
		b = c * 4
		add_wrapped(wet, b * 16 * step, fm_cold_pad(voicing, 60.0 * step_s, 1.0, 0.45), 0.34)
		for bar in range(b, b + 4):
			s = bar * 16
			bass += [(s, root, 2, 1.0), (s + 3, root, 1, 0.65), (s + 6, root, 2, 0.85), (s + 11, root + 12, 1, 0.55)]
			if bar % 2:
				bass.append((s + 14, root + 7, 1.5, 0.7))
	render_melody(dry, bass, step, lambda f, d, v: fm_pedal_bass(f, d, v, heavy=False), 0.36)

	# A 3-against-4 pulse on two notes: it never quite lands, like walking without getting anywhere.
	pulse = []
	for i, st in enumerate(range(0, bars * 16, 3)):
		v = chords[st // 64][1]
		pulse.append((st, v[1 + i % 3] + 12, 1, 0.42 if (st // 128) % 2 == 0 else 0.6))
	render_melody(wet, pulse, step, lambda f, d, v: psg_square(f, d, v, duty=0.5), 0.075)

	drops = bars_to_events([
		(0, [(0, 83, 4, 0.9), (10, 78, 4, 0.7)]), (2, [(4, 79, 4, 0.8), (12, 76, 4, 0.7)]),
		(4, [(0, 81, 4, 0.9), (6, 85, 4, 0.8)]), (6, [(4, 83, 4, 0.8), (14, 76, 4, 0.7)]),
		(8, [(0, 86, 4, 0.9), (6, 83, 4, 0.8), (12, 81, 4, 0.7)]), (10, [(4, 78, 4, 0.8), (12, 79, 4, 0.8)]),
		(12, [(0, 81, 4, 0.9), (8, 85, 4, 0.8)]), (14, [(2, 88, 4, 0.9), (10, 85, 4, 0.7)]),
		(16, [(0, 83, 3, 0.9), (4, 86, 3, 0.9), (8, 90, 6, 1.0)]), (17, [(4, 88, 4, 0.8)]),
		(18, [(0, 86, 3, 0.9), (6, 83, 6, 0.8)]), (20, [(0, 81, 3, 0.9), (4, 86, 3, 0.9), (8, 90, 6, 1.0)]),
		(21, [(4, 88, 4, 0.8)]), (22, [(0, 85, 3, 0.9), (6, 81, 6, 0.8)]),
		(24, [(0, 83, 4, 0.9), (6, 86, 4, 0.9), (12, 81, 4, 0.8)]), (26, [(4, 79, 4, 0.8), (12, 74, 4, 0.7)]),
		(28, [(0, 78, 4, 0.9), (8, 81, 4, 0.8)]), (30, [(0, 86, 4, 0.8), (8, 83, 8, 0.8)]),
	])
	render_melody(wet, drops, step, fm_glass, 0.27)

	for b in range(bars):
		s = b * 16
		quiet = b % 16 >= 14  # the floor drops out before each half
		for st in ((0,) if quiet else (0, 6, 8) if b >= 8 else (0, 8)):
			add_wrapped(dry, (s + st) * step, kit["K"], 0.40 if st != 6 else 0.26)
		if quiet:
			continue
		if b >= 4:
			add_wrapped(wet, (s + 4) * step, kit["S"], 0.10)
			add_wrapped(wet, (s + 12) * step, kit["S"], 0.15)
		for st in range(2, 16, 4):
			add_wrapped(dry, (s + st) * step, kit["H"], 0.16)
		if b >= 16 and b % 2:
			add_wrapped(dry, (s + 14) * step, kit["O"], 0.11)
	return master_track(dry + echo_wrapped(wet, 3 * step, 0.48, 6), target_rms=0.19)


def compose_ruins() -> np.ndarray:
	"""RUINS: a pit fight under a storm sky. Tribal toms, a grinding Phrygian riff, a grim lead."""
	rng = np.random.default_rng(19960229)
	step = int(round(SR * 60.0 / 138.0 / 4.0))
	step_s = step / SR
	bars = 32  # 55.7 s
	n = bars * 16 * step
	dry, wet = np.zeros(n), np.zeros(n)
	kit = make_drum_kit(rng, heavy=True)
	war = make_war_drum_kit(rng)
	# E Phrygian: (root, [fifth chord], pad)
	E, F, G, D, C, B = (40, [52, 59, 64]), (41, [53, 60, 65]), (43, [55, 62, 67]), (38, [50, 57, 62]), (36, [48, 55, 60]), (47, [47, 54, 59])
	chords = [E, E, F, E, E, G, F, D,  E, E, F, E, C, D, F, B,
	          C, D, E, E, C, G, F, F,  E, F, G, F, C, D, B, B]
	bass = []
	for b, (root, power) in enumerate(chords):
		s = b * 16
		breakdown = 16 <= b < 20
		for st, up in ((0, 0), (2, 0), (3, 0), (6, 12), (8, 0), (10, 0), (11, 1 if root == 40 else 0), (14, 12)):
			if breakdown and st not in (0, 6, 8):
				continue
			bass.append((s + st, root + up, 1.6 if st in (0, 6, 8, 14) else 0.9, 1.0 if st % 8 == 0 else 0.85))
		for st, ln, v in ((0, 5, 1.0), (6, 1.5, 0.8), (8, 2, 0.9), (11, 2, 0.85)):
			if not breakdown or st == 0:
				add_wrapped(dry, (s + st) * step, fm_power_chord(power, ln * step_s * 0.9, v), 0.21)
		if b % 2 == 0:
			add_wrapped(wet, s * step, fm_cold_pad([x + 12 for x in power], 26.0 * step_s if chords[b + 1] is chords[b] else 13.0 * step_s, 1.0, 1.0), 0.16)
	render_melody(dry, bass, step, lambda f, d, v: fm_action_bass(f, d, v, grit=1.35), 0.38)

	mel = bars_to_events([
		(4, [(0, 76, 3, 1.0), (3, 77, 1, 0.9), (4, 76, 4, 1.0), (8, 71, 4, 0.9), (12, 74, 4, 0.95)]),
		(5, [(0, 74, 3, 1.0), (3, 76, 1, 0.9), (4, 79, 8, 1.0), (12, 74, 4, 0.9)]),
		(6, [(0, 77, 6, 1.0), (6, 76, 2, 0.9), (8, 72, 8, 0.95)]), (7, [(0, 74, 6, 1.0), (6, 72, 2, 0.9), (8, 69, 6, 0.95)]),
		(8, [(0, 76, 2, 1.0), (2, 76, 2, 0.9), (4, 79, 4, 1.0), (8, 77, 2, 0.95), (10, 76, 6, 1.0)]),
		(9, [(0, 71, 4, 0.9), (4, 74, 4, 0.95), (8, 76, 8, 1.0)]),
		(10, [(0, 81, 6, 1.0), (6, 79, 2, 0.95), (8, 77, 8, 1.0)]), (11, [(0, 76, 12, 1.0)]),
		(12, [(0, 79, 4, 1.0), (4, 76, 4, 0.95), (8, 72, 8, 0.95)]), (13, [(0, 81, 4, 1.0), (4, 78, 4, 0.95), (8, 74, 8, 0.95)]),
		(14, [(0, 84, 4, 1.0), (4, 81, 4, 0.95), (8, 77, 8, 1.0)]), (15, [(0, 78, 4, 1.0), (4, 75, 4, 1.0), (8, 71, 6, 1.0)]),
		(20, [(0, 79, 6, 1.0), (6, 76, 2, 0.95), (8, 84, 8, 1.0)]), (21, [(0, 83, 6, 1.0), (6, 79, 2, 0.95), (8, 74, 8, 1.0)]),
		(22, [(0, 81, 6, 1.0), (6, 84, 2, 0.95), (8, 89, 8, 1.0)]), (23, [(0, 88, 4, 1.0), (4, 84, 4, 1.0), (8, 81, 4, 1.0), (12, 77, 4, 1.0)]),
		(24, [(0, 76, 2, 1.0), (2, 79, 2, 1.0), (4, 83, 4, 1.0), (8, 88, 8, 1.0)]), (25, [(0, 89, 4, 1.0), (4, 84, 4, 1.0), (8, 81, 8, 1.0)]),
		(26, [(0, 86, 4, 1.0), (4, 83, 4, 1.0), (8, 79, 8, 1.0)]), (27, [(0, 81, 4, 1.0), (4, 77, 4, 1.0), (8, 72, 6, 1.0)]),
		(28, [(0, 79, 6, 1.0), (6, 76, 2, 0.95), (8, 72, 8, 1.0)]), (29, [(0, 81, 6, 1.0), (6, 78, 2, 0.95), (8, 74, 8, 1.0)]),
		(30, [(0, 75, 4, 1.0), (4, 78, 4, 1.0), (8, 83, 8, 1.0)]),
	])
	render_melody(wet, mel, step, lambda f, d, v: fm_action_lead(f, d, v, overdrive=1.4), 0.24)
	quiet_line = bars_to_events([(16, [(0, 67, 14, 0.9)]), (17, [(0, 69, 14, 0.9)]), (18, [(0, 71, 8, 1.0), (8, 72, 4, 0.9), (12, 71, 4, 0.9)]), (19, [(0, 64, 14, 0.9)])])
	render_melody(wet, quiet_line, step, lambda f, d, v: fm_dark_strings(f, d, v, intense=False), 0.32)

	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(dry, s * step, war["CL"], 0.38)
		if 16 <= b < 20:
			hits = [(0, war["W"], 0.55), (6, kit["T3"], 0.40), (8, war["W"], 0.45), (11, kit["T3"], 0.36), (14, kit["T2"], 0.36)]
		elif b % 8 == 7:
			hits = [(0, kit["K"], 0.54), (4, kit["S"], 0.50), (6, kit["T1"], 0.44), (8, kit["T1"], 0.46), (9, kit["T2"], 0.44),
			        (10, kit["T2"], 0.46), (12, kit["T3"], 0.50), (13, kit["T3"], 0.50), (14, kit["S"], 0.52), (15, kit["S"], 0.55)]
		else:
			hits = [(0, kit["K"], 0.54), (3, kit["K"], 0.40), (8, kit["K"], 0.50), (10, kit["K"], 0.42),
			        (4, kit["S"], 0.50), (12, kit["S"], 0.52), (6, kit["T3"], 0.34), (7, kit["T3"], 0.30), (14, kit["T2"], 0.34), (15, kit["T3"], 0.36)]
			hits += [(st, kit["H"], 0.17) for st in range(0, 16, 2)]
		for st, drum, g in hits:
			add_wrapped(dry, (s + st) * step, drum, g)
	return master_track(dry + echo_wrapped(wet, 3 * step, 0.30, 3), target_rms=0.23)


def fm_soft_flute(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Gentle two-operator FM flute: almost a sine, slow attack, late vibrato."""
	rel = 0.35
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	vib = 0.0045 * np.clip((t - 0.35) / 0.5, 0.0, 1.0) * np.sin(2.0 * np.pi * 4.6 * t)
	ph = 2.0 * np.pi * np.cumsum(freq * (1.0 + vib)) / SR
	sig = np.sin(ph + (0.35 + 0.25 * np.exp(-t / 0.12)) * np.sin(ph * 2.0))
	return sig * adsr_env(n, int(dur_s * SR), 0.07, 0.4, 0.75, rel) * np.clip((n - np.arange(n)) / (0.03 * SR), 0.0, 1.0) * vel


def fm_soft_epiano(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Mellow FM electric piano: a small bell in the attack, then a long warm decay."""
	n = int((dur_s + 0.9) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	ph = 2.0 * np.pi * freq * t
	sig = np.sin(ph + 0.75 * np.exp(-t / 0.35) * np.sin(ph)) + 0.10 * np.exp(-t / 0.06) * np.sin(ph * 7.0)
	return sig * np.exp(-t / 0.75) * np.minimum(1.0, t / 0.006) * np.clip((n - np.arange(n)) / (0.05 * SR), 0.0, 1.0) * vel


def compose_lake_briefing() -> np.ndarray:
	"""The calm before a Lake day: the Lake theme's key (A minor), chords and hook at exactly half its speed.
	No drums. Voices as the old chip had them: 3-note pad, electric piano, bass and flute (6 FM channels)."""
	step = int(round(SR * 60.0 / 75.0 / 4.0))
	step_s = step / SR
	bars = 24  # 76.8 s
	n = bars * 16 * step
	dry, wet = np.zeros(n), np.zeros(n)
	Am, G, F, C, Dm, Em, E = (45, [57, 60, 64]), (43, [55, 59, 62]), (41, [53, 57, 60]), (48, [55, 60, 64]), (38, [53, 57, 62]), (40, [55, 59, 64]), (40, [56, 59, 64])
	chords = [Am, G, F, C, Dm, Am, F, E,
	          F, G, C, Am, Dm, F, G, E,
	          Am, G, F, C, Dm, Em, F, G]
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		add_wrapped(wet, s * step, fm_cold_pad(triad, 14.0 * step_s, 1.0, 0.28), 0.30)
		add_wrapped(dry, s * step, fm_pedal_bass(midi_hz(root), 9.0 * step_s, 0.9, heavy=True), 0.20)
		add_wrapped(dry, (s + 10) * step, fm_pedal_bass(midi_hz(root + (7 if root < 45 else 0)), 4.5 * step_s, 0.6, heavy=True), 0.18)
		# Broken chord, up and back down, one note every half beat.
		up = [triad[0], triad[1], triad[2], triad[0] + 12, triad[1] + 12, triad[0] + 12, triad[2], triad[1]]
		for k, note in enumerate(up):
			add_wrapped(wet, (s + 2 * k) * step, fm_soft_epiano(midi_hz(note), 2 * step_s, 0.85 if k % 4 == 0 else 0.6), 0.17)
	mel = bars_to_events([
		# The Lake hook (A - C - B - A - G - E), slowed down, with room to breathe.
		(0, [(4, 69, 4, 0.8), (8, 72, 4, 0.9), (12, 71, 4, 0.85)]), (1, [(0, 67, 10, 0.85)]),
		(2, [(4, 69, 4, 0.8), (8, 72, 4, 0.9), (12, 77, 4, 0.9)]), (3, [(0, 76, 12, 0.9)]),
		(4, [(0, 74, 6, 0.9), (6, 72, 2, 0.75), (8, 69, 6, 0.85)]), (5, [(0, 72, 6, 0.85), (6, 71, 2, 0.75), (8, 69, 7, 0.85)]),
		(6, [(0, 69, 4, 0.8), (4, 72, 4, 0.85), (8, 69, 6, 0.8)]), (7, [(0, 71, 12, 0.85)]),
		(8, [(0, 72, 6, 0.9), (6, 77, 2, 0.8), (8, 81, 7, 0.95)]), (9, [(0, 79, 6, 0.9), (6, 77, 2, 0.8), (8, 74, 7, 0.85)]),
		(10, [(0, 76, 6, 0.9), (6, 79, 2, 0.8), (8, 84, 7, 0.95)]), (11, [(0, 81, 4, 0.9), (4, 79, 4, 0.8), (8, 76, 7, 0.85)]),
		(12, [(0, 77, 6, 0.9), (6, 76, 2, 0.8), (8, 74, 7, 0.85)]), (13, [(0, 72, 6, 0.85), (6, 74, 2, 0.75), (8, 76, 4, 0.85), (12, 77, 4, 0.85)]),
		(14, [(0, 74, 14, 0.85)]), (15, [(0, 71, 8, 0.85), (8, 68, 6, 0.75)]),
		# The flute rests; the electric piano is left alone before the loop comes round.
		(17, [(8, 74, 4, 0.7), (12, 71, 4, 0.7)]), (18, [(0, 72, 12, 0.75)]),
		(20, [(4, 69, 4, 0.7), (8, 74, 6, 0.8)]), (21, [(0, 71, 12, 0.75)]), (22, [(0, 72, 6, 0.75), (6, 71, 2, 0.65), (8, 69, 7, 0.75)]), (23, [(0, 67, 6, 0.7), (6, 69, 2, 0.6), (8, 71, 7, 0.75)]),
	])
	render_melody(wet, mel, step, fm_soft_flute, 0.23)
	return master_track(dry + echo_wrapped(wet, 3 * step, 0.30, 4), target_rms=0.105)


def fm_labyrinth_bass(freq: float, dur_s: float, vel: float = 1.0, accent: bool = False) -> np.ndarray:
	"""Warm, rubbery 16-bit FM fretless/slap groove bass for slow Labyrinth exploration."""
	rel = 0.08
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	ph = 2.0 * np.pi * freq * t
	# Smooth woody sustain with crisp metallic pop on accented octave hits (audible on small speakers too).
	pop = (3.6 if accent else 2.0) * np.exp(-t / (0.042 if accent else 0.065))
	mod_idx = 0.85 + pop
	mod = np.sin(ph * 2.0 + 0.45 * np.sin(ph * 2.0))
	bite = (1.1 if accent else 0.45) * np.exp(-t / 0.022) * np.sin(ph * 3.0)
	carrier = np.sin(ph + mod_idx * mod + bite)
	sub = 0.34 * np.sin(ph)
	env = adsr_env(n, dur_n, 0.002, 0.11, 0.66, rel)
	return np.tanh((carrier * 0.85 + sub) * env * vel * 1.25) * 0.84


def fm_crystal_bell(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Classic shimmering 16-bit FM crystal chime / marimba hook voice."""
	rel = 0.24
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	vib = 0.0038 * np.clip((t - 0.14) / 0.18, 0.0, 1.0) * np.sin(2.0 * np.pi * 5.2 * t)
	ph = 2.0 * np.pi * np.cumsum(freq * (1.0 + vib)) / SR
	# Crisp metallic FM chime attack melting into a sweet singing bell body.
	sparkle = 2.4 * np.exp(-t / 0.045) * np.sin(ph * 4.0)
	warmth = (0.75 + 1.15 * np.exp(-t / 0.14)) * np.sin(ph * 2.0)
	sig = np.sin(ph + warmth + sparkle) + 0.22 * np.sin(ph * 2.0) * np.exp(-t / 0.16)
	env = adsr_env(n, dur_n, 0.002, 0.22, 0.46, rel)
	fade = np.clip((n - np.arange(n)) / (0.025 * SR), 0.0, 1.0)
	return sig * env * fade * vel * 0.82


def fm_labyrinth_lead(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Expressive, velvety 16-bit FM synth-brass / fusion lead for the Labyrinth hook."""
	rel = 0.16
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	vib_ramp = np.clip((t - 0.12) / 0.18, 0.0, 1.0)
	inst_f = freq * (1.0 + 0.0068 * vib_ramp * np.sin(2.0 * np.pi * 5.4 * t))
	ph1 = 2.0 * np.pi * np.cumsum(inst_f) / SR
	ph2 = 2.0 * np.pi * np.cumsum(inst_f * 1.0042) / SR

	# Gentle brassy swell in the FM modulation index (signature 16-bit smooth lead feel).
	m_env = 1.05 + 1.85 * (1.0 - np.exp(-t / 0.045)) * np.exp(-t / 0.42)
	v1 = np.sin(ph1 + m_env * np.sin(ph1 + 0.40 * np.sin(ph1 * 2.0)))
	v2 = np.sin(ph2 + (m_env * 0.78) * np.sin(ph2 * 2.0))
	env = adsr_env(n, dur_n, 0.014, 0.18, 0.76, rel)
	fade = np.clip((n - np.arange(n)) / (0.025 * SR), 0.0, 1.0)
	return (0.58 * v1 + 0.42 * v2) * env * fade * vel * 0.85


def fm_labyrinth_ep(notes, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Lush 16-bit FM electric-piano / jazz-fusion chord pad (7th & 9th voicings)."""
	rel = 0.30
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	mix = np.zeros(n, dtype=np.float64)
	tine = 1.45 * np.exp(-t / 0.075)
	body = 0.55 + 0.55 * np.exp(-t / 0.35)
	for k, midi in enumerate(notes):
		f = midi_hz(midi)
		det = 1.0 + (0.0018 if k % 2 == 0 else -0.0016)
		ph = 2.0 * np.pi * f * det * t + 0.35 * k
		mix += np.sin(ph + body * np.sin(ph) + tine * np.sin(ph * 7.0) * 0.16)
	mix /= max(1, len(notes))
	env = adsr_env(n, dur_n, 0.010, 0.32, 0.58, rel)
	fade = np.clip((n - np.arange(n)) / (0.03 * SR), 0.0, 1.0)
	return mix * env * fade * vel * 0.85


def make_labyrinth_perc(rng: np.random.Generator):
	"""Crisp 16-bit DAC slow-groove kit plus woody FM rimshot & conga taps."""
	kit = make_drum_kit(rng, heavy=False)

	# Hollow wooden FM rim / maze clave
	n_r = int(0.065 * SR)
	t = np.arange(n_r, dtype=np.float64) / SR
	ph_r = 2.0 * np.pi * 680.0 * t
	rim = np.sin(ph_r + 1.8 * np.exp(-t / 0.008) * np.sin(ph_r * 2.42)) * np.exp(-t / 0.016)
	kit["RIM"] = quantize_dac(np.tanh(rim * 1.35) * 0.78, hold=2, bits=8)

	# Pitched FM hand-congas (hi & lo) for hypnotic slow-groove labyrinth pocket
	for key, f0, f1 in (("CH", 310.0, 235.0), ("CL", 215.0, 162.0)):
		n_c = int(0.14 * SR)
		t = np.arange(n_c, dtype=np.float64) / SR
		fc = f1 + (f0 - f1) * np.exp(-t / 0.018)
		ph = 2.0 * np.pi * np.cumsum(fc) / SR
		slap = rng.uniform(-1.0, 1.0, n_c) * np.exp(-t / 0.005) * 0.18
		cg = (np.sin(ph + 0.85 * np.exp(-t / 0.025) * np.sin(ph * 1.5)) + slap) * np.exp(-t / 0.055)
		kit[key] = quantize_dac(np.tanh(cg * 1.35) * 0.80, hold=2, bits=8)
	return kit


def compose_labyrinth() -> np.ndarray:
	"""Labyrinth: slow (88 BPM), mysterious, catchy 16-bit FM console groove in G minor.
	Fretless/slap FM bass, shimmering crystal-bell hook, warm FM synth-brass lead,
	lush 7th/9th electric-piano chords, sparkling PSG pulse arpeggios, and tight DAC groove drums."""
	rng = np.random.default_rng(19920519)
	bpm = 88.0
	step = int(round(SR * 60.0 / bpm / 4.0))
	step_s = step / SR
	bars = 24  # ~65.5 s seamless loop (A: 0-7, A': 8-15, B: 16-23)
	n = bars * 16 * step
	dry, wet = np.zeros(n), np.zeros(n)
	kit = make_labyrinth_perc(rng)

	# Rich 16-bit fusion-mystery harmony in G minor (min9, maj7, dom7, half-dim7):
	Gm9   = (43, [58, 62, 65, 69])  # G2 + Bb D F A
	F6    = (41, [57, 60, 62, 65])  # F2 + A C D F
	EbM7  = (39, [55, 58, 62, 63])  # Eb2 + G Bb D Eb
	D7    = (38, [54, 57, 60, 62])  # D2 + F# A C D
	D7hi  = (38, [54, 57, 60, 66])  # D2 + F# A C F#
	Cm9   = (48, [55, 58, 62, 63])  # C3 + G Bb D Eb
	F9    = (41, [57, 60, 63, 67])  # F2 + A C Eb G
	BbM7  = (46, [53, 57, 58, 62])  # Bb2 + F A Bb D
	Am7b5 = (45, [55, 57, 60, 63])  # A2 + G A C Eb

	chords = [
		# A (0-7): Iconic labyrinth groove
		Gm9, F6, EbM7, D7,
		Gm9, F6, Cm9, D7hi,
		# A' (8-15): Hook expanded with FM lead + lift into Eb/Cm/Am7b5
		Gm9, F6, EbM7, D7,
		EbM7, Cm9, Am7b5, D7hi,
		# B (16-23): Soaring, memorable deep-maze chorus + turnaround back to bar 0
		Cm9, F9, BbM7, EbM7,
		Am7b5, D7hi, Gm9, D7,
	]

	# 1. Syncopated 16-bit FM fretless/slap groove bass with walking approach notes
	for b, (root, _voicing) in enumerate(chords):
		s = b * 16
		next_root = chords[(b + 1) % bars][0]
		# Pick a smooth scale/chromatic lead-in note into the next bar's root.
		if next_root > root:
			lead_in = next_root - 1 if (next_root - root) > 2 else root + 2
		elif next_root < root:
			lead_in = next_root + 1 if (root - next_root) > 2 else root - 1
		else:
			lead_in = root + 7
		r = root if root <= 46 else root - 12
		oct_up = r + 12
		fifth = r + 7 if (r + 7) <= 55 else r - 5

		if 8 <= b < 16:
			pat = [
				(0, r, 2.6, 1.00, False),
				(3, oct_up, 1.4, 0.90, True),
				(5, r + 5, 1.0, 0.72, False),
				(6, r, 1.8, 0.92, False),
				(8, fifth, 2.2, 0.88, False),
				(10, r, 1.8, 0.86, False),
				(12, oct_up, 1.6, 0.94, True),
				(14, lead_in if lead_in <= 48 else lead_in - 12, 1.8, 0.86, False),
			]
		else:
			pat = [
				(0, r, 2.8, 1.00, False),
				(3, oct_up, 1.5, 0.88, True),
				(6, r, 1.9, 0.92, False),
				(8, fifth, 2.0, 0.86, False),
				(10, r, 1.9, 0.88, False),
				(12, oct_up, 1.5, 0.92, True),
				(14, lead_in if lead_in <= 48 else lead_in - 12, 1.9, 0.85, False),
			]
		for off, note, ln, vel, acc in pat:
			add_wrapped(dry, int(round((s + off) * step)),
			            fm_labyrinth_bass(midi_hz(note), ln * step_s * 0.92, vel, accent=acc), 0.34)

	# 2. Lush 16-bit FM Electric-Piano Chords (syncopated rhythmic comps + sustained beds)
	for b, (_root, voicing) in enumerate(chords):
		s = b * 16
		if b >= 16:
			# Warmer sustained chords in Section B chorus with gentle offbeat shimmer
			for off, ln, vel in ((0, 7.2, 0.90), (8, 5.2, 0.82), (14, 1.8, 0.68)):
				add_wrapped(wet, (s + off) * step, fm_labyrinth_ep(voicing, ln * step_s, vel), 0.24)
		else:
			# Groovy syncopated 16-bit comping in A & A'
			for off, ln, vel in ((0, 5.5, 0.88), (6, 3.5, 0.74), (10, 5.2, 0.80)):
				add_wrapped(wet, (s + off) * step, fm_labyrinth_ep(voicing, ln * step_s, vel), 0.23)

	# 3. Main Catchy Crystal-Bell Hook (plays Section A lead, then glittering counter-echoes in A' & B)
	bell_lead = bars_to_events([
		# A (0-3): Unforgettable syncopated G-minor labyrinth motif
		(0, [(0, 74, 2.8, 1.0), (3, 77, 2.8, 0.96), (6, 79, 2.0, 1.0), (8, 77, 2.0, 0.92), (10, 74, 2.0, 0.92), (12, 70, 2.0, 0.88), (14, 72, 2.0, 0.90)]),
		(1, [(0, 74, 2.0, 0.95), (2, 72, 3.8, 0.96), (6, 69, 3.8, 0.90), (10, 72, 2.0, 0.92), (12, 74, 3.4, 0.96)]),
		(2, [(0, 70, 2.8, 0.95), (3, 74, 2.8, 0.98), (6, 79, 2.0, 1.0), (8, 77, 2.0, 0.94), (10, 74, 2.0, 0.92), (12, 70, 3.6, 0.92)]),
		(3, [(0, 69, 2.8, 0.94), (3, 72, 2.8, 0.96), (6, 70, 2.0, 0.92), (8, 69, 3.8, 0.94), (12, 66, 2.0, 0.92), (14, 69, 2.0, 0.94)]),
		# A (4-7): Hook returns and climbs up to Bb5 -> A5 -> G5!
		(4, [(0, 74, 2.8, 1.0), (3, 77, 2.8, 0.98), (6, 79, 2.0, 1.0), (8, 82, 3.8, 1.0), (12, 81, 2.0, 0.96), (14, 79, 2.0, 0.95)]),
		(5, [(0, 77, 3.8, 0.98), (4, 74, 2.0, 0.92), (6, 72, 3.8, 0.92), (10, 74, 2.0, 0.94), (12, 77, 3.6, 0.98)]),
		(6, [(0, 75, 2.8, 0.98), (3, 74, 2.8, 0.95), (6, 72, 2.0, 0.92), (8, 70, 2.0, 0.90), (10, 72, 2.0, 0.94), (12, 75, 3.6, 0.98)]),
		(7, [(0, 74, 5.5, 1.0), (6, 72, 2.0, 0.92), (8, 70, 2.0, 0.90), (10, 69, 2.0, 0.90), (12, 66, 3.6, 0.95)]),
	])
	render_melody(wet, bell_lead, step, fm_crystal_bell, 0.34)

	# Delicate crystal-bell high counter-answers in A' & B (call-and-response with the warm FM lead)
	bell_echo = bars_to_events([
		(8,  [(6, 86, 1.8, 0.65), (14, 84, 1.8, 0.60)]),
		(9,  [(6, 81, 2.0, 0.62), (14, 86, 1.8, 0.65)]),
		(10, [(6, 86, 1.8, 0.65), (12, 82, 2.2, 0.62)]),
		(11, [(6, 81, 2.0, 0.65), (12, 78, 2.4, 0.68)]),
		(12, [(6, 86, 2.0, 0.66), (14, 82, 1.8, 0.62)]),
		(13, [(6, 84, 2.0, 0.66), (14, 79, 1.8, 0.62)]),
		(14, [(6, 84, 2.0, 0.66), (12, 81, 2.4, 0.66)]),
		(15, [(4, 86, 2.0, 0.65), (8, 90, 2.4, 0.70), (12, 86, 2.0, 0.66)]),
		(16, [(6, 86, 1.8, 0.62), (10, 84, 2.0, 0.60)]),
		(17, [(6, 84, 1.8, 0.62), (10, 82, 2.0, 0.60)]),
		(18, [(6, 86, 2.0, 0.65), (12, 81, 2.0, 0.62)]),
		(19, [(6, 82, 2.0, 0.65), (10, 79, 2.2, 0.62)]),
		(20, [(6, 84, 2.0, 0.65), (12, 81, 2.0, 0.62)]),
		(21, [(6, 81, 2.0, 0.66), (12, 78, 2.4, 0.68)]),
		(22, [(6, 86, 2.0, 0.66), (12, 82, 2.2, 0.65)]),
		(23, [(8, 81, 2.0, 0.65), (12, 78, 2.2, 0.68)]),
	])
	render_melody(wet, bell_echo, step, fm_crystal_bell, 0.19)

	# 4. Warm Singing 16-bit FM Synth-Brass Lead (takes over A' & soaring B chorus, plus subtle echo on A bars 4-7)
	synth_lead = bars_to_events([
		# Gentle harmony swell in second half of A (bars 4-7)
		(4, [(8, 79, 3.8, 0.65), (12, 77, 2.0, 0.60), (14, 74, 2.0, 0.60)]),
		(5, [(0, 72, 3.8, 0.62), (12, 74, 3.4, 0.64)]),
		(6, [(0, 72, 5.5, 0.64), (12, 72, 3.4, 0.64)]),
		(7, [(0, 70, 5.5, 0.64), (12, 66, 3.6, 0.66)]),
		# A' (8-15): Full singing FM lead on the hook + mysterious climb
		(8,  [(0, 74, 2.8, 1.0), (3, 77, 2.8, 0.98), (6, 79, 2.0, 1.0), (8, 77, 2.0, 0.94), (10, 74, 2.0, 0.92), (12, 70, 2.0, 0.90), (14, 72, 2.0, 0.94)]),
		(9,  [(0, 74, 2.0, 0.98), (2, 72, 3.8, 0.98), (6, 69, 3.8, 0.92), (10, 72, 2.0, 0.94), (12, 74, 3.6, 0.98)]),
		(10, [(0, 70, 2.8, 0.96), (3, 74, 2.8, 0.98), (6, 79, 2.0, 1.0), (8, 77, 2.0, 0.95), (10, 74, 2.0, 0.94), (12, 70, 3.6, 0.94)]),
		(11, [(0, 69, 2.8, 0.95), (3, 72, 2.8, 0.96), (6, 70, 2.0, 0.94), (8, 69, 3.8, 0.95), (12, 66, 2.0, 0.94), (14, 69, 2.0, 0.96)]),
		(12, [(0, 79, 2.8, 1.0), (3, 77, 2.8, 0.96), (6, 74, 2.0, 0.94), (8, 75, 3.8, 0.98), (12, 79, 3.8, 1.0)]),
		(13, [(0, 82, 2.8, 1.0), (3, 79, 2.8, 0.96), (6, 75, 2.0, 0.94), (8, 74, 3.8, 0.96), (12, 72, 3.8, 0.95)]),
		(14, [(0, 75, 3.8, 0.98), (4, 72, 2.0, 0.94), (6, 69, 2.0, 0.92), (8, 72, 3.8, 0.96), (12, 75, 3.8, 0.98)]),
		(15, [(0, 74, 3.8, 0.98), (4, 78, 3.8, 1.0), (8, 81, 3.8, 1.0), (12, 78, 2.0, 0.96), (14, 81, 2.0, 1.0)]),
		# B (16-23): Soaring, memorable deep-maze chorus
		(16, [(0, 79, 5.8, 1.0), (6, 77, 2.0, 0.96), (8, 75, 3.8, 0.98), (12, 74, 2.0, 0.94), (14, 72, 2.0, 0.94)]),
		(17, [(0, 77, 5.8, 1.0), (6, 75, 2.0, 0.96), (8, 74, 3.8, 0.98), (12, 72, 2.0, 0.94), (14, 70, 2.0, 0.92)]),
		(18, [(0, 74, 3.8, 1.0), (4, 77, 2.0, 0.96), (6, 81, 2.0, 1.0), (8, 79, 3.8, 1.0), (12, 77, 3.8, 0.96)]),
		(19, [(0, 79, 2.8, 1.0), (3, 77, 2.8, 0.96), (6, 74, 2.0, 0.94), (8, 70, 5.6, 0.95), (14, 74, 2.0, 0.96)]),
		(20, [(0, 75, 5.8, 1.0), (6, 74, 2.0, 0.95), (8, 72, 3.8, 0.96), (12, 69, 3.8, 0.94)]),
		(21, [(0, 78, 3.8, 1.0), (4, 74, 2.0, 0.94), (6, 72, 2.0, 0.94), (8, 74, 3.8, 0.98), (12, 78, 3.8, 1.0)]),
		(22, [(0, 79, 3.8, 1.0), (4, 76, 2.0, 0.98), (6, 74, 2.0, 0.96), (8, 79, 3.8, 1.0), (12, 74, 3.8, 0.96)]),
		(23, [(0, 78, 2.8, 1.0), (3, 74, 2.8, 0.96), (6, 72, 2.0, 0.94), (8, 70, 2.0, 0.92), (10, 69, 2.0, 0.92), (12, 66, 2.0, 0.92), (14, 69, 2.0, 0.95)]),
	])
	render_melody(wet, synth_lead, step, fm_labyrinth_lead, 0.30)

	# Gentle lower-third/sixth harmony pad on Section B chorus so the lift feels lush and memorable
	chorus_harm = bars_to_events([
		(16, [(0, 75, 5.8, 0.72), (8, 72, 7.2, 0.68)]),
		(17, [(0, 72, 5.8, 0.72), (8, 69, 7.2, 0.68)]),
		(18, [(0, 70, 5.8, 0.72), (8, 74, 7.2, 0.70)]),
		(19, [(0, 74, 5.8, 0.72), (8, 67, 7.2, 0.68)]),
		(20, [(0, 72, 5.8, 0.72), (8, 69, 7.2, 0.68)]),
		(21, [(0, 72, 5.8, 0.72), (8, 70, 7.2, 0.70)]),
		(22, [(0, 74, 7.5, 0.74), (8, 70, 7.2, 0.70)]),
		(23, [(0, 72, 5.8, 0.72), (8, 66, 7.2, 0.70)]),
	])
	render_melody(wet, chorus_harm, step, fm_soft_flute, 0.14)

	# 5. Sparkling SN76489 PSG Pulse Counter-Arpeggios (authentic 16-bit console shimmer)
	arp = []
	for b, (_root, voicing) in enumerate(chords):
		s = b * 16
		seq = [voicing[0] + 12, voicing[1] + 12, voicing[2] + 12, voicing[3] + 12]
		if b < 4:
			# Subtle pulse shimmer on offbeats in opening 4 bars
			for st, idx in ((2, 0), (6, 2), (10, 1), (14, 3)):
				arp.append((s + st, seq[idx], 0.9, 0.38))
		else:
			# Flowing 8th-note sparkling 16-bit arpeggio pattern
			pat = [0, 2, 1, 3, 2, 1, 3, 2]
			vel_hi = 0.56 if b >= 16 else 0.48
			for k, idx in enumerate(pat):
				arp.append((s + k * 2, seq[idx], 0.85, vel_hi if k % 2 == 0 else vel_hi * 0.72))
	render_melody(wet, arp, step, lambda f, d, v: psg_square(f, d, v, duty=0.25), 0.115)

	# 6. Slow-Groove 16-bit DAC Drums + Woody Rim/Conga Pocket
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(dry, s * step, kit["C"], 0.30)
		if b % 8 == 7:
			# Tasteful slow 16-bit tom + snare turnaround fill into the next section
			for st, name, g in (
				(0, "K", 0.48), (4, "S", 0.40), (6, "K", 0.34), (8, "T1", 0.36),
				(10, "T1", 0.36), (11, "T2", 0.38), (12, "T2", 0.40), (13, "T3", 0.42),
				(14, "S", 0.42), (15, "S", 0.46),
			):
				add_wrapped(dry, (s + st) * step, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step
			# Laid-back, head-nodding syncopated kick pocket
			if st in (0, 6, 10) or (b >= 8 and b % 2 == 1 and st == 3):
				add_wrapped(dry, pos, kit["K"], 0.48 if st == 0 else 0.38)
			# Crisp 16-bit backbeat snare + subtle ghost snare
			if st in (4, 12):
				add_wrapped(dry, pos, kit["S"], 0.40)
			elif st == 15 and b % 2 == 1:
				add_wrapped(dry, pos, kit["S"], 0.18)
			# Crisp 16th-note closed hats + breathing open hat
			if st == 14 and b % 2 == 1:
				add_wrapped(dry, pos, kit["O"], 0.20)
			elif st % 2 == 0:
				add_wrapped(dry, pos, kit["H"], 0.19 if st % 4 == 0 else 0.13)
			elif b >= 8 and st in (3, 7, 11):
				add_wrapped(dry, pos, kit["H"], 0.09)
			# Woody rim + pitched hand-conga labyrinth syncopation
			if st == 2:
				add_wrapped(wet, pos, kit["RIM"], 0.20)
			if st == 7:
				add_wrapped(wet, pos, kit["CH"], 0.24)
			if st == 11 and b % 2 == 0:
				add_wrapped(wet, pos, kit["CL"], 0.22)
			elif st == 13 and b % 2 == 1:
				add_wrapped(wet, pos, kit["CH"], 0.20)

	# Clean dotted-eighth wrapped labyrinth cavern echo on melodic/chime wet bus
	return master_track(dry + echo_wrapped(wet, 3 * step, 0.30, 4), target_rms=0.215)


def main() -> int:
	sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
	from music_grand_castle import compose_grand_castle

	out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
		os.path.dirname(__file__), "..", "..", "SourceArt", "Generated", "Music"
	)
	os.makedirs(out_dir, exist_ok=True)
	tracks = [
		("S_Music_Menu.wav", compose_menu_theme),
		("S_Music_Lake.wav", compose_lake_action),
		("S_Music_Lake_Intense.wav", compose_lake_intense),
		("S_Music_Castle.wav", compose_castle_serious),
		("S_Music_Castle_Intense.wav", compose_castle_intense),
		("S_Music_Fog.wav", compose_fog),
		("S_Music_Nothingness.wav", compose_nothingness),
		("S_Music_Ruins.wav", compose_ruins),
		("S_Music_Lake_Briefing.wav", compose_lake_briefing),
		("S_Music_Labyrinth.wav", compose_labyrinth),
		("S_Music_GrandCastle.wav", compose_grand_castle),
	]
	only = sys.argv[2:]
	unknown = set(only) - {name[:-4] for name, _ in tracks}
	if unknown:
		print(f"[gen_music] unknown track(s): {', '.join(sorted(unknown))}")
		return 1
	if only:
		tracks = [t for t in tracks if t[0][:-4] in only]
	for name, fn in tracks:
		pcm = fn()
		path = os.path.join(out_dir, name)
		write_wav(path, pcm)
		dur = len(pcm) / SR
		peak = int(np.max(np.abs(pcm)))
		rms = float(np.sqrt(np.mean(pcm.astype(np.float64) ** 2))) / 32768.0
		seam = int(np.max(np.abs(np.asarray(pcm[0], dtype=np.int32) - np.asarray(pcm[-1], dtype=np.int32))))
		print(f"[gen_music] {name}: {dur:.2f}s, peak={peak}, rms={rms:.3f}, seam_delta={seam}")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
