namespace core396
{
namespace
{
    constexpr int kCardW = 640, kCardH = 460, kPad = 24, kLabelW = 150;
    constexpr int kDiagW = 860, kDiagH = 500;             // the DIAGRAM tab gets a wider card (as far as the editor allows)

    juce::TextLayout layoutText (const juce::String& t, const juce::Font& f, juce::Colour c, float width,
                                 juce::Justification j = juce::Justification::topLeft)
    {
        juce::AttributedString as;
        as.append (t, f, c);
        as.setJustification (j);
        as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (as, juce::jmax (10.f, width));
        return tl;
    }

    juce::String arch()
    {
       #if JUCE_ARM
        return "arm64";
       #elif JUCE_INTEL && JUCE_64BIT
        return "x86_64";
       #else
        return "32-bit";
       #endif
    }

    juce::String builtOn()
    {
       #if JUCE_MAC
        return "macOS";
       #elif JUCE_WINDOWS
        return "Windows";
       #elif JUCE_LINUX
        return "Linux";
       #else
        return {};
       #endif
    }

    const char* kAirwindowsMit =
        "MIT License\n\nCopyright (c) 2018 Chris Johnson\n\n"
        "Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated "
        "documentation files (the \"Software\"), to deal in the Software without restriction, including without "
        "limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the "
        "Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:\n\n"
        "The above copyright notice and this permission notice shall be included in all copies or substantial portions "
        "of the Software.\n\n"
        "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED "
        "TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL "
        "THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF "
        "CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER "
        "DEALINGS IN THE SOFTWARE.";

    // 0.8.1: the plug-in's panel inside a ScalableEditor (so the credits scale with the window), else the editor
    juce::Component* editorOf (juce::Component& c)
    {
        for (juce::Component* k = &c; k != nullptr; k = k->getParentComponent())
            if (k->getProperties().contains (ScalableEditor::kPanelProperty)) return k;
        if (auto* e = dynamic_cast<juce::AudioProcessorEditor*> (&c)) return e;
        return c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    }
}

// ------------------------------------------------------------------------------------------ the scrolling text
class CreditsPanel::Content : public juce::Component
{
public:
    explicit Content (CreditsPanel& p) : panel (p) {}

    void setRows (std::vector<Row> r, int width)
    {
        rows = std::move (r);
        setSize (width, layout (width));
        repaint();
    }

    int layout (int width)
    {
        rects.clear();
        const float w = (float) width;
        float y = 2.f;
        for (auto& r : rows)
        {
            float h = 0.f;
            switch (r.kind)
            {
                case Row::heading:   y += rects.empty() ? 0.f : 12.f; h = 24.f; break;
                case Row::pair:      h = juce::jmax (18.f, layoutText (r.b, coreFont (13.f), {}, w - (float) kLabelW).getHeight()) + 5.f; break;
                case Row::paragraph: h = layoutText (r.b, coreFont (12.5f), {}, w).getHeight() + 8.f; break;
                case Row::licence:   h = 20.f + layoutText (r.b, monoFont (10.5f), {}, w).getHeight() + 12.f; break;
                case Row::link:      h = 22.f; break;
            }
            rects.push_back ({ 0.f, y, w, h });
            y += h;
        }
        return juce::roundToInt (y + 8.f);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& P = palette();
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& r = rows[i];
            const auto box = rects[i];
            switch (r.kind)
            {
                case Row::heading:
                    drawSpaced (g, r.a, box.withHeight (18.f).toNearestInt(), juce::Justification::centredLeft, 11.f, true, P.accent);
                    g.setColour (P.border); g.fillRect (box.getX(), box.getY() + 19.f, box.getWidth(), 1.f);
                    break;
                case Row::pair:
                    layoutText (r.a, coreFont (12.5f), P.dim, (float) kLabelW - 10.f).draw (g, box.withWidth ((float) kLabelW - 10.f).withTrimmedTop (1.f));
                    layoutText (r.b, coreFont (13.f), P.cream, box.getWidth() - (float) kLabelW).draw (g, box.withTrimmedLeft ((float) kLabelW));
                    break;
                case Row::paragraph:
                    layoutText (r.b, coreFont (12.5f), P.sub, box.getWidth()).draw (g, box);
                    break;
                case Row::licence:
                    g.setColour (P.label); g.setFont (coreFont (12.f, true));
                    g.drawText (r.a, box.withHeight (18.f), juce::Justification::centredLeft, false);
                    layoutText (r.b, monoFont (10.5f), P.dim, box.getWidth()).draw (g, box.withTrimmedTop (20.f));
                    break;
                case Row::link:
                {
                    g.setColour (P.dim); g.setFont (coreFont (12.5f));
                    g.drawText (r.a, box.withWidth ((float) kLabelW - 10.f), juce::Justification::centredLeft, false);
                    const auto f = coreFont (13.f);
                    const auto lw = juce::GlyphArrangement::getStringWidth (f, r.b);
                    auto lr = box.withTrimmedLeft ((float) kLabelW).withWidth (lw).withSizeKeepingCentre (lw, 18.f);
                    g.setColour (P.accent); g.setFont (f);
                    g.drawText (r.b, lr, juce::Justification::centredLeft, false);
                    g.fillRect (lr.getX(), lr.getBottom() - 1.f, lw, 1.f);
                    break;
                }
            }
        }
    }

    juce::String linkAt (juce::Point<int> p) const
    {
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].kind == Row::link && rects[i].withTrimmedLeft ((float) kLabelW).contains (p.toFloat())) return rows[i].b;
        return {};
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (linkAt (e.getPosition()).isNotEmpty() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto l = linkAt (e.getPosition());
        if (l.isNotEmpty()) juce::URL (l.contains ("://") ? l : "https://" + l).launchInDefaultBrowser();
    }

    std::vector<Row> rows;
    std::vector<juce::Rectangle<float>> rects;
    CreditsPanel& panel;
};

// ------------------------------------------------------------------------------------------ the panel
CreditsPanel* CreditsPanel::find (juce::Component& editor)
{
    for (auto* c : editor.getChildren())
        if (auto* p = dynamic_cast<CreditsPanel*> (c); p != nullptr && ! p->closing) return p;
    if (auto* se = dynamic_cast<ScalableEditor*> (&editor)) return find (se->panel());   // 0.8.1: it opens in the panel
    return nullptr;
}

CreditsPanel* CreditsPanel::show (juce::Component& editor, CoreProcessor& proc, const PowerLogo::Style& style, int tab)
{
    auto* p = find (editor);
    if (p == nullptr) p = new CreditsPanel (editor, proc, style);
    p->logoStyle = style;
    p->setTab (tab);
    p->toFront (true);
    if (p->isShowing()) p->grabKeyboardFocus();
    return p;
}

CreditsPanel::CreditsPanel (juce::Component& ed, CoreProcessor& p, const PowerLogo::Style& style)
    : editor (ed), proc (p), logoStyle (style)
{
    setTitle ("Credits");
    setWantsKeyboardFocus (true);
    content = std::make_unique<Content> (*this);
    view.setViewedComponent (content.get(), false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    addAndMakeVisible (view);
    editor.addAndMakeVisible (this);
    editor.addComponentListener (this);
    setBounds (editor.getLocalBounds());
    startTimerHz (4);
}

CreditsPanel::~CreditsPanel()
{
    if (! closing) editor.removeComponentListener (this);
    view.setViewedComponent (nullptr, false);
}

void CreditsPanel::componentBeingDeleted (juce::Component&)
{
    // the editor is closing with the panel open: go with it
    closing = true;
    editor.removeComponentListener (this);
    delete this;
}

void CreditsPanel::close()
{
    if (closing) return;
    closing = true;
    stopTimer();
    editor.removeComponentListener (this);
    setVisible (false);
    if (auto* parent = getParentComponent()) parent->removeChildComponent (this);
    juce::Component::SafePointer<CreditsPanel> self (this);
    juce::MessageManager::callAsync ([self] { delete self.getComponent(); });
}

void CreditsPanel::setTab (int t)
{
    current = juce::jlimit (0, numTabs - 1, t);
    copiedNote = {};
    resized();
    view.setViewPosition (0, 0);
    repaint();
}

void CreditsPanel::timerCallback()
{
    if (current == diagram) { repaint (cardArea); return; }   // the diagram follows the live settings
    if (current != info) return;
    auto r = rows (info);
    bool same = r.size() == content->rows.size();
    for (size_t i = 0; same && i < r.size(); ++i) same = r[i].a == content->rows[i].a && r[i].b == content->rows[i].b;
    if (! same) content->setRows (std::move (r), view.getMaximumVisibleWidth());
}

void CreditsPanel::resized()
{
    if (getParentComponent() != nullptr && getBounds() != getParentComponent()->getLocalBounds())
        setBounds (getParentComponent()->getLocalBounds());
    const int w = juce::jmin (current == diagram ? kDiagW : kCardW, getWidth() - 32),
              h = juce::jmin (current == diagram ? kDiagH : kCardH, getHeight() - 24);
    cardArea = getLocalBounds().withSizeKeepingCentre (w, h);
    closeArea = { cardArea.getRight() - 40, cardArea.getY() + 12, 28, 28 };
    tabArea[0] = { cardArea.getX() + kPad, cardArea.getY() + 96, 100, 26 };
    for (int i = 1; i < numTabs; ++i) tabArea[i] = tabArea[i - 1].translated (104, 0);
    view.setVisible (current != diagram);
    copyArea = { cardArea.getRight() - kPad - 76, tabArea[0].getY(), 76, 26 };
    view.setBounds (cardArea.getX() + kPad, cardArea.getY() + 136, cardArea.getWidth() - kPad - 12, cardArea.getHeight() - 136 - 14);
    content->setRows (rows (current), view.getMaximumVisibleWidth() - 10);
}

void CreditsPanel::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const auto& ab = proc.config().about;
    g.fillAll (juce::Colours::black.withAlpha (0.55f));
    auto c = cardArea.toFloat();
    juce::Path cardPath; cardPath.addRoundedRectangle (c, 12.f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 24, { 0, 6 }).drawForPath (g, cardPath);
    g.setColour (P.panel); g.fillPath (cardPath);
    g.setColour (P.border); g.strokePath (cardPath, juce::PathStrokeType (1.f));

    // header: the logo (lit), the name, version and developer, the tagline
    const auto logoBox = juce::Rectangle<float> (c.getX() + (float) kPad, c.getY() + 22.f, 104.f, 42.f);
    PowerLogo::paintLogo (g, logoBox, logoStyle, true);
    const float tx = logoBox.getRight() + 18.f, tw = c.getRight() - 56.f - tx;
    g.setColour (P.cream); g.setFont (coreFont (22.f, true).withExtraKerningFactor (0.03f));
    g.drawText (proc.config().pluginName, juce::Rectangle<float> (tx, c.getY() + 18.f, tw, 28.f), juce::Justification::centredLeft, true);
    g.setColour (P.sub); g.setFont (coreFont (12.5f));
    g.drawText ("version " + ab.version + juce::String::fromUTF8 ("  \xc2\xb7  by ") + ab.developer,
                juce::Rectangle<float> (tx, c.getY() + 46.f, tw, 16.f), juce::Justification::centredLeft, true);
    if (ab.tagline.isNotEmpty())
    {
        g.setColour (P.dim); g.setFont (coreFont (12.f));
        g.drawText (ab.tagline, juce::Rectangle<float> (tx, c.getY() + 63.f, tw, 16.f), juce::Justification::centredLeft, true);
    }

    // close
    {
        auto x = closeArea.toFloat().reduced (8.f);
        g.setColour (hot == 0 ? P.cream : P.dim);
        g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.6f);
        g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 1.6f);
    }
    // tabs
    const char* names[numTabs] = { "CREDITS", "INFO", "DIAGRAM" };
    for (int i = 0; i < numTabs; ++i)
    {
        const auto r = tabArea[i].toFloat();
        const bool on = i == current;
        g.setColour (on ? P.accent : (hot == 1 + i ? P.knob : P.well)); g.fillRoundedRectangle (r, 5.f);
        g.setColour (on ? P.accent : P.segEdge); g.drawRoundedRectangle (r.reduced (0.5f), 5.f, 1.f);
        drawSpaced (g, names[i], r.toNearestInt(), juce::Justification::centred, 11.f, true, on ? P.onAccent : P.label);
    }
    if (current == info)
    {
        const auto r = copyArea.toFloat();
        g.setColour (hot == numTabs + 1 ? P.knob : P.well); g.fillRoundedRectangle (r, 5.f);
        g.setColour (P.segEdge); g.drawRoundedRectangle (r.reduced (0.5f), 5.f, 1.f);
        drawSpaced (g, copiedNote.isNotEmpty() ? copiedNote : juce::String ("COPY"), r.toNearestInt(), juce::Justification::centred, 11.f, true, P.label);
    }
    g.setColour (P.border); g.fillRect (c.getX() + (float) kPad, c.getY() + 128.f, c.getWidth() - 2.f * kPad, 1.f);
    if (current == diagram)
        paintDiagram (g, juce::Rectangle<float> (c.getX() + (float) kPad, c.getY() + 140.f, c.getWidth() - 2.f * kPad, c.getHeight() - 152.f));
}

void CreditsPanel::mouseMove (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    int h = closeArea.contains (p) ? 0 : -1;
    for (int i = 0; i < numTabs && h < 0; ++i) if (tabArea[i].contains (p)) h = 1 + i;
    if (h < 0 && current == info && copyArea.contains (p)) h = numTabs + 1;
    setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (h != hot) { hot = h; repaint (cardArea); }
}

void CreditsPanel::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (! cardArea.contains (p) || closeArea.contains (p)) { close(); return; }
    for (int i = 0; i < numTabs; ++i) if (tabArea[i].contains (p)) { setTab (i); return; }
    if (current == info && copyArea.contains (p))
    {
        juce::SystemClipboard::copyTextToClipboard (text (info));
        copiedNote = "COPIED";
        repaint (copyArea);
    }
}

bool CreditsPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    if (k == juce::KeyPress::tabKey) { setTab ((current + 1) % numTabs); return true; }
    return false;
}

// ------------------------------------------------------------------------------------------ the DIAGRAM tab
namespace
{
    // what the block diagram shows, read from the live settings (message thread)
    struct DiagramState
    {
        struct Block { juce::String name, detail; bool filter = false, lit = true, detector = false; };
        std::vector<Block> blocks;
        juce::String input, output, mix, os, ahead, key, align, bus, send, latency;
        bool hasIO = false, inputLit = false, outputLit = false, mixLit = false, osLit = false, filterLit = false,
             hasAhead = false, aheadLit = false, hasKey = false, keyExternal = false, hasAlign = false,
             busLit = false, sendLit = false, power = true, delta = false, ecosystem = false;
    };

    DiagramState diagramState (CoreProcessor& proc)
    {
        DiagramState d;
        const auto& cfg = proc.config();
        auto* apv = &proc.apvts;
        auto real = [apv] (const juce::String& id) -> float
        {
            if (auto* q = apv->getParameter (id)) return q->convertFrom0to1 (q->getValue());
            return 0.f;
        };
        auto text = [apv] (const juce::String& id) -> juce::String
        {
            if (auto* q = apv->getParameter (id)) return q->getCurrentValueAsText();
            return {};
        };
        auto db = [] (float v) { return (v > 0.f ? "+" : "") + juce::String (v, 1) + " dB"; };
        // the plug-in's own blocks
        const int filterMode = juce::roundToInt (real (cfg.id.filter));
        d.filterLit = filterMode > 0 && proc.filtersRunning.load();
        // a filter block with no name gets the Core's name for that stage (by order: D, C, B, A; C+B ... with fewer modules)
        const auto stageNames = fbl::makeLayout (fbl::kAir, cfg.numModules, cfg.stageOrder).name;
        int filterIndex = 0;
        for (const auto& b : cfg.diagram)
        {
            DiagramState::Block x;
            x.name = b.name; x.detail = b.detail; x.filter = b.kind == Config::DiagramBlock::filter; x.detector = b.detector;
            if (x.filter)
            {
                if (x.name.isEmpty() && filterIndex < 4) x.name = juce::String (stageNames[(size_t) filterIndex]);
                ++filterIndex;
            }
            x.lit = x.filter ? d.filterLit : (b.onParam.isEmpty() || real (b.onParam) > 0.5f);
            d.blocks.push_back (x);
        }
        if (d.blocks.empty())       // not described yet: one box, and where the instructions are
            d.blocks.push_back ({ cfg.pluginName.toUpperCase(), "blocks not described: modules/core396/INTEGRATION.md", false, true,
                                  cfg.wantsKey || proc.hasAhead() });
        // the Core's stages
        d.hasIO = cfg.ioInFooter && apv->getParameter (cfg.id.input) != nullptr;   // 0.8.2 (from 33610): no INPUT / OUTPUT
        const bool pp = real (cfg.id.pushPull) > 0.5f;
        const float in = real (cfg.id.input), out = real (cfg.id.output), mx = real (cfg.id.mix);
        d.input = db (in);
        d.inputLit = std::abs (in) > 0.05f;
        d.output = db (out) + (pp ? " + P-P" : "");
        d.outputLit = std::abs (out) > 0.05f || (pp && d.inputLit);
        d.mix = juce::String (juce::roundToInt (mx)) + " %";
        d.mixLit = mx < 99.5f;
        const int f = proc.activeFactor.load();
        d.os = (proc.ecoOversampling() ? "ECO " : "") + juce::String (f) + "x" + juce::String::fromUTF8 ("  \xc2\xb7  FILTER ")
             + text (cfg.id.filter) + (filterMode > 0 && ! d.filterLit ? " (idle)" : "");
        if (cfg.zeroLatency && ! cfg.ownOversampling)    // Free Rider edition (fr1): nothing runs in the band
            d.os = juce::String::fromUTF8 ("1x  \xc2\xb7  NO FILTER STAGES  \xc2\xb7  NO OWN LATENCY");
        d.osLit = f > 1;
        d.hasAhead = proc.hasAhead();
        if (d.hasAhead)
        {
            const double ms = CoreProcessor::kAheadMs[(size_t) proc.aheadIndex()];
            d.ahead = ms > 0.0 ? "AHEAD " + juce::String (ms, 1) + " ms" : juce::String ("AHEAD off");
            d.aheadLit = ms > 0.0;
        }
        d.hasKey = cfg.wantsKey;
        const int key = proc.ecoKeyKey();
        d.keyExternal = key > 0;
        d.key = d.keyExternal ? proc.ecosystem().keyName (key) : juce::String ("the input");
        d.hasAlign = d.keyExternal && ecokey::isChannel (key);
        if (d.hasAlign) d.align = "ALIGN " + juce::String (juce::roundToInt (1000.0 * proc.alignSamples() / juce::jmax (1.0, proc.sampleRateNow()))) + " ms";
        d.ecosystem = proc.ecosystem().connected();
        const int bus = proc.ecoBusKey(), send = proc.ecoSendKey();
        d.busLit = bus > 0;
        d.bus = d.busLit ? juce::String ("BUS ") + ::eco::busKeyName (bus) : juce::String ("BUS off");
        d.sendLit = send > 0;
        if (d.sendLit)
        {
            const auto nm = proc.ecosystem().channelName (send);
            d.send = "SEND " + juce::String (send).paddedLeft ('0', 2) + (nm.isNotEmpty() ? " " + nm : juce::String());
        }
        else d.send = "SEND off";
        d.power = real (cfg.id.power) > 0.5f;
        d.delta = proc.delta.load();
        const int lat = proc.latencyNow.load();
        d.latency = "latency " + juce::String (lat) + " samples (" + juce::String (1000.0 * lat / juce::jmax (1.0, proc.sampleRateNow()), 2) + " ms)";
        return d;
    }

    void arrow (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour c, float w = 1.4f, bool head = true)
    {
        g.setColour (c);
        g.drawLine ({ a, b }, w);
        if (! head) return;
        const auto dir = (b - a) / juce::jmax (0.001f, a.getDistanceFrom (b));
        const juce::Point<float> n (-dir.y, dir.x);
        juce::Path t;
        t.addTriangle (b, b - dir * 7.f + n * 3.5f, b - dir * 7.f - n * 3.5f);
        g.fillPath (t);
    }

    void block (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name, const juce::String& detail, bool lit,
                juce::Colour edgeLit, float nameSize = 11.5f)
    {
        const auto& P = palette();
        g.setColour (lit ? P.knob : P.well); g.fillRoundedRectangle (r, 6.f);
        g.setColour (lit ? edgeLit : P.segEdge); g.drawRoundedRectangle (r.reduced (0.5f), 6.f, lit ? 1.4f : 1.f);
        const bool two = detail.isNotEmpty() && r.getHeight() >= 34.f;
        const auto top = two ? r.withTrimmedBottom (r.getHeight() * 0.45f) : r;
        drawSpaced (g, name, top.toNearestInt(), two ? juce::Justification::centredBottom : juce::Justification::centred,
                    nameSize, true, lit ? P.cream : P.off);
        if (two)
        {
            g.setColour (lit ? P.sub : P.off); g.setFont (coreFont (10.5f));
            g.drawFittedText (detail, r.withTrimmedTop (r.getHeight() * 0.56f).reduced (4.f, 0.f).toNearestInt(),
                              juce::Justification::centredTop, 1, 0.8f);
        }
    }

    void node (juce::Graphics& g, juce::Point<float> c, float rad, const juce::String& label, bool lit)
    {
        const auto& P = palette();
        auto r = juce::Rectangle<float> (rad * 2.f, rad * 2.f).withCentre (c);
        g.setColour (lit ? P.knob : P.well); g.fillEllipse (r);
        g.setColour (lit ? P.label : P.segEdge); g.drawEllipse (r.reduced (0.5f), 1.2f);
        drawSpaced (g, label, r.expanded (10.f, 0.f).toNearestInt(), juce::Justification::centred, 9.5f, true, lit ? P.cream : P.off);
    }
}

void CreditsPanel::paintDiagram (juce::Graphics& g, juce::Rectangle<float> A) const
{
    const auto& P = palette();
    const auto d = diagramState (proc);
    const juce::Colour line = P.sub, keyCol = P.accent, ecoCol = P.green;

    // ---- the main row, left to right: IN, INPUT, [the oversampled band: the plug-in's blocks], OUTPUT, MIX, OUT
    const float yMain = A.getY() + 128.f, hMod = 54.f, hFil = 30.f, gap = 16.f, inner = 10.f, bandPad = 12.f;
    const float wIO = 78.f, rIn = 13.f, rMix = 17.f;
    int nMod = 0, nFil = 0;
    for (const auto& b : d.blocks) (b.filter ? nFil : nMod) += 1;
    const float fixedW = 2.f * rIn + (d.hasIO ? 2.f * wIO : 0.f) + 2.f * rMix + 2.f * rIn + gap * (d.hasIO ? 5.f : 3.f) + 24.f;
    float wFil = 22.f;
    for (const auto& b : d.blocks) if (b.filter) wFil = juce::jmax (wFil, 14.f + 7.5f * (float) b.name.length());
    const float bandInner = A.getWidth() - fixedW - 2.f * bandPad - inner * (float) juce::jmax (0, (int) d.blocks.size() - 1) - wFil * (float) nFil;
    const float wMod = juce::jlimit (56.f, 104.f, nMod > 0 ? bandInner / (float) nMod : 104.f);
    float bandW = 2.f * bandPad + wFil * (float) nFil + wMod * (float) nMod + inner * (float) juce::jmax (0, (int) d.blocks.size() - 1);

    float x = A.getX() + 4.f;
    const juce::Point<float> inC (x + rIn, yMain);
    node (g, inC, rIn, "IN", true);
    x += 2.f * rIn;
    const float splitX = x + gap * 0.5f;                       // the dry path leaves here (before INPUT)
    juce::Rectangle<float> inputR, outputR;
    if (d.hasIO)
    {
        x += gap;
        inputR = { x, yMain - hMod * 0.5f, wIO, hMod };
        x += wIO;
    }
    x += gap;
    const juce::Rectangle<float> band (x, yMain - hMod * 0.5f - 26.f, bandW, hMod + 52.f);
    x += bandW;
    if (d.hasIO) { x += gap; outputR = { x, yMain - hMod * 0.5f, wIO, hMod }; x += wIO; }
    x += gap;
    const juce::Point<float> mixC (x + rMix, yMain);
    x += 2.f * rMix + gap + 24.f;
    const juce::Point<float> outC (x + rIn, yMain);

    // Free Rider edition (fr2): no band at zero latency (no oversampling, no filter stages), no MIX without MIX
    const bool noBand = proc.config().zeroLatency && ! proc.config().ownOversampling, noMix = ! proc.config().mixInFooter;
    // the band: oversampling up / down around the plug-in's blocks, with the filter mode
    if (! noBand) {
    g.setColour (d.osLit ? P.panel.brighter (0.12f) : P.panel.brighter (0.05f)); g.fillRoundedRectangle (band, 10.f);
    g.setColour (d.osLit ? P.knobEdge : P.border);
    {
        juce::Path pth; pth.addRoundedRectangle (band, 10.f);
        const float dashes[] = { 5.f, 4.f };
        juce::PathStrokeType st (1.1f); juce::Path dsh; st.createDashedStroke (dsh, pth, dashes, 2);
        g.fillPath (dsh);
    }
    drawSpaced (g, "OVERSAMPLE " + d.os, band.withHeight (22.f).reduced (12.f, 0.f).toNearestInt(), juce::Justification::centredLeft, 9.5f, true,
                d.osLit ? P.label : P.dim);
    g.setColour (P.dim); g.setFont (coreFont (9.5f));
    g.drawText (juce::String::fromUTF8 ("\xe2\x86\x91 up"), band.withWidth (40.f).withTrimmedTop (band.getHeight() - 20.f).translated (8.f, 0.f), juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("down \xe2\x86\x93"), band.withTrimmedLeft (band.getWidth() - 48.f).withTrimmedTop (band.getHeight() - 20.f).translated (-8.f, 0.f), juce::Justification::centredRight);
    }

    // the blocks
    std::vector<juce::Rectangle<float>> rects;
    float bx = band.getX() + bandPad;
    for (const auto& b : d.blocks)
    {
        const float w = b.filter ? wFil : wMod, h = b.filter ? hFil : hMod;
        rects.push_back ({ bx, yMain - h * 0.5f, w, h });
        bx += w + inner;
    }
    // signal lines first (under the boxes)
    auto lineCol = [&] (bool lit) { return lit ? line : P.off; };
    juce::Point<float> prev = inC.translated (rIn, 0.f);
    auto connect = [&] (juce::Point<float> to, bool lit) { arrow (g, prev, to, lineCol (lit)); };
    if (d.hasIO) { connect (inputR.getCentre().withX (inputR.getX()), true); prev = inputR.getCentre().withX (inputR.getRight()); }
    for (size_t i = 0; i < rects.size(); ++i)
    {
        connect (rects[i].getCentre().withX (rects[i].getX()), true);
        prev = rects[i].getCentre().withX (rects[i].getRight());
    }
    if (d.hasIO) { connect (outputR.getCentre().withX (outputR.getX()), true); prev = outputR.getCentre().withX (outputR.getRight()); }
    connect (mixC.translated (-rMix, 0.f), true);
    const float tapX = mixC.x + rMix + (outC.x - rIn - mixC.x - rMix) * 0.45f;   // what goes out (and on the Ecosystem)
    arrow (g, mixC.translated (rMix, 0.f), outC.translated (-rIn, 0.f), lineCol (true));

    // the dry path: under the band, the same filters and delays, no modules
    const float yDry = band.getBottom() + 26.f;
    g.setColour (line);
    g.drawLine (splitX, yMain, splitX, yDry, 1.2f);
    g.drawLine (splitX, yDry, mixC.x, yDry, 1.2f);
    arrow (g, { mixC.x, yDry }, mixC.translated (0.f, rMix), line, 1.2f);
    g.fillEllipse (juce::Rectangle<float> (5.f, 5.f).withCentre ({ splitX, yMain }));
    g.setColour (P.dim); g.setFont (coreFont (10.5f));
    g.drawText (noBand ? juce::String ("DRY: lined up with the audio (for DELTA and the bypass)")
                       : juce::String ("DRY: the same filter stages and delays, no modules (so MIX and DELTA line up)"),
                juce::Rectangle<float> (splitX + 10.f, yDry + 3.f, mixC.x - splitX - 20.f, 16.f), juce::Justification::centred);

    // boxes
    if (d.hasIO)
    {
        block (g, inputR, "INPUT", d.input, d.inputLit, P.label);
        block (g, outputR, "OUTPUT", d.output, d.outputLit, P.label);
    }
    for (size_t i = 0; i < rects.size(); ++i)
        block (g, rects[i], d.blocks[i].name, d.blocks[i].filter ? juce::String() : d.blocks[i].detail, d.blocks[i].lit,
               d.blocks[i].filter ? P.accent.withAlpha (0.7f) : P.label, d.blocks[i].filter ? 11.f : 11.5f);
    if (noMix) node (g, mixC, rMix, juce::String::fromUTF8 ("\xce\x94"), d.delta);   // fr2: the dry only feeds DELTA
    else
    {
    node (g, mixC, rMix, "MIX", d.mixLit);
    g.setColour (d.mixLit ? P.sub : P.off); g.setFont (coreFont (10.f));
    g.drawText (d.mix, juce::Rectangle<float> (60.f, 14.f).withCentre (mixC.translated (0.f, -rMix - 9.f)), juce::Justification::centred);
    }
    node (g, outC, rIn, "OUT", true);
    // POWER and DELTA sit between MIX and OUT
    {
        auto tag = [&] (juce::Rectangle<float> r, const juce::String& t, bool on, juce::Colour c)
        {
            g.setColour (on ? c.withAlpha (0.2f) : P.well); g.fillRoundedRectangle (r, 4.f);
            g.setColour (on ? c : P.segEdge); g.drawRoundedRectangle (r.reduced (0.5f), 4.f, 1.f);
            drawSpaced (g, t, r.toNearestInt(), juce::Justification::centred, 8.5f, true, on ? P.cream : P.off);
        };
        const float cx = juce::jmin (outC.x, A.getRight() - 30.f);
        tag (juce::Rectangle<float> (56.f, 15.f).withCentre ({ cx, yMain - 46.f }), d.power ? "POWER" : "POWER OFF", d.power, P.green);
        if (! noMix) tag (juce::Rectangle<float> (56.f, 15.f).withCentre ({ cx, yMain - 27.f }), "DELTA", d.delta, P.red);
    }

    // the key: above the band, into the detector(s); AHEAD under the detector
    int firstDet = -1;
    for (size_t i = 0; i < d.blocks.size(); ++i) if (d.blocks[i].detector && firstDet < 0) firstDet = (int) i;
    if (firstDet >= 0)
    {
        const auto& det = rects[(size_t) firstDet];
        if (d.hasKey)
        {
            const float yKey = A.getY() + 18.f;
            juce::Rectangle<float> keyR (det.getCentreX() - (d.hasAlign ? 150.f : 60.f), yKey - 17.f, 120.f, 34.f);
            block (g, keyR, "KEY", d.key, d.keyExternal, keyCol, 10.5f);
            juce::Point<float> from = keyR.getCentre().withX (keyR.getRight());
            if (d.hasAlign)
            {
                juce::Rectangle<float> alR (keyR.getRight() + 24.f, keyR.getY(), 104.f, 34.f);
                arrow (g, from, alR.getCentre().withX (alR.getX()), keyCol);
                block (g, alR, "ALIGN", d.align.fromFirstOccurrenceOf (" ", false, false) + " (the audio waits too)", true, keyCol, 10.5f);
                from = alR.getCentre().withY (alR.getBottom());
                arrow (g, from, { from.x, det.getY() - 1.f }, keyCol);
            }
            else
                arrow (g, keyR.getCentre().withY (keyR.getBottom()), { det.getCentreX(), det.getY() - 1.f }, d.keyExternal ? keyCol : P.off);
            if (! d.keyExternal)
            {
                g.setColour (P.dim); g.setFont (coreFont (10.f));
                g.drawText ("ECO > KEY: listen to another track", keyR.translated (keyR.getWidth() + 14.f, 0.f).withWidth (200.f), juce::Justification::centredLeft);
            }
        }
        if (d.hasAhead)
        {
            auto r = juce::Rectangle<float> (det.getWidth() + 8.f, 16.f).withCentre ({ det.getCentreX(), det.getBottom() + 14.f });
            g.setColour (d.aheadLit ? keyCol.withAlpha (0.18f) : P.well); g.fillRoundedRectangle (r, 4.f);
            g.setColour (d.aheadLit ? keyCol : P.segEdge); g.drawRoundedRectangle (r.reduced (0.5f), 4.f, 1.f);
            drawSpaced (g, d.ahead, r.toNearestInt(), juce::Justification::centred, 8.5f, true, d.aheadLit ? P.cream : P.off);
        }
    }

    // the Ecosystem: what goes out is sent on the bus key and the channel
    {
        const float yE = yDry + 46.f;
        const float right = juce::jmin (outC.x + 10.f, A.getRight() - 4.f);
        juce::Rectangle<float> sendR (right - 118.f, yE - 15.f, 118.f, 30.f), busR (sendR.getX() - 104.f, yE - 15.f, 94.f, 30.f);
        g.setColour (d.busLit || d.sendLit ? ecoCol : P.off);
        g.fillEllipse (juce::Rectangle<float> (5.f, 5.f).withCentre ({ tapX, yMain }));
        g.drawLine (tapX, yMain, tapX, yE - 26.f, 1.2f);
        g.drawLine (busR.getCentreX(), yE - 26.f, sendR.getCentreX(), yE - 26.f, 1.2f);
        arrow (g, { busR.getCentreX(), yE - 26.f }, busR.getCentre().withY (busR.getY()), d.busLit ? ecoCol : P.off, 1.2f);
        arrow (g, { sendR.getCentreX(), yE - 26.f }, sendR.getCentre().withY (sendR.getY()), d.sendLit ? ecoCol : P.off, 1.2f);
        block (g, busR, d.bus, {}, d.busLit, ecoCol, 10.f);
        block (g, sendR, d.send, {}, d.sendLit, ecoCol, 10.f);
        g.setColour (P.dim); g.setFont (coreFont (10.f));
        g.drawText (d.ecosystem ? "ECOSYSTEM" : "ECOSYSTEM (not connected)", juce::Rectangle<float> (busR.getX() - 150.f, yE - 8.f, 140.f, 16.f), juce::Justification::centredRight);
    }

    // what is wrong with the plug-in's description (for the developer; a finished plug-in shows nothing here)
    const auto problems = proc.diagramProblems();
    if (! problems.isEmpty())
    {
        g.setColour (P.red); g.setFont (coreFont (10.5f, true));
        g.drawText ("Diagram: " + problems.joinIntoString ("; "), A.withTrimmedTop (A.getHeight() - 34.f).withHeight (16.f),
                    juce::Justification::centredLeft, true);
    }
    // legend
    g.setColour (P.dim); g.setFont (coreFont (10.5f));
    g.drawText ("Lit = working now, dim = off. Follows the settings live." + juce::String::fromUTF8 ("   \xc2\xb7   ") + d.latency,
                A.withTrimmedTop (A.getHeight() - 16.f), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------ what it says
std::vector<CreditsPanel::Row> CreditsPanel::rows (int t) const
{
    const auto& cfg = proc.config();
    const auto& ab = cfg.about;
    const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
    std::vector<Row> r;
    if (t == credits)
    {
        r.push_back ({ Row::heading, "CREDITS", {} });
        if (ab.credits.empty()) r.push_back ({ Row::pair, "Developer", ab.developer });
        for (const auto& c : ab.credits) r.push_back ({ Row::pair, c.first, c.second });
        if (ab.notes.isNotEmpty()) r.push_back ({ Row::paragraph, {}, ab.notes });
        if (ab.website.isNotEmpty()) r.push_back ({ Row::link, "Website", ab.website });
        r.push_back ({ Row::heading, "BUILT ON", {} });
        r.push_back ({ Row::pair, "396 Core", juce::String ("v") + CORE396_VERSION + ": filter stages, oversampling, input / output, "
                                              "meters, presets and A/B, the Ecosystem" });
        r.push_back ({ Row::pair, "Filter stages", "Airwindows Hypersonic, by Chris Johnson (MIT licence)" });
        r.push_back ({ Row::pair, "Framework", juce::SystemStats::getJUCEVersion() });
        r.push_back ({ Row::heading, "LICENCES", {} });
        for (const auto& l : ab.licences) r.push_back ({ Row::licence, l.first, l.second });
        r.push_back ({ Row::licence, "Airwindows Hypersonic (the filter stages)", kAirwindowsMit });
        r.push_back ({ Row::paragraph, {}, "VST is a registered trademark of Steinberg Media Technologies GmbH. "
                                           "Audio Units is a trademark of Apple Inc." });
        r.push_back ({ Row::paragraph, {}, ab.copyright });
        return r;
    }
    if (t == diagram)
    {
        const auto d = diagramState (proc);
        juce::String chain = "IN";
        if (d.hasIO) chain << " > INPUT " << d.input;
        const bool noBand = proc.config().zeroLatency && ! proc.config().ownOversampling, noMix = ! proc.config().mixInFooter;   // fr2
        if (! noBand) chain << " > [" << d.os << ":";
        for (const auto& b : d.blocks)
        {
            chain << " > " << b.name << (b.lit ? "" : " (off)");
            if (b.detector)
            {
                juce::StringArray extra;
                if (d.hasKey) extra.add ("key: " + d.key + (d.hasAlign ? ", " + d.align : juce::String()));
                if (d.hasAhead) extra.add (d.ahead);
                if (! extra.isEmpty()) chain << " (" << extra.joinIntoString (", ") << ")";
            }
        }
        if (! noBand) chain << " ]";
        if (d.hasIO) chain << " > OUTPUT " << d.output;
        if (! noMix) chain << " > MIX " << d.mix;
        chain << " > " << (d.power ? "POWER" : "POWER OFF") << (d.delta ? " > DELTA" : "") << " > OUT";
        r.push_back ({ Row::heading, "DIAGRAM", {} });
        r.push_back ({ Row::pair, "Signal path", chain });
        r.push_back ({ Row::pair, "Dry path", noBand ? juce::String ("IN > lined up with the audio > DELTA and the bypass")
                                                     : juce::String ("IN > the same filter stages and delays, no modules > MIX") });
        r.push_back ({ Row::pair, "Ecosystem", d.bus + ", " + d.send });
        r.push_back ({ Row::pair, "Latency", d.latency.fromFirstOccurrenceOf ("latency ", false, false) });
        const auto problems = proc.diagramProblems();
        if (! problems.isEmpty()) r.push_back ({ Row::pair, "Problems", problems.joinIntoString ("; ") });
        return r;
    }
    // INFO: this plug-in, this computer, this instance
    auto* pr = &proc;
    auto choiceText = [pr] (const juce::String& id)
    {
        auto* p = pr->apvts.getParameter (id);
        return p != nullptr ? p->getCurrentValueAsText() : juce::String();
    };
    r.push_back ({ Row::heading, "THIS PLUG-IN", {} });
    r.push_back ({ Row::pair, "Plug-in", cfg.pluginName + " " + ab.version });
    const juce::String fmt = proc.wrapperType == juce::AudioProcessor::wrapperType_Undefined
                                 ? juce::String ("not loaded by a host")
                                 : juce::String (juce::AudioProcessor::getWrapperTypeDescription (proc.wrapperType));
    r.push_back ({ Row::pair, "Format", fmt + dot + arch() });
    r.push_back ({ Row::pair, "Developer", ab.developer });
    r.push_back ({ Row::pair, "Built", juce::String (__DATE__) + ", " + juce::String (__TIME__).substring (0, 5)
                                       + (builtOn().isNotEmpty() ? " for " + builtOn() : juce::String()) });
    r.push_back ({ Row::pair, "396 Core", CORE396_VERSION });
    r.push_back ({ Row::pair, "Framework", juce::SystemStats::getJUCEVersion() });
    r.push_back ({ Row::heading, "THIS COMPUTER", {} });
    juce::PluginHostType host;
    r.push_back ({ Row::pair, "Host", juce::String (host.getHostDescription()) });
    r.push_back ({ Row::pair, "System", juce::SystemStats::getOperatingSystemName() });
    const auto cpu = juce::SystemStats::getCpuModel();
    r.push_back ({ Row::pair, "Processor", (cpu.isNotEmpty() ? cpu + dot : juce::String()) + juce::String (juce::SystemStats::getNumCpus()) + " cores" });
    r.push_back ({ Row::heading, "THIS INSTANCE", {} });
    const double fs = proc.sampleRateNow();
    const int lat = proc.latencyNow.load();
    const int ch = proc.getTotalNumOutputChannels();
    r.push_back ({ Row::pair, "Session", juce::String (fs / 1000.0, 1) + " kHz" + dot + "block " + juce::String (proc.getBlockSize())
                                         + dot + (ch == 1 ? "mono" : ch == 2 ? "stereo" : juce::String (ch) + " channels")
                                         + (proc.rendering.load() ? dot + "rendering" : juce::String()) });
    juce::String latText = juce::String (lat) + " samples (" + juce::String (1000.0 * lat / juce::jmax (1.0, fs), 2) + " ms)";
    if (cfg.ecosystemLatency && lat == proc.ecoLatencyTarget()) latText << ", the Ecosystem's fixed latency";
    r.push_back ({ Row::pair, "Latency", latText });
    if (cfg.zeroLatency && ! cfg.ownOversampling)         // Free Rider edition (fr1)
        r.push_back ({ Row::pair, "Oversampling", "1x (none)" + dot + "no filter stages" + dot + "zero latency" });
    else
    r.push_back ({ Row::pair, "Oversampling", juce::String (proc.activeFactor.load()) + "x running"
                                              + (proc.ecoOversampling() ? juce::String (" (ECO)") : juce::String (" (by hand)"))
                                              + dot + "FILTER " + choiceText (cfg.id.filter) + dot + "PHASE " + choiceText (cfg.id.phase) });
    if (proc.hasAhead())
    {
        const int cost = proc.aheadCost.load();
        r.push_back ({ Row::pair, "AHEAD", choiceText (cfg.id.ahead)
                                           + (proc.aheadNow.load() <= 0 ? juce::String()
                                              : cost <= 0 ? juce::String (", inside the fixed latency")
                                                          : ", +" + juce::String (cost) + " samples of latency") });
    }
    auto& ec = proc.ecosystem();
    juce::String eco = ec.connected() ? "on the Ecosystem Bus" : "not on the Ecosystem Bus";
    if (proc.ecoBusKey() > 0)  eco << dot << "BUS " << ::eco::busKeyName (proc.ecoBusKey());
    if (proc.ecoSendKey() > 0) eco << dot << "SEND " << ec.keyName (proc.ecoSendKey());
    if (proc.ecoKeyKey() > 0)  eco << dot << "KEY " << ec.keyName (proc.ecoKeyKey()) << " (+" << proc.keyDelaySamples() << " samples)";
    r.push_back ({ Row::pair, "Ecosystem", eco });
    r.push_back ({ Row::pair, "POWER", proc.param (cfg.id.power).getValue() > 0.5f ? "on" : "off" });
    r.push_back ({ Row::pair, "Your presets", proc.presets().userFolder().getFullPathName() });
    return r;
}

juce::String CreditsPanel::text (int t) const
{
    juce::String s;
    s << proc.config().pluginName << " " << proc.config().about.version << "\n";
    for (const auto& r : rows (t))
        switch (r.kind)
        {
            case Row::heading:   s << "\n" << r.a << "\n"; break;
            case Row::pair:
            case Row::link:      s << r.a << ": " << r.b << "\n"; break;
            case Row::paragraph: s << r.b << "\n"; break;
            case Row::licence:   s << r.a << "\n" << r.b << "\n"; break;
        }
    return s;
}

// ------------------------------------------------------------------------------------------ the name and version
void showCredits (juce::Component& from, CoreProcessor& proc, PowerLogo* logo, int tab)
{
    juce::Component* ed = editorOf (from);
    if (ed == nullptr) ed = from.getTopLevelComponent();
    if (ed == nullptr) return;
    CreditsPanel::show (*ed, proc, logo != nullptr ? logo->style() : PowerLogo::Style::core(), tab);
}

PluginTitle::PluginTitle (CoreProcessor& p, juce::String name, juce::String versionSuffix)
    : proc (p), title (name.isNotEmpty() ? name : p.config().pluginName.toUpperCase()), suffix (std::move (versionSuffix))
{
    setTitle ("About " + p.config().pluginName);
    setTooltip ("Credits and information");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::String PluginTitle::versionLine() const { return "v" + proc.config().about.version + suffix; }

void PluginTitle::paint (juce::Graphics& g)
{
    const auto& P = palette();
    auto r = getLocalBounds().toFloat();
    const auto nameCol = nameColour.isTransparent() ? P.cream : nameColour;
    const auto verCol = versionColour.isTransparent() ? P.dim : versionColour;
    g.setColour (hover ? nameCol.brighter (0.15f) : nameCol);
    g.setFont (coreFont (nameHeight, true).withExtraKerningFactor (0.04f));
    g.drawText (title, r.removeFromTop (nameHeight * 1.27f), juce::Justification::centredLeft, false);
    g.setColour (hover ? P.accent : verCol);
    g.setFont (monoFont (versionHeight));
    const auto vl = versionLine();
    auto vr = r.removeFromTop (versionHeight * 1.4f).withTrimmedLeft (1.f);
    g.drawText (vl, vr, juce::Justification::centredLeft, false);
    if (hover)
    {
        const float w = juce::GlyphArrangement::getStringWidth (monoFont (versionHeight), vl);
        g.fillRect (vr.getX(), vr.getBottom() - 1.f, w, 1.f);
    }
}

void PluginTitle::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition())) showCredits (*this, proc, logo.getComponent());
}

CreditsHotspot::CreditsHotspot (CoreProcessor& p) : proc (p)
{
    setTooltip ("Credits and information");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setInterceptsMouseClicks (true, false);
}

void CreditsHotspot::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition())) showCredits (*this, proc, logo.getComponent());
}
} // namespace core396
