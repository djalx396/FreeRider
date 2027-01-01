// EcoButton: the Ecosystem button for the top bar of every 396 plug-in.
// It shows where this instance sits (BUS, SEND, KEY) and opens the ECO menu: the bus it sends to the master bus
// comp, the channel it sends on, the key it listens to (plug-ins that use one), listen to the key, channel names,
// and every 396 plug-in in this DAW.
#pragma once

namespace core396
{
class EcoButton : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit EcoButton (CoreProcessor&);
    static constexpr int kPreferredWidth = 214, kHeight = 30;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
private:
    void timerCallback() override { repaint(); }
    void showMenu();
    void setChoice (const juce::String& id, int index);
    CoreProcessor& proc;
    bool hover = false;
};

// OVERSAMPLE with ECO: [ECO | OFF | 2X | 4X | 8X]
// 0.8.1: REAL-TIME or RENDER oversampling. While ECO chooses (this plug-in's ECO, or The Core's ECO OS), the
// plug-in's own choice greys out and what runs lights up green; the own choice can't be clicked then, and it is what
// comes back when ECO goes off.
// 0.8.3: toggles 2X 4X 8X (up to what the rate allows): click one to turn it on, click it again to turn
// oversampling off (the parameter's Off), click another to switch straight to it. Nothing lit = off.
class OsSelector : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    OsSelector (CoreProcessor&, bool render);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool ecoChooses() const;
    int ownIndex() const;          // the plug-in's own choice: 0 OFF, 1 2X, 2 4X, 3 8X
    int runningIndex() const;      // what runs now
    int buttons() const;           // toggles shown: 2X 4X 8X up to the rate's maximum (0 when only OFF is possible)
    void click (int button);       // button 0 = 2X, 1 = 4X, 2 = 8X: what a click does (tests use it too)
private:
    void timerCallback() override { repaint(); }
    int count() const;
    CoreProcessor& proc;
    const bool render;
};

// 0.8.1: the ECO button, between REAL-TIME and RENDER. Lit green = this plug-in's ECO is on.
class EcoToggle : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit EcoToggle (CoreProcessor&);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(); }
    CoreProcessor& proc;
};
} // namespace core396
