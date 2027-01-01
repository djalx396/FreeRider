namespace core396
{
EcoButton::EcoButton (CoreProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("ECO: the bus this plug-in sends to the master bus comp, the channel it sends on, the key it listens to.");
    startTimerHz (4);
}

void EcoButton::paint (juce::Graphics& g)
{
    const auto& P = palette();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool linked = proc.ecosystem().connected();
    const int busKey = proc.ecoBusKey(), send = proc.ecoSendKey(), key = proc.ecoKeyKey();
    const bool active = busKey > 0 || send > 0 || key > 0;
    g.setColour (hover ? P.knob : P.well); g.fillRoundedRectangle (r, 5.f);
    g.setColour (active ? P.accent : P.segEdge); g.drawRoundedRectangle (r, 5.f, 1.f);
    auto area = getLocalBounds().reduced (10, 0);
    // a small lamp: green = on the Ecosystem Bus, red = not
    auto lamp = juce::Rectangle<float> ((float) area.getX(), (float) area.getCentreY() - 3.5f, 7.f, 7.f);
    g.setColour (linked ? P.green : P.red); g.fillEllipse (lamp);
    area.removeFromLeft (12);
    drawSpaced (g, "ECO", area.removeFromLeft (32), juce::Justification::centredLeft, 11.f, true, active ? P.accent : P.label);
    {
        const auto c = juce::Point<float> ((float) area.getRight() - 4.f, (float) area.getCentreY());
        juce::Path t; t.addTriangle (c.x - 4.f, c.y - 2.f, c.x + 4.f, c.y - 2.f, c.x, c.y + 2.5f);
        g.setColour (P.sub); g.fillPath (t);
        area.removeFromRight (14);
    }
    juce::StringArray parts;
    if (busKey > 0) parts.add (juce::String ("BUS ") + ::eco::busKeyName (busKey));
    if (send > 0) parts.add ("SEND " + juce::String (send).paddedLeft ('0', 2));
    if (key > 0) parts.add ("KEY " + (ecokey::isChannel (key) ? juce::String (key).paddedLeft ('0', 2)
                                                              : (key == ecokey::kEcoMix ? juce::String ("MIX") : juce::String (::eco::busKeyName (key)))));
    const auto text = parts.isEmpty() ? juce::String (u8 ("\xe2\x80\x94")) : parts.joinIntoString (u8 ("  \xc2\xb7  "));
    g.setColour (parts.isEmpty() ? P.dim : P.cream);
    g.setFont (coreFont (11.5f, true));
    g.drawFittedText (text, area, juce::Justification::centredLeft, 1, 0.8f);
}

void EcoButton::setChoice (const juce::String& id, int index)
{
    auto& p = proc.param (id);
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.convertTo0to1 ((float) index));
    p.endChangeGesture();
}

void EcoButton::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition())) showMenu();
}

void EcoButton::showMenu()
{
    auto& ec = proc.ecosystem();
    const int busKey = proc.ecoBusKey(), send = proc.ecoSendKey(), key = proc.ecoKeyKey();
    auto senders = [&] (int k)
    {
        const int n = ec.sendersOn (k);
        return n > 0 ? "     (" + juce::String (n) + (n == 1 ? " sender)" : " senders)") : juce::String();
    };
    juce::PopupMenu m;
    if (! ec.connected()) m.addItem (-1, "Not on the Ecosystem Bus (shared memory unavailable)", false, false);

    juce::PopupMenu busMenu;
    busMenu.addItem (100, "None", true, busKey == 0);
    for (int b = 0; b < ecokey::kBuses; ++b)
        busMenu.addItem (101 + b, juce::String ("Bus ") + ecokey::busLetter (b) + senders (ecokey::kBusFirst + b), true, busKey == ecokey::kBusFirst + b);
    m.addSubMenu ("Bus  (sends this plug-in's output as the bus key, for the master bus comp)", busMenu, true, nullptr, busKey > 0);

    juce::PopupMenu sendMenu;
    sendMenu.addItem (200, "Off", true, send == 0);
    for (int ch = 1; ch <= ecokey::kChannels; ++ch)
        sendMenu.addItem (200 + ch, ec.keyName (ch) + senders (ch), true, send == ch);
    m.addSubMenu ("Send on channel", sendMenu, true, nullptr, send > 0);

    if (proc.config().wantsKey)
    {
        juce::PopupMenu keyMenu, chMenu, busKeys, alignMenu;
        keyMenu.addItem (300, "Input (the plug-in's own signal)", true, key == 0);
        for (int ch = 1; ch <= ecokey::kChannels; ++ch)
            chMenu.addItem (300 + ch, ec.keyName (ch) + senders (ch), true, key == ch);
        keyMenu.addSubMenu ("Channel  (lined up through Align)", chMenu, true, nullptr, ecokey::isChannel (key));
        for (int b = 0; b < ecokey::kBuses; ++b)
            busKeys.addItem (300 + ecokey::kBusFirst + b, juce::String ("Bus ") + ecokey::busLetter (b) + senders (ecokey::kBusFirst + b),
                             true, key == ecokey::kBusFirst + b);
        keyMenu.addSubMenu ("Bus", busKeys, true, nullptr, ecokey::isBus (key));
        keyMenu.addItem (300 + ecokey::kEcoMix, "ECO MIX  (A + B + C + D + E + V)" + senders (ecokey::kEcoMix), true, key == ecokey::kEcoMix);
        m.addSubMenu ("Key  (what the detector listens to)", keyMenu, true, nullptr, key > 0);
        auto& al = proc.param (proc.ids().ecoAlign);
        const int a = juce::roundToInt (al.convertFrom0to1 (al.getValue()));
        const char* ms[4] = { "Short  (1024 samples at 48 kHz, 21 ms)", "Normal  (4096, 85 ms)", "Safe  (8192, 171 ms)", "Max  (16384, 341 ms)" };
        for (int i = 0; i < 4; ++i) alignMenu.addItem (600 + i, ms[i], true, a == i);
        m.addSubMenu ("Align  (channel keys: latency added while listening)", alignMenu, true);
        m.addItem (400, "Listen to the key", key > 0, proc.keyListen.load());
    }
    m.addSeparator();
    juce::PopupMenu names;
    for (int ch = 1; ch <= ecokey::kChannels; ++ch) names.addItem (500 + ch, ec.keyName (ch));
    m.addSubMenu ("Name a channel", names);

    juce::Component::SafePointer<EcoButton> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (getLocalBounds())), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& self = *safe;
        const auto& ids = self.proc.ids();
        if (r >= 100 && r <= 106) self.setChoice (ids.ecoBus, r - 100);
        else if (r >= 200 && r <= 224) self.setChoice (ids.ecoSend, r - 200);
        else if (r >= 300 && r <= 300 + ecokey::kEcoMix) self.setChoice (ids.ecoKey, r - 300);
        else if (r == 400) self.proc.keyListen = ! self.proc.keyListen.load();
        else if (r >= 600 && r <= 603) self.setChoice (ids.ecoAlign, r - 600);
        else if (r > 500 && r <= 524)
        {
            const int ch = r - 500;
            askText (self, "Name channel " + juce::String (ch).paddedLeft ('0', 2), "Shared by every Ecosystem plug-in in this DAW:",
                     self.proc.ecosystem().channelName (ch), "OK", [safe, ch] (juce::String name)
            {
                if (safe != nullptr) safe->proc.ecosystem().renameChannel (ch, name);
            });
        }
        self.proc.ecoService();
        self.repaint();
    });
}

// ------------------------------------------------------------------------------------------ REAL-TIME / RENDER + ECO (0.8.1)
static int factorIndex (int f) { return f >= 8 ? 3 : (f >= 4 ? 2 : (f >= 2 ? 1 : 0)); }

OsSelector::OsSelector (CoreProcessor& p, bool r) : proc (p), render (r)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip (render ? "RENDER: oversampling when the DAW renders offline. Click 2X, 4X or 8X to turn it on, click it again "
                         "to turn oversampling off (nothing lit = off). While ECO is on, your choice greys out and the green "
                         "one runs; yours comes back when ECO goes off."
                       : "REAL-TIME: oversampling while you play and mix. Click 2X, 4X or 8X to turn it on, click it again to "
                         "turn oversampling off (nothing lit = off). While ECO is on, your choice greys out and the green one "
                         "runs; yours comes back when ECO goes off.");
    startTimerHz (15);
}
int OsSelector::count() const
{
    const int mf = proc.maxFactorNow();
    return mf >= 8 ? 4 : (mf >= 4 ? 3 : (mf >= 2 ? 2 : 1));
}
bool OsSelector::ecoChooses() const { return proc.osState() != ::eco::sys::kOwnSettings; }
int OsSelector::ownIndex() const
{
    auto& os = proc.param (render ? proc.ids().osRender : proc.ids().osLive);
    return juce::jlimit (0, count() - 1, juce::roundToInt (os.convertFrom0to1 (os.getValue())));
}
int OsSelector::runningIndex() const { return juce::jlimit (0, count() - 1, factorIndex (proc.effectiveFactor (render))); }

int OsSelector::buttons() const { return count() - 1; }

void OsSelector::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const juce::StringArray labels { "2X", "4X", "8X" };
    const int n = buttons(), own = ownIndex(), run = runningIndex();
    const bool eco = ecoChooses();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (P.well); g.fillRoundedRectangle (r, 5.f);
    g.setColour (P.segEdge); g.drawRoundedRectangle (r, 5.f, 1.f);
    if (n <= 0)                                        // this rate allows no oversampling
    {
        g.setColour (P.off); g.setFont (coreFont (11.5f, true));
        g.drawFittedText ("OFF", getLocalBounds(), juce::Justification::centred, 1, 0.7f);
        return;
    }
    const float w = r.getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        auto b = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
        juce::Path p;
        p.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), b.getHeight(), 5.f, 5.f, i == 0, i == n - 1, i == 0, i == n - 1);
        const int idx = i + 1;                          // the parameter's choice this button stands for
        const bool lit = eco ? idx == run : idx == own;
        if (lit) { g.setColour (eco ? P.green : P.accent); g.fillPath (p); }
        else if (eco && idx == own)                     // the own choice, greyed: where it goes back
        {
            g.setColour (P.off.withAlpha (0.35f)); g.fillPath (p);
        }
        if (i > 0) { g.setColour (P.border); g.drawVerticalLine ((int) b.getX(), b.getY() + 1, b.getBottom() - 1); }
        g.setColour (lit ? P.onAccent : (eco ? P.off : P.cream));
        g.setFont (coreFont (11.5f, true));
        g.drawFittedText (labels[i], b.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.7f);
    }
}
void OsSelector::mouseUp (const juce::MouseEvent& e)
{
    if (ecoChooses() || ! getLocalBounds().contains (e.getPosition())) return;   // greyed while ECO chooses
    const int n = buttons();
    if (n <= 0) return;
    click (juce::jlimit (0, n - 1, (int) ((float) e.x / (float) getWidth() * (float) n)));
}
void OsSelector::click (int button)
{
    if (ecoChooses() || button < 0 || button >= buttons()) return;
    const int idx = button + 1;
    const int v = ownIndex() == idx ? 0 : idx;           // the lit one again = oversampling off
    auto& os = proc.param (render ? proc.ids().osRender : proc.ids().osLive);
    os.beginChangeGesture(); os.setValueNotifyingHost (os.convertTo0to1 ((float) v)); os.endChangeGesture();
    repaint();
}

EcoToggle::EcoToggle (CoreProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("ECO: the Ecosystem's quality chooses REAL-TIME and RENDER (The Core's choice when it is in the project, else "
                "2x at 44.1/48 kHz, off at 88.2/96 kHz; renders 4x / 2x). Your own choices grey out and come back when ECO goes "
                "off. While The Core's ECO OS is on, The Core chooses for every plug-in, ECO or not.");
    startTimerHz (15);
}
void EcoToggle::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const bool on = proc.ecoOversampling(), core = proc.osState() == ::eco::sys::kTheCore;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (on ? P.green : P.well); g.fillRoundedRectangle (r, 5.f);
    g.setColour (on || core ? P.green : P.segEdge); g.drawRoundedRectangle (r, 5.f, core && ! on ? 1.6f : 1.f);
    g.setColour (on ? P.onAccent : P.green);
    g.setFont (coreFont (11.5f, true));
    g.drawFittedText ("ECO", getLocalBounds(), juce::Justification::centred, 1, 0.7f);
}
void EcoToggle::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    auto& eco = proc.param (proc.ids().ecoOS);
    eco.beginChangeGesture(); eco.setValueNotifyingHost (eco.getValue() > 0.5f ? 0.f : 1.f); eco.endChangeGesture();
    repaint();
}
} // namespace core396
