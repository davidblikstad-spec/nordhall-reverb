// Nordhall – algoritmisk reverb inspirert av klangkarakteren til Lexicon 960 og Bricasti M7.
// Egen implementasjon (ingen kode eller algoritmer fra produsentene).
//
// Struktur:  pre-delay -> [tidlige refleksjoner]  +  [inngangsdiffusjon -> 16-linjers FDN]
//            FDN: modulerte forsinkelseslinjer, 3-bånds frekvensavhengig demping, Hadamard-miksing.
//
// Ingen avhengigheter utover C++17-standardbiblioteket. Ingen allokering etter prepare().
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nordhall {

constexpr float kPi = 3.14159265358979f;

enum Algorithm : int {
    VintageHall = 0,   // 960-inspirert: tydelig «random»-modulasjon, allpass i løkkene, myk hale
    NaturalHall = 1    // M7-inspirert: tette tidlige refleksjoner, nesten umerkelig modulasjon
};

struct Params {
    int   algorithm     = VintageHall;
    float preDelayMs    = 20.f;     // 0–250
    float size          = 1.0f;     // 0.3–1.5 (skalerer alle romlengder)
    float decaySec      = 2.5f;     // RT60 i mellomtone, 0.2–20
    float bassMult      = 1.2f;     // RT60 bass   = decay * bassMult (0.5–2.5)
    float bassXoverHz   = 400.f;    // 80–1500
    float highMult      = 0.5f;     // RT60 diskant = decay * highMult (0.1–1.0)
    float highXoverHz   = 4000.f;   // 1000–12000
    float diffusion     = 0.75f;    // 0–1
    float modDepth      = 0.5f;     // 0–1
    float modRateHz     = 0.6f;     // 0.05–3
    float earlyLevelDb  = -6.f;     // -60–+6
    float lateLevelDb   = 0.f;      // -60–+6
    float width         = 1.0f;     // 0–1.5
    float lowCutHz      = 40.f;     // 20–500
    float highCutHz     = 12000.f;  // 1000–20000

    // Echoes that feed the room (delay -> reverb), also optionally heard directly
    float echoTimeMs    = 250.f;    // 1–2000
    float echoFeedback  = 0.35f;    // 0–0.95
    float echoToneHz    = 6000.f;   // 800–16000, low-pass in the feedback loop
    float echoSpread    = 0.6f;     // 0 = straight stereo, 1 = full ping-pong
    float echoSendDb    = -60.f;    // echoes into the reverb (-60 = off)
    float echoDirectDb  = -60.f;    // echoes straight to the wet output (-60 = off)
};

// ---------------------------------------------------------------------------------------------
namespace detail {

struct Rng {  // xorshift32 – deterministisk, billig
    uint32_t s;
    explicit Rng(uint32_t seed = 0x9e3779b9u) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
    float bi()  { return uni() * 2.f - 1.f; }                        // [-1,1)
};

class DelayLine {
public:
    void allocate(int maxDelay) {
        int n = 1;
        while (n < maxDelay + 8) n <<= 1;
        buf.assign((size_t)n, 0.f);
        mask = n - 1;
        w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.f); }
    inline void push(float x) { buf[(size_t)w] = x; w = (w + 1) & mask; }
    // d = 0 er siste push. Les FØR push for å få forsinkelse d+1.
    inline float tap(int d) const { return buf[(size_t)((w - 1 - d) & mask)]; }
    // Hermite-interpolert lesing, d >= 1.
    inline float tapFrac(float d) const {
        const int   i = (int)d;
        const float f = d - (float)i;
        const float xm1 = tap(i - 1), x0 = tap(i), x1 = tap(i + 1), x2 = tap(i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

struct Allpass {
    DelayLine d;
    int len = 1;
    float g = 0.5f;
    void allocate(int maxLen) { d.allocate(maxLen); }
    inline float process(float x) {
        const float z = d.tap(len - 1);
        const float v = x + g * z;
        d.push(v);
        return z - g * v;
    }
};

struct OnePoleLP {
    float a = 0.f, z = 0.f;
    void setCutoff(float hz, float fs) { a = std::exp(-2.f * kPi * std::clamp(hz, 1.f, 0.49f * fs) / fs); }
    inline float process(float x) { z = (1.f - a) * x + a * z; return z; }
};

struct Lfo {  // glattet tilfeldig (vintage) eller sinus (natural)
    float phase = 0.f, inc = 0.f, prev = 0.f, target = 0.f, rateScale = 1.f;
    Rng rng;
    inline float random() {
        phase += inc;
        if (phase >= 1.f) { phase -= 1.f; prev = target; target = rng.bi(); }
        const float s = 0.5f - 0.5f * std::cos(kPi * phase);
        return prev + (target - prev) * s;
    }
    inline float sine() {
        phase += inc;
        if (phase >= 1.f) phase -= 1.f;
        return std::sin(2.f * kPi * phase);
    }
};

inline void hadamard16(float* x) {  // rask Walsh-Hadamard, normalisert (ortogonal)
    for (int h = 1; h < 16; h <<= 1)
        for (int i = 0; i < 16; i += h << 1)
            for (int j = i; j < i + h; ++j) {
                const float a = x[j], b = x[j + h];
                x[j] = a + b;
                x[j + h] = a - b;
            }
    for (int i = 0; i < 16; ++i) x[i] *= 0.25f;
}

inline float dbToGain(float db) { return db <= -60.f ? 0.f : std::pow(10.f, db / 20.f); }

} // namespace detail

// ---------------------------------------------------------------------------------------------
class Reverb {
public:
    static constexpr int   N = 16;
    static constexpr float kMaxSize = 1.6f;
    static constexpr int   kMaxTaps = 24;

    void prepare(double sampleRate) {
        fs = (float)sampleRate;
        const float msToS = fs / 1000.f;

        echoL.allocate((int)(2.05f * fs));
        echoR.allocate((int)(2.05f * fs));
        echoSmoothCoef = 1.f - std::exp(-1.f / (0.08f * fs));   // tape-like glide on time changes
        preL.allocate((int)(0.26f * fs));
        preR.allocate((int)(0.26f * fs));
        erL.allocate((int)(0.13f * fs * kMaxSize));
        erR.allocate((int)(0.13f * fs * kMaxSize));

        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < 4; ++k) {
                diff[c][k].len = std::max(1, (int)std::lround(kDiffMs[c][k] * msToS));
                diff[c][k].allocate(diff[c][k].len);
            }

        const int maxMod = (int)(kMaxModMs * msToS) * 2 + 4;
        for (int j = 0; j < N; ++j) {
            baseLen[j] = kLineMs[j] * msToS;
            lines[j].allocate((int)(baseLen[j] * kMaxSize) + maxMod);
            loopAp[j].len = std::max(1, (int)std::lround(kLoopApMs[j] * msToS));
            loopAp[j].allocate(loopAp[j].len);
            lfo[j].rng = detail::Rng(0x1234u + 7919u * (uint32_t)j);
            lfo[j].phase = (float)j / N;
            lfo[j].rateScale = 0.7f + 0.6f * detail::Rng(0xabcdu + 31u * (uint32_t)j).uni();
            lfo[j].target = lfo[j].rng.bi();
        }

        buildEarlyPatterns();
        sizeSmoothCoef = 1.f - std::exp(-1.f / (0.1f * fs));   // ~100 ms glatting av størrelse
        haveParams = false;
        reset();
    }

    void reset() {
        preL.clear(); preR.clear(); erL.clear(); erR.clear();
        echoL.clear(); echoR.clear();
        echoTone[0].z = echoTone[1].z = 0.f;
        echoTimeSmoothed = echoTimeTarget;
        for (auto& c : diff) for (auto& a : c) a.d.clear();
        for (int j = 0; j < N; ++j) {
            lines[j].clear(); loopAp[j].d.clear();
            dampLo[j].z = 0.f; dampHi[j].z = 0.f;
        }
        for (auto* f : { &erTone[0], &erTone[1], &lowCut[0], &lowCut[1],
                         &hiCut1[0], &hiCut1[1], &hiCut2[0], &hiCut2[1] })
            f->z = 0.f;
        sizeSmoothed = sizeTarget;
    }

    void setParams(const Params& p) {
        using namespace detail;
        algo = p.algorithm == NaturalHall ? NaturalHall : VintageHall;

        preDelay = std::clamp((int)std::lround(p.preDelayMs * fs / 1000.f), 0, (int)(0.25f * fs));
        sizeTarget = std::clamp(p.size, 0.3f, 1.5f);
        if (!haveParams) { sizeSmoothed = sizeTarget; haveParams = true; }

        // --- demping: g = 10^(-3 * L / (RT60 * fs)) per bånd og per linje
        const float rtM = std::clamp(p.decaySec, 0.1f, 30.f);
        const float rtL = std::clamp(rtM * p.bassMult, 0.1f, 40.f);
        const float rtH = std::clamp(rtM * p.highMult, 0.05f, 30.f);
        for (int j = 0; j < N; ++j) {
            float L = baseLen[j] * sizeTarget;
            if (algo == VintageHall) L += (float)loopAp[j].len;   // allpass gir ekstra gangtid
            gMid[j] = std::min(0.9995f, std::pow(10.f, -3.f * L / (rtM * fs)));
            gLow[j] = std::min(0.9995f, std::pow(10.f, -3.f * L / (rtL * fs)));
            gHigh[j] = std::min(0.9995f, std::pow(10.f, -3.f * L / (rtH * fs)));
            dampLo[j].setCutoff(p.bassXoverHz, fs);
            dampHi[j].setCutoff(p.highXoverHz, fs);
        }

        // --- diffusjon
        const float d = std::clamp(p.diffusion, 0.f, 1.f);
        for (int c = 0; c < 2; ++c) {
            diff[c][0].g = diff[c][1].g = 0.75f * d;
            diff[c][2].g = diff[c][3].g = 0.625f * d;
        }
        for (int j = 0; j < N; ++j) loopAp[j].g = (algo == VintageHall ? 0.55f : 0.f) * d;

        // --- modulasjon
        const float maxMs = algo == VintageHall ? kMaxModMs : 0.22f;
        modDepthS = std::clamp(p.modDepth, 0.f, 1.f) * maxMs * fs / 1000.f;
        const float rate = std::clamp(p.modRateHz, 0.01f, 5.f);
        for (int j = 0; j < N; ++j) lfo[j].inc = rate * lfo[j].rateScale / fs;

        // --- tidlige refleksjoner (posisjoner skaleres med størrelse)
        const auto& pat = er[algo];
        numTaps = pat.count;
        for (int k = 0; k < numTaps; ++k)
            for (int c = 0; c < 2; ++c)
                tapPos[c][k] = std::max(1, (int)std::lround(pat.ms[c][k] * sizeTarget * fs / 1000.f));
        erTone[0].setCutoff(algo == NaturalHall ? 9000.f : 6500.f, fs);
        erTone[1].a = erTone[0].a;

        echoTimeTarget = std::clamp(p.echoTimeMs, 1.f, 2000.f) * fs / 1000.f;
        if (echoTimeSmoothed <= 0.f) echoTimeSmoothed = echoTimeTarget;
        echoFb = std::clamp(p.echoFeedback, 0.f, 0.95f);
        echoTone[0].setCutoff(p.echoToneHz, fs);
        echoTone[1].a = echoTone[0].a;
        echoSpread = std::clamp(p.echoSpread, 0.f, 1.f);
        echoSend = dbToGain(p.echoSendDb);
        echoDirect = dbToGain(p.echoDirectDb);

        earlyGain = dbToGain(p.earlyLevelDb);
        lateGain = dbToGain(p.lateLevelDb);
        width = std::clamp(p.width, 0.f, 1.5f);
        for (int c = 0; c < 2; ++c) {
            lowCut[c].setCutoff(p.lowCutHz, fs);
            hiCut1[c].setCutoff(p.highCutHz, fs);
            hiCut2[c].a = hiCut1[c].a;
        }
    }

    // Skriver KUN vått signal. inn/ut kan være samme buffer.
    void process(const float* inL, const float* inR, float* outL, float* outR, int n) {
        using namespace detail;
        float v[N];
        const bool vintage = algo == VintageHall;

        for (int i = 0; i < n; ++i) {
            const float xl = inL[i], xr = inR[i];

            // echoes (stereo / ping-pong, darkening and softly saturating repeats)
            echoTimeSmoothed += (echoTimeTarget - echoTimeSmoothed) * echoSmoothCoef;
            const float ed = std::max(2.f, echoTimeSmoothed);
            const float tl = echoTone[0].process(echoL.tapFrac(ed - 1.f));
            const float tr = echoTone[1].process(echoR.tapFrac(ed - 1.f));
            {
                const float sp = echoSpread;
                const float mid = 0.5f * (xl + xr);
                const float inl = xl * (1.f - sp) + mid * sp;     // full ping-pong: input enters left only
                const float inr = xr * (1.f - sp);
                echoL.push(softClip(inl + echoFb * ((1.f - sp) * tl + sp * tr)));
                echoR.push(softClip(inr + echoFb * ((1.f - sp) * tr + sp * tl)));
            }

            // pre-delay (dry input + echoes feeding the room)
            preL.push(xl + echoSend * tl); preR.push(xr + echoSend * tr);
            const float pl = preL.tap(preDelay), pr = preR.tap(preDelay);

            // tidlige refleksjoner (multi-tap, med krysskobling L<->R)
            erL.push(pl); erR.push(pr);
            const auto& pat = er[algo];
            float el = 0.f, eR = 0.f;
            for (int k = 0; k < numTaps; ++k) {
                el += pat.g[0][k] * (pat.cross[0][k] ? erR : erL).tap(tapPos[0][k]);
                eR += pat.g[1][k] * (pat.cross[1][k] ? erL : erR).tap(tapPos[1][k]);
            }
            el = erTone[0].process(el);
            eR = erTone[1].process(eR);

            // inngangsdiffusjon
            float dl = pl, dr = pr;
            for (int k = 0; k < 4; ++k) { dl = diff[0][k].process(dl); dr = diff[1][k].process(dr); }

            // størrelse glattes (gir «tape»-aktig pitch-glid ved endring i stedet for klikk)
            sizeSmoothed += (sizeTarget - sizeSmoothed) * sizeSmoothCoef;

            // les FDN-linjene
            for (int j = 0; j < N; ++j) {
                const float m = vintage ? lfo[j].random() : lfo[j].sine();
                const float dly = baseLen[j] * sizeSmoothed + modDepthS * (1.f + m) + 2.f;
                v[j] = lines[j].tapFrac(dly - 1.f);
            }

            // utgang fra FDN: to ortogonale fortegnsmønstre for L og R
            float ll = 0.f, lr = 0.f;
            for (int j = 0; j < N; ++j) {
                ll += kOutSignL[j] * v[j];
                lr += kOutSignR[j] * v[j];
            }
            ll *= 0.25f; lr *= 0.25f;

            // demping (3 bånd) + evt. allpass i løkken
            for (int j = 0; j < N; ++j) {
                const float x = v[j];
                const float lo = dampLo[j].process(x);
                const float hi = x - dampHi[j].process(x);
                float y = gMid[j] * x + (gLow[j] - gMid[j]) * lo + (gHigh[j] - gMid[j]) * hi;
                if (vintage) y = loopAp[j].process(y);
                v[j] = y;
            }

            hadamard16(v);

            for (int j = 0; j < N; ++j)
                lines[j].push(v[j] + kInGain * kInSign[j] * ((j & 1) ? dr : dl));

            // miks, bredde og utgangs-EQ
            float wl = earlyGain * el + lateGain * ll + echoDirect * tl;
            float wr = earlyGain * eR + lateGain * lr + echoDirect * tr;
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width;
            wl = mid + side; wr = mid - side;

            wl -= lowCut[0].process(wl);
            wr -= lowCut[1].process(wr);
            wl = hiCut2[0].process(hiCut1[0].process(wl));
            wr = hiCut2[1].process(hiCut1[1].process(wr));

            outL[i] = wl;
            outR[i] = wr;
        }
    }

private:
    static inline float softClip(float x) {   // transparent at normal levels, tames runaway feedback
        x = std::clamp(x, -3.f, 3.f);
        return x * (27.f + x * x) / (27.f + 9.f * x * x);
    }

    // --- faste konstanter ------------------------------------------------------------------
    static constexpr float kMaxModMs = 1.2f;
    static constexpr float kInGain = 0.25f;

    // Linjelengder (ms ved size = 1). Spredt og innbyrdes «ujevne» for å unngå sammenfallende moder.
    static constexpr float kLineMs[N] = { 31.3f, 34.7f, 37.1f, 41.9f, 44.3f, 47.9f, 53.1f, 57.7f,
                                          61.3f, 66.7f, 71.1f, 75.7f, 80.9f, 86.3f, 92.9f, 99.1f };
    static constexpr float kLoopApMs[N] = { 1.31f, 1.73f, 2.11f, 2.53f, 2.97f, 3.37f, 3.79f, 4.19f,
                                            1.51f, 1.93f, 2.33f, 2.71f, 3.17f, 3.59f, 4.01f, 4.43f };
    static constexpr float kDiffMs[2][4] = { { 4.77f, 3.59f, 12.73f, 9.31f },
                                             { 4.93f, 3.71f, 13.17f, 8.89f } };
    static constexpr float kInSign[N]   = { 1, -1, 1, 1, -1, 1, -1, -1, 1, 1, -1, 1, -1, -1, 1, -1 };
    static constexpr float kOutSignL[N] = { 1, 1, -1, 1, -1, 1, 1, -1, 1, -1, 1, 1, -1, -1, 1, -1 };
    // R = L med andre halvdel invertert -> ortogonale (ukorrelerte) utganger
    static constexpr float kOutSignR[N] = { 1, 1, -1, 1, -1, 1, 1, -1, -1, 1, -1, -1, 1, 1, -1, 1 };

    struct ErPattern {
        int count = 0;
        float ms[2][kMaxTaps]{};
        float g[2][kMaxTaps]{};
        bool cross[2][kMaxTaps]{};
    };

    void buildEarlyPatterns() {
        // Vintage: få, spredte refleksjoner (halen er hovedsaken).
        // Natural: tett, realistisk mønster som tynnes ut og faller av over ~90 ms.
        struct Spec { int count; float t0, t1, tau, crossProb; uint32_t seed; };
        const Spec specs[2] = { { 8, 7.f, 62.f, 40.f, 0.25f, 960u },
                                { 22, 2.5f, 95.f, 32.f, 0.35f, 7u } };
        for (int a = 0; a < 2; ++a) {
            const Spec& s = specs[a];
            ErPattern& p = er[a];
            p.count = s.count;
            for (int c = 0; c < 2; ++c) {
                detail::Rng r(s.seed * 2654435761u + 977u * (uint32_t)c);
                float energy = 0.f;
                for (int k = 0; k < s.count; ++k) {
                    // eksponentiell spredning i tid gir tettere refleksjoner tidlig
                    const float u = ((float)k + 0.2f + 0.6f * r.uni()) / (float)s.count;
                    const float t = s.t0 * std::pow(s.t1 / s.t0, u);
                    p.ms[c][k] = t;
                    p.g[c][k] = std::exp(-t / s.tau) * (r.uni() < 0.5f ? -1.f : 1.f) * (0.6f + 0.4f * r.uni());
                    p.cross[c][k] = r.uni() < s.crossProb;
                    energy += p.g[c][k] * p.g[c][k];
                }
                const float norm = 0.7f / std::sqrt(std::max(energy, 1e-9f));
                for (int k = 0; k < s.count; ++k) p.g[c][k] *= norm;
            }
        }
    }

    // --- tilstand ---------------------------------------------------------------------------
    float fs = 48000.f;
    int algo = VintageHall;
    bool haveParams = false;

    detail::DelayLine preL, preR, erL, erR, echoL, echoR;
    detail::OnePoleLP echoTone[2];
    float echoTimeTarget = 0.f, echoTimeSmoothed = 0.f, echoSmoothCoef = 0.f;
    float echoFb = 0.f, echoSpread = 0.f, echoSend = 0.f, echoDirect = 0.f;
    int preDelay = 0;

    ErPattern er[2];
    int numTaps = 0;
    int tapPos[2][kMaxTaps]{};
    detail::OnePoleLP erTone[2];

    detail::Allpass diff[2][4];

    detail::DelayLine lines[N];
    detail::Allpass loopAp[N];
    detail::Lfo lfo[N];
    detail::OnePoleLP dampLo[N], dampHi[N];
    float baseLen[N]{}, gMid[N]{}, gLow[N]{}, gHigh[N]{};

    float sizeTarget = 1.f, sizeSmoothed = 1.f, sizeSmoothCoef = 0.f;
    float modDepthS = 0.f;
    float earlyGain = 0.5f, lateGain = 1.f, width = 1.f;
    detail::OnePoleLP lowCut[2], hiCut1[2], hiCut2[2];
};

} // namespace nordhall
