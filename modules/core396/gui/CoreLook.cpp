namespace core396
{
Palette& palette() { static Palette p; return p; }

juce::Font coreFont (float h, bool bold) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Font monoFont (float h) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain)); }
juce::String u8 (const char* t) { return juce::String::fromUTF8 (t); }

void drawSpaced (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Justification j, float h, bool bold, juce::Colour c)
{
    g.setColour (c);
    g.setFont (coreFont (h, bold).withExtraKerningFactor (0.08f));
    g.drawText (s, r, j, false);
}

void askText (juce::Component& from, const juce::String& title, const juce::String& message, const juce::String& initial,
              const juce::String& okText, std::function<void (juce::String)> done, bool textField)
{
    auto* top = from.getTopLevelComponent();
    auto* w = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon);
    if (textField) w->addTextEditor ("text", initial);
    w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    top->addAndMakeVisible (w);                       // inside the plug-in window (a separate one can hide behind the DAW)
    w->setCentrePosition (top->getLocalBounds().getCentre());
    juce::Component::SafePointer<juce::AlertWindow> safe (w);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, done, textField] (int r)
    {
        if (r == 1 && safe != nullptr) done (textField ? safe->getTextEditorContents ("text") : juce::String());
    }), true);
    if (auto* ed = w->getTextEditor ("text")) { ed->grabKeyboardFocus(); ed->selectAll(); }
}

// ------------------------------------------------------------------------------------------ look and feel
CoreLookAndFeel::CoreLookAndFeel()
{
    const auto& P = palette();
    setColourScheme ({ P.panel, P.bar, P.panel, P.segEdge, P.cream, P.knob, P.onAccent, P.accent, P.cream });
    setColour (juce::PopupMenu::backgroundColourId, P.panel);
    setColour (juce::PopupMenu::textColourId, P.cream);
    setColour (juce::PopupMenu::headerTextColourId, P.accent);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, P.accent);
    setColour (juce::PopupMenu::highlightedTextColourId, P.onAccent);
    setColour (juce::AlertWindow::backgroundColourId, P.panel);
    setColour (juce::AlertWindow::textColourId, P.cream);
    setColour (juce::AlertWindow::outlineColourId, P.border);
    setColour (juce::TextButton::buttonColourId, P.knob);
    setColour (juce::TextButton::buttonOnColourId, P.accent);
    setColour (juce::TextButton::textColourOffId, P.cream);
    setColour (juce::TextButton::textColourOnId, P.onAccent);
    setColour (juce::TextEditor::backgroundColourId, P.well);
    setColour (juce::TextEditor::textColourId, P.cream);
    setColour (juce::TextEditor::outlineColourId, P.segEdge);
    setColour (juce::TextEditor::focusedOutlineColourId, P.accent);
    setColour (juce::TextEditor::highlightColourId, P.accent.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, P.accent);
    setColour (juce::TooltipWindow::backgroundColourId, P.panel);
    setColour (juce::TooltipWindow::textColourId, P.cream);
    setColour (juce::TooltipWindow::outlineColourId, P.border);
}

void CoreLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto& P = palette();
    const float d = (float) juce::jmin (w, h) - 4.f;
    const auto c = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
    const float alpha = s.isEnabled() ? 1.f : 0.4f;
    // value arc around the knob
    juce::Path track; track.addCentredArc (c.x, c.y, d / 2 + 3.f, d / 2 + 3.f, 0.f, a0, a1, true);
    g.setColour (P.border.withMultipliedAlpha (alpha)); g.strokePath (track, juce::PathStrokeType (2.f));
    const float ang = a0 + pos * (a1 - a0);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (a0 + a1) / 2.f : a0;
    juce::Path val; val.addCentredArc (c.x, c.y, d / 2 + 3.f, d / 2 + 3.f, 0.f, juce::jmin (from, ang), juce::jmax (from, ang), true);
    g.setColour (P.accent.withMultipliedAlpha (0.8f * alpha)); g.strokePath (val, juce::PathStrokeType (2.f));
    g.setColour (P.knob.withMultipliedAlpha (alpha)); g.fillEllipse (c.x - d / 2, c.y - d / 2, d, d);
    g.setColour (P.knobEdge.withMultipliedAlpha (alpha)); g.drawEllipse (c.x - d / 2, c.y - d / 2, d, d, 1.5f);
    juce::Path p; p.addRoundedRectangle (-1.5f, -d / 2 + 4.f, 3.f, d * 0.32f, 1.5f);
    g.setColour (P.cream.withMultipliedAlpha (alpha));
    g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

void CoreLookAndFeel::drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& text,
                                                             const juce::PopupMenu::Options&)
{
    drawSpaced (g, text.toUpperCase(), area.reduced (12, 0), juce::Justification::bottomLeft, 11.f, true, palette().accent);
}

// ------------------------------------------------------------------------------------------ segmented
Segmented::Segmented (juce::RangedAudioParameter& p, juce::StringArray l, juce::Array<int> v) : param (p), labels (l), values (v)
{
    if (values.isEmpty()) for (int i = 0; i < labels.size(); ++i) values.add (i);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (15);
}
int Segmented::count() const { return juce::jlimit (1, labels.size(), visibleCountFn ? visibleCountFn() : labels.size()); }
int Segmented::current() const
{
    const int i = values.indexOf (juce::roundToInt (param.convertFrom0to1 (param.getValue())));
    return i < 0 ? i : juce::jmin (i, count() - 1);       // a hidden choice shows as the highest one that runs
}
void Segmented::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const int n = count();
    const bool en = ! isEnabledFn || isEnabledFn();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (P.well); g.fillRoundedRectangle (r, 5.f);
    g.setColour (P.segEdge); g.drawRoundedRectangle (r, 5.f, 1.f);
    const int cur = current();
    const float w = r.getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        auto b = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
        const bool sel = i == cur;
        if (sel)
        {
            juce::Path p;
            p.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), b.getHeight(), 5.f, 5.f, i == 0, i == n - 1, i == 0, i == n - 1);
            g.setColour (en ? P.accent : P.off); g.fillPath (p);
        }
        if (i > 0) { g.setColour (P.border); g.drawVerticalLine ((int) b.getX(), b.getY() + 1, b.getBottom() - 1); }
        g.setColour (sel ? P.onAccent : (en ? P.cream : P.off));
        g.setFont (coreFont (fontSize, true).withExtraKerningFactor (0.04f));
        g.drawFittedText (labels[i].toUpperCase(), b.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.7f);
    }
}
void Segmented::mouseUp (const juce::MouseEvent& e)
{
    if (lockWhenDisabled && isEnabledFn && ! isEnabledFn()) return;
    if (! getLocalBounds().contains (e.getPosition())) return;
    const int n = count();
    click (juce::jlimit (0, n - 1, (int) ((float) e.x / (float) getWidth() * (float) n)));
}
void Segmented::click (int i)
{
    if (i < 0 || i >= count()) return;
    const int v = (toggleOffValue >= 0 && i == current()) ? toggleOffValue : values[i];   // a lit toggle turns off
    param.beginChangeGesture();
    param.setValueNotifyingHost (param.convertTo0to1 ((float) v));
    param.endChangeGesture();
    repaint();
}

// ------------------------------------------------------------------------------------------ cycle button (0.8.3)
CycleButton::CycleButton (juce::RangedAudioParameter& p, juce::StringArray l, int lit) : param (p), labels (l), litFrom (lit)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (15);
}
int CycleButton::current() const
{
    return juce::jlimit (0, juce::jmax (0, labels.size() - 1), juce::roundToInt (param.convertFrom0to1 (param.getValue())));
}
void CycleButton::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const bool en = ! isEnabledFn || isEnabledFn();
    const int cur = current();
    const bool lit = cur >= litFrom;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (lit ? (en ? P.accent : P.off) : P.well); g.fillRoundedRectangle (r, 5.f);
    g.setColour (lit ? (en ? P.accent : P.off) : P.segEdge); g.drawRoundedRectangle (r, 5.f, 1.f);
    g.setColour (lit ? P.onAccent : (en ? P.cream : P.off));      // unlit: full cream on the dark well, as easy to read
    g.setFont (coreFont (fontSize, true).withExtraKerningFactor (0.04f));
    g.drawFittedText (labels[cur].toUpperCase(), getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.7f);
}
void CycleButton::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    click();
}
void CycleButton::click()
{
    if (labels.size() < 2) return;
    const int next = (current() + 1) % labels.size();
    param.beginChangeGesture();
    param.setValueNotifyingHost (param.convertTo0to1 ((float) next));
    param.endChangeGesture();
    repaint();
}

// ------------------------------------------------------------------------------------------ lamp button
LampButton::LampButton (juce::RangedAudioParameter& p, juce::String t) : param (p), text (t)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (15);
}
void LampButton::paint (juce::Graphics& g)
{
    const auto& P = palette();
    const bool on = isOn();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (on ? P.knob : P.well); g.fillRoundedRectangle (r, 5.f);
    g.setColour (on ? P.accent : P.segEdge); g.drawRoundedRectangle (r, 5.f, 1.f);
    auto f = coreFont (fontSize, true).withExtraKerningFactor (0.08f);
    const float tw = juce::GlyphArrangement::getStringWidth (f, text);
    const float lamp = 7.f, total = lamp + 6.f + tw, x0 = r.getCentreX() - total / 2.f, cy = r.getCentreY();
    auto led = juce::Rectangle<float> (x0, cy - lamp / 2, lamp, lamp);
    if (on) { g.setColour (P.accent.withAlpha (0.3f)); g.fillEllipse (led.expanded (3.f)); }
    g.setColour (on ? P.accent : P.border); g.fillEllipse (led);
    g.setColour (on ? P.cream : P.sub); g.setFont (f);
    g.drawText (text, juce::Rectangle<float> (x0 + lamp + 6.f, r.getY(), tw + 4.f, r.getHeight()), juce::Justification::centredLeft, false);
}
void LampButton::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    param.beginChangeGesture();
    param.setValueNotifyingHost (isOn() ? 0.f : 1.f);
    param.endChangeGesture();
    repaint();
}

// ------------------------------------------------------------------------------------------ knob
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& t, int d) : title (t), size (d)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    param = s.getParameter (id);
    slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    startTimerHz (15);
}
void Knob::resized() { slider.setBounds ((getWidth() - size) / 2 - 4, 16, size + 8, size + 8); }
juce::Point<float> Knob::dialCentre() const { return slider.getBounds().toFloat().getCentre(); }
void Knob::paint (juce::Graphics& g)
{
    const auto& P = palette();
    drawSpaced (g, title.toUpperCase(), { 0, 0, getWidth(), 14 }, juce::Justification::centred, 11.f, true, P.label);
    g.setColour (P.cream); g.setFont (monoFont (11.f));
    g.drawText (valueText ? valueText() : param->getCurrentValueAsText(), 0, slider.getBottom() + 1, getWidth(), 14,
                juce::Justification::centred, false);
}
void CoreLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging)
{
    const auto& P = palette();
    const float sz = (float) juce::jmin (w, h);
    g.setColour ((over || dragging) ? P.accent : P.label.withAlpha (0.75f));
    for (int i = 0; i < 3; ++i)
    {
        const float d = sz * (0.30f + 0.25f * (float) i);
        g.drawLine ((float) w - d, (float) h - 2.f, (float) w - 2.f, (float) h - d, 1.6f);
    }
}

} // namespace core396
