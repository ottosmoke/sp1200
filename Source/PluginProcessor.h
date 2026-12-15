#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include "Dsp.h"

class SP1200Processor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::Timer
{
public:
    static constexpr double kSR = 26040.0, kMaxChop = 2.5, kMem = 10.0;
    static constexpr int kPads = 32, kVoices = 8, kStems = 5;

    SP1200Processor();
    ~SP1200Processor() override;

    // ---- AudioProcessor
    const juce::String getName() const override { return "SP1200 Chopper"; }
    void prepareToPlay (double sr, int) override { outSR = sr; }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- editor API (message thread)
    void loadFiles (const juce::Array<juce::File>& files);
    void findSamples();
    void beatChop();
    void setSampleBpm (double v);                                   // message thread: sets the sample BPM and redoes a beat chop if that was the last chop tool
    std::vector<double> getBeats() const { const juce::ScopedLock sl (uiLock); return beats; }
    double getDownbeat() const { return downbeat.load(); }
    void setDownbeat (double t);                                    // seconds, or < 0 to go back to automatic
    void randomChops();
    void clearChops();
    void clearPad (int pad) { setChop (pad, -1.0); }
    void detectBpm();
    void separateStems();
    void setChop (int pad, double sec) { chops[(size_t) juce::jlimit (0, kPads - 1, pad)].store (sec); }
    double getChop (int pad) const { return chops[(size_t) pad].load(); }
    double duration() const { return durA.load(); }
    void padDown (int pad, float vel = 1.f) { pushEvent (1, pad, vel); }
    void padUp (int pad) { pushEvent (2, pad, 0.f); }
    void panic() { pushEvent (3, 0, 0.f); }

    bool isBusy() const { return busy.load() > 0; }
    juce::String getBusyText() const { const juce::ScopedLock sl (uiLock); return busyText; }
    juce::String getStatusText() const { const juce::ScopedLock sl (uiLock); return statusText; }
    int peaksVersion() const { return peaksVer.load(); }
    std::vector<std::pair<float, float>> getPeaksRange (double t0, double t1, int cols) const;   // detailed peaks of the 12-bit audio
    std::vector<std::pair<float, float>> getPeaks() const { const juce::ScopedLock sl (uiLock); return peaks; }
    juce::String keyName() const;
    bool hasStem (int k) const { return stemHave[(size_t) k].load(); }
    double sampleBpm() const { return sbpmEff.load(); }            // the tempo the beat grid uses
    mutable std::atomic<int> octIdx { 1 };
    double stretchBpm() const;                                      // the tempo used to stretch to the host: same, but with the octave chosen to keep the stretch small
    int nChops() const;

    // per-pad faders: mode 0 = tune (-12..12 st), 1 = decay (0..1), 2 = level (0..1)
    float getPadValue (int mode, int pad) const;
    void setPadValue (int mode, int pad, float v);

    // live info for the display
    int voicePadAt (int v) const { return voicePad[(size_t) v].load(); }
    double voicePosAt (int v) const { return voicePos[(size_t) v].load(); }
    std::atomic<int> selPad { 0 };
    std::atomic<int> lastNote { -1 };
    std::atomic<int> chopKind { 0 };                                // 1 find samples, 2 beat chop, 3 random
    static void logLine (const juce::String& t);
    std::atomic<double> hostBpmA { 120.0 };
    std::atomic<bool> hostHasBpm { false };

    juce::AudioProcessorValueTreeState apvts;

private:
    struct Conv  { std::array<std::vector<float>, kStems> buf; };                       // converter output (26.04 kHz)
    struct Audio { std::shared_ptr<const Conv> conv; std::array<std::vector<float>, kStems> str; double S = 1.0, dur = 0.0; };
    struct Voice
    {
        bool on = false, rel = false, useStr = false;
        int pad = 0, stem = 0;
        double pos = 0, end = 0, step = 0, srcScale = 1, rateT = 1, tph = 1;   // rateT: address increment per 26.04 kHz DAC tick; tph: DAC tick phase
        float held = 0.f;
        float gain = 1, env = 1, noiseAmp = 0, dcoef = 1, relGain = 1, relStep = 0, atk = 1, atkStep = 0;
        juce::uint32 age = 0;
    };
    struct Ev { int type = 0, pad = 0; float vel = 0; };
    struct Retired { std::shared_ptr<const Audio> a; juce::uint32 t = 0; };

    // listener / timer
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;

    // audio thread
    void trigger (const Audio&, int pad, float vel);
    void releasePad (int pad);
    void renderVoices (const Audio&, juce::AudioBuffer<float>&, int from, int to);
    bool chopRange (double dur, int pad, double& s, double& e) const;
    bool memOk (double dur, int pad) const;
    void pushEvent (int type, int pad, float vel);
    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    // worker thread
    void post (const juce::String& text, std::function<void()> fn, bool spinner = true);
    void loadFileJob (const juce::File& f);
    void setMain (std::vector<float> m, double sr, const juce::File& f, bool autoChop);
    void addStem (int kind, std::vector<float> m, double sr, const juce::File& f);
    void buildAudio (bool redoConv);
    void publish (std::shared_ptr<const Audio> a);
    void computePeaks();
    void separateStemsJob();
    void setChopsFrom (const std::vector<double>& t);
    double stretchTarget() const;
    std::vector<float> fitToMain (const std::vector<float>& in, double sr) const;

    // helpers
    void setBusyText (const juce::String& s) { const juce::ScopedLock sl (uiLock); busyText = s; }
    void setStatus (const juce::String& s) { const juce::ScopedLock sl (uiLock); statusText = s; }
    void setParam (const juce::String& id, float v);
    void pushParam (const juce::String& id, float v);

    // ---- shared state (lock-free)
    std::array<std::atomic<double>, kPads> chops;
    std::array<std::atomic<float>, kPads> padTune, padDecay, padLevel;
    std::array<std::atomic<int>, kVoices> voicePad;
    std::array<std::atomic<double>, kVoices> voicePos;
    std::array<std::atomic<bool>, kStems> stemHave;
    std::atomic<double> durA { 0.0 }, sbpmEff { 120.0 };
    std::atomic<int> detRoot { 0 }, peaksVer { 0 }, busy { 0 }, jobs { 0 };
    std::atomic<bool> detMinor { false }, convDirty { false }, hasSample { false };
    std::atomic<juce::uint32> convDirtyAt { 0 };
    std::atomic<juce::ChildProcess*> activeChild { nullptr };

    // ---- audio snapshot (swapped under a spin lock held only for a pointer copy)
    juce::SpinLock audioLock;
    std::vector<double> beats;                                      // tracked beat times (uiLock)
    std::atomic<double> downbeat { -1.0 };
    std::atomic<bool> beatsDirty { false }; std::atomic<juce::uint32> beatsDirtyAt { 0 };
    void updateBeats();
    std::shared_ptr<const Audio> audio;
    juce::CriticalSection retireLock;
    std::vector<Retired> retired;
    const Audio* lastAudio = nullptr;

    // ---- event queue UI -> audio thread
    juce::AbstractFifo fifo { 128 };
    std::array<Ev, 128> events;

    // ---- audio-thread-only
    std::array<Voice, kVoices> voices;
    double outSR = 44100.0, hostBpm = 120.0;
    juce::uint32 counter = 0, rng = 22222u;

    // ---- worker-thread-only
    std::array<std::vector<float>, kStems> src;
    double srcSR = 44100.0, srcDur = 0.0;
    sp::Flux flux;
    std::shared_ptr<const Conv> convCache;
    double pendingS = -1.0; juce::uint32 pendingAt = 0;        // message thread (timer)

    // ---- UI-visible data
    mutable juce::CriticalSection uiLock;
    juce::String busyText, statusText, fileName;
    juce::File filePath;
    std::array<juce::File, kStems> stemPath;
    std::vector<std::pair<float, float>> peaks;

    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1) };

    JUCE_DECLARE_WEAK_REFERENCEABLE (SP1200Processor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SP1200Processor)
};
