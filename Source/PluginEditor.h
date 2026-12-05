#pragma once
#include "PluginProcessor.h"

class SP1200Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
    using APVTS = juce::AudioProcessorValueTreeState;

    struct Wave : public juce::Component
    {
        Wave (SP1200Processor& p, int& s) : proc (p), sel (s) {}
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff1b1c20));
            auto pk = proc.getPeaks (getWidth()); const float h = (float) getHeight();
            g.setColour (juce::Colour (0xff88aaaa));
            for (size_t x = 0; x < pk.size(); ++x)
                g.fillRect ((float) x, h / 2 - pk[x].second * h / 2, 1.f, juce::jmax (1.f, (pk[x].second - pk[x].first) * h / 2));
            for (int i = 0; i < 32; ++i)
            {
                const double c = proc.getChop (i); if (c < 0 || proc.duration() <= 0) continue;
                const float x = (float) (c / proc.duration() * getWidth());
                g.setColour (i == sel ? juce::Colour (0xff3a9bff) : juce::Colour (0xffc4e02a));
                g.fillRect (x, 0.f, i == sel ? 2.f : 1.f, h);
                g.setFont (10.f); g.drawText (juce::String (i + 1), (int) x + 3, 2 + (i % 3) * 10, 20, 10, juce::Justification::left);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (proc.duration() <= 0) return;
            const double t = e.position.x / (double) getWidth() * proc.duration(), tol = 7.0 / getWidth() * proc.duration();
            int best = -1; double bd = tol;
            for (int i = 0; i < 32; ++i) { double c = proc.getChop (i); if (c >= 0 && std::abs (c - t) < bd) { bd = std::abs (c - t); best = i; } }
            if (best >= 0) { if (onSelect) onSelect (best); } else proc.setChop (sel, t);
            dragging = true; repaint();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        { if (dragging && proc.duration() > 0) { proc.setChop (sel, juce::jlimit (0.0, 1.0, e.position.x / (double) getWidth()) * proc.duration()); repaint(); } }
        void mouseUp (const juce::MouseEvent&) override { if (dragging) { dragging = false; proc.previewPad = sel; } }
        bool dragging = false; std::function<void (int)> onSelect;
        SP1200Processor& proc; int& sel;
    };

public:
    explicit SP1200Editor (SP1200Processor& p) : AudioProcessorEditor (p), proc (p), wave (p, sel)
    {
        setSize (940, 540);
        addAndMakeVisible (wave);
        auto btn = [this] (juce::TextButton& b, const juce::String& t, std::function<void()> f) { b.setButtonText (t); b.onClick = std::move (f); addAndMakeVisible (b); };
        btn (loadB, "LOAD", [this] {
            chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { auto f = fc.getResult(); if (f.existsAsFile()) proc.loadFile (f); repaint(); }); });
        btn (findB, "FIND SAMPLES", [this] { proc.findSamples(); });
        btn (randB, "SET RANDOM", [this] { proc.randomChops(); });
        btn (beatB, "BEAT CHOP", [this] { static const double beats[] = { 4.0, 2.0, 1.0, 0.5, 0.25 }; proc.beatChop (beats[juce::jlimit (0, 4, gridC.getSelectedItemIndex())]); });
        gridC.addItemList ({ "1 bar", "1/2 bar", "1 beat", "1/2 beat", "1/4 beat" }, 1); gridC.setSelectedId (4, juce::dontSendNotification); addAndMakeVisible (gridC);
        gridL.setText ("Beat grid", juce::dontSendNotification); addAndMakeVisible (gridL);
        btn (clearB, "CLEAR", [this] { proc.clearChops(); });
        btn (detB, "DETECT BPM", [this] { proc.redetectBpm(); });
        btn (halfB, "BPM /2", [this] { scaleBpm (0.5f); });
        btn (dblB, "BPM x2", [this] { scaleBpm (2.f); });
        auto tog = [this] (juce::ToggleButton& t, const char* txt, const char* id, std::unique_ptr<APVTS::ButtonAttachment>& a)
        { t.setButtonText (txt); addAndMakeVisible (t); a = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, t); };
        tog (crunchT, "12-bit / 26.04 kHz", "crunch", crunchA);
        tog (monoT, "Mono (off = Poly)", "mono", monoA);
        tog (gateT, "Gate (off = One-shot)", "gate", gateA);
        tog (nomemT, "Bypass memory limit", "nomem", nomemA);
        tog (trigT, "Trigger points (hold)", "trigmode", trigA);
        tog (keepT, "Keep pitch when stretching", "keepstretch", keepA);
        auto sld = [this] (juce::Slider& s, juce::Label& l, const char* name, const char* id, std::unique_ptr<APVTS::SliderAttachment>& a)
        { s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20); addAndMakeVisible (s);
          l.setText (name, juce::dontSendNotification); addAndMakeVisible (l); a = std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, s); };
        sld (hostS, hostL, "Manual BPM (no host)", "hostbpm", hostA);
        sld (sbpmS, sbpmL, "Sample BPM", "sbpm", sbpmA);
        sld (tuneS, tuneL, "Tune (st)", "tune", tuneA);
        sld (decayS, decayL, "Decay", "decay", decayA);
        sld (crunchS, crunchL, "Crunch (0 = clean)", "crunchamt", crunchAmtA);
        sld (noiseS, noiseL, "Noise floor", "noise", noiseA);
        sld (baseS, baseL, "Base MIDI note", "basenote", baseA);
        keyShow.setJustificationType (juce::Justification::centred); keyShow.setColour (juce::Label::backgroundColourId, juce::Colour (0xffc4e02a));
        keyShow.setColour (juce::Label::textColourId, juce::Colours::black); addAndMakeVisible (keyShow);
        btn (keyUpB, juce::CharPointer_UTF8 ("\xe2\x96\xb2"), [this] { stepKey (1); });
        btn (keyDnB, juce::CharPointer_UTF8 ("\xe2\x96\xbc"), [this] { stepKey (-1); });
        btn (keyRsB, "ORIG", [this] { setKeyShift (0); });
        keyL.setText ("Set key", juce::dontSendNotification); addAndMakeVisible (keyL);
        stemC.addItemList ({ "Full mix", "Drums", "Bass", "Vocals", "Keys" }, 1); addAndMakeVisible (stemC);
        stemA = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "stem", stemC);
        stemL.setText ("Stem", juce::dontSendNotification); addAndMakeVisible (stemL);
        for (int i = 0; i < 32; ++i)
        {
            auto& b = pads[(size_t) i]; b.setButtonText (juce::String (i + 1)); b.setRadioGroupId (7); b.setClickingTogglesState (true);
            b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff111111)); b.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2a7fd0));
            b.onClick = [this, i] { sel = i; proc.previewPad = i; wave.repaint(); };
            addAndMakeVisible (b);
        }
        pads[0].setToggleState (true, juce::dontSendNotification);
        for (auto* b : { &bankA, &bankB }) { b->setClickingTogglesState (true); b->setRadioGroupId (9); addAndMakeVisible (*b); }
        bankA.setButtonText ("BANK A"); bankB.setButtonText ("BANK B"); bankA.setToggleState (true, juce::dontSendNotification);
        bankA.onClick = [this] { bank = 0; showBank(); }; bankB.onClick = [this] { bank = 1; showBank(); };
        wave.onSelect = [this] (int i) { sel = i; bank = i / 16; (bank == 0 ? bankA : bankB).setToggleState (true, juce::dontSendNotification);
                                         pads[(size_t) i].setToggleState (true, juce::dontSendNotification); showBank(); };
        showBank();
        setWantsKeyboardFocus (true); startTimerHz (8);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff3a3d42));
        g.setColour (juce::Colour (0xffb4b4b4)); g.fillRect (0, 0, getWidth(), 44);
        g.setColour (juce::Colours::black); g.setFont (juce::FontOptions (26.f, juce::Font::bold)); g.drawText ("SP 1200   SAMPLING PERCUSSION", 14, 4, 500, 36, juce::Justification::left);
        g.setColour (juce::Colour (0xffc4e02a)); g.fillRect (560, 6, 370, 32);
        g.setColour (juce::Colours::black); g.setFont (14.f); g.drawText (proc.info(), 566, 6, 360, 32, juce::Justification::left);
        g.setColour (juce::Colours::white); g.setFont (12.f);
        g.drawText ("Bank A = notes 36-51, bank B = 52-67 (from Base MIDI note). Click the waveform to set a chop point; drag a marker to move it.", 10, getHeight() - 22, getWidth() - 20, 18, juce::Justification::left);
    }

    void resized() override
    {
        wave.setBounds (10, 54, getWidth() - 20, 140);
        int x = 10; for (auto* b : { &loadB, &findB, &randB, &beatB, &clearB, &detB, &halfB, &dblB }) { b->setBounds (x, 202, 108, 26); x += 114; }
        x = 10; for (auto* t : { &crunchT, &monoT, &gateT, &nomemT, &trigT }) { t->setBounds (x, 236, 180, 24); x += 186; }
        hostL.setBounds (10, 268, 150, 24);  hostS.setBounds (160, 268, 300, 24);
        sbpmL.setBounds (480, 268, 150, 24); sbpmS.setBounds (630, 268, 300, 24);
        tuneL.setBounds (10, 298, 150, 24);  tuneS.setBounds (160, 298, 300, 24);
        decayL.setBounds (480, 298, 150, 24); decayS.setBounds (630, 298, 300, 24);
        keyL.setBounds (10, 328, 60, 24);   keyShow.setBounds (70, 328, 92, 24);
        keyUpB.setBounds (166, 328, 30, 24); keyDnB.setBounds (200, 328, 30, 24); keyRsB.setBounds (234, 328, 60, 24);
        keepT.setBounds (660, 388, 270, 24);
        stemL.setBounds (330, 328, 60, 24);  stemC.setBounds (395, 328, 150, 24);
        gridL.setBounds (570, 328, 70, 24);  gridC.setBounds (645, 328, 120, 24);
        bankA.setBounds (480, 388, 80, 26);  bankB.setBounds (566, 388, 80, 26);
        crunchL.setBounds (10, 358, 150, 24); crunchS.setBounds (160, 358, 300, 24);
        noiseL.setBounds (480, 358, 150, 24); noiseS.setBounds (630, 358, 300, 24);
        baseL.setBounds (10, 388, 150, 24);  baseS.setBounds (160, 388, 300, 24);
        for (int i = 0; i < 32; ++i) pads[(size_t) i].setBounds (10 + (i % 8) * 116, 428 + ((i % 16) / 8) * 36, 110, 32);
    }

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override { if (f.size() > 0) proc.loadFile (juce::File (f[0])); repaint(); }

private:
    void timerCallback() override { keyShow.setText (proc.targetKeyName(), juce::dontSendNotification); repaint(); wave.repaint(); }
    bool keyPressed (const juce::KeyPress& k) override
    { if (k == juce::KeyPress::upKey) { stepKey (1); return true; } if (k == juce::KeyPress::downKey) { stepKey (-1); return true; } return false; }
    void setKeyShift (int v) { if (auto* p = proc.apvts.getParameter ("keyshift")) p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (-12, 12, v))); }
    void stepKey (int d) { setKeyShift ((int) std::round (proc.apvts.getRawParameterValue ("keyshift")->load()) + d); }
    void showBank() { for (int i = 0; i < 32; ++i) pads[(size_t) i].setVisible (i / 16 == bank); }
    void scaleBpm (float k)
    {
        if (auto* p = proc.apvts.getParameter ("sbpm")) p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (40.f, 240.f, p->convertFrom0to1 (p->getValue()) * k)));
    }

    SP1200Processor& proc;
    int sel = 0;
    Wave wave;
    juce::TextButton loadB, findB, randB, beatB, clearB, detB, halfB, dblB, bankA, bankB;
    juce::ComboBox gridC; juce::Label gridL; int bank = 0;
    juce::ToggleButton crunchT, monoT, gateT, nomemT, trigT, keepT;
    juce::Slider hostS, sbpmS, tuneS, decayS, crunchS, noiseS, baseS; juce::Label hostL, sbpmL, tuneL, decayL, keyL, stemL, crunchL, noiseL, baseL;
    juce::ComboBox stemC; juce::Label keyShow; juce::TextButton keyUpB, keyDnB, keyRsB;
    std::array<juce::TextButton, 32> pads;
    std::unique_ptr<APVTS::ButtonAttachment> crunchA, monoA, gateA, nomemA, trigA, keepA;
    std::unique_ptr<APVTS::SliderAttachment> hostA, sbpmA, tuneA, decayA, crunchAmtA, noiseA, baseA;
    std::unique_ptr<APVTS::ComboBoxAttachment> stemA;
    std::unique_ptr<juce::FileChooser> chooser;
};
