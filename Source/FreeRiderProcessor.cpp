#include "FreeRiderProcessor.h"
#include "FreeRiderEditor.h"
#if CORE396_FACTORY_PRESETS
 #include "FactoryPresets.h"
#endif

using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;

core396::Config FreeRiderProcessor::makeConfig()
{
    core396::Config c;
    c.pluginName = "Free Rider";
    c.stateTag = "RIDER";                  // v0.2/v0.3's tag: their sessions open
    c.numModules = 2;                      // RIDER > DUCK (no filter stages: Config::zeroLatency)
    c.grStages = { "Duck" };               // the ducker's reduction on the GR meters (the rider goes up and down: not GR)
    c.wantsKey = true;                     // ECO > Key = Duck From
    c.ownOversampling = false;             // a gain rider: 1x, no filter stages, no OVERSAMPLE / RENDER in the footer
    c.ecosystemLatency = false;
    c.zeroLatency = true;                  // Free Rider's Core edition: latency 0 (a channel key adds its Align)
    c.sidechainBus = "Music";              // Free Rider's Core edition: the music sidechain, REAPER track ch 3/4
    c.ioInFooter = false;                  // Free Rider has its own OUTPUT; no INPUT in front of the rider
    c.mixInFooter = false;                 // Free Rider's Core edition: no MIX (always 100 %)
    c.userTraces = 2;                      // Free Rider's Core edition: the rider fader and the duck, for the RIDE view
    c.defaultFilter = 0;
    // Free Rider's old IDs for the Ecosystem controls (v0.2/v0.3: Duck From, Send To, Align)
    c.id.ecoKey = ID::duck;
    c.id.ecoSend = ID::send;
    c.id.ecoAlign = ID::align;
    // the rider's own fader and its automation mode are performance state, not a sound: presets and A/B leave them
    c.notInPresets = { ID::rider, ID::mode, ID::comb, ID::vlMode };

    using B = core396::Config::DiagramBlock;
    c.diagram = { { "RIDER", "auto fader, music sidechain", B::module },
                  { "DUCK", "ducker on the ECO key", B::module, ID::duck, true },
                  { "OUTPUT", "trim", B::module } };

    c.about.tagline = "Automatic vocal gain rider of the Ecosystem";
    c.about.notes = "Rides the vocal fader against a Target level, lifting it when the music (track channels 3/4) gets "
                    "louder. The riding law is fitted to millisecond fader captures of Waves Vocal Rider at 27 settings "
                    "(48 and 96 kHz). The ducker after the rider listens to an Ecosystem channel, a bus key or ECO MIX "
                    "(ECO > Key) at the rider's Slow / Fast speed. Zero latency. "
                    "Vocal Rider is a trademark of Waves; Free Rider is not affiliated with Waves.";
   #if CORE396_FACTORY_PRESETS
    c.factoryPresets = core396::factoryPresetsFromBinaryData (FactoryPresets::namedResourceList, FactoryPresets::namedResourceListSize,
                                                              FactoryPresets::getNamedResource);
   #endif
    return c;
}

juce::AudioProcessorValueTreeState::ParameterLayout FreeRiderProcessor::createLayout()
{
    auto dbAttr = juce::AudioParameterFloatAttributes().withLabel ("dB")
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); });
    auto range = [] (float lo, float hi) { return juce::NormalisableRange<float> (lo, hi, 0.1f); };
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APF> (juce::ParameterID { ID::target, 1 }, "Target",            range (-42.f, 0.f), -21.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::vsens,  1 }, "Vocal Sensitivity", range (-12.f, 12.f), 0.f, dbAttr));
    l.add (std::make_unique<APC> (juce::ParameterID { ID::attack, 1 }, "Attack", juce::StringArray { "Slow", "Fast" }, 0));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::msens,  1 }, "Music Sensitivity", range (-12.f, 12.f), 0.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::rmin,   1 }, "Range Min",         range (-12.f, 11.f), -6.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::rmax,   1 }, "Range Max",         range (-11.f, 12.f), 6.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::idle,   1 }, "Idle",              range (-12.f, 12.f), 0.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::rider,  1 }, "Rider Fader",
                                  juce::NormalisableRange<float> (-12.f, 12.f), 0.f, dbAttr));
    l.add (std::make_unique<APC> (juce::ParameterID { ID::mode,   1 }, "Automation", juce::StringArray { "Off", "Write", "Read" }, 0,
                                  juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::output, 1 }, "Output",            range (-12.f, 12.f), 0.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::duckDepth,  1 }, "Duck Depth",     range (0.f, 24.f), 6.f, dbAttr));
    l.add (std::make_unique<APF> (juce::ParameterID { ID::duckThresh, 1 }, "Duck Threshold", range (-60.f, 0.f), -30.f, dbAttr));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ID::comb, 1 }, "Ride+Duck", false,
                                                       juce::AudioParameterBoolAttributes().withAutomatable (false)));
    l.add (std::make_unique<APC> (juce::ParameterID { ID::vlMode, 1 }, "Vocal Level Meter", juce::StringArray { "Peak", "RMS", "LUFS" }, 1,
                                  juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    return l;
}

void FreeRiderProcessor::setFreePalette()
{
    // the Free series (FreeBass, Free Rider, FreeVox): blue-grey panels, cream-grey text, teal = the processed signal,
    // amber = the controls that set it
    auto& p = core396::palette();
    p.bg = juce::Colour (0xff15171b);      p.bar = juce::Colour (0xff181a1f);   p.panel = juce::Colour (0xff1e2127);
    p.border = juce::Colour (0xff2c3038);  p.segEdge = juce::Colour (0xff3a3f48);
    p.cream = juce::Colour (0xffdfe3e9);   p.label = juce::Colour (0xffc9ced6); p.sub = juce::Colour (0xff9aa1ab);
    p.dim = juce::Colour (0xff6c737e);     p.off = juce::Colour (0xff4b515b);
    p.accent = juce::Colour (0xffe8a33d);  p.onAccent = juce::Colour (0xff121316);
    p.knob = juce::Colour (0xff2a2e35);    p.knobEdge = juce::Colour (0xff3d424b);
    p.inBar = juce::Colour (0xff6c737e);   p.red = juce::Colour (0xffe5484d);   p.green = juce::Colour (0xff3ec7a5);
    p.well = juce::Colour (0xff111317);
}

FreeRiderProcessor::FreeRiderProcessor() : CoreProcessor (makeConfig(), createLayout())
{
    setFreePalette();
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pTarget = raw (ID::target); pVsens = raw (ID::vsens); pAttack = raw (ID::attack); pMsens = raw (ID::msens);
    pRmin = raw (ID::rmin); pRmax = raw (ID::rmax); pIdle = raw (ID::idle); pRider = raw (ID::rider);
    pMode = raw (ID::mode); pOutput = raw (ID::output); pDepth = raw (ID::duckDepth); pThresh = raw (ID::duckThresh);
    pComb = raw (ID::comb);
    riderParam = apvts.getParameter (ID::rider);
    startTimerHz (50);
}

FreeRiderProcessor::~FreeRiderProcessor()
{
    stopTimer();
    if (gestureOpen) riderParam->endChangeGesture();
}

juce::AudioProcessorEditor* FreeRiderProcessor::createEditor()
{
    return new core396::ScalableEditor (*this, std::make_unique<FreeRiderEditor> (*this));
}

juce::String FreeRiderProcessor::duckKeyName() const
{
    const int k = ecoKeyKey();
    if (k <= 0) return "Off";
    return const_cast<FreeRiderProcessor*> (this)->ecosystem().keyName (k);
}

juce::String FreeRiderProcessor::statusLine (bool& warn) const
{
    const auto dot = core396::u8 ("  \xc2\xb7  ");
    const int key = ecoKeyKey(), busKey = ecoBusKey();
    auto& ec = const_cast<FreeRiderProcessor*> (this)->ecosystem();
    juce::String w;
    if (key > 0 && keyStatus.load() == kKeyLate)
        w = "KEY late (" + juce::String (juce::roundToInt (keyLatePct.load())) + " %): "
            + (core396::ecokey::isChannel (key) ? "raise Align or switch off anticipative FX" : "bus keys need the buses to feed this track");
    else if (key > 0 && keyStatus.load() == kKeyNoSender) w = "KEY " + ec.keyName (key) + ": nothing is sent there";
    else if (busKey > 0 && theCoreBypass()) w = juce::String ("BUS ") + ::eco::busKeyName (busKey) + ": BYPASSED by The Core";
    else if (busKey > 0 && theCoreKeyOnly()) w = juce::String ("BUS ") + ::eco::busKeyName (busKey) + ": KEY-ONLY by The Core";
    else if (! ec.connected()) w = "not on the Ecosystem Bus";
    else if (combined() && getMode() == rider::AutoMode::Read && key > 0) w = "RIDE+DUCK in READ: the lane plays the duck, the live duck is off";
    warn = w.isNotEmpty();
    juce::String s = sidechainChannelsNow.load() > 0 ? juce::String (sidechainConnected.load() ? "MUSIC ch 3/4" : "MUSIC ch 3/4 silent")
                                                     : juce::String ("no music on ch 3/4");
    s << dot << juce::String (sampleRateNow() / 1000.0, 1) << " kHz" << dot << "latency " << latencyNow.load();
    if (rendering.load()) s << dot << "render";
    return warn ? w + dot + s : s;
}

// Message thread, 50 Hz. Write mode: while the transport moves, the Rider Fader's motion goes onto its lane (the host
// records it in Write / Touch / Latch): the rider's, or rider + duck with RIDE+DUCK.
void FreeRiderProcessor::timerCallback()
{
    const bool writing = getMode() == rider::AutoMode::Write && lastBlockOnTimeline() && ! isNonRealtime();
    if (writing)
    {
        if (! gestureOpen) { riderParam->beginChangeGesture(); gestureOpen = true; lastWrittenDb = 1000.f; }
        const float db = telemetry.faderDb.load();
        if (std::abs (db - lastWrittenDb) > 0.02f)
        {
            riderParam->setValueNotifyingHost (riderParam->convertTo0to1 (db));
            lastWrittenDb = db;
        }
    }
    else if (gestureOpen)
    {
        riderParam->endChangeGesture();
        gestureOpen = false;
    }
}

// ------------------------------------------------------------------------------------------ engine
void FreeRiderEngine::prepare (double baseRate, int factor, int, int)
{
    fs = baseRate * factor;
    rider.prepare (fs);
    ducker.prepare (fs);
    outCoef = 1.0 - std::exp (-1.0 / (0.02 * fs));        // 20 ms glide for OUTPUT
    outGain = outTarget = juce::Decibels::decibelsToGain ((double) proc.pOutput->load());
    reset();
}

void FreeRiderEngine::reset()
{
    rider.reset();
    ducker.reset();
    outGain = outTarget;
}

void FreeRiderEngine::update()
{
    s.targetDb  = proc.pTarget->load();
    s.vocalSens = proc.pVsens->load();
    s.musicSens = proc.pMsens->load();
    s.rangeMin  = proc.pRmin->load();
    s.rangeMax  = proc.pRmax->load();
    s.idleDb    = proc.pIdle->load();
    s.attack    = proc.pAttack->load() > 0.5f ? rider::AttackMode::Fast : rider::AttackMode::Slow;
    s.mode      = proc.getMode();
    s.readDb    = proc.pRider->load();
    s.manual    = proc.manualActive.load() && s.mode != rider::AutoMode::Read;   // in Read, a drag edits the lane itself
    s.manualDb  = proc.manualDb.load();

    d.depthDb  = proc.pDepth->load();
    d.threshDb = proc.pThresh->load();
    d.attack   = s.attack;                                 // the ducker follows the rider's speed
    outTarget  = juce::Decibels::decibelsToGain ((double) proc.pOutput->load());
}

void FreeRiderEngine::process (double* const* ch, int nc, int n, core396::StageFilters&)
{
    // (no filter stages: Free Rider runs at zero latency, Config::zeroLatency)
    float* tRider = userTrace (0);                         // the RIDE view: the fader (dB) ...
    float* tDuck = userTrace (1);                          // ... and the duck (dB, 0 or below)

    // RIDER, with the music sidechain the Core lined up with the audio
    const int scn = sidechainChannels();
    const double* sc[2] = { sidechain (0), sidechain (1) };
    rider.process (ch, nc, scn > 0 ? sc : nullptr, scn, n, s, &proc.telemetry, tRider);
    proc.sidechainChannelsNow.store (scn);
    proc.sidechainConnected.store (scn > 0 && proc.telemetry.musicDb.load() > -70.f);

    // DUCK, right after the rider, keyed from ECO > Key (nullptr: no key, the duck lets go).
    // RIDE+DUCK in READ: the lane already carries the duck, so the live duck is off.
    const bool comb = proc.combined(), read = s.mode == rider::AutoMode::Read;
    const double* k0 = key (0);
    const double* k1 = key (1);
    d.on = k0 != nullptr && ! (comb && read);
    float* gr[2] = { grTrace (0, 0), grTrace (0, 1) };
    ducker.process (ch, nc, d.on ? k0 : nullptr, d.on ? k1 : nullptr, n, d, &proc.telemetry, gr);
    if (tDuck != nullptr)
        for (int i = 0; i < n; ++i) tDuck[i] = gr[0] != nullptr ? -gr[0][i] : 0.f;

    // what the Rider Fader shows and WRITE records
    const float riderNow = proc.telemetry.riderDb.load();
    const float fader = (comb && ! read) ? riderNow - proc.telemetry.duckGrDb.load() : riderNow;
    proc.telemetry.faderDb.store (juce::jlimit (-12.f, 12.f, fader));

    // OUTPUT trim
    for (int i = 0; i < n; ++i)
    {
        outGain += outCoef * (outTarget - outGain);
        for (int c = 0; c < nc; ++c) ch[c][i] *= outGain;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FreeRiderProcessor(); }
