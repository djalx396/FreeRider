namespace core396
{
LinkEnable LinkEnable::whenIndexIn (std::initializer_list<int> indices)
{
    LinkEnable e; e.kind = Kind::IndexSet;
    for (int i : indices) if (i >= 0 && i < 64) e.mask |= (uint64_t) 1 << i;
    return e;
}

LinkGroupConfig& LinkGroupConfig::linkSets (const juce::StringArray& masters, const juce::StringArray& followers)
{
    if (masters.size() != followers.size()) setsMismatch = true;
    for (int i = 0; i < juce::jmin (masters.size(), followers.size()); ++i) link (masters[i], followers[i]);
    return *this;
}

bool ParameterLinkGroup::isValid() const noexcept   { return owner.isValid(); }
// a group refused because it came after processing started has no slot (index -1): it does nothing
bool ParameterLinkGroup::hasSlot() const noexcept   { return index >= 0 && index < (int) owner.groups.size(); }
juce::RangedAudioParameter* ParameterLinkGroup::linkSwitch() const
{
    if (! hasSlot()) return nullptr;
    const int e = owner.groups[(size_t) index].enable;
    return e >= 0 ? owner.params[(size_t) e].p : nullptr;
}
bool ParameterLinkGroup::meansLinked (float real) const { return hasSlot() && owner.groups[(size_t) index].rule.test (real); }
bool ParameterLinkGroup::isLinked() const           { return hasSlot() && owner.groups[(size_t) index].enable >= 0 && owner.linkedNow (owner.groups[(size_t) index]); }

// ------------------------------------------------------------------------------------------ the user's link switch
void ParameterLinkGroup::setLinked (bool shouldBeLinked)
{
    if (! hasSlot() || owner.groups[(size_t) index].enable < 0) return;
    auto& o = owner;
    auto& g = o.groups[(size_t) index];
    const auto& c = cfg;
    std::vector<std::pair<int, float>> sync;
    {
        const std::lock_guard<std::recursive_mutex> l (o.msgLock);
        if (shouldBeLinked == o.linkedNow (g)) return;
        g.pendingActive = false;
        if (! shouldBeLinked && o.isValid()
            && ! (c.unlink == UnlinkPolicy::RestoreIndependent && c.followerAutomation == FollowerAutomation::FollowerAutomationStored))
        {
            // what the followers show at this moment is what they keep: tell the audio thread before the switch moves
            o.readPublished();
            const int n = (int) g.pairs.size();
            g.pendingValues.assign ((size_t) n, 0.f);
            g.pendingReleased.assign ((size_t) n, 0);
            for (int k = 0; k < n; ++k)
            {
                const int pi = g.pairs[(size_t) k];
                const float v = c.unlink == UnlinkPolicy::KeepLastEffective ? o.project (pi).value : o.storedProjection (pi);
                g.pendingValues[(size_t) k] = v;
                if (c.syncFollowersToHost) sync.push_back ({ o.pairs[(size_t) pi].follower, v });
            }
            const bool audioSeesLinked = o.pubValid && o.pubCopy[(size_t) o.pubGroup (index) + 1] > 0.5f;
            g.pendingEpoch = audioSeesLinked ? (uint32_t) o.pubCopy[(size_t) o.pubGroup (index) + 2] : 0xffffffu;
            g.pendingActive = true;
            g.request->write ([&] (SnapshotBuffer& b)
            {
                b.set (0, (float) g.pendingEpoch);
                for (int k = 0; k < n; ++k)
                {
                    b.set (1 + 2 * k, g.pendingValues[(size_t) k]);
                    b.set (2 + 2 * k, (float) o.releaseSerial[(size_t) g.pairs[(size_t) k]].load (std::memory_order_acquire));
                }
            });
        }
    }
    // the switch: the user's gesture
    auto* sw = o.params[(size_t) g.enable].p;
    const float target = shouldBeLinked ? g.rule.onValue : g.rule.offValue;
    sw->beginChangeGesture();
    sw->setValueNotifyingHost (sw->convertTo0to1 (target));
    sw->endChangeGesture();
    // the followers' own parameters take what they keep (internal state reconciliation, not a user gesture)
    for (auto& s : sync)
        if (! o.sameValue (o.params[(size_t) s.first], o.rawNow (s.first), s.second))
            o.writeParam (s.first, s.second, c.syncWithGestures);
    o.sendChangeMessage();
}

//==============================================================================
ParameterLinks::ParameterLinks (juce::AudioProcessorValueTreeState& s) : state (s) {}

ParameterLinks::~ParameterLinks()
{
    for (auto& p : params)
        if (p.pair >= 0 && p.p != nullptr) p.p->removeListener (this);
}

ParameterLinkGroup* ParameterLinks::findGroup (const juce::String& name) const
{
    for (auto& f : faces) if (f->name() == name) return f.get();
    return nullptr;
}

int ParameterLinks::indexOf (const juce::String& id) const
{
    for (size_t i = 0; i < params.size(); ++i) if (params[i].id == id) return (int) i;
    return -1;
}

ParameterLinks::Handle ParameterLinks::handle (const juce::String& id) const { return { indexOf (id) }; }

bool ParameterLinks::followingNow (Handle h) const noexcept
{
    if (h.index < 0 || h.index >= (int) params.size()) return false;
    const int pi = params[(size_t) h.index].pair;
    return pi >= 0 && validLinks && pairs[(size_t) pi].state == kFollowing;
}

static juce::String kindName (int k)
{
    static const char* n[] = { "float", "int", "bool", "choice", "other" };
    return n[juce::jlimit (0, 4, k)];
}

int ParameterLinks::addParam (const juce::String& id, juce::StringArray& errs)
{
    if (const int i = indexOf (id); i >= 0) return i;
    auto* rp = state.getParameter (id);
    if (rp == nullptr) { errs.add ("parameter '" + id + "' does not exist"); return -1; }
    Param q;
    q.p = rp;
    q.raw = state.getRawParameterValue (id);
    q.id = id;
    q.procIndex = rp->getParameterIndex();
    if (dynamic_cast<juce::AudioParameterFloat*> (rp) != nullptr)       q.kind = Kind::Float;
    else if (dynamic_cast<juce::AudioParameterInt*> (rp) != nullptr)    q.kind = Kind::Int;
    else if (dynamic_cast<juce::AudioParameterBool*> (rp) != nullptr)   q.kind = Kind::Bool;
    else if (dynamic_cast<juce::AudioParameterChoice*> (rp) != nullptr) q.kind = Kind::Choice;
    else                                                                q.kind = Kind::Other;
    const auto& r = rp->getNormalisableRange();
    q.discrete = q.kind == Kind::Int || q.kind == Kind::Bool || q.kind == Kind::Choice;
    if (! (r.end > r.start)) errs.add ("parameter '" + id + "' has an empty range (" + juce::String (r.start) + " .. " + juce::String (r.end) + ")");
    q.tol = q.discrete ? 0.25f * juce::jmax (1.f, r.interval) : 1.0e-5f * juce::jmax (1.0e-12f, r.end - r.start);
    params.push_back (q);
    return (int) params.size() - 1;
}

bool ParameterLinks::checkMapping (const Param& m, const Param& f, ValueMapping map, bool strictNames, juce::String& why) const
{
    const auto& rm = m.p->getNormalisableRange();
    const auto& rf = f.p->getNormalisableRange();
    auto desc = [] (const juce::NormalisableRange<float>& r)
    {
        return juce::String (r.start) + " .. " + juce::String (r.end) + (r.interval > 0 ? ", step " + juce::String (r.interval) : juce::String())
               + (! juce::exactlyEqual (r.skew, 1.f) ? ", skew " + juce::String (r.skew) : juce::String());
    };
    if (map == ValueMapping::SameDomain)
    {
        if (m.kind != f.kind) { why = "SameDomain needs the same type, these are " + kindName ((int) m.kind) + " and " + kindName ((int) f.kind); return false; }
        if (! juce::exactlyEqual (rm.start, rf.start) || ! juce::exactlyEqual (rm.end, rf.end) || ! juce::exactlyEqual (rm.interval, rf.interval)
            || ! juce::exactlyEqual (rm.skew, rf.skew) || rm.symmetricSkew != rf.symmetricSkew)
        { why = "SameDomain needs the same range, these are " + desc (rm) + " and " + desc (rf) + " (use ValueMapping::Normalised to map between them)"; return false; }
        if (m.kind == Kind::Choice)
        {
            auto* a = dynamic_cast<juce::AudioParameterChoice*> (m.p);
            auto* b = dynamic_cast<juce::AudioParameterChoice*> (f.p);
            if (a->choices.size() != b->choices.size()) { why = "the choices differ in number"; return false; }
            if (strictNames && a->choices != b->choices)
            { why = "the choice names differ (" + a->choices.joinIntoString ("/") + " vs " + b->choices.joinIntoString ("/") + "); set strictChoiceNames false if they mean the same"; return false; }
        }
        if (m.p->getNumSteps() != f.p->getNumSteps()) { why = "the number of steps differs"; return false; }
        for (int i = 0; i <= 16; ++i)            // custom conversion functions: they must agree too
        {
            const float x = (float) i / 16.f;
            if (! juce::exactlyEqual (m.p->convertFrom0to1 (x), f.p->convertFrom0to1 (x))) { why = "the ranges look the same but convert values differently"; return false; }
        }
        return true;
    }
    if ((m.kind == Kind::Bool) != (f.kind == Kind::Bool)) { why = "a switch maps only to a switch"; return false; }
    if (m.discrete != f.discrete)
    { why = "no conversion policy between a stepped (" + kindName ((int) (m.discrete ? m.kind : f.kind)) + ") and a continuous parameter"; return false; }
    if (m.discrete && m.kind != f.kind) { why = "no conversion policy between " + kindName ((int) m.kind) + " and " + kindName ((int) f.kind); return false; }
    return true;
}

ParameterLinkGroup& ParameterLinks::addGroup (LinkGroupConfig c)
{
    if (frozen)
    {   // too late: the audio thread may be reading the links now, so nothing it reads is touched. The links that
        // exist keep working; this group does nothing (no slot).
        jassertfalse;                            // add link groups in the processor's constructor
        lateProblems.add ("link group '" + c.name + "': added after processing started (add groups in the processor's constructor); ignored");
        lateFaces.push_back (std::unique_ptr<ParameterLinkGroup> (new ParameterLinkGroup (*this, -1, std::move (c))));
        return *lateFaces.back();
    }
    const int gi = (int) groups.size();
    faces.push_back (std::unique_ptr<ParameterLinkGroup> (new ParameterLinkGroup (*this, gi, std::move (c))));
    auto& face = *faces.back();
    const auto& cfg = face.cfg;
    const juce::String where = "link group '" + cfg.name + "': ";
    juce::StringArray errs;
    auto fail = [&] (const juce::String& s) { errs.add (where + s); };

    if (cfg.name.isEmpty()) fail ("has no name (the saved state needs one)");
    for (int i = 0; i < gi; ++i) if (faces[(size_t) i]->name() == cfg.name && cfg.name.isNotEmpty()) fail ("a second group has the same name");
    if (cfg.setsMismatch) fail ("linkSets() got lists of different lengths");
    if (cfg.pairs.empty()) fail ("links nothing (no pairs)");
    if (cfg.unlink == UnlinkPolicy::KeepLastEffective && cfg.followerAutomation == FollowerAutomation::FollowerAutomationStored)
        fail ("KeepLastEffective with FollowerAutomationStored is ambiguous: KeepLastEffective never returns to a stored value "
              "(use FollowerAutomation::MasterWins, or UnlinkPolicy::RestoreIndependent)");

    Group g;
    g.face = &face;
    g.rule = cfg.enabledWhen;
    juce::StringArray localErrs;
    g.enable = cfg.enableId.isEmpty() ? -1 : addParam (cfg.enableId, localErrs);
    for (auto& e : localErrs) fail (e);
    if (cfg.enableId.isEmpty()) fail ("has no link switch");

    // the switch: the rule must be able to say both linked and unlinked; the values setLinked() writes
    if (g.enable >= 0)
    {
        auto& sw = params[(size_t) g.enable];
        if (sw.pair >= 0) fail ("its switch '" + sw.id + "' is a follower in another group");
        if (sw.switchOf >= 0 && sw.switchOf != gi) { /* two groups may share one switch */ }
        sw.switchOf = gi;
        std::vector<float> probe;
        const auto& r = sw.p->getNormalisableRange();
        if (sw.discrete) for (float v = r.start; v <= r.end + 1.0e-6f; v += juce::jmax (1.f, r.interval)) probe.push_back (v);
        else for (int i = 0; i <= 32; ++i) probe.push_back (sw.p->convertFrom0to1 ((float) i / 32.f));
        if (g.rule.hasWriteValues)
        {
            if (! g.rule.test (g.rule.onValue) || g.rule.test (g.rule.offValue))
                fail ("the switch values given to writing() don't match the rule (linked " + juce::String (g.rule.onValue) + ", unlinked " + juce::String (g.rule.offValue) + ")");
        }
        else
        {
            bool on = false, off = false;
            for (float v : probe)
            {
                if (! on && g.rule.test (v)) { g.rule.onValue = v; on = true; }
                if (! off && ! g.rule.test (v)) { g.rule.offValue = v; off = true; }
            }
            if (! on)  fail ("no value of its switch '" + sw.id + "' means linked");
            if (! off) fail ("no value of its switch '" + sw.id + "' means unlinked");
        }
    }

    // the pairs
    std::vector<int> newPairs;
    for (auto& pr : cfg.pairs)
    {
        localErrs.clear();
        const int m = addParam (pr.master, localErrs), f = addParam (pr.follower, localErrs);
        for (auto& e : localErrs) fail (e);
        if (m < 0 || f < 0) continue;
        const juce::String what = "'" + pr.master + "' -> '" + pr.follower + "': ";
        if (m == f) { fail (what + "a parameter can't follow itself"); continue; }
        if (cfg.excluded.contains (pr.master) || cfg.excluded.contains (pr.follower)) { fail (what + "names an excluded parameter"); continue; }
        if (params[(size_t) f].switchOf >= 0 || f == g.enable) { fail (what + "a link switch can't be a follower"); continue; }
        if (m == g.enable) { fail (what + "the group's own switch can't be a master"); continue; }
        if (params[(size_t) f].pair >= 0)
        {
            const auto& other = pairs[(size_t) params[(size_t) f].pair];
            fail (what + "'" + pr.follower + "' already follows '" + params[(size_t) other.master].id + "' (in group '"
                  + faces[(size_t) other.group]->name() + "'): a follower has one master");
            continue;
        }
        juce::String why;
        const auto mapping = pr.mapping.value_or (cfg.mapping);
        if (! checkMapping (params[(size_t) m], params[(size_t) f], mapping, cfg.strictChoiceNames, why)) { fail (what + why); continue; }
        Pair p; p.master = m; p.follower = f; p.group = gi; p.mapping = mapping;
        pairs.push_back (p);
        const int pi = (int) pairs.size() - 1;
        params[(size_t) f].pair = pi;
        newPairs.push_back (pi);
    }
    g.pairs = newPairs;

    // cycles: follow each follower's master chain (every follower has exactly one master)
    for (int pi : newPairs)
    {
        int at = pairs[(size_t) pi].master, steps = 0;
        while (params[(size_t) at].pair >= 0 && steps <= (int) pairs.size())
        {
            if (params[(size_t) at].pair == pi) { fail ("'" + params[(size_t) pairs[(size_t) pi].follower].id + "' follows itself through a cycle of links"); break; }
            at = pairs[(size_t) params[(size_t) at].pair].master; ++steps;
        }
    }

    g.request = std::make_unique<SnapshotBuffer> (1 + 2 * (int) g.pairs.size());
    groups.push_back (std::move (g));
    for (int pi : newPairs)
    {
        auto* fp = params[(size_t) pairs[(size_t) pi].follower].p;
        fp->addListener (this);                  // a user grabbing a follower's control lets a kept value go
    }
    problems.addArray (errs);
    validLinks = problems.isEmpty();
    jassert (validLinks);                        // see diagnostics(): the plug-in declared links the Core refuses
    rebuild();
    return face;
}

void ParameterLinks::rebuild()
{
    // depth: how many masters up a chain a follower sits; masters resolve before their followers
    for (auto& p : pairs)
    {
        int d = 0, at = p.master;
        while (params[(size_t) at].pair >= 0 && d <= (int) pairs.size()) { at = pairs[(size_t) params[(size_t) at].pair].master; ++d; }
        p.depth = d;
    }
    order.resize (pairs.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i;
    std::stable_sort (order.begin(), order.end(), [this] (int a, int b) { return pairs[(size_t) a].depth < pairs[(size_t) b].depth; });

    published.resize (pubSize());
    lastPub.assign ((size_t) pubSize(), std::numeric_limits<float>::quiet_NaN());
    pubCopy.assign ((size_t) pubSize(), 0.f);
    pubTmp.assign ((size_t) pubSize(), 0.f);
    pubValid = false;
    size_t maxReq = 1;
    for (auto& g : groups) maxReq = juce::jmax (maxReq, (size_t) (1 + 2 * g.pairs.size()));
    scratch.assign (maxReq, 0.f);
    restoreRequest.resize (reqSize());
    restoreScratch.assign ((size_t) reqSize(), 0.f);
    pendingRestore.assign ((size_t) reqSize(), 0.f);
    releaseSerial = std::make_unique<std::atomic<uint32_t>[]> (juce::jmax ((size_t) 1, pairs.size()));
    for (size_t i = 0; i < juce::jmax ((size_t) 1, pairs.size()); ++i) releaseSerial[i].store (0);
    reconciledEpoch.assign (pairs.size(), 0xffffffffu);
    lastRawSeen.assign (params.size(), std::numeric_limits<float>::quiet_NaN());
    for (auto& g : groups) { g.initialised = false; g.epoch = 0; g.requestTaken = 0; }
}

//==============================================================================
// audio thread
float ParameterLinks::mapValue (const Pair& p, float m) const noexcept
{
    if (p.mapping == ValueMapping::SameDomain) return m;
    const auto& M = params[(size_t) p.master];
    const auto& F = params[(size_t) p.follower];
    return F.p->convertFrom0to1 (M.p->convertTo0to1 (m));      // each parameter's own range, skew and steps
}

float ParameterLinks::mapValueCached (Pair& p, float m) noexcept
{
    if (p.mapping == ValueMapping::SameDomain) return m;
    if (p.haveLast && juce::exactlyEqual (m, p.lastIn)) return p.lastOut;          // the conversion runs only when the master moves
    p.lastIn = m; p.lastOut = mapValue (p, m); p.haveLast = true;
    return p.lastOut;
}

void ParameterLinks::resolve() noexcept
{
    // every parameter is read once: all values used in this block come from these samples
    for (auto& q : params) { q.sample = q.raw->load (std::memory_order_relaxed); q.eff = q.sample; }
    if (! validLinks || pairs.empty()) return;

    const bool recalling = recallDepth.load (std::memory_order_acquire) > 0;
    bool resync = false;
    const float* rec = nullptr;
    const uint32_t rg = resyncGen.load (std::memory_order_acquire);
    if (rg != seenResync && restoreRequest.tryRead (restoreScratch.data(), (int) restoreScratch.size()))
    {   // a recall finished: start every group again from the recalled values (and the saved kept values, if any)
        resync = true;
        seenResync = rg;
        if ((uint32_t) restoreScratch[0] == rg && rg != 0) rec = restoreScratch.data();
    }   // (tryRead fails only while a newer restore is being posted: then this happens at the next block)

    for (int gi = 0; gi < (int) groups.size(); ++gi)
    {
        auto& g = groups[(size_t) gi];
        const auto& cfg = g.face->cfg;
        const bool now = g.rule.test (params[(size_t) g.enable].sample);
        if (! g.initialised || resync)
        {
            const bool useRec = rec != nullptr && cfg.restore == LinkRestore::SavedLinkState
                                && rec[reqGroup (gi)] > 0.5f && (rec[reqGroup (gi) + 1] > 0.5f) == now;
            g.initialised = true; g.observedLinked = now; ++g.epoch;
            for (int pi : g.pairs)
            {
                auto& p = pairs[(size_t) pi];
                const float own = params[(size_t) p.follower].sample;
                p.holdPending = false;
                p.releaseSeen = releaseSerial[(size_t) pi].load (std::memory_order_acquire);
                p.storedAtLink = useRec && now ? rec[reqPair (pi) + 2] : own;
                if (now) p.state = kFollowing;
                else if (useRec && (int) rec[reqPair (pi)] == kKept)
                {
                    p.state = kKept; p.hold = rec[reqPair (pi) + 1]; p.rawAtHold = own;
                }
                else p.state = kOwn;
            }
            continue;
        }
        if (now == g.observedLinked) continue;

        const uint32_t before = g.epoch;
        ++g.epoch;
        g.observedLinked = now;
        if (now)
        {   // linking: the master is authoritative from this block; RestoreIndependent remembers the follower's value
            for (int pi : g.pairs)
            {
                auto& p = pairs[(size_t) pi];
                p.state = kFollowing; p.holdPending = false;
                p.storedAtLink = params[(size_t) p.follower].sample;
            }
            continue;
        }
        // unlinking. setLinked() may have posted the values the followers showed at the user's click
        const float* cand = nullptr;
        if (! recalling && g.request->sequence() != g.requestTaken)
        {
            uint32_t s = 0;
            if (g.request->tryRead (scratch.data(), 1 + 2 * (int) g.pairs.size(), &s))
            {
                g.requestTaken = s;
                if ((uint32_t) scratch[0] == before) cand = scratch.data() + 1;      // older posts are stale: dropped
            }
        }
        const bool ownAtOnce = recalling || (cfg.unlink == UnlinkPolicy::RestoreIndependent
                                             && cfg.followerAutomation == FollowerAutomation::FollowerAutomationStored);
        for (size_t k = 0; k < g.pairs.size(); ++k)
        {
            const int pi = g.pairs[k];
            auto& p = pairs[(size_t) pi];
            const float own = params[(size_t) p.follower].sample;
            p.holdPending = false;
            if (ownAtOnce) { p.state = kOwn; continue; }
            p.state = kKept;
            p.rawAtHold = own;
            if (cand != nullptr)
            {
                p.hold = cand[2 * k];
                p.releaseSeen = (uint32_t) cand[2 * k + 1];   // a grab after the click lets it go at once
            }
            else
            {
                p.releaseSeen = releaseSerial[(size_t) pi].load (std::memory_order_acquire);
                if (cfg.unlink == UnlinkPolicy::KeepLastEffective) p.holdPending = true;   // the master's value this block
                else p.hold = p.storedAtLink;
            }
        }
    }

    for (int pi : order)                     // masters first, so a chain uses this block's values all the way down
    {
        auto& p = pairs[(size_t) pi];
        auto& f = params[(size_t) p.follower];
        const float mapped = mapValueCached (p, params[(size_t) p.master].eff);
        if (p.state == kFollowing) { f.eff = mapped; continue; }
        if (p.state == kKept)
        {
            if (p.holdPending) { p.hold = mapped; p.holdPending = false; }
            // the kept value ends when the user grabs the control, or when the parameter moves to a new value: neither
            // the kept value (the sync landing) nor the value it had at the unlink (a stale value, an automation lane
            // re-sending it). A function of this block's values alone, whatever the message thread has done.
            const uint32_t rel = releaseSerial[(size_t) pi].load (std::memory_order_acquire);
            if (rel != p.releaseSeen || (! sameValue (f, f.sample, p.hold) && ! juce::exactlyEqual (f.sample, p.rawAtHold)))
            {
                p.releaseSeen = rel;
                p.state = kOwn;
                f.eff = f.sample;
            }
            else f.eff = p.hold;
            continue;
        }
        f.eff = f.sample;
    }
    publish();
}

void ParameterLinks::publish() noexcept
{
    float* v = lastPub.data();
    bool changed = false;
    auto put = [&] (int i, float x) { if (! juce::exactlyEqual (v[i], x)) { v[i] = x; changed = true; } };
    put (0, (float) seenResync);
    for (int gi = 0; gi < (int) groups.size(); ++gi)
    {
        const auto& g = groups[(size_t) gi];
        put (pubGroup (gi), g.initialised ? 1.f : 0.f);
        put (pubGroup (gi) + 1, g.observedLinked ? 1.f : 0.f);
        put (pubGroup (gi) + 2, (float) g.epoch);
    }
    for (int pi = 0; pi < (int) pairs.size(); ++pi)
    {
        const auto& p = pairs[(size_t) pi];
        const int b = pubPair (pi);
        put (b, (float) p.state);
        put (b + 1, p.hold);
        put (b + 2, p.rawAtHold);
        put (b + 3, p.storedAtLink);
        put (b + 4, params[(size_t) p.follower].eff);
    }
    if (changed)
        published.write ([&] (SnapshotBuffer& s) { for (int i = 0; i < pubSize(); ++i) s.set (i, v[i]); });
}

//==============================================================================
// the message-thread view (msgLock held)
void ParameterLinks::readPublished() const
{
    if (published.sequence() == 0) { pubValid = false; return; }      // the audio thread has not run yet
    if (published.tryRead (pubTmp.data(), (int) pubTmp.size())) { pubCopy = pubTmp; pubValid = true; }
    // else: being written this very moment: keep the previous copy (a few microseconds old)
}

float ParameterLinks::displayOf (int param) const
{
    const int pi = params[(size_t) param].pair;
    return pi >= 0 ? project (pi).value : rawNow (param);
}

float ParameterLinks::storedProjection (int pi) const
{
    const auto& p = pairs[(size_t) pi];
    if (pubValid && pubCopy[(size_t) pubGroup (p.group) + 1] > 0.5f) return pubCopy[(size_t) pubPair (pi) + 3];
    return rawNow (p.follower);              // the audio thread will remember it when it sees the link
}

ParameterLinks::View ParameterLinks::project (int pi) const
{
    const auto& p = pairs[(size_t) pi];
    const auto& g = groups[(size_t) p.group];
    const auto& cfg = g.face->cfg;
    const float own = rawNow (p.follower);
    if (! validLinks) return { kOwn, own };
    if (linkedNow (g)) return { kFollowing, mapValue (p, displayOf (p.master)) };

    // unlinked by the switch. Has the audio thread caught up with the last recall yet?
    const uint32_t rg = resyncGen.load (std::memory_order_acquire);
    const bool resyncPending = pubValid ? (uint32_t) pubCopy[0] != rg : rg != 0;
    if (resyncPending || ! pubValid)
    {
        if (pendingRestoreGen == rg && rg != 0 && cfg.restore == LinkRestore::SavedLinkState
            && pendingRestore[(size_t) reqGroup (p.group)] > 0.5f && pendingRestore[(size_t) reqGroup (p.group) + 1] < 0.5f
            && (int) pendingRestore[(size_t) reqPair (pi)] == kKept)
            return { kKept, pendingRestore[(size_t) reqPair (pi) + 1] };
        return { kOwn, own };                // the first block (or the recall) starts from the parameters' values
    }
    const int pg = pubGroup (p.group);
    if (pubCopy[(size_t) pg + 1] > 0.5f)
    {   // the audio thread still has it linked: the unlink happens at its next block
        if (g.pendingActive && g.pendingEpoch == (uint32_t) pubCopy[(size_t) pg + 2])
        {
            const auto k = (size_t) std::distance (g.pairs.begin(), std::find (g.pairs.begin(), g.pairs.end(), pi));
            if (k < g.pendingReleased.size() && g.pendingReleased[k] != 0) return { kOwn, own };
            return { kKept, g.pendingValues[k] };
        }
        if (cfg.unlink == UnlinkPolicy::KeepLastEffective) return { kKept, mapValue (p, displayOf (p.master)) };
        if (cfg.followerAutomation == FollowerAutomation::MasterWins) return { kKept, pubCopy[(size_t) pubPair (pi) + 3] };
        return { kOwn, own };
    }
    const int b = pubPair (pi);
    if ((int) pubCopy[(size_t) b] == kKept)
    {
        const float hold = pubCopy[(size_t) b + 1], rawAt = pubCopy[(size_t) b + 2];
        if (! sameValue (params[(size_t) p.follower], own, hold) && ! juce::exactlyEqual (own, rawAt)) return { kOwn, own };   // the next block lets it go
        return { kKept, hold };
    }
    return { kOwn, own };
}

bool ParameterLinks::isFollower (const juce::String& id) const
{
    const int i = indexOf (id);
    return i >= 0 && params[(size_t) i].pair >= 0;
}

bool ParameterLinks::isFollowing (const juce::String& id) const
{
    const int i = indexOf (id);
    if (i < 0 || params[(size_t) i].pair < 0 || ! validLinks) return false;
    return linkedNow (groups[(size_t) pairs[(size_t) params[(size_t) i].pair].group]);
}

bool ParameterLinks::isEditable (const juce::String& id) const
{
    if (! isFollowing (id)) return true;
    const auto& p = pairs[(size_t) params[(size_t) indexOf (id)].pair];
    return groups[(size_t) p.group].face->cfg.followerEditing == FollowerEditing::EditsMaster;
}

juce::String ParameterLinks::editTarget (const juce::String& id) const
{
    if (! isFollowing (id)) return id;
    const auto& p = pairs[(size_t) params[(size_t) indexOf (id)].pair];
    if (groups[(size_t) p.group].face->cfg.followerEditing != FollowerEditing::EditsMaster) return id;
    return editTarget (params[(size_t) p.master].id);     // a master that itself follows passes it on
}

float ParameterLinks::displayValue (const juce::String& id) const
{
    const int i = indexOf (id);
    if (i < 0)
    {
        auto* rp = state.getParameter (id);
        return rp != nullptr ? rp->convertFrom0to1 (rp->getValue()) : 0.f;
    }
    const std::lock_guard<std::recursive_mutex> l (msgLock);
    readPublished();
    return displayOf (i);
}

float ParameterLinks::displayValueNormalised (const juce::String& id) const
{
    auto* rp = state.getParameter (id);
    return rp != nullptr ? rp->convertTo0to1 (displayValue (id)) : 0.f;
}

juce::String ParameterLinks::displayText (const juce::String& id, int maxLength) const
{
    auto* rp = state.getParameter (id);
    return rp != nullptr ? rp->getText (displayValueNormalised (id), maxLength) : juce::String();
}

ParameterLinkGroup* ParameterLinks::groupOf (const juce::String& id) const
{
    const int i = indexOf (id);
    if (i < 0) return nullptr;
    if (params[(size_t) i].pair >= 0) return faces[(size_t) pairs[(size_t) params[(size_t) i].pair].group].get();
    if (params[(size_t) i].switchOf >= 0) return faces[(size_t) params[(size_t) i].switchOf].get();
    return nullptr;
}

juce::StringArray ParameterLinks::dependsOn (const juce::String& id) const
{
    juce::StringArray out { id };
    int i = indexOf (id), guard = 0;
    while (i >= 0 && params[(size_t) i].pair >= 0 && guard++ <= (int) pairs.size())
    {
        const auto& p = pairs[(size_t) params[(size_t) i].pair];
        const int sw = groups[(size_t) p.group].enable;
        if (sw >= 0) out.addIfNotAlreadyThere (params[(size_t) sw].id);
        out.addIfNotAlreadyThere (params[(size_t) p.master].id);
        i = p.master;
    }
    return out;
}

int ParameterLinks::publishedState (const juce::String& id) const
{
    const int i = indexOf (id);
    if (i < 0 || params[(size_t) i].pair < 0) return -1;
    const std::lock_guard<std::recursive_mutex> l (msgLock);
    readPublished();
    return pubValid ? (int) pubCopy[(size_t) pubPair (params[(size_t) i].pair)] : -1;
}

//==============================================================================
// host side
void ParameterLinks::writeParam (int param, float real, bool gesture)
{
    auto* rp = params[(size_t) param].p;
    const juce::ScopedValueSetter<bool> svs (internalWrite, true);
    if (gesture) rp->beginChangeGesture();
    rp->setValueNotifyingHost (rp->convertTo0to1 (real));
    if (gesture) rp->endChangeGesture();
}

void ParameterLinks::parameterGestureChanged (int procIndex, bool starting)
{
    if (! starting || internalWrite || ! validLinks) return;
    int pi = -1;
    for (auto& q : params) if (q.procIndex == procIndex && q.pair >= 0) { pi = q.pair; break; }
    if (pi < 0) return;
    float syncTo = 0.f;
    bool sync = false;
    {
        const std::lock_guard<std::recursive_mutex> l (msgLock);
        readPublished();
        const auto v = project (pi);
        if (v.state != kKept) return;
        auto& g = groups[(size_t) pairs[(size_t) pi].group];
        if (g.pendingActive)
            for (size_t k = 0; k < g.pairs.size(); ++k)
                if (g.pairs[k] == pi && k < g.pendingReleased.size()) g.pendingReleased[k] = 1;
        // the user takes the follower's own control: its parameter must hold what plays before it is let go
        const int f = pairs[(size_t) pi].follower;
        if (! sameValue (params[(size_t) f], rawNow (f), v.value)) { sync = true; syncTo = v.value; }
    }
    if (sync) writeParam (pairs[(size_t) pi].follower, syncTo, false);
    releaseSerial[(size_t) pi].fetch_add (1, std::memory_order_acq_rel);
    sendChangeMessage();
}

void ParameterLinks::service()
{
    if (params.empty()) return;
    std::vector<std::tuple<int, float, bool, float>> writes;      // follower, kept value, gesture, its stale value
    bool notify = false;
    {
        const std::lock_guard<std::recursive_mutex> l (msgLock);
        const uint32_t seq = published.sequence();
        readPublished();
        if (seq != lastPubSeen) { lastPubSeen = seq; notify = true; }
        for (size_t i = 0; i < params.size(); ++i)
        {
            const float r = rawNow ((int) i);
            if (! juce::exactlyEqual (r, lastRawSeen[i])) { lastRawSeen[i] = r; notify = true; }
        }
        if (validLinks && pubValid)
            for (int gi = 0; gi < (int) groups.size(); ++gi)
            {
                auto& g = groups[(size_t) gi];
                const int pg = pubGroup (gi);
                const auto ep = (uint32_t) pubCopy[(size_t) pg + 2];
                if (g.pendingActive && ep != g.pendingEpoch) g.pendingActive = false;     // taken (or overtaken)
                if (! g.face->cfg.syncFollowersToHost || pubCopy[(size_t) pg + 1] > 0.5f || linkedNow (g)) continue;
                for (int pi : g.pairs)
                {
                    const int b = pubPair (pi);
                    if ((int) pubCopy[(size_t) b] != kKept || reconciledEpoch[(size_t) pi] == ep) continue;
                    reconciledEpoch[(size_t) pi] = ep;               // once per unlink: never fights the host
                    const int f = pairs[(size_t) pi].follower;
                    const float hold = pubCopy[(size_t) b + 1], rawAtUnlink = pubCopy[(size_t) b + 2];
                    const float now = rawNow (f);
                    // only a parameter that still holds its stale value is synced: anything written since (automation
                    // that arrived after the audio thread published, the user) is left alone, and the audio thread lets
                    // it take over at its next block
                    if (! sameValue (params[(size_t) f], now, hold) && juce::exactlyEqual (now, rawAtUnlink))
                        writes.emplace_back (f, hold, g.face->cfg.syncWithGestures, rawAtUnlink);
                }
            }
    }
    for (auto& w : writes)
        if (juce::exactlyEqual (rawNow (std::get<0> (w)), std::get<3> (w)))   // checked again just before writing
            writeParam (std::get<0> (w), std::get<1> (w), std::get<2> (w));
    if (notify || ! writes.empty()) sendChangeMessage();
}

void ParameterLinks::beginRecall()
{
    recallDepth.fetch_add (1, std::memory_order_acq_rel);
}

void ParameterLinks::endRecall()
{
    const std::lock_guard<std::recursive_mutex> l (msgLock);
    if (recallDepth.load (std::memory_order_acquire) <= 0) { jassertfalse; return; }   // endRecall() without beginRecall()
    if (recallDepth.load (std::memory_order_acquire) == 1)
    {
        const uint32_t next = resyncGen.load (std::memory_order_acquire) + 1;
        if (pendingRestoreSet)
        {
            pendingRestore[0] = (float) next;
            pendingRestoreGen = next;
            pendingRestoreSet = false;
        }
        else pendingRestore[0] = 0.f;        // a recall without saved link data: everyone starts from the parameters
        restoreRequest.write ([&] (SnapshotBuffer& b) { for (int i = 0; i < reqSize(); ++i) b.set (i, pendingRestore[(size_t) i]); });
        if (juce::exactlyEqual (pendingRestore[0], 0.f)) pendingRestoreGen = 0;
        for (auto& g : groups) g.pendingActive = false;
        resyncGen.store (next, std::memory_order_release);
    }
    recallDepth.fetch_sub (1, std::memory_order_acq_rel);
}

juce::ValueTree ParameterLinks::saveState() const
{
    juce::ValueTree t (kStateTag);
    if (! validLinks) return t;
    const std::lock_guard<std::recursive_mutex> l (msgLock);
    readPublished();
    t.setProperty ("version", 1, nullptr);
    for (int gi = 0; gi < (int) groups.size(); ++gi)
    {
        const auto& g = groups[(size_t) gi];
        juce::ValueTree gt ("GROUP");
        gt.setProperty ("name", g.face->name(), nullptr);
        gt.setProperty ("linked", linkedNow (g), nullptr);
        for (int pi : g.pairs)
        {
            const auto v = project (pi);
            juce::ValueTree ft ("F");
            ft.setProperty ("id", params[(size_t) pairs[(size_t) pi].follower].id, nullptr);
            ft.setProperty ("state", v.state, nullptr);
            ft.setProperty ("value", v.value, nullptr);
            ft.setProperty ("stored", storedProjection (pi), nullptr);
            gt.appendChild (ft, nullptr);
        }
        t.appendChild (gt, nullptr);
    }
    return t;
}

void ParameterLinks::restoreState (const juce::ValueTree& t)
{
    const std::lock_guard<std::recursive_mutex> l (msgLock);
    std::fill (pendingRestore.begin(), pendingRestore.end(), 0.f);
    pendingRestoreSet = false;
    if (! t.hasType (kStateTag) || ! validLinks) return;
    for (const auto& gt : t)
    {
        if (! gt.hasType ("GROUP")) continue;
        auto* face = findGroup (gt["name"].toString());
        if (face == nullptr) continue;                     // a group this build doesn't have: ignored
        const int gi = face->index;
        pendingRestore[(size_t) reqGroup (gi)] = 1.f;
        pendingRestore[(size_t) reqGroup (gi) + 1] = (bool) gt["linked"] ? 1.f : 0.f;
        for (int pi : groups[(size_t) gi].pairs)
        {
            const auto ft = gt.getChildWithProperty ("id", params[(size_t) pairs[(size_t) pi].follower].id);
            if (! ft.isValid()) continue;
            pendingRestore[(size_t) reqPair (pi)] = (float) (int) ft["state"];
            pendingRestore[(size_t) reqPair (pi) + 1] = (float) (double) ft["value"];
            pendingRestore[(size_t) reqPair (pi) + 2] = (float) (double) ft["stored"];
        }
        pendingRestoreSet = true;
    }
}

void ParameterLinks::projectHeldValues (std::map<juce::String, float>& values) const
{
    if (! validLinks) return;
    const std::lock_guard<std::recursive_mutex> l (msgLock);
    readPublished();
    for (int pi = 0; pi < (int) pairs.size(); ++pi)
    {
        const auto& id = params[(size_t) pairs[(size_t) pi].follower].id;
        auto it = values.find (id);
        if (it == values.end()) continue;
        const auto v = project (pi);
        if (v.state == kKept) it->second = v.value;
    }
}
} // namespace core396
