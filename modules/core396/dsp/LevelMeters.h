// LevelMeters: the level analysis behind the 396 Core meters (input and output, the same in every plug-in).
//   PEAK  sample peak per channel (the panel holds and releases it)
//   RMS   per channel, 300 ms exponential average (a sine reads 3 dB under its peak)
//   LUFS  ITU-R BS.1770 / EBU R128 loudness of all channels together: momentary (400 ms) and short-term (3 s)
// The audio thread writes, the panel reads. No JUCE.
#pragma once
#include <atomic>
#include <array>
#include <cmath>
#include <algorithm>

namespace core396
{
class LevelAnalyzer
{
public:
    static constexpr float kSilentDb = -200.f;

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate; nch = std::max (1, std::min (2, numChannels));
        rmsCoef = std::exp (-1.0 / (0.300 * fs));
        binLen = std::max (1, (int) std::lround (0.100 * fs));
        designK();
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { ms[c] = 0; segPeak[c] = 0; hs[c] = { 0, 0 }; hp[c] = { 0, 0 }; peak[c].store (0.f); rmsOut[c].store (0.f); }
        bins.fill (0.0); binPos = 0; binAcc = 0; binCount = 0;
        lufsM.store (kSilentDb); lufsS.store (kSilentDb);
    }

    void process (const double* const* x, int numCh, int n) noexcept
    {
        const int nc = std::min (numCh, nch);
        for (int c = 0; c < nc; ++c)
        {
            const double* s = x[c];
            double pk = 0, m = ms[c];
            for (int i = 0; i < n; ++i)
            {
                const double v = s[i];
                pk = std::max (pk, std::abs (v));
                m = rmsCoef * m + (1.0 - rmsCoef) * v * v;
            }
            ms[c] = m;
            segPeak[c] = std::max (segPeak[c], (float) pk);
            atomicMax (peak[c], (float) pk);
            rmsOut[c].store ((float) std::sqrt (m));
        }
        // loudness: K-weighting per channel, 100 ms blocks of mean square summed over the channels
        for (int i = 0; i < n; ++i)
        {
            double e = 0;
            for (int c = 0; c < nc; ++c)
            {
                const double z = kWeight (c, x[c][i]);
                e += z * z;
            }
            binAcc += e;
            if (++binCount >= binLen)
            {
                bins[(size_t) binPos] = binAcc / (double) binLen;
                binPos = (binPos + 1) % kBins;
                binAcc = 0; binCount = 0;
                double m4 = 0, m30 = 0;
                for (int k = 0; k < kBins; ++k)
                {
                    const double b = bins[(size_t) ((binPos - 1 - k + 2 * kBins) % kBins)];
                    if (k < 4) m4 += b;
                    m30 += b;
                }
                lufsM.store (toLufs (m4 / 4.0));
                lufsS.store (toLufs (m30 / (double) kBins));
            }
        }
    }

    // ---- audio thread: what happened since the last call (for the 2 ms meter frames)
    struct Snap { float peak[2], rms[2], lufsS, lufsM; };
    Snap take() noexcept
    {
        Snap s {};
        for (int c = 0; c < 2; ++c) { s.peak[c] = segPeak[c]; segPeak[c] = 0.f; s.rms[c] = (float) std::sqrt (ms[c]); }
        s.lufsS = lufsS.load (std::memory_order_relaxed); s.lufsM = lufsM.load (std::memory_order_relaxed);
        return s;
    }

    // ---- read side (message thread)
    float takePeak (int c) { return peak[std::clamp (c, 0, 1)].exchange (0.f); }   // linear, the highest since the last call
    float rms (int c) const { return rmsOut[std::clamp (c, 0, 1)].load(); }         // linear
    float momentaryLufs() const { return lufsM.load(); }
    float shortTermLufs() const { return lufsS.load(); }
    int channels() const { return nch; }

    // K-weighting coefficients (exposed for the tests): stage 1 high shelf, stage 2 high pass
    struct BQ { double b0, b1, b2, a1, a2; };
    BQ shelf {}, highpass {};

private:
    static constexpr int kBins = 30;                       // 30 x 100 ms = 3 s
    static void atomicMax (std::atomic<float>& a, float v) noexcept
    {
        float cur = a.load();
        while (v > cur && ! a.compare_exchange_weak (cur, v)) {}
    }
    static float toLufs (double meanSquare)
    {
        return meanSquare > 1e-20 ? (float) (-0.691 + 10.0 * std::log10 (meanSquare)) : kSilentDb;
    }
    void designK()      // BS.1770 pre-filter for any sample rate (the analog prototype of the 48 kHz table)
    {
        const double pi = 3.14159265358979323846;
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                      2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            highpass = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
    }
    inline double kWeight (int c, double x) noexcept
    {
        auto run = [] (const BQ& q, std::array<double, 2>& s, double v)
        {
            const double y = q.b0 * v + s[0];
            s[0] = q.b1 * v - q.a1 * y + s[1];
            s[1] = q.b2 * v - q.a2 * y;
            return y;
        };
        return run (highpass, hp[c], run (shelf, hs[c], x));
    }

    double fs = 48000, rmsCoef = 0.99;
    int nch = 2, binLen = 4800, binPos = 0, binCount = 0;
    double ms[2] { 0, 0 }, binAcc = 0;
    float segPeak[2] { 0.f, 0.f };
    std::array<double, 2> hs[2] {}, hp[2] {};
    std::array<double, kBins> bins {};
    std::atomic<float> peak[2] { { 0.f }, { 0.f } }, rmsOut[2] { { 0.f }, { 0.f } };
    std::atomic<float> lufsM { kSilentDb }, lufsS { kSilentDb };
};
} // namespace core396
