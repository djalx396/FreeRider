// CoreFooter: the bottom strip of every 396 plug-in.
//   INPUT  [P-P]  OUTPUT   MIX  (AHEAD) |  LEVEL meters (each input right next to its output)  |  FILTER  PHASE
//                                                                                     |  OVERSAMPLE (ECO)  RENDER   |  DELTA
// 0.8.0: the render mode (AUTO / ALWAYS / NEVER) is gone; while The Core's ECO OS overrides this plug-in, OVERSAMPLE
// and RENDER show "THE CORE" and what runs, over this plug-in's own settings (still there, still editable).
// The plug-in only places it: footer.setBounds (x, y, width, CoreFooter::kHeight). Width 1000 or more.
// 0.8.3 (from FreeBass's edition): with Config::footerStacked the strip is two rows (left half over right half):
// height kStackedHeight, width 530 or more. With Config::meterInFooter false the LEVEL meter is left out (one row:
// 670 px with INPUT / OUTPUT, 490 px with ioInFooter false). CoreFooter::heightFor (config) gives the height either way.
// 0.8.3: FILTER CLEAN / AIR, PHASE and 2X / 4X / 8X are toggles; the FILTER / PHASE / REAL-TIME | ECO | RENDER
// section is 292 px wide (was 392).
#pragma once

namespace core396
{
class DeltaButton : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit DeltaButton (CoreProcessor&);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    void timerCallback() override { repaint(); }
    CoreProcessor& proc;
};

class CoreFooter : public juce::Component, private juce::Timer
{
public:
    explicit CoreFooter (CoreProcessor&);
    static constexpr int kHeight = 120;
    static constexpr int kFilterWidth = 292;                     // 0.8.3: FILTER / PHASE / REAL-TIME | ECO | RENDER
    static constexpr int kStackedHeight = 2 * kHeight;          // FreeBass edition: Config::footerStacked
    static int heightFor (const Config& c) { return c.footerStacked && c.meterInFooter ? kStackedHeight : kHeight; }
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { repaint(); }
    juce::String statusText (bool& warn) const;
    CoreProcessor& proc;
    Knob inKnob, outKnob, mixKnob;
    LampButton pp;
    LevelMeters meters;
    Segmented filterSeg;                  // 0.8.3: CLEAN / AIR toggles (nothing lit = FILTER off)
    CycleButton phaseSeg;                 // 0.8.3: one button, ANALOG <> LINEAR
    OsSelector osSeg, renderSeg;          // 0.8.1: REAL-TIME | ECO | RENDER
    EcoToggle ecoToggle;
    DeltaButton deltaBtn;
    std::unique_ptr<AheadKnob> ahead;          // plug-ins with AHEAD and Config::aheadInFooter
    juce::Rectangle<int> secIO, secMeter, secFilter, secDelta, statusArea;
    bool stacked = false;
};
} // namespace core396
