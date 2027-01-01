// Editor helpers for linked parameters (optional, 0.6.0). They keep a control's value right and send its edits to the
// right parameter; how the control looks while it follows (dimmed, greyed, a lock) stays the plug-in's choice:
// onStateChanged says when to restyle. Message thread only. Opening, closing or destroying them never changes what
// the DSP does.
//
//   LinkedParameterAttachment  juce::ParameterAttachment's job for any control of a parameter that may follow:
//                              shows what plays (the master's value while linked, a kept value after an unlink),
//                              routes edits by the group's FollowerEditing (refused, or to the master)
//   LinkedSliderAttachment     the same for a juce::Slider (like juce::SliderParameterAttachment)
//   LinkButtonAttachment       a LINK button for a group's switch: shows it, and a click calls setLinked() so an unlink
//                              keeps what the followers show at the click
#pragma once

namespace core396
{
class LinkedParameterAttachment : private juce::AudioProcessorParameter::Listener,
                                  private juce::AsyncUpdater,
                                  private juce::ChangeListener
{
public:
    LinkedParameterAttachment (ParameterLinks& links, const juce::String& parameterId,
                               std::function<void (float realValue)> showValue, juce::UndoManager* undo = nullptr);
    ~LinkedParameterAttachment() override;

    void sendInitialUpdate();                    // show the value now (once the control is set up)
    // the control's edits, in the parameter's own units (as juce::ParameterAttachment)
    void beginGesture();
    void setValueAsPartOfGesture (float realValue);
    void endGesture();
    void setValueAsCompleteGesture (float realValue);

    bool isFollowing() const                     { return links.isFollowing (id); }
    bool isEditable() const                      { return links.isEditable (id); }
    std::function<void()> onStateChanged;        // following started or stopped (restyle the control if you like)

private:
    void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }   // any thread
    void parameterGestureChanged (int, bool) override {}
    void changeListenerCallback (juce::ChangeBroadcaster*) override { handleAsyncUpdate(); }
    void handleAsyncUpdate() override;
    juce::RangedAudioParameter* target() const;
    float toTarget (juce::RangedAudioParameter* t, float realValue) const;

    ParameterLinks& links;
    juce::String id;
    juce::RangedAudioParameter* own = nullptr;
    std::function<void (float)> show;
    juce::UndoManager* undoManager = nullptr;
    juce::Array<juce::RangedAudioParameter*> watched;
    juce::RangedAudioParameter* gestureTarget = nullptr;
    bool refusing = false, lastFollowing = false;

    JUCE_DECLARE_NON_COPYABLE (LinkedParameterAttachment)
};

class LinkedSliderAttachment : private juce::Slider::Listener
{
public:
    LinkedSliderAttachment (ParameterLinks& links, const juce::String& parameterId, juce::Slider& slider, juce::UndoManager* undo = nullptr);
    ~LinkedSliderAttachment() override;
    LinkedParameterAttachment& attachment() noexcept   { return att; }

private:
    void sliderValueChanged (juce::Slider*) override   { if (! ignoreCallbacks) att.setValueAsPartOfGesture ((float) slider.getValue()); }
    void sliderDragStarted (juce::Slider*) override    { att.beginGesture(); }
    void sliderDragEnded (juce::Slider*) override      { att.endGesture(); }

    juce::Slider& slider;
    bool ignoreCallbacks = false;
    LinkedParameterAttachment att;

    JUCE_DECLARE_NON_COPYABLE (LinkedSliderAttachment)
};

class LinkButtonAttachment : private juce::Button::Listener
{
public:
    // the button shows the group's switch (toggle state = linked); a click calls setLinked(). The button's own
    // click-toggling is turned off so it only ever shows the switch.
    LinkButtonAttachment (ParameterLinkGroup& group, juce::Button& button);
    ~LinkButtonAttachment() override;

private:
    void buttonClicked (juce::Button*) override        { group.setLinked (! group.isLinked()); }

    ParameterLinkGroup& group;
    juce::Button& button;
    std::unique_ptr<juce::ParameterAttachment> watch;

    JUCE_DECLARE_NON_COPYABLE (LinkButtonAttachment)
};
} // namespace core396
