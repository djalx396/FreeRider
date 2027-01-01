namespace core396
{
static juce::String meterDb (float db)
{
    if (db < -99.f) return u8 ("\xe2\x88\x92" "inf");
    const auto s = juce::String (std::abs (db), 1);
    return (db < -0.05f ? u8 ("\xe2\x88\x92") : (db > 0.05f ? juce::String ("+") : juce::String (" "))) + s;
}
static double nowSec() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
static float toDb (float lin) { return juce::Decibels::gainToDecibels (lin, -200.f); }

// ------------------------------------------------------------------------------------------ frame driver
FrameDriven::FrameDriven (juce::Component& self) : vblank (&self, [this] { tick (true); })
{
    startTimerHz (60);
}

void FrameDriven::tick (bool fromDisplay)
{
    const double now = nowSec();
    if (fromDisplay) lastDisplay = now;
    else if (now - lastDisplay < 0.05) return;             // the display is ticking: the timer stays quiet
    const double dt = last > 0 ? juce::jlimit (0.0, 0.1, now - last) : 0.0;
    last = now;
    onFrame (dt);
}

// ------------------------------------------------------------------------------------------ footer meter
// the mode buttons: GR only when the plug-in reduces gain (the parameter keeps its values: GON 4, OSC 5 either way)
static juce::StringArray modeLabels (bool gr)
{
    return gr ? juce::StringArray { "Peak", "RMS", "LUFS", "GR", "GON", "OSC" } : juce::StringArray { "Peak", "RMS", "LUFS", "GON", "OSC" };
}
static juce::Array<int> modeValues (bool gr)
{
    return gr ? juce::Array<int> { 0, 1, 2, 3, 4, 5 } : juce::Array<int> { 0, 1, 2, 4, 5 };
}

LevelMeters::LevelMeters (CoreProcessor& p) : LevelMeters (p, p.param (p.ids().meterMode), true) {}

LevelMeters::LevelMeters (CoreProcessor& p, juce::RangedAudioParameter& mp, bool modeButtons)
    : FrameDriven (static_cast<juce::Component&> (*this)), proc (p), modeParam (mp), showModes (modeButtons),
      modeSeg (mp, modeLabels (p.grStageCount() > 0), modeValues (p.grStageCount() > 0))
{
    modeSeg.fontSize = 10.f;
    modeSeg.setTooltip ("PEAK: sample peak with hold.  RMS: 300 ms average.  LUFS: short-term loudness (3 s), both channels "
                        "together.  GR: the last 4 seconds of input, output and gain reduction.  GON: the stereo picture "
                        "of the output (mono straight up), with correlation and balance.  OSC: the last 5 seconds of the "
                        "waveform, input grey, output on top.  GON and OSC zoom together: AUTO fits the picture to the "
                        "signal; scroll over it or click AMP for x1 to x32; double-click for AUTO.");
    addChildComponent (modeSeg);
    modeSeg.setVisible (showModes);
    scopeL.resize (16384); scopeR.resize (16384);
    for (auto& a : pk) for (auto& v : a) v = -200.f;
    for (auto& a : hold) for (auto& v : a) v = -200.f;
    for (auto& a : rms) for (auto& v : a) v = -200.f;
    lufs[0] = lufs[1] = -200.f;
}

LevelMeters::~LevelMeters()
{
    setViewingGon (false);
}

// 0.8.0: every meter showing a GON counts itself in (two meters on one plug-in can show different modes)
void LevelMeters::setViewingGon (bool on)
{
    if (on == viewingGon) return;
    viewingGon = on;
    proc.scopeViewers.fetch_add (on ? 1 : -1);
}

int LevelMeters::mode() const
{
    auto& p = modeParam;
    const int m = juce::jlimit (0, 5, juce::roundToInt (p.convertFrom0to1 (p.getValue())));
    return (m == grMode && proc.grStageCount() == 0) ? peak : m;
}

void LevelMeters::resized()
{
    auto r = getLocalBounds();
    const int n = proc.grStageCount() > 0 ? 6 : 5;
    const int segW = juce::jmin (n * 34, r.getWidth() - 44);
    modeSeg.setBounds (r.getRight() - segW, 0, segW, 20);
    readArea = { r.getRight() - 100, 24, 100, r.getHeight() - 24 };
    grReadArea = readArea.withTrimmedTop (readArea.getHeight() - 30);
    barArea = { 0, 26, r.getWidth() - 112, r.getHeight() - 26 - 14 };
    scopeArea = { 0, 25, r.getWidth() - 108, r.getHeight() - 25 };
    const int side = juce::jmin (scopeArea.getHeight(), scopeArea.getWidth() / 2);
    gonSquare = scopeArea.withWidth (side).withHeight (side);
    gonSide = scopeArea.withTrimmedLeft (side + 8);
    if (stackedLayout)
    {
        // FreeBass edition: the picture on top, CORRELATION and BALANCE side by side under it, the readouts under those
        auto a = r.withTrimmedTop (25);
        scopeArea = a.withTrimmedBottom (78);
        const int sq = juce::jmax (40, juce::jmin (a.getWidth(), a.getHeight() - 78));
        gonSquare = { a.getX() + (a.getWidth() - sq) / 2, a.getY(), sq, sq };
        gonSide = { a.getX(), gonSquare.getBottom() + 6, a.getWidth(), 30 };
        readArea = { a.getX(), gonSide.getBottom() + 4, a.getWidth(), juce::jmax (0, a.getBottom() - gonSide.getBottom() - 4) };
        grReadArea = {};
    }
    phosphor = {};
}

void LevelMeters::mouseUp (const juce::MouseEvent& e)
{
    const int m = mode();
    if ((m == gon || m == osc) && ampArea.contains (e.getPosition()))
    {
        // click: AUTO, x1, x2 ... x32, AUTO; shift-click the other way
        const int a = proc.scopeAmp();
        proc.setScopeAmp (e.mods.isShiftDown() ? (a == 0 ? 32 : a / 2) : (a == 0 ? 1 : (a >= 32 ? 0 : a * 2)));
        repaint();
        return;
    }
    if (m < gon && grReadArea.contains (e.getPosition()))
    {
        grMax = 0.f;                                       // click GR max to reset it
        for (auto& a : hold) for (auto& v : a) v = -200.f;
        repaint();
    }
}

void LevelMeters::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int m = mode();
    if ((m == gon || m == osc) && scopeArea.contains (e.getPosition())) { proc.setScopeAmp (0); repaint(); }
}

void LevelMeters::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int m = mode();
    if (! ((m == gon || m == osc) && scopeArea.contains (e.getPosition()))) { Component::mouseWheelMove (e, w); return; }
    wheelAcc += w.deltaY;
    if (std::abs (wheelAcc) < 0.12f) return;
    int a = proc.scopeAmp();
    if (a == 0) a = juce::jlimit (1, 32, juce::nextPowerOfTwo (juce::roundToInt (zoomFor (m) * 0.75f)));   // from AUTO: the nearest step
    proc.setScopeAmp (wheelAcc > 0.f ? juce::jmin (32, a * 2) : juce::jmax (1, a / 2));
    wheelAcc = 0.f;
    repaint();
}

float LevelMeters::zoomFor (int m) const
{
    const int a = proc.scopeAmp();
    return a > 0 ? (float) a : (m == gon ? gonAuto : oscAuto);
}

void LevelMeters::onFrame (double dt)
{
    auto& pl = proc.meterPlayer();
    pl.advance();
    const double now = nowSec();
    float nPk[2][2] { { -200.f, -200.f }, { -200.f, -200.f } }, nGr[2] { 0.f, 0.f };
    if (pl.gen() != lastGen)
    {
        lastGen = pl.gen();
        for (const auto& f : pl.frames())
            for (int c = 0; c < 2; ++c)
            {
                nPk[0][c] = juce::jmax (nPk[0][c], toDb (f.inPeak[c]));
                nPk[1][c] = juce::jmax (nPk[1][c], toDb (f.outPeak[c]));
                nGr[c] = juce::jmax (nGr[c], f.grTotal[c]);
            }
    }
    const auto& L = pl.last();
    const bool live = pl.isLive();
    const float fall = (float) (27.0 * dt), grFall = (float) (20.0 * dt);
    for (int s = 0; s < 2; ++s)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float v = nPk[s][c];
            pk[s][c] = juce::jmax (v, pk[s][c] - fall);
            if (v >= hold[s][c]) { hold[s][c] = v; holdAt[s][c] = now; }
            else if (now - holdAt[s][c] > 1.5) hold[s][c] = juce::jmax (v, hold[s][c] - fall);
            const float r = toDb (s == 0 ? L.inRms[c] : L.outRms[c]);
            rms[s][c] = live ? r : juce::jmax (-200.f, rms[s][c] - fall);
        }
        lufs[s] = live ? (s == 0 ? L.inLufs : L.outLufs) : juce::jmax (-200.f, lufs[s] - fall);
    }
    for (int c = 0; c < 2; ++c)
    {
        const float g = nGr[c];
        gr[c] = g > gr[c] ? g : juce::jmax (g, gr[c] - grFall);
        if (g >= grHold[c]) { grHold[c] = g; grHoldAt[c] = now; }
        else if (now - grHoldAt[c] > 1.5) grHold[c] = juce::jmax (gr[c], grHold[c] - grFall);
        grMax = juce::jmax (grMax, g);
    }
    const int m = mode(), nch = juce::jmax (1, L.channels);
    bool shown = true;                                                // visible up the chain (hidden tab = not viewing)
    for (const juce::Component* c = this; c != nullptr && shown; c = c->getParentComponent()) shown = c->isVisible();
    setViewingGon (m == gon && shown);                                // the audio thread writes samples only for a GON
    if (m == gon) updateGon (dt);
    for (int s = 0; s < 2; ++s)
    {
        if (m == 2) readout[s] = lufs[s];
        else if (m == 1)
        {
            double e = 0;
            for (int c = 0; c < nch; ++c) e += std::pow (10.0, rms[s][c] / 10.0);
            readout[s] = e > 1e-20 ? (float) (10.0 * std::log10 (e / nch)) : -200.f;
        }
        else readout[s] = nch > 1 ? juce::jmax (hold[s][0], hold[s][1]) : hold[s][0];
    }
    repaint();
}

float LevelMeters::toX (float db, juce::Rectangle<int> bar) const
{
    const float f = juce::jlimit (0.f, 1.f, (db - kLow) / (kHigh - kLow));
    return (float) bar.getX() + f * (float) bar.getWidth();
}

void LevelMeters::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const int m = mode();
    if (showModes)
    {   // the title, where the mode buttons leave room for it
        const juce::String title = m == grMode ? "GAIN REDUCTION" : (m == gon ? "STEREO" : (m == osc ? "WAVE" : "LEVEL"));
        const int room = modeSeg.getX() - 6;
        for (float sz : { 12.f, 10.5f })
            if (juce::GlyphArrangement::getStringWidth (coreFont (sz, true).withExtraKerningFactor (0.08f), title) <= (float) room)
            {
                drawSpaced (g, title, { 0, 0, room, 20 }, juce::Justification::centredLeft, sz, true, P.cream);
                break;
            }
    }
    if (m == grMode) paintHistory (g);
    else if (m == gon) paintGon (g);
    else if (m == osc) paintOsc (g);
    else paintBars (g, m);

    // readouts: IN, OUT and the difference (match the output to the input by eye), then GR now / max
    const bool delta = proc.delta.load(), hasGr = proc.grStageCount() > 0;
    auto r = readArea;
    const juce::String unit = m == gon ? "OUTPUT" : (m == 2 ? "LUFS-S" : (m == 1 ? "RMS dB" : "PEAK dB"));
    g.setFont (coreFont (9.f, true)); g.setColour (P.dim);
    g.drawText (unit, r.removeFromTop (11), juce::Justification::centredRight, false);
    auto line = [&] (const juce::String& name, juce::Colour nameCol, const juce::String& value, juce::Colour c)
    {
        auto l = r.removeFromTop (14);
        g.setColour (nameCol); g.setFont (coreFont (10.f, true));
        g.drawText (name, l, juce::Justification::centredLeft, false);
        g.setColour (c); g.setFont (monoFont (11.5f));
        g.drawText (value, l, juce::Justification::centredRight, false);
        return l;
    };
    auto ampLine = [&]
    {
        // the zoom, and where the picture's edge sits in dBFS
        const int a = proc.scopeAmp();
        const float z = zoomFor (m), edge = -20.f * std::log10 (z);
        const juce::String v = a == 0 ? juce::String ("AUTO") + (z > 1.01f ? " " + juce::String (juce::roundToInt (edge)) : juce::String())
                                      : u8 ("\xc3\x97") + juce::String (a) + (a > 1 ? " " + juce::String (juce::roundToInt (edge)) : juce::String());
        ampArea = line ("AMP", P.sub, v.replace ("-", u8 ("\xe2\x88\x92")), a == 0 ? P.cream : P.accent);
    };
    if (m == gon)
    {
        const bool sig = gonHasSignal;
        const juce::Colour cc = ! sig ? P.off : (corr < 0.f ? P.red : (corr < 0.3f ? P.accent : P.green));
        const auto full = r;
        if (stackedLayout) r = full.withWidth (full.getWidth() / 2 - 8);
        line ("CORR", P.sub, sig ? (corr >= 0.f ? "+" : u8 ("\xe2\x88\x92")) + juce::String (std::abs (corr), 2) : juce::String ("--"), cc);
        line ("WIDTH", P.sub, sig ? (width < -60.f ? juce::String ("mono") : meterDb (width)) : juce::String ("--"), sig ? P.cream : P.off);
        if (stackedLayout) r = full.withTrimmedLeft (full.getWidth() / 2 + 8);
        line ("BAL", P.sub, ! sig ? juce::String ("--") : (std::abs (bal) < 0.05f ? juce::String ("C") : (bal > 0.f ? "L " : "R ") + juce::String (std::abs (bal), 1)),
              sig ? P.cream : P.off);
        ampLine();
        return;
    }
    line ("IN", P.sub, meterDb (readout[0]), P.cream);
    line (delta ? u8 ("\xce\x94") : juce::String ("OUT"), P.sub, meterDb (readout[1]), delta ? P.red : P.cream);
    const bool both = readout[0] > -99.f && readout[1] > -99.f && ! delta;
    const float diff = readout[1] - readout[0];
    const bool match = both && std::abs (diff) < 0.5f && readout[0] > -60.f;
    {
        auto l = r.removeFromTop (14);
        auto lamp = juce::Rectangle<float> ((float) l.getX(), (float) l.getCentreY() - 3.5f, 7.f, 7.f);
        if (match) { g.setColour (P.green.withAlpha (0.35f)); g.fillEllipse (lamp.expanded (3.f)); }
        g.setColour (match ? P.green : P.border); g.fillEllipse (lamp);
        g.setColour (match ? P.green : P.sub); g.setFont (coreFont (9.5f, true));
        g.drawText (match ? juce::String ("MATCH") : u8 ("OUT\xe2\x88\x92" "IN"), l.withTrimmedLeft (11), juce::Justification::centredLeft, false);
        g.setColour (both ? (match ? P.green : P.cream) : P.off); g.setFont (monoFont (11.5f));
        g.drawText (both ? meterDb (diff) : juce::String ("--"), l, juce::Justification::centredRight, false);
    }
    if (m == osc) { ampLine(); return; }
    if (hasGr)
    {
        const float now = juce::jmax (gr[0], gr[1]);
        line ("GR", P.red, meterDb (now > 0.05f ? -now : 0.f), P.cream);
        line ("  max", P.sub, meterDb (grMax > 0.05f ? -grMax : 0.f), P.cream);
    }
}

// ------------------------------------------------------------------------------------------ GON
void LevelMeters::updateGon (double dt)
{
    auto& pl = proc.meterPlayer();
    const auto& f = pl.last();
    const double rate = f.rate > 0.f ? (double) f.rate : juce::jmax (1.0, proc.sampleRateNow());
    const int want = juce::jlimit (256, (int) scopeL.size(), (int) (rate * 0.05));          // the last 50 ms
    const int got = pl.isLive() ? proc.scopeRing.read (f.scopeEnd, want, scopeL.data(), scopeR.data()) : 0;
    double sll = 0, srr = 0, slr = 0;
    for (int i = 0; i < got; ++i)
    {
        const double l = scopeL[(size_t) i], r = scopeR[(size_t) i];
        sll += l * l; srr += r * r; slr += l * r;
    }
    const double tiny = 1e-10 * juce::jmax (1, got);
    gonHasSignal = got > 0 && (sll > tiny || srr > tiny);
    if (gonHasSignal)
    {
        const double c = (sll > tiny && srr > tiny) ? slr / std::sqrt (sll * srr) : 0.0;
        const float k = (float) (1.0 - std::exp (-dt / 0.3));                               // ~300 ms like a hardware meter
        corr += ((float) c - corr) * (dt > 0.0 ? k : 1.f);
        const double mm = (sll + srr + 2.0 * slr) * 0.25, ss = (sll + srr - 2.0 * slr) * 0.25;
        width = mm > tiny ? (float) (10.0 * std::log10 (juce::jmax (ss, 1e-30) / mm)) : 0.f;
        bal = (float) (10.0 * std::log10 ((sll + 1e-30) / (srr + 1e-30)));
        bal = juce::jlimit (-60.f, 60.f, bal);
        float pk = 0.f;                                                  // AUTO: the loudest point at 80 % of the edge
        for (int i = 0; i < got; ++i) pk = juce::jmax (pk, std::abs (scopeL[(size_t) i] + scopeR[(size_t) i]) * 0.5f,
                                                        std::abs (scopeR[(size_t) i] - scopeL[(size_t) i]) * 0.5f);
        if (pk > 1e-5f)
        {
            const float target = juce::jlimit (1.f, 32.f, 0.8f / pk);
            gonAuto = target < gonAuto ? target : gonAuto + (target - gonAuto) * (float) (1.0 - std::exp (-dt / 1.5));   // fast down, slow up
        }
    }

    // the picture: points on a phosphor that fades (about 80 ms), drawn at twice the size for sharp screens
    const int S = gonSquare.getWidth() * 2;
    if (S <= 0) return;
    const auto& P = palette();
    if (! phosphor.isValid() || phosphor.getWidth() != S)
    {
        phosphor = juce::Image (juce::Image::RGB, S, S, false);
        juce::Graphics ig (phosphor); ig.fillAll (P.well);
    }
    juce::Graphics ig (phosphor);
    ig.setColour (P.well.withAlpha ((float) juce::jlimit (0.05, 1.0, 1.0 - std::exp (-juce::jmax (dt, 0.004) / 0.08))));
    ig.fillAll();
    if (got <= 0) return;
    const float half = (float) S * 0.5f - 2.f, a = zoomFor (gon);
    const int stride = juce::jmax (1, got / 2400);
    ig.setColour ((proc.delta.load() ? P.red : P.accent).withAlpha (0.6f));
    for (int i = 0; i < got; i += stride)
    {
        const float l = scopeL[(size_t) i], r = scopeR[(size_t) i];
        const float x = (float) S * 0.5f + juce::jlimit (-1.f, 1.f, (r - l) * 0.5f * a) * half;   // S across
        const float y = (float) S * 0.5f - juce::jlimit (-1.f, 1.f, (l + r) * 0.5f * a) * half;   // M up
        ig.fillRect (x - 1.f, y - 1.f, 2.2f, 2.2f);
    }
}

void LevelMeters::paintGon (juce::Graphics& g)
{
    const auto& P = palette();
    const auto sq = gonSquare.toFloat();
    if (phosphor.isValid()) g.drawImage (phosphor, sq);
    else { g.setColour (P.well); g.fillRect (sq); }
    // guides: the L and R axes on the diagonals, M straight up, S across
    const auto c = sq.getCentre();
    g.setColour (P.border);
    g.drawLine (sq.getX(), sq.getY(), sq.getRight(), sq.getBottom(), 0.8f);
    g.drawLine (sq.getRight(), sq.getY(), sq.getX(), sq.getBottom(), 0.8f);
    g.setColour (P.border.withAlpha (0.6f));
    g.drawLine (c.x, sq.getY(), c.x, sq.getBottom(), 0.6f);
    g.drawLine (sq.getX(), c.y, sq.getRight(), c.y, 0.6f);
    g.setColour (P.segEdge); g.drawRoundedRectangle (sq.reduced (0.5f), 3.f, 1.f);
    g.setFont (coreFont (8.5f, true));
    for (auto [t, r] : { std::pair<const char*, juce::Rectangle<float>> { "L", { sq.getX() + 2.f, sq.getY() + 2.f, 10.f, 10.f } },
                         { "R", { sq.getRight() - 12.f, sq.getY() + 2.f, 10.f, 10.f } },
                         { "M", { c.x - 5.f, sq.getY() + 2.f, 10.f, 10.f } } })
    {
        g.setColour (P.well.withAlpha (0.85f)); g.fillRoundedRectangle (r, 2.f);
        g.setColour (P.dim); g.drawText (t, r, juce::Justification::centred, false);
    }

    // beside it: CORRELATION (-1 ... +1) and BALANCE (L 12 dB ... R 12 dB)
    auto side = gonSide.toFloat();
    if (side.getWidth() < 30.f) return;
    auto bar = [&] (float y, const juce::String& name, float pos, juce::Colour col, bool fromCentre, const char* lo, const char* hi)
    {
        g.setFont (coreFont (8.5f, true)); g.setColour (P.dim);
        g.drawText (name, juce::Rectangle<float> (side.getX(), y, side.getWidth(), 10.f), juce::Justification::centredLeft, false);
        auto b = juce::Rectangle<float> (side.getX(), y + 11.f, side.getWidth(), 8.f);
        g.setColour (P.well); g.fillRoundedRectangle (b, 2.f);
        const float cx = b.getCentreX(), px = b.getX() + juce::jlimit (0.f, 1.f, pos) * b.getWidth();
        if (gonHasSignal)
        {
            g.setColour (col);
            if (fromCentre) g.fillRect (juce::Rectangle<float> (juce::jmin (cx, px), b.getY(), std::abs (px - cx), b.getHeight()));
            g.fillRect (juce::Rectangle<float> (px - 1.f, b.getY() - 1.f, 2.f, b.getHeight() + 2.f));
        }
        g.setColour (P.segEdge); g.fillRect (juce::Rectangle<float> (cx - 0.5f, b.getY(), 1.f, b.getHeight()));
        g.setFont (coreFont (8.f)); g.setColour (P.off);
        g.drawText (u8 (lo), juce::Rectangle<float> (b.getX(), b.getBottom() + 1.f, 20.f, 9.f), juce::Justification::centredLeft, false);
        g.drawText (u8 (hi), juce::Rectangle<float> (b.getRight() - 20.f, b.getBottom() + 1.f, 20.f, 9.f), juce::Justification::centredRight, false);
    };
    const juce::Colour cc = corr < 0.f ? P.red : (corr < 0.3f ? P.accent : P.green);
    if (stackedLayout)
    {
        const auto all = side;
        side = all.withWidth (all.getWidth() * 0.5f - 6.f);
        bar (side.getY(), "CORRELATION", (corr + 1.f) * 0.5f, cc, true, "\xe2\x88\x92" "1", "+1");
        side = all.withTrimmedLeft (all.getWidth() * 0.5f + 6.f);
        bar (side.getY(), "BALANCE", 0.5f - juce::jlimit (-12.f, 12.f, bal) / 24.f, P.cream, false, "L", "R");
        return;
    }
    bar (side.getY(), "CORRELATION", (corr + 1.f) * 0.5f, cc, true, "\xe2\x88\x92" "1", "+1");
    bar (side.getY() + 36.f, "BALANCE", 0.5f - juce::jlimit (-12.f, 12.f, bal) / 24.f, P.cream, false, "L", "R");
}

// ------------------------------------------------------------------------------------------ OSC
void LevelMeters::paintOsc (juce::Graphics& g)
{
    // the last 5 s from the frames' signed extremes: input grey behind, output on top; L above R (one lane in mono)
    const auto& P = palette();
    auto area = scopeArea.toFloat();
    g.setColour (P.well); g.fillRoundedRectangle (area, 3.f);
    const int W = (int) area.getWidth();
    if (W < 10) return;
    auto& pl = proc.meterPlayer();
    const bool stereo = juce::jmax (1, pl.last().channels) > 1 || proc.getTotalNumOutputChannels() > 1;
    const int lanes = stereo ? 2 : 1;
    struct Col { float iLo = 0, iHi = 0, oLo = 0, oHi = 0; bool any = false; };
    std::vector<Col> cols ((size_t) (W * lanes));
    double t = 0;
    for (int k = 0; k < MeterPlayer::kHistory && t < kOscSeconds; ++k)
    {
        const auto& p = pl.historyAt (k);
        if (p.dur <= 0.f) break;
        const int col = W - 1 - (int) (t / kOscSeconds * W);
        t += p.dur;
        if (col < 0) break;
        for (int ln = 0; ln < lanes; ++ln)
        {
            const int c = juce::jmin (ln, juce::jmax (1, p.channels) - 1);
            auto& cl = cols[(size_t) (ln * W + col)];
            if (! cl.any) { cl = { p.iMin[c], p.iMax[c], p.oMin[c], p.oMax[c], true }; continue; }
            cl.iLo = juce::jmin (cl.iLo, p.iMin[c]); cl.iHi = juce::jmax (cl.iHi, p.iMax[c]);
            cl.oLo = juce::jmin (cl.oLo, p.oMin[c]); cl.oHi = juce::jmax (cl.oHi, p.oMax[c]);
        }
    }
    float pk = 0.f;                                          // AUTO: the output's loudest peak at 90 % of the lane
    for (const auto& cl : cols)                              // (a louder input may run off the edge, in grey)
        if (cl.any) pk = juce::jmax (pk, std::abs (cl.oLo), std::abs (cl.oHi));
    if (pk > 1e-5f) oscAuto = juce::jlimit (1.f, 32.f, 0.9f / pk);
    const float a = zoomFor (osc), laneH = area.getHeight() / (float) lanes;
    const juce::Colour outCol = proc.delta.load() ? P.red : P.accent;
    for (int ln = 0; ln < lanes; ++ln)
    {
        const float cy = area.getY() + laneH * ((float) ln + 0.5f), hh = laneH * 0.5f - 2.f;
        auto yOf = [&] (float v) { return cy - juce::jlimit (-1.f, 1.f, v * a) * hh; };
        g.setColour (P.border); g.fillRect (juce::Rectangle<float> (area.getX(), cy - 0.3f, area.getWidth(), 0.6f));
        for (int i = 0; i < W; ++i)
        {
            const auto& cl = cols[(size_t) (ln * W + i)];
            if (! cl.any) continue;
            const float x = area.getX() + (float) i;
            g.setColour (P.inBar.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (x, yOf (cl.iHi), 1.f, juce::jmax (1.f, yOf (cl.iLo) - yOf (cl.iHi))));
            g.setColour (outCol);
            g.fillRect (juce::Rectangle<float> (x, yOf (cl.oHi), 1.f, juce::jmax (1.f, yOf (cl.oLo) - yOf (cl.oHi))));
            if (cl.oHi >= 1.f || cl.oLo <= -1.f)                // 0 dBFS reached: a red mark at the lane's edge
            {
                g.setColour (P.red);
                g.fillRect (juce::Rectangle<float> (x, cl.oHi >= 1.f ? cy - laneH * 0.5f + 0.5f : cy + laneH * 0.5f - 2.5f, 1.f, 2.f));
            }
        }
        if (ln == 1) { g.setColour (P.segEdge); g.fillRect (juce::Rectangle<float> (area.getX(), area.getY() + laneH - 0.5f, area.getWidth(), 1.f)); }
    }
    // small labels on a dark backing, so the waveform never hides them: L / R, the lane's edge in dBFS, the window
    auto tag = [&] (juce::Rectangle<float> r, const juce::String& t, juce::Justification j)
    {
        g.setFont (coreFont (8.5f, true));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 6.f;
        auto b = j == juce::Justification::centredRight ? r.withLeft (r.getRight() - w) : r.withWidth (w);
        g.setColour (P.well.withAlpha (0.85f)); g.fillRoundedRectangle (b, 2.f);
        g.setColour (P.dim); g.drawText (t, b, juce::Justification::centred, false);
    };
    if (stereo)
    {
        tag ({ area.getX() + 2.f, area.getY() + 2.f, 40.f, 10.f }, "L", juce::Justification::centredLeft);
        tag ({ area.getX() + 2.f, area.getY() + laneH + 2.f, 40.f, 10.f }, "R", juce::Justification::centredLeft);
    }
    const juce::String edge = a > 1.01f ? juce::String (juce::roundToInt (-20.f * std::log10 (a))).replace ("-", u8 ("\xe2\x88\x92")) + " dBFS" : juce::String ("0 dBFS");
    tag ({ area.getRight() - 62.f, area.getY() + 2.f, 60.f, 10.f }, edge, juce::Justification::centredRight);
    tag ({ area.getX() + 2.f, area.getBottom() - 12.f, 40.f, 10.f }, u8 ("\xe2\x88\x92") + juce::String ((int) kOscSeconds) + " s", juce::Justification::centredLeft);
}

void LevelMeters::paintBars (juce::Graphics& g, int m)
{
    const auto& P = palette();
    const bool lufsMode = m == 2, delta = proc.delta.load(), hasGr = proc.grStageCount() > 0;
    const int nch = juce::jmax (1, proc.meterPlayer().last().channels);
    const bool stereo = nch > 1 || proc.getTotalNumOutputChannels() > 1;
    const juce::String outName = delta ? u8 ("\xce\x94") : juce::String ("OUT");

    // the rows, top to bottom: L GR, L OUT, L IN, R IN, R OUT, R GR (Chris's order: GR outside, inputs in the middle)
    enum Kind { kGr, kOut, kIn };
    struct Row { juce::String label; Kind kind; int c; int gapBefore; };
    std::vector<Row> rows;
    const int grGap = 4, lvGap = 3;
    if (lufsMode)
    {
        if (hasGr) rows.push_back ({ stereo ? "L GR" : "GR", kGr, 0, 0 });
        rows.push_back ({ outName, kOut, -1, hasGr ? grGap : 0 });
        rows.push_back ({ "IN", kIn, -1, lvGap });
        if (hasGr && stereo) rows.push_back ({ "R GR", kGr, 1, grGap });
    }
    else if (stereo)
    {
        if (hasGr) rows.push_back ({ "L GR", kGr, 0, 0 });
        rows.push_back ({ "L " + outName, kOut, 0, hasGr ? grGap : 0 });
        rows.push_back ({ "L IN", kIn, 0, lvGap });
        rows.push_back ({ "R IN", kIn, 1, lvGap });
        rows.push_back ({ "R " + outName, kOut, 1, lvGap });
        if (hasGr) rows.push_back ({ "R GR", kGr, 1, grGap });
    }
    else
    {
        if (hasGr) rows.push_back ({ "GR", kGr, 0, 0 });
        rows.push_back ({ outName, kOut, 0, hasGr ? grGap : 0 });
        rows.push_back ({ "IN", kIn, 0, lvGap });
    }
    const int levelRows = (int) std::count_if (rows.begin(), rows.end(), [] (const Row& r) { return r.kind != kGr; });
    int rowH = lufsMode ? 12 : (rows.size() > 4 ? 7 : 9);
    if (lufsMode && hasGr) rowH = 9;
    juce::ignoreUnused (levelRows);
    int total = 0;
    for (auto& r : rows) total += rowH + r.gapBefore;
    const int labelW = 38;
    auto bars = barArea.withTrimmedLeft (labelW);
    int y = barArea.getY() + (barArea.getHeight() - total) / 2;
    const float x0 = toX (0.f, bars);
    for (auto& row : rows)
    {
        y += row.gapBefore;
        auto bar = juce::Rectangle<int> (bars.getX(), y, bars.getWidth(), rowH);
        const juce::Colour labelCol = row.kind == kGr ? P.red : (row.kind == kOut ? P.label : P.dim);
        g.setColour (labelCol); g.setFont (coreFont (9.5f, true));
        g.drawText (row.label, barArea.getX(), y - 3, labelW - 4, rowH + 6, juce::Justification::centredLeft, false);
        g.setColour (P.well); g.fillRoundedRectangle (bar.toFloat(), 2.f);
        if (row.kind == kGr)
        {
            // gain reduction hangs left from the 0 dB line, on the same dB scale as the level bars
            const int c = juce::jmin (row.c, nch - 1);
            const float w = juce::jmin (gr[c] * (float) bar.getWidth() / (kHigh - kLow), x0 - (float) bar.getX());
            if (w > 0.2f) { g.setColour (P.red); g.fillRect (juce::Rectangle<float> (x0 - w, (float) y, w, (float) rowH)); }
            if (grHold[c] > 0.2f)
            {
                const float hx = x0 - juce::jmin (grHold[c] * (float) bar.getWidth() / (kHigh - kLow), x0 - (float) bar.getX());
                g.setColour (P.cream); g.fillRect (juce::Rectangle<float> (hx - 1.f, (float) y, 2.f, (float) rowH));
            }
        }
        else
        {
            const int s = row.kind == kOut ? 1 : 0;
            const int c = row.c < 0 ? 0 : juce::jmin (row.c, nch - 1);
            const float v = lufsMode ? lufs[s] : (m == 1 ? rms[s][c] : pk[s][c]);
            const juce::Colour col = s == 1 ? (delta ? P.red : P.accent) : P.inBar;
            const float x1 = toX (v, bar);
            if (v > kLow)
            {
                g.setColour (col);
                g.fillRoundedRectangle (juce::Rectangle<float> ((float) bar.getX(), (float) y, juce::jmin (x1, x0) - (float) bar.getX(), (float) rowH), 2.f);
                if (x1 > x0) { g.setColour (P.red); g.fillRect (juce::Rectangle<float> (x0, (float) y, x1 - x0, (float) rowH)); }
            }
            if (m == 0 && ! lufsMode && hold[s][c] > kLow)
            {
                const float hx = toX (hold[s][c], bar);
                g.setColour (hold[s][c] > 0.f ? P.red : P.cream);
                g.fillRect (juce::Rectangle<float> (hx - 1.f, (float) y, 2.f, (float) rowH));
            }
        }
        y += rowH;
    }
    if (hasGr)
    {
        g.setColour (P.segEdge);
        for (float yy = (float) barArea.getY() + 2.f; yy < (float) barArea.getBottom(); yy += 4.f)
            g.fillRect (juce::Rectangle<float> (x0 - 0.5f, yy, 1.f, 2.f));             // the 0 dB line GR hangs from
    }
    g.setFont (coreFont (9.f)); g.setColour (P.off);
    for (float d : { -48.f, -36.f, -24.f, -12.f, -6.f, 0.f, 6.f })
    {
        const float x = toX (d, bars);
        g.fillRect (juce::Rectangle<float> (x - 0.5f, (float) barArea.getBottom() + 1.f, 1.f, 3.f));
        const int di = juce::roundToInt (d);
        g.drawText (di > 0 ? "+" + juce::String (di) : juce::String (di),
                    juce::Rectangle<float> (x - 14.f, (float) barArea.getBottom() + 3.f, 28.f, 11.f), juce::Justification::centred, false);
    }
}

void LevelMeters::paintHistory (juce::Graphics& g)
{
    // the last 4 seconds: input (grey, from the bottom), output (line), gain reduction (red, from the top);
    // levels from -48 dB (bottom) to 0 dB (top), GR on the same dB scale hanging from the top
    const auto& P = palette();
    auto area = barArea.withTrimmedLeft (24).withHeight (barArea.getHeight() + 12);
    g.setColour (P.well); g.fillRoundedRectangle (area.toFloat(), 3.f);
    const int W = area.getWidth();
    if (W < 10) return;
    const float top = (float) area.getY(), h = (float) area.getHeight(), pxDb = h / 48.f;
    auto yOf = [&] (float db) { return top + juce::jlimit (0.f, h, -db * pxDb); };
    g.setFont (coreFont (9.f)); g.setColour (P.off);
    for (int di : { 0, -12, -24, -36 })
    {
        const float d = (float) di;
        g.drawText (juce::String (di), barArea.getX(), (int) yOf (d) - 5, 22, 10, juce::Justification::centredRight, false);
        g.setColour (P.border); g.fillRect (juce::Rectangle<float> ((float) area.getX(), yOf (d), (float) W, 0.6f)); g.setColour (P.off);
    }
    std::vector<float> in ((size_t) W, -200.f), out ((size_t) W, -200.f), grv ((size_t) W, 0.f);
    auto& pl = proc.meterPlayer();
    double t = 0;
    for (int k = 0; k < MeterPlayer::kHistory && t < 4.0; ++k)
    {
        const auto& p = pl.historyAt (k);
        if (p.dur <= 0.f) break;
        const int col = W - 1 - (int) (t / 4.0 * W);
        t += p.dur;
        if (col < 0) break;
        in[(size_t) col] = juce::jmax (in[(size_t) col], toDb (p.in));
        out[(size_t) col] = juce::jmax (out[(size_t) col], toDb (p.out));
        grv[(size_t) col] = juce::jmax (grv[(size_t) col], p.gr);
    }
    juce::Path inP, outP, grP;
    const float x0 = (float) area.getX(), bottom = top + h;
    inP.startNewSubPath (x0, bottom); grP.startNewSubPath (x0, top);
    bool started = false;
    for (int i = 0; i < W; ++i)
    {
        const float x = x0 + (float) i;
        inP.lineTo (x, yOf (in[(size_t) i]));
        grP.lineTo (x, top + juce::jmin (h, grv[(size_t) i] * pxDb));
        if (out[(size_t) i] > -100.f) { if (! started) { outP.startNewSubPath (x, yOf (out[(size_t) i])); started = true; } else outP.lineTo (x, yOf (out[(size_t) i])); }
    }
    inP.lineTo (x0 + (float) W, bottom); inP.closeSubPath();
    grP.lineTo (x0 + (float) W, top); grP.closeSubPath();
    g.setColour (P.inBar.withAlpha (0.35f)); g.fillPath (inP);
    g.setColour (proc.delta.load() ? P.red : P.accent); g.strokePath (outP, juce::PathStrokeType (1.3f));
    g.setColour (P.red.withAlpha (0.85f)); g.fillPath (grP);
    g.setFont (coreFont (9.f, true));
    g.setColour (P.inBar); g.drawText ("IN", area.getRight() - 78, area.getBottom() - 12, 20, 10, juce::Justification::centredLeft, false);
    g.setColour (P.accent); g.drawText ("OUT", area.getRight() - 58, area.getBottom() - 12, 24, 10, juce::Justification::centredLeft, false);
    g.setColour (P.red); g.drawText ("GR", area.getRight() - 30, area.getBottom() - 12, 20, 10, juce::Justification::centredLeft, false);
}

// ------------------------------------------------------------------------------------------ needle
GrNeedle::GrNeedle (CoreProcessor& p, int st, int ch, Ballistics b)
    : FrameDriven (static_cast<juce::Component&> (*this)), proc (p), stage (st), channel (ch), ballistics (b)
{
    setInterceptsMouseClicks (false, false);
}

void GrNeedle::step (float target, double seconds)
{
    // a damped spring: the S Bus Comp needle (12 Hz, damping 0.6: ~9 % overshoot, ~25 ms to the target, a knock
    // on the rest peg) or VU (2.1 Hz, 0.81: 99 % in about 300 ms, ~1.5 % overshoot)
    const double wn = juce::MathConstants<double>::twoPi * (ballistics == Ballistics::Needle ? 12.0 : 2.1);
    const double z = ballistics == Ballistics::Needle ? 0.6 : 0.81;
    const double hStep = 0.0005, top = face.maxDb + 0.8;
    double xx = x, vv = v;
    for (double done = 0; done < seconds; done += hStep)
    {
        const double h = juce::jmin (hStep, seconds - done);
        const double a = wn * wn * ((double) target - xx) - 2.0 * z * wn * vv;
        vv += a * h;
        xx += vv * h;
        if (xx < 0.0) { xx = 0.0; if (vv < 0.0) vv = -vv * 0.3; }      // the rest peg (0 dB): knock
        if (xx > top) { xx = top; if (vv > 0.0) vv = -vv * 0.3; }       // the top peg
    }
    x = (float) xx; v = (float) vv;
}

void GrNeedle::onFrame (double dt)
{
    auto& pl = proc.meterPlayer();
    pl.advance();
    const float before = x;
    auto targetOf = [this] (const MeterFrame& f)
    {
        const float* src = stage >= 0 && stage < kMaxGrStages ? f.gr[stage] : f.grTotal;
        return channel >= 0 ? src[channel & 1] : (f.channels > 1 ? juce::jmax (src[0], src[1]) : src[0]);
    };
    if (pl.gen() != lastGen && ! pl.frames().empty())
    {
        lastGen = pl.gen();
        for (const auto& f : pl.frames()) step (targetOf (f), MeterPlayer::dur (f));   // played at real-time speed
    }
    else step (pl.isLive() ? targetOf (pl.last()) : 0.f, dt);            // no audio for 250 ms: back to rest
    if (std::abs (x - before) > 0.005f) repaint();
}

juce::Point<float> GrNeedle::pivot() const
{
    auto b = getLocalBounds().toFloat();
    return { b.getCentreX(), b.getBottom() - b.getHeight() * 0.12f };
}

float GrNeedle::radius() const
{
    auto b = getLocalBounds().toFloat();
    return juce::jmin (b.getWidth() * 0.44f, b.getHeight() * 0.76f);
}

float GrNeedle::angleFor (float db) const
{
    const float pos = std::pow (juce::jlimit (0.f, 1.04f, db / face.maxDb), face.curve);   // more room for small amounts
    const float half = face.sweepDeg * 0.5f;
    const float deg = face.zeroOnRight ? half - pos * face.sweepDeg : -half + pos * face.sweepDeg;
    return juce::degreesToRadians (deg);
}

void GrNeedle::paint (juce::Graphics& g)
{
    const float scale = 2.f;
    if (! faceImage.isValid() && getWidth() > 0 && getHeight() > 0)
    {
        faceImage = juce::Image (juce::Image::ARGB, getWidth() * (int) scale, getHeight() * (int) scale, true);
        juce::Graphics fg (faceImage);
        fg.addTransform (juce::AffineTransform::scale (scale));
        auto b = getLocalBounds().toFloat().reduced (1.f);
        fg.setColour (face.rim); fg.fillRoundedRectangle (b, 8.f);
        auto plate = b.reduced (5.f);
        fg.setColour (face.plate); fg.fillRoundedRectangle (plate, 6.f);
        const auto c = pivot();
        const float r = radius();
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, r * 0.9f, r * 0.9f, 0.f, angleFor (0.f), angleFor (face.maxDb), true);
        fg.setColour (face.ink); fg.strokePath (arc, juce::PathStrokeType (1.4f));
        fg.setFont (coreFont (juce::jlimit (8.f, 12.f, r * 0.11f), true));
        for (float t : face.minorTicks)
        {
            const float a = angleFor (t);
            fg.drawLine ({ c.getPointOnCircumference (r * 0.86f, a), c.getPointOnCircumference (r * 0.92f, a) }, 1.f);
        }
        for (float t : face.ticks)
        {
            const float a = angleFor (t);
            const auto p1 = c.getPointOnCircumference (r * 0.84f, a), p2 = c.getPointOnCircumference (r * 0.96f, a);
            fg.drawLine ({ p1, p2 }, 1.5f);
            const auto lp = c.getPointOnCircumference (r * 0.72f, a);
            fg.drawText (juce::String ((int) t), juce::Rectangle<float> (lp.x - 12.f, lp.y - 7.f, 24.f, 14.f), juce::Justification::centred, false);
        }
        fg.setFont (coreFont (juce::jlimit (8.f, 11.f, r * 0.095f), true).withExtraKerningFactor (0.08f));
        fg.drawText (face.label + (face.unit.isNotEmpty() ? "  " + face.unit : juce::String()),
                     juce::Rectangle<float> (plate.getX(), c.y - r * 0.42f, plate.getWidth(), 14.f), juce::Justification::centred, false);
    }
    if (faceImage.isValid()) g.drawImage (faceImage, getLocalBounds().toFloat());
    const auto c = pivot();
    const float r = radius();
    const float a = angleFor (x);
    g.setColour (face.needle);
    g.drawLine ({ c.getPointOnCircumference (r * 0.12f, a), c.getPointOnCircumference (r * 0.97f, a) }, 2.f);
    g.setColour (face.cap); g.fillEllipse (c.x - r * 0.07f, c.y - r * 0.07f, r * 0.14f, r * 0.14f);
}

// ------------------------------------------------------------------------------------------ vertical meter
// FreeBass edition (for upstream): LevelMeters standing up, for a plug-in's panel
static juce::StringArray vTopLabels() { return { "PEAK", "RMS", "LUFS" }; }
static juce::StringArray vLabels (bool gr, bool osc, bool top)
{
    juce::StringArray a { "PEAK", "RMS", "LUFS" };
    if (gr) a.add ("GR");
    a.add ("GON");
    if (osc) a.add ("OSC");
    if (a.size() <= 4) return top ? a : juce::StringArray {};
    return top ? juce::StringArray { "PEAK", "RMS", "LUFS" } : juce::StringArray (a.begin() + 3, a.size() - 3);
}
static juce::Array<int> vValues (bool gr, bool osc, bool top)
{
    juce::Array<int> a { 0, 1, 2 };
    if (gr) a.add (3);
    a.add (4);
    if (osc) a.add (5);
    if (a.size() <= 4) return top ? a : juce::Array<int> {};
    juce::Array<int> b; for (int i = top ? 0 : 3; i < (top ? 3 : a.size()); ++i) b.add (a[i]);
    return b;
}
VerticalLevelMeters::VerticalLevelMeters (CoreProcessor& p, bool gr, bool osc, int colMax)
    : FrameDriven (static_cast<juce::Component&> (*this)), proc (p), opt { gr, osc, colMax }, modeParam (p.param (p.ids().meterMode)),
      modeTop (modeParam, vLabels (gr && p.grStageCount() > 0, osc, true), vValues (gr && p.grStageCount() > 0, osc, true)),
      modeBottom (modeParam, vLabels (gr && p.grStageCount() > 0, osc, false), vValues (gr && p.grStageCount() > 0, osc, false)),
      scope (p, p.param (p.ids().meterMode), false)
{
    oneRow = vLabels (hasGr(), opt.osc, false).isEmpty();
    scope.setStackedLayout (true);
    for (auto* m : { &modeTop, &modeBottom })
    {
        m->fontSize = 10.f;
        m->setTooltip ("PEAK: sample peak with hold.  RMS: 300 ms average.  LUFS: short-term loudness (3 s).  GR: the gain "
                       "reduction with hold.  GON: the stereo picture of the output.  OSC: the last 5 seconds of the waveform. "
                       "GON and OSC zoom: scroll over the picture or click AMP; double-click for AUTO.");
        addAndMakeVisible (*m);
    }
    modeBottom.setVisible (! oneRow);
    addChildComponent (scope);
    for (auto& a : pk) for (auto& v : a) v = -200.f;
    for (auto& a : hold) for (auto& v : a) v = -200.f;
    for (auto& a : rms) for (auto& v : a) v = -200.f;
    lufs[0] = lufs[1] = -200.f;
}

bool VerticalLevelMeters::hasGr() const { return opt.gr && proc.grStageCount() > 0; }

int VerticalLevelMeters::mode() const
{
    const int m = juce::jlimit (0, 5, juce::roundToInt (modeParam.convertFrom0to1 (modeParam.getValue())));
    if (m == LevelMeters::grMode && ! hasGr()) return LevelMeters::peak;      // a mode this meter leaves out shows PEAK
    if (m == LevelMeters::osc && ! opt.osc) return LevelMeters::peak;
    return m;
}

void VerticalLevelMeters::resized()
{
    auto r = getLocalBounds();
    modeTop.setBounds (r.removeFromTop (20));
    if (! oneRow)
    {
        r.removeFromTop (4);
        auto bottomRow = r.removeFromTop (20);
        const int n = vLabels (hasGr(), opt.osc, false).size();
        modeBottom.setBounds (bottomRow.withWidth (bottomRow.getWidth() * n / 3));
    }
    r.removeFromTop (8);
    scope.setBounds (r.withTrimmedTop (-25));      // LevelMeters keeps 25 px on top for its (hidden) mode buttons
    readArea = r.removeFromBottom (hasGr() ? 56 : 56);
    grReadArea = hasGr() ? readArea.withTrimmedLeft (readArea.getWidth() / 2 + 6) : juce::Rectangle<int> {};
    barArea = r.withTrimmedBottom (14);
}

void VerticalLevelMeters::mouseUp (const juce::MouseEvent& e)
{
    if (mode() < LevelMeters::gon && grReadArea.contains (e.getPosition()))
    {
        grMax = 0.f;
        for (auto& a : hold) for (auto& v : a) v = -200.f;
        repaint();
    }
}

void VerticalLevelMeters::onFrame (double dt)
{
    const int m = mode();
    const bool pic = m == LevelMeters::gon || m == LevelMeters::osc;
    if (scope.isVisible() != pic) scope.setVisible (pic);
    auto& pl = proc.meterPlayer();
    pl.advance();
    const double now = nowSec();
    float nPk[2][2] { { -200.f, -200.f }, { -200.f, -200.f } }, nGr[2] { 0.f, 0.f };
    if (pl.gen() != lastGen)
    {
        lastGen = pl.gen();
        for (const auto& f : pl.frames())
            for (int c = 0; c < 2; ++c)
            {
                nPk[0][c] = juce::jmax (nPk[0][c], toDb (f.inPeak[c]));
                nPk[1][c] = juce::jmax (nPk[1][c], toDb (f.outPeak[c]));
                nGr[c] = juce::jmax (nGr[c], f.grTotal[c]);
            }
    }
    const auto& L = pl.last();
    const bool live = pl.isLive();
    const float fall = (float) (27.0 * dt), grFall = (float) (20.0 * dt);
    for (int s = 0; s < 2; ++s)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float v = nPk[s][c];
            pk[s][c] = juce::jmax (v, pk[s][c] - fall);
            if (v >= hold[s][c]) { hold[s][c] = v; holdAt[s][c] = now; }
            else if (now - holdAt[s][c] > 1.5) hold[s][c] = juce::jmax (v, hold[s][c] - fall);
            const float r = toDb (s == 0 ? L.inRms[c] : L.outRms[c]);
            rms[s][c] = live ? r : juce::jmax (-200.f, rms[s][c] - fall);
        }
        lufs[s] = live ? (s == 0 ? L.inLufs : L.outLufs) : juce::jmax (-200.f, lufs[s] - fall);
    }
    for (int c = 0; c < 2; ++c)
    {
        const float g = nGr[c];
        gr[c] = g > gr[c] ? g : juce::jmax (g, gr[c] - grFall);
        if (g >= grHold[c]) { grHold[c] = g; grHoldAt[c] = now; }
        else if (now - grHoldAt[c] > 1.5) grHold[c] = juce::jmax (gr[c], grHold[c] - grFall);
        grMax = juce::jmax (grMax, g);
    }
    const int nch = juce::jmax (1, L.channels);
    for (int s = 0; s < 2; ++s)
    {
        if (m == 2) readout[s] = lufs[s];
        else if (m == 1)
        {
            double e = 0;
            for (int c = 0; c < nch; ++c) e += std::pow (10.0, rms[s][c] / 10.0);
            readout[s] = e > 1e-20 ? (float) (10.0 * std::log10 (e / nch)) : -200.f;
        }
        else readout[s] = nch > 1 ? juce::jmax (hold[s][0], hold[s][1]) : hold[s][0];
    }
    if (! pic) repaint();
}

float VerticalLevelMeters::toY (float db, juce::Rectangle<int> col) const
{
    const float f = juce::jlimit (0.f, 1.f, (db - kLow) / (kHigh - kLow));
    return (float) col.getBottom() - f * (float) col.getHeight();
}

void VerticalLevelMeters::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const int m = mode();
    if (m == LevelMeters::gon || m == LevelMeters::osc) return;      // the scope child draws
    const bool lufsMode = m == 2, grView = m == LevelMeters::grMode, delta = proc.delta.load(), hasGr = this->hasGr();
    const int nch = juce::jmax (1, proc.meterPlayer().last().channels);
    const bool stereo = nch > 1 || proc.getTotalNumOutputChannels() > 1;
    const juce::String outName = delta ? u8 ("\xce\x94") : juce::String ("OUT");

    enum Kind { kGr, kOut, kIn };
    struct Col { juce::String label; Kind kind; int c; int gapBefore; };
    std::vector<Col> cols;
    if (grView)
    {
        if (stereo) { cols.push_back ({ "L GR", kGr, 0, 0 }); cols.push_back ({ "R GR", kGr, 1, 10 }); }
        else cols.push_back ({ "GR", kGr, 0, 0 });
    }
    else if (lufsMode)
    {
        if (hasGr) cols.push_back ({ "GR", kGr, 0, 0 });
        cols.push_back ({ outName, kOut, -1, hasGr ? 6 : 0 });
        cols.push_back ({ "IN", kIn, -1, 4 });
    }
    else if (stereo)
    {
        if (hasGr) cols.push_back ({ "GR", kGr, 0, 0 });
        cols.push_back ({ outName, kOut, 0, hasGr ? 6 : 0 });
        cols.push_back ({ "IN", kIn, 0, 3 });
        cols.push_back ({ "IN", kIn, 1, 3 });
        cols.push_back ({ outName, kOut, 1, 3 });
        if (hasGr) cols.push_back ({ "GR", kGr, 1, 6 });
    }
    else
    {
        if (hasGr) cols.push_back ({ "GR", kGr, 0, 0 });
        cols.push_back ({ outName, kOut, 0, hasGr ? 6 : 0 });
        cols.push_back ({ "IN", kIn, 0, 3 });
    }
    const int scaleW = 26;
    auto area = barArea.withTrimmedLeft (scaleW).withTrimmedTop (2);
    int gaps = 0; for (auto& c : cols) gaps += c.gapBefore;
    const int colW = juce::jlimit (6, grView ? 34 : opt.colMax, (area.getWidth() - gaps) / juce::jmax (1, (int) cols.size()));
    int total = gaps + colW * (int) cols.size();
    int x = area.getX() + (area.getWidth() - total) / 2;
    const int scaleX = x - scaleW;                                    // the scale stands right next to the columns
    const float grRange = 24.f;                                       // GR view: 0 ... -24 dB
    auto grToY = [&] (float red, juce::Rectangle<int> col) { return (float) col.getY() + juce::jlimit (0.f, 1.f, red / grRange) * (float) col.getHeight(); };
    float y0 = 0.f;
    for (auto& cdef : cols)
    {
        x += cdef.gapBefore;
        auto col = juce::Rectangle<int> (x, area.getY(), colW, area.getHeight());
        y0 = toY (0.f, col);
        g.setColour (P.well); g.fillRoundedRectangle (col.toFloat(), 2.f);
        if (cdef.kind == kGr)
        {
            const int c = juce::jmin (cdef.c, nch - 1);
            if (grView)
            {
                const float y1 = grToY (gr[c], col);
                if (y1 > (float) col.getY() + 0.2f) { g.setColour (P.red); g.fillRect (juce::Rectangle<float> ((float) col.getX(), (float) col.getY(), (float) colW, y1 - (float) col.getY())); }
                if (grHold[c] > 0.2f) { g.setColour (P.cream); g.fillRect (juce::Rectangle<float> ((float) col.getX(), grToY (grHold[c], col) - 1.f, (float) colW, 2.f)); }
            }
            else
            {
                // gain reduction hangs down from the 0 dB line, on the same dB scale as the level bars
                const float h = juce::jmin (gr[c] * (float) col.getHeight() / (kHigh - kLow), (float) col.getBottom() - y0);
                if (h > 0.2f) { g.setColour (P.red); g.fillRect (juce::Rectangle<float> ((float) col.getX(), y0, (float) colW, h)); }
                if (grHold[c] > 0.2f)
                {
                    const float hy = y0 + juce::jmin (grHold[c] * (float) col.getHeight() / (kHigh - kLow), (float) col.getBottom() - y0);
                    g.setColour (P.cream); g.fillRect (juce::Rectangle<float> ((float) col.getX(), hy - 1.f, (float) colW, 2.f));
                }
            }
        }
        else
        {
            const int s = cdef.kind == kOut ? 1 : 0;
            const int c = cdef.c < 0 ? 0 : juce::jmin (cdef.c, nch - 1);
            const float v = lufsMode ? lufs[s] : (m == 1 ? rms[s][c] : pk[s][c]);
            const juce::Colour colr = s == 1 ? (delta ? P.red : P.accent) : P.inBar;
            const float y1 = toY (v, col);
            if (v > kLow)
            {
                g.setColour (colr);
                const float top = juce::jmax (y1, y0);
                g.fillRoundedRectangle (juce::Rectangle<float> ((float) col.getX(), top, (float) colW, (float) col.getBottom() - top), 2.f);
                if (y1 < y0) { g.setColour (P.red); g.fillRect (juce::Rectangle<float> ((float) col.getX(), y1, (float) colW, y0 - y1)); }
            }
            if (m == 0 && ! lufsMode && hold[s][c] > kLow)
            {
                g.setColour (hold[s][c] > 0.f ? P.red : P.cream);
                g.fillRect (juce::Rectangle<float> ((float) col.getX(), toY (hold[s][c], col) - 1.f, (float) colW, 2.f));
            }
        }
        const juce::Colour labelCol = cdef.kind == kGr ? P.red : (cdef.kind == kOut ? P.label : P.dim);
        g.setColour (labelCol); g.setFont (coreFont (8.5f, true));
        g.drawText (cdef.label, x - 8, barArea.getBottom() + 1, colW + 16, 12, juce::Justification::centred, false);
        x += colW;
    }
    // the scale
    g.setFont (coreFont (9.f)); g.setColour (P.off);
    auto scaleCol = juce::Rectangle<int> (scaleX, area.getY(), scaleW, area.getHeight());
    if (grView)
        for (float d : { 0.f, 3.f, 6.f, 12.f, 18.f, 24.f })
        {
            const float yy = grToY (d, scaleCol);
            g.drawText (d == 0.f ? juce::String ("0") : u8 ("\xe2\x88\x92") + juce::String (juce::roundToInt (d)),
                        juce::Rectangle<float> ((float) scaleCol.getX(), yy - 5.5f, (float) scaleW - 4.f, 11.f), juce::Justification::centredRight, false);
        }
    else
        for (float d : { 6.f, 0.f, -6.f, -12.f, -24.f, -36.f, -48.f })
        {
            const float yy = toY (d, scaleCol);
            const int di = juce::roundToInt (d);
            g.drawText (di > 0 ? "+" + juce::String (di) : (di < 0 ? u8 ("\xe2\x88\x92") + juce::String (-di) : juce::String ("0")),
                        juce::Rectangle<float> ((float) scaleCol.getX(), yy - 5.5f, (float) scaleW - 4.f, 11.f), juce::Justification::centredRight, false);
        }

    // readouts: IN, OUT, OUT-IN (left) and GR now / max (right)
    auto r = hasGr ? readArea.withWidth (readArea.getWidth() / 2 - 6) : readArea;
    const juce::String unit = m == 2 ? "LUFS-S" : (m == 1 ? "RMS dB" : "PEAK dB");
    g.setFont (coreFont (9.f, true)); g.setColour (P.dim);
    g.drawText (unit, r.removeFromTop (11), juce::Justification::centredLeft, false);
    auto line = [&] (juce::Rectangle<int>& area2, const juce::String& name, juce::Colour nameCol, const juce::String& value, juce::Colour c)
    {
        auto l = area2.removeFromTop (14);
        g.setColour (nameCol); g.setFont (coreFont (10.f, true));
        g.drawText (name, l, juce::Justification::centredLeft, false);
        g.setColour (c); g.setFont (monoFont (11.f));
        g.drawText (value, l, juce::Justification::centredRight, false);
    };
    line (r, "IN", P.sub, meterDb (readout[0]), P.cream);
    line (r, delta ? u8 ("\xce\x94") : juce::String ("OUT"), P.sub, meterDb (readout[1]), delta ? P.red : P.cream);
    {
        const bool both = readout[0] > -99.f && readout[1] > -99.f && ! delta;
        const float diff = readout[1] - readout[0];
        const bool match = both && std::abs (diff) < 0.5f && readout[0] > -60.f;
        auto l = r.removeFromTop (14);
        auto lamp = juce::Rectangle<float> ((float) l.getX(), (float) l.getCentreY() - 3.5f, 7.f, 7.f);
        if (match) { g.setColour (P.green.withAlpha (0.35f)); g.fillEllipse (lamp.expanded (3.f)); }
        g.setColour (match ? P.green : P.border); g.fillEllipse (lamp);
        g.setColour (match ? P.green : P.sub); g.setFont (coreFont (9.5f, true));
        g.drawText (match ? juce::String ("MATCH") : u8 ("OUT\xe2\x88\x92" "IN"), l.withTrimmedLeft (11), juce::Justification::centredLeft, false);
        g.setColour (both ? (match ? P.green : P.cream) : P.off); g.setFont (monoFont (11.f));
        g.drawText (both ? meterDb (diff) : juce::String ("--"), l, juce::Justification::centredRight, false);
    }
    if (hasGr)
    {
        auto rr = grReadArea;
        rr.removeFromTop (11);
        const float nowGr = juce::jmax (gr[0], gr[1]);
        line (rr, "GR", P.red, meterDb (nowGr > 0.05f ? -nowGr : 0.f), P.cream);
        line (rr, "max", P.sub, meterDb (grMax > 0.05f ? -grMax : 0.f), P.cream);
    }
}
} // namespace core396
