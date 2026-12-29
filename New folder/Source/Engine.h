// AshgraveMix audio engine. Plain C++ with no framework dependencies so it can be tested alone.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace ashgrave
{
constexpr int kBands = 6;
constexpr std::array<float, kBands> kFreq { 60.0f, 120.0f, 400.0f, 1500.0f, 4000.0f, 10000.0f };
using BandArray = std::array<float, kBands>;

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }

    float process (float x, int ch)
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = (float) (nb0 / na0); b1 = (float) (nb1 / na0); b2 = (float) (nb2 / na0);
        a1 = (float) (na1 / na0); a2 = (float) (na2 / na0);
    }

    static double clampFreq (double sr, double f) { return std::min (f, sr * 0.45); }

    void bandPass (double sr, double f, double q)
    {
        const double w = 2.0 * 3.14159265358979323846 * clampFreq (sr, f) / sr;
        const double al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set (al, 0.0, -al, 1.0 + al, -2.0 * c, 1.0 - al);
    }

    void peak (double sr, double f, double q, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0);
        const double w = 2.0 * 3.14159265358979323846 * clampFreq (sr, f) / sr;
        const double al = std::sin (w) / (2.0 * q), c = std::cos (w);
        set (1.0 + al * A, -2.0 * c, 1.0 - al * A, 1.0 + al / A, -2.0 * c, 1.0 - al / A);
    }

    void shelf (double sr, double f, double dB, bool high)
    {
        const double A = std::pow (10.0, dB / 40.0);
        const double w = 2.0 * 3.14159265358979323846 * clampFreq (sr, f) / sr;
        const double c = std::cos (w), sq = 2.0 * std::sqrt (A) * std::sin (w) / (2.0 * 0.7071);
        if (high)
            set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        else
            set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                 (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
};

struct Settings
{
    float match = 0.7f;        // 0..1, how strongly the tone is pulled to the preset
    BandArray trim {};         // manual dB offset per band
    float thresholdDb = -16.0f, ratio = 2.5f, attackMs = 15.0f, releaseMs = 150.0f;
    float drive = 0.2f, satMix = 0.3f;   // 0..1
    float width = 1.0f;        // 0..2
    float ceilingDb = -1.0f;
    bool bypass = false;
    bool learn = false;        // while true, the input is measured to become the new target
};

// Turns band energies into dB values centred on zero, so only tone (not loudness) is compared.
inline BandArray normalisedDb (const std::array<double, kBands>& energy)
{
    BandArray db {};
    float top = -200.0f;
    for (int b = 0; b < kBands; ++b)
    {
        db[(size_t) b] = 10.0f * (float) std::log10 (energy[(size_t) b] + 1e-20);
        top = std::max (top, db[(size_t) b]);
    }
    float mean = 0.0f;
    for (auto& v : db) { v = std::max (v, top - 40.0f); mean += v; }
    mean /= (float) kBands;
    for (auto& v : db) v -= mean;
    return db;
}

class Engine
{
public:
    Engine()
    {
        for (int b = 0; b < kBands; ++b)
        {
            uiMeasured[(size_t) b].store (0.0f);
            uiTarget[(size_t) b].store (0.0f);
            uiApplied[(size_t) b].store (0.0f);
        }
    }

    void prepare (double sampleRate)
    {
        sr = sampleRate > 1000.0 ? sampleRate : 44100.0;
        for (int b = 0; b < kBands; ++b)
        {
            analysis[(size_t) b].bandPass (sr, kFreq[(size_t) b], 1.0);
            analysis[(size_t) b].reset();
            eq[(size_t) b].reset();
            gain[(size_t) b] = 0.0f;
            setGain[(size_t) b] = 1000.0f;   // forces the first coefficient update
            meas[(size_t) b] = 0.0;
        }
        measTime = 0.0;
        compEnv = 0.0f;
        limGain = 1.0f;
        wasLearning = false;
    }

    void setTarget (BandArray t)
    {
        float mean = 0.0f;
        for (auto v : t) mean += v;
        mean /= (float) kBands;
        for (int b = 0; b < kBands; ++b) uiTarget[(size_t) b].store (t[(size_t) b] - mean);
    }

    BandArray getTarget() const
    {
        BandArray t {};
        for (int b = 0; b < kBands; ++b) t[(size_t) b] = uiTarget[(size_t) b].load();
        return t;
    }

    void process (float* L, float* R, int n, const Settings& s)
    {
        if (n <= 0) return;
        const float blockDur = (float) (n / sr);

        // 1. Measure the tone of what is coming in.
        std::array<double, kBands> bandE {};
        double total = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            total += (double) m * m;
            for (int b = 0; b < kBands; ++b)
            {
                const float y = analysis[(size_t) b].process (m, 0);
                bandE[(size_t) b] += (double) y * y;
            }
        }
        const bool active = total / n > 1.0e-6;   // ignore near-silence

        if (s.learn && ! wasLearning) { learnAcc = {}; learnTime = 0.0; }
        if (active)
        {
            measTime += blockDur;
            const double a = std::min (1.0, blockDur / std::min (measTime, 3.0));
            for (int b = 0; b < kBands; ++b)
                meas[(size_t) b] += a * (bandE[(size_t) b] / n - meas[(size_t) b]);
            if (s.learn)
            {
                for (int b = 0; b < kBands; ++b) learnAcc[(size_t) b] += bandE[(size_t) b];
                learnTime += blockDur;
            }
        }
        if (! s.learn && wasLearning && learnTime > 1.0)
        {
            setTarget (normalisedDb (learnAcc));
            learnCount.fetch_add (1);
        }
        wasLearning = s.learn;

        // 2. Work out the correction for each band and update the EQ.
        const bool valid = measTime > 0.5;
        const BandArray measDb = valid ? normalisedDb (meas) : BandArray {};
        const float smooth = std::exp (-blockDur / 0.4f);
        for (int b = 0; b < kBands; ++b)
        {
            const auto i = (size_t) b;
            uiMeasured[i].store (measDb[i]);
            const float autoDb = valid ? std::clamp ((uiTarget[i].load() - measDb[i]) * s.match, -9.0f, 9.0f) : 0.0f;
            const float want = std::clamp (autoDb + s.trim[i], -15.0f, 15.0f);
            gain[i] = want + smooth * (gain[i] - want);
            uiApplied[i].store (gain[i]);
            if (std::abs (gain[i] - setGain[i]) > 0.02f)
            {
                setGain[i] = gain[i];
                if (b == 0)                eq[i].shelf (sr, 80.0, gain[i], false);
                else if (b == kBands - 1)  eq[i].shelf (sr, 8000.0, gain[i], true);
                else                       eq[i].peak (sr, kFreq[i], 1.0, gain[i]);
            }
        }
        hasSignal.store (valid);

        if (s.bypass)
        {
            float pl = 0, pr = 0;
            for (int i = 0; i < n; ++i) { pl = std::max (pl, std::abs (L[i])); pr = std::max (pr, std::abs (R[i])); }
            uiPeakL.store (pl); uiPeakR.store (pr); uiGainReduction.store (0.0f);
            return;
        }

        // 3. Process the audio.
        const float attack = std::exp (-1.0f / (0.001f * std::max (0.1f, s.attackMs) * (float) sr));
        const float release = std::exp (-1.0f / (0.001f * std::max (1.0f, s.releaseMs) * (float) sr));
        const float slope = 1.0f / std::max (1.0f, s.ratio) - 1.0f;
        const float makeup = -s.thresholdDb * (1.0f - 1.0f / std::max (1.0f, s.ratio)) * 0.4f;
        const float d = 0.05f + 4.0f * std::clamp (s.drive, 0.0f, 1.0f);
        const float dNorm = 1.0f / std::tanh (d);
        const float wet = std::clamp (s.satMix, 0.0f, 1.0f);
        const float ceiling = std::pow (10.0f, s.ceilingDb / 20.0f);
        const float limRelease = std::exp (-1.0f / (0.08f * (float) sr));
        float pl = 0, pr = 0, maxGr = 0;

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            for (int b = 0; b < kBands; ++b) { l = eq[(size_t) b].process (l, 0); r = eq[(size_t) b].process (r, 1); }

            // compressor (both channels share one gain so the stereo image stays put)
            const float level = 20.0f * std::log10 (std::max (std::abs (l), std::abs (r)) + 1.0e-9f);
            const float over = level - s.thresholdDb;
            float gr = 0.0f;
            if (over >= 3.0f)       gr = slope * over;
            else if (over > -3.0f)  gr = slope * (over + 3.0f) * (over + 3.0f) / 12.0f;
            compEnv = gr + (gr < compEnv ? attack : release) * (compEnv - gr);
            maxGr = std::min (maxGr, compEnv);
            const float cg = std::pow (10.0f, (compEnv + makeup) / 20.0f);
            l *= cg; r *= cg;

            // saturation
            l += wet * (std::tanh (d * l) * dNorm - l);
            r += wet * (std::tanh (d * r) * dNorm - r);

            // stereo width
            const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * s.width;
            l = mid + side; r = mid - side;

            // limiter
            const float pk = std::max (std::abs (l), std::abs (r));
            const float need = pk > ceiling ? ceiling / pk : 1.0f;
            limGain = need < limGain ? need : need + limRelease * (limGain - need);
            l *= limGain; r *= limGain;

            L[i] = l; R[i] = r;
            pl = std::max (pl, std::abs (l)); pr = std::max (pr, std::abs (r));
        }
        uiPeakL.store (pl); uiPeakR.store (pr); uiGainReduction.store (maxGr);
    }

    // read by the window
    std::array<std::atomic<float>, kBands> uiMeasured, uiTarget, uiApplied;
    std::atomic<float> uiGainReduction { 0.0f }, uiPeakL { 0.0f }, uiPeakR { 0.0f };
    std::atomic<bool> hasSignal { false };
    std::atomic<int> learnCount { 0 };

private:
    double sr = 44100.0;
    std::array<Biquad, kBands> analysis, eq;
    std::array<double, kBands> meas {}, learnAcc {};
    BandArray gain {}, setGain {};
    double measTime = 0.0, learnTime = 0.0;
    float compEnv = 0.0f, limGain = 1.0f;
    bool wasLearning = false;
};
} // namespace ashgrave
