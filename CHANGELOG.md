# Free Rider changelog

## 0.5.1 (2026-12-28): on 396 Core 0.8.3

Chris, 2026-12-28: "update 396 core to 0.8.3".
- `modules/core396` is 396 Core 0.8.3 with Free Rider's edition "fr2" carried over (three-way merge against 0.8.2; one
  conflict, the version line in `core396.h`). 0.8.3's changes are in the Core footer (FILTER / PHASE / REAL-TIME /
  RENDER as toggles, FreeBass's stacked footer and standing LEVEL meter), which Free Rider doesn't show, so the panel
  looks the same.
- Sound, parameters, sessions and presets unchanged from 0.5.0.

## 0.5.0 (2026-12-27): stripped down, the Free series panel, RIDE+DUCK

Chris, 2026-12-27: "We have to strip down FreeRider. no oversampling. no GON no OSC no MIX knob ..." and "FreeRider can
have same color pallette with FreeBass ... all plugins in the Free series should have consistent GUI".
- **Panel (820 × 700, resizable):** the Free series colours (FreeBass: blue-grey, teal, amber) for Free Rider and the
  Core's parts; the title as on FreeBass (name, THE ECOSYSTEM | version; click = CREDITS / INFO / DIAGRAM), ECO, the 396
  logo as a teal LED (POWER); the preset bar with A/B.
  - **VOCAL LEVEL** −30…0 dBFS, PEAK / RMS / LUFS of the vocal coming in, with the Target screen, the rider's level range
    and the lifted Target.
  - **RIDE**: the last 4 s of the vocal (in grey, out teal) with the riding line (rider boost / cut and the duck,
    shaded) on a ±12 dB scale. Replaces the Core's GR / GON / OSC views.
  - **VOCAL / MUSIC** (smaller knobs, smaller SLOW / FAST), **RIDER**, **OUTPUT**: the Core's IN / OUT meters standing
    up in its order L OUT · L IN · OUTPUT fader · R IN · R OUT, PEAK / RMS / LUFS, IN / OUT / OUT−IN with the MATCH lamp,
    DELTA. OUTPUT is now a vertical fader.
  - **DUCK** (key name, RIDE+DUCK, DEPTH, THRESHOLD, the duck bar) and **AUTOMATION** (smaller OFF / WRITE / READ,
    under OUTPUT) at the bottom, the status line under them.
  - Gone: the Core footer (MIX, GON, OSC, GR tab, the oversampling text).
- **RIDE+DUCK** (new, off by default): on = the duck's motion goes into the Rider Fader and its lane (WRITE records
  rider + duck); in READ the lane plays it all back and the live duck is off. Off = the fader and lane are the rider's
  only and the duck stays live in READ (as in 0.4), so a finished lane can still be ducked by other elements.
  The lane is ±12 dB: rider + duck beyond −12 dB is held at −12 in the lane.
- **No MIX** (always 100 %, also in old sessions and presets), **no filter stages** (removed from the engine and the
  DIAGRAM: IN > RIDER > DUCK > OUTPUT > OUT), no oversampling (as in 0.4).
- 396 Core edition "fr2" (`modules/core396/INTEGRATION.md`): `Config::mixInFooter`, `Config::userTraces` +
  `Engine::userTrace`, the DIAGRAM without filter stages at zero latency. All default off.
- Sound unchanged from 0.4 (the same law; the plug-in = the engine within 7.4e-9).

## 0.4.0 (2026-12-27): on 396 Core 0.8.2, refitted to 27 Vocal Rider settings

Chris, 2026-12-27: "yes go ahead with v0.4 after checking what you need to implement from latest 396 core";
"Full 396 Core frame"; Duck From, Send To, Align and NAME "In the Core's ECO button".

**396 Core 0.8.2** (`modules/core396`), with Free Rider's edition "fr1":
- The 396 frame: top bar (name + version → CREDITS / INFO / DIAGRAM, presets with 7 factory presets, A/B, ECO, the
  396 logo = POWER), footer (MIX, PEAK / RMS / LUFS / GR / GON / OSC, DELTA, status line), resizable window, the
  Ecosystem member directory (The Core sees Free Rider, its key, send and the duck's GR), The Core's BYPASS / KEY-ONLY
  when a BUS is selected.
- The edition (both off by default, so no other plug-in changes; Core396Tests 474 passed, 0 failed with it):
  - `Config::sidechainBus` ("Music"): the host sidechain input bus, track channels 3/4 as before, read by the engine
    with `Engine::sidechain (c)`, waiting the same Align as the audio.
  - `Config::zeroLatency`: 1x, no filter stages, no phase alignment: latency 0 (a channel key adds its Align).
    The footer and the DIAGRAM tab say so instead of The Core's text.
- Duck From → ECO > Key (also a bus key A–V or ECO MIX), Send To → ECO > Send, Align → ECO > Align, NAME → ECO >
  Name a channel. The same parameter IDs ("duck", "send", "align") and state tag ("RIDER"), so v0.2 / v0.3 sessions
  open with their settings and channel names. Depth and Threshold stay on the panel.
- Free Rider's own OUTPUT stays on the panel; the Core's INPUT / OUTPUT / P-P are off (`ioInFooter = false`).
- Presets and A/B leave the Rider Fader and the AUTOMATION mode alone.
- The clip lamp and output meter of v0.3 are replaced by the Core's meters.

**The riding law** (`Source/RiderModel.h`), fitted to kit 1 (48 kHz, 15 settings) and kit 2 (96 kHz, 12 settings,
held notes, music at Target −30 / −12):
- Detector: 125 Hz HPF, +4.5 dB bell at 800 Hz (Q 0.7), 9 kHz LPF (v0.3: 100 Hz HPF only).
- Vocal Sens: a level floor that rises steeply below 0 (separate window slopes below / above 0).
- Range Min: the ride sits 0.16 dB lower per dB of Range Min below −6.
- Music lift: its size follows Target (smaller at low Targets).
- Mean difference to Vocal Rider over the 27 settings: 0.48 dB (v0.3: 0.83 on the same captures); held notes
  0.37 dB typical / 1.43 dB at 95 % (v0.3: 0.85 / 2.46). Engine = model within 0.005 dB.

**Build:** the same recipe as v0.3.1 (macOS 10.15 Catalina and later, universal, `macos-26` with Xcode 26).

## 0.3.1 (2026-12-26): Catalina build
- `CMAKE_OSX_DEPLOYMENT_TARGET` 10.15 above `project()`; build recipe on `macos-26` / Xcode 26 with a minimum-macOS
  check. Sound unchanged.

## 0.3 (2026-11-10): riding law fitted to Waves Vocal Rider (15 settings, mean |error| 0.66 dB)

## 0.2 (2026-11-10): the Ecosystem ducker, Send To, Align, channel names

## 0.1 (2026-11-09): first version
