// PowerLogo: the 396 logo as the plug-in's POWER switch. Click = on / off (the Core's POWER parameter, with the
// usual 10 ms fade). Lit = on.
//
// Every plug-in dresses it to match its own panel with a Style: start from a preset and change what you like,
//     core396::PowerLogo logo { processor, core396::PowerLogo::Style::lamp() };
//     auto st = core396::PowerLogo::Style::led (juce::Colours::orange); st.body = Body::circle; logo.setStyle (st);
// Presets: core() (the Core's dark glass, numerals lit in the accent, follows palette()), lamp() (a lit push-button
// lens, as on 33610), led (colour) (seven-segment LED numerals behind black glass), enamel() (cream plate, the
// numerals backlit red), ink (on, off) (the numerals alone, no body).
// The numerals are drawn, not typed, so the logo looks the same on every computer (or `glyphs = font` with `font`).
#pragma once

namespace core396
{
class PowerLogo : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Style
    {
        enum class Body { none, rounded, circle, pill };
        enum class Glyphs { drawn, sevenSegment, font };

        juce::String name;                 // for menus and the docs
        Body body = Body::rounded;
        float corner = 7.f;                // rounded: corner radius, px
        float rim = 5.f;                   // bezel width around the face, px (0 = no bezel)
        juce::Colour bezel, bezelEdge;     // the frame
        juce::Colour faceOff, faceOn;      // the face
        juce::Colour faceOnCentre;         // lit centre of the face (radial towards faceOn); transparent = flat
        juce::Colour faceOnMid;            // optional middle of that gradient; transparent = none
        juce::Colour faceOffCentre;        // centre of the unlit face (radial towards faceOff); transparent = flat
        juce::Colour faceEdgeOff, faceEdgeOn;
        juce::Colour halo;                 // light spilling round the face when on; transparent = none
        Glyphs glyphs = Glyphs::drawn;
        juce::Colour inkOff, inkOn;        // the numerals
        juce::Colour inkGlow;              // glow round the lit numerals; transparent = none
        float glowRadius = 7.f;            // px
        float textHeight = 0.52f;          // numeral height, of the face height
        float weight = 0.15f;              // stroke of the drawn / segment numerals, of their height
        float tracking = 0.16f;            // space between numerals, of their height
        juce::String font;                 // glyphs = font: typeface (empty = the Core font, bold)
        bool followPalette = false;        // take the colours from palette() at paint time (core())
        juce::String caption;              // a small word beside it, e.g. "POWER" (empty = none), right of the body
        juce::Colour captionColour;

        static Style core();
        static Style lamp();
        static Style led (juce::Colour colour = juce::Colour (0xffff3b2a));
        static Style enamel();
        static Style ink (juce::Colour on, juce::Colour off);
        static std::vector<Style> presets();   // core, lamp, led red, led green, led amber, enamel, ink
    };

    explicit PowerLogo (CoreProcessor&, Style = Style::core());
    ~PowerLogo() override;
    void setStyle (const Style&);
    const Style& style() const { return st; }
    bool isOn() const;

    // a right-click: what the plug-in wants (the test plug-in picks a style there); nothing when empty
    std::function<void()> onRightClick;

    // draws the logo anywhere (previews, the credits panel)
    static void paintLogo (juce::Graphics&, juce::Rectangle<float>, const Style&, bool on, bool pressed = false, bool hover = false);
    // the numerals as one path (unit height, left at 0), for a plug-in that wants to engrave the logo itself
    static juce::Path numerals (Style::Glyphs = Style::Glyphs::drawn, float weight = 0.15f, float tracking = 0.16f);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    CoreProcessor& proc;
    juce::RangedAudioParameter& param;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    Style st;
    bool pressed = false, hover = false;
};
} // namespace core396
