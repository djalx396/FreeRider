namespace core396
{
static juce::String fmtDb (float db)
{
    if (db < -99.f) return u8 ("\xe2\x88\x92" "inf");
    const auto s = juce::String (std::abs (db), 1);
    return (db < -0.05f ? u8 ("\xe2\x88\x92") : (db > 0.05f ? juce::String ("+") : juce::String (" "))) + s;
}

// ------------------------------------------------------------------------------------------ delta
DeltaButton::DeltaButton (CoreProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("DELTA: hear only what the plug-in changes (output minus input, latency matched). "
                "With every module doing nothing it nulls to silence. Never saved with the session.");
    startTimerHz (15);
}
void DeltaButton::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const bool on = proc.delta.load();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    if (on) { g.setColour (P.red.withAlpha (0.25f)); g.fillRoundedRectangle (r, 8.f); }
    auto b = r.reduced (4.f);
    g.setColour (on ? P.red : P.well); g.fillRoundedRectangle (b, 7.f);
    g.setColour (on ? P.red.brighter (0.3f) : P.segEdge); g.drawRoundedRectangle (b, 7.f, 1.f);
    g.setColour (on ? P.cream : P.sub); g.setFont (coreFont (30.f, true));
    g.drawText (u8 ("\xce\x94"), b.withTrimmedBottom (14.f), juce::Justification::centred, false);
    drawSpaced (g, "DELTA", b.withTrimmedTop (b.getHeight() - 22.f).toNearestInt(), juce::Justification::centred, 10.f, true, on ? P.cream : P.dim);
}
void DeltaButton::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    proc.delta = ! proc.delta.load();
    repaint();
}

// ------------------------------------------------------------------------------------------ footer
CoreFooter::CoreFooter (CoreProcessor& p)
    : proc (p),
      inKnob (p.apvts, p.ids().input, "Input"), outKnob (p.apvts, p.ids().output, "Output"), mixKnob (p.apvts, p.ids().mix, "Mix"),
      pp (p.param (p.ids().pushPull), "P-P"), meters (p),
      filterSeg (p.param (p.ids().filter), { "Clean", "Air" }, { 1, 2 }),      // 0.8.3: toggles, off = Off (0)
      phaseSeg (p.param (p.ids().phase), { "Analog", "Linear" }, 1),
      osSeg (p, false), renderSeg (p, true), ecoToggle (p), deltaBtn (p)
{
    for (auto* c : std::initializer_list<juce::Component*> { &inKnob, &outKnob, &mixKnob, &pp, &meters, &filterSeg, &phaseSeg,
                                                            &osSeg, &renderSeg, &ecoToggle, &deltaBtn })
        addAndMakeVisible (c);
    if (! p.config().ioInFooter)       // 0.8.2 (from 33610): Config::ioInFooter false = no INPUT / OUTPUT / P-P
        for (auto* c : std::initializer_list<juce::Component*> { &inKnob, &outKnob, &pp }) c->setVisible (false);
    if (p.hasAhead() && p.config().aheadInFooter)
    {
        ahead = std::make_unique<AheadKnob> (p);
        addAndMakeVisible (*ahead);
    }
    filterSeg.isEnabledFn = [this]
    {
        auto& f = proc.param (proc.ids().filter);
        return proc.filtersRunning.load() || juce::roundToInt (f.convertFrom0to1 (f.getValue())) == 0;
    };
    inKnob.valueText = [this] { return proc.param (proc.ids().input).getCurrentValueAsText(); };
    pp.setTooltip ("PUSH-PULL: the OUTPUT pulls back whatever the INPUT pushes, so the level stays put while the drive changes. "
                   "OUTPUT then trims on top.");
    inKnob.setTooltip ("INPUT: level into the plug-in's modules.");
    outKnob.setTooltip ("OUTPUT: level of the processed signal, before MIX.");
    mixKnob.setTooltip ("MIX: processed against dry. The dry takes the same filter path, so they blend without phase smear.");
    filterSeg.toggleOffValue = 0;
    filterSeg.setTooltip ("FILTER: the 396 ultrasonic stages between the modules. CLEAN = Hypersonic after every module, "
                          "AIR = the stages spread from gentle to resonant. Runs at 88.2 kHz or more inside. Click CLEAN or "
                          "AIR to turn it on, click it again to turn the filter off (nothing lit = off).");
    phaseSeg.setTooltip ("PHASE of the filters: ANALOG = like hardware (phase turns in the top octave), "
                         "LINEAR = no phase change, about 1 ms more latency. Click to switch: ANALOG > LINEAR > ANALOG.");
    startTimerHz (8);
}

void CoreFooter::resized()
{
    const bool io = proc.config().ioInFooter;      // 0.8.2 (from 33610)
    const int W = getWidth(), pad = 14, gap = 16, filtW = kFilterWidth, deltaW = 76;
    const int ioW = io ? (ahead != nullptr ? 312 : 242) : (ahead != nullptr ? 140 : 62);
    stacked = proc.config().footerStacked;           // FreeBass edition: two rows
    const bool withMeter = proc.config().meterInFooter;   // FreeBass edition: the meter can live in the panel
    meters.setVisible (withMeter);
    int x = pad;
    if (! withMeter)
    {
        // one row: I/O + MIX (+ AHEAD) | FILTER / PHASE / OVERSAMPLE / RENDER | DELTA
        secIO = { x, 0, ioW, kHeight };      x += ioW + gap;
        secMeter = {};
        secFilter = { x, 0, filtW, kHeight }; x += filtW + gap;
        secDelta = { x, 0, juce::jmax (deltaW, W - pad - x), kHeight };
        stacked = false;
    }
    else if (stacked)
    {
        // row 1: I/O + MIX (+ AHEAD) and the LEVEL meters; row 2: FILTER / PHASE / OVERSAMPLE / RENDER and DELTA
        secIO = { x, 0, ioW, kHeight };      x += ioW + gap;
        secMeter = { x, 0, juce::jmax (240, W - pad - x), kHeight };
        x = pad;
        secFilter = { x, kHeight, filtW, kHeight }; x += filtW + gap;
        secDelta = { x, kHeight, juce::jmax (deltaW, W - pad - x), kHeight };
    }
    else
    {
        const int meterW = juce::jmax (240, W - (2 * pad + ioW + filtW + deltaW + 3 * gap));
        secIO = { x, 0, ioW, kHeight };      x += ioW + gap;
        secMeter = { x, 0, meterW, kHeight }; x += meterW + gap;
        secFilter = { x, 0, filtW, kHeight }; x += filtW + gap;
        secDelta = { x, 0, juce::jmax (deltaW, W - pad - x), kHeight };
    }

    const int ky = 12, kh = 92;
    inKnob.setBounds (secIO.getX(), ky, 62, kh);
    outKnob.setBounds (secIO.getX() + 112, ky, 62, kh);
    mixKnob.setBounds (secIO.getX() + (io ? 180 : 0), ky, 62, kh);
    const auto c = inKnob.dialCentre();
    pp.setBounds (secIO.getX() + 62 + 3, ky + (int) c.y - 11, 44, 22);
    if (ahead != nullptr) ahead->setBounds (secIO.getX() + (io ? 245 : 70), ky, AheadKnob::kWidth, AheadKnob::kHeight);

    meters.setBounds (secMeter.getX(), 12, secMeter.getWidth(), kHeight - 20);

    // 0.8.3: row 1 FILTER (CLEAN | AIR) over REAL-TIME + ECO, PHASE over RENDER; row 2 REAL-TIME | ECO | RENDER
    const int fx = secFilter.getX(), fy = secFilter.getY();
    const int ecoW = 52, osW = (filtW - ecoW - 16) / 2;
    osSeg.setBounds (fx, fy + 74, osW, 26);
    ecoToggle.setBounds (osSeg.getRight() + 8, fy + 74, ecoW, 26);
    renderSeg.setBounds (ecoToggle.getRight() + 8, fy + 74, fx + filtW - ecoToggle.getRight() - 8, 26);
    filterSeg.setBounds (fx, fy + 28, ecoToggle.getRight() - fx, 26);
    phaseSeg.setBounds (renderSeg.getX(), fy + 28, renderSeg.getWidth(), 26);
    if (! proc.config().ownOversampling)            // 0.8.0 (The Core): no oversampling of its own
        for (auto* comp : std::initializer_list<juce::Component*> { &filterSeg, &phaseSeg, &osSeg, &renderSeg, &ecoToggle }) comp->setVisible (false);
    statusArea = { fx, fy + 103, filtW + gap + secDelta.getWidth(), 14 };

    deltaBtn.setBounds (secDelta.withSizeKeepingCentre (juce::jmin (secDelta.getWidth(), 72), 76).withY (secDelta.getY() + 12));
}

juce::String CoreFooter::statusText (bool& warn) const
{
    const double fs = proc.sampleRateNow();
    const int f = proc.activeFactor.load();
    const auto dot = u8 ("  \xc2\xb7  ");
    const int busKey = proc.ecoBusKey(), key = proc.ecoKeyKey();
    auto& ec = proc.ecosystem();
    // warnings first (one at a time, the most important)
    juce::String w;
    auto& fp = proc.param (proc.ids().filter);
    if (key > 0 && proc.keyStatus.load() == CoreProcessor::kKeyLate)
        w = "KEY late (" + juce::String (juce::roundToInt (proc.keyLatePct.load())) + " %): "
            + (ecokey::isChannel (key) ? "raise Align or switch off anticipative FX"
                                       : "bus keys need the buses to feed this track (master bus comp)");
    else if (key > 0 && proc.keyStatus.load() == CoreProcessor::kKeyNoSender) w = "KEY " + ec.keyName (key) + ": nothing is sent there";
    else if (busKey > 0 && proc.busSendHeld.load())
        w = juce::String ("BUS ") + ::eco::busKeyName (busKey) + ": another plug-in sends it, this one stands by";
    else if (busKey > 0 && proc.theCoreBypass()) w = juce::String ("BUS ") + ::eco::busKeyName (busKey) + ": BYPASSED by The Core";
    else if (busKey > 0 && proc.theCoreKeyOnly()) w = juce::String ("BUS ") + ::eco::busKeyName (busKey) + ": KEY-ONLY by The Core (silent, keys the master)";
    else if (busKey > 0 && ec.sendersOn (busKey) > 0)
        w = juce::String ("BUS ") + ::eco::busKeyName (busKey) + ": another plug-in sends it too (it adds up)";
    else if (juce::roundToInt (fp.convertFrom0to1 (fp.getValue())) > 0 && ! proc.filtersRunning.load()) w = "FILTER idle: needs 88.2k inside";
    else if (! ec.connected()) w = "not on the Ecosystem Bus";
    warn = w.isNotEmpty();
    const int os = proc.osState();
    // 0.8.3: with no OFF buttons any more, the status line says when oversampling or the filter is off
    juce::String s = juce::String (fs / 1000.0, 1) + " kHz" + dot
                     + (os == ::eco::sys::kTheCore ? "THE CORE" + dot : (os == ::eco::sys::kOwnEco ? "ECO" + dot : juce::String()))
                     + (f <= 1 ? juce::String ("OS off") : juce::String (f) + "x");
    if (proc.rendering.load()) s << " render";
    if (proc.config().ownOversampling && juce::roundToInt (fp.convertFrom0to1 (fp.getValue())) == 0) s << dot << "filter off";
    s << dot << "latency " << proc.latencyNow.load();
    return warn ? w + dot + s : s;
}

void CoreFooter::paint (juce::Graphics& g)
{
    const auto& P = palette();
    auto all = getLocalBounds();
    g.setColour (P.bar); g.fillRect (all);
    g.setColour (P.border); g.fillRect (all.removeFromTop (1));
    for (auto* s : { &secMeter, &secFilter, &secDelta })
    {
        if (stacked && s == &secFilter) continue;              // first section of row 2: no divider on its left
        if (s->isEmpty()) continue;                            // no meter section (Config::meterInFooter false)
        g.setColour (P.border);
        g.fillRect (s->getX() - 8, s->getY() + 14, 1, kHeight - 28);
    }
    if (stacked) { g.setColour (P.border); g.fillRect (14, kHeight, getWidth() - 28, 1); }   // between the two rows
    // push-pull link: a line between INPUT and OUTPUT while it is on
    if (pp.isOn() && proc.config().ioInFooter)
    {
        const auto a = inKnob.getBounds().toFloat().getTopLeft() + inKnob.dialCentre();
        const auto b = outKnob.getBounds().toFloat().getTopLeft() + outKnob.dialCentre();
        g.setColour (P.accent.withAlpha (0.6f));
        g.drawLine (a.x + 26.f, a.y, b.x - 26.f, b.y, 1.5f);
        auto& in = proc.param (proc.ids().input);
        auto& out = proc.param (proc.ids().output);
        const float eff = out.convertFrom0to1 (out.getValue()) - in.convertFrom0to1 (in.getValue());
        g.setColour (P.accent); g.setFont (monoFont (10.f));
        g.drawText ("OUT " + fmtDb (eff), pp.getBounds().translated (0, 22).expanded (12, 0), juce::Justification::centred, false);
    }
    auto label = [&] (juce::Component& c, const juce::String& t)
    {
        drawSpaced (g, t, { c.getX(), c.getY() - 17, 200, 14 }, juce::Justification::centredLeft, 11.f, true, P.label);
    };
    if (! proc.config().ownOversampling)
    {
        drawSpaced (g, "OVERSAMPLING", { filterSeg.getX(), filterSeg.getY() - 17, 300, 14 }, juce::Justification::centredLeft, 11.f, true, P.label);
        g.setColour (P.sub); g.setFont (coreFont (12.f));
        g.drawFittedText (proc.config().zeroLatency      // Free Rider edition (fr1)
                          ? juce::String ("This plug-in runs at 1x with no filter stages and no latency of its own (a gain "
                                          "rider needs no oversampling). The Core's ECO OS leaves it at 1x.")
                          : juce::String ("This plug-in runs at 1x, no filter stages: it sets the session's REAL-TIME and RENDER "
                                          "oversampling for the other plug-ins (ECO OS)."), filterSeg.getX(), filterSeg.getY(),
                          renderSeg.getRight() - filterSeg.getX(), 72, juce::Justification::topLeft, 3);
    }
    else
    {
    label (filterSeg, "FILTER");
    label (phaseSeg, "PHASE");
    label (osSeg, "REAL-TIME");
    label (renderSeg, "RENDER");
    if (proc.osState() == ::eco::sys::kTheCore)          // The Core's ECO OS chooses for every plug-in
        drawSpaced (g, "THE CORE", { ecoToggle.getX() - 14, ecoToggle.getY() - 17, ecoToggle.getWidth() + 28, 14 },
                    juce::Justification::centred, 9.f, true, P.green);
    }
    bool warn = false;
    const auto st = statusText (warn);
    g.setFont (monoFont (10.f));
    g.setColour (warn ? P.accent : P.dim);
    g.drawText (st, statusArea, juce::Justification::centredLeft, true);
    const juce::String ver ("396 Core " CORE396_VERSION);
    if (! warn && juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), st + "    " + ver) <= (float) statusArea.getWidth())
    {
        g.setColour (P.off);                                 // the version, where the status leaves room for it
        g.drawText (ver, statusArea, juce::Justification::centredRight, false);
    }
}
} // namespace core396
