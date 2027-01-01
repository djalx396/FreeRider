// Meters: the 396 level and gain-reduction meters (the same in every plug-in).
//   LevelMeters  the footer meter. Rows from the top: L GR, L OUT, L IN, R IN, R OUT, R GR (each input right next
//                to its output, the GR rows on the outside; no GR rows when the plug-in reduces no gain).
//                PEAK / RMS / LUFS bars, or GR: a scrolling 4 s history of input, output and gain reduction.
//                Readouts: IN, OUT, OUT-IN (MATCH lamp within 0.5 dB), GR now and GR max (click to reset).
//                0.8.0: GON, a goniometer of the output (L/R as a picture, mono straight up) with correlation and
//                balance; OSC, the last 5 s of the waveform (input grey, output on top), L above R. Both zoom
//                together: AMP AUTO fits the picture to the signal, x1 ... x32 by hand (scroll over the picture
//                or click AMP); double-click = AUTO.
//   GrNeedle     a needle gain-reduction meter for a plug-in's own panel. Every plug-in uses this one, so the
//                calibration and ballistics are the same everywhere; each plug-in draws its own face.
// Both play back the processor's 2 ms meter frames on every display refresh (MeterPlayer).
#pragma once

namespace core396
{
// calls onFrame() on every display refresh (and from a 60 Hz timer when the display doesn't tick)
class FrameDriven : private juce::Timer
{
public:
    explicit FrameDriven (juce::Component& self);
    ~FrameDriven() override { stopTimer(); }
protected:
    virtual void onFrame (double dt) = 0;
private:
    void tick (bool fromDisplay);
    void timerCallback() override { tick (false); }
    juce::VBlankAttachment vblank;
    double last = 0, lastDisplay = 0;
};

class LevelMeters : public juce::Component, private FrameDriven
{
public:
    explicit LevelMeters (CoreProcessor&);
    // 0.8.0: a second meter with its own mode (The Core's MASTER METER): modeParam = a choice parameter with the same
    // values 0..5 (PEAK RMS LUFS GR GON OSC); modeButtons false = the plug-in draws its own mode buttons
    LevelMeters (CoreProcessor&, juce::RangedAudioParameter& modeParam, bool modeButtons);
    ~LevelMeters() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static constexpr float kLow = -48.f, kHigh = 6.f;
    enum Mode { peak = 0, rmsMode = 1, lufsMode = 2, grMode = 3, gon = 4, osc = 5 };
    static constexpr double kOscSeconds = 5.0;
    // what the GON shows now (tests)
    // FreeBass edition: the GON's bars and readouts under the picture instead of beside it (a tall, narrow place)
    void setStackedLayout (bool on) { stackedLayout = on; resized(); }
    float correlation() const { return corr; }
    float balanceDb() const { return bal; }
    float widthDb() const { return width; }
private:
    void onFrame (double dt) override;
    int mode() const;
    float toX (float db, juce::Rectangle<int> bar) const;
    void paintBars (juce::Graphics&, int mode);
    void paintHistory (juce::Graphics&);
    void updateGon (double dt);
    void paintGon (juce::Graphics&);
    void paintOsc (juce::Graphics&);
    CoreProcessor& proc;
    juce::RangedAudioParameter& modeParam;
    bool showModes = true, viewingGon = false, stackedLayout = false;
    void setViewingGon (bool);
    Segmented modeSeg;
    juce::uint32 lastGen = 0;
    float pk[2][2] {}, hold[2][2] {}, rms[2][2] {}, lufs[2] {};     // [in / out][channel], dB
    double holdAt[2][2] {};
    float gr[2] {}, grHold[2] {}, grMax = 0.f;                       // total gain reduction per channel, dB
    double grHoldAt[2] {};
    float readout[2] { -200.f, -200.f };
    juce::Rectangle<int> barArea, readArea, grReadArea;
    // GON / OSC
    juce::Rectangle<int> scopeArea, gonSquare, gonSide, ampArea;
    std::vector<float> scopeL, scopeR;
    juce::Image phosphor;
    float corr = 1.f, bal = 0.f, width = -200.f, wheelAcc = 0.f;
    float gonAuto = 1.f, oscAuto = 1.f;          // the AUTO zoom of each picture
    float zoomFor (int mode) const;
    bool gonHasSignal = false;
};

// FreeBass edition (for upstream): the LEVEL meter standing up, for a plug-in's own panel (Config::meterInFooter
// false). The same data, modes and readouts as LevelMeters (Options can leave out GR and OSC): mode buttons on top
// (one row when four or fewer, else two); PEAK / RMS / LUFS as
// vertical bars, columns from the left L GR, L OUT, L IN, R IN, R OUT, R GR (GR hangs down from 0 dB); GR as the
// gain-reduction columns with hold; GON and OSC as LevelMeters' pictures in the same place. Readouts underneath:
// IN, OUT, OUT-IN (MATCH within 0.5 dB), GR now and max (click to reset). Width 180 or more.
class VerticalLevelMeters : public juce::Component, private FrameDriven
{
public:
    struct Options { bool gr, osc; int colMax; };
    explicit VerticalLevelMeters (CoreProcessor& p) : VerticalLevelMeters (p, true, true, 22) {}
    // gr / osc false: leave out the GR columns and mode / the OSC mode; colMax: the widest a level column gets
    VerticalLevelMeters (CoreProcessor&, bool gr, bool osc, int colMax);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr float kLow = -48.f, kHigh = 6.f;
private:
    void onFrame (double dt) override;
    int mode() const;
    float toY (float db, juce::Rectangle<int> col) const;
    CoreProcessor& proc;
    Options opt;
    juce::RangedAudioParameter& modeParam;
    Segmented modeTop, modeBottom;         // modeBottom hidden when everything fits one row
    LevelMeters scope;                     // GON / OSC (and their readouts), shown only in those modes
    bool oneRow = false;
    bool hasGr() const;
    juce::uint32 lastGen = 0;
    float pk[2][2] {}, hold[2][2] {}, rms[2][2] {}, lufs[2] {};
    double holdAt[2][2] {};
    float gr[2] {}, grHold[2] {}, grMax = 0.f;
    double grHoldAt[2] {};
    float readout[2] { -200.f, -200.f };
    juce::Rectangle<int> barArea, readArea, grReadArea;
};

class GrNeedle : public juce::Component, private FrameDriven
{
public:
    struct Face
    {
        juce::Colour plate { 0xfff0e6cf }, ink { 0xff2a2420 }, needle { 0xffb23a1e }, rim { 0xff0f0d0b }, cap { 0xff1a1612 };
        juce::String label { "GAIN REDUCTION" }, unit { "dB" };
        float maxDb = 20.f;
        bool zeroOnRight = true;                  // the needle rests on the right and swings left with reduction
        std::vector<float> ticks { 0.f, 1.f, 2.f, 4.f, 6.f, 10.f, 20.f };   // with numbers
        std::vector<float> minorTicks { 3.f, 5.f, 8.f, 15.f };            // marks only
        float curve = 0.6f;                       // scale position = (dB / max) ^ curve: below 1 spreads the first few dB
        float sweepDeg = 110.f;                   // the whole scale, degrees
    };
    enum class Ballistics { Needle, VU };       // Needle: fast with a knock on the peg (S Bus Comp); VU: 300 ms
    // stage -1 = all stages added up; channel -1 = the deeper of L and R
    GrNeedle (CoreProcessor&, int stage = -1, int channel = -1, Ballistics = Ballistics::Needle);
    void setFace (const Face& f) { face = f; faceImage = {}; repaint(); }
    const Face& getFace() const { return face; }
    float position() const { return x; }       // dB the needle shows now (tests)
    void paint (juce::Graphics&) override;
    void resized() override { faceImage = {}; }
    // the spring, exposed for the tests: advance the needle towards `target` dB for `seconds`
    void step (float target, double seconds);
private:
    void onFrame (double dt) override;
    float angleFor (float db) const;
    juce::Point<float> pivot() const;
    float radius() const;
    CoreProcessor& proc;
    int stage, channel;
    Ballistics ballistics;
    Face face;
    juce::Image faceImage;
    float x = 0.f, v = 0.f;
    juce::uint32 lastGen = 0;
};
} // namespace core396
