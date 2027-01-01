namespace core396
{
LinkedParameterAttachment::LinkedParameterAttachment (ParameterLinks& l, const juce::String& parameterId,
                                                      std::function<void (float)> showValue, juce::UndoManager* undo)
    : links (l), id (parameterId), show (std::move (showValue)), undoManager (undo)
{
    own = links.parameter (id);
    jassert (own != nullptr);                     // no parameter with this ID
    for (auto& dep : links.dependsOn (id))         // the parameter, its masters up the chain and their link switches
        if (auto* p = links.parameter (dep)) { watched.addIfNotAlreadyThere (p); }
    for (auto* p : watched) p->addListener (this);
    links.addChangeListener (this);
    lastFollowing = isFollowing();
}

LinkedParameterAttachment::~LinkedParameterAttachment()
{
    links.removeChangeListener (this);
    for (auto* p : watched) p->removeListener (this);
    cancelPendingUpdate();
}

void LinkedParameterAttachment::sendInitialUpdate()
{
    handleAsyncUpdate();
}

void LinkedParameterAttachment::handleAsyncUpdate()
{
    if (own == nullptr) return;
    if (show) show (links.displayValue (id));
    const bool f = isFollowing();
    if (f != lastFollowing)
    {
        lastFollowing = f;
        if (onStateChanged) onStateChanged();
    }
}

juce::RangedAudioParameter* LinkedParameterAttachment::target() const
{
    return links.parameter (links.editTarget (id));
}

float LinkedParameterAttachment::toTarget (juce::RangedAudioParameter* t, float real) const
{
    if (t == own || t == nullptr || own == nullptr) return real;
    return t->convertFrom0to1 (own->convertTo0to1 (real));    // this control's units -> the master's
}

void LinkedParameterAttachment::beginGesture()
{
    if (own == nullptr) return;
    if (! isEditable()) { refusing = true; return; }           // FollowerEditing::ReadOnly while linked
    gestureTarget = target();
    if (undoManager != nullptr) undoManager->beginNewTransaction();
    gestureTarget->beginChangeGesture();
}

void LinkedParameterAttachment::setValueAsPartOfGesture (float real)
{
    if (own == nullptr) return;
    if (refusing || (gestureTarget == nullptr && ! isEditable()))
    {
        triggerAsyncUpdate();                                  // the control goes back to what plays
        return;
    }
    auto* t = gestureTarget != nullptr ? gestureTarget : target();
    const float norm = t->convertTo0to1 (toTarget (t, real));
    if (std::abs (norm - t->getValue()) > 0.0f) t->setValueNotifyingHost (norm);
}

void LinkedParameterAttachment::endGesture()
{
    if (refusing) { refusing = false; triggerAsyncUpdate(); return; }
    if (gestureTarget != nullptr) gestureTarget->endChangeGesture();
    gestureTarget = nullptr;
}

void LinkedParameterAttachment::setValueAsCompleteGesture (float real)
{
    beginGesture();
    setValueAsPartOfGesture (real);
    endGesture();
}

//==============================================================================
LinkedSliderAttachment::LinkedSliderAttachment (ParameterLinks& l, const juce::String& parameterId, juce::Slider& s, juce::UndoManager* undo)
    : slider (s),
      att (l, parameterId, [this] (float v)
           {
               const juce::ScopedValueSetter<bool> svs (ignoreCallbacks, true);
               slider.setValue (v, juce::sendNotificationSync);
           }, undo)
{
    auto* param = l.parameter (parameterId);
    jassert (param != nullptr);
    if (param != nullptr)
    {   // the slider's range and text: as juce::SliderParameterAttachment does it
        slider.valueFromTextFunction = [param] (const juce::String& text) { return (double) param->convertFrom0to1 (param->getValueForText (text)); };
        slider.textFromValueFunction = [param] (double value) { return param->getText (param->convertTo0to1 ((float) value), 0); };
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        auto range = param->getNormalisableRange();
        juce::NormalisableRange<double> r { (double) range.start, (double) range.end,
            [range] (double a, double b, double v) mutable { range.start = (float) a; range.end = (float) b; return (double) range.convertFrom0to1 ((float) v); },
            [range] (double a, double b, double v) mutable { range.start = (float) a; range.end = (float) b; return (double) range.convertTo0to1 ((float) v); },
            [range] (double a, double b, double v) mutable { range.start = (float) a; range.end = (float) b; return (double) range.snapToLegalValue ((float) v); } };
        r.interval = range.interval;
        r.skew = range.skew;
        r.symmetricSkew = range.symmetricSkew;
        slider.setNormalisableRange (r);
    }
    att.sendInitialUpdate();
    slider.valueChanged();
    slider.addListener (this);
}

LinkedSliderAttachment::~LinkedSliderAttachment()
{
    slider.removeListener (this);
}

//==============================================================================
LinkButtonAttachment::LinkButtonAttachment (ParameterLinkGroup& g, juce::Button& b) : group (g), button (b)
{
    button.setClickingTogglesState (false);
    if (auto* sw = group.linkSwitch())
    {
        watch = std::make_unique<juce::ParameterAttachment> (*sw, [this] (float real)
        {
            button.setToggleState (group.meansLinked (real), juce::dontSendNotification);
        });
        watch->sendInitialUpdate();
    }
    button.addListener (this);
}

LinkButtonAttachment::~LinkButtonAttachment()
{
    button.removeListener (this);
}
} // namespace core396
