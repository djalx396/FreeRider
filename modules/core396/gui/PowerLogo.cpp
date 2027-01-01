namespace core396
{
// ------------------------------------------------------------------------------------------ the numerals
namespace
{
    constexpr float kDigitW = 0.58f;

    // a digit 9 as centre lines (unit height, 0..kDigitW wide); 6 is the same turned half round
    juce::Path nineCentre (float m)
    {
        juce::Path p;
        const float pi = juce::MathConstants<float>::pi;
        const float bowlBottom = 0.58f, cx = kDigitW * 0.5f;
        const float cy = (m + bowlBottom) * 0.5f, ry = (bowlBottom - m) * 0.5f, rx = cx - m;
        p.addEllipse (cx - rx, cy - ry, 2.f * rx, 2.f * ry);
        p.startNewSubPath (kDigitW - m, cy);
        p.lineTo (kDigitW - m, 0.64f);
        p.addCentredArc (cx, 0.64f, rx, 1.f - m - 0.64f, 0.f, pi * 0.5f, pi + 0.78f, false);
        return p;
    }

    juce::Path threeCentre (float m)
    {
        juce::Path p;
        const float pi = juce::MathConstants<float>::pi;
        const float cx = kDigitW * 0.5f, join = 0.47f;
        const float ct = (m + join) * 0.5f, rty = (join - m) * 0.5f, rtx = cx - m - 0.025f;
        p.addCentredArc (cx, ct, rtx, rty, 0.f, -1.22f, pi, true);
        p.lineTo (cx - 0.09f, join);
        const float cb = (join + 1.f - m) * 0.5f, rby = (1.f - m - join) * 0.5f, rbx = cx - m;
        p.addCentredArc (cx, cb, rbx, rby, 0.f, 0.f, pi + 1.2f, true);
        return p;
    }

    // seven-segment digits: a b c d e f g
    void addSegment (juce::Path& p, bool horizontal, float x0, float y0, float len, float t)
    {
        const float h = t * 0.5f;
        if (horizontal)
        {
            p.startNewSubPath (x0, y0);
            p.lineTo (x0 + h, y0 - h); p.lineTo (x0 + len - h, y0 - h); p.lineTo (x0 + len, y0);
            p.lineTo (x0 + len - h, y0 + h); p.lineTo (x0 + h, y0 + h);
        }
        else
        {
            p.startNewSubPath (x0, y0);
            p.lineTo (x0 + h, y0 + h); p.lineTo (x0 + h, y0 + len - h); p.lineTo (x0, y0 + len);
            p.lineTo (x0 - h, y0 + len - h); p.lineTo (x0 - h, y0 + h);
        }
        p.closeSubPath();
    }

    juce::Path segmentDigit (const char* segs, float t)
    {
        juce::Path p;
        const float g = t * 0.28f, x0 = t * 0.5f, x1 = kDigitW - t * 0.5f, yt = t * 0.5f, ym = 0.5f, yb = 1.f - t * 0.5f;
        const float hl = x1 - x0 - 2.f * g, vl = ym - yt - 2.f * g;
        for (const char* c = segs; *c != 0; ++c)
            switch (*c)
            {
                case 'a': addSegment (p, true,  x0 + g, yt, hl, t); break;
                case 'g': addSegment (p, true,  x0 + g, ym, hl, t); break;
                case 'd': addSegment (p, true,  x0 + g, yb, hl, t); break;
                case 'f': addSegment (p, false, x0, yt + g, vl, t); break;
                case 'b': addSegment (p, false, x1, yt + g, vl, t); break;
                case 'e': addSegment (p, false, x0, ym + g, vl, t); break;
                case 'c': addSegment (p, false, x1, ym + g, vl, t); break;
                default: break;
            }
        return p;
    }

    // the numerals 396 (or the unlit "888" ghost of the segment display), filled, unit height, left at 0
    juce::Path buildNumerals (PowerLogo::Style::Glyphs gl, float weight, float tracking, bool ghost)
    {
        juce::Path out;
        const float adv = kDigitW + tracking;
        if (gl == PowerLogo::Style::Glyphs::sevenSegment)
        {
            const char* digits[3] = { "abcdg", "abcdfg", "acdefg" };      // 3 9 6
            for (int i = 0; i < 3; ++i)
                out.addPath (segmentDigit (ghost ? "abcdefg" : digits[i], weight), juce::AffineTransform::translation (adv * (float) i, 0.f));
            // the usual LED lean
            out.applyTransform (juce::AffineTransform::shear (-0.07f, 0.f).translated (0.07f, 0.f));
            return out;
        }
        const float m = weight * 0.5f;
        juce::PathStrokeType stroke (weight, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        const auto nine = nineCentre (m);
        auto six = nine;                                   // the 6 is the 9 turned half round about its own centre
        six.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi, kDigitW * 0.5f, 0.5f));
        const juce::Path centres[3] = { threeCentre (m), nine, six };
        for (int i = 0; i < 3; ++i)
        {
            juce::Path filled;
            stroke.createStrokedPath (filled, centres[i]);
            out.addPath (filled, juce::AffineTransform::translation (adv * (float) i, 0.f));
        }
        return out;
    }

    PowerLogo::Style resolved (const PowerLogo::Style& s)
    {
        if (! s.followPalette) return s;
        const auto& P = palette();
        auto r = s;
        r.bezel = P.knob; r.bezelEdge = P.knobEdge;
        r.faceOff = P.well; r.faceOn = P.well;
        r.faceEdgeOff = P.segEdge; r.faceEdgeOn = P.accent.withAlpha (0.85f);
        r.halo = P.accent.withAlpha (0.16f);
        r.inkOff = P.off; r.inkOn = P.accent; r.inkGlow = P.accent.withAlpha (0.7f);
        r.captionColour = P.sub;
        return r;
    }

    juce::Path bodyPath (PowerLogo::Style::Body b, juce::Rectangle<float> r, float corner)
    {
        juce::Path p;
        switch (b)
        {
            case PowerLogo::Style::Body::rounded: p.addRoundedRectangle (r, juce::jmin (corner, r.getHeight() * 0.5f)); break;
            case PowerLogo::Style::Body::pill:    p.addRoundedRectangle (r, r.getHeight() * 0.5f); break;
            case PowerLogo::Style::Body::circle:  p.addEllipse (r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()))); break;
            case PowerLogo::Style::Body::none:    break;
        }
        return p;
    }
}

juce::Path PowerLogo::numerals (Style::Glyphs g, float weight, float tracking)
{
    return buildNumerals (g == Style::Glyphs::font ? Style::Glyphs::drawn : g, weight, tracking, false);
}

// ------------------------------------------------------------------------------------------ presets
PowerLogo::Style PowerLogo::Style::core()
{
    Style s;
    s.name = "Core"; s.followPalette = true;
    s.body = Body::rounded; s.corner = 7.f; s.rim = 4.f;
    s.textHeight = 0.5f; s.weight = 0.15f; s.glowRadius = 8.f;
    return resolved (s);       // so a copy shows the right colours even before painting
}

PowerLogo::Style PowerLogo::Style::lamp()
{
    // the lit push-button lens of 33610 v0.5.1
    Style s;
    s.name = "Lamp";
    s.body = Body::rounded; s.corner = 7.f; s.rim = 6.f;
    s.bezel = juce::Colour (0xff0c0e10); s.bezelEdge = juce::Colour (0xff5a646d);
    s.faceOn = juce::Colour (0xffe8250f); s.faceOnCentre = juce::Colour (0xfffff0c8); s.faceOnMid = juce::Colour (0xffff7a3a);
    s.faceOff = juce::Colour (0xff22100d); s.faceOffCentre = juce::Colour (0xff4a1a14);
    s.faceEdgeOn = juce::Colour (0xffb01a0c); s.faceEdgeOff = juce::Colour (0xff120807);
    s.halo = juce::Colour (0x55ff2a14);
    s.inkOn = juce::Colour (0xff7a0b04); s.inkOff = juce::Colour (0xff6e2a22); s.inkGlow = juce::Colours::transparentBlack;
    s.textHeight = 0.46f; s.weight = 0.16f;
    return s;
}

PowerLogo::Style PowerLogo::Style::led (juce::Colour c)
{
    Style s;
    s.name = "LED";
    s.body = Body::rounded; s.corner = 4.f; s.rim = 3.f;
    s.bezel = juce::Colour (0xff1b1b1c); s.bezelEdge = juce::Colour (0xff3c3c3e);
    s.faceOn = s.faceOff = juce::Colour (0xff060606);
    s.faceEdgeOn = s.faceEdgeOff = juce::Colour (0xff000000);
    s.glyphs = Glyphs::sevenSegment;
    s.inkOn = c; s.inkOff = c.withMultipliedBrightness (0.26f).withMultipliedSaturation (0.7f);
    s.inkGlow = c.withAlpha (0.75f); s.glowRadius = 6.f;
    s.textHeight = 0.56f; s.weight = 0.13f; s.tracking = 0.2f;
    return s;
}

PowerLogo::Style PowerLogo::Style::enamel()
{
    Style s;
    s.name = "Enamel";
    s.body = Body::rounded; s.corner = 6.f; s.rim = 3.f;
    s.bezel = juce::Colour (0xffb6aa8f); s.bezelEdge = juce::Colour (0xff7a705c);
    s.faceOn = s.faceOff = juce::Colour (0xffeae1cc);
    s.faceEdgeOn = s.faceEdgeOff = juce::Colour (0xff9a8f78);
    s.inkOff = juce::Colour (0xff3a342f); s.inkOn = juce::Colour (0xffc8261a); s.inkGlow = juce::Colour (0xaaff3a22);
    s.glowRadius = 6.f; s.textHeight = 0.5f; s.weight = 0.12f;
    return s;
}

PowerLogo::Style PowerLogo::Style::ink (juce::Colour on, juce::Colour off)
{
    Style s;
    s.name = "Ink";
    s.body = Body::none; s.rim = 0.f;
    s.inkOn = on; s.inkOff = off; s.inkGlow = on.withAlpha (0.55f); s.glowRadius = 6.f;
    s.textHeight = 0.8f; s.weight = 0.15f;
    return s;
}

std::vector<PowerLogo::Style> PowerLogo::Style::presets()
{
    auto red = led(), green = led (juce::Colour (0xff4dff6a)), amber = led (juce::Colour (0xffffb12e));
    red.name = "LED red"; green.name = "LED green"; amber.name = "LED amber";
    auto in = ink (palette().accent, palette().off);
    return { core(), lamp(), red, green, amber, enamel(), in };
}

// ------------------------------------------------------------------------------------------ drawing
void PowerLogo::paintLogo (juce::Graphics& g, juce::Rectangle<float> area, const Style& style, bool on, bool pressed, bool hover)
{
    const auto s = resolved (style);
    auto r = area.reduced (1.f);
    if (s.caption.isNotEmpty())
    {
        const float ch = juce::jmax (9.f, r.getHeight() * 0.28f);
        const auto f = coreFont (ch, true).withExtraKerningFactor (0.1f);
        const float cw = juce::GlyphArrangement::getStringWidth (f, s.caption) + ch * 0.8f;
        auto cap = r.removeFromRight (cw);
        g.setColour (s.captionColour.isTransparent() ? palette().sub : s.captionColour);
        g.setFont (f);
        g.drawText (s.caption, cap, juce::Justification::centredRight, false);
    }
    if (s.body == Style::Body::circle) r = r.withSizeKeepingCentre (juce::jmin (r.getWidth(), r.getHeight()), juce::jmin (r.getWidth(), r.getHeight()));

    auto face = r;
    if (s.body != Style::Body::none)
    {
        const auto outer = bodyPath (s.body, r, s.corner);
        if (s.rim > 0.f)
        {
            g.setGradientFill (juce::ColourGradient (s.bezel.brighter (0.10f), r.getCentreX(), r.getY(),
                                                     s.bezel.darker (0.25f), r.getCentreX(), r.getBottom(), false));
            g.fillPath (outer);
            g.setColour (s.bezelEdge);
            g.strokePath (outer, juce::PathStrokeType (1.1f));
            face = r.reduced (s.rim);
        }
        const auto facePath = bodyPath (s.body, face, juce::jmax (1.f, s.corner - s.rim * 0.5f));
        if (on && ! s.halo.isTransparent())
            juce::DropShadow (s.halo, juce::roundToInt (s.rim * 1.6f + 6.f), {}).drawForPath (g, facePath);
        const auto c = face.getCentre();
        const float rad = juce::jmax (face.getWidth(), face.getHeight()) * 0.62f;
        if (on)
        {
            if (! s.faceOnCentre.isTransparent())
            {
                juce::ColourGradient lit (s.faceOnCentre, c.x, c.y, s.faceOn, c.x + rad, c.y, true);
                if (! s.faceOnMid.isTransparent()) lit.addColour (0.55, s.faceOnMid);
                g.setGradientFill (lit);
            }
            else g.setColour (s.faceOn);
        }
        else
        {
            if (! s.faceOffCentre.isTransparent())
                g.setGradientFill (juce::ColourGradient (s.faceOffCentre, c.x, c.y, s.faceOff, c.x + rad, c.y, true));
            else
                g.setGradientFill (juce::ColourGradient (s.faceOff.brighter (hover ? 0.10f : 0.04f), c.x, face.getY(),
                                                         s.faceOff.darker (0.1f), c.x, face.getBottom(), false));
        }
        g.fillPath (facePath);
        if (pressed) { g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillPath (facePath); }
        g.setColour (on ? s.faceEdgeOn : s.faceEdgeOff);
        g.strokePath (facePath, juce::PathStrokeType (1.3f));
    }

    // the numerals
    const float press = pressed ? 0.8f : 0.f;
    auto inkArea = face.reduced (face.getHeight() * 0.06f, 0.f);
    if (s.glyphs == Style::Glyphs::font)
    {
        const float h = face.getHeight() * s.textHeight;
        const auto f = (s.font.isEmpty() ? coreFont (h / 0.72f, true) : juce::Font (juce::FontOptions (s.font, h / 0.72f, juce::Font::bold)))
                           .withExtraKerningFactor (s.tracking * 0.5f);
        if (on && ! s.inkGlow.isTransparent())
        {
            juce::GlyphArrangement ga; ga.addLineOfText (f, "396", 0, 0);
            juce::Path p; ga.createPath (p);
            const auto pb = p.getBounds();
            p.applyTransform (juce::AffineTransform::translation (inkArea.getCentreX() - pb.getCentreX(), inkArea.getCentreY() - pb.getCentreY() + press));
            juce::DropShadow (s.inkGlow, juce::roundToInt (s.glowRadius), {}).drawForPath (g, p);
        }
        g.setColour (on ? s.inkOn : s.inkOff);
        g.setFont (f);
        g.drawText ("396", inkArea.translated (0.f, press), juce::Justification::centred, false);
        return;
    }
    auto place = [&] (juce::Path p)
    {
        const auto pb = p.getBounds();
        float sc = face.getHeight() * s.textHeight;
        if (pb.getWidth() * sc > inkArea.getWidth() * 0.9f) sc = inkArea.getWidth() * 0.9f / pb.getWidth();
        p.applyTransform (juce::AffineTransform::scale (sc)
                              .translated (inkArea.getCentreX() - pb.getCentreX() * sc, inkArea.getCentreY() - pb.getCentreY() * sc + press));
        return p;
    };
    const auto lit = place (buildNumerals (s.glyphs, s.weight, s.tracking, false));
    if (s.glyphs == Style::Glyphs::sevenSegment)
    {
        // the unlit segments, faintly, as on a real display
        const auto ghost = place (buildNumerals (s.glyphs, s.weight, s.tracking, true));
        g.setColour (s.inkOff.withMultipliedAlpha (on ? 0.35f : 0.5f));
        g.fillPath (ghost);
    }
    if (on && ! s.inkGlow.isTransparent())
        juce::DropShadow (s.inkGlow, juce::roundToInt (s.glowRadius), {}).drawForPath (g, lit);
    g.setColour (on ? s.inkOn : (hover ? s.inkOff.brighter (0.25f) : s.inkOff));
    g.fillPath (lit);
}

// ------------------------------------------------------------------------------------------ the button
PowerLogo::PowerLogo (CoreProcessor& p, Style s)
    : proc (p), param (p.param (p.ids().power)), st (std::move (s))
{
    attachment = std::make_unique<juce::ParameterAttachment> (param, [this] (float) { repaint(); }, nullptr);
    attachment->sendInitialUpdate();
    setTitle ("Power");
    setTooltip ("396: power on / off. Off fades to the input, delayed by the plug-in's latency.");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setRepaintsOnMouseActivity (false);
}

PowerLogo::~PowerLogo() = default;

void PowerLogo::setStyle (const Style& s) { st = s; repaint(); }
bool PowerLogo::isOn() const { return param.getValue() > 0.5f; }

void PowerLogo::paint (juce::Graphics& g)
{
    paintLogo (g, getLocalBounds().toFloat(), st, isOn(), pressed, hover);
}

void PowerLogo::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
    pressed = true; repaint();
}

void PowerLogo::mouseUp (const juce::MouseEvent& e)
{
    if (! pressed) return;
    pressed = false;
    if (getLocalBounds().contains (e.getPosition()))
        attachment->setValueAsCompleteGesture (isOn() ? 0.f : 1.f);
    repaint();
}
} // namespace core396
