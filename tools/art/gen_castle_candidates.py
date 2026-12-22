#!/usr/bin/env python3
"""
Generate 3 slow, ancient Berserk / Wolfenstein-style dark atmospheric music candidates
for Castle Defence, encoded as MP3s in SourceArt/Music/Candidates/ for the user to audition.
Pure numpy + ffmpeg (no external soundfonts needed).
"""
import math
import os
import subprocess
import tempfile
import wave
import numpy as np

SR = 44100
OUT_DIR = os.path.join(os.path.dirname(__file__), "..", "..", "SourceArt", "Music", "Candidates")


def midi_hz(m):
    return 440.0 * (2.0 ** ((m - 69) / 12.0))


def simple_reverb(stereo, wet=0.38):
    """Multi-tap Schroeder-like stone cathedral reverb."""
    out = stereo.copy()
    taps = [
        (int(0.043 * SR), 0.34, 0.28),
        (int(0.089 * SR), 0.25, 0.31),
        (int(0.147 * SR), 0.20, 0.22),
        (int(0.223 * SR), 0.15, 0.17),
        (int(0.319 * SR), 0.11, 0.12),
        (int(0.461 * SR), 0.08, 0.09),
        (int(0.673 * SR), 0.05, 0.06),
    ]
    n = stereo.shape[0]
    rev = np.zeros_like(stereo)
    for d, gL, gR in taps:
        if d < n:
            rev[d:, 0] += stereo[: n - d, 0] * gL + stereo[: n - d, 1] * (gR * 0.4)
            rev[d:, 1] += stereo[: n - d, 1] * gR + stereo[: n - d, 0] * (gL * 0.4)
    # Soft low-pass on reverb tail for dark stone acoustics
    for ch in range(2):
        rev[:, ch] = lowpass_1pole(rev[:, ch], 1800.0)
    return out * (1.0 - wet * 0.35) + rev * wet


def lowpass_1pole(x, cutoff):
    rc = 1.0 / (2.0 * math.pi * cutoff)
    dt = 1.0 / SR
    a = dt / (rc + dt)
    # Fast vectorized approximation via exponentially weighted moving average using FFT conv
    n_ir = min(len(x), int(SR * 0.08))
    k = np.arange(n_ir, dtype=np.float64)
    ir = a * ((1.0 - a) ** k)
    ir /= ir.sum()
    nfft = 1 << (len(x) + n_ir - 1).bit_length()
    y = np.fft.irfft(np.fft.rfft(x, nfft) * np.fft.rfft(ir, nfft), nfft)[: len(x)]
    return y


def bandpass(x, f_lo, f_hi):
    return lowpass_1pole(x, f_hi) - lowpass_1pole(x, f_lo)


def add_segment(buf, start_s, sig_l, sig_r=None):
    if sig_r is None:
        sig_r = sig_l
    i0 = int(start_s * SR)
    if i0 >= buf.shape[0]:
        return
    i1 = min(buf.shape[0], i0 + len(sig_l))
    ln = i1 - i0
    if ln > 0:
        buf[i0:i1, 0] += sig_l[:ln]
        buf[i0:i1, 1] += sig_r[:ln]


def synth_choir(freq, dur, gain=0.25, vowel="oh"):
    """Dark ancient male choir pad using detuned sawtooths + vowel formant shaping."""
    n = int((dur + 0.6) * SR)
    t = np.arange(n) / SR
    vib = 1.0 + 0.006 * np.sin(2 * math.pi * 4.6 * t) * np.clip(t * 1.5, 0, 1)
    # 4 detuned saw voices
    raw = np.zeros(n)
    for det in (-0.007, -0.0025, 0.0025, 0.0075):
        ph = np.cumsum(freq * (1.0 + det) * vib / SR)
        raw += 2.0 * (ph - np.floor(ph + 0.5))
    raw *= 0.25
    # Formant bands for dark "oh" or "ah"
    if vowel == "oh":
        s = bandpass(raw, 280, 560) * 1.6 + bandpass(raw, 700, 1050) * 0.9 + lowpass_1pole(raw, 260) * 0.5
    else:
        s = bandpass(raw, 520, 880) * 1.4 + bandpass(raw, 1050, 1450) * 0.8 + lowpass_1pole(raw, 340) * 0.5
    env = np.clip(t / 0.35, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.22), 1.0)
    return s * env * gain


def synth_organ(freq, dur, gain=0.22):
    """Gothic cathedral pipe organ (sub-octave + principal + fifth + 2x)."""
    n = int((dur + 0.35) * SR)
    t = np.arange(n) / SR
    s = np.zeros(n)
    partials = [(0.5, 0.45), (1.0, 0.85), (1.5, 0.28), (2.0, 0.50), (3.0, 0.22), (4.0, 0.14)]
    for mult, amp in partials:
        s += amp * np.sin(2 * math.pi * freq * mult * t + 0.15 * mult)
    s = lowpass_1pole(s, 2600.0)
    env = np.clip(t / 0.06, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.12), 1.0)
    return s * env * gain


def synth_cello(freq, dur, gain=0.30):
    """Mournful bowed solo cello / dark string."""
    n = int((dur + 0.35) * SR)
    t = np.arange(n) / SR
    vib = 1.0 + 0.008 * np.sin(2 * math.pi * 5.1 * t) * np.clip(t * 2.0, 0, 1)
    ph = np.cumsum(freq * vib / SR)
    saw = 2.0 * (ph - np.floor(ph + 0.5))
    s = lowpass_1pole(saw, 1450.0) + 0.4 * bandpass(saw, 200, 650)
    env = np.clip(t / 0.14, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.15), 1.0)
    return s * env * gain


def synth_horn(freq, dur, gain=0.30):
    """Deep ancient war horn / low brass swell."""
    n = int((dur + 0.5) * SR)
    t = np.arange(n) / SR
    ph = 2 * math.pi * freq * t
    s = np.sin(ph) + 0.65 * np.sin(2 * ph) + 0.42 * np.sin(3 * ph) + 0.22 * np.sin(4 * ph) + 0.12 * np.sin(5 * ph)
    swell = np.clip(t / 0.28, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.20), 1.0)
    return lowpass_1pole(s, 1100.0) * swell * gain


def synth_wardrum(rng, pitch=62.0, gain=0.65):
    """Heavy ancient taiko / castle war drum."""
    n = int(0.85 * SR)
    t = np.arange(n) / SR
    f = pitch * (1.0 + 0.85 * np.exp(-t / 0.032))
    ph = np.cumsum(2 * math.pi * f / SR)
    body = np.sin(ph) * np.exp(-t / 0.22)
    slap = lowpass_1pole(rng.uniform(-1, 1, n), 900.0) * np.exp(-t / 0.025) * 0.45
    return (body + slap) * gain


def synth_snare_iron(rng, gain=0.28):
    """Dark muffled marching snare / iron rattle."""
    n = int(0.32 * SR)
    t = np.arange(n) / SR
    tone = np.sin(2 * math.pi * 165.0 * t) * np.exp(-t / 0.045) * 0.5
    noise = bandpass(rng.uniform(-1, 1, n), 600, 2800) * np.exp(-t / 0.08) * 0.7
    return (tone + noise) * gain


def synth_bell(freq, gain=0.22):
    """Dark cathedral church bell toll."""
    n = int(3.8 * SR)
    t = np.arange(n) / SR
    partials = [(0.5, 0.5, 2.2), (1.0, 1.0, 1.8), (1.183, 0.6, 1.3), (1.506, 0.4, 1.0), (2.0, 0.35, 0.8)]
    s = np.zeros(n)
    for m, a, dec in partials:
        s += a * np.sin(2 * math.pi * freq * m * t) * np.exp(-t / dec)
    return s * np.clip(t / 0.008, 0, 1) * gain


def synth_lute(freq, dur, gain=0.26):
    """Plucked medieval dark lute / harp string."""
    n = int(dur * SR)
    t = np.arange(n) / SR
    s = (
        np.sin(2 * math.pi * freq * t) * np.exp(-t / 0.55)
        + 0.45 * np.sin(4 * math.pi * freq * t) * np.exp(-t / 0.32)
        + 0.20 * np.sin(6 * math.pi * freq * t) * np.exp(-t / 0.18)
    )
    return s * np.clip(t / 0.004, 0, 1) * gain


def write_mp3(stereo, out_path):
    peak = np.max(np.abs(stereo))
    if peak > 1e-6:
        stereo = np.tanh(stereo / peak * 1.15) * 0.88
    # Gentle fade in/out
    fade = int(0.4 * SR)
    stereo[:fade] *= np.linspace(0, 1, fade)[:, None]
    stereo[-fade:] *= np.linspace(1, 0, fade)[:, None]
    pcm = np.clip(stereo * 32767.0, -32768, 32767).astype(np.int16)

    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tmp:
        wav_path = tmp.name
    try:
        with wave.open(wav_path, "wb") as wf:
            wf.setnchannels(2)
            wf.setsampwidth(2)
            wf.setframerate(SR)
            wf.writeframes(pcm.tobytes())
        subprocess.run(
            ["ffmpeg", "-y", "-loglevel", "error", "-i", wav_path, "-b:a", "192k", out_path],
            check=True,
        )
    finally:
        if os.path.exists(wav_path):
            os.remove(wav_path)


def track1_berserk_eclipse():
    """64 BPM, D Phrygian/Dorian: brooding choir, war drums, mournful cello, church bells."""
    rng = np.random.default_rng(101)
    bpm = 64.0
    beat = 60.0 / bpm
    bars = 12
    total_s = bars * 4 * beat + 2.5
    buf = np.zeros((int(total_s * SR), 2))

    # Chord progression (4-bar cycle x 3): Dm -> Eb(Phrygian) -> Cm -> Dm
    chords = [
        [38, 45, 50, 53],  # Dm
        [39, 46, 51, 55],  # Eb
        [36, 43, 48, 51],  # Cm
        [38, 45, 50, 53],  # Dm
    ]
    melody_bars = [
        [(0, 2.0, 62), (2.0, 1.0, 65), (3.0, 1.0, 64)],
        [(0, 2.5, 63), (2.5, 1.5, 62)],
        [(0, 1.5, 60), (1.5, 1.0, 58), (2.5, 1.5, 57)],
        [(0, 3.5, 50)],
    ]

    for b in range(bars):
        t0 = b * 4 * beat
        ch = chords[b % 4]
        vowel = "oh" if b % 2 == 0 else "ah"
        for idx, m in enumerate(ch):
            c = synth_choir(midi_hz(m), 3.85 * beat, gain=0.14 if idx > 0 else 0.19, vowel=vowel)
            pan = 0.35 + 0.3 * (idx / max(1, len(ch) - 1))
            add_segment(buf, t0, c * (1 - pan * 0.4), c * (0.6 + pan * 0.4))
        # Heavy ancient war drums
        d1 = synth_wardrum(rng, 58.0, 0.58)
        d2 = synth_wardrum(rng, 70.0, 0.36)
        add_segment(buf, t0, d1)
        add_segment(buf, t0 + 2.0 * beat, d2)
        if b >= 4:
            add_segment(buf, t0 + 3.5 * beat, synth_wardrum(rng, 64.0, 0.30))
        # Deep bell on bar 0, 4, 8
        if b % 4 == 0:
            bell = synth_bell(midi_hz(50), 0.16)
            add_segment(buf, t0, bell * 0.85, bell)
        # Mournful cello enters bar 4
        if b >= 4:
            for st, dur_b, note in melody_bars[b % 4]:
                cel = synth_cello(midi_hz(note), dur_b * beat * 0.94, gain=0.25)
                add_segment(buf, t0 + st * beat, cel * 0.9, cel * 1.05)

    return simple_reverb(buf, wet=0.45)


def track2_wolfenstein_catacombs():
    """70 BPM, C minor: gothic pipe organ, iron march snare + war timpani, ominous low brass."""
    rng = np.random.default_rng(202)
    bpm = 70.0
    beat = 60.0 / bpm
    bars = 12
    total_s = bars * 4 * beat + 2.5
    buf = np.zeros((int(total_s * SR), 2))

    # Dark Wolfenstein gothic march: Cm -> Ab -> Fm -> G7
    chords = [
        [36, 43, 48, 51],  # Cm
        [32, 39, 44, 48],  # Ab
        [34, 41, 46, 48],  # Fm/Bb
        [31, 38, 43, 47],  # G
    ]
    horn_motif = [
        [(0, 1.5, 48), (1.5, 0.5, 51), (2.0, 2.0, 50)],
        [(0, 1.5, 48), (1.5, 0.5, 44), (2.0, 2.0, 43)],
        [(0, 1.0, 41), (1.0, 1.0, 43), (2.0, 2.0, 44)],
        [(0, 2.0, 43), (2.0, 2.0, 38)],
    ]

    for b in range(bars):
        t0 = b * 4 * beat
        ch = chords[b % 4]
        for idx, m in enumerate(ch):
            org = synth_organ(midi_hz(m), 3.8 * beat, gain=0.13)
            add_segment(buf, t0, org * (0.95 if idx % 2 == 0 else 0.75), org * (0.75 if idx % 2 == 0 else 0.95))
        # Iron military march percussion
        add_segment(buf, t0, synth_wardrum(rng, 55.0, 0.60))
        add_segment(buf, t0 + 1.0 * beat, synth_snare_iron(rng, 0.22))
        add_segment(buf, t0 + 2.0 * beat, synth_wardrum(rng, 62.0, 0.45))
        add_segment(buf, t0 + 3.0 * beat, synth_snare_iron(rng, 0.26))
        if b % 2 == 1:
            add_segment(buf, t0 + 3.5 * beat, synth_snare_iron(rng, 0.18))
        # Ominous brass horn motif from bar 2 onward
        if b >= 2:
            for st, dur_b, note in horn_motif[b % 4]:
                h = synth_horn(midi_hz(note), dur_b * beat * 0.92, gain=0.22)
                add_segment(buf, t0 + st * beat, h, h * 0.92)
        if b % 4 == 0:
            add_segment(buf, t0, synth_bell(midi_hz(48), 0.14))

    return simple_reverb(buf, wet=0.40)


def track3_ancient_fortress_dirge():
    """58 BPM, E minor: ancient drone, dark medieval lute arpeggio, deep war horns, cathedral drums."""
    rng = np.random.default_rng(303)
    bpm = 58.0
    beat = 60.0 / bpm
    bars = 10
    total_s = bars * 4 * beat + 3.0
    buf = np.zeros((int(total_s * SR), 2))

    # Em -> C -> Am -> B7
    arps = [
        [52, 55, 59, 64, 59, 55, 52, 55],  # Em
        [48, 52, 55, 60, 55, 52, 48, 52],  # C
        [45, 48, 52, 57, 52, 48, 45, 48],  # Am
        [47, 51, 54, 59, 54, 51, 47, 54],  # B
    ]
    roots = [40, 36, 33, 35]

    for b in range(bars):
        t0 = b * 4 * beat
        r = roots[b % 4]
        # Deep bowed drone
        dr = synth_choir(midi_hz(r), 3.9 * beat, gain=0.20, vowel="oh")
        dr5 = synth_choir(midi_hz(r + 7), 3.9 * beat, gain=0.12, vowel="oh")
        add_segment(buf, t0, dr + dr5 * 0.7, dr * 0.85 + dr5)
        # Slow plucked medieval lute
        arp = arps[b % 4]
        for step, note in enumerate(arp):
            lute = synth_lute(midi_hz(note), 1.4 * beat, gain=0.20)
            pan = 0.25 + 0.5 * (step / 7.0)
            add_segment(buf, t0 + step * 0.5 * beat, lute * (1.1 - pan * 0.4), lute * (0.7 + pan * 0.4))
        # Distant thunderous war drum every bar
        add_segment(buf, t0, synth_wardrum(rng, 52.0, 0.55))
        if b % 2 == 1:
            add_segment(buf, t0 + 2.5 * beat, synth_wardrum(rng, 58.0, 0.35))
        # Deep ancient war horn call every 2 bars
        if b >= 2 and b % 2 == 0:
            h1 = synth_horn(midi_hz(r + 12), 2.2 * beat, gain=0.22)
            h2 = synth_horn(midi_hz(r + 15 if b % 4 == 0 else r + 14), 1.5 * beat, gain=0.20)
            add_segment(buf, t0 + 0.5 * beat, h1)
            add_segment(buf, t0 + 2.5 * beat, h2)

    return simple_reverb(buf, wet=0.50)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    tracks = [
        ("01_berserk_eclipse_choir.mp3", track1_berserk_eclipse),
        ("02_wolfenstein_iron_catacombs.mp3", track2_wolfenstein_catacombs),
        ("03_ancient_fortress_dirge.mp3", track3_ancient_fortress_dirge),
    ]
    for name, fn in tracks:
        path = os.path.abspath(os.path.join(OUT_DIR, name))
        print(f"Generating {name}...")
        stereo = fn()
        write_mp3(stereo, path)
        print(f"  -> {path} ({os.path.getsize(path) // 1024} KB)")


if __name__ == "__main__":
    main()
