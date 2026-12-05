#include "PluginProcessor.h"
#include "PluginEditor.h"
using namespace juce;

static const char* kNames[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

static AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "crunch", 1 }, "12-bit 26.04kHz", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "mono", 1 }, "Mono", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "gate", 1 }, "Gate", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "nomem", 1 }, "Bypass memory limit", false));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "hostbpm", 1 }, "Manual BPM (no host tempo)", NormalisableRange<float> (40.f, 240.f, 0.1f), 120.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "sbpm", 1 }, "Sample BPM", NormalisableRange<float> (40.f, 240.f, 0.1f), 120.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tune", 1 }, "Tune (st)", NormalisableRange<float> (-12.f, 12.f, 0.01f), 0.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay", NormalisableRange<float> (0.f, 1.f, 0.001f), 1.f));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "trigmode", 1 }, "Trigger points", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "crunchamt", 1 }, "Crunch", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.4f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "noise", 1 }, "Noise floor", NormalisableRange<float> (0.f, 1.f, 0.001f), 0.45f));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "basenote", 1 }, "Base note", 0, 96, 36));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "stem", 1 }, "Stem", StringArray { "Full mix", "Drums", "Bass", "Vocals", "Keys" }, 0));
    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "keyshift", 1 }, "Key shift (st)", -12, 12, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "keepstretch", 1 }, "Keep pitch when stretching", true));
    return { p.begin(), p.end() };
}

SP1200Processor::SP1200Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", makeLayout())
{
    chops.fill (-1.0);
    apvts.addParameterListener ("crunch", this);
    apvts.addParameterListener ("crunchamt", this);
}

SP1200Processor::~SP1200Processor() { cancelPendingUpdate(); apvts.removeParameterListener ("crunch", this); apvts.removeParameterListener ("crunchamt", this); }

void SP1200Processor::parameterChanged (const String&, float) { triggerAsyncUpdate(); }

void SP1200Processor::setParam (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

// WSOLA time stretch: S > 1 = faster/shorter, pitch unchanged
static std::vector<float> wsola (const std::vector<float>& x, double S)
{
    const int N = 1024, Hs = 256, D = 64;
    std::vector<float> w ((size_t) N);
    for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * MathConstants<float>::pi * (float) i / (float) N);
    const size_t nOut = (size_t) ((double) x.size() / S);
    std::vector<float> y (nOut + (size_t) N, 0.f);
    long prev = 0;
    for (long k = 0, o = 0; (size_t) o < nOut; ++k, o += Hs)
    {
        long a = (long) std::llround ((double) k * Hs * S);
        if (k > 0)
        {
            const long ref = prev + Hs; double bestC = -1e30; long bo = 0;
            for (long d = -D; d <= D; d += 4)
            {
                const long c = a + d; if (c < 0 || c + N >= (long) x.size()) continue;
                double sum = 0; for (int i = 0; i < N - Hs; i += 4) sum += (double) x[(size_t) (c + i)] * x[(size_t) (ref + i)];
                if (sum > bestC) { bestC = sum; bo = d; }
            }
            a += bo;
        }
        if (a < 0) a = 0;
        if (a + N >= (long) x.size()) break;
        for (int i = 0; i < N; ++i) y[(size_t) (o + i)] += x[(size_t) (a + i)] * w[(size_t) i];
        prev = a;
    }
    for (auto& v : y) v *= 0.5f;
    y.resize (nOut);
    return y;
}

double SP1200Processor::semisNow() const
{
    double s = param ("tune") + param ("keyshift");
    return s;
}

double SP1200Processor::stretchTarget() const
{
    if (param ("keepstretch") < 0.5f) return 1.0;
    const double T = hostBpm / jmax (1.0, (double) param ("sbpm"));
    const double S = T / std::pow (2.0, semisNow() / 12.0);
    return (S > 0.05 && S < 20.0 && std::abs (S - 1.0) > 0.002) ? S : 1.0;
}

String SP1200Processor::targetKeyName() const
{
    ScopedLock sl (lock);
    if (srcMono.empty()) return "-";
    const int shift = (int) std::round (param ("keyshift"));
    return String (kNames[((detRoot + shift) % 12 + 12) % 12]) + (detMinor ? " min" : " maj") + (shift != 0 ? String (" (") + (shift > 0 ? "+" : "") + String (shift) + ")" : String());
}

// ---- SP-1200 converter model: input filter, nearest-sample decimation to 26.04 kHz, 12-bit rounding (Crunch widens the filter, adds drive, and above 0.5 lowers the bit depth)
void SP1200Processor::rebuild()
{
    ScopedLock sl (lock);
    if (srcMono.empty()) return;
    const bool crunch = param ("crunch") > 0.5f;
    const float cr = param ("crunchamt");
    const double a = 1.0 - std::exp (-2.0 * MathConstants<double>::pi * 10000.0 * (1.0 + 0.6 * cr) / srcSR);
    const float dr = 1.f + 0.8f * cr;
    const float lv = cr <= 0.5f ? 2047.f : 2047.f * std::pow (2.f, -(cr - 0.5f) * 8.f);
    for (size_t k = 0; k < 5; ++k)
    {
        const auto& in = k == 0 ? srcMono : stemSrc[k];
        auto& out = procs[k];
        if (in.empty()) { out.clear(); continue; }
        const size_t outN = (size_t) (srcDur * kSR); const double step = srcSR / kSR;
        double nextIdx = 0; float y[4] = { 0, 0, 0, 0 };
        out.assign (outN, 0.f); size_t o = 0;
        for (size_t i = 0; i < in.size() && o < outN; ++i)
        {
            float x = in[i];
            for (int j = 0; j < 4; ++j) { y[j] += (float) a * (x - y[j]); x = y[j]; }
            if ((double) i >= nextIdx)
            {
                if (crunch) { x = jlimit (-1.f, 1.f, x); x += cr * (std::tanh (x * dr) / std::tanh (dr) - x); x = std::round (x * lv) / (lv + 1.f); }
                out[o++] = x; nextIdx += step;
            }
        }
    }
    const double S = stretchTarget();
    for (size_t k = 0; k < 5; ++k)
    {
        if (S == 1.0 || procs[k].empty()) stretched[k].clear();
        else stretched[k] = wsola (procs[k], S);
    }
    curS = S; lastReqS = S; wantS = S;
    for (auto& v : voices) v.on = false;
}

// ---- analysis
static void fluxOf (const std::vector<float>& m, std::vector<float>& fl, int h)
{
    const size_t N = m.size() / (size_t) h; std::vector<float> r (N); fl.assign (N, 0.f);
    for (size_t i = 0; i < N; ++i) { double s = 0; for (int j = 0; j < h; ++j) { float v = m[i * (size_t) h + (size_t) j]; s += v * v; } r[i] = (float) std::sqrt (s / h); }
    for (size_t i = 1; i < N; ++i) fl[i] = std::max (0.f, r[i] - r[i - 1]);
}

double SP1200Processor::detectBpm() const
{
    const int h = 512; std::vector<float> fl; fluxOf (srcMono, fl, h);
    const double rate = srcSR / h;
    const int lo = (int) std::floor (rate * 60 / 180), hi = (int) std::ceil (rate * 60 / 70);
    if (fl.size() < (size_t) hi + 4) return 120.0;
    std::vector<double> sc ((size_t) hi + 2, 0.0);
    for (int l = lo - 1; l <= hi + 1; ++l)
    { double s = 0; for (size_t i = (size_t) l; i < fl.size(); ++i) s += fl[i] * fl[i - (size_t) l]; sc[(size_t) l] = s / (double) (fl.size() - (size_t) l); }
    int bl = lo; for (int l = lo; l <= hi; ++l) if (sc[(size_t) l] > sc[(size_t) bl]) bl = l;
    const double A = sc[(size_t) bl - 1], B = sc[(size_t) bl], C = sc[(size_t) bl + 1], d = A - 2 * B + C;
    const double off = d != 0 ? 0.5 * (A - C) / d : 0;
    double bpm = 60 * rate / ((double) bl + off);
    while (bpm < 80) bpm *= 2; while (bpm > 160) bpm /= 2;
    return bpm;
}

std::vector<double> SP1200Processor::onsets() const
{
    const int h = 512; std::vector<float> fl; fluxOf (srcMono, fl, h);
    if (fl.size() < 4) return {};
    double mean = 0; for (auto v : fl) mean += v; mean /= (double) fl.size();
    std::vector<std::pair<float, double>> c;
    for (size_t i = 2; i + 1 < fl.size(); ++i)
        if (fl[i] > fl[i - 1] && fl[i] >= fl[i + 1] && fl[i] > mean * 1.5)
            c.push_back ({ fl[i], std::max (0.0, (double) (i - 1) * h / srcSR) });
    std::sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<double> pick;
    for (auto& o : c)
    {
        if (pick.size() >= 32) break;
        bool ok = true; for (auto p : pick) if (std::abs (p - o.second) <= 0.1) { ok = false; break; }
        if (ok) pick.push_back (o.second);
    }
    std::sort (pick.begin(), pick.end());
    return pick;
}

void SP1200Processor::detectKey()
{
    const int d = 4; const double sr = srcSR / d;
    const size_t len = std::min<size_t> (srcMono.size(), (size_t) (srcSR * 40)), st = (srcMono.size() - len) / 2;
    std::vector<float> x (len / (size_t) d);
    for (size_t i = 0; i < x.size(); ++i) { float s = 0; for (int j = 0; j < d; ++j) s += srcMono[st + i * (size_t) d + (size_t) j]; x[i] = s / d; }
    const int N = 8192; std::vector<float> w ((size_t) N);
    for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * MathConstants<float>::pi * (float) i / N);
    double ch[12] = {};
    for (size_t f = 0; f + (size_t) N <= x.size(); f += (size_t) N * 2)
        for (int n = 36; n < 84; ++n)
        {
            const double fr = 440.0 * std::pow (2.0, (n - 69) / 12.0), co = 2.0 * std::cos (2.0 * MathConstants<double>::pi * fr / sr);
            double s1 = 0, s2 = 0;
            for (int i = 0; i < N; ++i) { double s0 = x[f + (size_t) i] * w[(size_t) i] + co * s1 - s2; s2 = s1; s1 = s0; }
            ch[n % 12] += std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - co * s1 * s2));
        }
    const double MJ[12] = { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 };
    const double MN[12] = { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 };
    double ma = 0, mb = 0; for (int i = 0; i < 12; ++i) { ma += ch[i] / 12; mb += MJ[i] / 12; }
    double best = -9; detRoot = 0; detMinor = false;
    for (int r = 0; r < 12; ++r) for (int mn = 0; mn < 2; ++mn)
    {
        const double* p = mn ? MN : MJ; double pm = 0; for (int i = 0; i < 12; ++i) pm += p[i] / 12;
        double nu = 0, da = 0, db = 0;
        for (int i = 0; i < 12; ++i) { double u = ch[(i + r) % 12] - ma, v = p[i] - pm; nu += u * v; da += u * u; db += v * v; }
        double s = nu / std::sqrt (da * db + 1e-12);
        if (s > best) { best = s; detRoot = r; detMinor = mn == 1; }
    }
}

// ---- editor-facing API
bool SP1200Processor::loadFile (const File& f, bool autoChop)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return false;
    const int n = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 600));
    AudioBuffer<float> tmp ((int) r->numChannels, n);
    r->read (&tmp, 0, n, 0, true, true);
    std::vector<float> m ((size_t) n, 0.f);
    for (int c = 0; c < tmp.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) m[(size_t) i] += tmp.getSample (c, i) / (float) tmp.getNumChannels();
    int stemKind = 0;
    {
        ScopedLock sl (lock);
        const String nm = f.getFileName().toLowerCase();
        int kind = nm.contains ("drum") || nm.contains ("perc") ? 1 : nm.contains ("bass") ? 2
                 : (nm.contains ("vocal") || nm.contains ("vox") || nm.contains ("acap")) ? 3
                 : (nm.contains ("key") || nm.contains ("piano") || nm.contains ("other") || nm.contains ("synth")) ? 4 : 0;
        if (kind == 0) kind = (int) param ("stem");
        if (autoChop && ! srcMono.empty() && kind > 0)
        {
            m.resize (srcMono.size(), 0.f); stemSrc[(size_t) kind] = std::move (m); stemKind = kind;
        }
        else
        {
            srcMono = std::move (m); srcSR = r->sampleRate; srcDur = n / srcSR;
            fileName = f.getFileName(); filePath = f;
            for (auto& v : voices) v.on = false;
            for (auto& st : stemSrc) st.clear();
            detBpm = detectBpm(); detectKey();
            if (autoChop) { chops.fill (-1.0); }
        }
    }
    if (stemKind > 0) { rebuild(); setParam ("stem", (float) stemKind); return true; }
    setParam ("stem", 0.f);
    rebuild();
    if (autoChop) { setParam ("sbpm", (float) detBpm); findSamples(); }
    return true;
}

void SP1200Processor::findSamples()
{
    ScopedLock sl (lock); if (srcMono.empty()) return;
    auto o = onsets(); chops.fill (-1.0);
    if (o.empty()) { randomChops(); return; }
    for (size_t i = 0; i < o.size(); ++i) chops[i] = o[i];
}

void SP1200Processor::randomChops()
{
    ScopedLock sl (lock); if (srcMono.empty()) return;
    Random rnd; std::vector<double> t;
    while (t.size() < 32) { double v = rnd.nextDouble() * (srcDur - 0.1); bool ok = true; for (auto x : t) if (std::abs (x - v) <= 0.12) ok = false; if (ok) t.push_back (v); }
    std::sort (t.begin(), t.end()); chops.fill (-1.0);
    for (size_t i = 0; i < 32; ++i) chops[i] = t[i];
}

// Beat chop: finds the beat phase from the onset envelope, lays a grid at the Sample BPM and snaps grid points to nearby transients
void SP1200Processor::beatChop (double beatsPerSlice)
{
    ScopedLock sl (lock); if (srcMono.empty()) return;
    const int h = 512; std::vector<float> fl; fluxOf (srcMono, fl, h);
    if (fl.size() < 8) return;
    const double bpm = jmax (40.0, (double) param ("sbpm")), rate = srcSR / h, Pb = 60.0 / bpm * rate;
    double bestS = -1, bestPh = 0;
    for (double ph = 0; ph < Pb; ph += 0.5)
    { double s = 0; for (double q = ph; q < (double) fl.size() - 1; q += Pb) s += fl[(size_t) q]; if (s > bestS) { bestS = s; bestPh = ph; } }
    double mean = 0; for (auto v : fl) mean += v; mean /= (double) fl.size();
    std::vector<double> c;
    for (size_t i = 2; i + 1 < fl.size(); ++i)
        if (fl[i] > fl[i - 1] && fl[i] >= fl[i + 1] && fl[i] > mean * 1.5) c.push_back (std::max (0.0, (double) (i - 1) * h / srcSR));
    const double len = beatsPerSlice * 60.0 / bpm, t0 = bestPh * h / srcSR, first = c.empty() ? 0.0 : c.front();
    int j = std::max (0, (int) std::ceil ((first - len * 0.5 - t0) / len));
    chops.fill (-1.0);
    for (int n = 0; n < 32; ++n, ++j)
    {
        const double t = t0 + j * len; if (t >= srcDur - 0.05) break;
        double best = t, bd = std::min (0.05, len * 0.25);
        for (auto o : c) if (std::abs (o - t) < bd) { bd = std::abs (o - t); best = o; }
        chops[(size_t) n] = jlimit (0.0, srcDur, best);
    }
}

void SP1200Processor::clearChops() { ScopedLock sl (lock); chops.fill (-1.0); }
void SP1200Processor::setChop (int pad, double s) { ScopedLock sl (lock); chops[(size_t) jlimit (0, 31, pad)] = jlimit (0.0, srcDur, s); }
void SP1200Processor::redetectBpm() { double b; { ScopedLock sl (lock); if (srcMono.empty()) return; detBpm = b = detectBpm(); } setParam ("sbpm", (float) b); }

std::vector<std::pair<float, float>> SP1200Processor::getPeaks (int n) const
{
    ScopedLock sl (lock); std::vector<std::pair<float, float>> out;
    if (srcMono.empty() || n <= 0) return out;
    const double spp = (double) srcMono.size() / n;
    for (int x = 0; x < n; ++x)
    {
        size_t a = (size_t) (x * spp), b = std::min (srcMono.size(), (size_t) ((x + 1) * spp)); float mn = 0, mx = 0;
        size_t st = std::max<size_t> (1, (b - a) / 40);
        for (size_t i = a; i < b; i += st) { mn = std::min (mn, srcMono[i]); mx = std::max (mx, srcMono[i]); }
        out.push_back ({ mn, mx });
    }
    return out;
}

String SP1200Processor::info() const
{
    ScopedLock sl (lock);
    if (srcMono.empty()) return "Drop a sample or press LOAD";
    return fileName + "   key " + kNames[detRoot] + (detMinor ? " min" : " maj") + "   detected " + String (detBpm, 1) + " BPM";
}

// ---- playback
bool SP1200Processor::chopRange (int pad, double& s, double& e) const
{
    const double p = chops[(size_t) pad]; if (p < 0 || srcMono.empty()) return false;
    double nx = srcDur; for (auto c : chops) if (c > p + 1e-4 && c < nx) nx = c;
    s = p; e = param ("trigmode") > 0.5f ? srcDur : std::min (nx, p + kMaxChop); return e > s;
}

bool SP1200Processor::memOk (int pad) const
{
    if (param ("nomem") > 0.5f || param ("trigmode") > 0.5f) return true;
    double cum = 0;
    for (int i = 0; i <= pad; ++i) { double s, e; if (chopRange (i, s, e)) cum += e - s; }
    return cum <= kMem;
}

void SP1200Processor::trigger (int pad, float vel, bool gated)
{
    double s, e; if (! chopRange (pad, s, e) || ! memOk (pad)) return;
    const bool mono = param ("mono") > 0.5f;
    const float relStep = (float) (1.0 / (0.003 * outSR));
    for (auto& v : voices) if (v.on && ! v.rel && (mono || v.pad == pad)) { v.rel = true; v.relGain = 1; v.relStep = relStep; }
    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.on) { slot = &v; break; }
    if (slot == nullptr) { slot = &voices[0]; for (auto& v : voices) if (v.age < slot->age) slot = &v; }
    const double Pg = std::pow (2.0, semisNow() / 12.0), T = hostBpm / jmax (1.0, (double) param ("sbpm"));
    const bool keep = param ("keepstretch") > 0.5f; const double Sw = T / Pg;
    int st = (int) param ("stem"); if (procs[(size_t) st].empty()) st = 0;
    const bool useStr = keep && std::abs (Sw - 1.0) > 0.002 && ! stretched[(size_t) st].empty() && std::abs (curS - Sw) < 0.003 * Sw;
    const double rate = useStr ? Pg : (keep && std::abs (Sw - 1.0) <= 0.002 ? Pg : T * Pg);   // tape-style fallback while a stretch is pending
    const double posScale = useStr ? 1.0 / curS : 1.0;
    const auto& bufUsed = useStr ? stretched[(size_t) st] : procs[(size_t) st];
    Voice v; v.on = true; v.pad = pad; v.stem = st; v.useStretch = useStr; v.gated = gated; v.pos = s * kSR * posScale; v.end = jmin (e * kSR * posScale, (double) bufUsed.size() - 1);
    v.noiseAmp = (float) std::pow (10.0, (-90.0 + 40.0 * param ("noise")) / 20.0) * 0.5f;
    v.step = rate * kSR / outSR; v.gain = vel; v.age = ++counter;
    const double dec = param ("decay");
    if (dec < 0.995) { double durOut = (v.end - v.pos) / v.step; v.dcoef = (float) std::pow (0.001, 1.0 / jmax (100.0, durOut * dec * dec)); }
    *slot = v;
}

void SP1200Processor::releasePad (int pad)
{
    if (param ("gate") < 0.5f && param ("trigmode") < 0.5f) return;
    for (auto& v : voices) if (v.on && v.gated && v.pad == pad && ! v.rel) { v.rel = true; v.relGain = 1; v.relStep = (float) (1.0 / (0.008 * outSR)); }
}

void SP1200Processor::renderVoices (AudioBuffer<float>& b, int from, int to)
{
    float* L = b.getWritePointer (0); float* R = b.getWritePointer (1);
    const float a = 1.0f - std::exp (-2.0f * MathConstants<float>::pi * 11000.0f / (float) outSR); // 2-pole output filter
    for (auto& v : voices)
    {
        if (! v.on) continue;
        const auto& pr = v.useStretch ? stretched[(size_t) v.stem] : procs[(size_t) v.stem]; if (pr.empty()) { v.on = false; continue; }
        for (int i = from; i < to; ++i)
        {
            if (v.pos >= v.end) { v.on = false; break; }
            const size_t ip = (size_t) v.pos; const float fr = (float) (v.pos - (double) ip);
            const float s = pr[ip] * (1.f - fr) + pr[std::min (ip + 1, pr.size() - 1)] * fr;
            v.lp1 += a * (s - v.lp1); v.lp2 += a * (v.lp1 - v.lp2);
            rng = rng * 1664525u + 1013904223u; const float nz = ((float) (rng >> 8) / 8388608.f - 1.f) * v.noiseAmp;
            float o = (v.lp2 * v.gain + nz) * v.env * (float) std::min (1.0, (v.end - v.pos) / 104.0);
            v.env *= v.dcoef;
            if (v.rel) { v.relGain -= v.relStep; if (v.relGain <= 0) { v.on = false; break; } o *= v.relGain; }
            L[i] += o * 0.8f; R[i] += o * 0.8f; v.pos += v.step;
        }
    }
}

void SP1200Processor::processBlock (AudioBuffer<float>& buf, MidiBuffer& midi)
{
    buf.clear();
    ScopedTryLock sl (lock);
    if (! sl.isLocked() || procs[0].empty()) return;
    hostBpm = param ("hostbpm");
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) hostBpm = *b;
    wantS = stretchTarget();
    if (std::abs (wantS - lastReqS) > 0.003 * lastReqS)
    {
        const auto now = Time::getMillisecondCounter();
        if (changedAt == 0 || std::abs (wantS - curS) > 0.003 * curS) { if (changedAt == 0) changedAt = now; }
        if (now - changedAt > 400) { lastReqS = wantS; changedAt = 0; triggerAsyncUpdate(); }
    }
    else changedAt = 0;
    int pos = 0;
    for (auto m : midi)
    {
        renderVoices (buf, pos, m.samplePosition); pos = m.samplePosition;
        auto msg = m.getMessage(); const int pad = msg.getNoteNumber() - (int) param ("basenote");
        if (pad < 0 || pad > 31) continue;
        if (msg.isNoteOn()) trigger (pad, msg.getFloatVelocity(), true);
        else if (msg.isNoteOff()) releasePad (pad);
    }
    const int pv = previewPad.exchange (-1);
    if (pv >= 0) trigger (pv, 1.f, false);
    renderVoices (buf, pos, buf.getNumSamples());
}

// ---- state
void SP1200Processor::getStateInformation (MemoryBlock& dest)
{
    auto xml = apvts.copyState().createXml();
    { ScopedLock sl (lock); xml->setAttribute ("file", filePath.getFullPathName()); String c; for (auto v : chops) c << String (v, 4) << ","; xml->setAttribute ("chops", c); }
    copyXmlToBinary (*xml, dest);
}

void SP1200Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        apvts.replaceState (ValueTree::fromXml (*xml));
        File f (xml->getStringAttribute ("file"));
        if (f.existsAsFile() && loadFile (f, false))
        {
            auto t = StringArray::fromTokens (xml->getStringAttribute ("chops"), ",", "");
            ScopedLock sl (lock); for (int i = 0; i < 32 && i < t.size(); ++i) chops[(size_t) i] = t[i].getDoubleValue();
        }
    }
}

AudioProcessorEditor* SP1200Processor::createEditor() { return new SP1200Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SP1200Processor(); }
