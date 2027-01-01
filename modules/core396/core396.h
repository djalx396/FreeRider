/*
  ==============================================================================
   396 Core: the part every 396 plug-in shares.

   - the filter stage (OFF / CLEAN / AIR, ANALOG / LINEAR): 4 stages for 3-module plug-ins, 3 for 2-module ones
   - oversampling (live, render, AUTO) with the same latency in every setting
   - INPUT / OUTPUT (with PUSH-PULL) and MIX, with the dry on the same filter path
   - DELTA monitoring (output minus input, latency matched)
   - level meters: PEAK / RMS / LUFS, each input right next to its output, with an OUT-IN readout
   - factory and user presets, A/B
   - gain-reduction meters: GR rows in the footer meter, a GR history view, and one needle meter for every panel
   - the Ecosystem, on the Ecosystem Bus (EcoBus.h, shared with Free Rider): 24 channels and the bus keys
     A B C D E V (send / key, ECO MIX), Ecosystem oversampling, the fixed 64-sample Ecosystem latency
   - the 396 logo as the POWER switch (PowerLogo, styled per plug-in) and the credits panel (click the name or version)
   - AHEAD (look-ahead) for plug-ins with a detector: 0 / 1.5 / 3 / 4.5 / 6 ms, a ready-made delay line for the
     engine, the latency handled by the Core (first inside the Ecosystem's fixed latency)
   - 0.6.0, optional: parameter linking (ParameterLinks: master / follower parameter groups resolved on the audio
     thread, with editor attachments), the preset recall / store lifecycle (typed callbacks, generations, a
     non-destructive save transform) and two lock-free state-exchange helpers (StateExchange.h)
   - 0.6.1: Ecosystem bus keys (A-V, ECO MIX) matched block for block, as REAPER runs plug-ins (the master's key was
     choppy before: see CoreProcessor::busKeyOffset())
   - 0.7.0: the DIAGRAM tab in the credits panel: the plug-in's block diagram, lit by the live settings (Config::diagram)

  MOVING A PLUG-IN ONTO THIS CORE: read modules/core396/INTEGRATION.md first. It is part of this module, so it is in
  every plug-in's source. Its step 4, the plug-in's block diagram (Config::diagram), is required.

  ==============================================================================

  BEGIN_JUCE_MODULE_DECLARATION

   ID:                 core396
   vendor:             396
   version:            0.8.3
   name:               396 Core
   description:        Shared filter stage, oversampling, I/O, delta, meters, presets and A/B for the 396 plug-ins
   dependencies:       juce_audio_utils, juce_audio_processors, juce_dsp
   minimumCppStandard: 17

  END_JUCE_MODULE_DECLARATION

  ==============================================================================
*/
#pragma once
#define CORE396_H_INCLUDED

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cstring>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <vector>

#define CORE396_VERSION "0.8.3"
// Free Rider's copy carries the edition "fr2" (fr1: Config::sidechainBus, Config::zeroLatency, Engine::sidechain;
// fr2: Config::mixInFooter, Config::userTraces, Engine::userTrace, no filter stages in the DIAGRAM at zero latency): see
// INTEGRATION.md, "Plug-ins with their own Core edition". Offered upstream; until then it travels with Free Rider.
#define CORE396_EDITION "fr2"

#include "dsp/BandLimit.h"
#include "dsp/PhaseAlign.h"
#include "dsp/LevelMeters.h"
#include "eco/EcoBus.h"
#include "eco/EcoSystem.h"
#include "dsp/MeterFrames.h"
#include "dsp/AheadDelay.h"
#include "state/StateExchange.h"
#include "presets/PresetManager.h"
#include "link/ParameterLinks.h"
#include "eco/EcoClient.h"
#include "processor/CoreProcessor.h"
#include "gui/CoreLook.h"
#include "gui/PresetBar.h"
#include "gui/EcoButton.h"
#include "gui/Meters.h"
#include "gui/AheadKnob.h"
#include "gui/PowerLogo.h"
#include "gui/Credits.h"
#include "gui/CoreFooter.h"
#include "gui/ScalableEditor.h"
#include "link/LinkAttachments.h"
