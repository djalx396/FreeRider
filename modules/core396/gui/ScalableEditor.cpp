namespace core396
{
ScalableEditor::ScalableEditor (CoreProcessor& p, std::unique_ptr<juce::Component> panel)
    : AudioProcessorEditor (&p), proc (p), content (std::move (panel))
{
    jassert (content != nullptr && content->getWidth() > 0 && content->getHeight() > 0);   // the panel sets its size first
    baseW = juce::jmax (1, content->getWidth());
    baseH = juce::jmax (1, content->getHeight());
    content->getProperties().set (kPanelProperty, true);
    const double s = juce::jlimit (kMinScale, kMaxScale, proc.uiScale());   // before the limits resize the window
    addAndMakeVisible (*content);
    setLookAndFeel (&look);
    setResizable (true, true);                   // the handle in the bottom right corner
    setResizeLimits (juce::roundToInt (baseW * kMinScale), juce::roundToInt (baseH * kMinScale),
                     juce::roundToInt (baseW * kMaxScale), juce::roundToInt (baseH * kMaxScale));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (juce::roundToInt (baseW * s), juce::roundToInt (baseH * s));
    ready = true;
}

ScalableEditor::~ScalableEditor()
{
    content = nullptr;
    setLookAndFeel (nullptr);
}

void ScalableEditor::paint (juce::Graphics& g) { g.fillAll (palette().bg); }

void ScalableEditor::resized()
{
    const double s = juce::jlimit (kMinScale, kMaxScale, scale());
    content->setTransform ({});
    content->setBounds (0, 0, baseW, baseH);
    content->setTransform (juce::AffineTransform::scale ((float) s));
    if (ready) proc.setUiScale (s);                        // not while the constructor sets the limits
}

void ScalableEditor::setScale (double s)
{
    s = juce::jlimit (kMinScale, kMaxScale, s);
    setSize (juce::roundToInt (baseW * s), juce::roundToInt (baseH * s));
}
} // namespace core396
