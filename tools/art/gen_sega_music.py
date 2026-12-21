#!/usr/bin/env python3
"""
Procedural Sega Genesis / Mega Drive (YM2612 FM + SN76489 PSG + 11 kHz DAC drums)
instrumental music generator for AndroidGame2.

No singing or lyrics. Produces 4 seamlessly looping 32 kHz mono 16-bit PCM WAV files:
  - S_Sega_Lake.wav           (Lake map normal theme, upbeat 16-bit adventure)
  - S_Sega_Lake_Intense.wav   (Lake map intense theme, <30% HP danger drive)
  - S_Sega_Castle.wav         (Defend Castle normal theme, gothic heroic action)
  - S_Sega_Castle_Intense.wav (Defend Castle intense theme, <30% HP siege boss)

All tails wrap around the exact loop length so every track loops cleanly with zero clicks.
Deterministic output (fixed RNG seed).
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
			# Rare very long tail: wrap multiple times
			pos = 0
			off = first
			while off < m:
				chunk = min(n, m - off)
				buf[pos:pos + chunk] += sig[off:off + chunk] * gain
				off += chunk


def adsr_env(n: int, dur_samples: int, a: float, d: float, s: float, r: float) -> np.ndarray:
	"""Linear-attack / exponential-decay / sustain / exponential-release envelope."""
	env = np.zeros(n, dtype=np.float64)
	na = max(1, int(a * SR))
	nd = max(1, int(d * SR))
	nr = max(1, int(r * SR))
	gate = min(n, max(na, dur_samples))

	# Attack
	a_end = min(na, gate)
	env[:a_end] = np.linspace(0.0, 1.0, a_end, endpoint=False)

	# Decay + Sustain during gate
	if gate > a_end:
		k = np.arange(gate - a_end, dtype=np.float64)
		env[a_end:gate] = s + (1.0 - s) * np.exp(-3.5 * k / nd)

	# Release after gate
	if n > gate:
		rel_len = min(nr, n - gate)
		start_lvl = env[gate - 1] if gate > 0 else 0.0
		k = np.arange(rel_len, dtype=np.float64)
		env[gate:gate + rel_len] = start_lvl * np.exp(-5.0 * k / nr)
	return env


# ---------------------------------------------------------------------------
# YM2612 FM + SN76489 PSG + DAC Drum Voices
# ---------------------------------------------------------------------------

def fm_slap_bass(freq: float, dur_s: float, vel: float = 1.0, bright: float = 1.0) -> np.ndarray:
	"""Iconic Sega Genesis YM2612 metallic slap / synth bass."""
	rel = 0.055
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	# Operator 2 (modulator @ 2x) with snappy slap decay + subtle feedback harmonic
	mod_idx = (0.7 + 4.4 * bright * np.exp(-t / 0.048))
	phase_m = 2.0 * np.pi * (freq * 2.0) * t
	mod = np.sin(phase_m + 0.55 * np.sin(phase_m))

	# Operator 3 (brightness bite @ 3x) very short transient
	mod3 = 1.4 * bright * np.exp(-t / 0.018) * np.sin(2.0 * np.pi * (freq * 3.0) * t)

	# Carrier @ 1x + slight sub-weight
	carrier = np.sin(2.0 * np.pi * freq * t + mod_idx * mod + mod3)
	sub = 0.35 * np.sin(2.0 * np.pi * freq * t)

	env = adsr_env(n, dur_n, 0.002, 0.09, 0.62, rel)
	out = (carrier * 0.85 + sub) * env * vel
	return np.tanh(out * 1.25) * 0.85


def fm_brass_lead(freq: float, dur_s: float, vel: float = 1.0, vib_depth: float = 0.007) -> np.ndarray:
	"""Bright 16-bit Sega FM brass / synth lead (Sonic / OutRun vibe)."""
	rel = 0.09
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	# Delayed vibrato like Genesis tracker leads
	vib_ramp = np.clip((t - 0.08) / 0.14, 0.0, 1.0)
	vib = vib_depth * vib_ramp * np.sin(2.0 * np.pi * 5.6 * t)
	inst_f = freq * (1.0 + vib)
	ph1 = 2.0 * np.pi * np.cumsum(inst_f) / SR
	ph2 = 2.0 * np.pi * np.cumsum(inst_f * 1.0045) / SR

	mod_env = 1.35 + 2.6 * (1.0 - np.exp(-t / 0.025)) * np.exp(-t / 0.28)
	v1 = np.sin(ph1 + mod_env * np.sin(ph1 * 1.0 + 0.45 * np.sin(ph1 * 2.0)))
	v2 = np.sin(ph2 + (mod_env * 0.85) * np.sin(ph2 * 2.0))

	env = adsr_env(n, dur_n, 0.008, 0.12, 0.72, rel)
	return (0.58 * v1 + 0.42 * v2) * env * vel


def fm_rock_lead(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Aggressive high-index Sega FM rock/guitar lead (Thunder Force IV / Contra Hard Corps)."""
	rel = 0.08
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	vib_ramp = np.clip((t - 0.06) / 0.10, 0.0, 1.0)
	inst_f = freq * (1.0 + 0.011 * vib_ramp * np.sin(2.0 * np.pi * 6.5 * t))
	ph = 2.0 * np.pi * np.cumsum(inst_f) / SR
	ph_det = 2.0 * np.pi * np.cumsum(inst_f * 1.006) / SR

	m_env = 2.4 + 3.2 * np.exp(-t / 0.09)
	m = np.sin(ph * 2.0 + 0.8 * np.sin(ph * 3.0))
	raw = np.sin(ph + m_env * m) + 0.55 * np.sin(ph_det + 1.8 * np.sin(ph_det * 1.0))
	dist = np.tanh(raw * 1.9) * 0.78

	env = adsr_env(n, dur_n, 0.004, 0.09, 0.78, rel)
	return dist * env * vel


def fm_harpsichord(freq: float, dur_s: float, vel: float = 1.0) -> np.ndarray:
	"""Crisp metallic YM2612 baroque harpsichord (Castlevania: Bloodlines style)."""
	rel = 0.11
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	ph = 2.0 * np.pi * freq * t
	mod_env = 0.9 + 3.8 * np.exp(-t / 0.065)
	sig = np.sin(ph + mod_env * np.sin(ph * 3.0 + 0.5 * np.sin(ph * 4.0)))
	sig += 0.32 * np.sin(ph * 2.0 + 1.5 * np.exp(-t / 0.04) * np.sin(ph * 5.0))

	env = adsr_env(n, dur_n, 0.0015, 0.14, 0.30, rel)
	return sig * env * vel * 0.75


def fm_organ_chord(notes, dur_s: float, vel: float = 1.0, gothic: bool = False) -> np.ndarray:
	"""Sega FM poly brass / gothic pipe-organ chord stab."""
	rel = 0.12
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	mix = np.zeros(n, dtype=np.float64)
	mod_env = (1.6 + 1.8 * np.exp(-t / 0.08)) if gothic else (1.1 + 1.4 * np.exp(-t / 0.12))
	for midi in notes:
		f = midi_hz(midi)
		ph = 2.0 * np.pi * f * t
		if gothic:
			# Pipe organ / gothic brass: 1x + 2x + 4x partials via FM
			v = np.sin(ph + mod_env * np.sin(ph * 2.0)) + 0.35 * np.sin(ph * 2.0 + 0.7 * np.sin(ph * 4.0))
		else:
			# Warm Sega synth brass / e-piano poly
			v = np.sin(ph + mod_env * np.sin(ph * 2.0)) + 0.25 * np.sin(ph * 1.003 + 0.8 * np.sin(ph * 3.0))
		mix += v
	mix /= max(1, len(notes))
	env = adsr_env(n, dur_n, 0.008, 0.15, 0.58, rel)
	return mix * env * vel


def psg_square(freq: float, dur_s: float, vel: float = 1.0, duty: float = 0.25) -> np.ndarray:
	"""SN76489-style crisp PSG pulse/square wave for fast Sega arpeggios and sparkles."""
	rel = 0.025
	n = int((dur_s + rel) * SR)
	t = np.arange(n, dtype=np.float64) / SR
	dur_n = int(dur_s * SR)

	frac = (freq * t) % 1.0
	wave_sq = np.where(frac < duty, 1.0, -1.0)
	# Soft anti-harshness 1-pole lowpass so high PSG notes shine without ear fatigue
	alpha = 0.42
	out = np.empty_like(wave_sq)
	y = 0.0
	for i in range(n):
		y += alpha * (wave_sq[i] - y)
		out[i] = y
	env = adsr_env(n, dur_n, 0.001, 0.055, 0.45, rel)
	return out * env * vel


def quantize_dac(sig: np.ndarray, hold: int = 3, bits: int = 8) -> np.ndarray:
	"""Authentic Sega Mega Drive 11 kHz / 8-bit DAC grit on drum samples."""
	# Sample-and-hold decimation
	if hold > 1:
		dec = sig[::hold]
		sig = np.repeat(dec, hold)[:len(sig)]
	levels = float(1 << (bits - 1))
	return np.round(np.clip(sig, -1.0, 1.0) * levels) / levels


def make_drum_kit(rng: np.random.Generator, heavy: bool = False):
	"""Pre-bake punchy Sega DAC + PSG drum samples."""
	# 1. Kick: steep pitch sweep + click transient + DAC crunch
	n_k = int(0.18 * SR)
	t = np.arange(n_k, dtype=np.float64) / SR
	f_k = (52.0 if heavy else 58.0) + 175.0 * np.exp(-t / 0.022)
	ph_k = 2.0 * np.pi * np.cumsum(f_k) / SR
	click = np.exp(-t / 0.004) * rng.uniform(-1.0, 1.0, n_k) * 0.45
	kick = np.tanh((np.sin(ph_k) * np.exp(-t / (0.095 if heavy else 0.075)) + click) * 1.8) * 0.95
	kick = quantize_dac(kick, hold=2, bits=9)

	# 2. Snare: pitched FM body + snappy Genesis DAC noise burst
	n_s = int(0.17 * SR)
	t = np.arange(n_s, dtype=np.float64) / SR
	f_s = 190.0 + 120.0 * np.exp(-t / 0.014)
	body = np.sin(2.0 * np.pi * np.cumsum(f_s) / SR) * np.exp(-t / 0.042)
	noise = rng.uniform(-1.0, 1.0, n_s)
	# Bandpass-ish crispness: high-pass difference
	hp = np.diff(noise, prepend=0.0)
	snare = (0.58 * body + 0.72 * hp * np.exp(-t / (0.068 if heavy else 0.055)))
	snare = quantize_dac(np.tanh(snare * 1.5), hold=3, bits=8)

	# 3. Closed hi-hat (PSG white noise crisp)
	n_ch = int(0.045 * SR)
	t = np.arange(n_ch, dtype=np.float64) / SR
	nh = np.diff(rng.uniform(-1.0, 1.0, n_ch), prepend=0.0)
	ch = quantize_dac(nh * np.exp(-t / 0.013) * 0.65, hold=2, bits=7)

	# 4. Open hi-hat / crash accent
	n_oh = int(0.20 * SR)
	t = np.arange(n_oh, dtype=np.float64) / SR
	no = np.diff(rng.uniform(-1.0, 1.0, n_oh), prepend=0.0)
	oh = quantize_dac(no * np.exp(-t / 0.072) * 0.60, hold=2, bits=7)

	# 5. Crash cymbal (start of 8-bar sections)
	n_cr = int(0.55 * SR)
	t = np.arange(n_cr, dtype=np.float64) / SR
	nc = np.diff(rng.uniform(-1.0, 1.0, n_cr), prepend=0.0)
	metal = (np.sin(2.0 * np.pi * 3140.0 * t) + np.sin(2.0 * np.pi * 4720.0 * t)) * 0.15
	crash = quantize_dac((nc * 0.75 + metal) * np.exp(-t / 0.22) * 0.55, hold=2, bits=8)

	# 6. FM Tom-toms (high, mid, low) for classic Genesis fills
	toms = []
	for base_f in (210.0, 155.0, 108.0):
		n_tm = int(0.16 * SR)
		t = np.arange(n_tm, dtype=np.float64) / SR
		ft = base_f + base_f * 0.85 * np.exp(-t / 0.028)
		ph = 2.0 * np.pi * np.cumsum(ft) / SR
		tm = np.sin(ph + 1.1 * np.exp(-t / 0.03) * np.sin(ph * 1.5)) * np.exp(-t / 0.075)
		toms.append(quantize_dac(np.tanh(tm * 1.3), hold=2, bits=8))

	return {
		"K": kick,
		"S": snare,
		"H": ch,
		"O": oh,
		"C": crash,
		"T1": toms[0],
		"T2": toms[1],
		"T3": toms[2],
	}


def render_melody(buf: np.ndarray, events, step_samples: int, voice_fn, gain: float = 1.0):
	"""events: list of (step_idx, midi_note, len_steps, vel)."""
	step_s = step_samples / SR
	for step, note, length, vel in events:
		if note is None or note <= 0:
			continue
		sig = voice_fn(midi_hz(note), max(0.02, length * step_s * 0.92), vel)
		add_wrapped(buf, int(round(step * step_samples)), sig, gain)


def master_track(buf: np.ndarray, target_rms: float = 0.22) -> np.ndarray:
	"""Normalize to consistent loudness, gentle Genesis warmth, zero clipping, exact loop continuity."""
	# Remove DC offset
	buf = buf - np.mean(buf)
	# Subtle Sega stereo-chorus-free slap warmth + gentle glue compression
	rms = float(np.sqrt(np.mean(buf * buf)) + 1e-9)
	buf = buf * (target_rms / rms)
	# Soft limiter so peaks never harshly clip
	buf = np.tanh(buf * 0.92) / math.tanh(0.92)
	peak = float(np.max(np.abs(buf)) + 1e-9)
	if peak > 0.94:
		buf = buf * (0.94 / peak)
	# Tiny 2 ms circular cross-smooth at seam just in case of residual sample jump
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
		wf.setnchannels(1)
		wf.setsampwidth(2)
		wf.setframerate(SR)
		wf.writeframes(samples.tobytes())


# ---------------------------------------------------------------------------
# Track 1: Lake Map Music (Normal) — Upbeat 16-bit Sega Adventure (128 BPM, D Major)
# ---------------------------------------------------------------------------

def compose_lake_normal() -> np.ndarray:
	rng = np.random.default_rng(19910623)  # Sonic 1 release date seed!
	bpm = 128.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))  # 16th note
	bars = 32
	total_steps = bars * 16
	buf = np.zeros(total_steps * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=False)

	# Chord progression (1 bar = 16 steps each, 32 bars total)
	# A (0-7): D - A - Bm - G | D - A - G - A
	# A'(8-15): D - A - Bm - G | Em - A - D - A7
	# B (16-23): Bm - G - D - A | Bm - G - Em - A7
	# C (24-31): G - A - F#m - Bm | Em - G - A - A7
	chords = [
		# A
		(50, [62, 66, 69]), (45, [61, 64, 69]), (47, [62, 66, 71]), (43, [62, 67, 71]),
		(50, [62, 66, 69]), (45, [61, 64, 69]), (43, [62, 67, 71]), (45, [61, 64, 69]),
		# A'
		(50, [62, 66, 69]), (45, [61, 64, 69]), (47, [62, 66, 71]), (43, [62, 67, 71]),
		(40, [64, 67, 71]), (45, [61, 64, 69]), (50, [62, 66, 69]), (45, [61, 64, 67]),
		# B (Soaring Chorus)
		(47, [62, 66, 71]), (43, [62, 67, 71]), (50, [62, 66, 69]), (45, [61, 64, 69]),
		(47, [62, 66, 71]), (43, [62, 67, 71]), (40, [64, 67, 71]), (45, [61, 64, 67]),
		# C (Sunny Bridge / OutRun Lift)
		(43, [62, 67, 71]), (45, [61, 64, 69]), (42, [61, 66, 69]), (47, [62, 66, 71]),
		(40, [64, 67, 71]), (43, [62, 67, 71]), (45, [61, 64, 69]), (45, [61, 64, 67]),
	]

	# 1. Bouncy Sega FM Slap Bass
	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		oct_up = root + 12
		fifth = root + 7
		if b < 16:
			# Classic bouncy Sonic slap groove
			pat = [(0, root, 2, 1.0), (3, root, 1, 0.8), (4, oct_up, 2, 0.95),
			       (6, root, 2, 0.85), (8, fifth, 2, 0.9), (10, root, 2, 0.85),
			       (12, oct_up, 2, 1.0), (14, fifth, 2, 0.9)]
		elif b < 24:
			# Driving chorus octave bounce
			pat = [(0, root, 2, 1.0), (2, oct_up, 2, 0.9), (4, root, 2, 0.95),
			       (6, oct_up, 2, 0.9), (8, root, 2, 1.0), (10, fifth, 2, 0.9),
			       (12, oct_up, 2, 1.0), (14, oct_up - 2, 2, 0.85)]
		else:
			# Syncopated bridge groove
			pat = [(0, root, 3, 1.0), (3, oct_up, 1, 0.85), (4, root, 2, 0.9),
			       (6, fifth, 2, 0.9), (8, oct_up, 2, 1.0), (10, fifth, 2, 0.85),
			       (12, root, 2, 0.95), (14, root + 2, 2, 0.9)]
		for off, note, ln, vel in pat:
			bass_events.append((s + off, note, ln, vel))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_slap_bass(f, d, v, bright=1.0), gain=0.40)

	# 2. Catchy FM Brass Lead Melody
	# D major scale: D=62 E=64 F#=66 G=67 A=69 B=71 C#=73 D5=74 E5=76 F#5=78 G5=79 A5=81
	mel_A1 = [
		# Bar 0 (D)
		(0, 74, 3, 1.0), (3, 76, 1, 0.9), (4, 78, 3, 1.0), (7, 74, 1, 0.85), (8, 81, 4, 1.0), (12, 78, 2, 0.95), (14, 76, 2, 0.9),
		# Bar 1 (A)
		(16, 73, 3, 1.0), (19, 74, 1, 0.9), (20, 76, 4, 1.0), (24, 69, 4, 0.95), (28, 73, 2, 0.9), (30, 76, 2, 0.95),
		# Bar 2 (Bm)
		(32, 74, 3, 1.0), (35, 71, 1, 0.85), (36, 74, 2, 0.95), (38, 78, 2, 1.0), (40, 76, 3, 0.95), (43, 74, 1, 0.85), (44, 71, 4, 0.95),
		# Bar 3 (G)
		(48, 71, 2, 0.95), (50, 74, 2, 0.95), (52, 79, 4, 1.0), (56, 78, 2, 0.95), (58, 76, 2, 0.9), (60, 74, 4, 0.95),
		# Bar 4 (D)
		(64, 74, 3, 1.0), (67, 76, 1, 0.9), (68, 78, 3, 1.0), (71, 81, 1, 0.95), (72, 86, 4, 1.0), (76, 83, 2, 0.95), (78, 81, 2, 0.95),
		# Bar 5 (A)
		(80, 76, 3, 1.0), (83, 78, 1, 0.9), (84, 81, 4, 1.0), (88, 76, 4, 0.95), (92, 73, 4, 0.9),
		# Bar 6 (G)
		(96, 79, 3, 1.0), (99, 78, 1, 0.9), (100, 76, 2, 0.95), (102, 74, 2, 0.95), (104, 71, 4, 0.95), (108, 74, 4, 0.95),
		# Bar 7 (A)
		(112, 76, 6, 1.0), (118, 78, 2, 0.95), (120, 76, 2, 0.9), (122, 73, 2, 0.9), (124, 69, 4, 0.9),
	]
	# Section A' (bars 8-15): brighter variation resolving cleanly on D
	mel_A2 = [
		(128, 74, 3, 1.0), (131, 76, 1, 0.9), (132, 78, 3, 1.0), (135, 74, 1, 0.85), (136, 81, 4, 1.0), (140, 83, 2, 1.0), (142, 81, 2, 0.95),
		(144, 76, 3, 1.0), (147, 78, 1, 0.9), (148, 81, 4, 1.0), (152, 76, 2, 0.95), (154, 73, 2, 0.9), (156, 76, 4, 0.95),
		(160, 78, 3, 1.0), (163, 76, 1, 0.9), (164, 74, 2, 0.95), (166, 71, 2, 0.9), (168, 74, 4, 0.95), (172, 78, 4, 1.0),
		(176, 79, 3, 1.0), (179, 81, 1, 0.95), (180, 83, 4, 1.0), (184, 79, 2, 0.95), (186, 78, 2, 0.9), (188, 74, 4, 0.95),
		(192, 76, 3, 1.0), (195, 74, 1, 0.9), (196, 71, 4, 0.95), (200, 76, 4, 1.0), (204, 79, 4, 1.0),
		(208, 81, 3, 1.0), (211, 79, 1, 0.9), (212, 76, 4, 0.95), (216, 73, 4, 0.95), (220, 76, 4, 0.95),
		(224, 74, 6, 1.0), (230, 78, 2, 0.95), (232, 81, 4, 1.0), (236, 78, 4, 0.95),
		(240, 76, 4, 0.95), (244, 74, 2, 0.9), (246, 73, 2, 0.9), (248, 76, 4, 1.0), (252, 73, 4, 0.9),
	]
	# Section B (bars 16-23): Heroic Chorus
	mel_B = [
		(256, 83, 4, 1.0), (260, 81, 2, 0.95), (262, 78, 2, 0.95), (264, 74, 4, 1.0), (268, 78, 4, 0.95),
		(272, 79, 4, 1.0), (276, 78, 2, 0.95), (278, 74, 2, 0.9), (280, 71, 4, 0.95), (284, 74, 4, 0.95),
		(288, 81, 4, 1.0), (292, 78, 2, 0.95), (294, 74, 2, 0.95), (296, 78, 4, 1.0), (300, 81, 4, 1.0),
		(304, 76, 6, 1.0), (310, 78, 2, 0.95), (312, 81, 4, 1.0), (316, 76, 4, 0.9),
		(320, 83, 4, 1.0), (324, 86, 4, 1.0), (328, 83, 2, 0.95), (330, 81, 2, 0.95), (332, 78, 4, 1.0),
		(336, 79, 4, 1.0), (340, 83, 4, 1.0), (344, 81, 2, 0.95), (346, 79, 2, 0.95), (348, 74, 4, 0.95),
		(352, 76, 3, 1.0), (355, 79, 1, 0.95), (356, 83, 4, 1.0), (360, 79, 4, 0.95), (364, 76, 4, 0.95),
		(368, 81, 6, 1.0), (374, 79, 2, 0.95), (376, 76, 4, 0.95), (380, 73, 4, 0.95),
	]
	# Section C (bars 24-31): Playful OutRun Bridge -> Turnaround
	mel_C = [
		(384, 79, 2, 1.0), (386, 78, 2, 0.95), (388, 74, 2, 0.95), (390, 79, 2, 1.0), (392, 78, 4, 0.95), (396, 74, 4, 0.9),
		(400, 81, 2, 1.0), (402, 78, 2, 0.95), (404, 76, 2, 0.95), (406, 81, 2, 1.0), (408, 76, 4, 0.95), (412, 73, 4, 0.9),
		(416, 78, 2, 1.0), (418, 76, 2, 0.95), (420, 73, 2, 0.95), (422, 78, 2, 1.0), (424, 81, 4, 1.0), (428, 78, 4, 0.95),
		(432, 74, 3, 1.0), (435, 76, 1, 0.9), (436, 78, 2, 0.95), (438, 81, 2, 1.0), (440, 83, 6, 1.0), (446, 81, 2, 0.95),
		(448, 79, 3, 1.0), (451, 76, 1, 0.9), (452, 74, 4, 0.95), (456, 76, 4, 0.95), (460, 79, 4, 1.0),
		(464, 83, 3, 1.0), (467, 81, 1, 0.95), (468, 79, 4, 0.95), (472, 78, 4, 0.95), (476, 74, 4, 0.95),
		(480, 76, 4, 1.0), (484, 78, 4, 1.0), (488, 81, 4, 1.0), (492, 76, 4, 0.95),
		(496, 73, 2, 0.95), (498, 76, 2, 0.95), (500, 79, 2, 1.0), (502, 81, 2, 1.0), (504, 76, 4, 0.95), (508, 73, 4, 0.9),
	]
	render_melody(buf, mel_A1 + mel_A2 + mel_B + mel_C, step_samples, fm_brass_lead, gain=0.33)

	# 3. FM Synth Chords + PSG Sparkling Arpeggios
	step_s = step_samples / SR
	arp_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		# Syncopated FM chord stabs
		for off, ln, vel in [(0, 3, 0.8), (6, 2, 0.65), (10, 3, 0.75)]:
			sig = fm_organ_chord(triad, ln * step_s * 0.9, vel, gothic=False)
			add_wrapped(buf, (s + off) * step_samples, sig, 0.16)
		# Crisp PSG square arpeggio (stronger in A', B, C)
		arp_vel = 0.45 if b < 8 else 0.72
		arp_notes = [triad[0] + 12, triad[1] + 12, triad[2] + 12, triad[1] + 12]
		for st in range(0, 16, 2):
			arp_events.append((s + st, arp_notes[(st // 2) % 4], 1, arp_vel))
	render_melody(buf, arp_events, step_samples, lambda f, d, v: psg_square(f, d, v, duty=0.25), gain=0.14)

	# 4. Crisp Sega Groove Drums + Fills every 8 bars
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.36)
		if b % 8 == 7:
			# Classic Genesis tom-tom fill!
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
# Track 2: Lake Map Intense (<30% HP) — Urgent 16-bit Danger Drive (158 BPM, D Minor)
# ---------------------------------------------------------------------------

def compose_lake_intense() -> np.ndarray:
	rng = np.random.default_rng(19921121)  # Sonic 2 seed
	bpm = 158.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32
	total_steps = bars * 16
	buf = np.zeros(total_steps * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=True)

	# Urgent minor / phrygian progression (32 bars)
	# A (0-7): Dm - Dm - Bb - C | Dm - F - Gm - A7
	# A'(8-15): Dm - C - Bb - A7 | Gm - Bb - C - A7
	# B (16-23): Bb - C - Dm - Dm | Bb - C - Eb - A7 (Phrygian tension!)
	# C (24-31): Dm - Eb - Dm - A7 | Gm - A7 - Bb - A7
	chords = [
		(50, [62, 65, 69]), (50, [62, 65, 69]), (46, [62, 65, 70]), (48, [64, 67, 72]),
		(50, [62, 65, 69]), (41, [65, 69, 72]), (43, [62, 67, 70]), (45, [61, 64, 69]),
		(50, [62, 65, 69]), (48, [64, 67, 72]), (46, [62, 65, 70]), (45, [61, 64, 69]),
		(43, [62, 67, 70]), (46, [62, 65, 70]), (48, [64, 67, 72]), (45, [61, 64, 69]),
		(46, [62, 65, 70]), (48, [64, 67, 72]), (50, [62, 65, 69]), (50, [62, 65, 69]),
		(46, [62, 65, 70]), (48, [64, 67, 72]), (51, [63, 67, 70]), (45, [61, 64, 69]),
		(50, [62, 65, 69]), (51, [63, 67, 70]), (50, [62, 65, 69]), (45, [61, 64, 69]),
		(43, [62, 67, 70]), (45, [61, 64, 69]), (46, [62, 65, 70]), (45, [61, 64, 69]),
	]

	# 1. Relentless 16th-note driving FM bass (octaves + pumping roots)
	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		for st in range(0, 16, 2):
			note = root + (12 if st in (2, 6, 10, 14) else 0)
			if st == 14 and b % 4 == 3:
				note = root + 7
			vel = 1.0 if st % 4 == 0 else 0.82
			bass_events.append((s + st, note, 1.7, vel))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_slap_bass(f, d, v, bright=1.35), gain=0.40)

	# 2. Urgent Screaming Sega FM Rock Lead (Lake motif turned minor + frantic danger riffs)
	# D minor: D=62 E=64 F=65 G=67 A=69 Bb=70 C=72 C#=73 D5=74 Eb5=75 E5=76 F5=77 G5=79 A5=81 Bb5=82
	mel = [
		# A (bars 0-7): urgent staccato boss motif
		(0, 74, 2, 1.0), (2, 74, 1, 0.9), (4, 77, 2, 1.0), (6, 76, 2, 0.95), (8, 81, 4, 1.0), (12, 77, 2, 0.95), (14, 76, 2, 0.9),
		(16, 74, 2, 1.0), (18, 77, 2, 0.95), (20, 79, 2, 1.0), (22, 77, 2, 0.95), (24, 76, 4, 1.0), (28, 74, 2, 0.95), (30, 72, 2, 0.9),
		(32, 70, 2, 1.0), (34, 74, 2, 0.95), (36, 77, 4, 1.0), (40, 74, 2, 0.95), (42, 70, 2, 0.9), (44, 74, 4, 0.95),
		(48, 72, 2, 1.0), (50, 76, 2, 0.95), (52, 79, 4, 1.0), (56, 76, 2, 0.95), (58, 74, 2, 0.9), (60, 72, 4, 0.95),
		(64, 74, 2, 1.0), (66, 77, 2, 1.0), (68, 81, 4, 1.0), (72, 82, 2, 1.0), (74, 81, 2, 0.95), (76, 79, 2, 0.95), (78, 77, 2, 0.95),
		(80, 81, 4, 1.0), (84, 77, 2, 0.95), (86, 74, 2, 0.9), (88, 77, 4, 1.0), (92, 81, 4, 1.0),
		(96, 79, 2, 1.0), (98, 77, 2, 0.95), (100, 74, 2, 0.95), (102, 79, 2, 1.0), (104, 82, 4, 1.0), (108, 79, 4, 0.95),
		(112, 81, 2, 1.0), (114, 79, 2, 0.95), (116, 76, 2, 0.95), (118, 73, 2, 0.95), (120, 76, 4, 1.0), (124, 81, 4, 1.0),

		# A' (bars 8-15): higher octave intense drive
		(128, 86, 2, 1.0), (130, 86, 1, 0.9), (132, 81, 2, 1.0), (134, 82, 2, 0.95), (136, 86, 4, 1.0), (140, 84, 2, 0.95), (142, 81, 2, 0.95),
		(144, 84, 2, 1.0), (146, 81, 2, 0.95), (148, 79, 4, 1.0), (152, 84, 4, 1.0), (156, 79, 4, 0.95),
		(160, 82, 2, 1.0), (162, 81, 2, 0.95), (164, 77, 4, 1.0), (168, 82, 4, 1.0), (172, 77, 4, 0.95),
		(176, 81, 2, 1.0), (178, 79, 2, 0.95), (180, 76, 2, 0.95), (182, 73, 2, 0.95), (184, 76, 4, 1.0), (188, 73, 4, 0.95),
		(192, 79, 2, 1.0), (194, 77, 2, 0.95), (196, 74, 2, 0.95), (198, 77, 2, 0.95), (200, 79, 4, 1.0), (204, 82, 4, 1.0),
		(208, 82, 2, 1.0), (210, 81, 2, 0.95), (212, 77, 4, 1.0), (216, 82, 4, 1.0), (220, 86, 4, 1.0),
		(224, 84, 2, 1.0), (226, 82, 2, 0.95), (228, 79, 4, 1.0), (232, 84, 4, 1.0), (236, 79, 4, 0.95),
		(240, 81, 2, 1.0), (242, 82, 2, 0.95), (244, 81, 2, 1.0), (246, 79, 2, 0.95), (248, 76, 4, 1.0), (252, 73, 4, 1.0),

		# B (bars 16-23): Panic / Phrygian climax
		(256, 82, 4, 1.0), (260, 81, 2, 0.95), (262, 77, 2, 0.95), (264, 74, 4, 1.0), (268, 77, 4, 1.0),
		(272, 84, 4, 1.0), (276, 82, 2, 0.95), (278, 79, 2, 0.95), (280, 76, 4, 1.0), (284, 79, 4, 1.0),
		(288, 86, 6, 1.0), (294, 84, 2, 0.95), (296, 81, 4, 1.0), (300, 77, 4, 0.95),
		(304, 74, 2, 1.0), (306, 77, 2, 0.95), (308, 81, 2, 1.0), (310, 86, 2, 1.0), (312, 81, 4, 1.0), (316, 77, 4, 0.95),
		(320, 82, 4, 1.0), (324, 86, 4, 1.0), (328, 82, 4, 1.0), (332, 77, 4, 0.95),
		(336, 84, 4, 1.0), (340, 88, 4, 1.0), (344, 84, 4, 1.0), (348, 79, 4, 0.95),
		(352, 87, 4, 1.0), (356, 86, 2, 0.95), (358, 82, 2, 0.95), (360, 79, 4, 1.0), (364, 82, 4, 1.0),
		(368, 85, 4, 1.0), (372, 81, 2, 0.95), (374, 79, 2, 0.95), (376, 76, 4, 1.0), (380, 73, 4, 1.0),

		# C (bars 24-31): Alarm chase riff + chromatic climb turnaround
		(384, 74, 2, 1.0), (386, 75, 2, 1.0), (388, 74, 2, 1.0), (390, 77, 2, 1.0), (392, 74, 2, 1.0), (394, 79, 2, 1.0), (396, 77, 4, 1.0),
		(400, 75, 2, 1.0), (402, 79, 2, 1.0), (404, 82, 4, 1.0), (408, 79, 2, 0.95), (410, 75, 2, 0.95), (412, 79, 4, 1.0),
		(416, 74, 2, 1.0), (418, 77, 2, 1.0), (420, 81, 4, 1.0), (424, 86, 4, 1.0), (428, 81, 4, 1.0),
		(432, 85, 2, 1.0), (434, 81, 2, 1.0), (436, 79, 2, 0.95), (438, 76, 2, 0.95), (440, 73, 4, 1.0), (444, 76, 4, 1.0),
		(448, 79, 2, 1.0), (450, 82, 2, 1.0), (452, 86, 4, 1.0), (456, 82, 4, 1.0), (460, 79, 4, 0.95),
		(464, 81, 2, 1.0), (466, 85, 2, 1.0), (468, 88, 4, 1.0), (472, 85, 4, 1.0), (476, 81, 4, 0.95),
		(480, 82, 2, 1.0), (482, 81, 2, 1.0), (484, 79, 2, 1.0), (486, 82, 2, 1.0), (488, 81, 2, 1.0), (490, 79, 2, 1.0), (492, 77, 4, 1.0),
		(496, 76, 2, 1.0), (498, 77, 2, 1.0), (500, 79, 2, 1.0), (502, 81, 2, 1.0), (504, 82, 2, 1.0), (506, 84, 2, 1.0), (508, 85, 4, 1.0),
	]
	render_melody(buf, mel, step_samples, fm_rock_lead, gain=0.32)

	# 3. Frantic 16th-note PSG danger arpeggios + aggressive FM power stabs
	step_s = step_samples / SR
	arp_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		# Hard rhythmic stabs on beats 1 and 3.5
		for off, ln, vel in [(0, 2, 0.9), (6, 2, 0.8), (12, 2, 0.85)]:
			sig = fm_organ_chord(triad, ln * step_s * 0.85, vel, gothic=True)
			add_wrapped(buf, (s + off) * step_samples, sig, 0.14)
		# Rapid 16th-note PSG square arpeggio (classic Genesis boss pulse!)
		seq = [triad[0] + 12, triad[2] + 12, triad[1] + 12, triad[0] + 24]
		for st in range(16):
			arp_events.append((s + st, seq[st % 4], 0.85, 0.65 if st % 4 == 0 else 0.48))
	render_melody(buf, arp_events, step_samples, lambda f, d, v: psg_square(f, d, v, duty=0.5), gain=0.13)

	# 4. High-speed double-kick & frantic snare drums
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.40)
		if b % 8 == 7:
			# Blistering 16th snare/tom rush
			for st, name, g in [(0, "K", 0.55), (2, "K", 0.48), (4, "S", 0.52), (6, "K", 0.48),
			                    (8, "T1", 0.48), (9, "T1", 0.42), (10, "T2", 0.48), (11, "T2", 0.44),
			                    (12, "T3", 0.50), (13, "S", 0.48), (14, "S", 0.52), (15, "S", 0.56)]:
				add_wrapped(buf, (s + st) * step_samples, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 2, 6, 8, 10) or (st == 14 and b % 2 == 1):
				add_wrapped(buf, pos, kit["K"], 0.52 if st in (0, 8) else 0.44)
			if st in (4, 12):
				add_wrapped(buf, pos, kit["S"], 0.52)
			if st % 2 == 1:
				add_wrapped(buf, pos, kit["H"], 0.24)
			elif st in (0, 8):
				add_wrapped(buf, pos, kit["O"], 0.20)

	return master_track(buf, target_rms=0.24)


# ---------------------------------------------------------------------------
# Track 3: Defend Castle (Normal) — Heroic Gothic 16-bit Fortress (136 BPM, E Minor)
# ---------------------------------------------------------------------------

def compose_castle_normal() -> np.ndarray:
	rng = np.random.default_rng(19940317)  # Castlevania Bloodlines release date seed!
	bpm = 136.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32
	total_steps = bars * 16
	buf = np.zeros(total_steps * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=True)

	# Gothic heroic progression (E harmonic minor):
	# A (0-7): Em - C - D - B7 | Em - G - Am - B7
	# A'(8-15): Em - C - D - Em | C - Am - B7 - B7
	# B (16-23): G - D - Em - Bm | C - G - Am - B7 (Noble Castle Battlements!)
	# C (24-31): C - D - Em - G | Am - C - B7 - B7 (Baroque Harpsichord Duel!)
	chords = [
		# A
		(40, [64, 67, 71]), (48, [60, 64, 67]), (50, [62, 66, 69]), (47, [63, 66, 71]),
		(40, [64, 67, 71]), (43, [62, 67, 71]), (45, [60, 64, 69]), (47, [63, 66, 71]),
		# A'
		(40, [64, 67, 71]), (48, [60, 64, 67]), (50, [62, 66, 69]), (40, [64, 67, 71]),
		(48, [60, 64, 67]), (45, [60, 64, 69]), (47, [63, 66, 71]), (47, [63, 66, 69]),
		# B
		(43, [62, 67, 71]), (50, [62, 66, 69]), (40, [64, 67, 71]), (47, [62, 66, 71]),
		(48, [60, 64, 67]), (43, [62, 67, 71]), (45, [60, 64, 69]), (47, [63, 66, 71]),
		# C
		(48, [60, 64, 67]), (50, [62, 66, 69]), (40, [64, 67, 71]), (43, [62, 67, 71]),
		(45, [60, 64, 69]), (48, [60, 64, 67]), (47, [63, 66, 71]), (47, [63, 66, 69]),
	]

	# 1. Galloping Martial FM Bass
	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		r = root if root >= 40 else root + 12
		# Classic 16-bit castle gallop: dum-da-dum dum-da-dum
		for off, note, ln, vel in [
			(0, r, 2, 1.0), (2, r, 1, 0.8), (3, r + 12, 1, 0.85),
			(4, r, 2, 0.95), (6, r + 7, 2, 0.9),
			(8, r, 2, 1.0), (10, r, 1, 0.8), (11, r + 12, 1, 0.85),
			(12, r + 7, 2, 0.95), (14, r + 12, 2, 0.9),
		]:
			bass_events.append((s + off, note, ln, vel))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_slap_bass(f, d, v, bright=0.95), gain=0.38)

	# 2. Soaring Heroic Gothic Lead (E harmonic minor: E=64 F#=66 G=67 A=69 B=71 C=72 D=74 D#=75 E5=76 F#5=78 G5=79 A5=81 B5=83)
	mel = [
		# A (bars 0-7)
		(0, 76, 4, 1.0), (4, 79, 2, 0.95), (6, 78, 2, 0.95), (8, 76, 2, 0.95), (10, 71, 2, 0.9), (12, 76, 4, 1.0),
		(16, 79, 4, 1.0), (20, 76, 2, 0.95), (22, 72, 2, 0.9), (24, 76, 4, 0.95), (28, 79, 4, 1.0),
		(32, 78, 4, 1.0), (36, 81, 2, 1.0), (38, 79, 2, 0.95), (40, 78, 4, 0.95), (44, 74, 4, 0.95),
		(48, 75, 4, 1.0), (52, 78, 4, 1.0), (56, 83, 4, 1.0), (60, 75, 4, 0.95),
		(64, 76, 3, 1.0), (67, 78, 1, 0.9), (68, 79, 4, 1.0), (72, 83, 4, 1.0), (76, 79, 2, 0.95), (78, 76, 2, 0.95),
		(80, 79, 3, 1.0), (83, 81, 1, 0.95), (84, 83, 4, 1.0), (88, 79, 4, 0.95), (92, 74, 4, 0.95),
		(96, 81, 4, 1.0), (100, 79, 2, 0.95), (102, 76, 2, 0.95), (104, 72, 4, 0.95), (108, 76, 4, 0.95),
		(112, 78, 4, 1.0), (116, 75, 4, 1.0), (120, 71, 4, 0.95), (124, 75, 4, 0.95),

		# A' (bars 8-15)
		(128, 76, 3, 1.0), (131, 78, 1, 0.9), (132, 79, 2, 0.95), (134, 83, 2, 1.0), (136, 88, 4, 1.0), (140, 86, 2, 0.95), (142, 83, 2, 0.95),
		(144, 84, 4, 1.0), (148, 83, 2, 0.95), (150, 79, 2, 0.95), (152, 76, 4, 0.95), (156, 79, 4, 0.95),
		(160, 81, 4, 1.0), (164, 78, 2, 0.95), (166, 74, 2, 0.9), (168, 78, 4, 0.95), (172, 81, 4, 1.0),
		(176, 83, 6, 1.0), (182, 79, 2, 0.95), (184, 76, 4, 0.95), (188, 79, 4, 0.95),
		(192, 84, 4, 1.0), (196, 79, 4, 0.95), (200, 76, 4, 0.95), (204, 79, 4, 0.95),
		(208, 81, 4, 1.0), (212, 76, 4, 0.95), (216, 72, 4, 0.95), (220, 76, 4, 0.95),
		(224, 78, 4, 1.0), (228, 75, 4, 1.0), (232, 78, 4, 1.0), (236, 83, 4, 1.0),
		(240, 87, 4, 1.0), (244, 83, 4, 1.0), (248, 78, 4, 0.95), (252, 75, 4, 0.95),

		# B (bars 16-23): Proud Noble Fanfare
		(256, 83, 6, 1.0), (262, 81, 2, 0.95), (264, 79, 4, 1.0), (268, 74, 4, 0.95),
		(272, 78, 6, 1.0), (278, 79, 2, 0.95), (280, 81, 4, 1.0), (284, 78, 4, 0.95),
		(288, 79, 6, 1.0), (294, 78, 2, 0.95), (296, 76, 4, 1.0), (300, 71, 4, 0.95),
		(304, 74, 4, 0.95), (308, 78, 4, 1.0), (312, 83, 4, 1.0), (316, 78, 4, 0.95),
		(320, 84, 6, 1.0), (326, 83, 2, 0.95), (328, 79, 4, 1.0), (332, 76, 4, 0.95),
		(336, 83, 4, 1.0), (340, 79, 4, 0.95), (344, 74, 4, 0.95), (348, 79, 4, 0.95),
		(352, 81, 4, 1.0), (356, 79, 2, 0.95), (358, 76, 2, 0.95), (360, 72, 4, 0.95), (364, 76, 4, 0.95),
		(368, 78, 6, 1.0), (374, 75, 2, 0.95), (376, 71, 4, 0.95), (380, 75, 4, 0.95),

		# C (bars 24-31): Dramatic Baroque Climb
		(384, 76, 2, 1.0), (386, 79, 2, 1.0), (388, 84, 4, 1.0), (392, 83, 2, 0.95), (394, 79, 2, 0.95), (396, 76, 4, 0.95),
		(400, 78, 2, 1.0), (402, 81, 2, 1.0), (404, 86, 4, 1.0), (408, 84, 2, 0.95), (410, 81, 2, 0.95), (412, 78, 4, 0.95),
		(416, 79, 2, 1.0), (418, 83, 2, 1.0), (420, 88, 4, 1.0), (424, 86, 2, 0.95), (426, 83, 2, 0.95), (428, 79, 4, 0.95),
		(432, 83, 4, 1.0), (436, 86, 4, 1.0), (440, 83, 4, 1.0), (444, 79, 4, 0.95),
		(448, 81, 2, 1.0), (450, 79, 2, 0.95), (452, 76, 2, 0.95), (454, 81, 2, 1.0), (456, 84, 4, 1.0), (460, 81, 4, 0.95),
		(464, 79, 2, 1.0), (466, 76, 2, 0.95), (468, 72, 2, 0.95), (470, 76, 2, 0.95), (472, 79, 4, 1.0), (476, 84, 4, 1.0),
		(480, 83, 4, 1.0), (484, 78, 4, 1.0), (488, 75, 4, 1.0), (492, 78, 4, 1.0),
		(496, 83, 2, 1.0), (498, 81, 2, 0.95), (500, 78, 2, 0.95), (502, 75, 2, 0.95), (504, 78, 4, 1.0), (508, 75, 4, 0.95),
	]
	render_melody(buf, mel, step_samples, lambda f, d, v: fm_brass_lead(f, d, v, vib_depth=0.009), gain=0.31)

	# 3. Baroque FM Harpsichord Arpeggios + Gothic Pipe Organ Chords
	step_s = step_samples / SR
	harp_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		# Noble gothic organ chords on beats 1 & 3
		for off, ln, vel in [(0, 6, 0.85), (8, 6, 0.78)]:
			sig = fm_organ_chord(triad, ln * step_s * 0.95, vel, gothic=True)
			add_wrapped(buf, (s + off) * step_samples, sig, 0.16)
		# Castlevania-style 16th-note baroque harpsichord figure
		pat = [triad[0], triad[1], triad[2], triad[0] + 12, triad[2], triad[1], triad[0], triad[2]]
		for st in range(0, 16, 2):
			harp_events.append((s + st, pat[(st // 2) % len(pat)], 1.6, 0.75 if st % 4 == 0 else 0.58))
	render_melody(buf, harp_events, step_samples, fm_harpsichord, gain=0.22)

	# 4. Martial Castle War-Drums (Gallop kick + crisp military snare + tom rolls)
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.38)
		if b % 8 == 7:
			for st, name, g in [(0, "K", 0.52), (4, "S", 0.50), (6, "S", 0.40),
			                    (8, "T1", 0.45), (10, "T2", 0.46), (12, "T3", 0.48), (14, "S", 0.50), (15, "S", 0.52)]:
				add_wrapped(buf, (s + st) * step_samples, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 3, 8, 11):
				add_wrapped(buf, pos, kit["K"], 0.50 if st in (0, 8) else 0.40)
			if st in (4, 12) or (b % 4 == 3 and st == 15):
				add_wrapped(buf, pos, kit["S"], 0.48)
			if st % 2 == 0:
				add_wrapped(buf, pos, kit["H"], 0.20 if st % 4 == 0 else 0.15)
			if st == 14 and b % 2 == 1:
				add_wrapped(buf, pos, kit["O"], 0.22)

	return master_track(buf, target_rms=0.22)


# ---------------------------------------------------------------------------
# Track 4: Defend Castle Intense (<30% HP) — Final-Stand Siege Boss (166 BPM, E Minor)
# ---------------------------------------------------------------------------

def compose_castle_intense() -> np.ndarray:
	rng = np.random.default_rng(19940808)  # Contra Hard Corps seed!
	bpm = 166.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	bars = 32
	total_steps = bars * 16
	buf = np.zeros(total_steps * step_samples, dtype=np.float64)
	kit = make_drum_kit(rng, heavy=True)

	# Fierce gothic siege progression (E harmonic minor + Phrygian F!)
	# A (0-7): Em - F - Em - B7 | C - D - Em - B7
	# A'(8-15): Em - F - G - B7 | Am - F - B7 - B7
	# B (16-23): C - D - Em - Em | C - Am - F - B7
	# C (24-31): Em - B7 - Em - F | Am - B7 - C - B7
	chords = [
		(40, [64, 67, 71]), (41, [65, 69, 72]), (40, [64, 67, 71]), (47, [63, 66, 71]),
		(48, [60, 64, 67]), (50, [62, 66, 69]), (40, [64, 67, 71]), (47, [63, 66, 71]),
		(40, [64, 67, 71]), (41, [65, 69, 72]), (43, [62, 67, 71]), (47, [63, 66, 71]),
		(45, [60, 64, 69]), (41, [65, 69, 72]), (47, [63, 66, 71]), (47, [63, 66, 69]),
		(48, [60, 64, 67]), (50, [62, 66, 69]), (40, [64, 67, 71]), (40, [64, 67, 71]),
		(48, [60, 64, 67]), (45, [60, 64, 69]), (41, [65, 69, 72]), (47, [63, 66, 71]),
		(40, [64, 67, 71]), (47, [63, 66, 71]), (40, [64, 67, 71]), (41, [65, 69, 72]),
		(45, [60, 64, 69]), (47, [63, 66, 71]), (48, [60, 64, 67]), (47, [63, 66, 69]),
	]

	# 1. Blistering 16th-note galloping FM Metal Bass
	bass_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		r = root if root >= 40 else root + 12
		for st in range(0, 16, 2):
			note = r + (12 if st in (2, 6, 10, 14) else 0)
			bass_events.append((s + st, note, 1.6, 1.0 if st % 4 == 0 else 0.85))
	render_melody(buf, bass_events, step_samples, lambda f, d, v: fm_slap_bass(f, d, v, bright=1.4), gain=0.39)

	# 2. Ferocious Screaming Gothic Boss Lead
	mel = [
		# A (bars 0-7): Razor-sharp siege riff (Em - F Phrygian bite!)
		(0, 76, 2, 1.0), (2, 76, 1, 0.9), (4, 79, 2, 1.0), (6, 78, 2, 0.95), (8, 83, 4, 1.0), (12, 79, 2, 0.95), (14, 76, 2, 0.95),
		(16, 77, 2, 1.0), (18, 76, 2, 0.95), (20, 77, 2, 1.0), (22, 81, 2, 1.0), (24, 84, 4, 1.0), (28, 81, 4, 0.95),
		(32, 83, 2, 1.0), (34, 79, 2, 0.95), (36, 76, 2, 0.95), (38, 79, 2, 1.0), (40, 83, 4, 1.0), (44, 88, 4, 1.0),
		(48, 87, 2, 1.0), (50, 83, 2, 0.95), (52, 78, 2, 0.95), (54, 75, 2, 0.95), (56, 78, 4, 1.0), (60, 83, 4, 1.0),
		(64, 84, 4, 1.0), (68, 83, 2, 0.95), (70, 79, 2, 0.95), (72, 76, 4, 1.0), (76, 79, 4, 0.95),
		(80, 86, 4, 1.0), (84, 84, 2, 0.95), (86, 81, 2, 0.95), (88, 78, 4, 1.0), (92, 81, 4, 0.95),
		(96, 88, 6, 1.0), (102, 86, 2, 0.95), (104, 83, 4, 1.0), (108, 79, 4, 0.95),
		(112, 87, 2, 1.0), (114, 83, 2, 0.95), (116, 87, 2, 1.0), (118, 83, 2, 0.95), (120, 78, 4, 1.0), (124, 75, 4, 1.0),

		# A' (bars 8-15): Escalating assault
		(128, 88, 2, 1.0), (130, 83, 2, 0.95), (132, 79, 2, 0.95), (134, 83, 2, 1.0), (136, 88, 4, 1.0), (140, 86, 2, 0.95), (142, 83, 2, 0.95),
		(144, 89, 2, 1.0), (146, 88, 2, 0.95), (148, 84, 4, 1.0), (152, 81, 4, 1.0), (156, 84, 4, 1.0),
		(160, 86, 2, 1.0), (162, 83, 2, 0.95), (164, 79, 4, 1.0), (168, 83, 4, 1.0), (172, 86, 4, 1.0),
		(176, 87, 4, 1.0), (180, 83, 2, 0.95), (182, 78, 2, 0.95), (184, 83, 4, 1.0), (188, 87, 4, 1.0),
		(192, 88, 4, 1.0), (196, 84, 2, 0.95), (198, 81, 2, 0.95), (200, 76, 4, 1.0), (204, 81, 4, 1.0),
		(208, 84, 4, 1.0), (212, 81, 2, 0.95), (214, 77, 2, 0.95), (216, 81, 4, 1.0), (220, 84, 4, 1.0),
		(224, 83, 2, 1.0), (226, 78, 2, 0.95), (228, 75, 2, 0.95), (230, 78, 2, 1.0), (232, 83, 4, 1.0), (236, 87, 4, 1.0),
		(240, 83, 2, 1.0), (242, 81, 2, 0.95), (244, 78, 2, 0.95), (246, 75, 2, 0.95), (248, 71, 4, 1.0), (252, 75, 4, 1.0),

		# B (bars 16-23): Desperate Heroic Last Stand
		(256, 84, 6, 1.0), (262, 83, 2, 0.95), (264, 79, 4, 1.0), (268, 76, 4, 1.0),
		(272, 86, 6, 1.0), (278, 84, 2, 0.95), (280, 81, 4, 1.0), (284, 78, 4, 1.0),
		(288, 88, 6, 1.0), (294, 86, 2, 0.95), (296, 83, 4, 1.0), (300, 79, 4, 1.0),
		(304, 76, 2, 1.0), (306, 79, 2, 1.0), (308, 83, 2, 1.0), (310, 88, 2, 1.0), (312, 83, 4, 1.0), (316, 79, 4, 1.0),
		(320, 84, 4, 1.0), (324, 88, 4, 1.0), (328, 84, 4, 1.0), (332, 79, 4, 1.0),
		(336, 81, 4, 1.0), (340, 84, 4, 1.0), (344, 88, 4, 1.0), (348, 84, 4, 1.0),
		(352, 89, 4, 1.0), (356, 88, 2, 0.95), (358, 84, 2, 0.95), (360, 81, 4, 1.0), (364, 77, 4, 1.0),
		(368, 87, 4, 1.0), (372, 83, 4, 1.0), (376, 78, 4, 1.0), (380, 75, 4, 1.0),

		# C (bars 24-31): Baroque Shred Climax -> Turnaround
		(384, 76, 2, 1.0), (386, 79, 2, 1.0), (388, 83, 2, 1.0), (390, 79, 2, 1.0), (392, 88, 4, 1.0), (396, 83, 4, 1.0),
		(400, 75, 2, 1.0), (402, 78, 2, 1.0), (404, 83, 2, 1.0), (406, 78, 2, 1.0), (408, 87, 4, 1.0), (412, 83, 4, 1.0),
		(416, 76, 2, 1.0), (418, 79, 2, 1.0), (420, 83, 2, 1.0), (422, 88, 2, 1.0), (424, 86, 4, 1.0), (428, 83, 4, 1.0),
		(432, 84, 2, 1.0), (434, 81, 2, 1.0), (436, 77, 2, 1.0), (438, 81, 2, 1.0), (440, 84, 4, 1.0), (444, 89, 4, 1.0),
		(448, 88, 2, 1.0), (450, 84, 2, 1.0), (452, 81, 2, 1.0), (454, 84, 2, 1.0), (456, 88, 4, 1.0), (460, 84, 4, 1.0),
		(464, 87, 2, 1.0), (466, 83, 2, 1.0), (468, 78, 2, 1.0), (470, 83, 2, 1.0), (472, 87, 4, 1.0), (476, 83, 4, 1.0),
		(480, 84, 2, 1.0), (482, 83, 2, 1.0), (484, 81, 2, 1.0), (486, 79, 2, 1.0), (488, 78, 2, 1.0), (490, 79, 2, 1.0), (492, 81, 4, 1.0),
		(496, 83, 2, 1.0), (498, 84, 2, 1.0), (500, 86, 2, 1.0), (502, 87, 2, 1.0), (504, 83, 2, 1.0), (506, 78, 2, 1.0), (508, 75, 4, 1.0),
	]
	render_melody(buf, mel, step_samples, fm_rock_lead, gain=0.31)

	# 3. Frantic 16th-note Baroque Harpsichord + Heavy Gothic Organ Stabs + PSG Counter-pulse
	step_s = step_samples / SR
	harp_events = []
	psg_events = []
	for b, (root, triad) in enumerate(chords):
		s = b * 16
		for off, ln, vel in [(0, 3, 0.92), (6, 2, 0.82), (10, 3, 0.88)]:
			sig = fm_organ_chord(triad, ln * step_s * 0.85, vel, gothic=True)
			add_wrapped(buf, (s + off) * step_samples, sig, 0.15)
		seq = [triad[0], triad[2], triad[1], triad[0] + 12]
		for st in range(16):
			harp_events.append((s + st, seq[st % 4], 0.9, 0.70 if st % 4 == 0 else 0.52))
			if st % 2 == 0:
				psg_events.append((s + st, seq[(st // 2) % 4] + 12, 0.9, 0.50))
	render_melody(buf, harp_events, step_samples, fm_harpsichord, gain=0.19)
	render_melody(buf, psg_events, step_samples, lambda f, d, v: psg_square(f, d, v, duty=0.25), gain=0.10)

	# 4. Relentless Siege Double-Kick + Snare Assault
	for b in range(bars):
		s = b * 16
		if b % 8 == 0:
			add_wrapped(buf, s * step_samples, kit["C"], 0.42)
		if b % 8 == 7:
			for st, name, g in [(0, "K", 0.56), (2, "K", 0.50), (4, "S", 0.54), (6, "K", 0.50),
			                    (8, "T1", 0.48), (9, "S", 0.46), (10, "T2", 0.48), (11, "S", 0.48),
			                    (12, "T3", 0.50), (13, "T3", 0.48), (14, "S", 0.54), (15, "S", 0.58)]:
				add_wrapped(buf, (s + st) * step_samples, kit[name], g)
			continue
		for st in range(16):
			pos = (s + st) * step_samples
			if st in (0, 2, 3, 6, 8, 10, 11) or (st == 14 and b % 2 == 1):
				add_wrapped(buf, pos, kit["K"], 0.52 if st in (0, 8) else 0.40)
			if st in (4, 12):
				add_wrapped(buf, pos, kit["S"], 0.54)
			if st % 2 == 1:
				add_wrapped(buf, pos, kit["H"], 0.24)
			elif st in (0, 8):
				add_wrapped(buf, pos, kit["O"], 0.22)

	return master_track(buf, target_rms=0.24)


def main() -> int:
	out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
		os.path.dirname(__file__), "..", "..", "SourceArt", "Generated", "Music"
	)
	os.makedirs(out_dir, exist_ok=True)
	tracks = [
		("S_Sega_Lake.wav", compose_lake_normal),
		("S_Sega_Lake_Intense.wav", compose_lake_intense),
		("S_Sega_Castle.wav", compose_castle_normal),
		("S_Sega_Castle_Intense.wav", compose_castle_intense),
	]
	for name, fn in tracks:
		pcm = fn()
		path = os.path.join(out_dir, name)
		write_wav(path, pcm)
		dur = len(pcm) / SR
		peak = int(np.max(np.abs(pcm)))
		rms = float(np.sqrt(np.mean(pcm.astype(np.float64) ** 2))) / 32768.0
		seam = abs(int(pcm[0]) - int(pcm[-1]))
		print(f"[gen_sega_music] {name}: {dur:.2f}s, peak={peak}, rms={rms:.3f}, seam_delta={seam}")
	return 0


if __name__ == "__main__":
	raise SystemExit(main())
