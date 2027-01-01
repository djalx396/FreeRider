// EcoSystem.h: the Ecosystem's System block and member directory (396 Core 0.8.0), layout S1.
//
// A second shared region next to the Ecosystem Bus (EcoBus.h, layout v1, unchanged), shared the same way:
// memory owned by the DAW process, its address in an environment variable tagged with the process id
// (ECOSYSTEM_SYS_V1), creation serialised by /tmp/ecosystem-sys-v1.lock (Windows: a named mutex, in
// EcoBusWindows.cpp). Older plug-ins never look at it, so they keep working beside new ones.
//
//   Control  written by The Core (one per project): ECO OS on/off and the session's REAL-TIME and RENDER
//            oversampling, kept alive by a heartbeat. A plug-in follows it only while the heartbeat is fresh, and
//            never changes its own parameters for it (override, not overwrite): when ECO OS goes off, The Core
//            is removed or stops, every plug-in is back on its own settings.
//            Bus overrides per bus A-V: profile, key-only (MUTE / SOLO), bypass. The plug-in that has that BUS
//            selected obeys them (also while it stands by because another plug-in sends the key).
//   Members  every 396 plug-in publishes who it is (name, version, Core version), what it sends and listens to,
//            its latency, the oversampling it runs and why, its gain reduction and profile names, from its 50 Hz
//            timer. The Core reads them for its strips, GR meters and Ecosystem map.
//
// Threading: everything here runs on the message thread (the Core's timer), except that the audio thread reads
// the few values CoreProcessor copies out of Control into its own atomics.
#pragma once

namespace eco
{
namespace sys
{
constexpr uint32_t kMagic    = 0x45435331u;   // "ECS1"
constexpr uint32_t kVersion  = 1;
constexpr int      kMembers  = 64;
constexpr int      kText     = 32;
constexpr int      kShort    = 16;
constexpr int      kProfiles = 3;
constexpr int      kBuses    = 6;             // A B C D E V

// how a member's oversampling is chosen right now (Member::osState)
enum OsState : uint32_t { kOwnSettings = 0, kOwnEco = 1, kTheCore = 2 };
// bus overrides (Control::busFlags)
enum BusFlag : uint32_t { kKeyOnly = 1u, kBypass = 2u };

struct Control
{
    std::atomic<uint64_t> owner;              // The Core's instance id (0 = no Core)
    std::atomic<int64_t>  heartbeatMs;        // steady clock; stale after kStaleMs (EcoBus.h)
    std::atomic<uint32_t> ecoOs;              // 1 = ECO OS on: every plug-in runs the two factors below
    std::atomic<uint32_t> rtFactor;           // 1 2 4 8: REAL-TIME (also what a plug-in's own ECO follows)
    std::atomic<uint32_t> renderFactor;       // 1 2 4 8: RENDER (offline)
    std::atomic<uint32_t> seq;                // +1 on every change
    std::atomic<int32_t>  busProfile[kBuses]; // -1 = no override, else profile 0..2
    std::atomic<uint32_t> busFlags[kBuses];   // kKeyOnly | kBypass
    std::atomic<uint32_t> reserved[32];
};

struct Member
{
    std::atomic<uint32_t> state;              // 0 free, 1 claimed
    std::atomic<uint64_t> owner;              // instance id (EcoClient::instanceId)
    std::atomic<int64_t>  heartbeatMs;
    std::atomic<uint32_t> seq;                // seqlock for the text: odd while being written
    char name[kText];                         // plug-in name, e.g. "396 Bus"
    char version[kShort];                     // plug-in version
    char core[kShort];                        // 396 Core version it is built on
    char profile[kProfiles][kShort];          // profile names ("" = none)
    std::atomic<int32_t>  sends;              // bus key it sends: 25-30 (A-V), 0 = none
    std::atomic<int32_t>  sendChannel;        // channel it sends: 1-24, 0 = none
    std::atomic<int32_t>  listens;            // its KEY: 0 input, 1-24, 25-30, 31 ECO MIX
    std::atomic<int32_t>  latency;            // samples reported to the host
    std::atomic<int32_t>  factor;             // oversampling it runs now (1 2 4 8)
    std::atomic<uint32_t> osState;            // OsState
    std::atomic<float>    grDb;               // gain reduction, dB (positive), the most since the last publish
    std::atomic<int32_t>  profileNow;         // -1 = none
    std::atomic<uint32_t> sampleRate;
    std::atomic<uint32_t> reserved[15];
};

struct Shared
{
    std::atomic<uint32_t> magic;
    uint32_t version;
    uint64_t size;
    Control control;
    Member members[kMembers];
};

static_assert (std::atomic<float>::is_always_lock_free, "EcoSystem needs lock-free float atomics");

//==============================================================================
#if defined (_WIN32)
Shared* attachWindows();   // EcoBusWindows.cpp
inline Shared* attach()
{
    static std::atomic<Shared*> cached { nullptr };
    if (auto* s = cached.load (std::memory_order_acquire)) return s;
    Shared* s = attachWindows();
    if (s != nullptr && (s->magic.load (std::memory_order_acquire) != kMagic || s->version != kVersion || s->size != sizeof (Shared)))
        s = nullptr;
    cached.store (s, std::memory_order_release);
    return s;
}
#else
inline Shared* attach()
{
    static std::atomic<Shared*> cached { nullptr };
    if (auto* s = cached.load (std::memory_order_acquire)) return s;
    static const char* kEnv = "ECOSYSTEM_SYS_V1";
    Shared* s = nullptr;
    const int lockFd = ::open ("/tmp/ecosystem-sys-v1.lock", O_RDWR | O_CREAT, 0666);
    if (lockFd >= 0) ::flock (lockFd, LOCK_EX);
    if (const char* env = std::getenv (kEnv))
    {
        long long pid = 0; unsigned long long addr = 0;
        if (std::sscanf (env, "%lld:%llx", &pid, &addr) == 2 && pid == (long long) ::getpid() && addr != 0)
            s = reinterpret_cast<Shared*> ((uintptr_t) addr);
    }
    if (s == nullptr)
    {
        void* m = ::mmap (nullptr, sizeof (Shared), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (m != MAP_FAILED)
        {
            s = static_cast<Shared*> (m);              // zero-filled by the OS
            s->version = kVersion;
            s->size = sizeof (Shared);
            for (auto& p : s->control.busProfile) p.store (-1);
            s->magic.store (kMagic, std::memory_order_release);
            char buf[64];
            std::snprintf (buf, sizeof (buf), "%lld:%llx", (long long) ::getpid(), (unsigned long long) (uintptr_t) s);
            ::setenv (kEnv, buf, 1);
        }
    }
    if (lockFd >= 0) { ::flock (lockFd, LOCK_UN); ::close (lockFd); }
    if (s != nullptr && (s->magic.load (std::memory_order_acquire) != kMagic || s->version != kVersion || s->size != sizeof (Shared)))
        s = nullptr;
    cached.store (s, std::memory_order_release);
    return s;
}
#endif

//==============================================================================
// What a plug-in reads from Control (message thread, ~50 Hz)
struct ControlView
{
    bool corePresent = false;    // a live Core (fresh heartbeat)
    bool ecoOs = false;          // ECO OS on (only with corePresent)
    int rtFactor = 0, renderFactor = 0;   // 0 = not given
    int busProfile[kBuses] { -1, -1, -1, -1, -1, -1 };
    uint32_t busFlags[kBuses] {};
};

inline ControlView readControl (Shared* s)
{
    ControlView v;
    if (s == nullptr) return v;
    const auto& c = s->control;
    if (c.owner.load() == 0 || nowMs() - c.heartbeatMs.load() > kStaleMs) return v;
    auto factor = [] (uint32_t f) { return (f == 1 || f == 2 || f == 4 || f == 8) ? (int) f : 0; };
    v.corePresent = true;
    v.rtFactor = factor (c.rtFactor.load());
    v.renderFactor = factor (c.renderFactor.load());
    v.ecoOs = c.ecoOs.load() != 0 && v.rtFactor > 0 && v.renderFactor > 0;
    for (int b = 0; b < kBuses; ++b)
    {
        const int p = c.busProfile[b].load();
        v.busProfile[b] = (p >= 0 && p < kProfiles) ? p : -1;
        v.busFlags[b] = c.busFlags[b].load() & (kKeyOnly | kBypass);
    }
    return v;
}

//==============================================================================
// The Core's side (and tests): one writer per project. claim() fails while another live Core holds it.
class ControlWriter
{
public:
    ~ControlWriter() { release(); }
    bool claim (Shared* s, uint64_t id)
    {
        bus = s; me = id;
        if (s == nullptr || id == 0) return false;
        auto& c = s->control;
        uint64_t cur = c.owner.load();
        if (cur == id) { c.heartbeatMs.store (nowMs()); return true; }
        if (cur != 0 && nowMs() - c.heartbeatMs.load() <= kStaleMs) return false;   // another Core is alive
        if (! c.owner.compare_exchange_strong (cur, id)) return false;
        c.heartbeatMs.store (nowMs());
        return true;
    }
    bool owns() const { return bus != nullptr && me != 0 && bus->control.owner.load() == me; }
    void set (bool ecoOs, int rtFactor, int renderFactor)
    {
        if (! owns()) return;
        auto& c = bus->control;
        c.rtFactor.store ((uint32_t) rtFactor);
        c.renderFactor.store ((uint32_t) renderFactor);
        c.ecoOs.store (ecoOs ? 1u : 0u);
        c.seq.fetch_add (1);
    }
    void setBus (int b, int profile, uint32_t flags)          // b 0..5 = A..V; profile -1 = the plug-in's own
    {
        if (! owns() || b < 0 || b >= kBuses) return;
        auto& c = bus->control;
        if (c.busProfile[b].load() == profile && c.busFlags[b].load() == flags) return;
        c.busProfile[b].store (profile);
        c.busFlags[b].store (flags);
        c.seq.fetch_add (1);
    }
    void heartbeat() { if (owns()) bus->control.heartbeatMs.store (nowMs()); }
    void release()
    {
        if (! owns()) return;
        auto& c = bus->control;
        c.ecoOs.store (0);
        for (int b = 0; b < kBuses; ++b) { c.busProfile[b].store (-1); c.busFlags[b].store (0); }
        c.seq.fetch_add (1);
        uint64_t cur = me;
        c.owner.compare_exchange_strong (cur, 0);
    }
private:
    Shared* bus = nullptr;
    uint64_t me = 0;
};

//==============================================================================
// A member's entry. publish() on the message thread (~50 Hz) claims a slot the first time.
struct MemberInfo
{
    const char* name = "";
    const char* version = "";
    const char* core = "";
    const char* profiles[kProfiles] { "", "", "" };
    int sends = 0, sendChannel = 0, listens = 0, latency = 0, factor = 1, profileNow = -1;
    uint32_t osState = kOwnSettings, sampleRate = 0;
    float grDb = 0.f;
};

class MemberSlot
{
public:
    ~MemberSlot() { release(); }
    bool publish (Shared* s, uint64_t id, const MemberInfo& m)
    {
        if (s == nullptr || id == 0) return false;
        if (slot < 0 || bus != s) { bus = s; slot = claim (s, id); }
        if (slot < 0) return false;
        Member& e = s->members[slot];
        if (textChanged (m))
        {
            const uint32_t a = e.seq.load();
            e.seq.store (a | 1u);
            std::atomic_thread_fence (std::memory_order_release);
            copy (e.name, m.name, kText); copy (e.version, m.version, kShort); copy (e.core, m.core, kShort);
            for (int p = 0; p < kProfiles; ++p) copy (e.profile[p], m.profiles[p], kShort);
            e.seq.store ((a | 1u) + 1u, std::memory_order_release);
        }
        e.sends.store (m.sends); e.sendChannel.store (m.sendChannel); e.listens.store (m.listens);
        e.latency.store (m.latency); e.factor.store (m.factor); e.osState.store (m.osState);
        e.grDb.store (m.grDb); e.profileNow.store (m.profileNow); e.sampleRate.store (m.sampleRate);
        e.heartbeatMs.store (nowMs());
        return true;
    }
    void release()
    {
        if (bus == nullptr || slot < 0) return;
        Member& e = bus->members[slot];
        e.owner.store (0);
        e.state.store (0, std::memory_order_release);
        slot = -1;
    }
    int index() const { return slot; }
private:
    static void copy (char* dst, const char* src, int n) { std::memset (dst, 0, (size_t) n); std::strncpy (dst, src != nullptr ? src : "", (size_t) n - 1); }
    bool textChanged (const MemberInfo& m)
    {
        std::string t = std::string (m.name) + '\x1f' + m.version + '\x1f' + m.core;
        for (auto* p : m.profiles) t += std::string ("\x1f") + (p != nullptr ? p : "");
        if (t == lastText) return false;
        lastText = t; return true;
    }
    static int claim (Shared* s, uint64_t id)
    {
        const int64_t now = nowMs();
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < kMembers; ++i)
            {
                Member& e = s->members[i];
                uint32_t expected = 0;
                bool got = pass == 0 && e.state.compare_exchange_strong (expected, 1u);
                if (! got && pass == 1)
                {
                    int64_t hb = e.heartbeatMs.load();
                    got = e.state.load() == 1u && now - hb > kReclaimMs && e.heartbeatMs.compare_exchange_strong (hb, now);
                }
                if (got)
                {
                    e.seq.store (0);
                    e.owner.store (id);
                    e.heartbeatMs.store (now);
                    return i;
                }
            }
        return -1;
    }
    Shared* bus = nullptr;
    int slot = -1;
    std::string lastText;
};

// Reading the directory (The Core, tests): copies every live member.
struct MemberCopy
{
    uint64_t owner = 0;
    char name[kText] {}, version[kShort] {}, core[kShort] {}, profile[kProfiles][kShort] {};
    int sends = 0, sendChannel = 0, listens = 0, latency = 0, factor = 1, profileNow = -1;
    uint32_t osState = 0, sampleRate = 0;
    float grDb = 0.f;
};

inline int readMembers (Shared* s, MemberCopy* out, int maxOut)
{
    if (s == nullptr) return 0;
    int n = 0; const int64_t now = nowMs();
    for (int i = 0; i < kMembers && n < maxOut; ++i)
    {
        Member& e = s->members[i];
        if (e.state.load (std::memory_order_acquire) != 1u || now - e.heartbeatMs.load() > kStaleMs) continue;
        MemberCopy& m = out[n];
        bool ok = false;
        for (int attempt = 0; attempt < 100 && ! ok; ++attempt)
        {
            const uint32_t a = e.seq.load (std::memory_order_acquire);
            if (a & 1u) continue;
            std::memcpy (m.name, e.name, kText); std::memcpy (m.version, e.version, kShort); std::memcpy (m.core, e.core, kShort);
            std::memcpy (m.profile, e.profile, sizeof (m.profile));
            std::atomic_thread_fence (std::memory_order_acquire);
            ok = e.seq.load (std::memory_order_relaxed) == a;
        }
        m.name[kText - 1] = m.version[kShort - 1] = m.core[kShort - 1] = 0;
        for (auto& p : m.profile) p[kShort - 1] = 0;
        m.owner = e.owner.load(); m.sends = e.sends.load(); m.sendChannel = e.sendChannel.load(); m.listens = e.listens.load();
        m.latency = e.latency.load(); m.factor = e.factor.load(); m.osState = e.osState.load(); m.grDb = e.grDb.load();
        m.profileNow = e.profileNow.load(); m.sampleRate = e.sampleRate.load();
        ++n;
    }
    return n;
}
} // namespace sys
} // namespace eco
