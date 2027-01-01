namespace core396
{
PresetBar::PresetBar (CoreProcessor& p) : proc (p), pm (p.presets())
{
    pm.addChangeListener (this);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (8);
}

PresetBar::~PresetBar()
{
    pm.removeChangeListener (this);
    if (dialog != nullptr) dialog->exitModalState (0);
}

void PresetBar::resized()
{
    auto r = getLocalBounds();
    const int h = r.getHeight();
    prevR = r.removeFromLeft (h - 4);
    r.removeFromLeft (4);
    copyR = r.removeFromRight (50);
    r.removeFromRight (4);
    bR = r.removeFromRight (h);
    aR = r.removeFromRight (h);
    r.removeFromRight (12);
    saveR = r.removeFromRight (56);
    r.removeFromRight (8);
    nextR = r.removeFromRight (h - 4);
    r.removeFromRight (4);
    nameR = r;
}

void PresetBar::mouseMove (const juce::MouseEvent& e)
{
    juce::Rectangle<int> h;
    for (auto& r : { prevR, nameR, nextR, saveR, aR, bR, copyR }) if (r.contains (e.getPosition())) h = r;
    if (h != hover) { hover = h; repaint(); }
}

void PresetBar::paint (juce::Graphics& g)
{
    const auto& P = palette();
    auto box = [&] (juce::Rectangle<int> r, bool lit)
    {
        auto f = r.toFloat().reduced (0.5f);
        g.setColour (lit ? P.accent : (r == hover ? P.knob : P.well)); g.fillRoundedRectangle (f, 5.f);
        g.setColour (lit ? P.accent : P.segEdge); g.drawRoundedRectangle (f, 5.f, 1.f);
    };
    auto arrow = [&] (juce::Rectangle<int> r, bool left)
    {
        box (r, false);
        const auto c = r.toFloat().getCentre();
        juce::Path t;
        if (left) t.addTriangle (c.x + 3.5f, c.y - 5.f, c.x + 3.5f, c.y + 5.f, c.x - 4.f, c.y);
        else      t.addTriangle (c.x - 3.5f, c.y - 5.f, c.x - 3.5f, c.y + 5.f, c.x + 4.f, c.y);
        g.setColour (P.cream); g.fillPath (t);
    };
    arrow (prevR, true);
    arrow (nextR, false);

    // name box
    box (nameR, false);
    auto nr = nameR.reduced (10, 0);
    {
        const auto c = juce::Point<float> ((float) nr.getRight() - 4.f, (float) nr.getCentreY());
        juce::Path t; t.addTriangle (c.x - 4.5f, c.y - 2.5f, c.x + 4.5f, c.y - 2.5f, c.x, c.y + 3.f);
        g.setColour (P.sub); g.fillPath (t);
        nr.removeFromRight (16);
    }
    const bool flashing = juce::Time::getMillisecondCounter() < flashUntil;
    if (flashing)
    {
        g.setColour (P.accent); g.setFont (coreFont (13.f, true));
        g.drawText (flashText, nr, juce::Justification::centredLeft, true);
    }
    else
    {
        const int idx = pm.currentIndex();
        juce::String tag;
        if (idx >= 0) tag = pm.entries()[idx].factory ? "FACTORY" : "USER";
        if (tag.isNotEmpty())
        {
            const auto f = coreFont (9.5f, true).withExtraKerningFactor (0.1f);
            const int tw = (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, tag)) + 4;
            g.setColour (P.dim); g.setFont (f);
            g.drawText (tag, nr.removeFromRight (tw), juce::Justification::centredRight, false);
            nr.removeFromRight (6);
        }
        const bool mod = pm.isModified();
        const auto name = pm.currentName();
        const auto f = coreFont (14.f, true);
        g.setFont (f); g.setColour (P.cream);
        const int starW = mod ? 12 : 0;
        const int nw = juce::jmin (nr.getWidth() - starW, (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, name)) + 2);
        g.drawText (name, nr.withWidth (nw), juce::Justification::centredLeft, true);
        if (mod) { g.setColour (P.accent); g.drawText ("*", nr.getX() + nw + 2, nr.getY(), 10, nr.getHeight(), juce::Justification::centredLeft, false); }
    }

    // save, A, B, copy
    box (saveR, false);
    drawSpaced (g, "SAVE", saveR, juce::Justification::centred, 11.f, true, P.cream);
    const int s = pm.slot();
    box (aR, s == 0); drawSpaced (g, "A", aR, juce::Justification::centred, 13.f, true, s == 0 ? P.onAccent : P.cream);
    box (bR, s == 1); drawSpaced (g, "B", bR, juce::Justification::centred, 13.f, true, s == 1 ? P.onAccent : P.cream);
    box (copyR, false);
    drawSpaced (g, s == 0 ? u8 ("A\xe2\x86\x92" "B") : u8 ("B\xe2\x86\x92" "A"), copyR, juce::Justification::centred, 11.f, true, P.cream);
}

void PresetBar::flash (const juce::String& text)
{
    flashText = text;
    flashUntil = juce::Time::getMillisecondCounter() + 1300;
    repaint();
}

void PresetBar::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (! getLocalBounds().contains (p)) return;
    if (prevR.contains (p)) pm.step (-1);
    else if (nextR.contains (p)) pm.step (1);
    else if (nameR.contains (p)) showMenu();
    else if (saveR.contains (p)) saveClicked();
    else if (aR.contains (p)) pm.selectSlot (0);
    else if (bR.contains (p)) pm.selectSlot (1);
    else if (copyR.contains (p))
    {
        pm.copyToOtherSlot();
        flash (pm.slot() == 0 ? u8 ("Copied A \xe2\x86\x92 B") : u8 ("Copied B \xe2\x86\x92 A"));
    }
    repaint();
}

void PresetBar::saveClicked()
{
    if (pm.currentIsUserPreset())
    {
        if (pm.saveCurrent()) flash ("Saved");
        return;
    }
    const auto n = pm.currentName();
    saveAsFlow (n == "Init" ? juce::String() : n);
}

void PresetBar::showMenu()
{
    const auto& list = pm.entries();
    const int cur = pm.currentIndex();
    juce::PopupMenu m;
    m.addItem (1, "Init", true, pm.currentName() == "Init" && cur < 0);
    auto addGroup = [&] (bool factory)
    {
        bool any = false;
        std::map<juce::String, juce::PopupMenu> subs;
        juce::StringArray order;
        for (int i = 0; i < list.size(); ++i)
        {
            const auto& e = list.getReference (i);
            if (e.factory != factory) continue;
            any = true;
            if (e.category.isEmpty()) m.addItem (100 + i, e.name, true, i == cur);
            else
            {
                if (! order.contains (e.category)) order.add (e.category);
                subs[e.category].addItem (100 + i, e.name, true, i == cur);
            }
        }
        for (const auto& c : order)
        {
            bool ticked = cur >= 0 && list.getReference (cur).factory == factory && list.getReference (cur).category == c;
            m.addSubMenu (c, subs[c], true, nullptr, ticked);
        }
        return any;
    };
    bool hasFactory = false;
    for (const auto& e : list) if (e.factory) { hasFactory = true; break; }
    if (hasFactory) { m.addSectionHeader ("Factory"); addGroup (true); }
    m.addSectionHeader ("User");
    if (! addGroup (false)) m.addItem (-1, "No user presets yet", false, false);
    m.addSeparator();
    const bool user = pm.currentIsUserPreset();
    m.addItem (2, "Save", user);
    m.addItem (3, "Save As...");
    m.addItem (4, "Rename...", user);
    m.addItem (5, "Delete", user);
    m.addSeparator();
    m.addItem (6, "Open Presets Folder");
    m.addItem (7, "Refresh List");

    juce::Component::SafePointer<PresetBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (nameR)).withMinimumWidth (nameR.getWidth()),
                     [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        auto& mgr = self.pm;
        if (r >= 100) { mgr.load (r - 100); return; }
        switch (r)
        {
            case 1: mgr.loadInit(); break;
            case 2: if (mgr.saveCurrent()) self.flash ("Saved"); break;
            case 3: self.saveAsFlow (mgr.currentName() == "Init" ? juce::String() : mgr.currentName()); break;
            case 4:
                self.askName ("Rename Preset", mgr.currentName(), "Rename", [safe] (juce::String name)
                {
                    if (safe == nullptr) return;
                    if (safe->pm.userPresetExists (name) && name.trim() != safe->pm.currentName())
                        safe->flash ("That name is taken");
                    else if (! safe->pm.renameCurrent (name)) safe->flash ("Could not rename");
                });
                break;
            case 5:
                self.confirm ("Delete Preset", "Move \"" + mgr.currentName() + "\" to the Bin?", "Delete", [safe]
                {
                    if (safe != nullptr && safe->pm.deleteCurrent()) safe->flash ("Deleted");
                });
                break;
            case 6:
            {
                auto f = mgr.userFolder();
                f.createDirectory();
                f.startAsProcess();
                break;
            }
            case 7: mgr.refresh(); break;
            default: break;
        }
    });
}

void PresetBar::saveAsFlow (const juce::String& initial)
{
    juce::Component::SafePointer<PresetBar> safe (this);
    askName ("Save Preset", initial, "Save", [safe] (juce::String name)
    {
        if (safe == nullptr) return;
        name = name.trim();
        if (name.isEmpty()) return;
        if (safe->pm.userPresetExists (name))
        {
            safe->confirm ("Replace Preset", "A preset called \"" + name + "\" already exists. Replace it?", "Replace", [safe, name]
            {
                if (safe != nullptr && safe->pm.saveAs (name)) safe->flash ("Saved");
            });
            return;
        }
        if (safe->pm.saveAs (name)) safe->flash ("Saved");
        else safe->flash ("Could not save");
    });
}

void PresetBar::showDialog (std::unique_ptr<juce::AlertWindow> w, std::function<void (int, juce::AlertWindow&)> done)
{
    if (dialog != nullptr) dialog->exitModalState (0);
    dialog = std::move (w);
    // shown inside the plug-in window (a separate window can end up behind the DAW)
    auto* top = getTopLevelComponent();
    top->addAndMakeVisible (*dialog);
    dialog->setCentrePosition (top->getLocalBounds().getCentre());
    juce::Component::SafePointer<PresetBar> safe (this);
    auto* raw = dialog.get();
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe, done, raw] (int result)
    {
        if (safe == nullptr || safe->dialog.get() != raw) return;
        std::unique_ptr<juce::AlertWindow> finished (std::move (safe->dialog));   // a follow-up dialog may open from done()
        finished->setVisible (false);
        done (result, *finished);
    }), false);
    if (auto* ed = dialog->getTextEditor ("name")) { ed->grabKeyboardFocus(); ed->selectAll(); }
}

void PresetBar::askName (const juce::String& title, const juce::String& initial, const juce::String& okText,
                         std::function<void (juce::String)> done)
{
    auto w = std::make_unique<juce::AlertWindow> (title, "Name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", initial);
    w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    showDialog (std::move (w), [done] (int r, juce::AlertWindow& aw) { if (r == 1) done (aw.getTextEditorContents ("name")); });
}

void PresetBar::confirm (const juce::String& title, const juce::String& message, const juce::String& okText, std::function<void()> done)
{
    auto w = std::make_unique<juce::AlertWindow> (title, message, juce::MessageBoxIconType::NoIcon);
    w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    showDialog (std::move (w), [done] (int r, juce::AlertWindow&) { if (r == 1) done(); });
}
} // namespace core396
