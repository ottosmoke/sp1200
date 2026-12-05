#pragma once
// Plain C++17 analysis / DSP code (no JUCE dependency, so it can be unit tested on its own).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

namespace sp
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kChopLead = 0.0;   // seconds: chops land this much before the detected hit

// ------------------------------------------------------------------ FFT (radix-2, split re/im)
struct FFT
{
    explicit FFT (int n_) : n (n_), cs ((size_t) n_ / 2), sn ((size_t) n_ / 2)
    {
        for (int i = 0; i < n / 2; ++i) { cs[(size_t) i] = (float) std::cos (-2.0 * kPi * i / n); sn[(size_t) i] = (float) std::sin (-2.0 * kPi * i / n); }
    }
    void run (float* re, float* im) const
    {
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    const float wr = cs[(size_t) (j * step)], wi = sn[(size_t) (j * step)];
                    const int a = i + j, b = i + j + half;
                    const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr;        im[a] += ti;
                }
        }
    }
    int n; std::vector<float> cs, sn;
};

// ------------------------------------------------------------------ onset strength envelope
struct Flux
{
    std::vector<float> o;      // onset strength per frame (local mean removed, >= 0)
    double rate = 0;           // frames per second
    double offsetSec = 0;      // time(i) = i / rate + offsetSec  (position of the transient the frame reports)
    bool empty() const { return o.empty(); }
    double time (double i) const { return i / rate + offsetSec; }
};

inline Flux onsetEnvelope (const std::vector<float>& m, double sr)
{
    Flux f;
    const int N = 512;
    const int hop = std::max (64, (int) std::lround (sr / 172.0));
    f.rate = sr / hop;
    f.offsetSec = -0.008;
    if (m.size() < (size_t) N * 4) return f;

    FFT fft (N);
    std::vector<float> win ((size_t) N), re ((size_t) N), im ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * i / N);
    const int kmin = 2, kmax = std::min (N / 2 - 1, (int) (9000.0 * N / sr));
    const size_t frames = (m.size() - (size_t) N) / (size_t) hop + 1;
    std::vector<float> flux (frames, 0.f), prev ((size_t) kmax + 1, 0.f);

    for (size_t fr = 0; fr < frames; ++fr)
    {
        const size_t s0 = fr * (size_t) hop;
        for (int j = 0; j < N; ++j) { re[(size_t) j] = m[s0 + (size_t) j] * win[(size_t) j]; im[(size_t) j] = 0.f; }
        fft.run (re.data(), im.data());
        float acc = 0.f;
        for (int k = kmin; k <= kmax; ++k)
        {
            const float mag = std::sqrt (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]);
            const float lm = std::log1p (mag);
            const float d = lm - prev[(size_t) k];
            if (d > 0.f) acc += d;
            prev[(size_t) k] = lm;
        }
        flux[fr] = acc;
    }

    // remove local mean (~0.35 s) and half-wave rectify
    const int w = std::max (3, (int) (f.rate * 0.35));
    std::vector<double> cum (frames + 1, 0.0);
    for (size_t i = 0; i < frames; ++i) cum[i + 1] = cum[i] + flux[i];
    f.o.assign (frames, 0.f);
    for (size_t i = 0; i < frames; ++i)
    {
        const size_t a = i > (size_t) w ? i - (size_t) w : 0, b = std::min (frames, i + (size_t) w + 1);
        const double mean = (cum[b] - cum[a]) / (double) (b - a);
        f.o[i] = (float) std::max (0.0, flux[i] - mean * 1.0);
    }
    return f;
}

inline double interpAt (const std::vector<float>& v, double x)
{
    if (x < 0 || v.size() < 2 || x >= (double) v.size() - 1) return 0.0;
    const size_t i = (size_t) x; const double fr = x - (double) i;
    return v[i] * (1.0 - fr) + v[i + 1] * fr;
}

inline std::vector<float> smooth3 (const std::vector<float>& o)
{
    std::vector<float> s (o.size(), 0.f);
    for (size_t i = 1; i + 1 < o.size(); ++i) s[i] = 0.25f * o[i - 1] + 0.5f * o[i] + 0.25f * o[i + 1];
    return s;
}

// ------------------------------------------------------------------ tempo
struct Tempo { double bpm = 120.0, phaseSec = 0.0; bool ok = false; };

// best beat phase (in frames) for a given period in frames; returns score
inline double bestPhase (const std::vector<float>& s, double P, double& phaseOut)
{
    double best = -1.0, bp = 0.0;
    for (double ph = 0.0; ph < P; ph += 0.5)
    {
        double sum = 0.0; int cnt = 0;
        for (double x = ph; x < (double) s.size() - 1; x += P) { sum += interpAt (s, x); ++cnt; }
        if (cnt > 0) sum /= cnt;
        if (sum > best) { best = sum; bp = ph; }
    }
    phaseOut = bp;
    return best;
}

inline Tempo analyseTempo (const Flux& f, double lo = 75.0, double hi = 150.0)
{
    Tempo t;
    if (f.o.size() < (size_t) (f.rate * 6)) return t;
    const auto s = smooth3 (f.o);
    const size_t N = s.size();

    const int lagMin = std::max (2, (int) std::floor (f.rate * 60.0 / 230.0)), lagMax = (int) std::ceil (f.rate * 60.0 / 45.0);
    std::vector<double> ac ((size_t) lagMax * 4 + 4, 0.0);
    const int maxLag = (int) std::min<size_t> (ac.size() - 2, N / 2);
    for (int l = lagMin; l <= maxLag; ++l)
    {
        double sum = 0.0;
        for (size_t i = 0; i + (size_t) l < N; ++i) sum += (double) s[i] * s[i + (size_t) l];
        ac[(size_t) l] = sum / (double) (N - (size_t) l);
    }
    auto at = [&] (int l) { return l <= maxLag ? ac[(size_t) l] : 0.0; };

    double bestScore = -1.0; int bestLag = lagMin;
    for (int l = lagMin; l <= std::min (lagMax, maxLag); ++l)
    {
        const double bpm = 60.0 * f.rate / l;
        const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 105.0) / 0.7, 2.0));
        const double sc = (at (l) + 0.5 * at (2 * l) + 0.25 * at (4 * l)) * prior;
        if (sc > bestScore) { bestScore = sc; bestLag = l; }
    }
    double lagF = bestLag;
    if (bestLag > lagMin && bestLag < maxLag)
    {
        const double a = ac[(size_t) bestLag - 1], b = ac[(size_t) bestLag], c = ac[(size_t) bestLag + 1], d = a - 2 * b + c;
        if (d != 0.0) lagF += 0.5 * (a - c) / d;
    }
    double bpm = 60.0 * f.rate / lagF;
    while (bpm < lo) bpm *= 2.0;
    while (bpm >= hi) bpm *= 0.5;

    // refine bpm + phase with a comb of beats over the whole sample
    double bestB = bpm, bestPh = 0.0, bestSc = -1.0;
    for (int k = -50; k <= 50; ++k)
    {
        const double b = bpm * (1.0 + 0.0004 * k);
        const double P = 60.0 / b * f.rate;
        double ph; const double sc = bestPhase (s, P, ph);
        if (sc > bestSc) { bestSc = sc; bestB = b; bestPh = ph; }
    }
    t.bpm = bestB; t.phaseSec = f.time (bestPh); t.ok = true;

    return t;
}

// ------------------------------------------------------------------ onsets
struct Onset { double t; float strength; };

inline std::vector<Onset> pickOnsets (const Flux& f, double thrStd = 0.5)
{
    std::vector<Onset> out;
    const auto& o = f.o; if (o.size() < 5) return out;
    double mean = 0, sq = 0; for (auto v : o) { mean += v; sq += (double) v * v; }
    mean /= (double) o.size(); const double sd = std::sqrt (std::max (0.0, sq / (double) o.size() - mean * mean));
    const double thr = mean + thrStd * sd;
    for (size_t i = 2; i + 2 < o.size(); ++i)
        if (o[i] > thr && o[i] >= o[i - 1] && o[i] > o[i + 1] && o[i] >= o[i - 2] && o[i] > o[i + 2])
            out.push_back ({ std::max (0.0, f.time ((double) i) - 0.003), o[i] });
    return out;
}

inline void fillEvenly (std::vector<double>& t, double dur, int n)
{
    for (int i = 0; (int) t.size() < n && i < n * 4; ++i)
    {
        const double c = dur * (i + 0.5) / n;
        bool near = false; for (double x : t) if (std::abs (x - c) < 0.05) { near = true; break; }
        if (! near && c < dur - 0.05) t.push_back (c);
    }
}

// n hits spread over the whole sample (strongest onsets first, with a minimum spacing that relaxes until n are found)
inline std::vector<double> findSamples (const Flux& f, double dur, int n)
{
    auto on = pickOnsets (f, 0.3);
    std::sort (on.begin(), on.end(), [] (const Onset& a, const Onset& b) { return a.strength > b.strength; });
    std::vector<double> sel;
    double gap = std::max (0.12, dur / (2.0 * n));
    for (int pass = 0; pass < 6 && (int) sel.size() < n; ++pass, gap *= 0.5)
        for (const auto& o : on)
        {
            if ((int) sel.size() >= n) break;
            bool ok = true; for (double x : sel) if (std::abs (x - o.t) < std::max (0.06, gap)) { ok = false; break; }
            if (ok) sel.push_back (o.t);
        }
    if ((int) sel.size() < n) fillEvenly (sel, dur, n);
    std::sort (sel.begin(), sel.end());
    return sel;
}

// dynamic-programming beat tracker (Ellis 2007): follows the real beats of the recording, so tempo drift in
// live-played / sampled records does not matter. bpm is only the starting estimate.
inline std::vector<double> trackBeats (const Flux& f, double bpm)
{
    std::vector<double> beats;
    if (f.o.size() < 32 || bpm < 20) return beats;
    auto o = smooth3 (f.o);
    const size_t N = o.size();
    double mean = 0, sq = 0; for (auto v : o) { mean += v; sq += (double) v * v; }
    mean /= (double) N; const double sd = std::sqrt (std::max (1e-12, sq / (double) N - mean * mean));
    for (auto& v : o) v = (float) (v / sd);

    const double P = 60.0 / bpm * f.rate;
    const int lo = std::max (1, (int) std::lround (P * 0.7)), hi = std::max (lo + 1, (int) std::lround (P * 1.45));
    std::vector<double> pen ((size_t) hi + 1, 0.0);
    for (int tau = lo; tau <= hi; ++tau) { const double l = std::log ((double) tau / P); pen[(size_t) tau] = 100.0 * l * l; }
    std::vector<double> C (N, 0.0); std::vector<int> back (N, -1);
    for (size_t t = 0; t < N; ++t)
    {
        double best = 0.0; int bi = -1;
        for (int tau = lo; tau <= hi && (size_t) tau <= t; ++tau)
        {
            const double v = C[t - (size_t) tau] - pen[(size_t) tau];
            if (v > best) { best = v; bi = (int) (t - (size_t) tau); }
        }
        C[t] = (double) o[t] + best; back[t] = bi;
    }
    size_t end = N - 1; double bc = -1e30;
    for (size_t t = (N > (size_t) hi ? N - (size_t) hi : 0); t < N; ++t) if (C[t] > bc) { bc = C[t]; end = t; }
    for (long t = (long) end; t >= 0; t = back[(size_t) t]) { beats.push_back (f.time ((double) t)); if (back[(size_t) t] < 0) break; }
    std::reverse (beats.begin(), beats.end());
    return beats;
}

// chops on the tracked beat grid. beatsPerSlice <= 0 : automatic (fits n slices into the sample)
inline std::vector<double> beatChops (const Flux& f, double bpm, double dur, int n, double beatsPerSlice, double* usedBeats = nullptr, double downbeatT = -1.0)
{
    std::vector<double> out;
    auto beats = trackBeats (f, bpm);
    if (beats.size() < 4) return out;
    const auto s = smooth3 (f.o);
    const double B = 60.0 / bpm;
    const long nb = (long) beats.size();
    auto bt = [&] (long k) { return k < 0 ? beats[0] + (double) k * B : k >= nb ? beats.back() + (double) (k - (nb - 1)) * B : beats[(size_t) k]; };
    auto beatT = [&] (double idx) { const double fl = std::floor (idx); const long i = (long) fl; const double fr = idx - fl; return bt (i) * (1.0 - fr) + bt (i + 1) * fr; };
    const auto on = pickOnsets (f, 0.3);

    const double firstOn = on.empty() ? 0.0 : std::min_element (on.begin(), on.end(), [] (const Onset& a, const Onset& b) { return a.t < b.t; })->t;
    long j0 = 0; while (j0 < nb - 1 && beats[(size_t) j0] < firstOn - 0.3 * B) ++j0;

    double L = beatsPerSlice;
    if (L <= 0)
    {
        const double total = (double) (nb - 1 - j0) + std::max (0.0, (dur - beats.back()) / B);
        static const double cand[] = { 16, 8, 4, 2, 1, 0.5, 0.25 };
        L = 0.25;
        for (double c : cand) if (c * n <= total) { L = c; break; }
    }
    if (usedBeats) *usedBeats = L;

    std::vector<double> idx;
    double first = (double) j0;
    if (L >= 2.0)
    {
        const int lenB = (int) std::lround (L);
        double bestS = -1; int bestR = 0;
        if (downbeatT >= 0.0)
        {
            long jd = j0; double bd = 1e30;
            for (long j = 0; j < nb; ++j) if (std::abs (beats[(size_t) j] - downbeatT) < bd) { bd = std::abs (beats[(size_t) j] - downbeatT); jd = j; }
            bestR = (int) ((((jd - j0) % lenB) + lenB) % lenB); bestS = 1e30;                         // the user's downbeat decides the phase
        }
        for (int r = 0; r < lenB && downbeatT < 0.0; ++r)
        {
            double sum = 0; int cnt = 0;
            for (double j = (double) j0 + r; beatT (j) < dur - 0.05; j += lenB) { sum += interpAt (s, (beatT (j) - f.offsetSec) * f.rate); ++cnt; }
            if (cnt) sum /= cnt;
            if (sum > bestS) { bestS = sum; bestR = r; }
        }
        if (bestR > 0 && (int) idx.size() < n) idx.push_back ((double) j0);
        first = (double) j0 + bestR;
    }
    for (int i = 0; (int) idx.size() < n; ++i)
    {
        const double j = first + i * L;
        if (beatT (j) >= dur - 0.05) break;
        idx.push_back (j);
    }

    for (double j : idx)
    {
        double t = beatT (j), best = t, bd = std::min (0.05, 0.25 * L * B);
        for (const auto& o : on) if (std::abs (o.t - t) < bd) { bd = std::abs (o.t - t); best = o.t; }
        best = std::max (0.0, std::min (dur - 0.02, best - kChopLead));
        if (out.empty() || best > out.back() + 0.01) out.push_back (best);
    }
    return out;
}

inline std::vector<double> randomChops (double dur, int n, uint32_t seed)
{
    std::vector<double> t; uint32_t r = seed ? seed : 1u;
    auto rnd = [&] { r = r * 1664525u + 1013904223u; return (double) (r >> 8) / 16777216.0; };
    int guard = 0;
    while ((int) t.size() < n && guard++ < n * 200)
    {
        const double v = rnd() * std::max (0.0, dur - 0.1); bool ok = true;
        for (double x : t) if (std::abs (x - v) <= 0.12) { ok = false; break; }
        if (ok) t.push_back (v);
    }
    std::sort (t.begin(), t.end());
    return t;
}

// ------------------------------------------------------------------ key (chromagram + Krumhansl profiles)
struct Key { int root = 0; bool minor = false; };

inline Key detectKey (const std::vector<float>& m, double sr)
{
    Key key;
    const int d = 4; const double sr2 = sr / d;
    const size_t len = std::min<size_t> (m.size(), (size_t) (sr * 40)), st = (m.size() - len) / 2;
    std::vector<float> x (len / (size_t) d);
    if (x.size() < 16384) return key;
    for (size_t i = 0; i < x.size(); ++i) { float s = 0; for (int j = 0; j < d; ++j) s += m[st + i * (size_t) d + (size_t) j]; x[i] = s / (float) d; }

    const int N = 8192; std::vector<float> w ((size_t) N);
    for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * i / N);
    double ch[12] = {};
    for (size_t fr = 0; fr + (size_t) N <= x.size(); fr += (size_t) N * 2)
        for (int note = 36; note < 84; ++note)
        {
            const double fq = 440.0 * std::pow (2.0, (note - 69) / 12.0), co = 2.0 * std::cos (2.0 * kPi * fq / sr2);
            double s1 = 0, s2 = 0;
            for (int i = 0; i < N; ++i) { const double s0 = (double) x[fr + (size_t) i] * w[(size_t) i] + co * s1 - s2; s2 = s1; s1 = s0; }
            ch[note % 12] += std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - co * s1 * s2));
        }
    static const double MJ[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double MN[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double ma = 0; for (double v : ch) ma += v / 12;
    double best = -9;
    for (int r = 0; r < 12; ++r)
        for (int mn = 0; mn < 2; ++mn)
        {
            const double* p = mn ? MN : MJ; double pm = 0; for (int i = 0; i < 12; ++i) pm += p[i] / 12;
            double nu = 0, da = 0, db = 0;
            for (int i = 0; i < 12; ++i) { const double u = ch[(i + r) % 12] - ma, v = p[i] - pm; nu += u * v; da += u * u; db += v * v; }
            const double sc = nu / std::sqrt (da * db + 1e-12);
            if (sc > best) { best = sc; key.root = r; key.minor = mn == 1; }
        }
    return key;
}

// ------------------------------------------------------------------ WSOLA time stretch (S > 1 = faster/shorter, pitch unchanged)
inline std::vector<float> wsola (const std::vector<float>& x, double S, double sr = 26040.0)
{
    // waveform-similarity overlap-add; normalised cross-correlation over a +-128 sample search keeps tones clean and hits sharp
    const int N = (int) std::lround (1024.0 * sr / 26040.0) & ~3, Hs = N / 4, D = (int) std::lround (128.0 * sr / 26040.0), st = sr > 30000.0 ? 3 : 2;
    std::vector<float> w ((size_t) N);
    for (int i = 0; i < N; ++i) w[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * i / N);
    const size_t nOut = (size_t) ((double) x.size() / S);
    std::vector<float> y (nOut + (size_t) N, 0.f);
    if (x.size() < (size_t) N * 2) { y.resize (nOut); return y; }
    long prev = 0;
    for (long k = 0, o = 0; (size_t) o < nOut; ++k, o += Hs)
    {
        long a = (long) std::llround ((double) k * Hs * S);
        if (k > 0)
        {
            const long ref = prev + Hs; double bestC = -1e30; long bo = 0;
            if (ref + N >= (long) x.size()) break;
            double eR = 0; for (int i = 0; i < N - Hs; i += st) eR += (double) x[(size_t) (ref + i)] * x[(size_t) (ref + i)];
            for (long dd = -D; dd <= D; ++dd)
            {
                const long c = a + dd; if (c < 0 || c + N >= (long) x.size()) continue;
                double sum = 0, e = 0;
                for (int i = 0; i < N - Hs; i += st) { const double v = x[(size_t) (c + i)]; sum += v * x[(size_t) (ref + i)]; e += v * v; }
                sum /= std::sqrt (e * eR + 1e-9);
                if (sum > bestC) { bestC = sum; bo = dd; }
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

// ------------------------------------------------------------------ SP-1200 style converter
// input level -> 4-pole input filter (10 kHz) -> drop-sample capture at 26.04 kHz (no interpolation, so it aliases like the
// real machine) -> 12-bit linear rounding, hard converter clip.  cr (0..1) is the Crunch knob with notches at 0 / .25 / .5 / .75 / 1:
//   0   CLEAN   : 16 bit, interpolated capture, a little dither
//   .25 SP-1200 : 12 bit, drop-sample, no dither            (default, the real machine)
//   above       : input drive up, filter opens, bit depth falls (down to ~6.5 bit at 1)
inline std::vector<float> convert (const std::vector<float>& in, double sr, bool crunch, float cr, float inGain, double outSR = 26040.0)
{
    std::vector<float> out;
    if (in.empty()) return out;
    cr = std::max (0.f, std::min (1.f, cr));
    const double t = std::max (0.0, ((double) cr - 0.25) / 0.75);          // 0 at the SP-1200 notch, 1 at full crunch
    const double u = cr < 0.25f ? 1.0 - (double) cr / 0.25 : 0.0;           // 1 at CLEAN, 0 at the SP-1200 notch
    const double fc = std::min ((10000.0 + 2000.0 * u) * (1.0 + 0.25 * t), 0.45 * sr);
    const double bits = u > 0.0 ? 12.0 + 4.0 * u : 12.0 - 5.5 * t;
    const bool interp = cr < 0.125f;
    const double drive = 1.0 + 2.0 * t, dither = 0.5 * u;
    const float lv = (float) std::pow (2.0, bits - 1.0);

    struct Bq { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
    auto mk = [&] (double Q) { const double w = 2.0 * kPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * Q), a0 = 1.0 + al;
                               return Bq { (1.0 - c) / 2.0 / a0, (1.0 - c) / a0, (1.0 - c) / 2.0 / a0, -2.0 * c / a0, (1.0 - al) / a0 }; };
    Bq f1 = mk (0.5412), f2 = mk (1.3066);                                  // 4th-order Butterworth
    const double step = sr / outSR, td = std::tanh (drive);
    out.assign ((size_t) ((double) in.size() / step), 0.f);
    uint32_t rs = 12345u;
    auto rnd = [&] { rs = rs * 1664525u + 1013904223u; return (float) (rs >> 8) / 8388608.f - 1.f; };
    std::vector<float> fl (in.size());                                      // filtered at the input rate
    for (size_t i = 0; i < in.size(); ++i)
    {
        double v = (double) in[i] * (double) inGain;
        if (drive > 1.001) v = std::tanh (v * drive) / td;
        fl[i] = (float) f2.run (f1.run (v));
    }
    const size_t last = fl.size() - 1;
    for (size_t o = 0; o < out.size(); ++o)
    {
        const double pos = (double) o * step;
        const size_t ip = std::min ((size_t) pos, last);
        float x = fl[ip];
        if (interp) { const float fr = (float) (pos - (double) ip); x = fl[ip] * (1.f - fr) + fl[std::min (ip + 1, last)] * fr; }
        if (crunch)
        {
            const float q = std::round (x * lv + (float) dither * 0.5f * (rnd() + rnd()));
            x = std::max (-lv, std::min (lv - 1.f, q)) / lv;
        }
        out[o] = x;
    }
    return out;
}
} // namespace sp
