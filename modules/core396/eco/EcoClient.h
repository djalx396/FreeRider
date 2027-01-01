// EcoClient: one 396 plug-in instance on the Ecosystem Bus (EcoBus.h, layout v1).
//   keys      1-24 channels, 25-30 bus keys A B C D E V, 31 = ECO MIX (A + B + C + D + E + V, read side only)
//   sending   up to two keys at once (the instance's BUS and its SEND channel); slots are claimed, re-keyed and
//             kept alive from the message thread (service(), about 50 Hz), written from the audio thread
//   names     the shared channel names, saved with the session in Free Rider's format ("ECO": n1..n24 + edited),
//             newest edit wins
#pragma once

namespace core396
{
namespace ecokey
{
constexpr int kChannels = ::eco::kNumChannels;            // 24
constexpr int kBusFirst = ::eco::kBusKeyFirst;            // 25
constexpr int kBuses = ::eco::kNumBusKeys;                // 6: A B C D E V
constexpr int kEcoMix = ::eco::kNumKeys + 1;              // 31
inline bool isChannel (int k) { return k >= 1 && k <= kChannels; }
inline bool isBus (int k) { return k >= kBusFirst && k < kBusFirst + kBuses; }
inline const char* busLetter (int b) { return ::eco::busKeyName (kBusFirst + b); }   // b = 0..5
}

class EcoClient
{
public:
    EcoClient();
    ~EcoClient();
    bool connected() const { return bus != nullptr; }
    uint64_t instanceId() const { return id; }

    void prepare (int maxBlock);                           // message thread: buffers
    // message thread, ~50 Hz: claim / re-key / release the sending slots, heartbeat, refresh the names
    void service (int busKey, int sendChannel, double sampleRate);

    // ---- audio thread
    void write (int which, int64_t pos, const double* const* x, int numCh, int n) noexcept;   // which 0 = bus, 1 = send
    struct Result { int senders = 0, missing = 0; };
    Result read (int key, int64_t pos, int n, int rate, double* const* out) noexcept;          // 2 channels, overwritten

    // ---- message thread
    int sendersOn (int key) const;                         // live senders (not counting this instance)
    juce::String channelName (int ch) const;               // "" = not named
    juce::String keyName (int key) const;                  // "Input", "03 Kick", "Bus A", "ECO MIX"
    void renameChannel (int ch, const juce::String& name);
    void saveNames (juce::ValueTree& state) const;         // adds the "ECO" child
    void restoreNames (const juce::ValueTree& state);      // offers a saved table (wins if newer)

private:
    void syncNames();
    ::eco::Shared* bus = nullptr;
    uint64_t id = 0;
    ::eco::Sender senders[2];
    std::atomic<int> activeKey[2] { { 0 }, { 0 } };
    std::vector<float> fl, fr, tl, tr;
    juce::CriticalSection namesLock;
    char names[::eco::kNumChannels][::eco::kNameLen] {};
    int64_t namesEdited = 0;
    int tick = 0;
};
} // namespace core396
