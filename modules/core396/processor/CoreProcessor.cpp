namespace core396
{
// ------------------------------------------------------------------------------------------ filter stages
void StageFilters::configure (const fbl::Layout& layoutIn, double internalRate, bool enabled)
{
    auto layout = layoutIn;
    numStages = layout.stages;
    for (auto& b : bl)
    {
        if (enabled) b.configure (layout.specs(), internalRate); else b.off();
        b.reset();
    }
}

// ------------------------------------------------------------------------------------------ parameters
juce::AudioProcessorValueTreeState::ParameterLayout CoreProcessor::addCoreParameters (const Config& c,
                                                    juce::AudioProcessorValueTreeState::ParameterLayout layout)
{
    using APF = juce::AudioParameterFloat;
    using APC = juce::AudioParameterChoice;
    using APB = juce::AudioParameterBool;
    const auto& id = c.id;
    auto db = [] (float x, int) { return (x > 0.005f ? "+" : "") + juce::String (x, 1) + " dB"; };
    auto pc = [] (float x, int) { return juce::String (juce::roundToInt (x)) + " %"; };
    auto choice = [&] (const juce::String& pid, const juce::String& name, const juce::StringArray& items, int def)
    {
        layout.add (std::make_unique<APC> (juce::ParameterID { pid, 1 }, name, items, juce::jlimit (0, items.size() - 1, def),
                                           juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    };
    layout.add (std::make_unique<APB> (juce::ParameterID { id.power, 1 }, "Power", true));
    const float r = juce::jmax (1.f, c.ioRangeDb);
    layout.add (std::make_unique<APF> (juce::ParameterID { id.input, 1 }, "Input", juce::NormalisableRange<float> (-r, r, 0.01f), 0.f,
                                       juce::AudioParameterFloatAttributes().withStringFromValueFunction (db).withLabel ("dB")));
    layout.add (std::make_unique<APF> (juce::ParameterID { id.output, 1 }, "Output", juce::NormalisableRange<float> (-r, r, 0.01f), 0.f,
                                       juce::AudioParameterFloatAttributes().withStringFromValueFunction (db).withLabel ("dB")));
    layout.add (std::make_unique<APB> (juce::ParameterID { id.pushPull, 1 }, "Push-Pull", false));
    layout.add (std::make_unique<APF> (juce::ParameterID { id.mix, 1 }, "Mix", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 100.f,
                                       juce::AudioParameterFloatAttributes().withStringFromValueFunction (pc).withLabel ("%")));
    choice (id.filter, "Filter", filterChoices(), c.defaultFilter);
    choice (id.phase, "Filter Phase", phaseChoices(), 0);
    choice (id.osLive, "Oversampling", osChoices(), c.defaultOsLive);
    choice (id.osRender, "Render oversampling", osChoices(), c.defaultOsRender);
    choice (id.meterMode, "Meter", meterChoices(), 0);
    // the Ecosystem
    layout.add (std::make_unique<APB> (juce::ParameterID { id.ecoOS, 1 }, "Ecosystem oversampling", c.defaultEcoOversampling,
                                       juce::AudioParameterBoolAttributes().withAutomatable (false)));
    choice (id.ecoBus, "Ecosystem bus", busChoices(), 0);
    choice (id.ecoSend, "Ecosystem send", sendChoices(), 0);
    choice (id.ecoKey, "Ecosystem key", keyChoices(), 0);
    choice (id.ecoAlign, "Ecosystem align", alignChoices(), 1);
    // AHEAD: only in plug-ins with a detector. The same name and steps as LA-LA's own, so its sessions,
    // presets and automation map one to one when it keeps the ID "ahead".
    if (c.lookAhead)
        layout.add (std::make_unique<APC> (juce::ParameterID { id.ahead, 1 }, "Ahead", aheadChoices(),
                                           juce::jlimit (0, 4, c.defaultAhead),
                                           juce::AudioParameterChoiceAttributes().withAutomatable (c.aheadAutomatable)));
    return layout;
}

juce::StringArray CoreProcessor::busChoices()
{
    juce::StringArray a { "-" };
    for (int b = 0; b < ecokey::kBuses; ++b) a.add (ecokey::busLetter (b));
    return a;                                    // index - 1 = bus 0..5 = A B C D E V (ecosystem-design.md §1)
}
juce::StringArray CoreProcessor::sendChoices()
{
    juce::StringArray a { "Off" };
    for (int ch = 1; ch <= ecokey::kChannels; ++ch) a.add (juce::String (ch).paddedLeft ('0', 2));
    return a;
}
juce::StringArray CoreProcessor::keyChoices()
{
    juce::StringArray a { "Input" };
    for (int ch = 1; ch <= ecokey::kChannels; ++ch) a.add (juce::String (ch).paddedLeft ('0', 2));
    for (int b = 0; b < ecokey::kBuses; ++b) a.add (juce::String ("Bus ") + ecokey::busLetter (b));
    a.add ("ECO MIX");
    return a;                                    // the index is the key number (0 input, 1-24, 25-30, 31)
}

void CoreProcessor::ecoFactors (int& live, int& render) const
{
    // the Ecosystem's two qualities (ecosystem-design.md §6): Mix 2x at 44.1/48 kHz, 1x at 88.2/96 and above;
    // Render 4x / 2x / 1x (all about 176-192 kHz inside)
    const int rc = fs < 60000.0 ? 0 : (fs < 120000.0 ? 1 : 2);
    const int mix[3] = { 2, 1, 1 }, ren[3] = { 4, 2, 1 };
    auto fit = [this] (int f) { int r = 1; while (r * 2 <= f && r * 2 <= maxFactor) r *= 2; return r; };
    live = fit (mix[rc]); render = fit (ren[rc]);
}

int CoreProcessor::ecoLatencyTarget() const
{
    if (! cfg.ecosystemLatency) return 0;
    return 64 * (fs > 130000.0 ? 4 : (fs > 70000.0 ? 2 : 1));      // 64 / 128 / 256: about 1.3 ms at every rate
}

int CoreProcessor::scopeAmp() const
{
    const int a = (int) apvts.state.getProperty ("scopeAmp", 0);
    return a <= 0 ? 0 : juce::jlimit (1, 32, juce::nextPowerOfTwo (a));
}

void CoreProcessor::setScopeAmp (int amp)
{
    amp = amp <= 0 ? 0 : juce::jlimit (1, 32, juce::nextPowerOfTwo (amp));
    if (amp == 0) apvts.state.removeProperty ("scopeAmp", nullptr);      // AUTO: a session that never zoomed stays as it was
    else apvts.state.setProperty ("scopeAmp", amp, nullptr);
}

juce::StringArray CoreProcessor::diagramProblems() const
{
    juce::StringArray p;
    if (cfg.diagram.empty()) { p.add ("no blocks described (Config::diagram, see modules/core396/INTEGRATION.md)"); return p; }
    int filters = 0, detectors = 0;
    for (const auto& b : cfg.diagram)
    {
        if (b.kind == Config::DiagramBlock::filter) ++filters;
        else if (b.name.trim().isEmpty()) p.add ("a module block has no name");
        if (b.detector) ++detectors;
        if (b.onParam.isNotEmpty() && apvts.getParameter (b.onParam) == nullptr) p.add ("onParam \"" + b.onParam + "\" is not a parameter");
    }
    const int stages = (cfg.zeroLatency && ! cfg.ownOversampling) ? 0 : juce::jlimit (1, 3, cfg.numModules) + 1;   // fr2
    if (filters != stages)
        p.add (juce::String (filters) + " filter blocks, but the Core runs " + juce::String (stages) + " filter stages (numModules "
               + juce::String (cfg.numModules) + " + 1)");
    if (detectors == 0 && (cfg.wantsKey || pAhead != nullptr)) p.add ("no block marked detector, but the plug-in has KEY or AHEAD");
    return p;
}

int CoreProcessor::busKeyOffset() const
{
    // Bus keys are matched by DAW block, not by the latency each plug-in reports. REAPER tells every plug-in in a
    // block the same position T (it does not take the delay compensation in front of a plug-in off the position),
    // and it runs the buses' block T before the master's block T. So a bus key stored at T - offset and read at
    // T - offset is always there when the master asks for it, and it is the block REAPER is mixing into the master
    // at that moment (exactly, when the buses report the same latency). Before 0.6.1 the master read at T: the
    // last <sender latency> samples of every block weren't written yet (a choppy key, silent with small blocks).
    // The offset is the standard Ecosystem latency, so senders on an older Core (which store at T - their own
    // latency, the standard one when they follow the Ecosystem's rules) land on the same positions.
    return 64 * (fs > 130000.0 ? 4 : (fs > 70000.0 ? 2 : 1));
}

int CoreProcessor::aheadSamplesFor (int index) const
{
    if (! hasAhead()) return 0;
    return (int) std::lround (kAheadMs[juce::jlimit (0, 4, index)] * 1.0e-3 * fs);   // whole session-rate samples
}

int CoreProcessor::alignSamples() const
{
    static constexpr int base[4] = { 1024, 4096, 8192, 16384 };     // Short / Normal / Safe / Max at 44.1/48 kHz
    return base[juce::jlimit (0, 3, choiceIndex (pAlign))] * (fs > 130000.0 ? 4 : (fs > 70000.0 ? 2 : 1));
}

void CoreProcessor::ecoService()
{
    beforeEcoService();
    eco.service (ecoBusSending(), ecoSendKey(), fs);

    // 0.8.0: what The Core says (ECO OS, the session's REAL-TIME / RENDER), then who this plug-in is, for The Core
    if (sysBus == nullptr) sysBus = ::eco::sys::attach();
    const auto v = ::eco::sys::readControl (sysBus);
    sysRt.store (v.rtFactor); sysRender.store (v.renderFactor);
    sysMode.store (! v.corePresent ? 0 : (v.ecoOs ? 2 : 1));
    const int b = ecoBus();
    sysBusProfile.store (v.corePresent && b >= 0 ? v.busProfile[b] : -1);
    sysBusFlags.store (v.corePresent && b >= 0 ? v.busFlags[b] : 0u);

    if (sysBus == nullptr || ! eco.connected()) return;
    const std::string name = cfg.pluginName.toStdString(), version = cfg.about.version.toStdString();
    std::string prof[::eco::sys::kProfiles];
    ::eco::sys::MemberInfo m;
    m.name = name.c_str(); m.version = version.c_str(); m.core = CORE396_VERSION;
    for (int i = 0; i < ::eco::sys::kProfiles; ++i)
    {
        prof[i] = i < cfg.profileNames.size() ? cfg.profileNames[i].toStdString() : std::string();
        m.profiles[i] = prof[i].c_str();
    }
    m.sends = ecoBusSending(); m.sendChannel = ecoSendKey(); m.listens = ecoKeyKey();
    m.latency = latencyNow.load(); m.factor = activeFactor.load(); m.osState = (uint32_t) osState();
    // GR: the most since the last publish that had audio (big host blocks can leave a 20 ms tick without any);
    // 0 once no audio has come for 250 ms (stopped)
    const uint32_t fr = grFrames.load (std::memory_order_relaxed);
    const juce::int64 nowT = ::eco::nowMs();
    if (fr != grFramesSeen) { grFramesSeen = fr; grLast = grHold.exchange (0.f); grLastMs = nowT; }
    else if (nowT - grLastMs > 250) grLast = 0.f;
    m.grDb = grLast; m.profileNow = profileNow.load(); m.sampleRate = (uint32_t) juce::roundToInt (fs);
    member.publish (sysBus, eco.instanceId(), m);
}

int CoreProcessor::osState() const
{
    if (! cfg.ownOversampling) return ::eco::sys::kOwnSettings;
    if (sysMode.load (std::memory_order_relaxed) == 2) return ::eco::sys::kTheCore;
    return ecoOversampling() ? ::eco::sys::kOwnEco : ::eco::sys::kOwnSettings;
}

int CoreProcessor::effectiveFactor (bool offline) const
{
    if (! cfg.ownOversampling) return 1;
    const int mode = sysMode.load (std::memory_order_relaxed);
    if (mode == 2 || (mode == 1 && ecoOversampling()))
    {
        const int f = offline ? sysRender.load (std::memory_order_relaxed) : sysRt.load (std::memory_order_relaxed);
        if (f > 0) return fitFactor (f);
    }
    if (ecoOversampling())
    {
        int live = 1, render = 1;
        ecoFactors (live, render);
        return offline ? render : live;
    }
    // 0.8.0: no render mode any more: OVERSAMPLE while playing, RENDER when the host renders offline
    return fitFactor (kFactors[juce::jlimit (0, 3, choiceIndex (offline ? pOsRender : pOsLive))]);
}

juce::StringArray CoreProcessor::coreIdsNotInPresets() const
{
    return { cfg.id.power, cfg.id.phase, cfg.id.osLive, cfg.id.osRender, cfg.id.meterMode,
             cfg.id.ecoOS, cfg.id.ecoBus, cfg.id.ecoSend, cfg.id.ecoKey, cfg.id.ecoAlign };
}

CoreProcessor::CoreProcessor (Config c, juce::AudioProcessorValueTreeState::ParameterLayout pluginParameters)
    : AudioProcessor (coreBuses (c)),
      apvts (*this, nullptr, juce::Identifier (c.stateTag), addCoreParameters (c, std::move (pluginParameters))),
      cfg (std::move (c))
{
   #if defined (JucePlugin_VersionString)
    if (cfg.about.version.isEmpty()) cfg.about.version = JucePlugin_VersionString;
   #endif
    if (cfg.about.copyright.isEmpty())
        cfg.about.copyright = juce::String::fromUTF8 ("\xc2\xa9 ") + juce::String (__DATE__).getLastCharacters (4) + " " + cfg.about.developer;   // the build year
    auto raw = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pPower = raw (cfg.id.power); pFilter = raw (cfg.id.filter); pPhase = raw (cfg.id.phase);
    pOsLive = raw (cfg.id.osLive); pOsRender = raw (cfg.id.osRender);
    pIn = raw (cfg.id.input); pOut = raw (cfg.id.output); pPP = raw (cfg.id.pushPull); pMix = raw (cfg.id.mix);
    pEcoOS = raw (cfg.id.ecoOS); pBus = raw (cfg.id.ecoBus); pSend = raw (cfg.id.ecoSend); pKey = raw (cfg.id.ecoKey);
    pAlign = raw (cfg.id.ecoAlign);
    pAhead = cfg.lookAhead ? raw (cfg.id.ahead) : nullptr;
    auto excluded = coreIdsNotInPresets();
    excluded.addArray (cfg.notInPresets);
    presetManager = std::make_unique<PresetManager> (apvts, cfg.pluginName, cfg.factoryPresets, excluded);
    // parameter links (if the plug-in adds any): every recall is one transaction for them, every capture keeps
    // what a follower plays
    PresetManager::CoreHooks hooks;
    hooks.beginRecall = [this] { if (links != nullptr) links->beginRecall(); };
    hooks.endRecall   = [this] { if (links != nullptr) links->endRecall(); };
    hooks.project     = [this] (PresetValues& v) { if (links != nullptr) links->projectHeldValues (v); };
    presetManager->setCoreHooks (std::move (hooks));
    coreTimer.startTimerHz (50);                 // latency for the host, the Ecosystem (slots, heartbeat, names), links
}

CoreProcessor::~CoreProcessor() { coreTimer.stopTimer(); }

juce::AudioProcessor::BusesProperties CoreProcessor::coreBuses (const Config& c)
{
    auto b = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                              .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    if (c.sidechainBus.isNotEmpty())                    // Free Rider edition (fr1)
        b = b.withInput (c.sidechainBus, juce::AudioChannelSet::stereo(), true);
    return b;
}

ParameterLinkGroup& CoreProcessor::addLinkGroup (LinkGroupConfig c)
{
    if (links == nullptr) links = std::make_unique<ParameterLinks> (apvts);
    return links->addGroup (std::move (c));
}

namespace
{
    // finite or not, from the exponent bits, so it still works where a plug-in builds the Core with fast-math
    inline bool finiteSample (float x) noexcept  { uint32_t u; std::memcpy (&u, &x, sizeof u); return (u & 0x7f800000u) != 0x7f800000u; }
    inline bool finiteSample (double x) noexcept { uint64_t u; std::memcpy (&u, &x, sizeof u); return (u & 0x7ff0000000000000ull) != 0x7ff0000000000000ull; }
}

void CoreProcessor::coreTimerTick()
{
    reportLatency();
    ecoService();
    if (links != nullptr) links->service();     // parameter links: followers' parameters, editors
}

void CoreProcessor::reportLatency()
{
    // the audio thread works out the latency (and lines everything up with it at once); the host is told from here,
    // the message thread, so nothing on the audio thread talks to the host
    const int l = latencyNow.load();
    if (l != getLatencySamples()) setLatencySamples (l);
}

bool CoreProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    if (l.inputBuses.size() > 1)                        // Free Rider edition (fr1): the sidechain bus
    {
        const auto sc = l.inputBuses[1];
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

// impulse response (session rate) of the linear part that the alignment corrects:
// up-sampling > every filter section of the mode in series > down-sampling
void CoreProcessor::measureLinear (int setIndex, int mode, std::vector<double>& h)
{
    auto& set = sets[(size_t) setIndex];
    auto& f = set.dryF[mode];
    int len = 4096; while (len < (int) std::ceil (0.04 * fs)) len <<= 1;      // >= 40 ms
    h.assign ((size_t) len, 0.0);
    juce::AudioBuffer<double> tmp (numCh, maxBlock);
    if (set.osDry) set.osDry->reset();
    f.reset();
    for (int pos = 0; pos < len; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, len - pos);
        tmp.clear();
        if (pos == 0) tmp.setSample (0, 0, 1.0);
        juce::dsp::AudioBlock<double> block (tmp.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
        if (set.osDry)
        {
            auto up = set.osDry->processSamplesUp (block);
            double* u = up.getChannelPointer (0);
            for (size_t i = 0; i < up.getNumSamples(); ++i) u[i] = f.dry (0, u[i]);
            set.osDry->processSamplesDown (block);
        }
        else
        {
            double* u = tmp.getWritePointer (0);
            for (int i = 0; i < n; ++i) u[i] = f.dry (0, u[i]);
        }
        for (int i = 0; i < n; ++i) h[(size_t) (pos + i)] = tmp.getSample (0, i);
    }
    if (set.osDry) set.osDry->reset();
    f.reset();
}

void CoreProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    maxBlock = juce::jmax (16, samplesPerBlock);
    if (links != nullptr) links->freeze();      // no group can be added once processing may start
    numCh = juce::jlimit (1, 2, getTotalNumOutputChannels());
    maxFactor = fs < 60000.0 ? cfg.maxFactorUpTo48k : (fs < 120000.0 ? cfg.maxFactorUpTo96k : cfg.maxFactorAbove96k);
    maxFactor = juce::jlimit (1, 8, maxFactor);
    if (zeroLat()) maxFactor = 1;                       // Free Rider edition (fr1): only the 1x set exists

    std::vector<double> hs[4][3];
    maxEngineLat = 0;
    maxAhead = hasAhead() ? (int) std::lround (kAheadMs[4] * 1.0e-3 * fs) : 0;     // 6 ms
    for (int i = 0; i < 4; ++i)
    {
        auto& set = sets[(size_t) i];
        set.factor = kFactors[i];
        set.usable = set.factor <= maxFactor;
        set.osWet.reset(); set.osDry.reset(); set.engine.reset();
        if (! set.usable) continue;
        if (set.factor > 1)
        {
            using OS = juce::dsp::Oversampling<double>;
            set.osWet = std::make_unique<OS> ((size_t) numCh, (size_t) i, OS::filterHalfBandPolyphaseIIR, true, true);
            set.osDry = std::make_unique<OS> ((size_t) numCh, (size_t) i, OS::filterHalfBandPolyphaseIIR, true, true);
            set.osWet->initProcessing ((size_t) maxBlock);
            set.osDry->initProcessing ((size_t) maxBlock);
        }
        const double fo = fs * set.factor;
        for (int m = 0; m < 3; ++m)
        {
            set.filtersOn[m] = m > 0 && fo >= 88000.0;              // the filters only run at 88.2 kHz or more inside
            const auto L = layoutFor (m);
            set.wetF[m].configure (L, fo, set.filtersOn[m]);
            set.dryF[m].configure (L, fo, set.filtersOn[m]);
        }
        set.engine = createEngine();
        set.engine->prepare (fs, set.factor, maxBlock * set.factor, numCh);
        set.engine->reset();
        for (auto& d : set.engine->aheadDel) { d.prepare (maxAhead * set.factor); d.reset(); }
        set.engine->setAhead (0);
        maxEngineLat = juce::jmax (maxEngineLat, set.engine->maxLatencySamples(), set.engine->latencySamples());
        for (int m = 0; m < 3; ++m) { measureLinear (i, m, hs[i][m]); set.tau[m] = pa::dcDelay (hs[i][m]); }
    }

    // ---- output alignment: the same total latency in every OVERSAMPLE x FILTER setting
    // ANALOG: a fractional delay lands the low-frequency delay on whole samples (88.2 kHz and up; below: rounded)
    // LINEAR: a correction FIR removes the filters' phase (1 ms before the main tap, 0.3 ms after)
    const int dfd = (fs >= 60000.0 && ! zeroLat()) ? 8 : 0;   // fr1: no fractional alignment at zero latency
    const int P = (int) std::lround (1.0e-3 * fs), R = (int) std::lround (0.3e-3 * fs);
    int Ta = 0, Tl = 0;
    for (int i = 0; i < 4; ++i)
        for (int m = 0; m < 3; ++m)
        {
            if (! sets[(size_t) i].usable) continue;
            if (zeroLat() && m > 0) continue;           // fr1: FILTER is always OFF there
            const double t = sets[(size_t) i].tau[m];
            Ta = juce::jmax (Ta, dfd > 0 ? (int) std::ceil (t - 1e-9) + dfd : (int) std::lround (t));
            Tl = juce::jmax (Tl, P + (int) std::ceil (t - 1e-9));
        }
    int maxLen = 1;
    for (int i = 0; i < 4; ++i)
    {
        auto& set = sets[(size_t) i];
        if (! set.usable) continue;
        for (int m = 0; m < 3; ++m)
        {
            const double t = set.tau[m];
            if (dfd > 0)
            {
                const double d = Ta - t; const int fl = (int) std::floor (d + 1e-9);
                set.fir[0][m] = pa::fracDelayFir (dfd, juce::jmax (0.0, d - fl)); set.pad[0][m] = fl - dfd;
            }
            else { set.fir[0][m] = { 1.0 }; set.pad[0][m] = Ta - (int) std::lround (t); }
            set.fir[1][m] = pa::linearPhaseFir (hs[i][m], t, P, R);
            set.pad[1][m] = Tl - (P + (int) std::ceil (t - 1e-9));
            maxLen = juce::jmax (maxLen, (int) set.fir[1][m].size(), (int) set.fir[0][m].size());
        }
    }
    fixedLat[0] = Ta; fixedLat[1] = Tl;
    // delay lines: the Ecosystem's fixed latency pads the linear path; a channel key's Align (up to Max) delays the input
    const int core = juce::jmax (juce::jmax (Ta, Tl) + maxEngineLat + maxAhead, ecoLatencyTarget());
    const int maxAlign = cfg.wantsKey ? 16384 * 4 : 0;
    for (int c = 0; c < 2; ++c)
    {
        firWet[c].prepare (maxLen + 1); firDry[c].prepare (maxLen + 1);
        padWet[c].prepare (core + 2); padDry[c].prepare (core + 2);
        engDelay[c].prepare (maxEngineLat + maxAhead + 2);    // the dry waits for the engine's latency and AHEAD
        scAlign[c].prepare (maxAlign + 1);                     // fr1
        bypassDelay[c].prepare (core + maxAlign + 2);
        keyAlign[c].prepare (maxAlign + 1);
        listenDelay[c].prepare (core + 2);
    }
    wetBuf.setSize (2, maxBlock, false, true, true);
    dryBuf.setSize (2, maxBlock, false, true, true);
    rawBuf.setSize (2, maxBlock, false, true, true);
    pubBuf.setSize (2, maxBlock, false, true, true);
    keyBuf.setSize (2, maxBlock, false, true, true);
    keyUp.setSize (2, maxBlock * 8, false, true, true);
    scBuf.setSize (2, maxBlock, false, true, true);            // fr1
    scUp.setSize (2, maxBlock * 8, false, true, true);
    for (int s2 = 0; s2 < kMaxGrStages; ++s2)
        for (int c = 0; c < 2; ++c) grTraceBuf[s2][c].assign ((size_t) maxBlock * 8, 0.f);
    for (int s2 = 0; s2 <= kMaxGrStages; ++s2)
        for (int c = 0; c < 2; ++c) grBase[s2][c].assign ((size_t) maxBlock, 0.f);
    meterSeg = juce::jlimit (16, 4096, (int) std::lround (0.002 * fs));
    frameFill = 0;
    for (auto& st : frameGr) st[0] = st[1] = 0.f;
    eco.prepare (maxBlock);
    renderWaitOk = true;
    lastPosValid = false;

    const double inDb = cfg.ioInFooter ? (double) pIn->load() : 0.0;                                  // 0.8.2 (from 33610)
    const double outDb = cfg.ioInFooter ? pOut->load() - (pPP->load() > 0.5f ? inDb : 0.0) : 0.0;
    inGain.reset (fs, 0.02);   inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inDb));
    outGain.reset (fs, 0.02);  outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outDb));
    mixAmt.reset (fs, 0.02);   mixAmt.setCurrentAndTargetValue (cfg.mixInFooter ? pMix->load() / 100.0 : 1.0);   // fr2
    for (int k = 0; k < 2; ++k) { userBuf[k].assign ((size_t) maxBlock * 8, 0.f); userBase[k].assign ((size_t) maxBlock, 0.f); }
    frameUser[0] = frameUser[1] = 0.0; frameUserN = 0;
    deltaAmt.reset (fs, 0.01); deltaAmt.setCurrentAndTargetValue (delta.load() ? 1.0 : 0.0);
    powerAmt.reset (fs, 0.01); powerAmt.setCurrentAndTargetValue (pPower->load() > 0.5f ? 1.0 : 0.0);
    audibleAmt.reset (fs, 0.01); audibleAmt.setCurrentAndTargetValue (theCoreKeyOnly() ? 0.0 : 1.0);
    meterIn.prepare (fs, numCh); meterOut.prepare (fs, numCh);

    const int f = effectiveFactor (isNonRealtime());
    activeSet = 0;
    for (int i = 0; i < 4; ++i) if (kFactors[i] == f) activeSet = i;
    activeFactor = f;
    filtersRunning = sets[(size_t) activeSet].filtersOn[juce::jlimit (0, 2, choiceIndex (pFilter))];
    lastMode = -1; lastPhase = -1; lastEngineLat = -1; lastKeyExt = -1; lastAhead = -1;
    updateLatency (zeroLat() ? 0 : juce::jlimit (0, 1, choiceIndex (pPhase)),
                   juce::jlimit (0, maxEngineLat, sets[(size_t) activeSet].engine->latencySamples()), ecoKeyKey() > 0 ? 1 : 0,
                   aheadSamplesFor (aheadIndex()));
    recoverPending = false;
    reportLatency();                         // the host reads the latency right after prepareToPlay
    ecoService();
}

void CoreProcessor::switchSet (int index)
{
    activeSet = index;
    auto& set = sets[(size_t) index];
    if (set.osWet) set.osWet->reset();
    if (set.osDry) set.osDry->reset();
    set.engine->reset();
    for (auto& d : set.engine->aheadDel) d.reset();
    for (int m = 0; m < 3; ++m) { set.wetF[m].reset(); set.dryF[m].reset(); }
    for (int c = 0; c < 2; ++c) { padWet[c].clear(); padDry[c].clear(); firWet[c].clear(); firDry[c].clear(); engDelay[c].clear(); }
}

void CoreProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    hostBypass = true;                    // the host's bypass: the same click-free, latency-matched path as POWER off
    processBlock (buffer, midi);
    hostBypass = false;
}

void CoreProcessor::updateLatency (int ph, int el, int keyExt, int ah)
{
    const int key = ecoKeyKey();
    // a channel key (1-24) is read through the Align buffer (siblings are not ordered by the DAW); bus keys and
    // ECO MIX need no buffer: the buses feed the listener, so the DAW runs them first (ecosystem-design.md §4), and
    // they are matched block for block (busKeyOffset())
    const int kd = (keyExt && ecokey::isChannel (key)) ? alignSamples() : 0;
    ah = juce::jlimit (0, maxAhead, ah);
    if (ph == lastPhase && el == lastEngineLat && keyExt == lastKeyExt && kd == keyDelay && ah == lastAhead) return;
    if (keyExt != lastKeyExt || kd != keyDelay) { for (auto& d : keyAlign) d.clear(); for (auto& d : scAlign) d.clear(); }
    lastPhase = ph; lastEngineLat = el; lastKeyExt = keyExt; keyDelay = kd; lastAhead = ah;
    // AHEAD first uses the room left inside the Ecosystem's fixed latency; only what doesn't fit adds latency
    const int base = fixedLat[ph] + el + ah;
    const int core = juce::jmax (base, ecoLatencyTarget());
    ecoPad = core - base;
    aheadNow = ah;
    aheadCost = core - juce::jmax (fixedLat[ph] + el, ecoLatencyTarget());
    latencyNow = core + keyDelay;            // reported to the host by reportLatency() on the message thread
}

void CoreProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int nc = juce::jmin (numCh, buffer.getNumChannels());
    if (total == 0 || nc == 0) return;
    if (sets[(size_t) activeSet].engine == nullptr) return;          // not prepared yet

    // ---- where this block sits on the DAW timeline (the Ecosystem stores and reads by it). Like Free Rider:
    // while playing, or while the position moves on by exactly one block (a render that doesn't report playing)
    const bool offline = isNonRealtime();
    rendering = offline;
    bool havePos = false, playing = false;
    juce::int64 pos = 0;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
        {
            if (auto t = p->getTimeInSamples()) { pos = *t; havePos = true; }
            playing = p->getIsPlaying() || p->getIsRecording();
        }
    timelineOk = havePos && (playing || (lastPosValid && pos == lastPos + lastN));
    lastPos = pos; lastN = total; lastPosValid = havePos;
    blockTime = pos;

    // Free Rider edition (fr1): where the host put the sidechain bus in this buffer (none = not connected)
    scFirst = -1; scChannels = 0;
    if (cfg.sidechainBus.isNotEmpty() && getBusCount (true) > 1)
        if (auto* scb = getBus (true, 1); scb != nullptr && scb->isEnabled() && scb->getNumberOfChannels() > 0)
        {
            const int first = getChannelIndexInProcessBlockBuffer (true, 1, 0);
            const int cnt = juce::jmin (2, scb->getNumberOfChannels(), buffer.getNumChannels() - first);
            if (first >= 0 && cnt > 0) { scFirst = first; scChannels = cnt; }
        }

    // ---- once per block: which oversampling, which filter mode, the latency
    const int f = effectiveFactor (offline);
    int want = 0;
    for (int i = 0; i < 4; ++i) if (kFactors[i] == f) want = i;
    if (want != activeSet && sets[(size_t) want].usable) switchSet (want);
    else if (recoverPending) switchSet (activeSet);         // after a non-finite output: every filter and the engine afresh
    recoverPending = false;
    auto& set = sets[(size_t) activeSet];
    if (links != nullptr) links->resolve();     // parameter links: this block's effective values, before update()

    const int mode = cfg.ownOversampling ? juce::jlimit (0, 2, choiceIndex (pFilter)) : 0;
    if (mode != lastMode)
    {
        set.wetF[mode].reset(); set.dryF[mode].reset();
        lastMode = mode;
    }
    set.engine->update();
    updateLatency (zeroLat() ? 0 : juce::jlimit (0, 1, choiceIndex (pPhase)),
                   juce::jlimit (0, maxEngineLat, set.engine->latencySamples()), ecoKeyKey() > 0 ? 1 : 0,
                   aheadSamplesFor (aheadIndex()));
    set.engine->setAhead (lastAhead * set.factor);            // AHEAD at the engine's rate
    if (ecoKeyKey() <= 0) { keyStatus = kKeyInput; keyLatePct = 0.f; }
    filtersRunning = set.filtersOn[mode];
    activeFactor = set.factor;

    const double inDb = cfg.ioInFooter ? (double) pIn->load() : 0.0;                                  // 0.8.2 (from 33610)
    inGain.setTargetValue (juce::Decibels::decibelsToGain (inDb));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (cfg.ioInFooter ? pOut->load() - (pPP->load() > 0.5f ? inDb : 0.0) : 0.0));
    mixAmt.setTargetValue (cfg.mixInFooter ? juce::jlimit (0.0, 1.0, pMix->load() / 100.0) : 1.0);     // fr2: no MIX = 100 %
    deltaAmt.setTargetValue (delta.load() ? 1.0 : 0.0);
    powerAmt.setTargetValue (pPower->load() > 0.5f && ! hostBypass && ! theCoreBypass() ? 1.0 : 0.0);
    audibleAmt.setTargetValue (theCoreKeyOnly() ? 0.0 : 1.0);

    for (int start = 0; start < total; start += maxBlock)
        processChunk (buffer, start, juce::jmin (maxBlock, total - start), offline);
    for (int c = nc; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
}

void CoreProcessor::readKey (int key, juce::int64 t0, int n, bool offline)
{
    double* kb[2] { keyBuf.getWritePointer (0), keyBuf.getWritePointer (1) };
    if (! timelineOk || ! eco.connected())
    {
        for (auto* p : kb) std::fill (p, p + n, 0.0);
        keyStatus = kKeyStopped;
        return;
    }
    const int rate = (int) std::lround (fs);
    auto r = eco.read (key, t0, n, rate, kb);
    if (offline && renderWaitOk && (r.missing > 0 || r.senders == 0))
    {
        // rendering: there is time to wait for a sender that is behind or has not started yet
        // (but never stall the whole render: after one wait that runs out, stop waiting).
        // Offline only, only with an Ecosystem key: at most 300 ms per render (prepareToPlay re-arms it). The wait is
        // what makes a render sample-exact when the host renders the sender on another thread; if it renders both
        // on one thread the wait can't help, costs 300 ms once, and the rest of the render goes on without waiting.
        const auto start = juce::Time::getMillisecondCounter();
        bool waiting = true;
        while (waiting && juce::Time::getMillisecondCounter() - start < 300)
        {
            juce::Thread::sleep (1);
            r = eco.read (key, t0, n, rate, kb);
            waiting = r.missing > 0 || r.senders == 0;
        }
        if (waiting) renderWaitOk = false;
    }
    for (auto* p : kb)                       // another plug-in (or older bus code) may have sent a NaN or infinity
        for (int i = 0; i < n; ++i) if (! finiteSample (p[i])) p[i] = 0.0;
    const float pct = r.senders > 0 ? 100.f * (float) r.missing / (float) (r.senders * n) : 0.f;
    keyLatePct = keyLatePct.load() + 0.1f * (pct - keyLatePct.load());
    keyStatus = r.senders == 0 ? kKeyNoSender : (r.missing > 0 ? kKeyLate : kKeyOk);
}

void CoreProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int n, bool offline)
{
    auto& set = sets[(size_t) activeSet];
    const int nc = juce::jmin (numCh, buffer.getNumChannels());
    const int mode = lastMode, ph = lastPhase, el = lastEngineLat, ah = lastAhead, totalLat = latencyNow.load();
    const int key = ecoKeyKey();
    const bool keyExt = lastKeyExt > 0;
    const juce::int64 t = blockTime + start;
    const int F = set.factor, nu = n * F, stages = grStageCount();

    double* wet[2] { wetBuf.getWritePointer (0), wetBuf.getWritePointer (1) };
    double* dry[2] { dryBuf.getWritePointer (0), dryBuf.getWritePointer (1) };
    double* raw[2] { rawBuf.getWritePointer (0), rawBuf.getWritePointer (1) };
    double* pub[2] { pubBuf.getWritePointer (0), pubBuf.getWritePointer (1) };
    double* kb[2]  { keyBuf.getWritePointer (0), keyBuf.getWritePointer (1) };
    for (int c = 0; c < nc; ++c)
    {
        const float* in = buffer.getReadPointer (c, start);
        for (int i = 0; i < n; ++i) raw[c][i] = finiteSample (in[i]) ? (double) in[i] : 0.0;   // a NaN or infinity in = 0
    }
    // with a channel key the audio waits for it (Align), so key and audio meet at the same moment
    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < n; ++i) dry[c][i] = keyDelay > 0 ? keyAlign[c].process (raw[c][i], keyDelay) : raw[c][i];
    for (int i = 0; i < n; ++i)
    {
        const double g = inGain.getNextValue();
        for (int c = 0; c < nc; ++c) wet[c][i] = dry[c][i] * g;
    }

    // ---- Free Rider edition (fr1): the sidechain, waiting the same Align as the audio, at the engine's rate
    set.engine->scPtr[0] = set.engine->scPtr[1] = nullptr;
    set.engine->scCh = 0;
    if (scChannels > 0)
    {
        for (int c = 0; c < scChannels; ++c)
        {
            const float* src = buffer.getReadPointer (scFirst + c, start);
            double* d = scBuf.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                const double x = finiteSample (src[i]) ? (double) src[i] : 0.0;
                d[i] = keyDelay > 0 ? scAlign[c].process (x, keyDelay) : x;
            }
            if (F == 1) set.engine->scPtr[c] = d;
            else
            {
                double* u = scUp.getWritePointer (c);
                for (int i = 0; i < n; ++i) std::fill (u + i * F, u + (i + 1) * F, d[i]);
                set.engine->scPtr[c] = u;
            }
        }
        set.engine->scCh = scChannels;
    }

    // ---- the key for the engine, at its rate (read at the timeline position of the audio entering the modules)
    set.engine->keyPtr[0] = set.engine->keyPtr[1] = nullptr;
    if (keyExt)
    {
        readKey (key, ecokey::isChannel (key) ? t - keyDelay : t - busKeyOffset(), n, offline);
        if (nc == 1) for (int i = 0; i < n; ++i) kb[0][i] = 0.5 * (kb[0][i] + kb[1][i]);
        if (F == 1) { set.engine->keyPtr[0] = kb[0]; set.engine->keyPtr[1] = kb[1]; }
        else
            for (int c = 0; c < 2; ++c)
            {
                double* u = keyUp.getWritePointer (c);
                for (int i = 0; i < n; ++i) std::fill (u + i * F, u + (i + 1) * F, kb[c][i]);
                set.engine->keyPtr[c] = u;
            }
    }
    // ---- Free Rider edition (fr2): the plug-in's own traces
    for (int k = 0; k < 2; ++k)
    {
        if (k < cfg.userTraces) { std::fill (userBuf[k].begin(), userBuf[k].begin() + nu, 0.f); set.engine->userPtr[k] = userBuf[k].data(); }
        else set.engine->userPtr[k] = nullptr;
    }
    // ---- gain-reduction traces for the meters
    for (int s2 = 0; s2 < kMaxGrStages; ++s2)
        for (int c = 0; c < 2; ++c)
        {
            if (s2 < stages) { std::fill (grTraceBuf[s2][c].begin(), grTraceBuf[s2][c].begin() + nu, 0.f); set.engine->grPtr[s2][c] = grTraceBuf[s2][c].data(); }
            else set.engine->grPtr[s2][c] = nullptr;
        }

    // ---- wet: up > the plug-in's modules with the filter stages > down
    juce::dsp::AudioBlock<double> wb (wet, (size_t) nc, (size_t) n);
    if (set.osWet)
    {
        auto up = set.osWet->processSamplesUp (wb);
        double* u[2] { up.getChannelPointer (0), nc > 1 ? up.getChannelPointer (1) : nullptr };
        set.engine->process (u, nc, (int) up.getNumSamples(), set.wetF[mode]);
        set.osWet->processSamplesDown (wb);
    }
    else set.engine->process (wet, nc, n, set.wetF[mode]);

    // ---- dry: the same linear path (every filter section in series), so MIX and DELTA line up exactly
    auto& df = set.dryF[mode];
    juce::dsp::AudioBlock<double> db (dry, (size_t) nc, (size_t) n);
    if (set.osDry)
    {
        auto up = set.osDry->processSamplesUp (db);
        for (int c = 0; c < nc; ++c)
        {
            double* u = up.getChannelPointer ((size_t) c);
            for (size_t i = 0; i < up.getNumSamples(); ++i) u[i] = df.dry (c, u[i]);
        }
        set.osDry->processSamplesDown (db);
    }
    else
        for (int c = 0; c < nc; ++c)
            for (int i = 0; i < n; ++i) dry[c][i] = df.dry (c, dry[c][i]);

    // ---- base rate: alignment (+ the Ecosystem's padding), output gain, mix, delta / key listen, power
    const auto& fir = set.fir[ph][mode];
    const int pad = juce::jmax (0, set.pad[ph][mode]) + ecoPad;
    const bool listen = keyExt && keyListen.load();
    const bool on = powerAmt.getTargetValue() > 0.5;
    for (int i = 0; i < n; ++i)
    {
        const double og = outGain.getNextValue(), mx = mixAmt.getNextValue(), dl = deltaAmt.getNextValue(), pw = powerAmt.getNextValue();
        for (int c = 0; c < nc; ++c)
        {
            const double w = padWet[c].process (firWet[c].process (fir, wet[c][i]), pad);
            const double d = engDelay[c].process (padDry[c].process (firDry[c].process (fir, dry[c][i]), pad), el + ah);
            const double y = mx * w * og + (1.0 - mx) * d;      // OUTPUT trims the processed signal before the MIX
            const double b = bypassDelay[c].process (raw[c][i], totalLat);
            raw[c][i] = b;                                       // the IN meter reads the input lined up with the output
            const double k = listenDelay[c].process (keyExt ? kb[c][i] : 0.0, totalLat - keyDelay);
            pub[c][i] = pw * y + (1.0 - pw) * b;                // what this plug-in puts out: sent on the Ecosystem
            const double mon = listen ? k : y - dl * d;          // KEY listen, or DELTA: what the plug-in changed
            wet[c][i] = pw * mon + (1.0 - pw) * b;
        }
    }
    // ---- a non-finite value made inside (the input never brings one): mute it, and start every filter and the
    // engine afresh on the next block, so it can't stay in their states
    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < n; ++i)
            if (! finiteSample (wet[c][i]) || ! finiteSample (pub[c][i]))
            {
                wet[c][i] = 0.0; pub[c][i] = 0.0;
                recoverPending = true;
            }

    // ---- send on the Ecosystem Bus. A channel (1-24): at the timeline position this output corresponds to (own
    // latency taken off; a listener reads it through Align). A bus key: block for block (busKeyOffset()), so the master
    // gets it complete and in step with what the DAW mixes, also when this plug-in's latency is past the standard
    if (timelineOk)
    {
        eco.write (0, t - busKeyOffset(), pub, nc, n);
        eco.write (1, t - totalLat, pub, nc, n);
    }
    // ---- 0.8.0 KEY-ONLY (The Core): the key went out above; what the DAW hears fades to silence
    if (audibleAmt.isSmoothing() || audibleAmt.getTargetValue() < 0.5)
        for (int i = 0; i < n; ++i)
        {
            const double a = audibleAmt.getNextValue();
            for (int c = 0; c < nc; ++c) wet[c][i] *= a;
        }

    // ---- gain reduction at the base rate: the deepest of each sample's oversampled values, per stage and added up
    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < n; ++i)
        {
            float sum = 0.f;
            for (int s2 = 0; s2 < stages; ++s2)
            {
                float* g = grTraceBuf[s2][c].data() + i * F;
                float m = 0.f;
                for (int j = 0; j < F; ++j)
                {
                    if (! finiteSample (g[j])) g[j] = 0.f;            // an engine's NaN / infinity never reaches the meters
                    m = juce::jmax (m, g[j]);
                }
                grBase[s2][c][(size_t) i] = m;
            }
            for (int j = 0; j < F; ++j)
            {
                float a = 0.f;
                for (int s2 = 0; s2 < stages; ++s2) a += grTraceBuf[s2][c][(size_t) (i * F + j)];
                sum = juce::jmax (sum, a);
            }
            grBase[kMaxGrStages][c][(size_t) i] = sum;
        }

    // ---- Free Rider edition (fr2): the traces at the base rate (the first of each sample's oversampled values)
    for (int k = 0; k < cfg.userTraces && k < 2; ++k)
        for (int i = 0; i < n; ++i) { const float v = userBuf[k][(size_t) (i * F)]; userBase[k][(size_t) i] = finiteSample (v) ? v : 0.f; }
    // ---- 2 ms meter frames for the panel (a frame carries over into the next block until it is full)
    const bool scopeOn = scopeWanted.load (std::memory_order_relaxed) || scopeViewers.load (std::memory_order_relaxed) > 0;
    const juce::int64 ringAt = scopeRing.position();
    for (int off = 0; off < n;)
    {
        const int m = juce::jmin (meterSeg - frameFill, n - off);
        const double* ri[2] { raw[0] + off, raw[1] + off };
        const double* ro[2] { wet[0] + off, wet[1] + off };
        meterIn.process (ri, nc, m);
        meterOut.process (ro, nc, m);
        for (int c = 0; c < nc; ++c)                       // the signed extremes (OSC)
        {
            float li = frameLo[0][c], hi = frameHi[0][c], lo2 = frameLo[1][c], hi2 = frameHi[1][c];
            for (int i = 0; i < m; ++i)
            {
                const float a = (float) ri[c][i], b = (float) ro[c][i];
                li = juce::jmin (li, a); hi = juce::jmax (hi, a); lo2 = juce::jmin (lo2, b); hi2 = juce::jmax (hi2, b);
            }
            frameLo[0][c] = li; frameHi[0][c] = hi; frameLo[1][c] = lo2; frameHi[1][c] = hi2;
        }
        if (on)
            for (int c = 0; c < nc; ++c)
                for (int s2 = 0; s2 <= kMaxGrStages; ++s2)
                {
                    if (s2 < kMaxGrStages && s2 >= stages) continue;
                    float g = frameGr[s2][c];
                    const float* src = grBase[s2][c].data();
                    for (int i = off; i < off + m; ++i) g = juce::jmax (g, src[i]);
                    frameGr[s2][c] = g;
                }
        for (int k = 0; k < cfg.userTraces && k < 2; ++k)               // fr2
            for (int i = off; i < off + m; ++i) frameUser[k] += userBase[k][(size_t) i];
        frameUserN += m;
        off += m; frameFill += m;
        if (frameFill < meterSeg) break;
        const auto si = meterIn.take(), so = meterOut.take();
        MeterFrame fr;
        for (int c = 0; c < 2; ++c)
        {
            const int cc = juce::jmin (c, nc - 1);
            fr.inPeak[c] = si.peak[cc]; fr.outPeak[c] = so.peak[cc];
            fr.inRms[c] = si.rms[cc];   fr.outRms[c] = so.rms[cc];
            for (int s2 = 0; s2 < kMaxGrStages; ++s2) fr.gr[s2][c] = frameGr[s2][cc];
            fr.grTotal[c] = frameGr[kMaxGrStages][cc];
            if (frameGr[kMaxGrStages][cc] > grHold.load (std::memory_order_relaxed))      // 0.8.0: for The Core's GR meters
                grHold.store (frameGr[kMaxGrStages][cc], std::memory_order_relaxed);
            if (c == 0) grFrames.fetch_add (1, std::memory_order_relaxed);
            fr.inMin[c] = frameLo[0][cc]; fr.inMax[c] = frameHi[0][cc]; fr.outMin[c] = frameLo[1][cc]; fr.outMax[c] = frameHi[1][cc];
        }
        fr.scopeEnd = ringAt + (scopeOn ? off : 0);
        fr.inLufs = si.lufsS; fr.outLufs = so.lufsS;
        fr.samples = frameFill; fr.rate = (float) fs; fr.channels = nc;
        for (int k = 0; k < 2; ++k) fr.user[k] = frameUserN > 0 ? (float) (frameUser[k] / frameUserN) : 0.f;   // fr2
        frameUser[0] = frameUser[1] = 0.0; frameUserN = 0;
        meterFifo.push (fr);
        frameFill = 0;
        for (auto& st : frameGr) st[0] = st[1] = 0.f;
        for (auto& a : frameLo) a[0] = a[1] = 0.f;
        for (auto& a : frameHi) a[0] = a[1] = 0.f;
    }
    if (scopeOn) scopeRing.write (wet, nc, n);              // the GON's samples (the output, as the frames)
    for (int c = 0; c < nc; ++c)
    {
        float* out = buffer.getWritePointer (c, start);
        for (int i = 0; i < n; ++i) out[i] = (float) wet[c][i];
    }
}

// ------------------------------------------------------------------------------------------ state
void CoreProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild (i).hasType (PresetManager::kStateTag) || state.getChild (i).hasType ("ECO")
            || state.getChild (i).hasType (ParameterLinks::kStateTag)) state.removeChild (i, nullptr);
    state.appendChild (presetManager->saveState(), nullptr);
    eco.saveNames (state);                       // the Ecosystem's channel names (Free Rider's format)
    if (links != nullptr && links->isValid()) state.appendChild (links->saveState(), nullptr);   // only with links
    state.setProperty ("core396", CORE396_VERSION, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

// 0.8.0: the render mode (AUTO / ALWAYS / NEVER) is gone. An older session keeps its sound: ALWAYS played the RENDER
// quality also while playing > OVERSAMPLE takes the RENDER value; NEVER rendered with the OVERSAMPLE quality > RENDER
// takes the OVERSAMPLE value. With ECO on nothing changes (ECO chose both before as now).
void CoreProcessor::migrateRenderMode (juce::ValueTree& tree) const
{
    juce::ValueTree mode, live, render, ecoOs;
    for (auto c : tree)
        if (c.hasType ("PARAM"))
        {
            const auto id = c["id"].toString();
            if (id == cfg.id.renderMode) mode = c;
            else if (id == cfg.id.osLive) live = c;
            else if (id == cfg.id.osRender) render = c;
            else if (id == cfg.id.ecoOS) ecoOs = c;
        }
    if (! mode.isValid()) return;
    const int m = juce::roundToInt ((double) mode["value"]);
    const bool ecoOn = ecoOs.isValid() && (double) ecoOs["value"] > 0.5;
    if (! ecoOn && live.isValid() && render.isValid())
    {
        if (m == 1) live.setProperty ("value", render["value"], nullptr);
        else if (m == 2) render.setProperty ("value", live["value"], nullptr);
    }
    tree.removeChild (mode, nullptr);
}

void CoreProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    migrateRenderMode (tree);
    const auto ab = tree.getChildWithName (PresetManager::kStateTag);
    const auto linkState = tree.getChildWithName (ParameterLinks::kStateTag);
    // a session restore is one recall transaction (RecallReason::SessionRestore): what it applies, for the callbacks
    PresetValues values = presetManager->liveSlotValuesIn (ab);
    for (const auto& c : tree)
        if (c.hasType ("PARAM")) values[c["id"].toString()] = (float) (double) c["value"];
    presetManager->beginSessionRestore (values);
    if (ab.isValid())
    {
        presetManager->restoreState (ab.createCopy());
        tree.removeChild (ab, nullptr);
    }
    else presetManager->resetSlots();            // no A/B data (an older version's session): the slots start afresh
    eco.restoreNames (tree);                     // a saved table wins only if it was edited more recently
    tree.removeChild (tree.getChildWithName ("ECO"), nullptr);
    tree.removeProperty ("ecoNames", nullptr);
    if (linkState.isValid()) tree.removeChild (linkState, nullptr);
    if (links != nullptr) links->restoreState (linkState);   // none in the session: followers start from its values
    apvts.replaceState (tree);
    presetManager->endSessionRestore();
}
} // namespace core396
