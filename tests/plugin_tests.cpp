// Free Rider v0.4 tests (Linux, headless under xvfb-run): the plug-in on 396 Core.
//   FreeRiderTests           all tests
//   FreeRiderTests render    + panel.png, panel_credits_diagram.png, panel_duck.png in the working folder
#include "../Source/FreeRiderProcessor.h"
#include "../Source/FreeRiderEditor.h"
#include <cstdio>
#include <random>

using namespace core396;
static int fails = 0, passes = 0;
#define CHECK(cond, ...) do { if (cond) { ++passes; } else { ++fails; std::printf ("  FAIL  " __VA_ARGS__); std::printf ("   [%s:%d]\n", __FILE__, __LINE__); } } while (0)

using Sig = std::vector<std::vector<float>>;     // channels: vocal L R, music L R

static void setP (CoreProcessor& p, const juce::String& id, float real)
{
    auto& prm = p.param (id);
    prm.setValueNotifyingHost (prm.convertTo0to1 (real));
}
static float getP (CoreProcessor& p, const juce::String& id) { auto& prm = p.param (id); return prm.convertFrom0to1 (prm.getValue()); }

struct FakeHead : juce::AudioPlayHead
{
    juce::int64 t = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setIsPlaying (playing);
        if (playing) p.setTimeInSamples (t);
        return p;
    }
};

// a vocal-like test: phrases of harmonic "syllables" whose level wanders, then music (pink-ish noise + kick)
static Sig testSignal (double fs, int n, bool withMusic, unsigned seed = 7)
{
    std::mt19937 rng (seed), rngM (seed + 1000);    // the music has its own generator: the vocal is the same with or without it
    std::uniform_real_distribution<float> u (-1.f, 1.f);
    Sig s (4, std::vector<float> ((size_t) n, 0.f));
    double ph = 0, f0 = 200;
    float lvl = 0.1f; int syl = 0;
    for (int i = 0; i < n; ++i)
    {
        if (--syl <= 0) { syl = (int) (fs * (0.15 + 0.3 * (u (rng) * 0.5 + 0.5))); lvl = 0.02f + 0.25f * (u (rng) * 0.5f + 0.5f); f0 = 160 + 80 * (u (rng) * 0.5 + 0.5); }
        const double t = (double) i / fs;
        const bool gap = std::fmod (t, 2.0) > 1.6;                         // a gap every 2 s
        ph += 2 * M_PI * f0 / fs;
        double v = 0;
        for (int k = 1; k < 12; ++k) v += std::sin (k * ph) / k;
        const float x = gap ? 0.f : (float) (lvl * 0.5 * v);
        s[0][(size_t) i] = x; s[1][(size_t) i] = x;
        if (withMusic)
        {
            const double beat = std::fmod (t, 0.5);
            const float kick = (float) (std::exp (-beat * 14.0) * std::sin (2 * M_PI * (50.0 + 80.0 * std::exp (-beat * 30.0)) * beat));
            const float m = 0.25f * (0.5f * u (rngM) + kick) * (float) (0.5 + 0.5 * std::sin (2 * M_PI * 0.1 * t));
            s[2][(size_t) i] = m; s[3][(size_t) i] = m;
        }
    }
    return s;
}

static void prepare (FreeRiderProcessor& p, double fs, int block)
{
    p.setRateAndBufferSizeDetails (fs, block);
    p.prepareToPlay (fs, block);
}

// run the plug-in over the whole signal; returns the 2 main channels
static Sig run (FreeRiderProcessor& p, const Sig& in, int block, FakeHead* head = nullptr, juce::int64 t0 = 0)
{
    const int n = (int) in[0].size();
    Sig out (2, std::vector<float> ((size_t) n));
    juce::MidiBuffer midi;
    if (head != nullptr) p.setPlayHead (head);
    for (int pos = 0; pos < n; pos += block)
    {
        const int m = juce::jmin (block, n - pos);
        juce::AudioBuffer<float> b (4, m);
        for (int c = 0; c < 4; ++c) b.copyFrom (c, 0, in[(size_t) c].data() + pos, m);
        if (head != nullptr) head->t = t0 + pos;
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) std::memcpy (out[(size_t) c].data() + pos, b.getReadPointer (c), sizeof (float) * (size_t) m);
    }
    return out;
}

static double maxDiff (const Sig& a, const Sig& b)
{
    double m = 0;
    for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < a[c].size(); ++i) m = juce::jmax (m, (double) std::abs (a[c][i] - b[c][i]));
    return m;
}
static double rms (const std::vector<float>& x, int from, int to)
{
    double e = 0; for (int i = from; i < to; ++i) e += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (e / juce::jmax (1, to - from));
}

// ---------------------------------------------------------------------------------------------------------------------
static void testLatency()
{
    std::printf ("latency: 0 without a duck key, the Align with a channel key\n");
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        FreeRiderProcessor p; prepare (p, fs, 512);
        auto in = testSignal (fs, 4096, true);
        run (p, in, 512);
        CHECK (p.latencyNow.load() == 0, "fs %.0f: latency %d, expected 0\n", fs, p.latencyNow.load());
        setP (p, ID::duck, 3);
        run (p, in, 512);
        const int f = fs > 130000 ? 4 : (fs > 70000 ? 2 : 1);
        CHECK (p.latencyNow.load() == 4096 * f, "fs %.0f: latency with key 03 %d, expected %d\n", fs, p.latencyNow.load(), 4096 * f);
        setP (p, ID::align, 0);
        run (p, in, 512);
        CHECK (p.latencyNow.load() == 1024 * f, "fs %.0f: Short %d\n", fs, p.latencyNow.load());
        setP (p, ID::duck, 25);                        // a bus key: no Align
        run (p, in, 512);
        CHECK (p.latencyNow.load() == 0, "fs %.0f: bus key latency %d\n", fs, p.latencyNow.load());
        CHECK (p.activeFactor.load() == 1, "factor %d\n", p.activeFactor.load());
    }
}

// the plug-in's output must be the rider engine's, sample for sample (Core: 1x, no filter, no latency, MIX 100 %)
static void testEngineEquivalence()
{
    std::printf ("the plug-in = the rider engine (sample for sample)\n");
    for (double fs : { 48000.0, 96000.0 })
    {
        const int n = (int) fs * 6;
        auto in = testSignal (fs, n, true);
        FreeRiderProcessor p; prepare (p, fs, 512);
        setP (p, ID::msens, 6); setP (p, ID::rmin, -9); setP (p, ID::target, -24); setP (p, ID::output, -1.5f);
        auto out = run (p, in, 512);

        rider::Engine e; e.prepare (fs);
        rider::Settings s; s.musicSens = 6; s.rangeMin = -9; s.targetDb = -24;
        std::vector<double> v0 (in[0].begin(), in[0].end()), v1 (in[1].begin(), in[1].end()),
                            m0 (in[2].begin(), in[2].end()), m1 (in[3].begin(), in[3].end());
        double* io[2] = { v0.data(), v1.data() };
        const double* sc[2] = { m0.data(), m1.data() };
        for (int pos = 0; pos < n; pos += 512)
        {
            const int m = juce::jmin (512, n - pos);
            double* cio[2] = { io[0] + pos, io[1] + pos };
            const double* csc[2] = { sc[0] + pos, sc[1] + pos };
            e.process (cio, 2, csc, 2, m, s, nullptr);
        }
        const double og = juce::Decibels::decibelsToGain (-1.5);
        double md = 0;
        for (int i = (int) (0.5 * fs); i < n; ++i)        // after OUTPUT's 20 ms glide from its default (25 time constants)
            md = juce::jmax (md, std::abs ((double) out[0][(size_t) i] - v0[(size_t) i] * og));
        CHECK (md < 2e-7, "fs %.0f: max difference %g\n", fs, md);
        std::printf ("  %.0f Hz: max difference to the engine %.3g\n", fs, md);
    }
}

static void testBlockSizes()
{
    std::printf ("block-size independence (512 / 37 / 4096 / 1)\n");
    const double fs = 96000; const int n = 96000 * 3;
    auto in = testSignal (fs, n, true);
    Sig ref;
    for (int block : { 512, 37, 4096, 1 })
    {
        FreeRiderProcessor p; prepare (p, fs, juce::jmax (block, 16));
        setP (p, ID::msens, 12);
        auto out = run (p, in, block);
        if (ref.empty()) ref = out;
        else CHECK (maxDiff (ref, out) == 0.0, "block %d differs by %g\n", block, maxDiff (ref, out));
    }
}

static void testSidechain()
{
    std::printf ("the music sidechain (bus 'Music', track ch 3/4)\n");
    const double fs = 48000; const int n = 48000 * 8;
    auto with = testSignal (fs, n, true), without = testSignal (fs, n, false);
    FreeRiderProcessor a; prepare (a, fs, 512); setP (a, ID::msens, 12); setP (a, ID::rmin, -12); setP (a, ID::rmax, 12);
    FreeRiderProcessor b; prepare (b, fs, 512); setP (b, ID::msens, 12); setP (b, ID::rmin, -12); setP (b, ID::rmax, 12);
    auto oa = run (a, with, 512), ob = run (b, without, 512);
    const double ra = rms (oa[0], n / 2, n), rb = rms (ob[0], n / 2, n);
    const double lift = 20 * std::log10 (ra / rb);
    CHECK (lift > 1.0, "the music should lift the vocal: %.2f dB\n", lift);
    CHECK (a.sidechainChannelsNow.load() == 2, "sidechain channels %d\n", a.sidechainChannelsNow.load());
    std::printf ("  music lift with Music Sens +12: %.2f dB\n", lift);
    CHECK (a.getBusCount (true) == 2 && a.getBus (true, 1)->getName() == "Music", "the second input bus is 'Music'\n");
    // the host leaves the sidechain off: no lift, no crash
    FreeRiderProcessor c;
    auto layout = c.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
    CHECK (c.setBusesLayout (layout), "layout with the sidechain disabled is accepted\n");
    prepare (c, fs, 512); setP (c, ID::msens, 12); setP (c, ID::rmin, -12); setP (c, ID::rmax, 12);
    {
        const int nn = n;
        juce::MidiBuffer midi; Sig oc (2, std::vector<float> ((size_t) nn));
        for (int pos = 0; pos < nn; pos += 512)
        {
            juce::AudioBuffer<float> buf (2, 512);
            for (int ch = 0; ch < 2; ++ch) buf.copyFrom (ch, 0, with[(size_t) ch].data() + pos, 512);
            c.processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch) std::memcpy (oc[(size_t) ch].data() + pos, buf.getReadPointer (ch), 512 * sizeof (float));
        }
        const double d = maxDiff (oc, ob);
        CHECK (d < 1e-7, "sidechain disabled = no music: differs by %g\n", d);
        CHECK (c.sidechainChannelsNow.load() == 0, "no sidechain channels\n");
    }
    // mono vocal track
    FreeRiderProcessor m;
    auto ml = m.getBusesLayout();
    ml.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
    ml.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    CHECK (m.setBusesLayout (ml), "mono in / mono out with a stereo sidechain is accepted\n");
}

static void testDuck()
{
    std::printf ("the duck: a second Free Rider sends on 03, this one ducks from it (ECO > Key = 03)\n");
    const double fs = 48000; const int block = 512, n = (48000 * 6 / block) * block;
    // the sender: a kick on its own track, sent on channel 03
    Sig kick (4, std::vector<float> ((size_t) n, 0.f));
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / fs, beat = std::fmod (t, 0.5);
        kick[0][(size_t) i] = kick[1][(size_t) i] = (float) (0.7 * std::exp (-beat * 20.0) * std::sin (2 * M_PI * 60.0 * beat));
    }
    auto voc = testSignal (fs, n, false);
    FreeRiderProcessor snd; prepare (snd, fs, block); setP (snd, ID::send, 3); setP (snd, ID::rmin, -1); setP (snd, ID::rmax, 1);
    FreeRiderProcessor lis; prepare (lis, fs, block); setP (lis, ID::duck, 3); setP (lis, ID::duckDepth, 12); setP (lis, ID::duckThresh, -40);
    FreeRiderProcessor ref; prepare (ref, fs, block);
    FakeHead h1, h2, h3;
    snd.setPlayHead (&h1); lis.setPlayHead (&h2); ref.setPlayHead (&h3);
    // the Core's timer claims the send slot: let it run once
    for (int k = 0; k < 5; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (25);
    Sig oL (2, std::vector<float> ((size_t) n)), oR = oL;
    juce::MidiBuffer midi;
    float maxGr = 0;
    for (int pos = 0; pos < n; pos += block)
    {
        juce::AudioBuffer<float> a (4, block), b (4, block), c (4, block);
        for (int ch = 0; ch < 4; ++ch) { a.copyFrom (ch, 0, kick[(size_t) ch].data() + pos, block); b.copyFrom (ch, 0, voc[(size_t) ch].data() + pos, block); c.copyFrom (ch, 0, voc[(size_t) ch].data() + pos, block); }
        h1.t = h2.t = h3.t = pos;
        snd.processBlock (a, midi);                        // the DAW runs the sender first or later: Align covers both
        lis.processBlock (b, midi);
        ref.processBlock (c, midi);
        for (int ch = 0; ch < 2; ++ch) { std::memcpy (oL[(size_t) ch].data() + pos, b.getReadPointer (ch), block * sizeof (float)); std::memcpy (oR[(size_t) ch].data() + pos, c.getReadPointer (ch), block * sizeof (float)); }
        maxGr = juce::jmax (maxGr, lis.telemetry.duckGrDb.load());
        if ((pos / block) % 20 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    const int L = lis.latencyNow.load();
    CHECK (L == 4096, "listener latency %d\n", L);
    // the listener's output is the reference (no duck) delayed by its latency, ducked on the kicks
    const int from = L + 48000, to = n;
    const double rl = rms (oL[0], from, to), rr = rms (std::vector<float> (oR[0].begin(), oR[0].end() - L), from - L, to - L);
    const double duckDb = 20 * std::log10 (rl / rr);
    CHECK (maxGr > 6.f, "the duck should take off more than 6 dB at the kicks: %.2f\n", maxGr);
    CHECK (duckDb < -1.0, "the ducked vocal should be quieter overall: %.2f dB\n", duckDb);
    std::printf ("  deepest duck %.2f dB, ducked vocal %.2f dB against the unducked one; key: %s\n", maxGr, duckDb,
                 lis.duckKeyName().toRawUTF8());
    // between the kicks (just before each beat) the duck lets go (Slow: 300 ms release, beats every 0.5 s)
    // and in time: the reduction is deepest right after each kick hit, in the listener's (delayed) output
    double atHit = 0, beforeHit = 0;
    for (int beat = 4; beat < 10; ++beat)
    {
        const int hit = (int) (beat * 0.5 * fs) + L;
        auto g = [&] (int at) { const double a = rms (oL[0], at, at + 480), b = rms (oR[0], at - L, at - L + 480); return 20 * std::log10 ((a + 1e-12) / (b + 1e-12)); };
        atHit += g (hit + 960) / 6; beforeHit += g (hit - 960) / 6;
    }
    CHECK (atHit < beforeHit - 2.0, "deeper just after the hits (%.2f dB) than just before them (%.2f dB)\n", atHit, beforeHit);
    std::printf ("  20 ms after the hits %.2f dB, 20 ms before %.2f dB\n", atHit, beforeHit);
}

static juce::MemoryBlock v03Session()
{
    // a v0.3 session, in v0.3's own format: <RIDER> with its parameters, then the ECO child with the channel names
    juce::XmlElement x ("RIDER");
    auto add = [&] (const char* id, double v) { auto* e = x.createNewChildElement ("PARAM"); e->setAttribute ("id", id); e->setAttribute ("value", v); };
    add ("target", -18.0); add ("vsens", -3.0); add ("attack", 1.0); add ("msens", 4.0); add ("rmin", -9.0); add ("rmax", 3.0);
    add ("idle", 2.0); add ("rider", 0.0); add ("automode", 0.0); add ("output", -1.0);
    add ("duck", 3.0); add ("duckdepth", 9.0); add ("duckthresh", -36.0); add ("send", 2.0); add ("align", 2.0);
    auto* eco = x.createNewChildElement ("ECO");
    for (int c = 1; c <= 24; ++c) eco->setAttribute ("n" + juce::String (c), c == 2 ? "Lead Vox" : (c == 3 ? "Kick" : ""));
    eco->setAttribute ("edited", juce::String (juce::Time::currentTimeMillis()));
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary (x, mb);
    return mb;
}

static void testOldSession()
{
    std::printf ("a v0.3 session opens with its settings\n");
    FreeRiderProcessor p; prepare (p, 48000, 512);
    auto mb = v03Session();
    p.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (std::abs (getP (p, ID::target) + 18.f) < 0.01f, "target %.2f\n", getP (p, ID::target));
    CHECK (std::abs (getP (p, ID::vsens) + 3.f) < 0.01f, "vsens\n");
    CHECK (getP (p, ID::attack) > 0.5f, "attack Fast\n");
    CHECK (std::abs (getP (p, ID::rmin) + 9.f) < 0.01f && std::abs (getP (p, ID::rmax) - 3.f) < 0.01f, "range\n");
    CHECK (std::abs (getP (p, ID::duckDepth) - 9.f) < 0.01f && std::abs (getP (p, ID::duckThresh) + 36.f) < 0.01f, "duck depth / threshold\n");
    CHECK (p.ecoKeyKey() == 3, "Duck From 03 = ECO Key 03: %d\n", p.ecoKeyKey());
    CHECK (p.ecoSendKey() == 2, "Send To 02 = ECO Send 02: %d\n", p.ecoSendKey());
    CHECK (p.alignSamples() == 8192, "Align Safe: %d\n", p.alignSamples());
    CHECK (p.ecosystem().channelName (3) == "Kick" && p.ecosystem().channelName (2) == "Lead Vox", "names: '%s' '%s'\n",
           p.ecosystem().channelName (3).toRawUTF8(), p.ecosystem().channelName (2).toRawUTF8());
    CHECK (p.duckKeyName() == "03 Kick", "key name '%s'\n", p.duckKeyName().toRawUTF8());
    CHECK (getP (p, p.ids().power) > 0.5f && std::abs (getP (p, p.ids().mix) - 100.f) < 0.01f, "the Core's own: POWER on, MIX 100 %%\n");
    // and a save + reload of the new state keeps everything
    juce::MemoryBlock s2; p.getStateInformation (s2);
    FreeRiderProcessor q; prepare (q, 48000, 512);
    q.setStateInformation (s2.getData(), (int) s2.getSize());
    CHECK (std::abs (getP (q, ID::target) + 18.f) < 0.01f && q.ecoKeyKey() == 3 && q.ecoSendKey() == 2 && q.alignSamples() == 8192, "round trip\n");
}

static void testDiagram()
{
    std::printf ("the DIAGRAM tab\n");
    FreeRiderProcessor p; prepare (p, 96000, 512);
    const auto probs = p.diagramProblems();
    CHECK (probs.isEmpty(), "diagram problems: %s\n", probs.joinIntoString ("; ").toRawUTF8());
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* se = dynamic_cast<core396::ScalableEditor*> (ed.get());
    CHECK (se != nullptr, "the editor is a ScalableEditor\n");
    if (se == nullptr) return;
    auto* cp = core396::CreditsPanel::show (se->panel(), p, core396::PowerLogo::Style::core(), core396::CreditsPanel::diagram);
    CHECK (cp != nullptr, "the credits panel opens\n");
    if (cp == nullptr) return;
    const auto off = cp->text (core396::CreditsPanel::diagram);
    std::printf ("  off:  %s\n", off.toRawUTF8());
    setP (p, ID::duck, 3);
    const auto on = cp->text (core396::CreditsPanel::diagram);
    std::printf ("  key:  %s\n", on.toRawUTF8());
    CHECK (off.contains ("RIDER") && off.contains ("DUCK"), "the diagram names RIDER and DUCK\n");
    CHECK (on != off, "the diagram follows the key\n");
}

static void testWriteAndRead()
{
    std::printf ("automation: WRITE puts the rider's moves on the Rider Fader lane, READ plays the lane\n");
    const double fs = 48000; const int n = 48000 * 3;
    auto in = testSignal (fs, n, false);
    FreeRiderProcessor p; prepare (p, fs, 512);
    setP (p, ID::mode, 1);
    FakeHead h;
    p.setPlayHead (&h);
    juce::MidiBuffer midi;
    int changes = 0; float last = getP (p, ID::rider);
    for (int pos = 0; pos + 512 <= n; pos += 512)
    {
        juce::AudioBuffer<float> b (4, 512);
        for (int c = 0; c < 4; ++c) b.copyFrom (c, 0, in[(size_t) c].data() + pos, 512);
        h.t = pos; p.processBlock (b, midi);
        if ((pos / 512) % 4 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (21);
        const float v = getP (p, ID::rider);
        if (std::abs (v - last) > 0.01f) { ++changes; last = v; }
    }
    CHECK (changes > 5, "the Rider Fader lane should follow the rider in WRITE: %d changes\n", changes);
    CHECK (std::abs (getP (p, ID::rider) - p.telemetry.riderDb.load()) < 0.3f, "lane %.2f vs fader %.2f\n", getP (p, ID::rider), p.telemetry.riderDb.load());
    // READ: the fader plays the lane value (5 ms glide)
    setP (p, ID::mode, 2); setP (p, ID::rider, -4.5f);
    run (p, testSignal (fs, 9600, false), 512, &h);
    CHECK (std::abs (p.telemetry.riderDb.load() + 4.5f) < 0.01f, "READ: fader %.3f, lane -4.5\n", p.telemetry.riderDb.load());
}

static void testPresetsLeaveFader()
{
    std::printf ("presets and A/B leave the Rider Fader and the automation mode alone\n");
    FreeRiderProcessor p; prepare (p, 48000, 512);
    setP (p, ID::mode, 2); setP (p, ID::rider, 3.f); setP (p, ID::target, -15.f);
    p.presets().selectSlot (1);                        // B (a copy of A the first time)
    setP (p, ID::target, -27.f);
    p.presets().selectSlot (0);
    CHECK (std::abs (getP (p, ID::target) + 15.f) < 0.01f, "A keeps its Target: %.2f\n", getP (p, ID::target));
    CHECK (std::abs (getP (p, ID::rider) - 3.f) < 0.01f && getP (p, ID::mode) > 1.5f, "the fader and READ stay\n");
    std::printf ("  factory presets: %d\n", (int) p.config().factoryPresets.size());
    CHECK (p.config().factoryPresets.size() >= 4, "factory presets built in\n");
}


// v0.5: RIDE+DUCK. A sender on 05 (a kick), the listener ducks from 05.
static void runDuckPair (FreeRiderProcessor& lis, int n, float& maxGr, float& maxFaderVsRider)
{
    const double fs = 48000; const int block = 512;
    Sig kick (4, std::vector<float> ((size_t) n, 0.f));
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) i / fs, beat = std::fmod (t, 0.5);
        kick[0][(size_t) i] = kick[1][(size_t) i] = (float) (0.7 * std::exp (-beat * 20.0) * std::sin (2 * M_PI * 60.0 * beat));
    }
    auto voc = testSignal (fs, n, false);
    FreeRiderProcessor snd; prepare (snd, fs, block); setP (snd, ID::send, 5);
    FakeHead h1, h2; snd.setPlayHead (&h1); lis.setPlayHead (&h2);
    for (int k = 0; k < 5; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (25);
    juce::MidiBuffer midi;
    maxGr = 0; maxFaderVsRider = 0;
    for (int pos = 0; pos + block <= n; pos += block)
    {
        juce::AudioBuffer<float> a (4, block), b (4, block);
        for (int ch = 0; ch < 4; ++ch) { a.copyFrom (ch, 0, kick[(size_t) ch].data() + pos, block); b.copyFrom (ch, 0, voc[(size_t) ch].data() + pos, block); }
        h1.t = h2.t = pos;
        snd.processBlock (a, midi); lis.processBlock (b, midi);
        if (pos > n / 2)
        {
            maxGr = juce::jmax (maxGr, lis.telemetry.duckGrDb.load());
            maxFaderVsRider = juce::jmax (maxFaderVsRider, std::abs (lis.telemetry.faderDb.load() - lis.telemetry.riderDb.load()));
        }
        if ((pos / block) % 20 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
}

static void testRideDuck()
{
    std::printf ("RIDE+DUCK: the duck in the fader and the lane; in READ the live duck is off\n");
    const int n = (48000 * 4 / 512) * 512;
    float gr = 0, diff = 0;
    {   // off, OFF mode: fader = rider, duck live
        FreeRiderProcessor p; prepare (p, 48000, 512); setP (p, ID::duck, 5); setP (p, ID::duckDepth, 10); setP (p, ID::duckThresh, -40);
        runDuckPair (p, n, gr, diff);
        CHECK (gr > 5.f && diff < 0.01f, "RIDE+DUCK off: duck %.2f dB, fader - rider %.3f (should be 0)\n", gr, diff);
    }
    {   // on, OFF mode: fader = rider - duck
        FreeRiderProcessor p; prepare (p, 48000, 512); setP (p, ID::duck, 5); setP (p, ID::duckDepth, 10); setP (p, ID::duckThresh, -40);
        setP (p, ID::comb, 1);
        runDuckPair (p, n, gr, diff);
        CHECK (gr > 5.f && diff > 5.f, "RIDE+DUCK on: duck %.2f dB, fader shows it (%.2f)\n", gr, diff);
    }
    {   // off, READ: the duck stays live
        FreeRiderProcessor p; prepare (p, 48000, 512); setP (p, ID::duck, 5); setP (p, ID::duckDepth, 10); setP (p, ID::duckThresh, -40);
        setP (p, ID::mode, 2);
        runDuckPair (p, n, gr, diff);
        CHECK (gr > 5.f, "READ with RIDE+DUCK off: the duck works (%.2f dB)\n", gr);
    }
    {   // on, READ: the live duck is off
        FreeRiderProcessor p; prepare (p, 48000, 512); setP (p, ID::duck, 5); setP (p, ID::duckDepth, 10); setP (p, ID::duckThresh, -40);
        setP (p, ID::comb, 1); setP (p, ID::mode, 2);
        runDuckPair (p, n, gr, diff);
        CHECK (gr < 0.01f, "READ with RIDE+DUCK on: no live duck (%.2f dB)\n", gr);
        bool warn = false; const auto st = p.statusLine (warn);
        CHECK (warn && st.contains ("RIDE+DUCK"), "the status line says so: %s\n", st.toRawUTF8());
    }
}

static void testNoMixAndTraces()
{
    std::printf ("no MIX (always 100 %%), the RIDE traces in the meter frames, no filter stages\n");
    const double fs = 48000; const int n = 48000 * 3;
    auto in = testSignal (fs, n, true);
    FreeRiderProcessor a; prepare (a, fs, 512);
    FreeRiderProcessor b; prepare (b, fs, 512); setP (b, b.ids().mix, 40.f);    // a session / preset that says 40 %
    auto oa = run (a, in, 512), ob = run (b, in, 512);
    CHECK (maxDiff (oa, ob) == 0.0, "MIX 40 %% plays as 100 %%: differs by %g\n", maxDiff (oa, ob));
    core396::MeterFrame fr[512]; int got = 0, total = 0; float lastRider = 0;
    while ((got = a.meterFifo.pop (fr, 512)) > 0) { total += got; lastRider = fr[got - 1].user[0]; }
    CHECK (total > 100, "meter frames: %d\n", total);
    CHECK (std::abs (lastRider - a.telemetry.riderDb.load()) < 0.5f, "the rider trace %.2f vs the fader %.2f\n", lastRider, a.telemetry.riderDb.load());
    int filters = 0; for (const auto& d : a.config().diagram) if (d.kind == core396::Config::DiagramBlock::filter) ++filters;
    CHECK (filters == 0 && a.diagramProblems().isEmpty(), "no filter blocks (%d), diagram problems: %s\n", filters, a.diagramProblems().joinIntoString ("; ").toRawUTF8());
}

static void snapshot (juce::Component& c, const char* name)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (name));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("  wrote %s\n", out.getFullPathName().toRawUTF8());
}

static void renderPanels()
{
    std::printf ("panel render\n");
    const double fs = 96000;
    FreeRiderProcessor p; prepare (p, fs, 512);
    FakeHead h; p.setPlayHead (&h);
    p.ecosystem().renameChannel (1, "Kick"); p.ecosystem().renameChannel (2, "Lead Vox");
    setP (p, ID::send, 2); setP (p, ID::duck, 1);
    setP (p, ID::msens, 3);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setVisible (true);
    auto in = testSignal (fs, (int) fs * 4, true);
    juce::int64 t = 0;
    for (int k = 0; k < 40; ++k)
    {
        Sig part (4);
        const int m = 4800, off = (k * m) % ((int) in[0].size() - m);
        for (int c = 0; c < 4; ++c) part[(size_t) c].assign (in[(size_t) c].begin() + off, in[(size_t) c].begin() + off + m);
        run (p, part, 480, &h, t); t += m;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (35);
    }
    snapshot (*ed, "panel.png");
    auto* panel = dynamic_cast<core396::ScalableEditor*> (ed.get());
    auto* cp = core396::CreditsPanel::show (panel != nullptr ? panel->panel() : *ed, p, core396::PowerLogo::Style::core(), core396::CreditsPanel::diagram);
    juce::ignoreUnused (cp);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    snapshot (*ed, "panel_credits_diagram.png");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const bool render = argc > 1 && juce::String (argv[1]) == "render";
    testLatency();
    testEngineEquivalence();
    testBlockSizes();
    testSidechain();
    testDuck();
    testOldSession();
    testDiagram();
    testWriteAndRead();
    testPresetsLeaveFader();
    testRideDuck();
    testNoMixAndTraces();
    if (render) renderPanels();
    std::printf ("\n%d passed, %d failed\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
