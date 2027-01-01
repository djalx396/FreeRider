// AheadDelay: the delay line for AHEAD (look-ahead), ready-made for every engine.
//
// The Core sizes it (6 ms at the engine's own rate, so up to 8x oversampling) and sets its length every block
// (AHEAD in whole session-rate samples x the oversampling factor). The engine runs its detector on the undelayed
// signal and passes the audio through process() just before its gain cell, every sample, whether or not that
// module is switched on, so the latency is always what the Core reports. At length 0 it hands the input back
// unchanged (bit for bit) but still keeps its history, so a change of AHEAD has real audio to read.
#pragma once

namespace core396
{
class AheadDelay
{
public:
    void prepare (int maxDelay)
    {
        buf.assign ((size_t) std::max (1, maxDelay + 1), 0.0);
        w = 0;
        d = std::min (d, capacity());
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0); w = 0; }
    void setDelay (int samples) noexcept { d = std::max (0, std::min (samples, capacity())); }
    int delay() const noexcept { return d; }
    int capacity() const noexcept { return (int) buf.size() - 1; }

    inline double process (double x) noexcept
    {
        buf[(size_t) w] = x;
        int r = w - d;
        if (r < 0) r += (int) buf.size();
        w = (w + 1 == (int) buf.size()) ? 0 : w + 1;
        return buf[(size_t) r];
    }

private:
    std::vector<double> buf = std::vector<double> (1, 0.0);
    int w = 0, d = 0;
};
} // namespace core396
