// 396 Core Parameter Linking: optional master / follower relationships between a plug-in's own parameters
// (channel link on a stereo compressor, linked modules, M/S pairs ...). The Core understands the relationships, never
// what the parameters mean. Full description, precedence rules and examples: docs/PARAMETER_LINKING.md.
//
// The four values of a linked parameter, kept apart on purpose:
//   raw        the hosted parameter's own value (what automation, the editor, presets and the host write and save)
//   effective  what the DSP uses this block: resolve() works it out on the audio thread from the raw values alone,
//              once per block, master sampled once and reused for every follower
//   displayed  what a control shows: the effective value (or, before the audio thread has seen a change, the value
//              it will use), worked out on the message thread
//   saved      the raw values (the APVTS state) plus a small LINKS396 child: which followers keep a value of their own
//              and which, so a session reopens playing exactly what was saved
// Correct audio never waits for the editor, a timer, the message thread or the host mirroring a value.
//
// Use (a CoreProcessor plug-in; any other APVTS processor drives a ParameterLinks itself, see the docs):
//   in the constructor:   auto& g = addLinkGroup (LinkGroupConfig { "Channel link", "link" }.linkSets (ch1Ids, ch2Ids));
//                         hThr2 = parameterLinks()->handle ("thr2");
//   in Engine::update():  thr2 = links->value (hThr2);                // the Core resolved the links for this block
//   in the editor:        LinkedSliderAttachment, LinkButtonAttachment (LinkAttachments.h), or the queries below
#pragma once

namespace core396
{
// ---- policies (see docs/PARAMETER_LINKING.md for the exact rules)
enum class LinkMode { Absolute };                            // the follower uses the master's value. Reserved for later:
                                                             // relative, offset-preserving, bidirectional, last touched,
                                                             // inverse, custom mapping
enum class ValueMapping
{
    SameDomain,       // the same real value; only between parameters of identical type and range (checked)
    Normalised        // through the 0..1 domain with each parameter's own range, skew and steps (explicit opt-in)
};
enum class UnlinkPolicy
{
    KeepLastEffective,    // on unlink a follower keeps playing the last value it followed (the master's at that moment)
    RestoreIndependent    // on unlink a follower returns to its own value (which one: FollowerAutomation)
};
enum class FollowerAutomation
{
    MasterWins,               // while linked, changes arriving on a follower (automation) are ignored: RestoreIndependent
                              // returns to the value the follower had when linking began
    FollowerAutomationStored  // while linked, changes arriving on a follower are kept as its own value without reaching
                              // the DSP: RestoreIndependent returns to the latest of them. Only with RestoreIndependent.
};
enum class FollowerEditing
{
    ReadOnly,       // while linked a follower's control can't be edited (isEditable() false)
    EditsMaster     // while linked, editing a follower's control edits its master (editTarget())
};
enum class LinkRestore
{
    SavedLinkState,         // a session restores the followers' kept values too (the LINKS396 child)
    ParameterValuesOnly     // a session restores the raw values only (a follower that kept a value plays its own value)
};

// ---- which values of the link switch mean "linked". Tested on the audio thread with the switch's real value
// (a bool's 0 / 1, a choice's index, an int, a float in its own units).
struct LinkEnable
{
    using Predicate = bool (*) (float realValue) noexcept;
    enum class Kind { AtLeastHalf, BelowHalf, Index, IndexSet, Between, Function };

    static LinkEnable whenOn()                       { LinkEnable e; e.kind = Kind::AtLeastHalf; return e; }   // a bool on (value >= 0.5)
    static LinkEnable whenOff()                      { LinkEnable e; e.kind = Kind::BelowHalf; return e; }     // reversed: linked while off
    static LinkEnable whenIndex (int index)          { LinkEnable e; e.kind = Kind::Index; e.lo = (float) index; return e; }
    static LinkEnable whenIndexIn (std::initializer_list<int> indices);                                        // 0..63
    static LinkEnable whenBetween (float lo, float hi) { LinkEnable e; e.kind = Kind::Between; e.lo = lo; e.hi = hi; return e; }
    static LinkEnable when (Predicate realTimeSafe)  { LinkEnable e; e.kind = Kind::Function; e.fn = realTimeSafe; return e; }
    // the values setLinked() writes to the switch. Default: found from the rule and the switch's own steps.
    LinkEnable& writing (float linkedValue, float unlinkedValue) { hasWriteValues = true; onValue = linkedValue; offValue = unlinkedValue; return *this; }

    bool test (float real) const noexcept
    {
        switch (kind)
        {
            case Kind::AtLeastHalf: return real >= 0.5f;
            case Kind::BelowHalf:   return real < 0.5f;
            case Kind::Index:       return (int) std::lround (real) == (int) std::lround (lo);
            case Kind::IndexSet:    { const long i = std::lround (real); return i >= 0 && i < 64 && ((mask >> i) & 1u) != 0; }
            case Kind::Between:     return real >= lo && real <= hi;
            case Kind::Function:    return fn != nullptr && fn (real);
        }
        return false;
    }

    Kind kind = Kind::AtLeastHalf;
    float lo = 0.f, hi = 0.f;
    uint64_t mask = 0;
    Predicate fn = nullptr;
    bool hasWriteValues = false;
    float onValue = 1.f, offValue = 0.f;
};

// ---- one link group as the plug-in declares it
struct LinkGroupConfig
{
    LinkGroupConfig() = default;
    LinkGroupConfig (juce::String groupName, juce::String linkSwitchId) : name (std::move (groupName)), enableId (std::move (linkSwitchId)) {}

    juce::String name;                       // unique in the plug-in: diagnostics and the saved state use it
    juce::String enableId;                   // the link switch: any parameter of the plug-in
    LinkEnable enabledWhen = LinkEnable::whenOn();

    struct Pair { juce::String master, follower; std::optional<ValueMapping> mapping; };
    std::vector<Pair> pairs;                 // explicit: the Core never pairs parameters by their names
    juce::StringArray excluded;              // parameters that must never be linked (a mapping that names one is an error)

    LinkMode mode = LinkMode::Absolute;
    ValueMapping mapping = ValueMapping::SameDomain;      // for pairs that don't name their own
    bool strictChoiceNames = true;           // SameDomain between choices: the choice names must match too
    UnlinkPolicy unlink = UnlinkPolicy::KeepLastEffective;
    FollowerAutomation followerAutomation = FollowerAutomation::MasterWins;
    FollowerEditing followerEditing = FollowerEditing::ReadOnly;
    LinkRestore restore = LinkRestore::SavedLinkState;
    bool syncFollowersToHost = true;         // write a kept value into the follower's own parameter (message thread), so
                                             // the host, the editor and a saved session show what plays
    bool syncWithGestures = false;           // wrap that write in a change gesture (some hosts record only gestures)

    LinkGroupConfig& link (const juce::String& masterId, const juce::String& followerId)                { pairs.push_back ({ masterId, followerId, {} }); return *this; }
    LinkGroupConfig& link (const juce::String& masterId, const juce::String& followerId, ValueMapping m) { pairs.push_back ({ masterId, followerId, m }); return *this; }
    // pairs by position: masters[i] -> followers[i]. One master set may be linked to several follower sets.
    LinkGroupConfig& linkSets (const juce::StringArray& masters, const juce::StringArray& followers);
    LinkGroupConfig& exclude (const juce::String& id) { excluded.addIfNotAlreadyThere (id); return *this; }
    LinkGroupConfig& withEnable (LinkEnable e)      { enabledWhen = e; return *this; }
    LinkGroupConfig& withUnlink (UnlinkPolicy u, FollowerAutomation a = FollowerAutomation::MasterWins) { unlink = u; followerAutomation = a; return *this; }
    LinkGroupConfig& withEditing (FollowerEditing e) { followerEditing = e; return *this; }
    LinkGroupConfig& withMapping (ValueMapping m)   { mapping = m; return *this; }
    LinkGroupConfig& withRestore (LinkRestore r)    { restore = r; return *this; }

    bool setsMismatch = false;               // set by linkSets() when the lists differ in length (reported by addGroup)
};

class ParameterLinks;

// ---- a registered group (owned by ParameterLinks)
class ParameterLinkGroup
{
public:
    const juce::String& name() const noexcept          { return cfg.name; }
    const LinkGroupConfig& config() const noexcept     { return cfg; }
    bool isValid() const noexcept;                      // false: the plug-in's links were rejected (see diagnostics())

    // ---- message thread
    bool isLinked() const;                              // the link switch as it stands now
    // The user's link switch (an editor's LINK button). A gesture on the switch; on unlink the followers keep exactly
    // what they show at this moment (also when the host is not processing audio), and, with syncFollowersToHost,
    // their own parameters are set to it at once.
    void setLinked (bool shouldBeLinked);
    juce::RangedAudioParameter* linkSwitch() const;     // the switch parameter (nullptr if it doesn't exist)
    bool meansLinked (float switchRealValue) const;     // the rule, as resolved (LinkEnable::test)

private:
    friend class ParameterLinks;
    bool hasSlot() const noexcept;
    ParameterLinkGroup (ParameterLinks& o, int i, LinkGroupConfig c) : owner (o), index (i), cfg (std::move (c)) {}
    ParameterLinks& owner;
    int index;
    LinkGroupConfig cfg;
};

//==============================================================================
class ParameterLinks : public juce::ChangeBroadcaster,
                       private juce::AudioProcessorParameter::Listener
{
public:
    explicit ParameterLinks (juce::AudioProcessorValueTreeState&);
    ~ParameterLinks() override;

    // ---- set-up: message thread, in the processor's constructor (before processing starts)
    ParameterLinkGroup& addGroup (LinkGroupConfig);     // checked at once: problems go to diagnostics()
    void freeze() noexcept                              { frozen = true; }   // no more groups (prepareToPlay)
    bool isValid() const noexcept                       { return problems.isEmpty(); }
    // every problem found (empty = fine). With any problem the links are not used at all: every parameter plays its
    // own value, and a debug build stops at a jassert.
    const juce::StringArray& diagnostics() const noexcept { return problems; }
    // groups refused because they were added after processing started (the links that exist keep working)
    const juce::StringArray& lateDiagnostics() const noexcept { return lateProblems; }
    int numGroups() const noexcept                      { return (int) groups.size(); }
    ParameterLinkGroup& group (int i)                   { return *faces[(size_t) i]; }
    ParameterLinkGroup* findGroup (const juce::String& name) const;

    // ---- the DSP: audio thread
    struct Handle { int index = -1; bool isValid() const noexcept { return index >= 0; } };
    Handle handle (const juce::String& parameterId) const;   // set-up time; any parameter in a group (or its switch)
    void resolve() noexcept;                                  // once per block before value(): CoreProcessor does it
    float value (Handle h) const noexcept                     { return h.index >= 0 && h.index < (int) params.size() ? params[(size_t) h.index].eff : 0.f; }
    bool followingNow (Handle h) const noexcept;              // this block: the parameter follows its master

    // ---- the editor: message thread
    bool contains (const juce::String& id) const            { return indexOf (id) >= 0; }
    bool isFollower (const juce::String& id) const;          // declared as a follower (whether linked now or not)
    bool isFollowing (const juce::String& id) const;         // the switch says linked: the control shows its master
    bool isEditable (const juce::String& id) const;          // false: a following follower under FollowerEditing::ReadOnly
    juce::String editTarget (const juce::String& id) const;  // the parameter an edit of this control should change
    float displayValue (const juce::String& id) const;       // real units of the parameter itself
    float displayValueNormalised (const juce::String& id) const;
    juce::String displayText (const juce::String& id, int maxLength = 64) const;
    ParameterLinkGroup* groupOf (const juce::String& id) const;   // the group a follower (or a switch) belongs to
    juce::StringArray dependsOn (const juce::String& id) const;   // what can change its display: itself, its masters
                                                                  // up the chain, their switches
    juce::RangedAudioParameter* parameter (const juce::String& id) const { return state.getParameter (id); }
    // A change message (juce::ChangeBroadcaster) comes after anything an editor shows may have changed: a switch, a
    // master, a kept value the audio thread started using. Sent from service().

    // ---- host side: message thread
    void service();                                     // ~50 Hz (CoreProcessor's timer): sync followers, notify editors
    // A recall transaction (preset, Init, A/B, session) sets every value at once: no unlink inside it keeps anything,
    // and afterwards every follower starts from its recalled value. PresetManager and CoreProcessor call these.
    void beginRecall();
    void endRecall();
    bool isRecalling() const noexcept                   { return recallDepth.load (std::memory_order_acquire) > 0; }
    static constexpr const char* kStateTag = "LINKS396";
    juce::ValueTree saveState() const;                  // any non-audio thread
    void restoreState (const juce::ValueTree&);         // between beginRecall() and endRecall()
    // a preset or A/B snapshot: followers that keep a value play it rather than their own parameter: put it in
    void projectHeldValues (std::map<juce::String, float>& values) const;

    // ---- tests and diagnostics
    enum FollowerState { kFollowing = 0, kKept = 1, kOwn = 2 };
    int publishedState (const juce::String& followerId) const;    // as the audio thread last published it, -1 if none
    uint32_t publishedVersion() const noexcept          { return published.sequence(); }

private:
    friend class ParameterLinkGroup;
    enum class Kind { Float, Int, Bool, Choice, Other };
    struct Param
    {
        juce::RangedAudioParameter* p = nullptr;
        std::atomic<float>* raw = nullptr;
        juce::String id;
        Kind kind = Kind::Other;
        bool discrete = false;
        float tol = 0.f;                        // "the same value" for this parameter (a round trip through 0..1)
        int procIndex = -1;                     // the processor's index for this parameter
        int pair = -1;                          // the pair that has it as follower
        int switchOf = -1;                      // the group whose switch it is
        float sample = 0.f, eff = 0.f;          // audio thread: this block's raw and effective values
    };
    struct Pair
    {
        int master = -1, follower = -1, group = -1;
        ValueMapping mapping = ValueMapping::SameDomain;
        int depth = 0;                          // chains: masters resolve before their followers
        // audio thread
        int state = kOwn;
        float hold = 0.f, rawAtHold = 0.f, storedAtLink = 0.f, lastIn = 0.f, lastOut = 0.f;
        bool holdPending = false, haveLast = false;
        uint32_t releaseSeen = 0;
    };
    struct Group
    {
        ParameterLinkGroup* face = nullptr;
        int enable = -1;
        LinkEnable rule;
        std::vector<int> pairs;
        bool valid = true;
        // audio thread
        bool initialised = false, observedLinked = false;
        uint32_t epoch = 0, requestTaken = 0;
        // message thread -> audio thread: candidates from setLinked (false). [0] epoch they apply to, [1 + k] pair k
        std::unique_ptr<SnapshotBuffer> request;
        // message thread
        bool pendingActive = false; uint32_t pendingEpoch = 0; std::vector<float> pendingValues;
        std::vector<char> pendingReleased;      // the user grabbed that follower after the click
    };

    int indexOf (const juce::String& id) const;
    int addParam (const juce::String& id, juce::StringArray& errs);
    bool checkMapping (const Param& m, const Param& f, ValueMapping, bool strictNames, juce::String& why) const;
    void rebuild();
    float mapValue (const Pair&, float masterReal) const noexcept;
    float mapValueCached (Pair&, float masterReal) noexcept;
    void publish() noexcept;
    float rawNow (int param) const noexcept     { return params[(size_t) param].raw->load (std::memory_order_relaxed); }
    bool sameValue (const Param& p, float a, float b) const noexcept { return std::abs (a - b) <= p.tol; }
    void writeParam (int param, float real, bool gesture);
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int parameterIndex, bool starting) override;

    // message-thread view (msgLock held): what the audio thread published, and what it will do
    struct View { int state = kOwn; float value = 0.f; };
    void readPublished() const;                         // refreshes pubCopy when a consistent copy is available
    View project (int pair) const;
    float displayOf (int param) const;
    float storedProjection (int pair) const;
    bool linkedNow (const Group& g) const               { return g.rule.test (rawNow (g.enable)); }
    // published layout
    int pubGroup (int g) const noexcept                 { return 1 + 3 * g; }                 // initialised, linked, epoch
    int pubPair (int p) const noexcept                  { return 1 + 3 * (int) groups.size() + 5 * p; }   // state, hold, rawAtHold, stored, eff
    int pubSize() const noexcept                        { return pubPair ((int) pairs.size()); }
    // restore request layout: [0] resync it belongs to; per group [has record, linked]; per pair [state, hold, stored]
    int reqGroup (int g) const noexcept                 { return 1 + 2 * g; }
    int reqPair (int p) const noexcept                  { return 1 + 2 * (int) groups.size() + 3 * p; }
    int reqSize() const noexcept                        { return reqPair ((int) pairs.size()); }

    juce::AudioProcessorValueTreeState& state;
    std::vector<std::unique_ptr<ParameterLinkGroup>> faces, lateFaces;
    juce::StringArray lateProblems;
    std::vector<Group> groups;
    std::vector<Pair> pairs;
    std::vector<Param> params;
    std::vector<int> order;                             // pairs, masters before followers
    juce::StringArray problems;
    bool frozen = false;
    bool validLinks = true;                             // problems.isEmpty(), readable on the audio thread
    bool internalWrite = false;                         // message thread: our own writes are not user gestures

    // audio thread -> everyone
    SnapshotBuffer published;
    std::vector<float> lastPub, scratch;                // audio thread only
    // message thread -> audio thread
    std::unique_ptr<std::atomic<uint32_t>[]> releaseSerial;     // per pair: the user grabbed the follower's control
    std::atomic<int> recallDepth { 0 };
    std::atomic<uint32_t> resyncGen { 0 };
    SnapshotBuffer restoreRequest;
    uint32_t seenResync = 0;                            // audio thread
    std::vector<float> restoreScratch;                  // audio thread

    // message thread (and a host thread calling get/setStateInformation): serialised by msgLock. The audio thread
    // never takes it.
    mutable std::recursive_mutex msgLock;
    mutable std::vector<float> pubCopy, pubTmp;
    mutable bool pubValid = false;
    std::vector<float> pendingRestore;                  // records waiting for endRecall() (reqSize layout)
    bool pendingRestoreSet = false;
    uint32_t pendingRestoreGen = 0;                     // the resync the last restore belongs to (0 none)
    std::vector<uint32_t> reconciledEpoch;              // per pair: the hold already written into the parameter
    std::vector<float> lastRawSeen;                     // service(): what the editor was last told about
    uint32_t lastPubSeen = 0xffffffffu;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterLinks)
};
} // namespace core396
