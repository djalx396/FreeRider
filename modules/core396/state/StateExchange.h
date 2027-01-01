// StateExchange: two small lock-free pieces for passing state between the audio thread and the rest of a plug-in.
// The Core's parameter linking is built on them; a plug-in may use them too. Nothing here allocates after
// construction, takes a lock or waits.
//
//   Generation      a counter naming state transactions (preset recalls, restores, requests), so work queued for an
//                   older one can be recognised as stale and dropped.
//   SnapshotBuffer  one writer publishes a fixed-size set of values; any number of readers take consistent copies.
//                   Used both ways: the audio thread publishes what it plays (read by the editor and the message
//                   thread), and the message thread posts a request (read by the audio thread at the next block).
//
// Why not a queue: the consumers in the Core only ever need the newest state or the newest request (a newer request
// supersedes an older one that has not been taken yet), so a single overwriting slot is enough, has no overflow and
// never blocks. A real FIFO of commands would need a defined overflow policy and, with several producing threads,
// an MPSC design; no consumer of the Core needs one today, so none is provided.
#pragma once

namespace core396
{
//==============================================================================
// Generation: starts at 0; next() returns 1, 2, 3 ...
//   next():      one thread at a time (the thread running the transaction); wait-free
//   current() / isCurrent(): any thread; wait-free
class Generation
{
public:
    uint64_t current() const noexcept               { return value.load (std::memory_order_acquire); }
    uint64_t next() noexcept                        { return value.fetch_add (1, std::memory_order_acq_rel) + 1; }
    bool isCurrent (uint64_t g) const noexcept      { return g == current(); }

private:
    std::atomic<uint64_t> value { 0 };
};

//==============================================================================
// SnapshotBuffer: a sequence lock whose payload is itself made of atomics.
//
// Every value lives in a std::atomic<float> and every access is an atomic load or store, so a reader overlapping a
// write never makes an unsynchronised access (no data race in the C++ sense; ThreadSanitizer-clean). The sequence
// number tells the reader whether the copy it took is consistent: odd while a write is in progress, and different
// before and after the copy if a write happened meanwhile. Then tryRead() returns false and the reader keeps what
// it had (and tries again next time): it never spins.
//
// Ordering (Boehm, "Can seqlocks get along with programming language memory models?", 2012):
//   writer: seq = s+1 (relaxed); fence(release); values (relaxed); seq = s+2 (release)
//   reader: s1 = seq (acquire); values (relaxed); fence(acquire); s2 = seq (relaxed); consistent if s1 == s2, even
//
// Producers: ONE writer at a time. Where several threads may write (the message thread and a host thread calling
// setStateInformation), they must be serialised outside (the Core does that with a mutex on the non-audio side;
// the audio thread is never a writer of a buffer that others also write).
// Consumers: any number, any threads.
// Capacity: fixed at construction (resize() only while nobody else uses the buffer). Values are floats; small
// integers (states, counts up to 2^24) are stored exactly.
class SnapshotBuffer
{
public:
    explicit SnapshotBuffer (int numValues = 0)    { resize (numValues); }
    void resize (int numValues)
    {
        values = std::make_unique<std::atomic<float>[]> ((size_t) juce::jmax (1, numValues));
        size = juce::jmax (0, numValues);
        for (int i = 0; i < juce::jmax (1, numValues); ++i) values[(size_t) i].store (0.f, std::memory_order_relaxed);
        seq.store (0, std::memory_order_release);
    }
    int numValues() const noexcept                  { return size; }

    // ---- writer (one at a time)
    void beginWrite() noexcept
    {
        seq.store (seq.load (std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
    }
    void set (int i, float v) noexcept              { if (i >= 0 && i < size) values[(size_t) i].store (v, std::memory_order_relaxed); }
    void endWrite() noexcept                        { seq.store (seq.load (std::memory_order_relaxed) + 1, std::memory_order_release); }
    template <typename Fn> void write (Fn&& fill) noexcept { beginWrite(); fill (*this); endWrite(); }

    // ---- readers
    // copies min(n, numValues()) values into dest. false: a write was in progress or happened during the copy (dest
    // may then hold a mix and must not be used). sequenceOut: the version copied (even; it grows by 2 per write).
    bool tryRead (float* dest, int n, uint32_t* sequenceOut = nullptr) const noexcept
    {
        const uint32_t s1 = seq.load (std::memory_order_acquire);
        if ((s1 & 1u) != 0) return false;
        const int m = juce::jmin (n, size);
        for (int i = 0; i < m; ++i) dest[i] = values[(size_t) i].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        const uint32_t s2 = seq.load (std::memory_order_relaxed);
        if (s1 != s2) return false;
        if (sequenceOut != nullptr) *sequenceOut = s1;
        return true;
    }
    // the current version (even when idle). A reader that remembers the version it last took can tell whether there
    // is something new without copying.
    uint32_t sequence() const noexcept              { return seq.load (std::memory_order_acquire); }

private:
    std::unique_ptr<std::atomic<float>[]> values;
    int size = 0;
    std::atomic<uint32_t> seq { 0 };

    JUCE_DECLARE_NON_COPYABLE (SnapshotBuffer)
};
} // namespace core396
