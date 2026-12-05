#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <vector>
#include <atomic>

class SP1200Processor : public juce::AudioProcessor,
                        private juce::AudioProcessorValueTreeState::Listener,
                        private juce::AsyncUpdater
{
public:
    static constexpr double kSR = 26040.0, kMaxChop = 2.5, kMem = 10.0;

    SP1200Processor();
    ~SP1200Processor() override;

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

    // editor API
    bool loadFile (const juce::File&, bool autoChop = true);
    void findSamples();
    void randomChops();
    void beatChop (double beatsPerSlice);
    void clearChops();
    void redetectBpm();
    void setChop (int pad, double sec);
    double getChop (int pad) const { return chops[(size_t) pad]; }
    double duration() const { return srcDur; }
    std::vector<std::pair<float, float>> getPeaks (int n) const;
    juce::String info() const;
    juce::String targetKeyName() const;

    std::atomic<int> previewPad { -1 };
    juce::AudioProcessorValueTreeState apvts;

private:
    struct Voice { bool on = false, gated = false, rel = false, useStretch = false; int pad = 0, stem = 0; double pos = 0, end = 0, step = 0;
                   float gain = 1, env = 1, noiseAmp = 0, dcoef = 1, relGain = 1, relStep = 0, lp1 = 0, lp2 = 0; juce::uint32 age = 0; };

    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override { rebuild(); }
    void rebuild();
    double semisNow() const;
    double stretchTarget() const;
    void trigger (int pad, float vel, bool gated);
    void releasePad (int pad);
    void renderVoices (juce::AudioBuffer<float>&, int from, int to);
    bool chopRange (int pad, double& s, double& e) const;
    bool memOk (int pad) const;
    double detectBpm() const;
    std::vector<double> onsets() const;
    void detectKey();
    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float v);

    mutable juce::CriticalSection lock;
    std::vector<float> srcMono;
    std::array<std::vector<float>, 5> stemSrc, procs, stretched;
    double curS = 1.0, wantS = 1.0, lastReqS = 1.0; juce::uint32 changedAt = 0;
    double srcSR = 44100, srcDur = 0, outSR = 44100, hostBpm = 120;
    int detRoot = 0; bool detMinor = false; double detBpm = 120;
    juce::String fileName; juce::File filePath;
    std::array<double, 32> chops;
    std::array<Voice, 8> voices;
    juce::uint32 counter = 0, rng = 22222;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SP1200Processor)
};
