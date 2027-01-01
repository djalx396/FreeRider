// PresetBar: the preset strip for the top bar of every 396 plug-in.
//   [<] [ preset name *  v ] [>]  [SAVE]   [A][B] [A>B]
// The name opens the menu: Init, factory presets, user presets, Save, Save As, Rename, Delete, Open Presets Folder.
// A star after the name = the settings differ from the loaded preset.
#pragma once

namespace core396
{
class PresetBar : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit PresetBar (CoreProcessor&);
    ~PresetBar() override;
    static constexpr int kPreferredWidth = 470, kHeight = 30;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = {}; repaint(); }

private:
    void timerCallback() override { repaint(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    void showMenu();
    void saveClicked();
    void saveAsFlow (const juce::String& initial);
    void askName (const juce::String& title, const juce::String& initial, const juce::String& okText, std::function<void (juce::String)> done);
    void confirm (const juce::String& title, const juce::String& message, const juce::String& okText, std::function<void()> done);
    void showDialog (std::unique_ptr<juce::AlertWindow>, std::function<void (int, juce::AlertWindow&)> done);
    void flash (const juce::String& text);

    CoreProcessor& proc;
    PresetManager& pm;
    juce::Rectangle<int> prevR, nameR, nextR, saveR, aR, bR, copyR, hover;
    std::unique_ptr<juce::AlertWindow> dialog;
    juce::String flashText;
    juce::uint32 flashUntil = 0;
};
} // namespace core396
