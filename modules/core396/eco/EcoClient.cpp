namespace core396
{
EcoClient::EcoClient()
{
    bus = ::eco::attach();
    id = ::eco::newInstanceId (bus);
    syncNames();
}

EcoClient::~EcoClient()
{
    for (auto& s : senders) s.release();
}

void EcoClient::prepare (int maxBlock)
{
    const size_t n = (size_t) juce::jmax (16, maxBlock);
    fl.assign (n, 0.f); fr.assign (n, 0.f); tl.assign (n, 0.f); tr.assign (n, 0.f);
}

void EcoClient::service (int busKey, int sendChannel, double sampleRate)
{
    if (bus == nullptr) return;
    const int keys[2] = { ecokey::isBus (busKey) ? busKey : 0, ecokey::isChannel (sendChannel) ? sendChannel : 0 };
    const auto rate = (uint32_t) juce::roundToInt (sampleRate);
    for (int i = 0; i < 2; ++i)
    {
        auto& s = senders[i];
        if (keys[i] > 0)
        {
            if (! s.active()) s.claim (bus, id, rate);
            s.setRate (rate);
            s.setKey (keys[i]);
            s.heartbeat();
            activeKey[i] = s.active() ? keys[i] : 0;
        }
        else if (s.active()) { activeKey[i] = 0; s.release(); }
    }
    if (++tick >= 25) { tick = 0; syncNames(); }           // names every half second
}

void EcoClient::write (int which, int64_t pos, const double* const* x, int numCh, int n) noexcept
{
    auto& s = senders[which & 1];
    if (activeKey[which & 1].load (std::memory_order_relaxed) <= 0 || ! s.active() || (size_t) n > fl.size()) return;
    const double* L = x[0];
    const double* R = numCh > 1 ? x[1] : x[0];
    for (int i = 0; i < n; ++i) { fl[(size_t) i] = (float) L[i]; fr[(size_t) i] = (float) R[i]; }
    s.write (pos, fl.data(), fr.data(), n);
}

EcoClient::Result EcoClient::read (int key, int64_t pos, int n, int rate, double* const* out) noexcept
{
    Result r;
    for (int c = 0; c < 2; ++c) std::fill (out[c], out[c] + n, 0.0);
    if (bus == nullptr || key <= 0 || (size_t) n > tl.size()) return r;
    auto add = [&] (int k)
    {
        const auto res = ::eco::read (bus, k, pos, n, (uint32_t) rate, id, tl.data(), tr.data());
        r.senders += res.senders;
        r.missing += res.missing;
        for (int i = 0; i < n; ++i) { out[0][i] += tl[(size_t) i]; out[1][i] += tr[(size_t) i]; }
    };
    if (key == ecokey::kEcoMix) for (int b = 0; b < ecokey::kBuses; ++b) add (ecokey::kBusFirst + b);
    else add (key);
    return r;
}

int EcoClient::sendersOn (int key) const
{
    if (bus == nullptr || key <= 0) return 0;
    if (key == ecokey::kEcoMix)
    {
        int n = 0;
        for (int b = 0; b < ecokey::kBuses; ++b) n += ::eco::countSenders (bus, ecokey::kBusFirst + b, id);
        return n;
    }
    return ::eco::countSenders (bus, key, id);
}

void EcoClient::syncNames()
{
    if (bus == nullptr) return;
    char t[::eco::kNumChannels][::eco::kNameLen];
    const int64_t stamp = ::eco::readNames (bus, t);
    const juce::ScopedLock sl (namesLock);
    std::memcpy (names, t, sizeof (names));
    namesEdited = stamp;
}

juce::String EcoClient::channelName (int ch) const
{
    if (! ecokey::isChannel (ch)) return {};
    const juce::ScopedLock sl (namesLock);
    char t[::eco::kNameLen]; std::memcpy (t, names[ch - 1], sizeof (t)); t[::eco::kNameLen - 1] = 0;
    return juce::String::fromUTF8 (t);
}

juce::String EcoClient::keyName (int key) const
{
    if (key <= 0) return "Input";
    if (ecokey::isChannel (key))
    {
        const auto n = channelName (key);
        return juce::String (key).paddedLeft ('0', 2) + (n.isNotEmpty() ? " " + n : juce::String());
    }
    if (ecokey::isBus (key)) return juce::String ("Bus ") + ::eco::busKeyName (key);
    if (key == ecokey::kEcoMix) return "ECO MIX";
    return "?";
}

void EcoClient::renameChannel (int ch, const juce::String& name)
{
    if (! ecokey::isChannel (ch)) return;
    char buf[::eco::kNameLen] {};
    name.trim().copyToUTF8 (buf, (size_t) ::eco::kNameLen - 1);
    if (bus != nullptr) { ::eco::renameChannel (bus, ch, buf); syncNames(); }
    else
    {
        const juce::ScopedLock sl (namesLock);
        std::memcpy (names[ch - 1], buf, sizeof (buf));
        namesEdited = ::eco::wallMs();
    }
}

void EcoClient::saveNames (juce::ValueTree& state) const
{
    // Free Rider's format, so every Ecosystem plug-in reads every other one's names
    juce::ValueTree t ("ECO");
    const juce::ScopedLock sl (namesLock);
    for (int c = 0; c < ::eco::kNumChannels; ++c)
    {
        char n[::eco::kNameLen]; std::memcpy (n, names[c], sizeof (n)); n[::eco::kNameLen - 1] = 0;
        t.setProperty ("n" + juce::String (c + 1), juce::String::fromUTF8 (n), nullptr);
    }
    t.setProperty ("edited", juce::String ((juce::int64) namesEdited), nullptr);
    state.appendChild (t, nullptr);
}

void EcoClient::restoreNames (const juce::ValueTree& state)
{
    const auto t = state.getChildWithName ("ECO");
    if (! t.isValid()) return;
    char tab[::eco::kNumChannels][::eco::kNameLen] {};
    for (int c = 0; c < ::eco::kNumChannels; ++c)
        t.getProperty ("n" + juce::String (c + 1)).toString().copyToUTF8 (tab[c], (size_t) ::eco::kNameLen - 1);
    const int64_t stamp = t.getProperty ("edited").toString().getLargeIntValue();
    if (bus != nullptr) ::eco::offerNames (bus, tab, stamp);
    else if (stamp > namesEdited) { const juce::ScopedLock sl (namesLock); std::memcpy (names, tab, sizeof (names)); namesEdited = stamp; }
    syncNames();
}
} // namespace core396
