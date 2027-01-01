// Offline harness: runs the Free Rider rider engine (RiderEngine.h, no JUCE) over raw float32 files and writes the
// fader curve the way the capture scripts measure it: per 1 ms window, gain = <out*in> / <in*in> in 0.01 dB steps
// (an empty line where the input is silent), one line per window from t = 0.
//   run_engine vocal.f32 music.f32|- sr curve.txt [key=value ...]
// vocal.f32: mono; music.f32: stereo interleaved ("-" = no sidechain)
// keys: target vsens msens min max idle attack(0 slow / 1 fast) block
// g++ -O2 -std=c++17 -o run_engine tests/run_engine.cpp
#include "../Source/RiderEngine.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static std::vector<float> readRaw (const char* p)
{
    std::vector<float> v;
    if (std::strcmp (p, "-") == 0) return v;
    FILE* f = std::fopen (p, "rb");
    if (! f) { std::perror (p); std::exit (1); }
    std::fseek (f, 0, SEEK_END); long n = std::ftell (f) / 4; std::fseek (f, 0, SEEK_SET);
    v.resize ((size_t) n);
    if (std::fread (v.data(), 4, (size_t) n, f) != (size_t) n) std::exit (2);
    std::fclose (f);
    return v;
}

int main (int argc, char** argv)
{
    if (argc < 5) { std::fprintf (stderr, "usage: run_engine vocal.f32 music.f32|- sr curve.txt [key=value ...]\n"); return 1; }
    auto voc = readRaw (argv[1]);
    auto mus = readRaw (argv[2]);
    const double sr = std::atof (argv[3]);
    rider::Settings s;
    int block = 512;
    for (int a = 5; a < argc; ++a)
    {
        std::string kv = argv[a]; auto eq = kv.find ('=');
        std::string k = kv.substr (0, eq); double v = std::atof (kv.c_str() + eq + 1);
        if (k == "target") s.targetDb = v; else if (k == "vsens") s.vocalSens = v;
        else if (k == "msens") s.musicSens = v; else if (k == "min") s.rangeMin = v;
        else if (k == "max") s.rangeMax = v; else if (k == "idle") s.idleDb = v;
        else if (k == "attack") s.attack = v > 0.5 ? rider::AttackMode::Fast : rider::AttackMode::Slow;
        else if (k == "block") block = (int) v;
    }
    rider::Engine e; e.prepare (sr);
    const size_t N = voc.size();
    const bool haveMus = mus.size() >= 2 * N;
    std::vector<double> x (N), ml (haveMus ? N : 0), mr (haveMus ? N : 0);
    for (size_t i = 0; i < N; ++i) x[i] = voc[i];
    for (size_t i = 0; haveMus && i < N; ++i) { ml[i] = mus[2 * i]; mr[i] = mus[2 * i + 1]; }
    std::vector<double> y = x;
    for (size_t pos = 0; pos < N; pos += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, N - pos);
        double* io[1] = { y.data() + pos };
        const double* sc[2] = { haveMus ? ml.data() + pos : nullptr, haveMus ? mr.data() + pos : nullptr };
        e.process (io, 1, haveMus ? sc : nullptr, haveMus ? 2 : 0, n, s, nullptr);
    }
    // the capture's curve: 1 ms windows
    const int W = (int) std::lround (sr / 1000.0);
    FILE* out = std::fopen (argv[4], "w");
    std::fprintf (out, "# run_engine curve\n# one line per 1 ms window from t = 0; value = gain in 0.01 dB; empty = input silent\n");
    for (size_t w0 = 0; w0 + (size_t) W <= N; w0 += (size_t) W)
    {
        double num = 0, den = 0;
        for (size_t i = w0; i < w0 + (size_t) W; ++i) { num += x[i] * y[i]; den += x[i] * x[i]; }
        if (den > W * 1e-8 && num > 0) std::fprintf (out, "%ld\n", std::lround (2000.0 * std::log10 (num / den)));
        else std::fprintf (out, "\n");
    }
    std::fclose (out);
    return 0;
}
