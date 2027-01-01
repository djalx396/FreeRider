namespace core396
{
AheadKnob::AheadKnob (CoreProcessor& p, int diameter)
    : proc (p), knob (p.apvts, p.ids().ahead, "Ahead", diameter)
{
    jassert (p.hasAhead());                     // Config::lookAhead must be on
    knob.valueText = [this]
    {
        static const char* t[5] = { "0 ms", "1.5 ms", "3 ms", "4.5 ms", "6 ms" };
        return juce::String (t[proc.aheadIndex()]);
    };
    knob.setTooltip ("AHEAD: the detector hears the audio this much earlier, so the gain reduction is already moving "
                     "when a peak arrives. It does not change the attack or release. The audio waits instead: up to the "
                     "room left inside the Ecosystem's fixed latency that is free, beyond it the latency grows.");
    addAndMakeVisible (knob);
    startTimerHz (8);
}

void AheadKnob::resized()
{
    knob.setBounds (0, 0, getWidth(), juce::jmin (getHeight(), 92));
}

juce::String AheadKnob::costText() const
{
    if (proc.aheadNow.load() <= 0) return {};
    const int cost = proc.aheadCost.load();
    if (cost <= 0) return "free";
    const double ms = 1000.0 * cost / juce::jmax (1.0, proc.sampleRateNow());
    return "+" + juce::String (ms, ms < 9.95 ? 1 : 0) + " ms";
}

void AheadKnob::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const auto t = costText();
    if (t.isEmpty()) return;
    g.setColour (t == "free" ? P.sub : P.accent);
    g.setFont (coreFont (10.f, t != "free"));
    g.drawText (t, 0, 90, getWidth(), 14, juce::Justification::centred, false);
}

void AheadKnob::paintOverChildren (juce::Graphics& g)
{
    // the five steps around the dial, the one in use lit
    const auto& P = palette();
    const auto c = dialCentre();
    const float r = knob.diameter() * 0.5f + 7.5f;
    const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
    const int idx = proc.aheadIndex();
    for (int i = 0; i < 5; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 4.f;
        const juce::Point<float> p (c.x + r * std::sin (a), c.y - r * std::cos (a));
        const float s = i == idx ? 4.2f : 3.0f;
        g.setColour (i == idx ? P.accent : P.off);
        g.fillEllipse (p.x - s * 0.5f, p.y - s * 0.5f, s, s);
    }
}

void AheadKnob::timerCallback()
{
    const int i = proc.aheadIndex(), c = proc.aheadCost.load();
    if (i != lastIdx || c != lastCost) { lastIdx = i; lastCost = c; repaint(); }
}
} // namespace core396
