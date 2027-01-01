// CoreLook: colours, fonts and the small controls the 396 Core panel parts are made of
// (the RBA-6A / LA-LA style: dark panel, cream text, orange accent).
#pragma once

namespace core396
{
struct Palette
{
    juce::Colour bg { 0xff171513 }, bar { 0xff1c1a17 }, panel { 0xff221f1c }, border { 0xff3a352f }, segEdge { 0xff4a443d },
                 cream { 0xffede6d6 }, label { 0xffcfc6b4 }, sub { 0xffa69c8e }, dim { 0xff968c7f }, off { 0xff6e665c },
                 accent { 0xffe8a33d }, onAccent { 0xff1a1612 }, knob { 0xff2c2825 }, knobEdge { 0xff57504a },
                 inBar { 0xff9a9182 }, red { 0xffd8462a }, green { 0xff86b84e }, well { 0xff12100e };
};
// one palette per plug-in: change it (for example the accent) before the panel is built
Palette& palette();

juce::Font coreFont (float height, bool bold = false);
juce::Font monoFont (float height);
void drawSpaced (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification, float height, bool bold, juce::Colour);
juce::String u8 (const char* utf8);
// a small dialog inside the plug-in window: a text field (when textField is true) and OK / Cancel
void askText (juce::Component& from, const juce::String& title, const juce::String& message, const juce::String& initial,
              const juce::String& okText, std::function<void (juce::String)> done, bool textField = true);

class CoreLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CoreLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    juce::Font getAlertWindowTitleFont() override { return coreFont (16.f, true); }
    juce::Font getAlertWindowMessageFont() override { return coreFont (14.f); }
    juce::Font getAlertWindowFont() override { return coreFont (14.f); }
    juce::Font getPopupMenuFont() override { return coreFont (14.f); }
    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&,
                                                const juce::PopupMenu::Options&) override;
    // 0.8.1: the resize handle in the bottom right corner: three short diagonal grip lines
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

// a row of buttons bound to a choice (or bool) parameter
class Segmented : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    Segmented (juce::RangedAudioParameter& p, juce::StringArray labels, juce::Array<int> values = {});
    std::function<bool()> isEnabledFn;          // greyed out when false (still clickable unless lockWhenDisabled)
    std::function<int()> visibleCountFn;        // hide the last buttons (e.g. oversampling above the rate's maximum)
    bool lockWhenDisabled = false;
    float fontSize = 12.f;
    // 0.8.3: toggles. The buttons stand for `values`; clicking the lit one sets the parameter to toggleOffValue (e.g.
    // FILTER: CLEAN / AIR, off = 0), clicking another switches straight to it. Nothing lit = the parameter is at
    // toggleOffValue. -1 = an ordinary segmented choice (one is always lit).
    int toggleOffValue = -1;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int current() const;                        // the lit button, -1 = none
    int count() const;
    void click (int button);                    // what a click on that button does (tests use it too)
private:
    void timerCallback() override { repaint(); }
    juce::RangedAudioParameter& param; juce::StringArray labels; juce::Array<int> values;
};

// 0.8.3: one button that steps through a choice parameter and shows the name of its current choice (PHASE: ANALOG,
// click > LINEAR, click > ANALOG). Lit from litFrom on (PHASE: LINEAR lit, ANALOG unlit, both easy to read).
class CycleButton : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    CycleButton (juce::RangedAudioParameter& p, juce::StringArray labels, int litFrom = 1);
    std::function<bool()> isEnabledFn;
    float fontSize = 12.f;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int current() const;
    void click();
private:
    void timerCallback() override { repaint(); }
    juce::RangedAudioParameter& param; juce::StringArray labels; int litFrom;
};

// one button with a lamp, bound to a bool parameter
class LampButton : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    LampButton (juce::RangedAudioParameter& p, juce::String text);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isOn() const { return param.getValue() > 0.5f; }
    float fontSize = 11.f;
private:
    void timerCallback() override { repaint(); }
    juce::RangedAudioParameter& param; juce::String text;
};

// a small rotary knob: name above, value below; double-click = default
class Knob : public juce::Component, private juce::Timer
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title, int diameter = 44);
    std::function<juce::String()> valueText;
    void setTooltip (const juce::String& t) { slider.setTooltip (t); }
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Point<float> dialCentre() const;
    int diameter() const { return size; }
private:
    void timerCallback() override { repaint(); }
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    juce::RangedAudioParameter* param = nullptr;
    juce::String title; int size;
};
} // namespace core396
