#!/usr/bin/env python3
"""
Grand Castle (4-floor survival map) arcade fighting music generator:
"IRON CITADEL" — 144 BPM E minor / harmonic-minor / Phrygian arcade fighter soundtrack.

Style: hard-hitting Sega arcade & Tekken 3/5 combat soundtrack — punchy compressed
breakbeat/rock drums, real Karplus-Strong physical-modeled distorted electric guitars
(double-tracked palm-mute chugs + aggressive rock lead), heavy club-rock bass & Reese
growl, snarling sweeping TB-303 acid riffs, bold Sega supersaw brass & arcade lead
stabs, and dark gothic castle cello/string staccato. Zero 8-bit beep/chiptune sounds.

Pure numpy (no scipy). Outputs a seamlessly looping 32 kHz stereo 16-bit PCM array
with circular reverb/delay wrap so the loop seam is click-free.
"""

import math
import os
import sys
import wave
import numpy as np

SR = 32000


def midi_hz(note: float) -> float:
	return 440.0 * (2.0 ** ((note - 69.0) / 12.0))


def add_wrapped_stereo(buf: np.ndarray, start: int, sig_l: np.ndarray, sig_r: np.ndarray | None = None, gain: float = 1.0) -> None:
	"""Mix stereo signal into `buf` (N, 2) at sample `start`, wrapping seamlessly across the loop boundary."""
	if sig_r is None:
		sig_r = sig_l
	n = buf.shape[0]
	m = len(sig_l)
	if m == 0 or gain == 0.0:
		return
	start = start % n
	if start + m <= n:
		buf[start:start + m, 0] += sig_l * gain
		buf[start:start + m, 1] += sig_r * gain
	else:
		first = n - start
		buf[start:, 0] += sig_l[:first] * gain
		buf[start:, 1] += sig_r[:first] * gain
		off = first
		while off < m:
			chunk = min(n, m - off)
			buf[:chunk, 0] += sig_l[off:off + chunk] * gain
			buf[:chunk, 1] += sig_r[off:off + chunk] * gain
			off += chunk


def pan_gains(pan: float) -> tuple[float, float]:
	ang = (np.clip(pan, -1.0, 1.0) + 1.0) * (math.pi * 0.25)
	return math.cos(ang), math.sin(ang)


def add_panned(buf: np.ndarray, start: int, sig: np.ndarray, gain: float = 1.0, pan: float = 0.0) -> None:
	gl, gr = pan_gains(pan)
	add_wrapped_stereo(buf, start, sig * gl, sig * gr, gain)


# ---------------------------------------------------------------------------
# Fast Causal Frequency-Domain Filters (Pure NumPy, Zero Pre-Ringing)
# ---------------------------------------------------------------------------

def fft_filter(x: np.ndarray, response_fn) -> np.ndarray:
	n = len(x)
	if n == 0:
		return x.copy()
	pad = min(n, int(0.10 * SR))
	nfft = 1 << (n + pad - 1).bit_length()
	freqs = np.fft.rfftfreq(nfft, 1.0 / SR)
	return np.fft.irfft(np.fft.rfft(x, nfft) * response_fn(freqs), nfft)[:n]


def svf_lp_response(freqs: np.ndarray, fc: float, q: float = 0.707) -> np.ndarray:
	w = freqs / max(20.0, fc)
	return 1.0 / ((1.0 - w * w) + 1j * (w / max(0.3, q)))


def svf_hp_response(freqs: np.ndarray, fc: float, q: float = 0.707) -> np.ndarray:
	w = freqs / max(20.0, fc)
	return (-w * w) / ((1.0 - w * w) + 1j * (w / max(0.3, q)))


def svf_bp_response(freqs: np.ndarray, fc: float, q: float = 1.0) -> np.ndarray:
	w = freqs / max(20.0, fc)
	return (1j * w / max(0.3, q)) / ((1.0 - w * w) + 1j * (w / max(0.3, q)))


def lp2(x: np.ndarray, fc: float, q: float = 0.707) -> np.ndarray:
	return fft_filter(x, lambda f: svf_lp_response(f, fc, q))


def hp2(x: np.ndarray, fc: float, q: float = 0.707) -> np.ndarray:
	return fft_filter(x, lambda f: svf_hp_response(f, fc, q))


def bp2(x: np.ndarray, fc: float, q: float = 1.0) -> np.ndarray:
	return fft_filter(x, lambda f: svf_bp_response(f, fc, q))


def guitar_cabinet_eq(x: np.ndarray, lead: bool = False) -> np.ndarray:
	"""Warm, chunky 4x12 Marshall/Mesa guitar cabinet response: heavy palm-mute thump, smooth top, zero fizz."""
	def resp(f: np.ndarray) -> np.ndarray:
		hp = svf_hp_response(f, 92.0 if not lead else 145.0, 0.78)
		lp1 = svf_lp_response(f, 3400.0 if not lead else 3500.0, 0.78)
		lp2_ = svf_lp_response(f, 4300.0 if not lead else 4500.0, 0.65)
		thump = 1.0 + (0.68 if not lead else 0.32) * svf_bp_response(f, 175.0, 1.35)
		warm = 1.0 + (0.18 if not lead else 0.48) * svf_bp_response(f, 650.0, 1.1)
		scoop = 1.0 - (0.38 if not lead else 0.12) * svf_bp_response(f, 410.0, 1.5)
		crunch = 1.0 + (0.55 if not lead else 0.56) * svf_bp_response(f, 1680.0, 1.25)
		return hp * lp1 * lp2_ * thump * warm * scoop * crunch
	return fft_filter(x, resp)


def dynamic_resonant_lp(x: np.ndarray, fc_curve: np.ndarray, q: float = 2.5, poles: int = 2) -> np.ndarray:
	"""Time-varying causal resonant low-pass filter (75%-overlap Hann STFT, blazing fast in pure numpy)."""
	n = len(x)
	if n == 0:
		return x.copy()
	win_len = 256
	hop = 64
	nfft = 1024
	x_pad = np.pad(x, (win_len, win_len), mode="constant")
	fc_pad = np.pad(fc_curve, (win_len, win_len), mode="edge")
	num_frames = (len(x_pad) - win_len) // hop + 1
	starts = np.arange(num_frames) * hop
	idx = starts[:, None] + np.arange(win_len)[None, :]
	win = np.hanning(win_len)
	frames = x_pad[idx] * win[None, :]
	fcs = np.clip(fc_pad[starts + win_len // 2], 60.0, SR * 0.45)[:, None]
	freqs = np.fft.rfftfreq(nfft, 1.0 / SR)[None, :]
	w = freqs / fcs
	H = 1.0 / ((1.0 - w * w) + 1j * (w / max(0.45, q)))
	if poles >= 4:
		H = H * (1.0 / ((1.0 - w * w) + 1j * (w / max(0.65, q * 0.65))))
	H = H / (1.0 + 0.14 * max(0.0, q - 1.0))
	Y = np.fft.irfft(np.fft.rfft(frames, nfft, axis=1) * H, nfft, axis=1)
	out = np.zeros(starts[-1] + nfft, dtype=np.float64)
	stride = nfft // hop
	for k in range(stride):
		f_idx = np.arange(k, num_frames, stride)
		if len(f_idx) == 0:
			continue
		pos0 = starts[f_idx[0]]
		block = Y[f_idx].ravel()
		out[pos0:pos0 + len(block)] += block
	out *= 0.5
	return out[win_len:win_len + n]


def adsr(n: int, gate: int, a: float, d: float, s: float, r: float) -> np.ndarray:
	env = np.zeros(n, dtype=np.float64)
	na = max(1, int(a * SR))
	nd = max(1, int(d * SR))
	nr = max(1, int(r * SR))
	g = min(n, max(na, gate))
	a_end = min(na, g)
	env[:a_end] = np.linspace(0.0, 1.0, a_end, endpoint=False)
	if g > a_end:
		k = np.arange(g - a_end, dtype=np.float64)
		env[a_end:g] = s + (1.0 - s) * np.exp(-3.5 * k / nd)
	if n > g:
		rl = min(nr, n - g)
		lvl = env[g - 1] if g > 0 else 0.0
		k = np.arange(rl, dtype=np.float64)
		env[g:g + rl] = lvl * np.exp(-5.0 * k / nr)
	return env


def bandlimited_saw(phase_cycles: np.ndarray, freq_hz: np.ndarray | float) -> np.ndarray:
	ph = phase_cycles % 1.0
	saw = 2.0 * ph - 1.0
	dt = np.asarray(freq_hz, dtype=np.float64) / SR
	if dt.ndim == 0:
		dt = np.full_like(ph, float(dt))
	mask_lo = ph < dt
	t_lo = ph[mask_lo] / np.maximum(1e-9, dt[mask_lo])
	saw[mask_lo] -= (t_lo + t_lo - t_lo * t_lo - 1.0)
	mask_hi = ph > (1.0 - dt)
	t_hi = (ph[mask_hi] - 1.0) / np.maximum(1e-9, dt[mask_hi])
	saw[mask_hi] -= (t_hi * t_hi + t_hi + t_hi + 1.0)
	return saw


def bandlimited_pulse(phase_cycles: np.ndarray, freq_hz: np.ndarray | float, duty: float = 0.5) -> np.ndarray:
	return 0.5 * (bandlimited_saw(phase_cycles, freq_hz) - bandlimited_saw(phase_cycles + duty, freq_hz))


# ---------------------------------------------------------------------------
# Voice 1: Heavy Tekken 3 / Prodigy / Sega Arcade Breakbeat Drum Kit + Risers
# ---------------------------------------------------------------------------

def make_tekken_kit(rng: np.random.Generator) -> dict[str, tuple[np.ndarray, np.ndarray]]:
	"""Punchy, chest-thumping 90s/2000s arcade fighting drum kit."""
	kit = {}

	# 1. MASSIVE Arcade/Club Kick (sub thump + chest punch + snappy transient click)
	n_k = int(0.26 * SR)
	t = np.arange(n_k, dtype=np.float64) / SR
	f_sub = 48.0 + 152.0 * np.exp(-t / 0.016) + 55.0 * np.exp(-t / 0.0035)
	ph = 2.0 * math.pi * np.cumsum(f_sub) / SR
	sub = np.sin(ph) * np.exp(-t / 0.105)
	punch = np.sin(2.0 * math.pi * (108.0 + 92.0 * np.exp(-t / 0.010)) * t) * np.exp(-t / 0.038) * 0.60
	click = bp2(rng.uniform(-1.0, 1.0, n_k), 3200.0, 1.0) * np.exp(-t / 0.004) * 0.74
	kick = np.tanh((sub * 1.25 + punch + click) * 1.78) * 0.98
	kick *= np.clip((n_k - np.arange(n_k)) / (0.012 * SR), 0.0, 1.0)
	kit["K"] = (kick, kick)

	# 2. Hard-hitting Big-Beat / Tekken Breakbeat Snare (thick body + crack + gated 90s room!)
	def build_snare(dur_s: float, shell_hz: float, wire_decay: float, drive: float, gated_room: bool):
		n = int(dur_s * SR)
		t = np.arange(n, dtype=np.float64) / SR
		fs = shell_hz + 115.0 * np.exp(-t / 0.009)
		shell = np.sin(2.0 * math.pi * np.cumsum(fs) / SR) * np.exp(-t / 0.052)
		shell2 = np.sin(2.0 * math.pi * shell_hz * 1.52 * t) * np.exp(-t / 0.032) * 0.38
		n_l = rng.uniform(-1.0, 1.0, n)
		n_r = 0.60 * n_l + 0.80 * rng.uniform(-1.0, 1.0, n)
		crack_l = bp2(n_l, 1580.0, 0.95) * np.exp(-t / 0.025) * 1.02
		crack_r = bp2(n_r, 1580.0, 0.95) * np.exp(-t / 0.025) * 1.02
		wires_l = hp2(lp2(n_l, 8800.0, 0.7), 2200.0, 0.7) * np.exp(-t / wire_decay) * 0.88
		wires_r = hp2(lp2(n_r, 8800.0, 0.7), 2200.0, 0.7) * np.exp(-t / wire_decay) * 0.88
		if gated_room:
			gate_env = np.where(t < 0.115, 0.34 * np.exp(-t / 0.14), 0.34 * np.exp(-(t - 0.115) / 0.022))
			wires_l += bp2(rng.uniform(-1.0, 1.0, n), 1100.0, 0.7) * gate_env
			wires_r += bp2(rng.uniform(-1.0, 1.0, n), 1150.0, 0.7) * gate_env
		sl = np.tanh((0.82 * (shell + shell2) + crack_l + wires_l) * drive) * 0.95
		sr = np.tanh((0.82 * (shell + shell2) + crack_r + wires_r) * drive) * 0.95
		fade = np.clip((n - np.arange(n)) / (0.014 * SR), 0.0, 1.0)
		return (sl * fade, sr * fade)

	kit["S"] = build_snare(0.24, 186.0, 0.075, 1.78, gated_room=True)
	kit["SG"] = build_snare(0.10, 228.0, 0.028, 1.42, gated_room=False)

	# 3. Layered Arcade Breakbeat Clap
	n_cp = int(0.17 * SR)
	t = np.arange(n_cp, dtype=np.float64) / SR
	env_cp = (
		np.exp(-t / 0.007)
		+ 0.88 * np.where(t >= 0.010, np.exp(-(t - 0.010) / 0.007), 0.0)
		+ 0.78 * np.where(t >= 0.020, np.exp(-(t - 0.020) / 0.036), 0.0)
	)
	cl_l = bp2(rng.uniform(-1.0, 1.0, n_cp), 1700.0, 0.85) * env_cp * 0.74
	cl_r = bp2(rng.uniform(-1.0, 1.0, n_cp), 1920.0, 0.85) * env_cp * 0.74
	kit["CP"] = (np.tanh(cl_l * 1.5), np.tanh(cl_r * 1.5))

	# 4. Crisp Bronze Metallic Hi-Hats & Ride/Crash (909/cymbal shimmer, never static hiss!)
	def metallic_cymbal(dur_s: float, decay_s: float, base_f: float, gain: float):
		n = int(dur_s * SR)
		t = np.arange(n, dtype=np.float64) / SR
		ratios = (1.0, 1.342, 1.618, 2.075, 2.631, 3.173)
		metal = np.zeros(n, dtype=np.float64)
		for r in ratios:
			metal += np.sign(np.sin(2.0 * math.pi * (base_f * r) * t)) * 0.16
		n_l = rng.uniform(-1.0, 1.0, n)
		n_r = 0.55 * n_l + 0.84 * rng.uniform(-1.0, 1.0, n)
		c_l = hp2(metal * 0.45 + n_l * 0.75, 5200.0, 0.75) * np.exp(-t / decay_s) * gain
		c_r = hp2(metal * 0.45 + n_r * 0.75, 5200.0, 0.75) * np.exp(-t / decay_s) * gain
		fade = np.clip((n - np.arange(n)) / (0.012 * SR), 0.0, 1.0)
		return (c_l * fade, c_r * fade)

	kit["H"] = metallic_cymbal(0.065, 0.016, 1780.0, 0.76)
	kit["H2"] = metallic_cymbal(0.042, 0.011, 1940.0, 0.54)
	kit["O"] = metallic_cymbal(0.28, 0.095, 1680.0, 0.64)
	kit["C"] = metallic_cymbal(1.20, 0.38, 1180.0, 0.70)

	# 5. Heavy Rock Toms (wide stereo drum fills!)
	for key, f0, pan in (("T1", 192.0, -0.48), ("T2", 138.0, 0.0), ("T3", 94.0, 0.48)):
		n_tm = int(0.28 * SR)
		t = np.arange(n_tm, dtype=np.float64) / SR
		ft = f0 + f0 * 0.90 * np.exp(-t / 0.022)
		ph = 2.0 * math.pi * np.cumsum(ft) / SR
		stick = bp2(rng.uniform(-1.0, 1.0, n_tm), 2200.0, 1.1) * np.exp(-t / 0.006) * 0.42
		tm = np.tanh((np.sin(ph) + 0.32 * np.sin(ph * 1.50) * np.exp(-t / 0.05) + stick) * np.exp(-t / 0.098) * 1.85) * 0.95
		gl, gr = pan_gains(pan)
		kit[key] = (tm * gl, tm * gr)

	# 6. Heavy Industrial Castle Impact / Anvil Slam (massive drop opener!)
	n_a = int(0.95 * SR)
	t = np.arange(n_a, dtype=np.float64) / SR
	boom = np.sin(2.0 * math.pi * np.cumsum(42.0 + 105.0 * np.exp(-t / 0.045)) / SR) * np.exp(-t / 0.28)
	clang = (
		np.sin(2.0 * math.pi * 295.0 * t) * np.exp(-t / 0.32)
		+ 0.70 * np.sin(2.0 * math.pi * 472.0 * t) * np.exp(-t / 0.24)
		+ 0.55 * np.sin(2.0 * math.pi * 788.0 * t) * np.exp(-t / 0.16)
		+ 0.40 * np.sin(2.0 * math.pi * 1265.0 * t) * np.exp(-t / 0.10)
	)
	burst = bp2(rng.uniform(-1.0, 1.0, n_a), 2100.0, 0.8) * np.exp(-t / 0.06) * 0.75
	anv_l = np.tanh((boom * 1.0 + clang * 0.40 + burst * 0.70) * 1.6) * 0.90
	anv_r = np.tanh((boom * 1.0 + np.roll(clang, 19) * 0.40 + np.roll(burst, 11) * 0.70) * 1.6) * 0.90
	kit["ANV"] = (anv_l, anv_r)

	return kit


def synth_noise_riser_stereo(dur_s: float, rng: np.random.Generator) -> tuple[np.ndarray, np.ndarray]:
	"""Smooth Tekken/arcade filtered reverse-cymbal noise swoop leading into big section drops!"""
	n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	p = t / max(0.05, dur_s)
	fc = 320.0 + 4200.0 * (p ** 2.1)
	env = (p ** 1.8) * np.clip((n - np.arange(n)) / (0.012 * SR), 0.0, 1.0)
	nl = dynamic_resonant_lp(rng.uniform(-1.0, 1.0, n), fc, q=2.2, poles=2)
	nr = dynamic_resonant_lp(rng.uniform(-1.0, 1.0, n), fc * 1.04, q=2.2, poles=2)
	nl = hp2(nl, 350.0, 0.7) * env * 0.52
	nr = hp2(nr, 350.0, 0.7) * env * 0.52
	return nl, nr


# ---------------------------------------------------------------------------
# Voice 2: REAL Karplus-Strong Physical-Modeled Distorted Electric Guitar!
# ---------------------------------------------------------------------------

def karplus_strong_string(freq_curve: np.ndarray, dur_n: int, rng: np.random.Generator,
                          muted: bool = False, sustain: float = 0.9965, pick_pos: float = 0.22,
                          lp_w: float | None = None) -> np.ndarray:
	"""
	Authentic physical-modeled plucked steel electric guitar string!
	Synthesizes period-by-period Karplus-Strong damping at integer period P_ref,
	then resamples along `freq_curve` for exact tuning, pitch bends, slides, and rock vibrato!
	"""
	n = len(freq_curve)
	f_ref = float(np.median(freq_curve))
	P = max(24, int(round(SR / max(40.0, f_ref))))
	total_cycles = float(np.sum(freq_curve) / SR) + 3.0
	num_periods = max(4, int(math.ceil(total_cycles)))

	ex = rng.uniform(-1.0, 1.0, P)
	ex -= np.mean(ex)
	ex = 0.25 * np.roll(ex, -1) + 0.50 * ex + 0.25 * np.roll(ex, 1)
	comb_shift = max(1, int(round(P * pick_pos)))
	ex = ex - 0.55 * np.roll(ex, comb_shift)
	ex += 0.35 * np.sin(2.0 * math.pi * np.arange(P) / P)
	ex /= (np.max(np.abs(ex)) + 1e-9)

	raw_periods = np.empty((num_periods, P), dtype=np.float64)
	cur = ex.copy()
	if lp_w is None:
		lp_w = 0.42 if muted else 0.16
	dec = (0.915 if muted else sustain)
	for k in range(num_periods):
		raw_periods[k] = cur
		cur = dec * ((1.0 - lp_w) * cur + (lp_w * 0.5) * np.roll(cur, 1) + (lp_w * 0.5) * np.roll(cur, -1))
	wav_ref = raw_periods.ravel()

	phase_samples = np.cumsum(freq_curve / SR) * P
	phase_samples = np.clip(phase_samples, 0.0, len(wav_ref) - 1.001)
	idx0 = phase_samples.astype(np.int64)
	frac = phase_samples - idx0
	sig = wav_ref[idx0] * (1.0 - frac) + wav_ref[idx0 + 1] * frac

	t = np.arange(n, dtype=np.float64) / SR
	pick = bp2(rng.uniform(-1.0, 1.0, n), 2400.0, 1.2) * np.exp(-t / 0.004) * (0.50 if muted else 0.36)
	env = adsr(n, dur_n, 0.0015, 0.045 if muted else 0.28, 0.22 if muted else 0.80, 0.025 if muted else 0.075)
	return (sig + pick) * env


def synth_guitar_power_stereo(root_midi: int, dur_s: float, rng: np.random.Generator,
                              vel: float = 1.0, muted: bool = False) -> tuple[np.ndarray, np.ndarray]:
	"""
	Double-tracked stereo Karplus-Strong heavy rock electric guitar power chords (Root + 5th + Oct).
	All strings run TOGETHER into asymmetric high-gain tube amp + 4x12 Marshall cab EQ!
	"""
	rel = 0.040 if muted else 0.095
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	notes = [root_midi, root_midi + 7, root_midi + 12]
	weights = [1.0, 0.88, 0.55]

	tracks = []
	for side in range(2):
		det_mul = 2.0 ** ((-3.8 if side == 0 else +4.0) / 1200.0)
		raw = np.zeros(n, dtype=np.float64)
		for m, w in zip(notes, weights):
			f0 = midi_hz(m) * det_mul
			fc = f0 * (1.0 + 0.004 * np.exp(-t / 0.020))
			raw += karplus_strong_string(fc, dur_n, rng, muted=muted, sustain=0.996, pick_pos=0.18 + 0.05 * side) * w
		raw /= sum(weights)
		s1 = np.tanh(4.8 * (raw + 0.14 * raw * raw))
		s2 = np.tanh((2.4 if muted else 3.0) * (s1 - 0.06 * s1 * s1))
		s2 -= np.mean(s2)
		cab = guitar_cabinet_eq(s2, lead=False)
		if side == 1:
			shift = int(0.0055 * SR)
			cab = np.concatenate([np.zeros(shift), cab[:-shift]])
		fade = np.clip((n - np.arange(n)) / (0.012 * SR), 0.0, 1.0)
		tracks.append(cab * fade * vel)
	sig_l = tracks[0] * 0.92 + tracks[1] * 0.24
	sig_r = tracks[1] * 0.92 + tracks[0] * 0.24
	return sig_l, sig_r


def synth_guitar_lead(midi_note: float, dur_s: float, rng: np.random.Generator,
                      vel: float = 1.0, bend_semi: float = 0.0) -> np.ndarray:
	"""
	Organic, expressive, singing Karplus-Strong rock lead guitar!
	Single warm Marshall tube stage with natural pick bloom & dynamic harmonic mellowing (zero flat synth buzz!).
	"""
	rel = 0.12
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	base_f = midi_hz(midi_note)

	bend_ratio = 2.0 ** ((-bend_semi * np.exp(-t / 0.055)) / 12.0) if bend_semi != 0.0 else 1.0
	vib_amt = 0.0125 * np.clip((t - 0.11) / 0.15, 0.0, 1.0)
	vib = 1.0 + vib_amt * np.sin(2.0 * math.pi * 5.7 * t)
	f_curve = base_f * bend_ratio * vib

	# Slightly higher natural string damping (lp_w=0.22) lets pick crunch attack sharply then mellow warmly!
	raw = karplus_strong_string(f_curve, dur_n, rng, muted=False, sustain=0.9968, pick_pos=0.26, lp_w=0.22)
	# Subtle warm neck-pickup harmonic sustain only as string fades so held notes sing cleanly
	ph_rad = 2.0 * math.pi * np.cumsum(f_curve) / SR
	bloom = (0.14 + 0.12 * (1.0 - np.exp(-t / 0.12))) * np.sin(ph_rad) * adsr(n, dur_n, 0.025, 0.30, 0.72, rel)
	combined = raw * 0.96 + bloom

	# Single warm asymmetric tube stage (keeps dynamic guitar string texture alive, never bricks into a kazoo!)
	driven = np.tanh(3.1 * (combined + 0.15 * combined * combined))
	driven -= np.mean(driven)
	cab = guitar_cabinet_eq(driven, lead=True)
	fade = np.clip((n - np.arange(n)) / (0.015 * SR), 0.0, 1.0)
	return cab * fade * vel


def synth_sega_hero_lead_stereo(midi_note: float, dur_s: float, rng: np.random.Generator,
                                vel: float = 1.0, glide_semi: float = 0.0) -> tuple[np.ndarray, np.ndarray]:
	"""
	Fat, heroic, stereo-detuned Sega Model 2/3 & Tekken arcade supersaw-brass lead!
	Doubles the guitar in the Chorus & Climax for unmistakable adrenaline arcade power (warm, ZERO beeps!).
	"""
	rel = 0.14
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	base_f = midi_hz(midi_note)
	glide = 2.0 ** ((-glide_semi * np.exp(-t / 0.042)) / 12.0) if glide_semi != 0.0 else 1.0
	vib = 1.0 + 0.0065 * np.clip((t - 0.14) / 0.14, 0.0, 1.0) * np.sin(2.0 * math.pi * 5.5 * t)
	f_main = base_f * glide * vib

	dets = (-11.0, -4.5, +4.5, +11.0)
	pans = (-0.70, -0.25, +0.25, +0.70)
	ml = np.zeros(n, dtype=np.float64)
	mr = np.zeros(n, dtype=np.float64)
	for det, pan in zip(dets, pans):
		f = f_main * (2.0 ** (det / 1200.0))
		ph = np.cumsum(f) / SR + rng.uniform(0.0, 1.0)
		osc = bandlimited_saw(ph, f) + 0.35 * np.sin(2.0 * math.pi * (ph * 0.5))  # warm sub-octave body!
		gl, gr = pan_gains(pan)
		ml += osc * gl
		mr += osc * gr
	ml /= 2.8
	mr /= 2.8

	# Expressive brassy filter envelope capped cleanly under 2.9 kHz (bold & heroic, NEVER shrill!)
	fc = 1050.0 + 1850.0 * np.exp(-t / 0.13)
	ml = hp2(dynamic_resonant_lp(ml, fc, q=1.25, poles=2), 180.0, 0.7)
	mr = hp2(dynamic_resonant_lp(mr, fc, q=1.25, poles=2), 180.0, 0.7)
	env = adsr(n, dur_n, 0.010, 0.15, 0.76, rel)
	fade = np.clip((n - np.arange(n)) / (0.015 * SR), 0.0, 1.0)
	return np.tanh(ml * 1.45) * env * fade * vel, np.tanh(mr * 1.45) * env * fade * vel


# ---------------------------------------------------------------------------
# Voice 3: Heavy Tekken Club-Rock Bass + Reese Fight Growl
# ---------------------------------------------------------------------------

def synth_tekken_bass(midi_note: float, dur_s: float, vel: float = 1.0,
                      accent: bool = False, slide_from: float | None = None) -> np.ndarray:
	rel = 0.045
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	f_target = midi_hz(midi_note)
	if slide_from is not None:
		f0 = midi_hz(slide_from)
		f_curve = f_target + (f0 - f_target) * np.exp(-t / 0.028)
	else:
		f_curve = np.full(n, f_target, dtype=np.float64)

	ph_cyc = np.cumsum(f_curve) / SR
	ph_rad = 2.0 * math.pi * ph_cyc

	sub = 0.85 * np.sin(ph_rad) + 0.22 * np.sin(2.0 * ph_rad)
	saw = bandlimited_saw(ph_cyc, f_curve) + 0.65 * bandlimited_saw(ph_cyc * 1.0045, f_curve)
	fm_mod = (1.5 + (2.6 if accent else 1.2) * np.exp(-t / 0.032)) * np.sin(2.0 * ph_rad)
	growl_raw = 0.65 * saw + 0.55 * np.sin(ph_rad + fm_mod)
	fc_peak = 2100.0 if accent else 1150.0
	fc_base = 280.0 if accent else 210.0
	fc = fc_base + (fc_peak - fc_base) * np.exp(-t / (0.055 if accent else 0.036))
	growl = hp2(dynamic_resonant_lp(growl_raw, fc, q=2.1 if accent else 1.4, poles=2), 110.0, 0.7)

	env = adsr(n, dur_n, 0.0015, 0.085, 0.74, rel)
	sig = np.tanh((sub * 0.90 + growl * 0.88) * env * vel * 1.45) * 0.92
	fade = np.clip((n - np.arange(n)) / (0.008 * SR), 0.0, 1.0)
	return sig * fade


def synth_reese_swell(midi_note: float, dur_s: float, vel: float = 1.0) -> tuple[np.ndarray, np.ndarray]:
	rel = 0.14
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	f0 = midi_hz(midi_note)
	l = np.zeros(n, dtype=np.float64)
	r = np.zeros(n, dtype=np.float64)
	for det, pan in ((-16.0, -0.6), (-5.0, -0.2), (+5.0, +0.2), (+16.0, +0.6)):
		f = f0 * (2.0 ** (det / 1200.0))
		osc = bandlimited_saw(f * t, f)
		gl, gr = pan_gains(pan)
		l += osc * gl
		r += osc * gr
	fc = 320.0 + 950.0 * (0.5 - 0.5 * np.cos(math.pi * np.clip(t / max(0.1, dur_s), 0.0, 1.0)))
	l = np.tanh(dynamic_resonant_lp(l * 0.35, fc, q=1.8, poles=2) * 2.2)
	r = np.tanh(dynamic_resonant_lp(r * 0.35, fc, q=1.8, poles=2) * 2.2)
	env = adsr(n, dur_n, 0.04, 0.20, 0.85, rel)
	fade = np.clip((n - np.arange(n)) / (0.015 * SR), 0.0, 1.0)
	return l * env * fade * vel, r * env * fade * vel


# ---------------------------------------------------------------------------
# Voice 4: Tekken 3 Sweeping TB-303 Acid Synth Riff (Snarling Midrange!)
# ---------------------------------------------------------------------------

def synth_acid_line(events: list[tuple[float, int, float, float, bool]], total_samples: int,
                    step_samples: int, cutoff_macro_fn) -> np.ndarray:
	raw = np.zeros(total_samples, dtype=np.float64)
	fc_curve = np.full(total_samples, 280.0, dtype=np.float64)
	step_s = step_samples / SR

	for st, note, ln, vel, acc in events:
		i0 = int(round(st * step_samples))
		dur_s = max(0.03, ln * step_s * 0.92)
		n = int((dur_s + 0.03) * SR)
		t = np.arange(n, dtype=np.float64) / SR
		f_hz = midi_hz(note)
		ph_cyc = f_hz * t
		osc = 0.72 * bandlimited_saw(ph_cyc, f_hz) + 0.36 * bandlimited_pulse(ph_cyc, f_hz, 0.5)
		env = adsr(n, int(dur_s * SR), 0.002, 0.070, 0.55 if acc else 0.35, 0.024)
		note_sig = osc * env * vel
		macro = cutoff_macro_fn(st)
		peak_fc = (1750.0 if acc else 880.0) * macro
		base_fc = 210.0 * macro
		note_fc = base_fc + (peak_fc - base_fc) * np.exp(-t / (0.065 if acc else 0.040))
		pos = i0 % total_samples
		if pos + n <= total_samples:
			raw[pos:pos + n] += note_sig
			fc_curve[pos:pos + n] = np.maximum(fc_curve[pos:pos + n], note_fc)
		else:
			first = total_samples - pos
			raw[pos:] += note_sig[:first]
			fc_curve[pos:] = np.maximum(fc_curve[pos:], note_fc[:first])
			rem = min(total_samples, n - first)
			raw[:rem] += note_sig[first:first + rem]
			fc_curve[:rem] = np.maximum(fc_curve[:rem], note_fc[first:first + rem])

	filt = dynamic_resonant_lp(raw, np.clip(fc_curve, 160.0, 2900.0), q=3.4, poles=4)
	filt = hp2(filt, 145.0, 0.7)
	return np.tanh(filt * 2.3) * 0.80


# ---------------------------------------------------------------------------
# Voice 5: Bold, Warm Sega Arcade Synth-Brass Section (Model 2/3 & Tekken Hits!)
# ---------------------------------------------------------------------------

def synth_sega_brass_stereo(notes: list[int], dur_s: float, rng: np.random.Generator,
                            vel: float = 1.0, stab: bool = False) -> tuple[np.ndarray, np.ndarray]:
	rel = 0.08 if stab else 0.16
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	vib = 1.0 + (0.0 if stab else 0.004 * np.clip((t - 0.14) / 0.15, 0.0, 1.0) * np.sin(2.0 * math.pi * 5.2 * t))

	dets = (-12.0, -6.5, -2.0, +2.0, +6.5, +12.0)
	pans = (-0.82, -0.45, -0.15, +0.15, +0.45, +0.82)
	mix_l = np.zeros(n, dtype=np.float64)
	mix_r = np.zeros(n, dtype=np.float64)

	for midi in notes:
		f0 = midi_hz(midi)
		for det, pan in zip(dets, pans):
			f = f0 * (2.0 ** (det / 1200.0)) * vib
			ph = np.cumsum(f) / SR + rng.uniform(0.0, 1.0)
			osc = bandlimited_saw(ph, f)
			gl, gr = pan_gains(pan)
			mix_l += osc * gl
			mix_r += osc * gr
	norm = max(1.0, len(notes) * len(dets) * 0.65)
	mix_l /= norm
	mix_r /= norm

	if stab:
		fc = 740.0 + 2100.0 * np.exp(-t / 0.070)
	else:
		fc = 950.0 + 1750.0 * (1.0 - np.exp(-t / 0.025)) * np.exp(-t / 0.22)
	bl = hp2(dynamic_resonant_lp(mix_l, fc, q=1.15, poles=2), 130.0, 0.7)
	br = hp2(dynamic_resonant_lp(mix_r, fc, q=1.15, poles=2), 130.0, 0.7)
	env = adsr(n, dur_n, 0.008 if stab else 0.018, 0.11, 0.76, rel)
	bl = np.tanh(bl * 1.55) * env * vel
	br = np.tanh(br * 1.55) * env * vel
	fade = np.clip((n - np.arange(n)) / (0.014 * SR), 0.0, 1.0)
	return bl * fade, br * fade


# ---------------------------------------------------------------------------
# Voice 6: Dark Castle Cello & Spiccato Strings (Tekken 5 Moonlit/Castle Fury!)
# ---------------------------------------------------------------------------

def synth_castle_strings_stereo(notes: list[int], dur_s: float, rng: np.random.Generator,
                                vel: float = 1.0, spiccato: bool = False) -> tuple[np.ndarray, np.ndarray]:
	rel = 0.08 if spiccato else 0.22
	n = int((dur_s + rel) * SR)
	dur_n = int(dur_s * SR)
	t = np.arange(n, dtype=np.float64) / SR
	vib = 1.0 + (0.0025 if spiccato else 0.006) * np.clip((t - 0.08) / 0.12, 0.0, 1.0) * np.sin(2.0 * math.pi * 5.4 * t)

	dets = (-8.5, -3.5, 0.0, +3.5, +8.5)
	pans = (-0.75, -0.35, 0.0, +0.35, +0.75)
	mix_l = np.zeros(n, dtype=np.float64)
	mix_r = np.zeros(n, dtype=np.float64)

	for midi in notes:
		f0 = midi_hz(midi)
		for det, pan in zip(dets, pans):
			f = f0 * (2.0 ** (det / 1200.0)) * vib
			ph = np.cumsum(f) / SR + rng.uniform(0.0, 1.0)
			osc = bandlimited_saw(ph, f)
			gl, gr = pan_gains(pan)
			mix_l += osc * gl
			mix_r += osc * gr
	norm = max(1.0, len(notes) * len(dets) * 0.62)
	mix_l /= norm
	mix_r /= norm

	def string_body(f: np.ndarray) -> np.ndarray:
		hp = svf_hp_response(f, 145.0, 0.7)
		lp = svf_lp_response(f, 2900.0 if spiccato else 2600.0, 0.72)
		body = 1.0 + 0.62 * svf_bp_response(f, 420.0, 1.2) + 0.42 * svf_bp_response(f, 1450.0, 1.3)
		return hp * lp * body

	sl = fft_filter(mix_l, string_body)
	sr = fft_filter(mix_r, string_body)
	if spiccato:
		rosin = bp2(rng.uniform(-1.0, 1.0, n), 1900.0, 1.4) * np.exp(-t / 0.013) * 0.14
		sl += rosin
		sr += rosin
	env = adsr(n, dur_n, 0.008 if spiccato else 0.050, 0.085 if spiccato else 0.18, 0.52 if spiccato else 0.85, rel)
	fade = np.clip((n - np.arange(n)) / (0.015 * SR), 0.0, 1.0)
	return sl * env * fade * vel, sr * env * fade * vel


# ---------------------------------------------------------------------------
# Circular Stereo Effects & Arcade Mastering
# ---------------------------------------------------------------------------

def circular_stereo_delay(stereo: np.ndarray, delay_l: int, delay_r: int, fb: float = 0.28, repeats: int = 3) -> np.ndarray:
	out = np.zeros_like(stereo)
	l, r = stereo[:, 0], stereo[:, 1]
	for k in range(1, repeats + 1):
		g = fb ** k
		if k % 2 == 1:
			out[:, 0] += np.roll(r, delay_l * k) * g
			out[:, 1] += np.roll(l, delay_r * k) * g
		else:
			out[:, 0] += np.roll(l, delay_l * k) * g
			out[:, 1] += np.roll(r, delay_r * k) * g
	out[:, 0] = lp2(out[:, 0], 2350.0, 0.7)
	out[:, 1] = lp2(out[:, 1], 2350.0, 0.7)
	return out


def circular_stone_reverb(stereo: np.ndarray, wet: float = 0.22) -> np.ndarray:
	taps = [
		(int(0.027 * SR), 0.34, 0.24),
		(int(0.051 * SR), 0.24, 0.32),
		(int(0.087 * SR), 0.21, 0.18),
		(int(0.133 * SR), 0.15, 0.17),
		(int(0.193 * SR), 0.10, 0.11),
		(int(0.269 * SR), 0.07, 0.06),
	]
	rev = np.zeros_like(stereo)
	for d, gl, gr in taps:
		r0 = np.roll(stereo[:, 0], d)
		r1 = np.roll(stereo[:, 1], d)
		rev[:, 0] += r0 * gl + r1 * (gr * 0.38)
		rev[:, 1] += r1 * gr + r0 * (gl * 0.38)
	rev[:, 0] = hp2(lp2(rev[:, 0], 2700.0, 0.7), 180.0, 0.7)
	rev[:, 1] = hp2(lp2(rev[:, 1], 2700.0, 0.7), 180.0, 0.7)
	return stereo + rev * wet


def make_sidechain_curve(total_samples: int, step_samples: int, kick_steps: list[int], depth: float = 0.32) -> np.ndarray:
	env = np.ones(total_samples, dtype=np.float64)
	n_rel = int(0.15 * SR)
	t = np.arange(n_rel, dtype=np.float64) / SR
	duck = 1.0 - depth * np.exp(-t / 0.052)
	for st in kick_steps:
		i0 = (st * step_samples) % total_samples
		if i0 + n_rel <= total_samples:
			env[i0:i0 + n_rel] = np.minimum(env[i0:i0 + n_rel], duck)
		else:
			first = total_samples - i0
			env[i0:] = np.minimum(env[i0:], duck[:first])
			rem = n_rel - first
			env[:rem] = np.minimum(env[:rem], duck[first:first + rem])
	return env


def master_stereo(buf: np.ndarray, target_rms: float = 0.255) -> np.ndarray:
	"""Heavy arcade cabinet mastering: chest-punching low end, controlled warm mids, silky top."""
	buf = buf - np.mean(buf, axis=0, keepdims=True)

	def master_eq(f: np.ndarray) -> np.ndarray:
		hp = svf_hp_response(f, 34.0, 0.707)
		low_punch = 1.0 + 0.22 * svf_bp_response(f, 82.0, 0.9)
		warm_body = 1.0 + 0.12 * svf_bp_response(f, 220.0, 1.0)
		tame = 1.0 - 0.12 * svf_bp_response(f, 3200.0, 1.1)
		air = 1.0 + 0.15 * svf_bp_response(f, 7600.0, 0.8)
		return hp * low_punch * warm_body * tame * air

	buf[:, 0] = fft_filter(buf[:, 0], master_eq)
	buf[:, 1] = fft_filter(buf[:, 1], master_eq)

	rms = float(np.sqrt(np.mean(buf * buf)) + 1e-9)
	buf = buf * (target_rms / rms)
	buf = np.tanh(buf * 1.15) / math.tanh(1.15)
	peak = float(np.max(np.abs(buf)) + 1e-9)
	if peak > 0.95:
		buf = buf * (0.95 / peak)

	seam = 32
	for ch in range(2):
		jump = buf[0, ch] - buf[-1, ch]
		if abs(jump) > 1e-5:
			ramp = np.linspace(0.5, 0.0, seam)
			buf[:seam, ch] -= jump * ramp
			buf[-seam:, ch] += jump * ramp[::-1]

	return np.clip(np.round(buf * 32767.0), -32768, 32767).astype(np.int16)


# ---------------------------------------------------------------------------
# Composition: "IRON CITADEL" — 32 Bars @ 144 BPM (53.33s Seamless Loop)
# ---------------------------------------------------------------------------

def compose_grand_castle() -> np.ndarray:
	rng = np.random.default_rng(19970320)
	bpm = 144.0
	step_samples = int(round(SR * 60.0 / bpm / 4.0))
	step_s = step_samples / SR
	bars = 32  # 53.33s (>= 40s test requirement)
	total_samples = bars * 16 * step_samples

	bus_drums = np.zeros((total_samples, 2), dtype=np.float64)
	bus_bass = np.zeros((total_samples, 2), dtype=np.float64)
	bus_guitars = np.zeros((total_samples, 2), dtype=np.float64)
	bus_lead = np.zeros((total_samples, 2), dtype=np.float64)
	bus_brass = np.zeros((total_samples, 2), dtype=np.float64)
	bus_strings = np.zeros((total_samples, 2), dtype=np.float64)
	bus_acid = np.zeros((total_samples, 2), dtype=np.float64)

	kit = make_tekken_kit(rng)

	Em  = (40, [52, 55, 59, 64])
	D   = (38, [50, 54, 57, 62])
	C   = (36, [48, 52, 55, 60])
	G   = (43, [50, 55, 59, 62])
	DFs = (42, [50, 54, 57, 62])
	Am  = (45, [52, 57, 60, 64])
	B7  = (35, [51, 54, 57, 59])
	B7h = (47, [51, 54, 57, 59])
	Fph = (41, [53, 57, 60, 65])

	bar_harmony: list[list[tuple[int, int, int, list[int]]]] = [
		# INTRO / HEAVY RIFF LAUNCH (Bars 0-3)
		[(0, 16, *Em)],
		[(0, 16, *Em)],
		[(0, 8, *C), (8, 8, *D)],
		[(0, 8, *Em), (8, 8, *B7h)],

		# SECTION A: MAIN FIGHTING THEME (Bars 4-11) — Call & Response!
		[(0, 16, *Em)],
		[(0, 16, *D)],
		[(0, 16, *C)],
		[(0, 16, *B7)],
		[(0, 16, *Em)],
		[(0, 16, *G)],
		[(0, 16, *Am)],
		[(0, 16, *B7h)],

		# SECTION B: "WANT TO FIGHT" ANTHEMIC CHORUS (Bars 12-19)
		[(0, 16, *C)],
		[(0, 16, *D)],
		[(0, 16, *Em)],
		[(0, 8, *G), (8, 8, *DFs)],
		[(0, 16, *C)],
		[(0, 16, *D)],
		[(0, 6, *Em), (6, 4, *D), (10, 6, *C)],
		[(0, 16, *B7h)],

		# SECTION C: TEKKEN ACID-BREAKBEAT CASTLE BREAKDOWN (Bars 20-23)
		[(0, 16, *Em)],
		[(0, 16, *Fph)],
		[(0, 16, *Em)],
		[(0, 8, *Fph), (8, 8, *B7h)],

		# SECTION D: FINAL CLIMAX — GUITAR + SEGA LEAD + CASTLE STRINGS (Bars 24-31)
		[(0, 16, *Em)],
		[(0, 16, *D)],
		[(0, 16, *C)],
		[(0, 16, *B7)],
		[(0, 16, *C)],
		[(0, 16, *D)],
		[(0, 8, *Am), (8, 8, *C)],
		[(0, 16, *B7h)],
	]

	def chord_at(bar: int, step_in_bar: int) -> tuple[int, list[int]]:
		for s0, ln, root, voicing in bar_harmony[bar]:
			if s0 <= step_in_bar < s0 + ln:
				return root, voicing
		return bar_harmony[bar][-1][2], bar_harmony[bar][-1][3]

	# =========================================================================
	# 1. DRUMS + TRANSITION RISERS — Explosive Tekken Breakbeat & Rock Kit!
	# =========================================================================
	kick_steps_all: list[int] = []

	# Sweeping reverse-cymbal noise risers leading into big drops (Bars 4, 12, 24, and loop Bar 0!)
	for target_bar, dur_steps, g in ((4, 12, 0.36), (12, 16, 0.44), (24, 16, 0.50), (32, 12, 0.42)):
		rl, rr = synth_noise_riser_stereo(dur_steps * step_s, rng)
		start_st = (target_bar * 16 - dur_steps) % (bars * 16)
		add_wrapped_stereo(bus_drums, start_st * step_samples, rl, rr, gain=g)

	for b in range(bars):
		s = b * 16
		if b in (0, 4, 12, 24):
			add_wrapped_stereo(bus_drums, s * step_samples, *kit["C"], gain=0.66)
		if b in (0, 12, 24):
			add_wrapped_stereo(bus_drums, s * step_samples, *kit["ANV"], gain=0.55)
		elif b in (8, 16, 20, 28):
			add_wrapped_stereo(bus_drums, s * step_samples, *kit["C"], gain=0.46)

		if b == 23:
			for st in (0, 4, 8, 10, 12, 13, 14, 15):
				add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["K"], gain=0.94 if st < 12 else 0.82)
				kick_steps_all.append(s + st)
			for st, g in ((4, 0.90), (8, 0.74), (10, 0.80), (11, 0.74), (12, 0.88), (13, 0.94), (14, 1.00), (15, 1.08)):
				add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["S"], gain=g)
				add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["CP"], gain=g * 0.48)
			continue

		if b in (3, 11, 19, 31):
			fill = [
				(0, "K", 1.04), (3, "K", 0.84), (4, "S", 1.00), (6, "K", 0.88),
				(8, "S", 0.96), (9, "SG", 0.60), (10, "T1", 0.94), (11, "T1", 0.84),
				(12, "T2", 0.98), (13, "T2", 0.88), (14, "T3", 1.02), (15, "S", 1.08),
			]
			if b == 31:
				fill = [
					(0, "K", 1.06), (2, "K", 0.88), (4, "S", 1.04), (6, "T1", 0.94),
					(8, "T1", 0.96), (9, "T2", 0.94), (10, "T2", 0.98), (11, "T3", 0.98),
					(12, "S", 1.02), (13, "K", 0.96), (14, "S", 1.06), (15, "S", 1.10),
				]
			for st, kname, g in fill:
				add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit[kname], gain=g)
				if kname == "K":
					kick_steps_all.append(s + st)
				if kname == "S" and st in (4, 14, 15):
					add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["CP"], gain=g * 0.48)
			continue

		is_intro = b < 4
		is_chorus = 12 <= b < 20
		is_break = 20 <= b < 23
		is_climax = b >= 24

		if is_break:
			kicks = [(0, 1.04), (3, 0.82), (10, 0.98)]
			if b == 22:
				kicks += [(6, 0.80), (14, 0.84)]
			snares = [(4, 1.00), (12, 1.02)]
			ghosts = [(7, 0.62), (9, 0.68), (15, 0.64)]
		elif is_chorus or is_climax:
			kicks = [(0, 1.06), (3, 0.78), (6, 0.88), (8, 1.02), (10, 0.94)]
			if is_climax and b % 2 == 1:
				kicks.append((14, 0.90))
			snares = [(4, 1.04), (12, 1.06)]
			ghosts = [(7, 0.56), (9, 0.62), (15, 0.58)] if b % 2 == 0 else [(7, 0.58), (11, 0.52), (15, 0.66)]
		elif is_intro:
			kicks = [(0, 1.06), (3, 0.86), (6, 0.92), (8, 1.02), (11, 0.82)]
			snares = [(4, 1.00), (12, 1.04)]
			ghosts = [(9, 0.56), (15, 0.60)]
		else:
			kicks = [(0, 1.04), (3, 0.84), (6, 0.88), (10, 0.98)]
			if b >= 8:
				kicks.append((8, 0.92))
			snares = [(4, 1.02), (12, 1.04)]
			ghosts = [(7, 0.58), (9, 0.64), (15, 0.58)]

		for st, g in kicks:
			add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["K"], gain=g)
			kick_steps_all.append(s + st)
		for st, g in snares:
			add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["S"], gain=g)
			if is_chorus or is_climax:
				add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["CP"], gain=0.46)
		for st, g in ghosts:
			add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit["SG"], gain=g)

		for st in range(16):
			pos = (s + st) * step_samples
			if st == 14 and b % 2 == 1 and not is_break:
				add_wrapped_stereo(bus_drums, pos, *kit["O"], gain=0.46)
			elif st in (2, 10) and (is_chorus or is_climax):
				add_wrapped_stereo(bus_drums, pos, *kit["O"], gain=0.34)
			elif st % 2 == 0:
				add_wrapped_stereo(bus_drums, pos, *kit["H"], gain=0.48 if st % 4 == 0 else 0.34)
			else:
				add_wrapped_stereo(bus_drums, pos, *kit["H2"], gain=0.26 if (is_chorus or is_climax or is_break) else 0.18)

		if b in (7, 15, 27):
			for st, kn, g in ((13, "T1", 0.84), (14, "T2", 0.90), (15, "T3", 0.96)):
				add_wrapped_stereo(bus_drums, (s + st) * step_samples, *kit[kn], gain=g)

	bus_drums = bus_drums * 0.70 + np.tanh(bus_drums * 1.95) * 0.40

	# =========================================================================
	# 2. BASS — Massive Club-Rock Punch Bass + Dark Reese Tension Swells
	# =========================================================================
	for b in range(bars):
		s = b * 16
		if 20 <= b <= 23:
			if b == 23:
				pat = [(0, 41, 2.0, True, None), (2, 41, 1.5, False, None), (4, 41, 2.0, True, None), (6, 41, 1.5, False, None),
				       (8, 47, 1.8, True, None), (10, 47, 1.5, True, None), (12, 47, 1.0, True, None), (13, 47, 1.0, True, None),
				       (14, 47, 1.0, True, None), (15, 47, 1.0, True, None)]
			else:
				r = 40 if b % 2 == 0 else 41
				pat = [
					(0, r, 2.5, True, None), (3, r + 12, 1.5, True, r), (6, r, 1.8, False, None),
					(8, r, 1.6, False, None), (10, r + 7, 1.8, True, None), (12, r, 1.6, False, None),
					(14, r + 12, 1.8, True, r + 10),
				]
			for off, note, ln, acc, sl in pat:
				sig = synth_tekken_bass(note, ln * step_s * 0.92, vel=1.0 if acc else 0.86, accent=acc, slide_from=sl)
				add_panned(bus_bass, (s + off) * step_samples, sig, gain=0.62, pan=0.0)
			if b in (20, 21):
				rl, rr = synth_reese_swell(40 if b == 20 else 41, 14.0 * step_s, vel=0.84)
				add_wrapped_stereo(bus_bass, s * step_samples, rl, rr, gain=0.24)
			continue

		if b in (0, 1):
			riff_b = (
				[(0, 40, 2.4, True, None), (3, 43, 2.4, True, None), (6, 45, 1.8, True, None),
				 (8, 47, 2.6, True, 45), (11, 45, 1.0, False, None), (12, 43, 1.8, True, None), (14, 42, 1.8, True, None)]
				if b == 0 else
				[(0, 40, 2.4, True, None), (3, 43, 2.4, True, None), (6, 47, 1.8, True, None),
				 (8, 50, 2.6, True, 47), (11, 47, 1.0, False, None), (12, 45, 1.8, True, None), (14, 43, 1.8, True, None)]
			)
			for off, note, ln, acc, sl in riff_b:
				sig = synth_tekken_bass(note, ln * step_s * 0.92, vel=1.0 if acc else 0.88, accent=acc, slide_from=sl)
				add_panned(bus_bass, (s + off) * step_samples, sig, gain=0.66, pan=0.0)
			continue

		next_root = bar_harmony[(b + 1) % bars][0][2]
		for st in range(0, 16, 2):
			root, _ = chord_at(b, st)
			r = root
			oct_up = r + 12
			fifth = r + 7 if (r + 7) <= 52 else r - 5
			acc = st in (0, 6, 8, 14)
			if st == 14:
				note = next_root - 1 if next_root > r else (next_root + 2 if next_root < r else fifth)
				note = max(35, min(52, note))
				sl = r
			elif st in (2, 10):
				note = oct_up
				sl = None
			elif st == 6:
				note = oct_up if (b >= 12) else fifth
				sl = r
			else:
				note = r
				sl = None
			sig = synth_tekken_bass(note, 1.85 * step_s, vel=1.0 if st % 4 == 0 else 0.86, accent=acc, slide_from=sl)
			add_panned(bus_bass, (s + st) * step_samples, sig, gain=0.58, pan=0.0)
			if st in (2, 10) and (b >= 12 or b == 2):
				sig16 = synth_tekken_bass(r, 0.90 * step_s, vel=0.80, accent=False)
				add_panned(bus_bass, (s + st + 1) * step_samples, sig16, gain=0.50, pan=0.0)

	# =========================================================================
	# 3. DOUBLE-TRACKED KARPLUS-STRONG DISTORTED RHYTHM ELECTRIC GUITARS!
	# =========================================================================
	for b in range(bars):
		s = b * 16
		if b in (20, 21):
			continue
		if b == 22:
			for off, ln, mut, v in ((0, 2.5, False, 1.0), (3, 1.2, True, 0.88), (6, 2.0, False, 0.98),
			                        (8, 1.2, True, 0.86), (10, 1.2, True, 0.88), (12, 2.5, False, 1.04)):
				gl, gr = synth_guitar_power_stereo(40, ln * step_s, rng, vel=v, muted=mut)
				add_wrapped_stereo(bus_guitars, (s + off) * step_samples, gl, gr, gain=0.56)
			continue
		if b == 23:
			for off, r, ln, mut, v in (
				(0, 41, 2.0, False, 1.0), (2, 41, 1.0, True, 0.88), (3, 41, 1.0, True, 0.88),
				(4, 41, 2.0, False, 1.0), (6, 41, 1.0, True, 0.90), (7, 41, 1.0, True, 0.90),
				(8, 47, 1.8, False, 1.04), (10, 47, 1.8, False, 1.04), (12, 47, 3.8, False, 1.08),
			):
				gl, gr = synth_guitar_power_stereo(r, ln * step_s, rng, vel=v, muted=mut)
				add_wrapped_stereo(bus_guitars, (s + off) * step_samples, gl, gr, gain=0.58)
			continue

		if b in (0, 1):
			# Intro crushing metal/arcade fighting power-chord riff!
			riff_g = (
				[(0, 40, 2.6, False, 1.06), (2, 40, 0.9, True, 0.84), (3, 43, 2.6, False, 1.02),
				 (6, 45, 1.8, False, 1.02), (8, 47, 2.8, False, 1.06), (11, 45, 1.0, True, 0.88),
				 (12, 43, 1.8, False, 1.02), (14, 42, 1.8, False, 1.02)]
				if b == 0 else
				[(0, 40, 2.6, False, 1.06), (2, 40, 0.9, True, 0.84), (3, 43, 2.6, False, 1.02),
				 (6, 47, 1.8, False, 1.04), (8, 50, 2.8, False, 1.06), (11, 47, 1.0, True, 0.88),
				 (12, 45, 1.8, False, 1.02), (14, 43, 1.8, False, 1.02)]
			)
			for off, r, ln, mut, v in riff_g:
				gl, gr = synth_guitar_power_stereo(r, ln * step_s, rng, vel=v, muted=mut)
				add_wrapped_stereo(bus_guitars, (s + off) * step_samples, gl, gr, gain=0.62)
			continue

		is_big = (12 <= b < 20) or (b >= 24)
		if b == 18:
			hits = [(0, 40, 5.5, False, 1.08), (6, 38, 3.6, False, 1.06), (10, 48, 5.5, False, 1.08)]
		elif b in (11, 19, 31):
			hits = [(0, 47, 3.4, False, 1.06), (4, 47, 1.0, True, 0.88), (5, 47, 1.0, True, 0.88),
			        (6, 47, 1.8, False, 1.04), (8, 47, 3.4, False, 1.06), (12, 47, 3.6, False, 1.10)]
		elif is_big:
			hits = []
			for st, ln, mut, v in (
				(0, 2.8, False, 1.06), (3, 1.0, True, 0.88), (4, 1.8, True, 0.90), (6, 1.8, False, 1.02),
				(8, 2.8, False, 1.04), (11, 1.0, True, 0.88), (12, 1.8, True, 0.92), (14, 1.8, False, 1.02),
			):
				r, _ = chord_at(b, st)
				gr_root = r if r >= 38 else r + 12
				hits.append((st, gr_root, ln, mut, v))
		else:
			hits = []
			for st, ln, mut, v in (
				(0, 2.6, False, 1.02), (3, 1.0, True, 0.88), (4, 1.0, True, 0.86), (5, 1.0, True, 0.84),
				(6, 1.8, False, 1.00), (8, 1.0, True, 0.88), (9, 1.0, True, 0.84), (10, 2.0, False, 1.00),
				(12, 1.0, True, 0.88), (13, 1.0, True, 0.86), (14, 1.8, False, 1.00),
			):
				r, _ = chord_at(b, st)
				gr_root = r if r >= 38 else r + 12
				hits.append((st, gr_root, ln, mut, v))

		for off, r, ln, mut, v in hits:
			gl, gr = synth_guitar_power_stereo(r, ln * step_s, rng, vel=v, muted=mut)
			add_wrapped_stereo(bus_guitars, (s + off) * step_samples, gl, gr, gain=0.54 if is_big else 0.50)

	# =========================================================================
	# 4. TEKKEN 3 SWEEPING TB-303 ACID RIFF
	# =========================================================================
	acid_events: list[tuple[float, int, float, float, bool]] = []
	for b in range(bars):
		s = b * 16
		if b < 2:
			continue
		if 20 <= b <= 23:
			if b % 2 == 0:
				seq = [
					(0, 52, 1.0, 1.0, True), (1, 52, 0.8, 0.72, False), (2, 55, 0.9, 0.85, False), (3, 52, 1.0, 0.96, True),
					(4, 59, 1.0, 0.94, False), (5, 52, 0.8, 0.70, False), (6, 55, 1.0, 1.00, True), (7, 54, 0.8, 0.76, False),
					(8, 52, 1.0, 0.98, True), (9, 52, 0.8, 0.70, False), (10, 59, 1.0, 0.98, True), (11, 57, 0.8, 0.78, False),
					(12, 55, 1.0, 0.92, False), (13, 54, 0.8, 0.76, False), (14, 52, 1.0, 1.00, True), (15, 50, 0.8, 0.80, False),
				]
			elif b == 21:
				seq = [
					(0, 53, 1.0, 1.0, True), (1, 53, 0.8, 0.72, False), (2, 57, 0.9, 0.88, False), (3, 53, 1.0, 0.96, True),
					(4, 60, 1.0, 0.96, False), (5, 53, 0.8, 0.72, False), (6, 57, 1.0, 1.00, True), (7, 55, 0.8, 0.76, False),
					(8, 53, 1.0, 0.98, True), (9, 52, 0.8, 0.74, False), (10, 60, 1.0, 0.98, True), (11, 59, 0.8, 0.78, False),
					(12, 57, 1.0, 0.94, False), (13, 55, 0.8, 0.76, False), (14, 53, 1.0, 1.00, True), (15, 52, 0.8, 0.82, False),
				]
			else:
				seq = [
					(0, 53, 1.0, 1.0, True), (1, 57, 0.9, 0.84, False), (2, 60, 1.0, 0.96, True), (3, 57, 0.9, 0.82, False),
					(4, 53, 1.0, 1.0, True), (5, 57, 0.9, 0.86, False), (6, 60, 1.0, 1.00, True), (7, 64, 0.9, 0.92, True),
					(8, 59, 1.0, 1.0, True), (9, 63, 0.9, 0.92, False), (10, 66, 1.0, 1.00, True), (11, 63, 0.9, 0.92, False),
					(12, 66, 1.0, 1.0, True), (13, 69, 0.9, 0.96, True), (14, 71, 1.0, 1.00, True), (15, 75, 1.0, 1.00, True),
				]
			for off, m, ln, v, acc in seq:
				acid_events.append((s + off, m, ln, v * 1.18, acc))
		else:
			pat_idx = [0, 0, 2, 1, 3, 1, 2, 0]
			for k, idx in enumerate(pat_idx):
				st = k * 2
				_, voicing = chord_at(b, st)
				note = voicing[idx]
				acc = st in (0, 6, 10, 14)
				acid_events.append((s + st, note, 1.25, 0.82 if acc else 0.50, acc))
				if b >= 12 and st in (2, 10):
					acid_events.append((s + st + 1, voicing[(idx + 1) % 4], 0.85, 0.45, False))

	def acid_macro(step_pos: float) -> float:
		bar_f = step_pos / 16.0
		if 20.0 <= bar_f < 24.0:
			return 0.92 + 1.18 * ((bar_f - 20.0) / 4.0) ** 1.25
		if 12.0 <= bar_f < 20.0 or bar_f >= 24.0:
			return 1.14 + 0.24 * math.sin(2.0 * math.pi * bar_f / 8.0)
		return 0.85 + 0.26 * math.sin(2.0 * math.pi * bar_f / 8.0)

	acid_mono = synth_acid_line(acid_events, total_samples, step_samples, acid_macro)
	bus_acid[:, 0] = acid_mono * 0.90 + np.roll(acid_mono, 3 * step_samples) * 0.24
	bus_acid[:, 1] = np.roll(acid_mono, int(0.008 * SR)) * 0.90 + np.roll(acid_mono, 2 * step_samples) * 0.24

	# =========================================================================
	# 5. HERO LEAD — Organic Karplus-Strong Guitar + Sega Supersaw Chorus Doubling!
	# Punchy call-and-response phrases with real rhythmic pockets so riffs SLAM!
	# Each tuple: (bar, step, midi_note, length_steps, vel, bend_semitones, double_sega_lead)
	# =========================================================================
	lead_notes: list[tuple[int, float, int, float, float, float, bool]] = [
		# --- INTRO LAUNCH (Bars 2-3; Bars 0-1 let crushing guitar/brass riff hit raw!) ---
		(2, 0, 60, 2.5, 0.96, 0.0, False), (2, 3, 59, 1.3, 0.88, 0.0, False), (2, 6, 60, 1.8, 0.96, 0.0, False),
		(2, 8, 62, 2.5, 1.00, 1.0, False), (2, 11, 60, 1.3, 0.88, 0.0, False), (2, 14, 62, 1.8, 1.00, 0.0, False),
		(3, 0, 64, 5.0, 1.06, 2.0, True),  (3, 6, 62, 1.6, 0.96, 0.0, False), (3, 8, 59, 3.0, 1.00, 0.0, True),
		(3, 12, 63, 1.6, 1.02, 0.0, True), (3, 14, 66, 1.8, 1.06, 0.0, True),

		# --- SECTION A (Bars 4-11): FIERCE CALL-AND-RESPONSE FIGHTING HOOK! ---
		# Phrase 1 (4-7): Guitar calls -> steps 12-15 of Bar 5 leave pocket for Brass answer!
		(4, 0, 64, 2.5, 1.04, 0.0, False), (4, 3, 67, 2.5, 1.02, 0.0, False), (4, 6, 69, 1.8, 1.02, 0.0, False),
		(4, 8, 71, 3.6, 1.08, 2.0, True),  (4, 14, 67, 1.6, 0.94, 0.0, False),
		(5, 0, 66, 2.5, 1.02, 0.0, False), (5, 3, 69, 2.2, 1.02, 0.0, False), (5, 6, 71, 1.8, 1.04, 0.0, False),
		(5, 8, 69, 3.2, 1.00, 0.0, False),  # <-- Bar 5 steps 12-15 open for brass hit answer!
		(6, 0, 67, 2.5, 1.02, 0.0, False), (6, 3, 66, 1.8, 0.96, 0.0, False), (6, 6, 64, 1.8, 0.98, 0.0, False),
		(6, 8, 60, 1.8, 0.94, 0.0, False), (6, 10, 64, 1.8, 0.98, 0.0, False), (6, 12, 67, 3.4, 1.04, 1.0, True),
		(7, 0, 66, 4.8, 1.06, 1.0, True),  (7, 8, 66, 1.6, 0.98, 0.0, False), (7, 10, 63, 1.8, 0.98, 0.0, False),
		(7, 12, 59, 1.8, 0.96, 0.0, False), (7, 14, 63, 1.8, 1.02, 0.0, False),

		# Phrase 2 (8-11): Climbs higher & bolder!
		(8, 0, 64, 2.5, 1.04, 0.0, False), (8, 3, 67, 2.5, 1.02, 0.0, False), (8, 6, 71, 1.8, 1.06, 0.0, False),
		(8, 8, 76, 4.0, 1.10, 2.0, True),  (8, 14, 74, 1.6, 1.00, 0.0, False),
		(9, 0, 74, 2.5, 1.06, 1.0, True),  (9, 3, 72, 1.8, 0.98, 0.0, False), (9, 6, 71, 1.8, 1.00, 0.0, False),
		(9, 8, 67, 3.4, 1.00, 0.0, False),  # <-- Bar 9 steps 12-15 open for brass hit answer!
		(10, 0, 72, 2.5, 1.04, 0.0, False), (10, 3, 71, 1.8, 0.98, 0.0, False), (10, 6, 69, 1.8, 0.98, 0.0, False),
		(10, 8, 64, 1.8, 0.96, 0.0, False), (10, 10, 69, 1.8, 1.00, 0.0, False), (10, 12, 72, 3.4, 1.06, 1.0, True),
		(11, 0, 71, 4.8, 1.08, 1.0, True), (11, 6, 69, 1.6, 0.98, 0.0, False), (11, 8, 71, 1.6, 1.04, 0.0, True),
		(11, 10, 75, 1.8, 1.06, 0.0, True), (11, 12, 71, 3.4, 1.06, 0.0, True),

		# --- SECTION B (Bars 12-19): "WANT TO FIGHT" SEGA/TEKKEN ANTHEM CHORUS! ---
		(12, 0, 76, 5.2, 1.08, 2.0, True), (12, 6, 74, 1.8, 1.00, 0.0, True), (12, 8, 72, 3.6, 1.06, 0.0, True),
		(12, 14, 72, 1.8, 1.02, 0.0, True),
		(13, 0, 74, 5.2, 1.06, 1.0, True), (13, 6, 72, 1.8, 1.00, 0.0, True), (13, 8, 69, 3.6, 1.02, 0.0, True),
		(13, 12, 74, 3.4, 1.06, 1.0, True),
		(14, 0, 76, 2.5, 1.08, 0.0, True), (14, 3, 74, 2.5, 1.02, 0.0, True), (14, 6, 71, 1.8, 1.02, 0.0, True),
		(14, 8, 76, 5.2, 1.10, 2.0, True), (14, 14, 74, 1.6, 1.00, 0.0, True),
		(15, 0, 71, 2.5, 1.02, 0.0, True), (15, 3, 67, 2.5, 0.98, 0.0, True), (15, 6, 71, 1.8, 1.00, 0.0, True),
		(15, 8, 69, 3.8, 1.02, 0.0, True), (15, 14, 69, 1.8, 1.00, 0.0, False),

		(16, 0, 72, 2.5, 1.04, 0.0, True), (16, 3, 71, 2.5, 1.00, 0.0, True), (16, 6, 67, 1.8, 0.98, 0.0, True),
		(16, 8, 76, 3.6, 1.10, 2.0, True), (16, 12, 74, 1.8, 1.02, 0.0, True), (16, 14, 72, 1.8, 1.00, 0.0, True),
		(17, 0, 74, 3.6, 1.06, 1.0, True), (17, 4, 69, 1.8, 0.98, 0.0, True), (17, 6, 74, 1.8, 1.02, 0.0, True),
		(17, 8, 76, 3.6, 1.10, 2.0, True), (17, 12, 74, 3.4, 1.04, 0.0, True),
		(18, 0, 71, 3.6, 1.06, 0.0, True), (18, 4, 69, 1.8, 1.00, 0.0, True), (18, 6, 67, 1.8, 1.00, 0.0, True),
		(18, 8, 69, 3.4, 1.04, 0.0, True), (18, 12, 67, 3.4, 1.02, 0.0, True),
		(19, 0, 66, 2.5, 1.04, 0.0, True), (19, 3, 71, 2.5, 1.04, 0.0, True), (19, 6, 75, 1.8, 1.08, 1.0, True),
		(19, 8, 71, 3.8, 1.04, 0.0, True), (19, 14, 63, 1.8, 0.98, 0.0, False),

		# --- SECTION C (Bars 20-23): Pure Tekken acid-breakbeat in 20-21, guitar rips back in 22-23! ---
		(22, 0, 64, 3.2, 1.04, 1.0, False), (22, 6, 65, 1.8, 1.04, 0.0, False), (22, 8, 64, 1.8, 1.00, 0.0, False),
		(22, 10, 67, 1.8, 1.02, 0.0, False), (22, 12, 71, 3.4, 1.06, 1.0, True),
		(23, 0, 72, 3.2, 1.06, 0.0, True), (23, 4, 71, 1.8, 1.02, 0.0, True), (23, 6, 69, 1.8, 1.02, 0.0, True),
		(23, 8, 71, 1.8, 1.06, 0.0, True), (23, 10, 75, 1.8, 1.08, 0.0, True), (23, 12, 75, 3.6, 1.10, 1.0, True),

		# --- SECTION D (Bars 24-31): FINAL CLIMAX SHREDDING GUITAR + SEGA SUPERSAW DUEL! ---
		(24, 0, 76, 2.5, 1.06, 0.0, True), (24, 3, 79, 2.5, 1.04, 0.0, True), (24, 6, 76, 1.8, 1.02, 0.0, True),
		(24, 8, 81, 3.6, 1.10, 2.0, True), (24, 12, 79, 1.8, 1.04, 0.0, True), (24, 14, 76, 1.8, 1.02, 0.0, True),
		(25, 0, 74, 2.5, 1.04, 0.0, True), (25, 3, 76, 2.5, 1.02, 0.0, True), (25, 6, 78, 1.8, 1.06, 0.0, True),
		(25, 8, 74, 3.6, 1.04, 0.0, True),  # <-- Bar 25 steps 12-15 brass slam answer!
		(26, 0, 72, 2.5, 1.06, 0.0, True), (26, 3, 71, 1.8, 1.00, 0.0, True), (26, 6, 67, 1.8, 1.00, 0.0, True),
		(26, 8, 72, 1.8, 1.04, 0.0, True), (26, 10, 74, 1.8, 1.06, 0.0, True), (26, 12, 76, 3.6, 1.10, 2.0, True),
		(27, 0, 75, 4.8, 1.08, 1.0, True), (27, 6, 71, 1.8, 1.02, 0.0, True), (27, 8, 75, 1.8, 1.04, 0.0, True),
		(27, 10, 71, 1.8, 1.02, 0.0, True), (27, 12, 66, 1.8, 1.00, 0.0, True), (27, 14, 71, 1.8, 1.02, 0.0, True),

		(28, 0, 76, 5.2, 1.10, 2.0, True), (28, 6, 74, 1.8, 1.04, 0.0, True), (28, 8, 72, 3.6, 1.06, 0.0, True),
		(28, 12, 71, 1.8, 1.02, 0.0, True), (28, 14, 72, 1.8, 1.04, 0.0, True),
		(29, 0, 74, 5.2, 1.08, 1.0, True), (29, 6, 72, 1.8, 1.02, 0.0, True), (29, 8, 69, 3.6, 1.04, 0.0, True),
		(29, 12, 74, 3.4, 1.08, 2.0, True),
		(30, 0, 72, 3.6, 1.08, 0.0, True), (30, 4, 69, 1.8, 1.02, 0.0, True), (30, 6, 72, 1.8, 1.04, 0.0, True),
		(30, 8, 76, 3.6, 1.10, 2.0, True), (30, 12, 79, 3.4, 1.08, 1.0, True),
		(31, 0, 78, 1.8, 1.08, 0.0, True), (31, 2, 75, 1.8, 1.04, 0.0, True), (31, 4, 71, 1.8, 1.04, 0.0, True),
		(31, 6, 69, 1.8, 1.04, 0.0, True), (31, 8, 67, 1.6, 1.04, 0.0, True), (31, 10, 66, 1.6, 1.06, 0.0, True),
		(31, 12, 63, 1.6, 1.08, 0.0, True), (31, 14, 66, 1.8, 1.10, 0.0, True),
	]

	for b, st, midi, ln, vel, bend, dbl_sega in lead_notes:
		abs_st = int(round((b * 16 + st) * step_samples))
		dur_s = max(0.05, ln * step_s * 0.94)
		sig = synth_guitar_lead(midi, dur_s, rng, vel=vel, bend_semi=bend)
		add_panned(bus_lead, abs_st, sig, gain=0.46, pan=-0.14 if b < 12 else +0.10)
		if dbl_sega:
			sl, sr = synth_sega_hero_lead_stereo(midi, dur_s, rng, vel=vel * 0.85, glide_semi=bend * 0.5)
			add_wrapped_stereo(bus_lead, abs_st, sl, sr, gain=0.25 if b >= 12 else 0.18)
		if b in (12, 13, 14, 16, 17, 24, 28, 29, 30) and ln >= 3.4:
			harm_midi = midi - 4 if (midi % 12 in (4, 7, 11)) else midi - 3
			hsig = synth_guitar_lead(harm_midi, dur_s * 0.95, rng, vel=vel * 0.68, bend_semi=0.0)
			add_panned(bus_lead, abs_st, hsig, gain=0.22, pan=+0.36)

	# =========================================================================
	# 6. SEGA ARCADE SUPERSAW BRASS — Bold Call-and-Response Hits & Chorus Power!
	# =========================================================================
	for b in range(bars):
		s = b * 16
		if b in (20, 21):
			continue
		if b < 4:
			# Iconic Sega Model-3 arcade intro brass punches!
			for st, ln, v in ((0, 2.2, 1.06), (8, 2.6, 1.02)):
				_, voicing = chord_at(b, st)
				bl, br = synth_sega_brass_stereo(voicing[:3], ln * step_s, rng, vel=v, stab=True)
				add_wrapped_stereo(bus_brass, (s + st) * step_samples, bl, br, gain=0.42)
		elif b in (5, 9, 25):
			# Punchy DOUBLE-HIT call-and-response brass answer in the guitar rest pocket (steps 12 & 14)!
			_, voicing = chord_at(b, 0)
			bl0, br0 = synth_sega_brass_stereo(voicing[:3], 1.8 * step_s, rng, vel=0.92, stab=True)
			add_wrapped_stereo(bus_brass, s * step_samples, bl0, br0, gain=0.28)
			for st, ln, v in ((12, 1.6, 1.06), (14, 1.8, 1.10)):
				bl, br = synth_sega_brass_stereo([n + 12 for n in voicing[:3]], ln * step_s, rng, vel=v, stab=True)
				add_wrapped_stereo(bus_brass, (s + st) * step_samples, bl, br, gain=0.42)
		elif 4 <= b < 12:
			for st, ln, v in ((0, 1.8, 0.92), (12, 2.0, 0.96)):
				_, voicing = chord_at(b, st)
				bl, br = synth_sega_brass_stereo(voicing[:3], ln * step_s, rng, vel=v, stab=True)
				add_wrapped_stereo(bus_brass, (s + st) * step_samples, bl, br, gain=0.28)
		elif 12 <= b < 20 or b >= 24:
			if b == 18:
				stabs = [(0, 5.2, 1.04), (6, 3.4, 1.02), (10, 5.4, 1.06)]
			elif b in (19, 31):
				stabs = [(0, 3.0, 1.00), (6, 1.8, 0.96), (8, 3.4, 1.02), (12, 3.5, 1.08)]
			else:
				stabs = [(0, 5.0, 1.00), (6, 1.8, 0.90), (8, 5.0, 0.98), (14, 1.8, 0.92)]
			for st, ln, v in stabs:
				_, voicing = chord_at(b, st)
				bl, br = synth_sega_brass_stereo(voicing, ln * step_s, rng, vel=v, stab=(ln <= 2.4))
				add_wrapped_stereo(bus_brass, (s + st) * step_samples, bl, br, gain=0.36 if b >= 24 else 0.32)
		elif b in (22, 23):
			for st, ln, v in ((0, 2.4, 0.98), (8, 2.4, 1.04), (12, 3.2, 1.10)):
				_, voicing = chord_at(b, st)
				bl, br = synth_sega_brass_stereo(voicing, ln * step_s, rng, vel=v, stab=True)
				add_wrapped_stereo(bus_brass, (s + st) * step_samples, bl, br, gain=0.40)

	# =========================================================================
	# 7. GRAND CASTLE DARK CELLO & SPICCATO STRINGS (Tekken 5 Castle Edge!)
	# =========================================================================
	for b in range(bars):
		s = b * 16
		if b in range(8, 12) or b in range(21, 32):
			if b == 21:
				for st in (0, 6, 10, 14):
					_, voicing = chord_at(b, st)
					sl, sr = synth_castle_strings_stereo([voicing[0], voicing[2], voicing[3]], 1.6 * step_s, rng, vel=0.98, spiccato=True)
					add_wrapped_stereo(bus_strings, (s + st) * step_samples, sl, sr, gain=0.40)
			else:
				for k in range(8):
					st = k * 2
					_, voicing = chord_at(b, st)
					n_lo = voicing[k % 3]
					n_hi = voicing[(k + 1) % 4] + (12 if voicing[(k + 1) % 4] < 60 else 0)
					vel = 0.96 if k % 2 == 0 else 0.72
					sl, sr = synth_castle_strings_stereo([n_lo, n_hi], 1.45 * step_s, rng, vel=vel, spiccato=True)
					add_wrapped_stereo(bus_strings, (s + st) * step_samples, sl, sr, gain=0.33 if b >= 24 else 0.28)

		if 12 <= b < 20:
			for s0, ln, _root, voicing in bar_harmony[b]:
				sl, sr = synth_castle_strings_stereo([voicing[1], voicing[3], voicing[2] + 12], (ln - 0.5) * step_s, rng, vel=0.88, spiccato=False)
				add_wrapped_stereo(bus_strings, (s + s0) * step_samples, sl, sr, gain=0.26)

	# =========================================================================
	# 8. MIX, SIDECHAIN PUMP, STEREO SPACE & ARCADE MASTERING
	# =========================================================================
	sc = make_sidechain_curve(total_samples, step_samples, kick_steps_all, depth=0.30)[:, None]

	lead_wet = bus_lead + circular_stereo_delay(bus_lead, 3 * step_samples, int(2.5 * step_samples), fb=0.26, repeats=3) * 0.36
	pumped_brass = bus_brass * (0.35 + 0.65 * sc)
	pumped_acid = bus_acid * (0.45 + 0.55 * sc)

	ambience_src = bus_guitars * 0.42 + lead_wet * 0.62 + pumped_brass * 0.56 + bus_strings * 0.70 + bus_drums * 0.22
	ambience = circular_stone_reverb(ambience_src, wet=0.22) - ambience_src

	mix = (
		bus_drums * 1.22      # Explosive Tekken breakbeat drums right on top!
		+ bus_bass * 1.06     # Chest-punching rock/club bass!
		+ bus_guitars * 1.06  # Crushing double-tracked Karplus-Strong guitars!
		+ lead_wet * 0.90     # Organic singing rock guitar + Sega supersaw chorus lead!
		+ pumped_brass * 0.86 # Bold Sega Model 3 brass punches!
		+ bus_strings * 0.80  # Dark Grand Castle string fury!
		+ pumped_acid * 0.44  # Snarling Tekken 303 acid energy!
		+ ambience * 0.80
	)

	return master_stereo(mix, target_rms=0.255)


def write_wav_stereo(path: str, samples: np.ndarray) -> None:
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with wave.open(path, "wb") as wf:
		wf.setnchannels(2 if samples.ndim == 2 else 1)
		wf.setsampwidth(2)
		wf.setframerate(SR)
		wf.writeframes(samples.tobytes())


if __name__ == "__main__":
	out_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
		os.path.dirname(__file__), "..", "..", "SourceArt", "Generated", "Music", "S_Music_GrandCastle.wav"
	)
	pcm = compose_grand_castle()
	write_wav_stereo(out_path, pcm)
	dur = len(pcm) / SR
	peak = int(np.max(np.abs(pcm)))
	rms = float(np.sqrt(np.mean(pcm.astype(np.float64) ** 2))) / 32768.0
	seam = int(np.max(np.abs(pcm[0].astype(np.int32) - pcm[-1].astype(np.int32))))
	print(f"[grand_castle] {out_path}: {dur:.2f}s stereo {SR}Hz, peak={peak}, rms={rms:.3f}, seam_delta={seam}")
