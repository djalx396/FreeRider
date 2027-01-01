// MeterFrames: how the 396 meters get their data (the S Bus Comp v0.4.1 method).
// The audio thread pushes one MeterFrame per ~2 ms of audio into a lock-free FIFO. The panel plays the frames
// back at real-time speed on every display refresh, so meters and needles move smoothly even when the DAW
// processes audio in bursts (REAPER's anticipative FX), and no short peak is missed.
#pragma once

namespace core396
{
constexpr int kMaxGrStages = 3;

struct MeterFrame
{
    float inPeak[2] {}, outPeak[2] {};      // linear, the highest in this frame
    float inRms[2] {}, outRms[2] {};        // linear, 300 ms average
    float inLufs = -200.f, outLufs = -200.f;   // short-term (3 s), both channels together
    float gr[kMaxGrStages][2] {};           // dB (positive = reduction), deepest in this frame, per stage
    float grTotal[2] {};                    // dB, deepest of the stages added up
    float inMin[2] {}, inMax[2] {}, outMin[2] {}, outMax[2] {};   // 0.8.0: signed extremes (the OSC waveform)
    juce::int64 scopeEnd = 0;               // 0.8.0: ScopeRing position at the end of this frame (the GON's samples)
    float user[2] {};                       // Free Rider edition (fr2): the plug-in's own values (Config::userTraces), mean
    int samples = 0;                        // audio this frame covers
    float rate = 48000.f;
    int channels = 2;
};

// 0.8.0: the last samples of the output for the goniometer. The audio thread writes (only while a GON is shown),
// the panel reads the samples that end where the frame it is playing ends, so the GON moves in step with the meters
// even when the DAW renders ahead. Lock-free: relaxed atomics, one writer; a read that the writer laps is only a
// glitch on screen. Sized for REAPER's render-ahead at 192 kHz.
class ScopeRing
{
public:
    static constexpr int kSize = 1 << 16;
    ScopeRing() : l (new std::atomic<float>[(size_t) kSize]), r (new std::atomic<float>[(size_t) kSize])
    {
        for (int i = 0; i < kSize; ++i) { l[(size_t) i].store (0.f, std::memory_order_relaxed); r[(size_t) i].store (0.f, std::memory_order_relaxed); }
    }
    void write (const double* const* ch, int nch, int n) noexcept             // audio thread
    {
        const juce::int64 w = pos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            const size_t k = (size_t) ((w + i) & (kSize - 1));
            l[k].store ((float) ch[0][i], std::memory_order_relaxed);
            r[k].store ((float) ch[nch > 1 ? 1 : 0][i], std::memory_order_relaxed);
        }
        pos.store (w + n, std::memory_order_release);
    }
    juce::int64 position() const noexcept { return pos.load (std::memory_order_acquire); }
    // up to n samples that end at `end` (never past what is written, never older than the ring keeps); the count read
    int read (juce::int64 end, int n, float* L, float* R) const noexcept       // message thread
    {
        const juce::int64 w = position();
        end = juce::jmin (end, w);
        const juce::int64 start = juce::jmax (end - (juce::int64) n, w - (juce::int64) (kSize - 4096), (juce::int64) 0);
        const int got = (int) juce::jmax ((juce::int64) 0, end - start);
        for (int i = 0; i < got; ++i)
        {
            const size_t k = (size_t) ((start + i) & (kSize - 1));
            L[i] = l[k].load (std::memory_order_relaxed);
            R[i] = r[k].load (std::memory_order_relaxed);
        }
        return got;
    }
private:
    std::unique_ptr<std::atomic<float>[]> l, r;
    std::atomic<juce::int64> pos { 0 };
};

class MeterFifo
{
public:
    static constexpr int kSize = 4096;                     // ~8 s of frames
    void push (const MeterFrame& f) noexcept               // audio thread; drops the frame when full
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 < 1) return;
        buf[(size_t) (n1 > 0 ? s1 : s2)] = f;
        fifo.finishedWrite (1);
    }
    int pop (MeterFrame* out, int max) noexcept            // message thread
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (max, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) out[i] = buf[(size_t) (s1 + i)];
        for (int i = 0; i < n2; ++i) out[n1 + i] = buf[(size_t) (s2 + i)];
        fifo.finishedRead (n1 + n2);
        return n1 + n2;
    }
    void clear() noexcept { fifo.reset(); }
private:
    juce::AbstractFifo fifo { kSize };
    std::vector<MeterFrame> buf = std::vector<MeterFrame> ((size_t) kSize);   // on the heap: ~400 KB
};

// Message thread. Several meters (the footer, needles) share one player: the first one to ask on each display
// refresh advances it, the others see the same frames (by generation).
class MeterPlayer
{
public:
    explicit MeterPlayer (MeterFifo& f) : fifo (f) { pending.resize (MeterFifo::kSize); consumedFrames.reserve (MeterFifo::kSize); }

    void advance()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (now - lastAdvance < 0.003) return;              // another meter already did this refresh
        double dt = lastAdvance > 0 ? now - lastAdvance : 0.0;
        lastAdvance = now;
        // bring in what the audio thread made
        MeterFrame tmp[256];
        for (int got; (got = fifo.pop (tmp, 256)) > 0;)
            for (int i = 0; i < got; ++i)
            {
                if (count == (int) pending.size()) { head = (head + 1) % (int) pending.size(); --count; queued -= dur (pending[(size_t) head]); }
                pending[(size_t) ((head + count) % (int) pending.size())] = tmp[i];
                ++count; queued += dur (tmp[i]);
            }
        // too far behind (the panel was hidden, the machine busy): skip ahead, keep the last 80 ms
        if (queued > 0.3)
            while (count > 0 && queued > 0.08) { queued -= dur (pending[(size_t) head]); head = (head + 1) % (int) pending.size(); --count; }
        // play at real-time speed
        budget = juce::jmin (budget + dt, 0.1);
        consumedFrames.clear();
        while (count > 0 && budget >= dur (pending[(size_t) head]) * 0.999)
        {
            const auto& f = pending[(size_t) head];
            budget -= dur (f);
            queued -= dur (f);
            consumedFrames.push_back (f);
            auto& hp = history[(size_t) histPos];
            hp = { maxOf (f.inPeak, f.channels), maxOf (f.outPeak, f.channels), maxOf (f.grTotal, f.channels), (float) dur (f) };
            for (int c = 0; c < 2; ++c)
            {
                hp.iMin[c] = f.inMin[c]; hp.iMax[c] = f.inMax[c]; hp.oMin[c] = f.outMin[c]; hp.oMax[c] = f.outMax[c];
            }
            hp.channels = f.channels;
            hp.user[0] = f.user[0]; hp.user[1] = f.user[1];   // Free Rider edition (fr2)
            histPos = (histPos + 1) % kHistory;
            head = (head + 1) % (int) pending.size();
            --count;
            lastData = now;
        }
        if (count == 0) budget = juce::jmin (budget, 0.02);
        if (! consumedFrames.empty()) latest = consumedFrames.back();
        live = now - lastData < 0.25;
        ++generation;
    }

    juce::uint32 gen() const { return generation; }
    const std::vector<MeterFrame>& frames() const { return consumedFrames; }   // the frames of the last advance, in order
    const MeterFrame& last() const { return latest; }
    bool isLive() const { return live; }                                      // data in the last 250 ms

    struct Point                                            // per frame: peaks (linear), total GR (dB), seconds
    {
        float in, out, gr, dur;
        float iMin[2] {}, iMax[2] {}, oMin[2] {}, oMax[2] {};   // 0.8.0: signed extremes per channel (OSC)
        int channels = 2;
        float user[2] {};                                    // Free Rider edition (fr2)
    };
    static constexpr int kHistory = 4096;                   // > 8 s at 2 ms frames
    const Point& historyAt (int back) const { return history[(size_t) (((histPos - 1 - back) % kHistory + kHistory) % kHistory)]; }
    static double dur (const MeterFrame& f) { return f.samples / (double) juce::jmax (1.f, f.rate); }
    static float maxOf (const float* v, int nch) { return nch > 1 ? juce::jmax (v[0], v[1]) : v[0]; }

private:
    MeterFifo& fifo;
    std::vector<MeterFrame> pending, consumedFrames;
    int head = 0, count = 0;
    double queued = 0, budget = 0, lastAdvance = 0, lastData = 0;
    MeterFrame latest;
    bool live = false;
    juce::uint32 generation = 0;
    std::vector<Point> history = std::vector<Point> ((size_t) kHistory);
    int histPos = 0;
};
} // namespace core396
