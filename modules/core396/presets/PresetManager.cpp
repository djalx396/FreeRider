namespace core396
{
std::vector<FactoryPreset> factoryPresetsFromBinaryData (const char* const* names, int count,
                                                         const char* (*getNamedResource) (const char*, int&))
{
    std::vector<FactoryPreset> out;
    for (int i = 0; i < count; ++i)
    {
        int size = 0;
        const char* data = getNamedResource (names[i], size);
        if (data == nullptr || size <= 0) continue;
        FactoryPreset p;
        p.xml = juce::String::fromUTF8 (data, size);
        if (auto xml = juce::XmlDocument::parse (p.xml))
        {
            if (! xml->hasTagName ("Preset396")) continue;
            p.name = xml->getStringAttribute ("name", juce::String (names[i]).upToLastOccurrenceOf ("_", false, false).replace ("_", " "));
            p.category = xml->getStringAttribute ("category");
            out.push_back (p);
        }
    }
    return out;
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s, juce::String pluginName, std::vector<FactoryPreset> f,
                              juce::StringArray notInPresets)
    : apvts (s), plugin (std::move (pluginName)), factory (std::move (f))
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! notInPresets.contains (r->getParameterID()))
                params.add (r);
    folder = defaultUserFolder (plugin);
    slots[0].reference = defaults();
    slots[0].used = true;
    refresh();
}

juce::File PresetManager::defaultUserFolder (const juce::String& pluginName)
{
    const auto name = juce::File::createLegalFileName (pluginName);
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/396").getChildFile (name);
   #elif JUCE_WINDOWS
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("396").getChildFile (name).getChildFile ("Presets");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("396").getChildFile (name).getChildFile ("Presets");
   #endif
}

void PresetManager::refresh()
{
    juce::Array<Entry> f, u;
    for (int i = 0; i < (int) factory.size(); ++i)
    {
        Entry e; e.name = factory[(size_t) i].name; e.category = factory[(size_t) i].category; e.factory = true; e.factoryIndex = i;
        f.add (e);
    }
    if (folder.isDirectory())
        for (const auto& file : folder.findChildFiles (juce::File::findFiles, true, juce::String ("*") + kExtension))
        {
            Entry e; e.file = file; e.name = file.getFileNameWithoutExtension();
            const auto parent = file.getParentDirectory();
            e.category = parent == folder ? juce::String() : parent.getRelativePathFrom (folder).replaceCharacter ('\\', '/');
            u.add (e);
        }
    auto sorter = [] (const Entry& a, const Entry& b)
    {
        const int c = a.category.compareNatural (b.category);
        return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0;
    };
    std::sort (f.begin(), f.end(), sorter);
    std::sort (u.begin(), u.end(), sorter);
    {
        const juce::ScopedLock sl (lock);
        list = f; list.addArray (u);
    }
    sendChangeMessage();
}

juce::StringArray PresetManager::presetIds() const
{
    juce::StringArray ids;
    for (auto* p : params) ids.add (p->getParameterID());
    return ids;
}

PresetManager::Values PresetManager::live() const
{
    Values v;
    for (auto* p : params) v[p->getParameterID()] = p->convertFrom0to1 (p->getValue());
    return v;
}

PresetManager::Values PresetManager::defaults() const
{
    Values v;
    for (auto* p : params) v[p->getParameterID()] = p->convertFrom0to1 (p->getDefaultValue());
    return v;
}

void PresetManager::apply (const Values& values)
{
    for (auto* p : params)
    {
        const auto it = values.find (p->getParameterID());
        const float real = it != values.end() ? it->second : p->convertFrom0to1 (p->getDefaultValue());
        const float norm = p->convertTo0to1 (real);
        if (std::abs (norm - p->getValue()) > 1.0e-7f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (norm);
            p->endChangeGesture();
        }
    }
}

bool PresetManager::parseXml (const juce::String& text, Values& out, juce::String* name) const
{
    auto xml = juce::XmlDocument::parse (text);
    if (xml == nullptr || ! xml->hasTagName ("Preset396")) return false;
    const auto owner = xml->getStringAttribute ("plugin");
    if (owner.isNotEmpty() && owner != plugin) return false;           // a preset of another plug-in
    if (name != nullptr) *name = xml->getStringAttribute ("name");
    for (auto* e : xml->getChildWithTagNameIterator ("Param"))
        out[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    return true;
}

juce::String PresetManager::presetXml (const juce::String& name, const juce::String& category) const
{
    return xmlFor (name, category, live());
}

// the file format of every Core version: the parameters in their own order, then any entries of the plug-in's own
juce::String PresetManager::xmlFor (const juce::String& name, const juce::String& category, const Values& v) const
{
    juce::XmlElement root ("Preset396");
    root.setAttribute ("plugin", plugin);
    root.setAttribute ("format", 1);
    root.setAttribute ("name", name);
    if (category.isNotEmpty()) root.setAttribute ("category", category);
    juce::StringArray written;
    for (auto* p : params)
    {
        const auto it = v.find (p->getParameterID());
        if (it == v.end()) continue;
        auto* e = root.createNewChildElement ("Param");
        e->setAttribute ("id", it->first);
        e->setAttribute ("value", (double) it->second);
        written.add (it->first);
    }
    for (const auto& kv : v)
        if (! written.contains (kv.first))
        {
            auto* e = root.createNewChildElement ("Param");
            e->setAttribute ("id", kv.first);
            e->setAttribute ("value", (double) kv.second);
        }
    return root.toString();
}

PresetManager::Values PresetManager::capture (StoreReason why) const
{
    Values v = live();
    if (core.project) core.project (v);              // followers that keep a value: what they play
    if (transformPresetForSave) transformPresetForSave (v, why);
    return v;
}

void PresetManager::beginTransaction (RecallReason why, const juce::String& name, Values v)
{
    Transaction t;
    t.reason = why; t.name = name; t.values = std::move (v);
    t.generation = recallGen.next();
    recalling.fetch_add (1, std::memory_order_acq_rel);
    if (core.beginRecall) core.beginRecall();
    const Transaction* a = nullptr;
    {
        const juce::ScopedLock sl (lock);
        active.push_back (std::move (t));
        a = &active.back();
    }
    // (recalls run one at a time: presets and A/B on the message thread, a session on the host's main thread)
    if (onBeforeRecall) onBeforeRecall (RecallInfo { a->reason, a->generation, a->name, a->values });
}

void PresetManager::endTransaction()
{
    jassert (! active.empty());
    if (active.empty()) return;
    const Transaction& a = active.back();
    if (onAfterRecall) onAfterRecall (RecallInfo { a.reason, a.generation, a.name, a.values });
    if (core.endRecall) core.endRecall();
    {
        const juce::ScopedLock sl (lock);
        active.pop_back();
    }
    recalling.fetch_sub (1, std::memory_order_acq_rel);
}

void PresetManager::beginSessionRestore (const PresetValues& values) { beginTransaction (RecallReason::SessionRestore, {}, values); }
void PresetManager::endSessionRestore()                             { endTransaction(); }

PresetManager::Values PresetManager::liveSlotValuesIn (const juce::ValueTree& t) const
{
    Values v;
    if (! t.hasType (kStateTag)) return v;
    const int live = juce::jlimit (0, 1, (int) t["slot"]);
    for (const auto& c : t)
        if (c.hasType ("SLOT") && (int) c["index"] == live)
            for (const auto& p : c.getChildWithName ("VALUES")) v[p["id"].toString()] = (float) (double) p["v"];
    return v;
}

void PresetManager::setCurrent (const juce::String& name, const juce::String& key, const Values& reference)
{
    {
        const juce::ScopedLock sl (lock);
        auto& s = slots[cur];
        s.name = name; s.key = key; s.reference = reference; s.used = true;
    }
    sendChangeMessage();
}

bool PresetManager::load (int index)
{
    if (! juce::isPositiveAndBelow (index, list.size())) return false;
    const auto e = list[index];
    const juce::String text = e.factory ? factory[(size_t) e.factoryIndex].xml : e.file.loadFileAsString();
    Values v;
    if (! parseXml (text, v)) return false;
    beginTransaction (e.factory ? RecallReason::FactoryPreset : RecallReason::UserPreset, e.name, v);
    if (onBeforeLoad) onBeforeLoad();
    apply (v);
    setCurrent (e.name, e.key(), live());
    endTransaction();
    return true;
}

void PresetManager::loadInit()
{
    beginTransaction (RecallReason::Init, "Init", defaults());
    if (onBeforeLoad) onBeforeLoad();
    apply (defaults());
    setCurrent ("Init", "init", live());
    endTransaction();
}

void PresetManager::step (int direction)
{
    const int n = list.size();
    if (n == 0) return;
    const int i = currentIndex();
    load (i < 0 ? (direction > 0 ? 0 : n - 1) : ((i + (direction > 0 ? 1 : -1)) % n + n) % n);
}

bool PresetManager::userPresetExists (const juce::String& name) const
{
    return folder.getChildFile (juce::File::createLegalFileName (name.trim()) + kExtension).existsAsFile();
}

bool PresetManager::saveAs (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return false;
    if (! folder.isDirectory() && ! folder.createDirectory()) return false;
    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + kExtension);
    if (onBeforeSave) onBeforeSave();
    const bool ok = file.replaceWithText (xmlFor (name, {}, capture (StoreReason::UserPreset)));
    if (ok)
    {
        refresh();
        Entry e; e.file = file;
        setCurrent (name, e.key(), live());
    }
    if (onAfterStore) onAfterStore (StoreInfo { StoreReason::UserPreset, ok, name, file });
    return ok;
}

bool PresetManager::currentIsUserPreset() const
{
    const juce::ScopedLock sl (lock);
    const auto& k = slots[cur].key;
    return k.startsWith ("U:") && juce::File (k.substring (2)).existsAsFile();
}

bool PresetManager::saveCurrent()
{
    if (! currentIsUserPreset()) return false;
    const juce::File file (slots[cur].key.substring (2));
    const auto parent = file.getParentDirectory();
    const auto category = parent == folder ? juce::String() : parent.getRelativePathFrom (folder);
    if (onBeforeSave) onBeforeSave();
    const auto name = currentName();
    const bool ok = file.replaceWithText (xmlFor (name, category, capture (StoreReason::UserPreset)));
    if (ok) setCurrent (name, slots[cur].key, live());
    if (onAfterStore) onAfterStore (StoreInfo { StoreReason::UserPreset, ok, name, file });
    return ok;
}

bool PresetManager::renameCurrent (const juce::String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty() || ! currentIsUserPreset()) return false;
    const juce::File file (slots[cur].key.substring (2));
    const auto dest = file.getSiblingFile (juce::File::createLegalFileName (name) + kExtension);
    if (dest.exists() && dest != file) return false;
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;
    xml->setAttribute ("name", name);
    if (! xml->writeTo (dest)) return false;
    if (dest != file) file.deleteFile();
    refresh();
    Entry e; e.file = dest;
    setCurrent (name, e.key(), slots[cur].reference);
    return true;
}

bool PresetManager::deleteCurrent()
{
    if (! currentIsUserPreset()) return false;
    const juce::File file (slots[cur].key.substring (2));
    if (! file.moveToTrash() && ! file.deleteFile()) return false;
    refresh();
    setCurrent (slots[cur].name, {}, slots[cur].reference);
    return true;
}

juce::String PresetManager::currentName() const
{
    const juce::ScopedLock sl (lock);
    return slots[cur].name;
}

int PresetManager::currentIndex() const
{
    const juce::ScopedLock sl (lock);
    const auto& k = slots[cur].key;
    if (k.isEmpty()) return -1;
    for (int i = 0; i < list.size(); ++i)
        if (list.getReference (i).key() == k) return i;
    return -1;
}

bool PresetManager::sameValues (const juce::Array<juce::RangedAudioParameter*>& ps, const Values& a, const Values& b)
{
    for (auto* p : ps)
    {
        const auto& id = p->getParameterID();
        const float def = p->convertFrom0to1 (p->getDefaultValue());
        const auto ia = a.find (id), ib = b.find (id);
        const float va = ia != a.end() ? ia->second : def, vb = ib != b.end() ? ib->second : def;
        if (std::abs (p->convertTo0to1 (va) - p->convertTo0to1 (vb)) > 1.0e-5f) return false;
    }
    return true;
}

bool PresetManager::isModified() const
{
    Values ref;
    {
        const juce::ScopedLock sl (lock);
        ref = slots[cur].reference;
    }
    return ! sameValues (params, live(), ref);
}

void PresetManager::selectSlot (int s)
{
    s = juce::jlimit (0, 1, s);
    if (s == cur) return;
    const Values leaving = capture (StoreReason::SlotCapture);
    Values target;
    {
        const juce::ScopedLock sl (lock);
        slots[cur].values = leaving;
        slots[cur].used = true;
        if (! slots[s].used) slots[s] = slots[cur];        // first visit: the other slot starts as a copy
        target = slots[s].values;
        cur = s;
    }
    beginTransaction (s == 0 ? RecallReason::SlotA : RecallReason::SlotB, s == 0 ? "A" : "B", target);
    apply (target);
    endTransaction();
    sendChangeMessage();
}

void PresetManager::copyToOtherSlot()
{
    const Values v = capture (StoreReason::SlotCopy);
    int other = 0;
    {
        const juce::ScopedLock sl (lock);
        slots[cur].values = v;
        slots[1 - cur] = slots[cur];
        slots[1 - cur].used = true;
        other = 1 - cur;
    }
    if (onAfterStore) onAfterStore (StoreInfo { StoreReason::SlotCopy, true, other == 0 ? "A" : "B", {} });
    sendChangeMessage();
}

juce::ValueTree PresetManager::saveState() const
{
    const Values liveNow = capture (StoreReason::Session);
    const juce::ScopedLock sl (lock);
    juce::ValueTree t (kStateTag);
    t.setProperty ("slot", cur, nullptr);
    auto values = [] (const juce::Identifier& tag, const Values& v)
    {
        juce::ValueTree c (tag);
        for (const auto& kv : v)
        {
            juce::ValueTree p ("P");
            p.setProperty ("id", kv.first, nullptr);
            p.setProperty ("v", kv.second, nullptr);
            c.appendChild (p, nullptr);
        }
        return c;
    };
    for (int k = 0; k < 2; ++k)
    {
        const auto& s = slots[k];
        juce::ValueTree c ("SLOT");
        c.setProperty ("index", k, nullptr);
        c.setProperty ("name", s.name, nullptr);
        c.setProperty ("key", s.key, nullptr);
        c.setProperty ("used", s.used, nullptr);
        c.appendChild (values ("VALUES", k == cur ? liveNow : s.values), nullptr);
        c.appendChild (values ("REFERENCE", s.reference), nullptr);
        t.appendChild (c, nullptr);
    }
    return t;
}

void PresetManager::resetSlots()
{
    {
        const juce::ScopedLock sl (lock);
        slots[0] = Slot();
        slots[1] = Slot();
        slots[0].reference = defaults();
        slots[0].used = true;
        cur = 0;
    }
    sendChangeMessage();
}

void PresetManager::restoreState (const juce::ValueTree& t)
{
    if (! t.hasType (kStateTag)) return;
    auto read = [] (const juce::ValueTree& c)
    {
        Values v;
        for (const auto& p : c) v[p["id"].toString()] = (float) (double) p["v"];
        return v;
    };
    {
        const juce::ScopedLock sl (lock);
        for (const auto& c : t)
        {
            if (! c.hasType ("SLOT")) continue;
            const int k = juce::jlimit (0, 1, (int) c["index"]);
            auto& s = slots[k];
            s.name = c["name"].toString();
            s.key = c["key"].toString();
            s.used = (bool) c["used"];
            s.values = read (c.getChildWithName ("VALUES"));
            s.reference = read (c.getChildWithName ("REFERENCE"));
        }
        cur = juce::jlimit (0, 1, (int) t["slot"]);
    }
    sendChangeMessage();
}
} // namespace core396
