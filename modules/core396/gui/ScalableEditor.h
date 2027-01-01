// 0.8.1: the window of every 396 plug-in can be resized with the handle in its bottom right corner (like S Bus Comp).
// The plug-in's panel is laid out once at its design size (the size it gives itself with setSize()) and drawn scaled,
// keeping its proportions, from 60 % to 200 %. The size goes into the session (state property "uiScale", only when
// not 100 %) and comes back the next time the window opens. Overlays (credits, dialogs inside the panel) scale with it.
//
//   juce::AudioProcessorEditor* MyProcessor::createEditor()
//   {
//       return new core396::ScalableEditor (*this, std::make_unique<MyPanel> (*this));   // MyPanel : juce::Component
//   }
#pragma once

namespace core396
{
class ScalableEditor : public juce::AudioProcessorEditor
{
public:
    ScalableEditor (CoreProcessor&, std::unique_ptr<juce::Component> panel);
    ~ScalableEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    juce::Component& panel() { return *content; }
    template <typename T> T* panelAs() { return dynamic_cast<T*> (content.get()); }
    double scale() const { return (double) getWidth() / (double) baseW; }
    void setScale (double s);                    // 0.6 .. 2.0
    static constexpr double kMinScale = 0.6, kMaxScale = 2.0;
    static constexpr const char* kPanelProperty = "core396Panel";

private:
    CoreProcessor& proc;
    CoreLookAndFeel look;                        // draws the corner handle in the 396 style
    std::unique_ptr<juce::Component> content;
    int baseW = 0, baseH = 0;
    bool ready = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScalableEditor)
};
} // namespace core396
