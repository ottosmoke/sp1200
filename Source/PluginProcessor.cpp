#include "PluginProcessor.h"
#include "PluginEditor.h"
using namespace juce;

// =====================================================================================================
//  parameters
// =====================================================================================================
static AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto B  = [&] (const char* id, const char* name, bool def) { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto Fl = [&] (const char* id, const char* name, float lo, float hi, float step, float def)
              { p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def)); };
    auto In = [&] (const char* id, const char* name, int lo, int hi, int def) { p.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };
    auto Ch = [&] (const char* id, const char* name, StringArray items, int def) { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };

    B  ("crunch", "12-bit 26.04kHz", true);
    Fl ("crunchamt", "Crunch", 0.f, 1.f, 0.25f, 0.25f);        // five notches; 0.25 = the real SP-1200
    Fl ("noise", "Noise floor", 0.f, 1.f, 0.001f, 0.45f);
    Fl ("attack", "Attack", 0.f, 1.f, 0.001f, 0.f);
    Fl ("release", "Release", 0.f, 1.f, 0.001f, 0.f);
    Fl ("gain", "Input gain", 0.f, 2.f, 0.01f, 1.f);
    Fl ("level", "Mix volume", 0.f, 1.5f, 0.01f, 1.f);
    Ch ("playmode", "Play mode", { "Trigger", "Gate", "One-shot" }, 0);
    B  ("mono", "Mono", false);
    B  ("nomem", "Bypass memory limit", false);
    B  ("keepstretch", "Keep pitch when stretching", true);
    B  ("autooct", "Auto octave match", false);
    B  ("smooth", "Smooth playback", true);
    Fl ("hostbpm", "Manual BPM (no host tempo)", 40.f, 240.f, 0.1f, 120.f);
    Fl ("sbpm", "Sample BPM", 40.f, 240.f, 0.01f, 120.f);
    In ("keyshift", "Key shift (st)", -12, 12, 0);
    In ("basenote", "Base note", 0, 96, 36);
    Ch ("stem", "Stem", { "Full mix", "Drums", "Bass", "Vocals", "Keys" }, 0);
    Ch ("nchops", "Chops", { "8", "16", "24", "32" }, 3);
    Ch ("griddiv", "Beat grid", { "Auto", "1/4 beat", "1/2 beat", "1 beat", "2 beats", "1 bar", "2 bars" }, 0);
    return { p.begin(), p.end() };
}

SP1200Processor::SP1200Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", makeLayout())
{
    for (auto& c : chops) c.store (-1.0);
    for (auto& v : padTune) v.store (0.f);
    for (auto& v : padDecay) v.store (1.f);
    for (auto& v : padLevel) v.store (0.8f);
    for (auto& v : voicePad) v.store (-1);
    for (auto& v : voicePos) v.store (0.0);
    for (auto& v : stemHave) v.store (false);
    for (auto id : { "crunch", "crunchamt", "gain", "sbpm" }) apvts.addParameterListener (id, this);
    startTimer (100);
}

SP1200Processor::~SP1200Processor()
{
    stopTimer();
    for (auto id : { "crunch", "crunchamt", "gain", "sbpm" }) apvts.removeParameterListener (id, this);
    if (auto* c = activeChild.load()) c->kill();
    pool.removeAllJobs (true, 30000);
}

int SP1200Processor::nChops() const { return 8 * ((int) param ("nchops") + 1); }

float SP1200Processor::getPadValue (int mode, int pad) const
{
    pad = jlimit (0, kPads - 1, pad);
    return mode == 0 ? padTune[(size_t) pad].load() : mode == 1 ? padDecay[(size_t) pad].load() : padLevel[(size_t) pad].load();
}

void SP1200Processor::setPadValue (int mode, int pad, float v)
{
    pad = jlimit (0, kPads - 1, pad);
    if (mode == 0) padTune[(size_t) pad].store (jlimit (-12.f, 12.f, v));
    else if (mode == 1) padDecay[(size_t) pad].store (jlimit (0.f, 1.f, v));
    else padLevel[(size_t) pad].store (jlimit (0.f, 1.f, v));
}

String SP1200Processor::keyName() const
{
    if (! hasSample.load()) return "--";
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int shift = (int) std::lround (param ("keyshift"));
    const int r = ((detRoot.load() + shift) % 12 + 12) % 12;
    String s = String (n[r]) + (detMinor.load() ? "m" : "");
    if (shift != 0) s << (shift > 0 ? " +" : " ") << shift;
    return s;
}

void SP1200Processor::setParam (const String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void SP1200Processor::pushParam (const String& id, float v)
{
    WeakReference<SP1200Processor> weak (this);
    MessageManager::callAsync ([weak, id, v] { if (weak != nullptr) weak->setParam (id, v); });
}

void SP1200Processor::parameterChanged (const String& id, float v)
{
    if (id == "sbpm") { sbpmEff.store ((double) v); beatsDirtyAt.store (Time::getMillisecondCounter()); beatsDirty.store (true); }
    else { convDirtyAt.store (Time::getMillisecondCounter()); convDirty.store (true); }
}

// =====================================================================================================
//  message-thread timer: debounced re-render when the converter settings or the tempo/key change
// =====================================================================================================
double SP1200Processor::stretchBpm() const
{
    const double b = jmax (1.0, sbpmEff.load()), h = hostBpmA.load();
    static const double mult[3] = { 0.5, 1.0, 2.0 };
    if (param ("autooct") < 0.5f || h < 20.0) { octIdx.store (1); return b; }
    // half, same or double speed: whichever needs the least stretching, but only switch when the other one is clearly better,
    // so the chops do not suddenly turn into half-time or double-time while the tempo is moved
    double d[3]; for (int i = 0; i < 3; ++i) d[i] = std::abs (std::log (h / (b * mult[i])));
    int cur = octIdx.load(), best = 0; for (int i = 1; i < 3; ++i) if (d[i] < d[best]) best = i;
    if (best != cur && d[best] < d[cur] - 0.25) cur = best;
    octIdx.store (cur);
    return b * mult[cur];
}

double SP1200Processor::stretchTarget() const
{
    if (param ("keepstretch") < 0.5f) return 1.0;
    const double T = hostBpmA.load() / jmax (1.0, stretchBpm());
    const double S = jlimit (0.25, 4.0, T / std::pow (2.0, (double) param ("keyshift") / 12.0));
    return std::abs (S - 1.0) > 0.002 ? S : 1.0;
}

void SP1200Processor::timerCallback()
{
    const auto now = Time::getMillisecondCounter();
    {
        const ScopedLock sl (retireLock);
        retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.t > 3000; }), retired.end());
    }
    if (! hasSample.load() || jobs.load() > 0) return;

    if (beatsDirty.load() && now - beatsDirtyAt.load() > 250) { beatsDirty.store (false); post ("BEATS", [this] { updateBeats(); }, false); return; }
    if (convDirty.load())
    {
        if (now - convDirtyAt.load() > 350) { convDirty.store (false); post ("CONVERTING", [this] { buildAudio (true); }, false); }
        return;
    }
    const double want = stretchTarget();
    double have = 1.0;
    { const SpinLock::ScopedLockType sl (audioLock); if (audio) have = audio->S; }
    if (std::abs (want - have) > 0.003 * have)
    {
        if (std::abs (want - pendingS) > 1e-9) { pendingS = want; pendingAt = now; }
        else if (now - pendingAt > 250) { pendingS = -1.0; post ("TIME-STRETCHING", [this] { buildAudio (false); }, false); }
    }
    else pendingS = -1.0;
}

// =====================================================================================================
//  worker thread: loading, analysis, rendering
// =====================================================================================================
void SP1200Processor::logLine (const String& t)
{
    static CriticalSection cs; const ScopedLock sl (cs);
    File::getSpecialLocation (File::tempDirectory).getChildFile ("SP1200_log.txt")
        .appendText (Time::getCurrentTime().toString (false, true, true, true) + "  " + t + "\n");
}

void SP1200Processor::post (const String& text, std::function<void()> fn, bool spinner)
{
    if (spinner) { ++busy; setBusyText (text); }
    ++jobs;
    logLine ("start: " + text);
    pool.addJob ([this, text, spinner, fn = std::move (fn)]
    {
        const auto t0 = Time::getMillisecondCounter();
        try { fn(); }
        catch (const std::exception& e) { setStatus ("ERROR - SEE SP1200_LOG.TXT"); logLine (String ("EXCEPTION in ") + text + ": " + e.what()); }
        catch (...) { setStatus ("ERROR - SEE SP1200_LOG.TXT"); logLine ("EXCEPTION in " + text); }
        logLine ("done: " + text + " (" + String ((int) (Time::getMillisecondCounter() - t0)) + " ms)");
        --jobs;
        if (spinner) --busy;
    });
}

static std::vector<float> readMono (const File& f, double& sr)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels == 0) return {};
    sr = r->sampleRate;
    const int64 n = jmin ((int64) (sr * 900.0), r->lengthInSamples);
    const int chans = (int) r->numChannels;
    std::vector<float> out ((size_t) n, 0.f);
    const int blockSize = 65536;
    AudioBuffer<float> blk (chans, blockSize);
    for (int64 pos = 0; pos < n; pos += blockSize)
    {
        const int num = (int) jmin ((int64) blockSize, n - pos);
        blk.clear();
        r->read (&blk, 0, num, pos, true, chans > 1);
        for (int c = 0; c < chans; ++c)
        {
            const float* d = blk.getReadPointer (c);
            for (int i = 0; i < num; ++i) out[(size_t) (pos + i)] += d[i] / (float) chans;
        }
    }
    return out;
}

static int stemKindFromName (const String& name)
{
    const auto s = name.toLowerCase();
    if (s.contains ("drum") || s.contains ("perc")) return 1;
    if (s.contains ("bass")) return 2;
    if (s.contains ("vocal") || s.contains ("vox") || s.contains ("acap")) return 3;
    if (s.contains ("key") || s.contains ("piano") || s.contains ("other") || s.contains ("instrument") || s.contains ("synth") || s.contains ("melod")) return 4;
    return 0;
}

void SP1200Processor::loadFiles (const Array<File>& files)
{
    Array<File> sorted (files);
    std::stable_sort (sorted.begin(), sorted.end(), [] (const File& a, const File& b)
                      { return (stemKindFromName (a.getFileName()) > 0) < (stemKindFromName (b.getFileName()) > 0); });
    for (const auto& f : sorted)
    {
        const File ff (f);
        post ("LOADING " + ff.getFileName().toUpperCase().substring (0, 18), [this, ff] { loadFileJob (ff); });
    }
}

void SP1200Processor::loadFileJob (const File& f)
{
    double sr = 44100.0;
    auto m = readMono (f, sr);
    if (m.empty()) { setStatus ("CANNOT READ FILE"); logLine ("cannot read " + f.getFullPathName()); return; }
    logLine (String ("read ") + f.getFullPathName() + " samples=" + String ((int64) m.size()) + " sr=" + String (sr));
    const double d = (double) m.size() / sr;
    const int kind = stemKindFromName (f.getFileName());
    if (kind > 0 && ! src[0].empty() && std::abs (d - srcDur) < 0.03 * srcDur)
    {
        addStem (kind, std::move (m), sr, f);
        buildAudio (true);
        setStatus (String ("STEM LOADED: ") + (kind == 1 ? "DRUMS" : kind == 2 ? "BASS" : kind == 3 ? "VOCALS" : "KEYS"));
        pushParam ("stem", (float) kind);
    }
    else setMain (std::move (m), sr, f, true);
}

std::vector<float> SP1200Processor::fitToMain (const std::vector<float>& in, double sr) const
{
    std::vector<float> out (src[0].size(), 0.f);
    const double ratio = sr / srcSR;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double x = (double) i * ratio; const size_t i0 = (size_t) x;
        if (i0 + 1 >= in.size()) break;
        const float fr = (float) (x - (double) i0);
        out[i] = in[i0] * (1.f - fr) + in[i0 + 1] * fr;
    }
    return out;
}

void SP1200Processor::addStem (int kind, std::vector<float> m, double sr, const File& f)
{
    src[(size_t) kind] = fitToMain (m, sr);
    stemHave[(size_t) kind].store (true);
    const ScopedLock sl (uiLock);
    stemPath[(size_t) kind] = f;
}

void SP1200Processor::setMain (std::vector<float> m, double sr, const File& f, bool autoChop)
{
    src[0] = std::move (m); srcSR = sr; srcDur = (double) src[0].size() / sr;
    for (int k = 1; k < kStems; ++k) { src[(size_t) k].clear(); stemHave[(size_t) k].store (false); }
    stemHave[0].store (true);
    convCache.reset();
    durA.store (srcDur);
    hasSample.store (true);
    {
        const ScopedLock sl (uiLock);
        filePath = f; fileName = f.getFileName();
        for (auto& p : stemPath) p = File();
    }

    setBusyText ("ANALYSING RHYTHM AND KEY");
    flux = sp::onsetEnvelope (src[0], srcSR);
    const auto tp = sp::analyseTempo (flux);
    const auto key = sp::detectKey (src[0], srcSR);
    detRoot.store (key.root); detMinor.store (key.minor);
    if (autoChop && tp.ok) { sbpmEff.store (tp.bpm); pushParam ("sbpm", (float) tp.bpm); }
    else sbpmEff.store ((double) param ("sbpm"));

    downbeat.store (-1.0);
    updateBeats();
    computePeaks();
    if (autoChop) { setChopsFrom (sp::findSamples (flux, srcDur, nChops())); chopKind.store (1); }
    buildAudio (true);
    setStatus (f.getFileName());
    if (autoChop) pushParam ("stem", 0.f);
}

void SP1200Processor::computePeaks()
{
    const int cols = 2048;
    std::vector<std::pair<float, float>> pk ((size_t) cols, { 0.f, 0.f });
    const auto& m = src[0];
    if (! m.empty())
    {
        const double spp = (double) m.size() / cols;
        for (int x = 0; x < cols; ++x)
        {
            const size_t a = (size_t) (x * spp), b = jmin (m.size(), (size_t) ((x + 1) * spp));
            const size_t st = jmax<size_t> (1, (b - a) / 64);
            float mn = 0.f, mx = 0.f;
            for (size_t i = a; i < b; i += st) { mn = jmin (mn, m[i]); mx = jmax (mx, m[i]); }
            pk[(size_t) x] = { mn, mx };
        }
    }
    { const ScopedLock sl (uiLock); peaks = std::move (pk); }
    ++peaksVer;
}

void SP1200Processor::buildAudio (bool redoConv)
{
    if (src[0].empty()) return;
    const bool crunch = param ("crunch") > 0.5f;
    const float cr = param ("crunchamt");
    // auto input level: the loudest peak of the full mix lands at -6 dBFS before the Gain knob, like setting the input gain on the real machine
    float peak = 1.0e-6f; for (float v : src[0]) peak = jmax (peak, std::abs (v));
    const float g = param ("gain") * 0.5f / peak;
    if (redoConv || convCache == nullptr)
    {
        setBusyText ("12-BIT CONVERSION");
        auto cc = std::make_shared<Conv>();
        for (size_t k = 0; k < (size_t) kStems; ++k)
            if (! src[k].empty()) cc->buf[k] = sp::convert (src[k], srcSR, crunch, cr, g, kSR);
        convCache = cc;
    }
    const double S = stretchTarget();
    auto a = std::make_shared<Audio>();
    a->conv = convCache; a->dur = srcDur; a->S = S;
    if (S != 1.0)
    {
        setBusyText ("TIME-STRETCHING");
        // stretch the source first and then run it through the converter, so the 12-bit capture happens after the stretch
        for (size_t k = 0; k < (size_t) kStems; ++k)
            if (! src[k].empty()) a->str[k] = sp::convert (sp::wsola (src[k], S, srcSR), srcSR, crunch, cr, g, kSR);
    }
    publish (a);
}

std::vector<std::pair<float, float>> SP1200Processor::getPeaksRange (double t0, double t1, int cols) const
{
    std::vector<std::pair<float, float>> out ((size_t) jmax (1, cols), { 0.f, 0.f });
    std::shared_ptr<const Audio> a;
    { const SpinLock::ScopedLockType sl (audioLock); a = audio; }
    if (a == nullptr || a->conv == nullptr || a->conv->buf[0].empty() || t1 <= t0) return out;
    const auto& b = a->conv->buf[0];
    const double spc = (t1 - t0) * kSR / (double) out.size();
    for (size_t x = 0; x < out.size(); ++x)
    {
        const double fa = t0 * kSR + (double) x * spc, fb = fa + spc;
        if (fb < 0.0 || fa >= (double) b.size()) continue;
        const size_t ia = (size_t) jmax (0.0, fa), ib = jmin (b.size(), (size_t) jmax (0.0, fb) + 1);
        const size_t st = jmax<size_t> (1, (ib - ia) / 48);
        float mn = 0.f, mx = 0.f;
        for (size_t i = ia; i < ib; i += st) { mn = jmin (mn, b[i]); mx = jmax (mx, b[i]); }
        out[x] = { mn, mx };
    }
    return out;
}

void SP1200Processor::publish (std::shared_ptr<const Audio> a)
{
    std::shared_ptr<const Audio> old;
    {
        const SpinLock::ScopedLockType sl (audioLock);
        old = audio; audio = std::move (a);
    }
    const ScopedLock sl (retireLock);
    retired.push_back ({ std::move (old), Time::getMillisecondCounter() });
}

void SP1200Processor::setChopsFrom (const std::vector<double>& t)
{
    const int n = nChops();
    for (int i = 0; i < kPads; ++i)
        chops[(size_t) i].store (i < n && i < (int) t.size() ? jlimit (0.0, srcDur, t[(size_t) i]) : -1.0);
}

// ---- chop tools (queued to the worker)
void SP1200Processor::findSamples()
{
    post ("FINDING SAMPLES", [this]
    {
        if (src[0].empty()) return;
        setChopsFrom (sp::findSamples (flux, srcDur, nChops())); chopKind.store (1);
        setStatus ("FOUND " + String (nChops()) + " SAMPLES");
    });
}

void SP1200Processor::beatChop()
{
    post ("FINDING THE BEAT", [this]
    {
        if (src[0].empty()) return;
        static const double grid[] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 };
        const int gi = jlimit (0, 6, (int) param ("griddiv"));
        double used = 0;
        auto t = sp::beatChops (flux, sbpmEff.load(), srcDur, nChops(), grid[gi], &used, downbeat.load());
        updateBeats();
        if (t.size() < 2) { setStatus ("NO BEAT FOUND - CHECK BPM"); return; }
        setChopsFrom (t); chopKind.store (2);
        setStatus ("BEAT CHOP " + String ((int) t.size()) + " X " + String (used) + " BEATS");
    });
}

void SP1200Processor::updateBeats()
{
    if (src[0].empty()) return;
    auto b = sp::trackBeats (flux, sbpmEff.load());
    const ScopedLock sl (uiLock); beats = std::move (b);
}

void SP1200Processor::setSampleBpm (double v)
{
    v = jlimit (40.0, 240.0, v);
    sbpmEff.store (v); setParam ("sbpm", (float) v);
    beatsDirtyAt.store (Time::getMillisecondCounter()); beatsDirty.store (true);
    if (chopKind.load() == 2) beatChop();
}

void SP1200Processor::setDownbeat (double t)
{
    downbeat.store (t);
    if (t >= 0 && chopKind.load() == 2) beatChop();
}

void SP1200Processor::randomChops()
{
    post ("SETTING RANDOM CHOPS", [this]
    {
        if (src[0].empty()) return;
        setChopsFrom (sp::randomChops (srcDur, nChops(), (uint32) Random::getSystemRandom().nextInt())); chopKind.store (3);
        setStatus ("RANDOM CHOPS SET");
    });
}

void SP1200Processor::clearChops()
{
    for (auto& c : chops) c.store (-1.0);
    setStatus ("CHOPS CLEARED");
}

void SP1200Processor::detectBpm()
{
    post ("DETECTING BPM", [this]
    {
        if (src[0].empty()) return;
        const auto tp = sp::analyseTempo (flux);
        if (! tp.ok) { setStatus ("BPM NOT FOUND"); return; }
        sbpmEff.store (tp.bpm); pushParam ("sbpm", (float) tp.bpm);
        setStatus ("BPM " + String (tp.bpm, 1));
        updateBeats();
        if (chopKind.load() == 2) beatChop();
    });
}

// ---- stem separation by running the free Demucs program (if installed)
void SP1200Processor::separateStems() { post ("SEPARATING STEMS - A FEW MINUTES", [this] { separateStemsJob(); }); }

void SP1200Processor::separateStemsJob()
{
    File in; { const ScopedLock sl (uiLock); in = filePath; }
    if (! in.existsAsFile() || src[0].empty()) { setStatus ("LOAD A SAMPLE FIRST"); return; }

    const auto outDir = File::getSpecialLocation (File::tempDirectory).getChildFile ("SP1200Stems").getChildFile (String::toHexString (in.getFullPathName().hashCode64()));
    outDir.createDirectory();

    // hand Demucs a plain WAV so it never needs ffmpeg (works for mp3, flac, ... too)
    const auto wav = outDir.getChildFile ("input.wav");
    {
        wav.deleteFile();
        WavAudioFormat wf;
        if (auto* fos = new FileOutputStream (wav))
        {
            if (fos->failedToOpen()) { delete fos; }
            else if (std::unique_ptr<AudioFormatWriter> w { wf.createWriterFor (fos, srcSR, 2, 24, {}, 0) })
            {
                AudioBuffer<float> ab (2, (int) src[0].size());
                ab.copyFrom (0, 0, src[0].data(), (int) src[0].size()); ab.copyFrom (1, 0, src[0].data(), (int) src[0].size());
                w->writeFromAudioSampleBuffer (ab, 0, ab.getNumSamples());
            }
        }
    }
    if (! wav.existsAsFile()) { setStatus ("CANNOT WRITE TEMP FILE"); return; }

    const StringArray tail { "-n", "htdemucs", "--out", outDir.getFullPathName(), wav.getFullPathName() };

    // every real Python we can find (the Microsoft Store 'python' stub is not one of them)
    StringArray pythons;
    auto addPy = [&] (const File& f) { if (f.existsAsFile() && ! pythons.contains (f.getFullPathName())) pythons.add (f.getFullPathName()); };
    auto scan = [&] (const File& dir)
    {
        if (! dir.isDirectory()) return;
        auto kids = dir.findChildFiles (File::findDirectories, false, "Python3*");
        kids.sort();
        for (int i = kids.size(); --i >= 0;) addPy (kids[i].getChildFile ("python.exe"));
    };
    scan (File (SystemStats::getEnvironmentVariable ("LOCALAPPDATA", "")).getChildFile ("Programs").getChildFile ("Python"));
    scan (File ("C:\\Program Files")); scan (File ("C:\\Program Files (x86)")); scan (File ("C:\\"));
    scan (File (SystemStats::getEnvironmentVariable ("APPDATA", "")).getParentDirectory().getChildFile ("Local").getChildFile ("Programs").getChildFile ("Python"));

    std::vector<StringArray> tries;
    auto addTry = [&] (StringArray head) { head.addArray (tail); tries.push_back (head); };
    addTry ({ "demucs" });
    for (auto& p : pythons) addTry ({ p, "-m", "demucs" });
    addTry ({ "py", "-3", "-m", "demucs" });
    addTry ({ "python", "-m", "demucs" });
    addTry ({ "python3", "-m", "demucs" });

    bool ok = false, sawDemucsMissing = false; String log, pyUsed;
    for (auto& cmd : tries)
    {
        ChildProcess cp;
        activeChild.store (&cp);
        if (! cp.start (cmd, ChildProcess::wantStdErr | ChildProcess::wantStdOut)) { activeChild.store (nullptr); continue; }
        log = cp.readAllProcessOutput();
        cp.waitForProcessToFinish (-1);
        const auto code = cp.getExitCode();
        activeChild.store (nullptr);
        logLine ("separate: " + cmd.joinIntoString (" ").substring (0, 120) + " -> exit " + String ((int) code) + " " + log.getLastCharacters (160).replaceCharacters ("\r\n", "  "));
        if (code == 0) { ok = true; break; }
        if (log.containsIgnoreCase ("No module named")) { sawDemucsMissing = true; pyUsed = cmd[0] == "py" ? "py -3" : cmd[0]; continue; }
        const bool missing = log.containsIgnoreCase ("not recognized") || log.containsIgnoreCase ("was not found") || code == 9009 || code == 127 || log.trim().isEmpty();
        if (! missing) break;                                                           // Demucs itself ran but failed
    }

    int got = 0;
    if (ok)
    {
        static const char* names[] = { "", "drums", "bass", "vocals", "other" };
        const auto stemDir = outDir.getChildFile ("htdemucs").getChildFile (wav.getFileNameWithoutExtension());
        for (int k = 1; k <= 4; ++k)
        {
            File f = stemDir.getChildFile (String (names[k]) + ".wav");
            if (! f.existsAsFile())
            {
                const auto found = outDir.findChildFiles (File::findFiles, true, String (names[k]) + ".wav");
                if (found.size() > 0) f = found.getFirst();
            }
            if (! f.existsAsFile()) continue;
            double sr = 44100.0; auto m = readMono (f, sr);
            if (! m.empty()) { addStem (k, std::move (m), sr, f); ++got; }
        }
        if (got > 0) { buildAudio (true); setStatus ("STEMS READY - PICK ONE"); return; }
    }

    String msg;
    if (sawDemucsMissing)
        msg = "Python is installed (" + pyUsed + ") but the Demucs add-on is not.\n\n"
              "Open Command Prompt and run this once (it downloads about 2 GB):\n\n    \"" + pyUsed + "\" -m pip install demucs\n\n"
              "Then press SEPARATE STEMS again. The first run also downloads the AI model, so give it a few minutes.";
    else if (! ok && log.isNotEmpty() && ! log.containsIgnoreCase ("was not found") && ! log.containsIgnoreCase ("not recognized"))
        msg = "Demucs started but did not finish correctly.\n\nLast output:\n" + log.getLastCharacters (500);
    else
        msg = "Stem separation needs Python and the free Demucs program, and Windows could not find Python.\n\n"
              "1. Install Python from python.org/downloads and tick \"Add python.exe to PATH\" in the installer.\n"
              "2. Open Command Prompt and run:   pip install demucs\n"
              "3. Press SEPARATE STEMS again.\n\n"
              "If Windows opens the Microsoft Store or says \"Python was not found\": Settings > Apps > Advanced app settings > App execution aliases, "
              "turn OFF the two 'python' entries.\n\n"
              "No Python? Split the song with FL Studio's own stem separation and drop the stem files onto this plugin instead (drums / bass / vocals / other).";
    setStatus ("STEM SEPARATION FAILED");
    MessageManager::callAsync ([msg] { AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Stem separation", msg); });
}

// =====================================================================================================
//  audio thread
// =====================================================================================================
void SP1200Processor::pushEvent (int type, int pad, float vel)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) { auto& e = events[(size_t) s1]; e.type = type; e.pad = pad; e.vel = vel; fifo.finishedWrite (1); }
}

bool SP1200Processor::chopRange (double dur, int pad, double& s, double& e) const
{
    const double p = chops[(size_t) pad].load();
    if (p < 0 || dur <= 0) return false;
    double nx = dur;
    for (auto& c : chops) { const double v = c.load(); if (v > p + 1e-4 && v < nx) nx = v; }
    s = p;
    e = (int) param ("playmode") == 0 ? dur : jmin (nx, p + kMaxChop);
    return e > s;
}

bool SP1200Processor::memOk (double dur, int pad) const
{
    if (param ("nomem") > 0.5f || (int) param ("playmode") == 0) return true;
    double cum = 0;
    for (int i = 0; i <= pad; ++i)
    {
        const double p = chops[(size_t) i].load(); if (p < 0) continue;
        double nx = dur;
        for (auto& c : chops) { const double v = c.load(); if (v > p + 1e-4 && v < nx) nx = v; }
        cum += jmin (nx, p + kMaxChop) - p;
    }
    return cum <= kMem;
}

void SP1200Processor::trigger (const Audio& a, int pad, float vel)
{
    if (pad < 0 || pad >= kPads) return;
    double s, e;
    if (! chopRange (a.dur, pad, s, e) || ! memOk (a.dur, pad)) return;

    int st = (int) param ("stem");
    if (st < 0 || st >= kStems || a.conv->buf[(size_t) st].empty()) st = 0;

    const double keyS = param ("keyshift"), pt = padTune[(size_t) pad].load();
    const double Pg = std::pow (2.0, (keyS + pt) / 12.0);
    const double T = hostBpm / jmax (1.0, stretchBpm());
    const bool keep = param ("keepstretch") > 0.5f;
    const double Skey = jlimit (0.25, 4.0, T / std::pow (2.0, keyS / 12.0));
    bool useStr = false; double rate = T * Pg;                      // tape-style when 'keep pitch' is off
    if (keep)
    {
        if (a.S != 1.0 && std::abs (a.S - Skey) <= 0.003 * Skey && ! a.str[(size_t) st].empty()) { useStr = true; rate = Pg; }
        else if (std::abs (Skey - a.S) > 0.003 * Skey) rate = Skey * Pg;   // new tempo, stretch still rendering: keep the TIMING right for now (pitch follows once it is ready)
        else rate = Pg;
    }
    const auto& buf = useStr ? a.str[(size_t) st] : a.conv->buf[(size_t) st];
    if (buf.size() < 8) return;
    const double scale = useStr ? 1.0 / a.S : 1.0;

    // release what this note replaces
    const bool mono = param ("mono") > 0.5f;
    const float relStep = (float) (1.0 / (0.003 * outSR));
    for (auto& v : voices) if (v.on && ! v.rel && (mono || v.pad == pad)) { v.rel = true; v.relGain = 1.f; v.relStep = relStep; }

    Voice nv;
    nv.on = true; nv.pad = pad; nv.stem = st; nv.useStr = useStr; nv.srcScale = useStr ? a.S : 1.0;
    nv.pos = s * kSR * scale; nv.end = jmin (e * kSR * scale, (double) buf.size() - 2.0);
    if (nv.pos >= nv.end) return;
    nv.step = rate * kSR / outSR; nv.tph = 1.0;
    {   // the real machine adds a 7-bit pitch number into an accumulator each channel cycle: the address advances by AO + carry,
        // so the achievable read speeds are multiples of 1/128 (service manual, pitch-shifting theory). Only the authentic path uses this.
        const double rc = std::min (rate, 255.0 / 128.0);
        const int ao = rc >= 1.0 ? 1 : 0;
        nv.rateT = ao + std::round ((rc - ao) * 128.0) / 128.0;
    }
    nv.gain = vel * padLevel[(size_t) pad].load() * 1.25f * param ("level") * 0.8f;
    nv.noiseAmp = (float) std::pow (10.0, (-90.0 + 40.0 * (double) param ("noise")) / 20.0) * 0.5f;
    { const double ax = (double) param ("attack"); const double ms = 400.0 * ax * ax; if (ms > 0.3) { nv.atk = 0.f; nv.atkStep = (float) (1.0 / (ms * 0.001 * outSR)); } }
    nv.age = ++counter;
    const double dec = padDecay[(size_t) pad].load();
    if (dec < 0.995)
    {
        const double durOut = jmin ((nv.end - nv.pos) / nv.step, kMaxChop * outSR);
        nv.dcoef = (float) std::pow (0.001, 1.0 / jmax (100.0, durOut * dec * dec));
    }

    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.on) { slot = &v; break; }
    if (slot == nullptr) { slot = &voices[0]; for (auto& v : voices) if (v.age < slot->age) slot = &v; }
    *slot = nv;
}

void SP1200Processor::releasePad (int pad)
{
    if ((int) param ("playmode") == 2) return;                      // one-shot plays to the end
    for (auto& v : voices)
        if (v.on && v.pad == pad && ! v.rel) { v.rel = true; v.relGain = 1.f; v.relStep = (float) (1.0 / ((0.008 + 1.5 * (double) param ("release") * (double) param ("release")) * outSR)); }
}

void SP1200Processor::renderVoices (const Audio& a, AudioBuffer<float>& b, int from, int to)
{
    float* L = b.getWritePointer (0);
    float* R = b.getNumChannels() > 1 ? b.getWritePointer (1) : L;
    const bool smooth = param ("smooth") > 0.5f;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        const auto& pr = v.useStr ? a.str[(size_t) v.stem] : a.conv->buf[(size_t) v.stem];
        if (pr.size() < 8) { v.on = false; continue; }
        const size_t last = pr.size() - 1;
        for (int i = from; i < to; ++i)
        {
            if (v.pos >= v.end) { v.on = false; break; }
            float smp;
            if (smooth)
            {
                const size_t ip = jmin ((size_t) v.pos, last);
                const float fr = (float) (v.pos - (double) ip);
                smp = pr[ip] + (pr[jmin (ip + 1, last)] - pr[ip]) * fr;                                // "Smooth": linear interpolation between samples, tames the aliasing
            }
            else
            {   // the real machine: the DAC runs on a fixed 26.04 kHz clock; each tick it reads the address (truncated), holds it for one tick, then the
                // address advances by the pitch ratio. Pitching up therefore DROPS samples, pitching down REPEATS them (drop-sample), and nothing smooths the steps.
                v.tph += kSR / outSR;
                while (v.tph >= 1.0) { v.tph -= 1.0; v.held = pr[jmin ((size_t) v.pos, last)]; v.pos += v.rateT; }
                smp = v.held;
            }
            rng = rng * 1664525u + 1013904223u;
            const float nz = ((float) (rng >> 8) / 8388608.f - 1.f) * v.noiseAmp;
            float o = (smp * v.gain + nz * v.gain) * v.env * (float) std::min (1.0, (v.end - v.pos) / 104.0);
            if (v.atk < 1.f) { v.atk = jmin (1.f, v.atk + v.atkStep); o *= v.atk; }
            v.env *= v.dcoef;
            if (v.rel) { v.relGain -= v.relStep; if (v.relGain <= 0.f) { v.on = false; break; } o *= v.relGain; }
            L[i] += o; R[i] += o; if (smooth) v.pos += v.step;
        }
    }
}

void SP1200Processor::processBlock (AudioBuffer<float>& buf, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    buf.clear();

    std::shared_ptr<const Audio> a;
    { const SpinLock::ScopedLockType sl (audioLock); a = audio; }
    if (a.get() != lastAudio) { for (auto& v : voices) v.on = false; lastAudio = a.get(); }

    double hb = param ("hostbpm"); bool fromHost = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) if (*b > 20.0 && *b < 999.0) { hb = *b; fromHost = true; }
    hostHasBpm.store (fromHost);
    hostBpm = hb; hostBpmA.store (hb);

    auto allOff = [this] { for (auto& v : voices) v.on = false; };
    auto on = [&] (int pad, float vel) { if (a != nullptr) trigger (*a, pad, vel); selPad.store (pad); };

    // events from the on-screen pads
    {
        const int n = fifo.getNumReady();
        if (n > 0)
        {
            int s1, n1, s2, n2; fifo.prepareToRead (n, s1, n1, s2, n2);
            auto handle = [&] (const Ev& e) { if (e.type == 1) on (e.pad, e.vel); else if (e.type == 2) releasePad (e.pad); else if (e.type == 3) allOff(); };
            for (int i = 0; i < n1; ++i) handle (events[(size_t) (s1 + i)]);
            for (int i = 0; i < n2; ++i) handle (events[(size_t) (s2 + i)]);
            fifo.finishedRead (n1 + n2);
        }
    }

    int pos = 0;
    const int base = (int) param ("basenote"), total = buf.getNumSamples();
    for (const auto m : midi)
    {
        const int at = jlimit (0, total, m.samplePosition);
        if (a != nullptr) renderVoices (*a, buf, pos, at);
        pos = at;
        const auto msg = m.getMessage();
        if (msg.isAllNotesOff() || msg.isAllSoundOff()) { allOff(); continue; }
        if (msg.isNoteOn()) lastNote.store (msg.getNoteNumber());
        const int pad = msg.getNoteNumber() - base;
        if (pad < 0 || pad >= kPads) continue;
        if (msg.isNoteOn()) on (pad, msg.getFloatVelocity());
        else if (msg.isNoteOff()) releasePad (pad);
    }
    if (a != nullptr) renderVoices (*a, buf, pos, total);

    // master safety: transparent below 0.7, then a soft knee so several voices stacking never hard-clip
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        float* d = buf.getWritePointer (ch);
        for (int i = 0; i < total; ++i)
        {
            const float x = d[i], ax = std::abs (x);
            if (ax > 0.7f) d[i] = std::copysign (0.7f + 0.3f * std::tanh ((ax - 0.7f) / 0.3f), x);
        }
    }

    // live info for the display
    for (int i = 0; i < kVoices; ++i)
    {
        const auto& v = voices[(size_t) i];
        const bool live = v.on && ! v.rel;
        voicePad[(size_t) i].store (live ? v.pad : -1);
        voicePos[(size_t) i].store (live ? v.pos / kSR * v.srcScale : 0.0);
    }
}

// =====================================================================================================
//  state
// =====================================================================================================
static String joinD (const std::array<std::atomic<double>, 32>& a, int dp)
{ String s; for (auto& v : a) s << String (v.load(), dp) << ","; return s; }
static String joinF (const std::array<std::atomic<float>, 32>& a)
{ String s; for (auto& v : a) s << String (v.load(), 3) << ","; return s; }

void SP1200Processor::getStateInformation (MemoryBlock& dest)
{
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return;
    {
        const ScopedLock sl (uiLock);
        xml->setAttribute ("file", filePath.getFullPathName());
        for (int k = 1; k < kStems; ++k) xml->setAttribute ("stem" + String (k), stemPath[(size_t) k].getFullPathName());
    }
    xml->setAttribute ("chops", joinD (chops, 4));
    xml->setAttribute ("ptune", joinF (padTune));
    xml->setAttribute ("pdecay", joinF (padDecay));
    xml->setAttribute ("plevel", joinF (padLevel));
    copyXmlToBinary (*xml, dest);
}

void SP1200Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    apvts.replaceState (ValueTree::fromXml (*xml));

    auto parse = [] (const String& s) { return StringArray::fromTokens (s, ",", ""); };
    { auto t = parse (xml->getStringAttribute ("chops")); for (int i = 0; i < kPads && i < t.size(); ++i) chops[(size_t) i].store (t[i].getDoubleValue()); }
    { auto t = parse (xml->getStringAttribute ("ptune"));  for (int i = 0; i < kPads && i < t.size(); ++i) padTune[(size_t) i].store (t[i].getFloatValue()); }
    { auto t = parse (xml->getStringAttribute ("pdecay")); for (int i = 0; i < kPads && i < t.size(); ++i) padDecay[(size_t) i].store (t[i].getFloatValue()); }
    { auto t = parse (xml->getStringAttribute ("plevel")); for (int i = 0; i < kPads && i < t.size(); ++i) padLevel[(size_t) i].store (t[i].getFloatValue()); }
    sbpmEff.store ((double) param ("sbpm"));

    const File mainFile (xml->getStringAttribute ("file"));
    std::array<File, kStems> stems;
    for (int k = 1; k < kStems; ++k) stems[(size_t) k] = File (xml->getStringAttribute ("stem" + String (k)));
    if (! mainFile.existsAsFile()) return;

    post ("LOADING PROJECT", [this, mainFile, stems]
    {
        double sr = 44100.0;
        auto m = readMono (mainFile, sr);
        if (m.empty()) { setStatus ("SAMPLE FILE NOT FOUND"); return; }
        setMain (std::move (m), sr, mainFile, false);
        bool any = false;
        for (int k = 1; k < kStems; ++k)
        {
            if (! stems[(size_t) k].existsAsFile()) continue;
            double sr2 = 44100.0; auto s = readMono (stems[(size_t) k], sr2);
            if (! s.empty()) { addStem (k, std::move (s), sr2, stems[(size_t) k]); any = true; }
        }
        if (any) buildAudio (true);
    });
}

AudioProcessorEditor* SP1200Processor::createEditor() { return new SP1200Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SP1200Processor(); }
