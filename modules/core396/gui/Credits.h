// The plug-in's credits: click the plug-in's name or version and a panel opens over the editor with three tabs.
//   CREDITS  who made it (Config::about), what it is built on (396 Core, Airwindows Hypersonic, JUCE) and the licences
//   INFO     this instance: plug-in and format, build, host, system, session rate, latency, oversampling, AHEAD,
//            the Ecosystem, the presets folder; COPY puts it on the clipboard (for bug reports)
//   DIAGRAM  the block diagram: the Core's stages around the plug-in's own (Config::diagram), lit by the live settings
// Esc, the x or a click outside the card closes it. It never changes a setting.
//
// The name and version: core396::PluginTitle draws them in the Core style. A plug-in that draws its own name (on a
// faceplate) puts a core396::CreditsHotspot over it instead. Both open the panel; give them the plug-in's PowerLogo
// (linkLogo) so the panel shows the logo in the plug-in's own style.
#pragma once

namespace core396
{
class CreditsPanel : public juce::Component, private juce::ComponentListener, private juce::Timer
{
public:
    enum Tab { credits = 0, info = 1, diagram = 2 };
    static constexpr int numTabs = 3;
    // opens the panel over the plug-in's editor (or brings the open one to the front); returns it
    static CreditsPanel* show (juce::Component& editor, CoreProcessor&, const PowerLogo::Style& = PowerLogo::Style::core(), int tab = credits);
    static CreditsPanel* find (juce::Component& editor);

    void setTab (int);
    int tab() const { return current; }
    void close();
    juce::String text (int tab) const;      // a tab as plain text (COPY, tests)
    juce::Rectangle<int> card() const { return cardArea; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    ~CreditsPanel() override;

private:
    CreditsPanel (juce::Component& editor, CoreProcessor&, const PowerLogo::Style&);
    struct Row { enum Kind { heading, pair, paragraph, licence, link } kind; juce::String a, b; };
    std::vector<Row> rows (int tab) const;
    class Content;
    void componentBeingDeleted (juce::Component&) override;
    void componentMovedOrResized (juce::Component&, bool, bool) override { resized(); }
    void timerCallback() override;

    juce::Component& editor;
    CoreProcessor& proc;
    PowerLogo::Style logoStyle;
    int current = credits;
    juce::Rectangle<int> cardArea, closeArea, tabArea[numTabs], copyArea;
    void paintDiagram (juce::Graphics&, juce::Rectangle<float>) const;
    std::unique_ptr<Content> content;
    juce::Viewport view;
    juce::String copiedNote;
    int hot = -1;                            // the control under the mouse
    bool closing = false;
};

// the plug-in's name and version in the Core style; click = the credits panel
class PluginTitle : public juce::Component, public juce::SettableTooltipClient
{
public:
    // name: empty = Config::pluginName in capitals. version line: "v" + the version + versionSuffix
    explicit PluginTitle (CoreProcessor&, juce::String name = {}, juce::String versionSuffix = {});
    void linkLogo (PowerLogo& l) { logo = &l; }
    float nameHeight = 22.f, versionHeight = 10.5f;
    juce::Colour nameColour, versionColour;          // transparent = the palette's
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    juce::String name() const { return title; }
    juce::String versionLine() const;
private:
    CoreProcessor& proc;
    juce::String title, suffix;
    juce::Component::SafePointer<PowerLogo> logo;
    bool hover = false;
};

// an invisible spot over a name or version the plug-in draws itself; click = the credits panel
class CreditsHotspot : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CreditsHotspot (CoreProcessor&);
    void linkLogo (PowerLogo& l) { logo = &l; }
    void mouseUp (const juce::MouseEvent&) override;
private:
    CoreProcessor& proc;
    juce::Component::SafePointer<PowerLogo> logo;
};

// opens the credits panel over the editor that holds `from`
void showCredits (juce::Component& from, CoreProcessor&, PowerLogo* logo = nullptr, int tab = CreditsPanel::credits);
} // namespace core396
