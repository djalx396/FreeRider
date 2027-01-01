// CoreProcessor: the part every 396 plug-in shares.
//
//   input gain (push-pull) > [ oversampling up > the plug-in's modules with the filter stages between them > down ]
//   > alignment (ANALOG / LINEAR) > output gain > mix with the dry signal > delta > click-free power / bypass
//
// The dry signal takes exactly the same linear path (oversampling filters + every filter section in series +
// alignment), so MIX blends without phase smear and DELTA nulls to silence when the modules do nothing.
// Latency: the Ecosystem's fixed 64 samples (128 at 88.2/96 kHz, 256 above) in every OVERSAMPLE, FILTER and PHASE
// setting (ecosystem-design.md §3); more only for AHEAD (look-ahead) beyond the room left inside that, or while the
// plug-in listens to a channel key.
//
// A plug-in derives from CoreProcessor, passes its Config and its own parameters, and returns its DSP from
// createEngine(): one Engine per oversampling factor (each prepared for its own rate, so switching is instant).
//
// The Ecosystem (ECO), on the Ecosystem Bus (EcoBus.h, the same bus as Free Rider): every instance can sit on a bus
// (A B C D E V) and send what it outputs as that bus's key for the master bus comp, send on one of the 24 channels,
// and (when its engine uses a key) listen to a channel, a bus key or ECO MIX. OVERSAMPLE = ECO uses the
// Ecosystem's Mix / Render quality.
#pragma once

namespace core396
{
// The filter stages of one oversampling rate and filter mode, for up to two channels.
// Stage 0 sits in front of module 1, stage k after module k.
class StageFilters
{
public:
    void configure (const fbl::Layout& layout, double internalRate, bool enabled);
    inline double stage (int ch, int k, double x) noexcept { return bl[ch & 1].process (k, x); }
    inline double dry (int ch, double x) noexcept { return bl[ch & 1].processDry (x); }   // every section in series
    void reset() { bl[0].reset(); bl[1].reset(); }
    bool active() const { return bl[0].active(); }
    int stages() const { return numStages; }
private:
    fbl::BandLimit<4> bl[2];
    int numStages = 0;
};

// The plug-in's DSP at one oversampling factor.
class Engine
{
public:
    virtual ~Engine() = default;
    // internal rate = baseRate * factor; maxBlock is in internal samples
    virtual void prepare (double baseRate, int factor, int maxBlock, int numChannels) = 0;
    virtual void reset() = 0;
    // once per block, before process(), on the audio thread: read the plug-in's parameters here
    virtual void update() {}
    // the oversampled audio, in place. Call f.stage (c, 0, x) in front of module 1 and f.stage (c, k, x) after module k.
    virtual void process (double* const* ch, int numCh, int n, StageFilters& f) = 0;
    // extra latency the engine adds of its own, in base-rate samples; may change between blocks.
    // Not AHEAD: the Core adds that itself.
    virtual int latencySamples() const { return 0; }
    virtual int maxLatencySamples() const { return 0; }

protected:
    // AHEAD (Config::lookAhead): how many samples, at this engine's rate, the audio waits so the detector hears
    // it early: AHEAD in whole session-rate samples x the oversampling factor (0 when AHEAD is 0 or off).
    // Run the detector on the undelayed signal and pass the audio through aheadDelay (c).process() just before
    // the gain cell, every sample, also while that module is off. A dry that the engine blends in itself (a
    // module's own MIX) must be the delayed signal too. The Core sizes the delay (6 ms at 8x) and sets its length.
    int aheadSamples() const noexcept { return aheadNow; }
    AheadDelay& aheadDelay (int c) noexcept { return aheadDel[c & 1]; }

    // ECO > KEY, for this block at the engine's (oversampled) rate, n samples, lined up with the audio.
    // nullptr when the key is the plug-in's own input (or the plug-in does not use a key).
    const double* key (int c) const noexcept { return keyPtr[c & 1]; }
    // Free Rider edition (fr1): the host sidechain input (Config::sidechainBus), for this block at the engine's
    // rate, n samples, lined up with the audio (it waits the same Align as the audio). nullptr when the plug-in has
    // no sidechain bus, or the host leaves it disabled / unconnected. sidechainChannels(): 0, 1 or 2.
    const double* sidechain (int c) const noexcept { return scPtr[juce::jmin (c, juce::jmax (0, scCh - 1)) & 1]; }
    int sidechainChannels() const noexcept { return scCh; }
    // Free Rider edition (fr2): Config::userTraces values of the plug-in's own, one per sample of this process() call
    // (any unit; Free Rider: dB). nullptr when not declared.
    float* userTrace (int k) const noexcept { return (k == 0 || k == 1) ? userPtr[k] : nullptr; }
    // Gain reduction for the meters: write dB (positive = reduction) for every sample of this process() call,
    // per stage (Config::grStages, in that order) and channel. nullptr for a stage the plug-in did not declare.
    // A linked plug-in writes the same to both channels. Core shows the deepest per 2 ms frame, per stage and
    // added up (the stages' gains multiply).
    float* grTrace (int stage, int c) const noexcept { return (stage >= 0 && stage < kMaxGrStages) ? grPtr[stage][c & 1] : nullptr; }

private:
    friend class CoreProcessor;
    const double* keyPtr[2] { nullptr, nullptr };
    const double* scPtr[2] { nullptr, nullptr };   // Free Rider edition (fr1)
    float* userPtr[2] { nullptr, nullptr };        // Free Rider edition (fr2)
    int scCh = 0;
    float* grPtr[kMaxGrStages][2] {};
    int aheadNow = 0;
    AheadDelay aheadDel[2];
    void setAhead (int internalSamples) noexcept { aheadNow = internalSamples; for (auto& d : aheadDel) d.setDelay (internalSamples); }
};

struct Config
{
    juce::String pluginName { "396 Plug-in" };   // window title, preset files, preset folder name
    juce::String stateTag { "STATE396" };       // root tag of the saved state (keep a plug-in's old tag so old sessions open)
    int numModules = 3;                          // 3 modules = 4 filter stages (D C B A), 2 modules = 3 stages
    std::array<int, 4> stageOrder { 0, 1, 2, 3 };   // for the later under-the-hood option
    juce::StringArray grStages;                  // the stages that reduce gain, as named on the meters ("Comp", "Clip");
                                                 // empty = no gain-reduction meters. At most 3.

    // what the credits panel shows (click the plug-in's name or version)
    struct About
    {
        juce::String version;                  // empty = the plug-in's own (CMake VERSION, JucePlugin_VersionString)
        juce::String developer { "396" };
        juce::String tagline;                  // one line: what it is ("LA-2A, LA-3A and RED levelers")
        std::vector<std::pair<juce::String, juce::String>> credits { { "Created by", "ALX" } };   // { role, who }; ALX = the person,
                                               // 396 = the developer / brand (DJ ALX only for DJ and hip hop work, never here)
        juce::String notes;                    // a paragraph: what it models, captures, thanks ...
        juce::String website;                  // shown as a link
        juce::String copyright;                // empty = "(c) <build year> <developer>"
        std::vector<std::pair<juce::String, juce::String>> licences;  // { what, licence text } the plug-in adds; the Core
                                               // lists its own (Airwindows Hypersonic, JUCE, VST) itself
    } about;

    // 0.7.0: the DIAGRAM tab of the credits panel: the plug-in's own stages in signal order. The Core draws its stages
    // around them (IN, INPUT, OVERSAMPLE / FILTER, OUTPUT, MIX, OUT; the dry path, the key, the Ecosystem) and lights every
    // block by the live settings. Empty = one box with the plug-in's name. How to write it for a plug-in that moves
    // onto this Core: modules/core396/INTEGRATION.md (it travels with the module, into every plug-in's source).
    struct DiagramBlock
    {
        juce::String name;                     // "SQUASH"
        juce::String detail;                   // one short line under it ("4:1 compressor")
        enum Kind { module, filter } kind = module;   // filter = one of the Core's filter stages (leave name empty: the
                                               // Core names them in order, D C B A, as on the panel)
        juce::String onParam;                  // the parameter that switches it on (lit when > 0.5); empty = always on
        bool detector = false;                 // it has a detector: the key (ECO > KEY) and AHEAD feed it
    };
    std::vector<DiagramBlock> diagram;

    // parameter IDs: a plug-in can keep its old IDs so its saved sessions still open
    struct Ids
    {
        juce::String power { "power" }, filter { "filter" }, phase { "phase" },
                     osLive { "oslive" }, osRender { "osrender" },
                     renderMode { "rendermode" },   // 0.8.0: no parameter any more; read only to move old sessions over
                     input { "coreIn" }, output { "coreOut" }, pushPull { "corePP" }, mix { "coreMix" },
                     meterMode { "coreMeter" },
                     ecoOS { "coreEcoOS" }, ecoBus { "coreBus" }, ecoSend { "coreSend" }, ecoKey { "coreKey" },
                     ecoAlign { "coreAlign" },
                     ahead { "coreAhead" };      // LA-LA keeps its "ahead"
    } id;

    bool wantsKey = false;          // the engine can listen to a key: shows ECO > KEY
    bool defaultEcoOversampling = true;   // OVERSAMPLE = ECO (the Ecosystem's Mix / Render quality) on a new instance
    bool ecosystemLatency = true;   // report the Ecosystem's fixed 64 / 128 / 256 samples in every mode
    // 0.8.0: false = the plug-in always runs at 1x with FILTER off and the footer shows no FILTER / PHASE / OVERSAMPLE /
    // RENDER (The Core: it sets the session's oversampling, it has none of its own)
    bool ownOversampling = true;
    // Free Rider edition (fr1), both off by default (no other plug-in changes):
    // sidechainBus: the name of a host sidechain input bus (Free Rider: "Music", REAPER track channels 3/4), stereo or
    //   mono, optional for the host. The engine reads it with Engine::sidechain(); it waits the same Align as the audio.
    // zeroLatency: with ownOversampling = false and ecosystemLatency = false, nothing in the Core delays the audio
    //   (1x, no filter stages, no phase alignment): latency 0, plus a channel KEY's Align while one is the key.
    juce::String sidechainBus;
    bool zeroLatency = false;
    // Free Rider edition (fr2), all default to no change:
    // mixInFooter false: MIX runs at 100 %, whatever a session or preset holds, and the DIAGRAM tab shows no MIX (the
    //   dry path only feeds DELTA and the bypass). With zeroLatency the DIAGRAM has no filter stages and no oversampling
    //   band at all: Config::diagram then lists only the plug-in's modules (no filter blocks).
    // userTraces 0..2: the engine writes up to two values of its own per sample (Engine::userTrace), averaged into
    //   every 2 ms meter frame (MeterFrame::user) and kept in the meter history (MeterPlayer::Point::user), so a panel
    //   can draw them in step with the waveform (Free Rider: the rider fader and the duck).
    bool mixInFooter = true;
    int userTraces = 0;

    // AHEAD (look-ahead) for a plug-in with a detector: 0 / 1.5 / 3 / 4.5 / 6 ms. Off = no AHEAD parameter at all.
    bool lookAhead = false;
    int defaultAhead = 0;           // index: 0, 1.5, 3, 4.5, 6 ms
    bool aheadAutomatable = false;  // AHEAD changes the latency, so the host can't automate it (LA-LA: true, for
                                    // the automation its sessions already have)
    bool aheadInFooter = true;      // the footer shows the AHEAD knob; false = the plug-in places a core396::AheadKnob
    // 0.8.2 (from 33610's edition, first in 33610 v0.5.2): INPUT, OUTPUT and P-P in the footer. false = the footer and
    // the DIAGRAM tab leave them out (MIX and AHEAD stay) and the Core runs them at unity, whatever a session or preset
    // holds: for plug-ins whose own controls already set the level into their modules (33610: Headroom + 1166 PUSH).
    bool ioInFooter = true;
    // FreeBass edition of 0.8.2 (FreeBass v0.2.1, for upstream): the footer in two rows for narrow plug-ins.
    // Row 1: INPUT / OUTPUT / P-P (if ioInFooter), MIX, AHEAD, LEVEL meters; row 2: FILTER, PHASE, REAL-TIME | ECO |
    // RENDER, DELTA. Height CoreFooter::kStackedHeight (use CoreFooter::heightFor (config)); width 520 or more.
    bool footerStacked = false;
    // FreeBass edition (FreeBass v0.2, for upstream): false = the footer leaves out its LEVEL meter (the plug-in shows
    // the Core's metering in its own panel, e.g. VerticalLevelMeters); one-row footer then fits 600 px.
    bool meterInFooter = true;

    int defaultFilter = 1;          // 0 OFF, 1 CLEAN, 2 AIR
    int defaultOsLive = 1;          // 0 Off, 1 2x, 2 4x, 3 8x
    int defaultOsRender = 2;
    // highest oversampling per session rate: up to 48 kHz / up to 96 kHz / above
    int maxFactorUpTo48k = 8, maxFactorUpTo96k = 8, maxFactorAbove96k = 2;
    float ioRangeDb = 24.f;         // INPUT and OUTPUT: +/- this many dB

    // 0.8.0: profile names The Core shows for this plug-in (up to 3, e.g. ROCK / POP / CLUB); the plug-in sets
    // CoreProcessor::profileNow when one is selected
    juce::StringArray profileNames;

    juce::StringArray notInPresets;              // the plug-in's own parameters that presets and A/B leave alone
    std::vector<FactoryPreset> factoryPresets;   // built into the plug-in (see core396_add_presets in CMake)
};

// 0.6.0: the Core's 50 Hz timer is a private member (before: a private juce::Timer base). A plug-in's processor can
// be a juce::Timer itself (no ambiguous startTimer / stopTimer), and its timerCallback() can no longer replace the
// Core's, which tells the host about latency, keeps the Ecosystem slots alive and services the parameter links.
class CoreProcessor : public juce::AudioProcessor
{
public:
    CoreProcessor (Config config, juce::AudioProcessorValueTreeState::ParameterLayout pluginParameters);
    ~CoreProcessor() override;

    // ---- the plug-in provides its DSP (called from prepareToPlay, once per oversampling factor)
    virtual std::unique_ptr<Engine> createEngine() = 0;

    // ---- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    // processBlock guarantees (tested): a zero-length block returns at once and changes nothing; a block longer than
    // prepareToPlay's maximum is processed in pieces, with the same result; a NaN or infinity at the input (or on an
    // Ecosystem key) is taken as 0, and one made inside the processing is muted and the processing starts afresh on
    // the next block. A latency change found here is reported to the host from the message thread (the Core's timer).
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    const juce::String getName() const override { return cfg.pluginName; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool hasEditor() const override { return true; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- shared with the panel and the plug-in
    juce::AudioProcessorValueTreeState apvts;
    const Config& config() const { return cfg; }
    const Config::Ids& ids() const { return cfg.id; }
    PresetManager& presets() { return *presetManager; }
    juce::RangedAudioParameter& param (const juce::String& id) { return *apvts.getParameter (id); }

    LevelAnalyzer meterIn, meterOut;               // IN = what arrives, OUT = what leaves (after mix / delta)
    MeterFifo meterFifo;                           // ~2 ms frames for the panel
    MeterPlayer& meterPlayer() { return player; }  // message thread
    // 0.8.0: GON and OSC. The footer's goniometer reads the output's samples from scopeRing (written only while
    // scopeWanted); the OSC uses the frames' signed extremes. scopeAmp: the zoom both show, 0 = AUTO (fits the
    // picture to the signal), else x1, x2 ... x32; message thread, saved with the session when it isn't AUTO.
    ScopeRing scopeRing;
    std::atomic<bool> scopeWanted { false };
    int scopeAmp() const;
    void setScopeAmp (int amp);
    // 0.8.1: the window's size (ScalableEditor), saved in the session as the state property "uiScale" (message thread)
    double uiScale() const { return (double) apvts.state.getProperty ("uiScale", 1.0); }
    void setUiScale (double s)
    {
        if (std::abs (s - 1.0) < 0.005) apvts.state.removeProperty ("uiScale", nullptr);
        else apvts.state.setProperty ("uiScale", s, nullptr);
    }
    int grStageCount() const { return juce::jmin (kMaxGrStages, cfg.grStages.size()); }
    std::atomic<bool> delta { false };             // monitoring only: never saved, so a session never opens on DELTA
    std::atomic<int> activeFactor { 1 }, latencyNow { 0 };
    std::atomic<bool> filtersRunning { false }, rendering { false };
    double sampleRateNow() const { return fs; }
    int maxFactorNow() const { return maxFactor; }
    int numStages() const { return juce::jlimit (1, 3, cfg.numModules) + 1; }
    fbl::Layout layoutFor (int mode) const { return fbl::makeLayout (mode, cfg.numModules, cfg.stageOrder); }

    // ---- the Ecosystem
    EcoClient& ecosystem() { return eco; }
    int ecoBus() const      { return choiceIndex (pBus) - 1; }          // -1 none, 0..5 = A B C D E V
    int ecoBusKey() const   { const int b = ecoBus(); return b >= 0 ? ecokey::kBusFirst + b : 0; }
    int ecoSendKey() const  { return choiceIndex (pSend); }             // 0 off, 1..24
    int ecoKeyKey() const   { return cfg.wantsKey ? choiceIndex (pKey) : 0; }   // 0 input, 1..24, 25..30 buses, 31 ECO MIX
    bool ecoOversampling() const { return pEcoOS != nullptr && pEcoOS->load() > 0.5f; }
    void ecoFactors (int& live, int& render) const;                       // what ECO means at this sample rate
    // 0.8.0: ECO OS. The oversampling a block runs (offline = the host renders): The Core's ECO OS on > every plug-in
    // runs The Core's REAL-TIME / RENDER; else this plug-in's own ECO > The Core's REAL-TIME / RENDER if The Core is in
    // the project, else ecoFactors(); else its own OVERSAMPLE / RENDER. Nothing here changes a parameter: when The Core
    // goes away or ECO OS goes off, the plug-in is back on its own settings at once. Any thread.
    int effectiveFactor (bool offline) const;
    int osState() const;                       // eco::sys::OsState: kOwnSettings, kOwnEco, kTheCore
    bool theCorePresent() const { return sysMode.load (std::memory_order_relaxed) > 0; }
    // 0.8.0: The Core's overrides for the BUS this plug-in has selected (none without a BUS or without The Core).
    // KEY-ONLY (The Core's MUTE, or SOLO of another bus): the bus key is still sent, the output is silent (10 ms fade).
    // BYPASS: like POWER off. PROFILE: the plug-in applies it itself (theCoreProfile() >= 0 wins over its own choice).
    int theCoreProfile() const { return sysBusProfile.load (std::memory_order_relaxed); }
    bool theCoreKeyOnly() const { return (sysBusFlags.load (std::memory_order_relaxed) & ::eco::sys::kKeyOnly) != 0; }
    bool theCoreBypass() const { return (sysBusFlags.load (std::memory_order_relaxed) & ::eco::sys::kBypass) != 0; }
    // 0.8.0: a plug-in can stand by on its BUS (stop sending the bus key while keeping the BUS selected), e.g. 396 Bus
    // when another plug-in already sends that key. Set from the message thread; ecoService() applies it.
    std::atomic<bool> busSendHeld { false };
    int ecoBusSending() const { return busSendHeld.load() ? 0 : ecoBusKey(); }
    // 0.8.0: GON viewers (each meter that shows a GON counts itself in); the audio thread fills scopeRing while > 0
    std::atomic<int> scopeViewers { 0 };
    std::atomic<int> profileNow { -1 };        // the plug-in's current profile (Config::profileNames), -1 none
    // 0.8.0, audio thread, after processBlock(): where the last block started on the DAW timeline and whether the
    // Ecosystem could use it (playing, or moving on by one block). The Core meters the bus keys from it.
    juce::int64 lastBlockStart() const { return blockTime; }
    bool lastBlockOnTimeline() const { return timelineOk; }
    int ecoLatencyTarget() const;                                         // 64 / 128 / 256 (0 if not used)
    // 0.6.1: where bus keys (A-V, ECO MIX) sit in the ring: every sender stores the block it makes during the DAW's
    // block T at T - busKeyOffset(), and a listener reads during its block T at T - busKeyOffset(). The standard
    // Ecosystem latency (64 / 128 / 256) whatever this plug-in's own latency or ecosystemLatency setting.
    int busKeyOffset() const;
    int alignSamples() const;                                             // the Align buffer for a channel key
    int keyDelaySamples() const { return keyDelay; }                      // what the current key adds to the latency
    // 0.7.0: what is wrong with Config::diagram (empty = nothing): filter blocks that don't match the stages the Core
    // runs, an onParam that isn't a parameter, no detector block although the plug-in has KEY or AHEAD, an empty
    // description. Shown in red on the DIAGRAM tab; a plug-in's own tests should check that it is empty.
    juce::StringArray diagramProblems() const;
    void ecoService();                                                    // message thread (its timer, ~50 Hz)
    enum KeyStatus { kKeyInput = 0, kKeyOk, kKeyLate, kKeyNoSender, kKeyStopped };
    std::atomic<int> keyStatus { kKeyInput };
    std::atomic<float> keyLatePct { 0.f };          // share of the key that arrived too late (smoothed)
    std::atomic<bool> keyListen { false };          // monitoring only: hear the key, lined up with the output. Not saved.
    static juce::StringArray busChoices();
    static juce::StringArray sendChoices();
    static juce::StringArray keyChoices();
    static juce::StringArray alignChoices() { return { "Short", "Normal", "Safe", "Max" }; }

    static constexpr int kFactors[4] = { 1, 2, 4, 8 };
    static juce::StringArray filterChoices() { return { "OFF", "CLEAN", "AIR" }; }
    static juce::StringArray phaseChoices()  { return { "ANALOG", "LINEAR" }; }
    static juce::StringArray osChoices()     { return { "Off", "2x", "4x", "8x" }; }
    static juce::StringArray meterChoices()  { return { "PEAK", "RMS", "LUFS", "GR", "GON", "OSC" }; }   // 0.8.0: + GON, OSC

    // the Core's parameters that presets and A/B never touch (latency, CPU, panel view, routing)
    juce::StringArray coreIdsNotInPresets() const;

    // ---- AHEAD (look-ahead)
    static constexpr double kAheadMs[5] = { 0.0, 1.5, 3.0, 4.5, 6.0 };
    static juce::StringArray aheadChoices()  { return { "0 ms", "1.5 ms", "3 ms", "4.5 ms", "6 ms" }; }
    bool hasAhead() const { return pAhead != nullptr; }
    int aheadIndex() const { return pAhead != nullptr ? juce::jlimit (0, 4, choiceIndex (pAhead)) : 0; }
    int aheadSamplesFor (int index) const;          // session-rate samples for a step at the current rate
    std::atomic<int> aheadNow { 0 };                // AHEAD in use, session-rate samples
    std::atomic<int> aheadCost { 0 };               // what AHEAD adds to the reported latency (0 = inside the fixed latency)

    // tests: the latency of the linear path alone (no padding, no engine lookahead), per phase mode
    int fixedLatency (int phaseMode) const { return fixedLat[juce::jlimit (0, 1, phaseMode)]; }

    // ---- parameter linking (optional, 0.6.0; docs/PARAMETER_LINKING.md). A plug-in that adds no group gets no
    // parameter, listener, timer work, state or per-block work from it (one pointer test per block).
    // addLinkGroup(): in the plug-in's constructor, after the parameters exist. The Core then resolves the links at the
    // start of every block (before Engine::update()), services them on its timer, saves and restores them with the
    // session and keeps them consistent through presets, Init and A/B.
    ParameterLinkGroup& addLinkGroup (LinkGroupConfig);
    ParameterLinks* parameterLinks() noexcept               { return links.get(); }     // nullptr: no links
    const ParameterLinks* parameterLinks() const noexcept   { return links.get(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout addCoreParameters (const Config&, juce::AudioProcessorValueTreeState::ParameterLayout);
    void measureLinear (int setIndex, int mode, std::vector<double>& h);
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int n, bool offline);
    void switchSet (int index);
    void readKey (int key, juce::int64 t0, int n, bool offline);
    void updateLatency (int phase, int engineLat, int keyExt, int ahead);
    void migrateRenderMode (juce::ValueTree& state) const;   // 0.8.0: an older session's AUTO / ALWAYS / NEVER
protected:
    // 0.8.0: called on the message thread at the start of every Ecosystem service (~50 Hz, also with no editor open):
    // the place for a plug-in's own Ecosystem work (396 Bus: stand by on a key another plug-in sends; The Core: write
    // the System block). Keep it short.
    virtual void beforeEcoService() {}
private:
    void coreTimerTick();                   // message thread, 50 Hz: the latency for the host, the Ecosystem, the links
    struct CoreTimer : juce::Timer
    {
        explicit CoreTimer (CoreProcessor& o) : owner (o) {}
        void timerCallback() override { owner.coreTimerTick(); }
        CoreProcessor& owner;
    };
    void reportLatency();
    int choiceIndex (std::atomic<float>* p) const { return p ? juce::roundToInt (p->load()) : 0; }

    Config cfg;
    std::unique_ptr<PresetManager> presetManager;
    std::unique_ptr<ParameterLinks> links;      // set in the plug-in's constructor only (never while processing)
    CoreTimer coreTimer { *this };

    struct OsSet
    {
        int factor = 1;
        bool usable = false;
        std::unique_ptr<juce::dsp::Oversampling<double>> osWet, osDry;   // null for factor 1
        std::unique_ptr<Engine> engine;
        StageFilters wetF[3], dryF[3];                                   // per filter mode OFF / CLEAN / AIR
        bool filtersOn[3] { false, false, false };
        double tau[3] { 0, 0, 0 };                                       // low-frequency delay of the linear path
        std::vector<double> fir[2][3];                                   // [ANALOG / LINEAR][mode]
        int pad[2][3] {};
    };
    std::array<OsSet, 4> sets;
    int activeSet = 0, lastMode = -1, maxFactor = 8, numCh = 2, maxBlock = 512;
    int fixedLat[2] { 0, 0 }, maxEngineLat = 0, maxAhead = 0, lastPhase = -1, lastEngineLat = -1, lastAhead = -1, ecoPad = 0;
    double fs = 48000;

    struct Delay
    {
        std::vector<double> buf; int w = 0;
        void prepare (int maxDelay) { buf.assign ((size_t) std::max (1, maxDelay + 1), 0.0); w = 0; }
        inline double process (double x, int d) noexcept     // keeps writing at 0, so a longer delay has history
        {
            buf[(size_t) w] = x;
            int r = w - (d > 0 ? d : 0); if (r < 0) r += (int) buf.size();
            w = (w + 1 == (int) buf.size()) ? 0 : w + 1;
            return buf[(size_t) r];
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0); }
    };
    Delay padWet[2], padDry[2], engDelay[2], bypassDelay[2];
    pa::Fir firWet[2], firDry[2];
    juce::AudioBuffer<double> wetBuf, dryBuf, rawBuf, pubBuf, keyBuf, keyUp;
    juce::SmoothedValue<double> inGain, outGain, mixAmt, deltaAmt, powerAmt;
    bool hostBypass = false;                // audio thread only: set and cleared around processBlock on the same thread
    bool recoverPending = false;            // audio thread only: a non-finite value came out, start afresh next block

    // gain reduction traces (internal rate) and the 2 ms meter frames
    std::vector<float> grTraceBuf[kMaxGrStages][2], grBase[kMaxGrStages + 1][2];
    int meterSeg = 96, frameFill = 0;
    float frameGr[kMaxGrStages + 1][2] {};
    std::vector<float> userBuf[2], userBase[2];            // Free Rider edition (fr2)
    double frameUser[2] {}; int frameUserN = 0;
    float frameLo[2][2] {}, frameHi[2][2] {};      // [in / out][channel]: signed extremes of this frame
    MeterPlayer player { meterFifo };

    // the Ecosystem
    EcoClient eco;
    // 0.8.0: The Core's System block (copied here by ecoService(), read per block) and this plug-in's directory entry
    ::eco::sys::Shared* sysBus = nullptr;
    ::eco::sys::MemberSlot member;
    std::atomic<int> sysMode { 0 };            // 0 no Core, 1 The Core present, 2 its ECO OS overrides every plug-in
    std::atomic<int> sysRt { 0 }, sysRender { 0 };
    std::atomic<float> grHold { 0.f };         // the most gain reduction since the last publish (dB), audio thread > timer
    std::atomic<uint32_t> grFrames { 0 };      // meter frames made (audio thread): a publish with no new audio keeps the last GR
    uint32_t grFramesSeen = 0; float grLast = 0.f; juce::int64 grLastMs = 0;   // message thread
    std::atomic<int> sysBusProfile { -1 };
    std::atomic<uint32_t> sysBusFlags { 0 };
    juce::LinearSmoothedValue<double> audibleAmt { 1.0 };   // KEY-ONLY fade
    int fitFactor (int f) const { f = juce::jmax (1, f); while (f > maxFactor && f > 1) f /= 2; return f; }
    Delay keyAlign[2], listenDelay[2];
    Delay scAlign[2];                                  // Free Rider edition (fr1): the sidechain waits like the audio
    juce::AudioBuffer<double> scBuf, scUp;
    int scFirst = -1, scChannels = 0;                  // where the sidechain bus sits in the host buffer (audio thread)
    bool zeroLat() const { return cfg.zeroLatency && ! cfg.ownOversampling && ! cfg.ecosystemLatency; }
    static BusesProperties coreBuses (const Config& c);
    int keyDelay = 0, lastKeyExt = -1;
    bool timelineOk = false, renderWaitOk = true, lastPosValid = false;
    juce::int64 blockTime = 0, lastPos = 0;
    int lastN = 0;

    std::atomic<float>* pPower = nullptr, *pFilter = nullptr, *pPhase = nullptr, *pOsLive = nullptr, *pOsRender = nullptr,
                      *pIn = nullptr, *pOut = nullptr, *pPP = nullptr, *pMix = nullptr,
                      *pEcoOS = nullptr, *pBus = nullptr, *pSend = nullptr, *pKey = nullptr, *pAlign = nullptr,
                      *pAhead = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CoreProcessor)
};
} // namespace core396
