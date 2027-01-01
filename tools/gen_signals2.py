#!/usr/bin/env python3
"""Free Rider capture kit 2 (96 kHz): held notes, music at other Targets, 48 vs 96 kHz check.

    python3 gen_signals2.py OUTDIR [--sr 96000]

Writes OUTDIR/rider2_vocal.wav (mono), OUTDIR/rider2_music.wav (stereo) and
OUTDIR/rider2_sections.json. Same synthetic voice as kit 1 (gen_signals.py).

Sections
  R  reference: static phrases and ±12 dB steps from kit 1 (does Vocal Rider ride the same at 96 kHz?)
  H  held notes: steady held notes at three levels and three pitches; slow and fast ramps up and
     down (±6/±12 dB); level wobble; a crescendo/decrescendo; phrases that end in a held note
  F  a performance with phrases and held notes mixed
  G  music sidechain: steady vocal over music steps (-60..-12 dBFS) and a music swell
"""
import json, sys, os, argparse
import numpy as np
from scipy.signal import lfilter, butter
import soundfile as sf

ap = argparse.ArgumentParser()
ap.add_argument("outdir")
ap.add_argument("--sr", type=int, default=96000)
args = ap.parse_args()
SR = args.sr
rng = np.random.default_rng(2026)

VOWELS = {
    "a": [(800, 1.0), (1200, 0.5), (2600, 0.25)],
    "e": [(500, 1.0), (1900, 0.45), (2600, 0.3)],
    "i": [(300, 1.0), (2300, 0.35), (3000, 0.3)],
    "o": [(500, 1.0), (900, 0.5), (2500, 0.15)],
    "u": [(330, 1.0), (800, 0.35), (2300, 0.1)],
}

def resonator(x, f, bw):
    r = np.exp(-np.pi * bw / SR)
    th = 2 * np.pi * f / SR
    return lfilter([1 - r], [1, -2 * r * np.cos(th), r * r], x)

def level_db(x):
    return 10 * np.log10(np.mean(x ** 2) + 1e-30) + 3.0103

def set_level(x, db):
    return x * 10 ** ((db - level_db(x)) / 20)

def syllable(dur, db, f0=None, vowel=None, att=0.015, rel=0.05, vib_depth=0.012):
    n = int(dur * SR)
    t = np.arange(n) / SR
    f0 = f0 or rng.uniform(170, 260)
    vib = 1 + vib_depth * np.sin(2 * np.pi * 5.2 * t + rng.uniform(0, 6.28))
    ph = 2 * np.pi * np.cumsum(f0 * vib) / SR
    phs = rng.uniform(0, 2 * np.pi, 80)
    # harmonics up to ~11 kHz like kit 1 at 48 kHz, so the voice is the same at any rate
    src = sum(np.sin(k * ph + phs[k]) / k for k in range(1, 80) if k * f0 < min(SR / 2.2, 11000))
    v = VOWELS[vowel or rng.choice(list(VOWELS))]
    y = sum(g * resonator(src, f, 80 + f * 0.06) for f, g in v)
    y += 0.003 * rng.standard_normal(n)
    env = np.ones(n)
    a, r = int(att * SR), int(rel * SR)
    env[:a] = np.linspace(0, 1, a) ** 2
    env[-r:] *= np.linspace(1, 0, r) ** 1.5
    return set_level(y * env, db)

def held(dur, db, f0=220, vowel="a", env_db=None):
    """A held note at `db`, then shaped by env_db(t) (dB, relative)."""
    y = syllable(dur, db, f0=f0, vowel=vowel, att=0.03, rel=0.08)
    if env_db is not None:
        t = np.arange(len(y)) / SR
        y = y * 10 ** (env_db(t) / 20)
    return y

def pink(n, db):
    w = rng.standard_normal(n)
    b = [0.049922035, -0.095993537, 0.050612699, -0.004408786]
    a = [1, -2.494956002, 2.017265875, -0.522189400]
    return set_level(lfilter(b, a, w), db)

def music_bed(dur, db):
    n = int(dur * SR)
    t = np.arange(n) / SR
    beat = (t % 0.5)
    kick = np.sin(2 * np.pi * (50 + 80 * np.exp(-beat * 30)) * beat) * np.exp(-beat * 12)
    nl, nr = pink(n, -20), pink(n, -20)
    hp = butter(2, 2000 / (SR / 2), "high")
    sn = lfilter(*hp, rng.standard_normal(n)) * np.exp(-((t - 0.25) % 0.5) * 25) * (((t + 0.25) % 1.0) < 0.5)
    l = 0.6 * nl + kick + 0.3 * sn
    r = 0.6 * nr + kick + 0.3 * sn
    st = np.stack([l, r])
    return st * 10 ** ((db - level_db(st.mean(0))) / 20)

voc, mus, sections = [], [], []
cursor = [0.0]

def add(name, v, m=None, **info):
    n = len(v)
    if m is None: m = np.zeros((2, n))
    sections.append(dict(name=name, start=round(cursor[0], 6), dur=round(n / SR, 6), **info))
    voc.append(v); mus.append(m)
    cursor[0] += n / SR

def silence(d, name="silence"):
    add(name, np.zeros(int(d * SR)))

def phrase(level, n_syl=8, spread=0.0, gap=(0.04, 0.12)):
    parts = []
    for k in range(n_syl):
        parts.append(syllable(rng.uniform(0.18, 0.42), level + rng.uniform(-spread, spread)))
        parts.append(np.zeros(int(rng.uniform(*gap) * SR)))
    return np.concatenate(parts)

def ramp(t0, dur, jump):
    """0 dB until t0, then a straight dB ramp of `jump` over `dur` s, then held."""
    return lambda t: np.clip((t - t0) / dur, 0, 1) * jump

silence(1.0, "lead-in")

# R. Reference from kit 1
for L in [-30, -21, -12]:
    add(f"R_static_{L}", phrase(L), level=L)
    silence(1.5)
for jump in [+12, -12]:
    base = -21 - jump / 2
    s1 = syllable(2.0, base, f0=220, vowel="a", rel=0.002)
    s2 = syllable(2.0, base + jump, f0=220, vowel="a", att=0.002)
    add(f"R_step_{jump:+d}", np.concatenate([s1, s2]), jump=jump, step_at=2.0)
    silence(1.5)

# H1. Steady held notes: three levels, three pitches
for L, f0, vw in [(-30, 220, "a"), (-21, 220, "a"), (-12, 220, "a"), (-21, 110, "o"), (-21, 440, "e")]:
    add(f"H1_held_{L}_{f0}Hz", held(6.0, L, f0=f0, vowel=vw), level=L, f0=f0)
    silence(1.5)

# H2. Held notes that ramp: 2 s steady, then a ramp, then 3 s steady
for jump, dur in [(+12, 1.0), (+12, 4.0), (-12, 1.0), (-12, 4.0), (+6, 2.0), (-6, 2.0)]:
    base = -21 - jump / 2
    add(f"H2_ramp_{jump:+d}dB_{dur:g}s", held(5.0 + dur, base, f0=196, vowel="a", env_db=ramp(2.0, dur, jump)),
        jump=jump, ramp_s=dur, ramp_at=2.0, base=base)
    silence(1.5)

# H3. Held notes with level wobble (sine in dB)
for depth, rate in [(3, 0.5), (3, 2.0), (6, 1.0)]:
    add(f"H3_wobble_{depth}dB_{rate:g}Hz",
        held(8.0, -21, f0=247, vowel="o", env_db=lambda t, d=depth, r=rate: d * np.sin(2 * np.pi * r * t)),
        depth=depth, rate=rate)
    silence(1.5)

# H4. One 12 s note: crescendo -33 -> -9 over 6 s, decrescendo back over 6 s
add("H4_swell", held(12.0, -33, f0=165, vowel="a", env_db=lambda t: 24 * (1 - np.abs(t - 6.0) / 6.0)), lo=-33, hi=-9)
silence(1.5)

# H5. Phrases that end in a held note (natural decay), and a held note into a phrase
for L in [-21, -15]:
    p = phrase(L, n_syl=5)
    h = held(5.0, L + 3, f0=220, vowel="e", env_db=lambda t: -12 * t / 5.0)
    add(f"H5_phrase_then_held_{L}", np.concatenate([p, h]), level=L)
    silence(1.5)
h = held(4.0, -27, f0=220, vowel="i")
add("H5_held_then_phrase", np.concatenate([h, np.zeros(int(0.08 * SR)), phrase(-15, n_syl=6)]))
silence(1.5)

# F. Performance: phrases and held notes mixed, ±9 dB wander
parts = []
for k in range(7):
    lvl = -21 + rng.uniform(-9, 9)
    parts.append(phrase(lvl, n_syl=int(rng.integers(3, 7)), spread=4))
    if k % 2 == 0:
        d = rng.uniform(1.5, 3.5)
        slope = rng.uniform(-8, 6)
        parts.append(held(d, lvl + rng.uniform(-3, 3), f0=rng.uniform(150, 330), vowel=rng.choice(list(VOWELS)),
                          env_db=lambda t, s=slope, d=d: s * t / d))
    parts.append(np.zeros(int(rng.uniform(0.3, 1.0) * SR)))
add("F2_performance", np.concatenate(parts))
silence(1.5)

# G. Music sidechain (as kit 1)
g_start = cursor[0]
for md in [-60, -36, -30, -24, -18, -15, -12]:
    v = phrase(-21, n_syl=14, gap=(0.04, 0.08))
    v = v[: int(5.0 * SR)] if len(v) >= int(5.0 * SR) else np.pad(v, (0, int(5.0 * SR) - len(v)))
    add(f"G_music_{md}", v, music_bed(5.0, md), music=md)
n = int(16 * SR)
env_db = -30 + 18 * np.sin(np.linspace(0, np.pi, n))
bed = music_bed(16, -20) * 10 ** ((env_db + 20) / 20)
v = np.concatenate([phrase(-21, n_syl=10, gap=(0.04, 0.08)) for _ in range(4)])
v = v[:n] if len(v) >= n else np.pad(v, (0, n - len(v)))
add("G_music_swell", v, bed)
g_end = cursor[0]
silence(2.0, "tail")

V = np.concatenate(voc).astype(np.float32)
M = np.concatenate(mus, axis=1).T.astype(np.float32)
peak = max(np.abs(V).max(), np.abs(M).max())
for sec, v in zip(sections, voc):   # the vocal is 24-bit: must stay below full scale
    pk = np.abs(v).max(initial=0)
    if pk >= 0.98: print("too hot:", sec["name"], 20 * np.log10(pk)); sys.exit(1)
os.makedirs(args.outdir, exist_ok=True)
sf.write(os.path.join(args.outdir, "rider2_vocal.wav"), V, SR, subtype="PCM_24")
# the music is 32-bit float: its kick peaks pass 0 dBFS at the -12 dBFS step (no clipping in float)
sf.write(os.path.join(args.outdir, "rider2_music.wav"), M, SR, subtype="FLOAT")
groups = {}
for s in sections:
    g = s["name"].split("_")[0]
    if g in ("lead-in", "silence", "tail"): continue
    a, b = s["start"], s["start"] + s["dur"]
    lo, hi = groups.get(g, (a, b))
    groups[g] = (min(lo, a), max(hi, b))
json.dump(dict(sr=SR, length_s=len(V) / SR, groups=groups, sections=sections),
          open(os.path.join(args.outdir, "rider2_sections.json"), "w"), indent=1)
print(f"{len(V)/SR:.1f} s, {len(sections)} sections, vocal peak {20*np.log10(np.abs(V).max()):.1f} dBFS, music peak {20*np.log10(np.abs(M).max()):.1f} dBFS")
for g, (a, b) in groups.items(): print(f"  {g:3s} {a:8.3f} .. {b:8.3f}")
