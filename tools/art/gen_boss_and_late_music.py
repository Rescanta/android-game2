#!/usr/bin/env python3
"""
Generate 3 seamlessly looping 16-bit stereo WAV soundtracks into SourceArt/Generated/Music/:
  - S_Lake_Late.wav   : Track 3 (Ancient Fortress Dirge, 58 BPM Em) for Lake Day 6 onward
  - S_Boss_Castle.wav : Furious Berserk/Wolfenstein Castle Final Boss theme (136 BPM Dm)
  - S_Boss_Lake.wav   : Colossal Titan Lake Final Boss theme (116 BPM Cm)

Uses circular reverb wrap so every track loops seamlessly with zero click.
"""
import math
import os
import wave
import numpy as np

SR = 44100
OUT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "SourceArt", "Generated", "Music"))


def midi_hz(m):
    return 440.0 * (2.0 ** ((m - 69) / 12.0))


def lowpass_1pole(x, cutoff):
    rc = 1.0 / (2.0 * math.pi * cutoff)
    dt = 1.0 / SR
    a = dt / (rc + dt)
    n_ir = min(len(x), int(SR * 0.06))
    k = np.arange(n_ir, dtype=np.float64)
    ir = a * ((1.0 - a) ** k)
    ir /= ir.sum()
    nfft = 1 << (len(x) + n_ir - 1).bit_length()
    return np.fft.irfft(np.fft.rfft(x, nfft) * np.fft.rfft(ir, nfft), nfft)[: len(x)]


def bandpass(x, f_lo, f_hi):
    return lowpass_1pole(x, f_hi) - lowpass_1pole(x, f_lo)


def circular_reverb(stereo, wet=0.40):
    """Multi-tap stone cathedral reverb wrapped circularly for seamless looping."""
    n = stereo.shape[0]
    taps = [
        (int(0.043 * SR), 0.34, 0.28),
        (int(0.089 * SR), 0.25, 0.31),
        (int(0.147 * SR), 0.20, 0.22),
        (int(0.223 * SR), 0.15, 0.17),
        (int(0.319 * SR), 0.11, 0.12),
        (int(0.461 * SR), 0.08, 0.09),
    ]
    rev = np.zeros_like(stereo)
    for d, gL, gR in taps:
        r0 = np.roll(stereo[:, 0], d)
        r1 = np.roll(stereo[:, 1], d)
        rev[:, 0] += r0 * gL + r1 * (gR * 0.4)
        rev[:, 1] += r1 * gR + r0 * (gL * 0.4)
    for ch in range(2):
        rev[:, ch] = lowpass_1pole(rev[:, ch], 1900.0)
    return stereo * (1.0 - wet * 0.35) + rev * wet


def add_wrap(buf, start_s, sig_l, sig_r=None):
    """Add segment with circular wrap-around so tail rings seamlessly into the start of the loop."""
    if sig_r is None:
        sig_r = sig_l
    n = buf.shape[0]
    m = len(sig_l)
    i0 = int(round(start_s * SR)) % n
    first = min(m, n - i0)
    buf[i0 : i0 + first, 0] += sig_l[:first]
    buf[i0 : i0 + first, 1] += sig_r[:first]
    rem = m - first
    if rem > 0:
        rem = min(rem, n)
        buf[:rem, 0] += sig_l[first : first + rem]
        buf[:rem, 1] += sig_r[first : first + rem]


def synth_choir(freq, dur, gain=0.22, vowel="oh"):
    n = int((dur + 0.45) * SR)
    t = np.arange(n) / SR
    vib = 1.0 + 0.006 * np.sin(2 * math.pi * 4.7 * t) * np.clip(t * 1.5, 0, 1)
    raw = np.zeros(n)
    for det in (-0.007, -0.0025, 0.0025, 0.0075):
        ph = np.cumsum(freq * (1.0 + det) * vib / SR)
        raw += 2.0 * (ph - np.floor(ph + 0.5))
    raw *= 0.25
    if vowel == "oh":
        s = bandpass(raw, 280, 560) * 1.6 + bandpass(raw, 700, 1050) * 0.9 + lowpass_1pole(raw, 260) * 0.5
    else:
        s = bandpass(raw, 520, 880) * 1.4 + bandpass(raw, 1050, 1450) * 0.8 + lowpass_1pole(raw, 340) * 0.5
    env = np.clip(t / 0.22, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.18), 1.0)
    return s * env * gain


def synth_organ(freq, dur, gain=0.22):
    n = int((dur + 0.25) * SR)
    t = np.arange(n) / SR
    s = np.zeros(n)
    for mult, amp in [(0.5, 0.48), (1.0, 0.85), (1.5, 0.30), (2.0, 0.52), (3.0, 0.24), (4.0, 0.15)]:
        s += amp * np.sin(2 * math.pi * freq * mult * t + 0.12 * mult)
    s = lowpass_1pole(s, 2800.0)
    env = np.clip(t / 0.03, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.09), 1.0)
    return s * env * gain


def synth_brass(freq, dur, gain=0.28, bite=1400.0):
    n = int((dur + 0.30) * SR)
    t = np.arange(n) / SR
    ph = 2 * math.pi * freq * t
    s = np.sin(ph) + 0.72 * np.sin(2 * ph) + 0.48 * np.sin(3 * ph) + 0.30 * np.sin(4 * ph) + 0.18 * np.sin(5 * ph)
    env = np.clip(t / 0.04, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.12), 1.0)
    return lowpass_1pole(s, bite) * env * gain


def synth_strings(freq, dur, gain=0.24):
    n = int((dur + 0.20) * SR)
    t = np.arange(n) / SR
    s = np.zeros(n)
    for det in (-0.005, 0.0, 0.005):
        ph = np.cumsum(freq * (1.0 + det) / SR)
        s += 2.0 * (ph - np.floor(ph + 0.5))
    s = lowpass_1pole(s / 3.0, 2200.0)
    env = np.clip(t / 0.025, 0, 1) * np.where(t > dur, np.exp(-(t - dur) / 0.08), 1.0)
    return s * env * gain


def synth_lute(freq, dur, gain=0.25):
    n = int(dur * SR)
    t = np.arange(n) / SR
    s = (
        np.sin(2 * math.pi * freq * t) * np.exp(-t / 0.55)
        + 0.45 * np.sin(4 * math.pi * freq * t) * np.exp(-t / 0.32)
        + 0.20 * np.sin(6 * math.pi * freq * t) * np.exp(-t / 0.18)
    )
    return s * np.clip(t / 0.004, 0, 1) * gain


def synth_wardrum(rng, pitch=56.0, gain=0.65):
    n = int(0.65 * SR)
    t = np.arange(n) / SR
    f = pitch * (1.0 + 0.95 * np.exp(-t / 0.028))
    ph = np.cumsum(2 * math.pi * f / SR)
    body = np.sin(ph) * np.exp(-t / 0.19)
    slap = lowpass_1pole(rng.uniform(-1, 1, n), 1100.0) * np.exp(-t / 0.022) * 0.48
    return (body + slap) * gain


def synth_snare_iron(rng, gain=0.32):
    n = int(0.26 * SR)
    t = np.arange(n) / SR
    tone = np.sin(2 * math.pi * 180.0 * t) * np.exp(-t / 0.04) * 0.52
    noise = bandpass(rng.uniform(-1, 1, n), 700, 3400) * np.exp(-t / 0.065) * 0.78
    return (tone + noise) * gain


def synth_cymbal(rng, gain=0.16):
    n = int(0.55 * SR)
    t = np.arange(n) / SR
    noise = bandpass(rng.uniform(-1, 1, n), 3500, 9500) * np.exp(-t / 0.18)
    return noise * np.clip(t / 0.004, 0, 1) * gain


def write_wav(stereo, path):
    peak = np.max(np.abs(stereo))
    if peak > 1e-6:
        stereo = np.tanh(stereo / peak * 1.15) * 0.88
    pcm = np.clip(stereo * 32767.0, -32768, 32767).astype(np.int16)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())


def make_lake_late():
    """Track 3 (Ancient Fortress Dirge): 58 BPM Em, 8-bar seamless loop for Lake Day 6+."""
    rng = np.random.default_rng(303)
    bpm = 58.0
    beat = 60.0 / bpm
    bars = 8
    buf = np.zeros((int(round(bars * 4 * beat * SR)), 2))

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
        dr = synth_choir(midi_hz(r), 3.95 * beat, gain=0.20, vowel="oh")
        dr5 = synth_choir(midi_hz(r + 7), 3.95 * beat, gain=0.12, vowel="oh")
        add_wrap(buf, t0, dr + dr5 * 0.7, dr * 0.85 + dr5)

        for step, note in enumerate(arps[b % 4]):
            lute = synth_lute(midi_hz(note), 1.4 * beat, gain=0.21)
            pan = 0.25 + 0.5 * (step / 7.0)
            add_wrap(buf, t0 + step * 0.5 * beat, lute * (1.1 - pan * 0.4), lute * (0.7 + pan * 0.4))

        add_wrap(buf, t0, synth_wardrum(rng, 52.0, 0.55))
        if b % 2 == 1:
            add_wrap(buf, t0 + 2.5 * beat, synth_wardrum(rng, 58.0, 0.35))
        if b % 2 == 0:
            h1 = synth_brass(midi_hz(r + 12), 2.1 * beat, gain=0.21, bite=1050.0)
            h2 = synth_brass(midi_hz(r + 15 if b % 4 == 0 else r + 14), 1.4 * beat, gain=0.19, bite=1050.0)
            add_wrap(buf, t0 + 0.5 * beat, h1)
            add_wrap(buf, t0 + 2.5 * beat, h2)

    return circular_reverb(buf, wet=0.48)


def make_boss_castle():
    """Castle Final Boss (Day 9 Super-Brute): 136 BPM D Phrygian/minor, 16-bar furious gothic battle theme."""
    rng = np.random.default_rng(909)
    bpm = 136.0
    beat = 60.0 / bpm
    bars = 16
    buf = np.zeros((int(round(bars * 4 * beat * SR)), 2))

    # Aggressive gothic progression: Dm -> Eb -> Cm -> A7 (4-bar cycle x 4)
    roots = [38, 39, 36, 33]
    chords = [
        [50, 53, 57],  # Dm
        [51, 55, 58],  # Eb
        [48, 51, 55],  # Cm
        [45, 49, 52],  # A
    ]
    brass_riff = [
        [(0.0, 0.75, 62), (0.75, 0.75, 65), (1.5, 0.5, 63), (2.0, 1.0, 62), (3.0, 0.5, 60), (3.5, 0.5, 57)],
        [(0.0, 1.0, 63), (1.0, 0.5, 67), (1.5, 0.5, 65), (2.0, 1.5, 63), (3.5, 0.5, 62)],
        [(0.0, 0.75, 60), (0.75, 0.75, 63), (1.5, 0.5, 62), (2.0, 1.0, 60), (3.0, 1.0, 58)],
        [(0.0, 1.0, 57), (1.0, 1.0, 61), (2.0, 1.5, 64), (3.5, 0.5, 61)],
    ]

    for b in range(bars):
        t0 = b * 4 * beat
        r = roots[b % 4]
        ch = chords[b % 4]

        # Driving 8th-note low string ostinato
        for step in range(8):
            note = r + (0 if step % 2 == 0 else 12)
            if step == 7:
                note = r + 7
            st = synth_strings(midi_hz(note), 0.42 * beat, gain=0.22 if step % 2 == 0 else 0.16)
            add_wrap(buf, t0 + step * 0.5 * beat, st * 1.05, st * 0.90)

        # Heavy cathedral pipe organ chords on beats 1 & 3
        for m in ch:
            org = synth_organ(midi_hz(m), 1.85 * beat, gain=0.11)
            add_wrap(buf, t0, org * 0.85, org)
            add_wrap(buf, t0 + 2.0 * beat, org, org * 0.85)

        # Dark choir power swells in second half of cycle
        if b >= 4:
            vowel = "ah" if b % 2 == 0 else "oh"
            for m in ch:
                c = synth_choir(midi_hz(m), 3.6 * beat, gain=0.11, vowel=vowel)
                add_wrap(buf, t0, c, c)

        # Furious double-kick war drums + iron snare
        for k_pos in (0.0, 0.5, 1.5, 2.0, 2.5, 3.25, 3.5):
            add_wrap(buf, t0 + k_pos * beat, synth_wardrum(rng, 56.0, 0.56 if k_pos in (0.0, 2.0) else 0.38))
        add_wrap(buf, t0 + 1.0 * beat, synth_snare_iron(rng, 0.34))
        add_wrap(buf, t0 + 3.0 * beat, synth_snare_iron(rng, 0.36))
        if b % 4 == 0:
            add_wrap(buf, t0, synth_cymbal(rng, 0.18))

        # Screaming war-brass lead melody
        for st_b, dur_b, note in brass_riff[b % 4]:
            oct_shift = 12 if b >= 8 and b % 2 == 0 else 0
            br = synth_brass(midi_hz(note + oct_shift), dur_b * beat * 0.9, gain=0.24, bite=1900.0)
            add_wrap(buf, t0 + st_b * beat, br * 0.92, br * 1.05)

    return circular_reverb(buf, wet=0.34)


def make_boss_lake():
    """Lake Final Boss (Day 12 16m Boss Giant): 116 BPM C minor/Phrygian, 16-bar colossal titan battle theme."""
    rng = np.random.default_rng(1212)
    bpm = 116.0
    beat = 60.0 / bpm
    bars = 16
    buf = np.zeros((int(round(bars * 4 * beat * SR)), 2))

    # Titanic stomping progression: Cm -> Db(Phrygian) -> Ab -> G
    roots = [36, 37, 32, 31]
    chords = [
        [48, 51, 55],  # Cm
        [49, 53, 56],  # Db
        [44, 48, 51],  # Ab
        [43, 47, 50],  # G
    ]
    titan_horn = [
        [(0.0, 1.5, 60), (1.5, 0.5, 63), (2.0, 1.5, 62), (3.5, 0.5, 60)],
        [(0.0, 2.0, 61), (2.0, 1.0, 60), (3.0, 1.0, 56)],
        [(0.0, 1.5, 56), (1.5, 0.5, 60), (2.0, 2.0, 63)],
        [(0.0, 1.0, 62), (1.0, 1.0, 59), (2.0, 2.0, 55)],
    ]

    for b in range(bars):
        t0 = b * 4 * beat
        r = roots[b % 4]
        ch = chords[b % 4]

        # Seismic colossal bass horn stomps on beats 1 and 3
        stomp1 = synth_brass(midi_hz(r), 1.6 * beat, gain=0.34, bite=900.0)
        stomp2 = synth_brass(midi_hz(r), 1.3 * beat, gain=0.28, bite=900.0)
        add_wrap(buf, t0, stomp1)
        add_wrap(buf, t0 + 2.0 * beat, stomp2)

        # Frantic 16th/8th string tension runs
        pattern = [0, 7, 12, 7, 15 if b % 4 != 1 else 13, 12, 7, 12]
        for step, iv in enumerate(pattern):
            st = synth_strings(midi_hz(r + 12 + iv), 0.44 * beat, gain=0.19)
            add_wrap(buf, t0 + step * 0.5 * beat, st * 0.85, st * 1.1)

        # Dramatic choir stabs on beats 1 & 2.5
        for m in ch:
            c1 = synth_choir(midi_hz(m), 1.2 * beat, gain=0.14, vowel="ah")
            c2 = synth_choir(midi_hz(m + 12), 1.1 * beat, gain=0.09, vowel="oh")
            add_wrap(buf, t0, c1, c1)
            add_wrap(buf, t0 + 2.5 * beat, c2, c2)

        # Thundering giant timpani & war drums
        for k_pos in (0.0, 0.75, 1.5, 2.0, 2.75, 3.25, 3.5, 3.75):
            p = 48.0 if k_pos in (0.0, 2.0) else 62.0
            g = 0.62 if k_pos in (0.0, 2.0) else 0.34
            add_wrap(buf, t0 + k_pos * beat, synth_wardrum(rng, p, g))
        add_wrap(buf, t0 + 1.0 * beat, synth_snare_iron(rng, 0.28))
        add_wrap(buf, t0 + 3.0 * beat, synth_snare_iron(rng, 0.32))
        if b % 2 == 0:
            add_wrap(buf, t0, synth_cymbal(rng, 0.16))

        # Heroic-dark war horn call
        for st_b, dur_b, note in titan_horn[b % 4]:
            h = synth_brass(midi_hz(note), dur_b * beat * 0.92, gain=0.26, bite=1650.0)
            add_wrap(buf, t0 + st_b * beat, h * 1.05, h * 0.92)

    return circular_reverb(buf, wet=0.38)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    jobs = [
        ("S_Lake_Late.wav", make_lake_late),
        ("S_Boss_Castle.wav", make_boss_castle),
        ("S_Boss_Lake.wav", make_boss_lake),
    ]
    for name, fn in jobs:
        path = os.path.join(OUT_DIR, name)
        print(f"Generating {name}...")
        write_wav(fn(), path)
        print(f"  -> {path} ({os.path.getsize(path) // 1024} KB)")


if __name__ == "__main__":
    main()
