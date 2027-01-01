// AheadKnob: the AHEAD (look-ahead) control in the 396 Core style: a five-step knob (0 / 1.5 / 3 / 4.5 / 6 ms)
// with the latency the setting costs underneath ("free" while it fits inside the Ecosystem's fixed latency).
// The footer shows one when Config::aheadInFooter is on; otherwise a plug-in puts it on its own panel:
//     core396::AheadKnob ahead { processor };   ...   ahead.setBounds (x, y, AheadKnob::kWidth, AheadKnob::kHeight);
// Only for plug-ins with Config::lookAhead on.
#pragma once

namespace core396
{
class AheadKnob : public juce::Component, private juce::Timer
{
public:
    explicit AheadKnob (CoreProcessor&, int diameter = 44);
    static constexpr int kWidth = 68, kHeight = 106;
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    juce::Point<float> dialCentre() const { return knob.getPosition().toFloat() + knob.dialCentre(); }
    juce::String costText() const;              // "free", "+0.5 ms" ...
private:
    void timerCallback() override;
    CoreProcessor& proc;
    Knob knob;
    int lastIdx = -1, lastCost = -1;
};
} // namespace core396
