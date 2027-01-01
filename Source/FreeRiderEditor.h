// Free Rider v0.5 panel: the Free series look (FreeBass, Free Rider, FreeVox), with 396 Core's parts in the Free colours.
//   title (CREDITS / INFO / DIAGRAM) · ECO · the 396 logo = POWER
//   presets, A/B
//   VOCAL LEVEL −30…0 dBFS (PEAK / RMS / LUFS) with the Target screen
//   RIDE: the vocal passing by, with the riding line (rider boost / cut and the duck)
//   VOCAL / MUSIC | RIDER fader | OUTPUT (L OUT, L IN, the OUTPUT fader, R IN, R OUT; DELTA)
//   DUCK (RIDE+DUCK)          | AUTOMATION (OFF / WRITE / READ)
//   status line
// The window around it is core396::ScalableEditor (resizable).
#pragma once
#include "FreeRiderProcessor.h"

namespace frui
{
    const juce::Colour ride { 0xff3ec7a5 };      // the processed signal / riding (the Free series teal)
    const juce::Colour amber { 0xffe8a33d };     // the controls that set it
}

// the Free series knob and fader drawing, on top of the Core's look
class FreeLook : public core396::CoreLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

// VOCAL LEVEL: the vocal coming in (PEAK / RMS / LUFS, from the Core's meter frames), −30…0 dBFS, and the draggable
// Target screen; the rider's own level range above it, the lifted Target dashed
class VocalMeter : public juce::Component, public juce::SettableTooltipClient, private core396::FrameDriven
{
public:
    explicit VocalMeter (FreeRiderProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    static constexpr float kLo = -30.f, kHi = 0.f;
private:
    void onFrame (double dt) override;
    float dbToX (float db) const;
    float xToDb (float x) const;
    juce::Rectangle<float> bar() const;
    FreeRiderProcessor& proc;
    juce::ParameterAttachment attachment;
    core396::Segmented modeSeg;
    juce::uint32 lastGen = 0;
    float targetDb = -21.f, level = -200.f, hold = -200.f, grabOffset = 0.f, downTarget = -21.f;
    double holdAt = 0;
    bool dragging = false;
    static constexpr float kScreenHalf = 1.5f;
};

// RIDE: the last 4 s. The vocal in (grey) and out (teal) by level, and the riding line on a ±12 dB scale:
// the rider's boost / cut, with the duck taken off it (shaded)
class RideView : public juce::Component, private core396::FrameDriven
{
public:
    explicit RideView (FreeRiderProcessor&);
    void paint (juce::Graphics&) override;
    static constexpr double kSeconds = 4.0;
private:
    void onFrame (double) override;
    FreeRiderProcessor& proc;
    juce::uint32 lastGen = 0;
};

// The Rider Fader: range handles (left), Idle arrow (right), cap = the Rider Fader (drag = ride by hand)
class RiderFader : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RiderFader (FreeRiderProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    enum class Grab { none, min, max, idle, cap };
    juce::Rectangle<float> track() const;
    float dbToY (float db) const;
    float yToDb (float y) const;
    FreeRiderProcessor& proc;
    juce::ParameterAttachment minAtt, maxAtt, idleAtt, riderAtt;
    float minDb = -6, maxDb = 6, idleDb = 0;
    Grab grab = Grab::none;
};

// OUTPUT: the 396 Core's IN / OUT meters standing up, in the Core's order L OUT · L IN · [OUTPUT fader] · R IN · R OUT,
// PEAK / RMS / LUFS (the Core's meter mode), the Core's readouts (IN, OUT, OUT−IN with the MATCH lamp)
class OutputSection : public juce::Component, private core396::FrameDriven
{
public:
    explicit OutputSection (FreeRiderProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr float kLow = -48.f, kHigh = 6.f;
private:
    void onFrame (double dt) override;
    int mode() const;
    float toY (float db) const;
    FreeRiderProcessor& proc;
    juce::Slider fader;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> faderAtt;
    core396::Segmented modeSeg;
    core396::DeltaButton delta;
    juce::uint32 lastGen = 0;
    float pk[2][2] {}, hold[2][2] {}, rms[2][2] {}, lufs[2] {};   // [in / out][channel], dB
    double holdAt[2][2] {};
    int channels = 2;
    juce::Rectangle<int> bars[4], scaleArea, readArea;             // L OUT, L IN, R IN, R OUT
};

class Led : public juce::Component
{
public:
    void set (float brightness, juce::Colour c) { if (std::abs (b - brightness) > 0.004f || c != col) { b = brightness; col = c; repaint(); } }
    void paint (juce::Graphics&) override;
private:
    float b = 0; juce::Colour col;
};

class FreeRiderEditor : public juce::Component, private juce::Timer
{
public:
    static constexpr int kWidth = 820, kHeight = 700;
    explicit FreeRiderEditor (FreeRiderProcessor&);
    ~FreeRiderEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;

    FreeRiderProcessor& proc;
    FreeLook look;
    juce::TooltipWindow tips { this, 600 };
    core396::CreditsHotspot titleHotspot;
    core396::PresetBar presetBar;
    core396::EcoButton ecoButton;
    core396::PowerLogo power;
    VocalMeter meter;
    RideView rideView;
    RiderFader fader;
    OutputSection output;
    core396::Knob vsens, msens, depth, thresh;
    core396::Segmented attack, mode;
    core396::LampButton comb;
    Led rideLed, musicLed;
    juce::Rectangle<int> secVoc, secRider, secOut, secDuck, secAuto, duckBar, status;
};
