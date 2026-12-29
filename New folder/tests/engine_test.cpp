// Stand-alone check of the audio engine: g++ -std=c++17 -O2 -I Source tests/engine_test.cpp -o engine_test
#include "Engine.h"
#include <cstdio>
#include <random>
#include <vector>
using namespace ashgrave;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++failures; }

static BandArray measure (std::vector<float> l, std::vector<float> r, double sr)
{
    Engine e; e.prepare (sr);
    Settings s; s.match = 0; s.bypass = true;
    for (size_t i = 0; i + 512 <= l.size(); i += 512) e.process (&l[i], &r[i], 512, s);
    BandArray m {}; for (int b = 0; b < kBands; ++b) m[(size_t) b] = e.uiMeasured[(size_t) b].load();
    return m;
}

int main()
{
    const double sr = 48000; const size_t N = (size_t) sr * 12;
    std::mt19937 rng (7); std::normal_distribution<float> dist (0.0f, 0.1f);
    std::vector<float> l (N), r (N);
    for (size_t i = 0; i < N; ++i) { l[i] = dist (rng); r[i] = dist (rng); }
    const auto inTone = measure (l, r, sr);

    // tone matching: output should land much closer to the target than the input was
    Engine e; e.prepare (sr);
    BandArray target { 4, 3, 0, -1, -2, -4 };
    e.setTarget (target); target = e.getTarget();
    Settings s; s.match = 1; s.thresholdDb = 0; s.ratio = 1; s.satMix = 0; s.width = 1; s.ceilingDb = 0;
    auto ol = l, orr = r; bool finite = true;
    for (size_t i = 0; i + 512 <= N; i += 512) e.process (&ol[i], &orr[i], 512, s);
    for (auto v : ol) finite = finite && std::isfinite (v);
    // skip the first 4 seconds while the match settles
    std::vector<float> tl (ol.begin() + (long) (sr * 4), ol.end()), tr (orr.begin() + (long) (sr * 4), orr.end());
    const auto outTone = measure (tl, tr, sr);
    float errIn = 0, errOut = 0;
    for (int b = 0; b < kBands; ++b)
    {
        errIn += std::abs (target[(size_t) b] - inTone[(size_t) b]);
        errOut += std::abs (target[(size_t) b] - outTone[(size_t) b]);
        std::printf ("  band %d: in %+5.1f  out %+5.1f  target %+5.1f  applied %+5.1f\n", b, inTone[(size_t) b],
                     outTone[(size_t) b], target[(size_t) b], e.uiApplied[(size_t) b].load());
    }
    std::printf ("  tone error: before %.1f dB, after %.1f dB\n", errIn, errOut);
    check (finite, "output has no invalid numbers");
    check (errOut < 0.4f * errIn, "tone matching moves the signal towards the target");

    // compressor: steady sine 14 dB over threshold at 4:1 gives up to 10.5 dB of reduction;
    // the detector follows the waveform, not its peak, so it settles a little under that
    Engine c; c.prepare (sr);
    Settings cs; cs.match = 0; cs.thresholdDb = -20; cs.ratio = 4; cs.satMix = 0; cs.ceilingDb = 0;
    std::vector<float> sl (48000), sr2 (48000);
    for (size_t i = 0; i < sl.size(); ++i) sl[i] = sr2[i] = 0.5f * (float) std::sin (2.0 * 3.14159265 * 1000.0 * (double) i / sr);
    for (size_t i = 0; i + 480 <= sl.size(); i += 480) c.process (&sl[i], &sr2[i], 480, cs);
    std::printf ("  compressor gain reduction: %.1f dB\n", c.uiGainReduction.load());
    check (c.uiGainReduction.load() < -8.0f && c.uiGainReduction.load() > -10.6f, "compressor reduces by the expected amount");

    // limiter: hot signal never exceeds the ceiling
    Engine lim; lim.prepare (sr);
    Settings ls; ls.match = 0; ls.thresholdDb = 0; ls.ratio = 1; ls.drive = 1; ls.satMix = 1; ls.width = 2; ls.ceilingDb = -1;
    std::vector<float> hl (256 * 180), hr (256 * 180); float peak = 0;
    for (size_t i = 0; i < hl.size(); ++i) { hl[i] = 20.0f * dist (rng); hr[i] = 20.0f * dist (rng); }
    for (size_t i = 0; i + 256 <= hl.size(); i += 256) lim.process (&hl[i], &hr[i], 256, ls);
    for (size_t i = 0; i < hl.size(); ++i) peak = std::max ({ peak, std::abs (hl[i]), std::abs (hr[i]) });
    std::printf ("  peak after limiter: %.3f (ceiling %.3f)\n", peak, std::pow (10.0f, -1.0f / 20.0f));
    check (peak <= std::pow (10.0f, -1.0f / 20.0f) + 1.0e-4f, "limiter keeps output under the ceiling");

    // silence stays silent and valid
    Engine q; q.prepare (44100); Settings qs; std::vector<float> zl (4096, 0.0f), zr (4096, 0.0f);
    q.process (zl.data(), zr.data(), 4096, qs); bool silent = true;
    for (auto v : zl) silent = silent && v == 0.0f;
    check (silent, "silence in gives silence out");

    // learn: measuring a signal makes its own tone the target
    Engine le; le.prepare (sr); Settings lrn; lrn.learn = true; auto ll = l, lr = r;
    for (size_t i = 0; i + 512 <= N / 2; i += 512) le.process (&ll[i], &lr[i], 512, lrn);
    lrn.learn = false; le.process (&ll[0], &lr[0], 512, lrn);
    float learnErr = 0; for (int b = 0; b < kBands; ++b) learnErr += std::abs (le.getTarget()[(size_t) b] - inTone[(size_t) b]);
    check (le.learnCount.load() == 1 && learnErr < 1.5f, "learn captures the tone of the signal");

    std::printf (failures == 0 ? "ALL PASSED\n" : "%d FAILED\n", failures);
    return failures;
}
