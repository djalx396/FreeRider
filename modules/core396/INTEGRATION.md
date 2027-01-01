# Moving a plug-in onto this 396 Core: read this first

This file travels inside `modules/core396`, so it is in the source of every 396 plug-in built on this Core.
It is written for whoever does the move. That is usually Claude, in the plug-in's own chat, after Chris uploads the
plug-in's source with a newer `modules/core396` and asks to move the plug-in to it.

**Core version this file belongs to:** 0.8.3 (see `core396.h`, `CORE396_VERSION`).

Every step below belongs to the same plug-in release. **Step 4, the block diagram, is required.** A plug-in on Core
0.7.0 or later isn't finished without it.

Chris's working rules apply throughout:
- Show a preview before the build.
- Give plain step-by-step upload instructions for GitHub.
- Report only tests that really ran.

---

## 1. Replace the module

- Replace the plug-in's whole `modules/core396` folder with this one.
- **Plug-ins with their own Core edition** must not lose their changes. Carry each one over, or confirm that this Core
  has it upstream. Never drop one silently. Known editions:
  - Phatt-Y: Skin, `gainStage`, `ecosystemBus`, `LevelMeters::setModeSelectorVisible`
  - 33610: `Config::ioInFooter` (upstream since 0.8.2)
  - Free Rider (on 0.8.3, edition "fr1"): `Config::sidechainBus` (a host sidechain input bus, read by the engine with
    `Engine::sidechain (c)` / `sidechainChannels()`, waiting the same Align as the audio) and `Config::zeroLatency`
    (with `ownOversampling` and `ecosystemLatency` off: 1x, no filter stages, no phase alignment, latency 0). Both
    default off, so every other plug-in builds and sounds as on 0.8.2 (Core396Tests 474/0 with the edition).
    Edition "fr2" (Free Rider v0.5) adds, also all off by default: `Config::mixInFooter` (false = MIX at 100 %, no MIX in
    the DIAGRAM), no filter stages / oversampling band in the DIAGRAM at zero latency (then `Config::diagram` lists no
    filter blocks), and `Config::userTraces` (up to two per-sample values of the plug-in's own, `Engine::userTrace (k)`,
    carried in the meter frames as `MeterFrame::user` / `MeterPlayer::Point::user`).
- The plug-in's `makeConfig()` and engine should compile unchanged. If they don't, read
  `docs/MIGRATION_GUIDE.md` in the 396-Core repository.

## 2. Prove the sound did not change

- Run the plug-in's own regression or null tests, before and after: the output must be bit for bit identical.
- **Exception in this Core:** Ecosystem bus-key timing (0.6.1). A plug-in that **listens** to bus keys or ECO MIX, such
  as the master bus comp, now gets them complete. That change is on purpose. In REAPER, check that its key is clean at
  block size 128 and that the status line shows no "KEY late".

## 3. Version and changelog

- Bump the plug-in's version.
- Add a changelog line that names the Core version ("396 Core 0.7.0").

## 4. The block diagram (required)

### What it is

Clicking the plug-in's name or version opens the credits window. Its **DIAGRAM** tab draws the plug-in's signal flow,
lit by the live settings: a block that is working is lit, a block that is off is dim.

**The Core draws its own parts.** Never list these as blocks:
- IN and INPUT (with push-pull)
- the oversampling band with the FILTER mode
- OUTPUT, MIX and the dry path
- POWER, DELTA, OUT
- the KEY and its ALIGN, AHEAD
- the Ecosystem BUS and SEND
- the latency

**The plug-in lists its own parts** in `Config::diagram`, in the order the audio goes through them.

### How to write it

1. **Open the engine's process function.** That is the class the plug-in derives from `core396::Engine`. The Core calls
   it with the filter stages `f`, and the filter stages appear in it as `f.stage (c, k, x)` calls.
2. **Follow one sample from input to output** and write one entry per step:

   | In the code | Entry |
   |---|---|
   | each `f.stage (c, k, ...)` call | `{ {}, {}, B::filter }`. Leave the name empty: the Core names the stages in order. With 3 modules they are D, C, B, A; with 2, D, C+B, A; with 1, D, C+B+A. |
   | each module the panel shows | `{ "NAME", "detail", B::module, "onParamId", detector }` |

   - **NAME:** the module's title as on its panel, in capitals, at most about 12 characters.
   - **detail:** one short line, at most about 24 characters, saying what it is ("FET compressor", "tube preamp",
     "HF shelf + LF boost", "HPF in the detector"). Take it from the code and the plug-in's status docs. No marketing.
   - **onParamId:** the ID of the module's own IN or ON switch. The block dims when its value is 0.5 or less, so a
     choice whose first entry is "off" works too. Leave it empty if the module is always on.
   - **detector:** `true` for the module whose level detector listens to the key (`Config::wantsKey`, ECO > KEY) or
     uses AHEAD (`aheadDelay`). This is usually the compressor or limiter. The Core draws the KEY arrow into the first
     such block and the AHEAD tag under it.
   - **Not blocks:** internal steps such as DC blockers, gain staging, smoothing and meter taps.
   - A **sidechain filter** or a **parallel path** inside a module goes in that module's detail.
   - Several modules in one panel section can be one block if the panel treats them as one.
3. **Put it in `makeConfig()`,** next to `about`. This is the Core test plug-in's chain
   (`test-plugin/Source/TestProcessor.cpp`):

   ```cpp
   using B = core396::Config::DiagramBlock;
   c.diagram = { { {}, {}, B::filter },                               // stage D, in front of module 1
                 { "DRIVE",  "tanh drive",     B::module, "d1on" },
                 { {}, {}, B::filter },                               // stage C
                 { "SQUASH", "4:1 compressor", B::module, "d2on", true },   // the detector: KEY and AHEAD feed it
                 { {}, {}, B::filter },                               // stage B
                 { "CLIP",   "soft clip",      B::module, "d3on" },
                 { {}, {}, B::filter } };                             // stage A
   ```

   This is a made-up two-module plug-in (a compressor, then an output stage that is always on). Two modules mean three
   stages, which the Core names D, C+B and A:

   ```cpp
   using B = core396::Config::DiagramBlock;
   c.diagram = { { {}, {}, B::filter },
                 { "COMPRESSOR", "VCA, HPF in the detector", B::module, "compOn", true },
                 { {}, {}, B::filter },
                 { "OUTPUT STAGE", "transformer + tube", B::module },
                 { {}, {}, B::filter } };
   ```

4. **Check it.**
   - `proc.diagramProblems()` must be empty. It reports:
     - a filter-block count that doesn't match the stages the Core runs (`numModules` + 1)
     - an `onParam` that isn't a parameter
     - a missing detector although the plug-in has KEY or AHEAD
     - no description at all

     The same problems also show in red on the DIAGRAM tab. Add the check to the plug-in's own tests.
   - `core396::CreditsPanel::text (core396::CreditsPanel::diagram)` gives the whole diagram as text, with the live
     values. Print it in the plug-in's test output.
5. **Render a preview for Chris** before the build:

   ```cpp
   auto* cp = core396::CreditsPanel::show (*editor, proc, logo.style(), core396::CreditsPanel::diagram);
   juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
   auto png = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);   // write it as a PNG
   ```

   `renderPanel()` in the Core's `tests/core_tests.cpp` does exactly this. Send Chris the picture together with the text
   line, so he can check the order and the names.

## 5. The rest of this Core version, in short

- **0.6.0:** parameter linking, the recall and store lifecycle (`transformPresetForSave`, `onAfterRecall`), and the
  member timer. All optional; see `docs/MIGRATION_GUIDE.md` in the 396-Core repository.
- **0.6.1:** Ecosystem bus keys are matched block for block (step 2).
- **0.7.0:** the DIAGRAM tab (step 4).
- **0.8.0:** GON / OSC meters, ECO OS, The Core's bus orders, the member directory. What a plug-in must do when it moves:
  - **Render mode is gone.** `Config::id.renderMode` and the parameter "rendermode" no longer exist as a parameter (the id
    stays only to read old sessions: ALWAYS / NEVER are moved over so the sound stays). Remove any reference to
    `renderModeChoices()` or a RENDER mode button in the plug-in's own GUI. OVERSAMPLE plays, RENDER renders.
  - **ECO OS needs nothing:** every plug-in on 0.8.0 follows The Core's ECO OS by itself and shows it in the footer. Never
    write the plug-in's own OVERSAMPLE / RENDER from code: The Core overrides, it doesn't overwrite.
  - **Profiles (bus plug-ins):** list the names in `Config::profileNames` (up to 3, e.g. ROCK / POP / CLUB), keep
    `profileNow` set to the one playing, and play `theCoreProfile()` instead of the plug-in's own choice while it is
    0 or more (don't change the plug-in's own parameter). 396 Bus (`plugins/396Bus`) shows the pattern.
  - **Key-only and bypass come free:** a plug-in with a BUS selected obeys The Core's MUTE / SOLO (key-only: silent,
    still sending the key) and BYPASS through the Core. Nothing to add.
  - **Gain reduction for The Core:** comes from `Config::grStages` and the engine's `grTrace()`, as for the meters. A
    plug-in with no GR stages reports 0.
  - **A plug-in that draws its own meter mode buttons** can use `LevelMeters (proc, ownModeParameter, false)`.
  - **macOS 10.15 (Catalina) or later** is the minimum from 0.8.0: set `CMAKE_OSX_DEPLOYMENT_TARGET` to 10.15 before
    `project()` and in the build file, as the 396-Core repository does.
  - Diagram (step 4) and the rest unchanged.
- **0.8.1:** REAL-TIME | ECO | RENDER in the footer (nothing to do: the Core draws it) and **resizable windows**. To move:
  - Make the plug-in's editor a panel: `class MyEditor : public juce::Component` (was `juce::AudioProcessorEditor`),
    drop `AudioProcessorEditor (&p)` from its constructor, keep `setSize (W, H)` (that is the design size).
  - `createEditor()` returns `new core396::ScalableEditor (*this, std::make_unique<MyEditor> (*this));`
  - The window then has the corner handle, keeps its proportions (60 %..200 %) and remembers its size in the session.
    Code that looked for the editor's children now finds them in `scalableEditor.panel()`; the credits panel and
    `CreditsPanel::find()` already know.
  - A plug-in with its own resizing (S Bus Comp) can keep its own, or move to this one when it moves to 0.8.1.
- **0.8.2:** `Config::ioInFooter` is upstream (it was 33610's edition). Default `true` changes nothing. A plug-in whose
  own controls set the level into its modules (33610: Headroom + 1166 PUSH) sets it `false`: INPUT / OUTPUT / P-P run
  at unity and leave the footer and the DIAGRAM tab. 33610 drops its hand-carried change when it takes 0.8.2.
- **0.8.3:** the footer's FILTER (CLEAN | AIR), PHASE (one button) and REAL-TIME / RENDER (2X 4X 8X) are toggles; nothing to
  do, the Core draws them. The section is 292 px wide (was 392), so a footer fits a narrower plug-in. A plug-in with
  its own FILTER / PHASE / OS buttons can use the same controls: `Segmented` with `toggleOffValue`, `CycleButton`,
  `OsSelector`. From FreeBass: `Config::footerStacked` (two rows, `CoreFooter::heightFor (config)` for the height),
  `Config::meterInFooter` (false = no LEVEL meter in the footer; put `VerticalLevelMeters` in the panel),
  `LevelMeters::setStackedLayout`. FreeBass drops its hand-carried edition when it takes 0.8.3.
