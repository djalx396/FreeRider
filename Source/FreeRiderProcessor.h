// Free Rider v0.5: the automatic vocal gain rider of the Ecosystem, on 396 Core (the Free series panel).
//
//   in ─ RIDER (the riding law fitted to Waves Vocal Rider, music sidechain on track ch 3/4)
//      ─ DUCK  (keyed from ECO > Key: an Ecosystem channel, a bus key or ECO MIX; the rider's Slow/Fast speed)
//      ─ OUTPUT trim ─ (396 Core: DELTA, POWER, meters, presets, A/B, the Ecosystem; no MIX, no filter stages) ─ out
// RIDE+DUCK on: the duck's motion goes into the Rider Fader and its lane (WRITE records rider + duck; in READ the lane
// plays it all back and the live duck is off). Off: fader and lane are the rider's only, the duck stays live in READ.
//
// Zero latency (Config::zeroLatency, Free Rider's Core edition); only a channel key adds its Align.
// The parameter IDs and the state tag are v0.2/v0.3's, so old sessions open with their settings: the old
// Duck From / Send To / Align parameters ("duck", "send", "align") are now the Core's ECO Key / Send / Align.
#pragma once
#include <core396/core396.h>
#include "RiderEngine.h"

namespace ID
{
    static const juce::String target { "target" }, vsens { "vsens" }, attack { "attack" }, msens { "msens" },
                              rmin { "rmin" }, rmax { "rmax" }, idle { "idle" }, rider { "rider" },
                              mode { "automode" }, output { "output" },
                              duckDepth { "duckdepth" }, duckThresh { "duckthresh" },
                              comb { "ridecomb" },            // v0.5: RIDE+DUCK
                              vlMode { "vlmode" },            // v0.5: the VOCAL LEVEL meter: PEAK / RMS / LUFS
                              // the Core's ECO Key / Send / Align, under Free Rider's old IDs
                              duck { "duck" }, send { "send" }, align { "align" };
}

class FreeRiderProcessor;

// One per oversampling set; Free Rider runs at 1x only (Config::zeroLatency), so there is exactly one.
class FreeRiderEngine : public core396::Engine
{
public:
    explicit FreeRiderEngine (FreeRiderProcessor& p) : proc (p) {}
    void prepare (double baseRate, int factor, int maxBlock, int numChannels) override;
    void reset() override;
    void update() override;
    void process (double* const* ch, int numCh, int n, core396::StageFilters& f) override;

private:
    FreeRiderProcessor& proc;
    rider::Engine rider;
    rider::Ducker ducker;
    rider::Settings s;
    rider::DuckSettings d;
    double fs = 48000, outGain = 1, outTarget = 1, outCoef = 1;
};

class FreeRiderProcessor : public core396::CoreProcessor, private juce::Timer
{
public:
    FreeRiderProcessor();
    ~FreeRiderProcessor() override;

    std::unique_ptr<core396::Engine> createEngine() override { return std::make_unique<FreeRiderEngine> (*this); }
    juce::AudioProcessorEditor* createEditor() override;

    rider::Telemetry telemetry;
    std::atomic<bool>  manualActive { false };    // the fader cap is held on the panel
    std::atomic<float> manualDb { 0.f };
    std::atomic<bool>  sidechainConnected { false };
    std::atomic<int>   sidechainChannelsNow { 0 };

    rider::AutoMode getMode() const { return (rider::AutoMode) juce::jlimit (0, 2, (int) pMode->load()); }
    juce::String duckKeyName() const;             // "Off" or "01 Kick", "Bus A", "ECO MIX" (message thread)
    juce::String statusLine (bool& warn) const;   // the panel's status line: warnings first (message thread)
    bool combined() const { return pComb->load() > 0.5f; }
    static void setFreePalette();                 // the Free series colours (FreeBass, Free Rider, FreeVox) for the Core's parts

    std::atomic<float>* pTarget = nullptr; std::atomic<float>* pVsens = nullptr; std::atomic<float>* pAttack = nullptr;
    std::atomic<float>* pMsens = nullptr;  std::atomic<float>* pRmin = nullptr;  std::atomic<float>* pRmax = nullptr;
    std::atomic<float>* pIdle = nullptr;   std::atomic<float>* pRider = nullptr; std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pOutput = nullptr; std::atomic<float>* pDepth = nullptr; std::atomic<float>* pThresh = nullptr;
    std::atomic<float>* pComb = nullptr;
    juce::RangedAudioParameter* riderParam = nullptr;

    static core396::Config makeConfig();
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void timerCallback() override;               // Write mode: the rider's moves onto the Rider Fader lane (message thread)
    bool gestureOpen = false;
    float lastWrittenDb = 1000.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FreeRiderProcessor)
};
