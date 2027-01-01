# Free Rider v0.5.1 — automatic vocal gain rider (The Ecosystem, the Free series, on 396 Core)

A clone of Waves Vocal Rider's behaviour. JUCE, VST3 + AU, universal binary (Intel and Apple Silicon),
**zero latency**, mono or stereo in one plug-in, music sidechain on track channels 3/4.

**Runs on macOS 10.15 Catalina and later** (Intel Macs from 10.15, Apple Silicon from 11.0).

**New in v0.5:** stripped down (no MIX, no filter stages, no GON / OSC), the Free series panel in FreeBass's colours,
the RIDE view (the vocal passing by with the riding line), vertical OUTPUT fader between the Core's L OUT · L IN · R IN ·
R OUT meters, VOCAL LEVEL −30…0 dBFS in PEAK / RMS / LUFS, and **RIDE+DUCK** (§ Using it). `CHANGELOG.md` has the rest.

**v0.4:** on 396 Core 0.8.2 (presets, A/B, the ECO button with Duck From = ECO > Key, Send, Align and channel names,
the 396 logo = POWER, credits / INFO / DIAGRAM, resizable), and the riding law refitted to 27 Vocal Rider settings.

## Build (GitHub)

1. The build recipe (`.github/workflows/build.yml`) is the same as v0.3.1's: macOS only, universal, 10.15.
   Web uploads never change files inside `.github`: paste it there by hand when it changes.
2. Upload this folder; the **Build Free Rider** workflow runs (Actions tab). It fetches JUCE 8.0.4 itself.
   It runs on `macos-26` with Xcode 26 (Xcode 27 can't build for macOS older than 12) and fails if the finished
   plug-in would need a newer macOS than 10.15 (Intel) / 11.0 (Apple Silicon).
3. Download **FreeRider-macOS-build-N**, install as in `INSTALL.txt`.

Local build: `cmake -B build -G Xcode -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 && cmake --build build --config Release`.
Tests (Linux): `cmake -B build -DFREERIDER_BUILD_TESTS=ON && cmake --build build --target FreeRiderTests`, then
`xvfb-run -a build/FreeRiderTests_artefacts/Release/FreeRiderTests [render]`.

## Using it in Reaper

- Put it last on the vocal (or vocal bus).
- **Music sidechain**: send the instrumental bus (post-fader) to the vocal track's channels **3/4** (the vocal track
  needs 4 channels). The MUSIC lamp lights when music arrives; the line under the panels says whether it is connected.
- **Writing automation**: arm the *Rider Fader* lane, put the track in Write / Touch / Latch, set AUTOMATION to
  **WRITE** and play. Afterwards edit the lane and switch to **READ**. The editor doesn't need to be open.
- **Ducking** (the Ecosystem): ECO > **Key** = the channel to duck from (01–24, a bus key A–V, or ECO MIX; Input = no
  duck). The ducker runs right after the rider, at the rider's SLOW / FAST speed (Slow 30 ms / 300 ms, Fast 8 ms /
  150 ms). **DEPTH** 0–24 dB (default 6), **THRESHOLD** −60…0 dBFS (default −30): 1 dB of duck per dB the key is above
  it, up to Depth. With RIDE+DUCK off the Rider Fader lane doesn't include the duck and it stays live in READ (see
  RIDE+DUCK below). The duck shows in the RIDE view (shaded), on the DUCK bar and in The Core.
- **Align** (ECO > Align, only while a channel is the key): Short / Normal / Safe / Max = 1024 / 4096 / 8192 / 16384
  samples at 44.1/48 kHz (×2 at 88.2/96, ×4 at 176.4/192). Free Rider delays itself by it and reports it, so the
  DAW keeps everything in time. No key, a bus key or ECO MIX: latency 0. "KEY late" in the status line: raise Align.
- **Send** (ECO > Send): publishes what Free Rider puts out (after rider, duck and OUTPUT) on a channel.
- **RIDE+DUCK** (DUCK section): on = the duck's motion goes into the Rider Fader, and WRITE records rider + duck on
  the lane; in READ the lane plays it all back and the live duck is off. Off = the fader and lane are the rider's only,
  and the duck keeps working live in READ (so a finished lane can still be ducked, by other settings or other keys).
  The lane's range is ±12 dB: deeper rider + duck is held at −12 on the lane.
- **Presets / A/B** keep the Rider Fader, the AUTOMATION mode, RIDE+DUCK and the meter modes as they are (they're the performance, not the
  sound), and never change ECO Key / Send / Align (as in every 396 plug-in).

## Controls (ranges match Vocal Rider's manual)

| Control | Range / default | What it does |
|---|---|---|
| Target | 0…−42 dBFS / −21 | The level the vocal is held at: drag the amber screen on the meter (Shift = fine, double-click = −21) |
| Vocal Sens | ±12 dB / 0 | How quiet a sound still counts as vocal. Lower = only clear vocal is ridden (quiet spill and breaths are left alone); higher = rides more |
| Attack | Slow / Fast | How fast loud starts are pulled down; the ducker follows it |
| Music Sens | ±12 dB / 0 | How much louder music lifts the Target (dashed line on the meter) |
| Range Min / Max | −12…+11 / −6, −11…+12 / +6 | The fader's limits (it eases into them): the amber handles left of the fader |
| Idle | ±12 / 0 | Where the fader rests between phrases, as a position in the range (−12 = Min, 0 = middle, +12 = Max): the arrow right of the fader |
| Rider Fader | ±12 dB | The ride itself. Hold it to ride by hand; riding resumes on release |
| Automation | Off / Write / Read | As in Vocal Rider |
| Output | ±12 dB / 0 | Trim after riding and ducking |
| Depth / Threshold | 0–24 dB / 6, −60…0 dBFS / −30 | The ducker |
| RIDE+DUCK | off / on | The duck in the Rider Fader and its lane (see above) |

## How close it is to Waves Vocal Rider (v0.4)

Fitted to two capture kits of the real Vocal Rider (`Free_Rider_Capture.lua` at 48 kHz, 15 settings, 3 min 53 s;
`Free_Rider_Capture2.lua` at 96 kHz, 12 settings, 4 min 25 s with held notes and music at Target −30 / −12), compared
millisecond by millisecond. Typical difference / 95 % of the time within, in dB (the plug-in's engine, which equals
the fitted model within 0.005 dB):

| Setting | v0.3 | v0.4 |
|---|---|---|
| Defaults (48 kHz / 96 kHz) | 0.41 / 1.81, 0.45 / 1.53 | 0.27 / 1.43, 0.27 / 0.96 |
| Music Sens −12…+12, no sidechain | 0.36–0.42 / 1.80–1.84 | 0.25–0.27 / 1.43–1.44 |
| Attack Fast (48 / 96) | 0.49 / 2.56, 0.61 / 1.87 | 0.36 / 2.16, 0.31 / 1.21 |
| Range ±12 (48 / 96) | 0.83 / 2.57, 1.25 / 2.44 | 0.35 / 1.71, 0.43 / 1.20 |
| Range −12/+3 (48 / 96) | 0.67 / 2.41, 0.86 / 2.37 | 0.34 / 1.69, 0.31 / 1.36 |
| Range ±3 | 0.42 / 1.76 | 0.19 / 1.22 |
| Vocal Sens −12 (48 / 96) | 0.48 / 2.68, 0.66 / 4.93 | 0.38 / 1.64, 0.35 / 2.48 |
| Vocal Sens +12 | 0.50 / 1.79 | 0.33 / 1.39 |
| Target −30 (48 / 96, Range ±12) | 0.41 / 2.45, 0.93 / 2.56 | 0.26 / 2.16, 0.32 / 1.27 |
| Target −12 (48 / 96, Range ±12) | 0.12 / 1.42, 0.77 / 2.51 | 0.08 / 1.29, 0.44 / 1.72 |
| Music Sens +12 at Target −30 / −21 (Range ±12) | 0.86 / 3.07, 1.25 / 2.45 | 0.44 / 1.43, 0.42 / 1.18 |
| Idle +6 | 0.44 / 2.02 | 0.30 / 1.63 |
| **Mean difference, all 27 settings** | **0.83** | **0.48** |

Held notes (steady, ramping, wobbling, swelling, decaying; all 12 kit-2 settings): typical 0.85 → 0.37 dB, 95 %
within 2.46 → 1.43 dB. Vocal Rider rides the same at 96 kHz as at 48 kHz, and so does Free Rider (every constant is
in milliseconds and dB).

## How the engine works (`Source/RiderModel.h`, `Source/RiderEngine.h`)

Measured from Vocal Rider and built into the model:
- **Detector**: 125 Hz high-pass, +4.5 dB bell at 800 Hz (Q 0.7), 9 kHz low-pass: Vocal Rider hears the mids louder
  than the lows and the top. A fast power follower (attack 6.9 ms Slow / 0.7 ms Fast, release 182 ms).
- **Partial levelling**: the fader moves about 0.76 dB per dB of difference to the Target, then eases softly into
  Range Min / Range Max (each side its own limit). A wider Range Min sits the whole ride a little lower
  (0.16 dB per dB below −6), as Vocal Rider does.
- **What counts as vocal**: a level floor that follows the Target and rises steeply as Vocal Sens goes below 0
  (at −12 only clearly loud vocal is ridden: quiet phrases are left near Idle, loud ones still come down), plus
  "near the recent peak" (the window narrows below 0 and widens above it).
- **Speed**: rises at most about 5.6 dB/s (26 ms rounding); falls with a 113 ms (Slow) / 38 ms (Fast) time
  constant. Between phrases it holds 1.35 s (Slow) / 1.13 s (Fast), then drifts toward Idle slowly (about 1 dB/s).
- **Idle is a position inside the range**: −12 = Range Min, 0 = the middle, +12 = Range Max.
- **Digital silence**: the detectors pause and the fader drifts toward Idle.
- **Music**: lift = a soft-knee curve of (music level + Music Sens − Target); its size follows the Target a
  little (17 % smaller at −42 dBFS, 7 % at −30, 7 % larger at −12), as measured.
- A control step every ~1 ms at any sample rate; within each step the gain glides. Zero latency; any buffer size
  gives the same ride.

## Code layout
- `Source/RiderModel.h`: the fitted riding law (shared with the fitting tools).
- `Source/RiderEngine.h`: detector filters, the 1 ms control loop, gain, the ducker (no JUCE).
- `Source/FreeRiderProcessor.*`: the 396 Core plug-in (parameters, engine, Write mode).
- `Source/FreeRiderEditor.*`: the panel.
- `modules/core396`: 396 Core 0.8.3 with Free Rider's edition "fr2": a host sidechain bus (`Config::sidechainBus`,
  `Engine::sidechain()`), zero latency (`Config::zeroLatency`), no MIX (`Config::mixInFooter`) and the RIDE traces
  (`Config::userTraces`, `Engine::userTrace()`), all off for every other plug-in (`modules/core396/INTEGRATION.md`).
- `Presets/`: the factory presets (built in).

## Tests / tools
- `tests/plugin_tests.cpp`: the plug-in tests (latency, plug-in = engine, block sizes, sidechain, the duck over the
  Ecosystem, a v0.3 session, the diagram, Write / Read, presets) and the panel pictures.
- `tests/run_engine.cpp`: the engine offline over raw files, writing the capture scripts' fader curve.
- `tools/gen_signals.py`, `tools/gen_signals2.py`: the two capture kits' test signals (48 / 96 kHz).
- `tools/extract_gain.py`: render ÷ input → fader curve (any level-only plug-in).
