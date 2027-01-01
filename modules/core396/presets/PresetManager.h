// PresetManager: factory and user presets plus the A/B slots, the same in every 396 plug-in.
//
//   Factory presets are built into the plug-in (the .396preset files in its Presets folder).
//   User presets are small XML files (.396preset) in
//       macOS    ~/Library/Audio/Presets/396/<plug-in>/
//       Windows  Documents\396\<plug-in>\Presets
//   Sub-folders there show as categories in the menu.
//   A and B each hold a full set of settings; both are saved with the session.
//   Presets and A/B leave alone: oversampling, render settings, PHASE, the meter view, power, and anything the
//   plug-in lists in Config::notInPresets (panel colour ...). Values are stored as real values (dB, %, choice index),
//   so a preset still loads if a later build changes a knob's range.
// Message thread only (restoreState may come from the host's thread; it only stores data).
//
// 0.6.0: the recall and store lifecycle (docs/PRESET_LIFECYCLE.md). Every operation that changes the live values at
// once (a factory or user preset, Init, A or B, a DAW session) is a recall transaction with a reason and a generation
// number; every operation that captures them (a user preset file, an A/B capture, a session) can be transformed on a
// temporary copy first. The 0.4 hooks onBeforeLoad / onBeforeSave are kept as they were.
#pragma once

namespace core396
{
struct FactoryPreset { juce::String name, category, xml; };

// a preset, an A/B slot or a recall as values: parameter ID -> real value (dB, %, choice index). A plug-in may add
// entries of its own (IDs that are not parameters): they are written to preset files and A/B slots, come back in
// RecallInfo::values, and are never applied to a parameter.
using PresetValues = std::map<juce::String, float>;

enum class RecallReason { FactoryPreset, UserPreset, Init, SlotA, SlotB, SessionRestore };
enum class StoreReason  { UserPreset, SlotCapture, SlotCopy, Session };

struct RecallInfo
{
    RecallReason reason;
    uint64_t generation;            // this recall's number (1, 2, 3 ...; see PresetManager::recallGeneration())
    juce::String name;              // the preset's name, "Init", "A" / "B", or "" for a session
    const PresetValues& values;     // what is applied: the preset's values (extra entries included); for A / B the
                                    // slot's values; for a session the saved parameter values plus the live slot's
                                    // extra entries
};

struct StoreInfo
{
    StoreReason reason;
    bool succeeded;                 // a user preset file: false when it could not be written (nothing else changed)
    juce::String name;              // a user preset's name, "A" / "B" for the slots, "" for a session
    juce::File file;                // a user preset's file
};

// collects the .396preset files that core396_add_presets() built into the plug-in
std::vector<FactoryPreset> factoryPresetsFromBinaryData (const char* const* names, int count,
                                                         const char* (*getNamedResource) (const char*, int&));

class PresetManager : public juce::ChangeBroadcaster
{
public:
    static constexpr const char* kExtension = ".396preset";
    struct Entry
    {
        juce::String name, category;      // category "" = top of the user folder
        bool factory = false;
        int factoryIndex = -1;
        juce::File file;                  // user presets
        juce::String key() const { return factory ? "F:" + category + "/" + name : "U:" + file.getFullPathName(); }
    };

    PresetManager (juce::AudioProcessorValueTreeState&, juce::String pluginName, std::vector<FactoryPreset> factory,
                   juce::StringArray notInPresets);

    // ---- the list (factory first, then user; each sorted by category and name)
    void refresh();
    const juce::Array<Entry>& entries() const { return list; }
    juce::File userFolder() const { return folder; }
    void setUserFolder (const juce::File& f) { folder = f; refresh(); }      // tests
    static juce::File defaultUserFolder (const juce::String& pluginName);

    // ---- hooks for the plug-in (message thread). onBeforeLoad: a preset or Init is about to be applied (load(),
    // loadInit(), the arrows); onBeforeSave: a user preset file is about to be written (saveAs(), saveCurrent()):
    // a change the hook makes to the parameters is in the file. Neither is called for A/B.
    // (Kept as in 0.4. onBeforeSave changes live parameters, also when the file then can't be written: a plug-in that
    // only wants to change what is saved should use transformPresetForSave instead.)
    std::function<void()> onBeforeLoad, onBeforeSave;

    // ---- the recall lifecycle (0.6.0). Called on the thread doing the recall: the message thread for presets, Init
    // and A/B; for SessionRestore the thread the host calls setStateInformation on (its main thread in VST3 and AU).
    // Never on the audio thread. Order: onBeforeRecall, the values are applied, onAfterRecall. isRecalling() is true
    // from before onBeforeRecall until onAfterRecall has returned, so a parameter listener can tell a recall from a
    // manual change. Each recall happens once: no callback is ever repeated for the same generation.
    std::function<void (const RecallInfo&)> onBeforeRecall, onAfterRecall;
    // ---- what is saved, changed on a temporary copy (0.6.0): a user preset file (UserPreset), the values an A/B slot
    // takes when it is left (SlotCapture) or copied (SlotCopy), the live slot's values in a session (Session). The live
    // parameters and the audio are never touched; a value the plug-in derives inside (an adaptive setting) can be
    // written instead of a knob's, or next to it under an ID of its own. Same threads as the recall callbacks.
    std::function<void (PresetValues& values, StoreReason)> transformPresetForSave;
    std::function<void (const StoreInfo&)> onAfterStore;      // after a user preset file was written (or not), a slot copy
    // the generation of the last recall (0 = none yet): any thread. A plug-in that queues work after a recall (a
    // callAsync) keeps the generation and drops the work if isCurrentRecall() says another recall came since.
    uint64_t recallGeneration() const noexcept         { return recallGen.current(); }
    bool isCurrentRecall (uint64_t g) const noexcept    { return recallGen.isCurrent (g); }
    bool isRecalling() const noexcept                   { return recalling.load (std::memory_order_acquire) > 0; }

    // ---- load
    bool load (int entryIndex);
    void loadInit();
    void step (int direction);                     // the arrows: previous (-1) / next (+1), wraps around
    // ---- save (user presets)
    bool userPresetExists (const juce::String& name) const;
    bool saveAs (const juce::String& name);        // overwrites a user preset of the same name
    bool currentIsUserPreset() const;
    bool saveCurrent();                            // overwrite the current user preset
    bool renameCurrent (const juce::String& newName);
    bool deleteCurrent();                          // to the bin / recycle bin

    // ---- what the panel shows
    juce::String currentName() const;
    int currentIndex() const;                      // in entries(), -1 when it is not in the list
    bool isModified() const;

    // ---- A/B
    int slot() const { return cur; }
    void selectSlot (int s);                       // the other slot's settings become live
    void copyToOtherSlot();                        // A>B (or B>A when B is live)

    // ---- session state
    juce::ValueTree saveState() const;
    void restoreState (const juce::ValueTree&);
    // A live with "Init" as its reference, B unused: what a new instance has. For a session that carries no A/B
    // data (saved by an older plug-in version), so nothing of an earlier session stays behind in the slots.
    void resetSlots();
    // a session restore as a recall transaction (CoreProcessor::setStateInformation): begin, restore everything, end
    void beginSessionRestore (const PresetValues& values);
    void endSessionRestore();
    PresetValues liveSlotValuesIn (const juce::ValueTree& presetState) const;   // the live slot's values in a saved state

    // ---- for CoreProcessor (parameter links): inside every recall, around the values; on every capture
    struct CoreHooks { std::function<void()> beginRecall, endRecall; std::function<void (PresetValues&)> project; };
    void setCoreHooks (CoreHooks h)                { core = std::move (h); }
    static constexpr const char* kStateTag = "PRESETS396";

    // ---- file format
    juce::String presetXml (const juce::String& name, const juce::String& category) const;
    juce::StringArray presetIds() const;           // the parameters presets and A/B cover

private:
    using Values = PresetValues;
    struct Slot { Values values, reference; juce::String name { "Init" }, key { "init" }; bool used = false; };

    Values live() const;
    Values defaults() const;
    Values capture (StoreReason) const;            // live(), the links' kept values, then the plug-in's transform
    juce::String xmlFor (const juce::String& name, const juce::String& category, const Values&) const;
    struct Transaction { RecallReason reason; juce::String name; Values values; uint64_t generation = 0; };
    void beginTransaction (RecallReason, const juce::String& name, Values);
    void endTransaction();
    std::deque<Transaction> active;                // recalls in progress (nested only if a callback starts one; a
                                                   // deque keeps the outer one's values where its callbacks see them)
    void apply (const Values&);                    // a parameter missing from the values goes to its default
    bool parseXml (const juce::String& xml, Values& out, juce::String* name = nullptr) const;
    void setCurrent (const juce::String& name, const juce::String& key, const Values& reference);
    static bool sameValues (const juce::Array<juce::RangedAudioParameter*>&, const Values& a, const Values& b);

    juce::AudioProcessorValueTreeState& apvts;
    juce::String plugin;
    std::vector<FactoryPreset> factory;
    juce::Array<juce::RangedAudioParameter*> params;
    juce::Array<Entry> list;
    juce::File folder;
    Slot slots[2];
    int cur = 0;
    juce::CriticalSection lock;
    Generation recallGen;
    std::atomic<int> recalling { 0 };
    CoreHooks core;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetManager)
};
} // namespace core396
