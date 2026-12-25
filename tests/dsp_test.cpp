//==============================================================================
//  Javry Vari-Mu v1.1.0 - numeric DSP verification (pure C++, no JUCE)
//
//    Build (Zig Clang / any C++20 compiler):
//      zig c++ -std=c++20 -O2 -Wall -Wextra -I Source tests/dsp_test.cpp -o JavryVariMuDspTest
//    Run:
//      ./JavryVariMuDspTest
//
//  Checks (v1.1.0: dedicated M-S mastering, COMPRESS only, no AUTO GAIN)
//    1. Half-band FIR design (257 taps, Kaiser beta 10.5): symmetry, DC gain,
//       passband ripple <= 0.01 dB to 0.227 cyc, stopband <= -100 dB from
//       0.273 cyc, -6.02 dB at 0.25 cyc.
//    2. Oversampling / latency at 44.1k..384k: factor 8/4/2/1, internal rate
//       ~352.8-384 kHz, reported latency == impulse peak position (224/192/128/0).
//    3. Hard-wire BYPASS: bit-exact delayed dry, zero analog tolerance,
//       NaN/Inf input never leaks through.
//    4/5. COMPRESS gain-reduction curve (soft knee ~1.5:1, variable ratio rising
//       with level); STD (5670) vs T-BAR (6BA6x4): identical while GR <= 6 dB,
//       deeper above, more odd bite (H3, H3/H2) at the same drive. LIMIT removed.
//    6. ATTACK 25 / 40 / 70 ms (closed-loop time constant) and RECOVERY
//       0.2 / 0.4 / 0.6 / 4 / 8 s (GR decay time).
//    7. HP SC 100 Hz (-3 dB) side-chain filter: bass GR reduction, no change at 1 kHz.
//    8/9. Dedicated M-S matrix: encode -> decode bit-exact DRY round trip;
//       LINK on (shared GR, Mid == Side meters) vs LINK off (Mid / Side
//       independent compression; pure Mid uses the Mid path, pure Side the Side
//       path; GR meter separation).
//   10. DRY/WET 0 % / 50 % / 100 %.
//   11. Harmonic structure (COMPRESS STD / T-BAR): H2 > H3 > H4 > H5 > H6 taper,
//       7th+ suppressed, 2nd/3rd dominant, THD rises with gain reduction.
//   12. 8x linear-phase oversampling aliasing suppression (<= -100 dBc).
//   13. Pure GR VU meters (left = Mid GR, right = Side GR): exact 0.000 dB on
//       silence / below threshold / BYPASS / after release; COMPRESS only and
//       no AUTO GAIN (output drops by the gain reduction).
//   14/15. DC blocker (2.5 Hz) and DC offset of the asymmetric harmonics;
//       M/S analog tolerance (Mid +0.03 dB, Side -0.03 dB), NaN/Inf/denormal
//       safety, hot input, extreme settings (GR capped at 40 dB), 1x mode, mono.
//   16. GR = 0 always-on analog texture: nickel-core HF loss (-0.50 .. -0.90 dB
//       @ 20 kHz, 44.1 / 48 / 96 kHz consistent), low-level even-order tube
//       warmth (H2 1.6-2.0x at -24 .. -6 dBFS, 0 dBFS THD <= 4.5 %), 30 Hz
//       high-level flux boost suppressed (<= +0.5 dB @ -6 dBFS) with the LF
//       iron saturation harmonics retained.
//==============================================================================

#include "JavryVariMuDsp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace jvm;

namespace
{
    int gChecks = 0;
    int gFailures = 0;
    std::vector<std::string> gFailedNames;

    void check (bool ok, const std::string& name, const std::string& detail = {})
    {
        ++gChecks;
        if (ok)
            std::printf ("  [PASS] %s%s\n", name.c_str(), detail.empty() ? "" : ("  (" + detail + ")").c_str());
        else
        {
            ++gFailures;
            gFailedNames.push_back (name);
            std::printf ("  [FAIL] %s%s\n", name.c_str(), detail.empty() ? "" : ("  (" + detail + ")").c_str());
        }
    }

    std::string fmt (const char* f, double a, double b = 0.0, double c = 0.0)
    {
        char buf[320];
        std::snprintf (buf, sizeof (buf), f, a, b, c);
        return std::string (buf);
    }

    std::string fmt4 (const char* f, double a, double b, double c, double d)
    {
        char buf[320];
        std::snprintf (buf, sizeof (buf), f, a, b, c, d);
        return std::string (buf);
    }

    std::string fmt5 (const char* f, double a, double b, double c, double d, double e)
    {
        char buf[320];
        std::snprintf (buf, sizeof (buf), f, a, b, c, d, e);
        return std::string (buf);
    }

    //--------------------------------------------------------------------------
    struct StereoSignal
    {
        std::vector<float> L, R;
    };

    void runDsp (JavryVariMuDsp& dsp, StereoSignal& sig, int blockSize = 256)
    {
        const int n = (int) sig.L.size();
        int pos = 0;
        while (pos < n)
        {
            const int cnt = std::min (blockSize, n - pos);
            float* ch[2] = { sig.L.data() + pos, sig.R.data() + pos };
            dsp.processBlock (ch, 2, cnt);
            pos += cnt;
        }
    }

    StereoSignal makeTone (double fs, double freq, double ampPeak, double seconds)
    {
        const int n = (int) std::llround (fs * seconds);
        StereoSignal s;
        s.L.resize ((size_t) n);
        s.R.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double v = ampPeak * std::sin (2.0 * kPi * freq * (double) i / fs);
            s.L[(size_t) i] = (float) v;
            s.R[(size_t) i] = (float) v;
        }
        return s;
    }

    double rmsDb (const std::vector<float>& v, int i0, int i1)
    {
        double s = 0.0;
        for (int i = i0; i < i1; ++i)
            s += (double) v[(size_t) i] * (double) v[(size_t) i];
        return 10.0 * std::log10 (std::max (1.0e-30, s / (double) std::max (1, i1 - i0)));
    }

    double dftAmplitude (const std::vector<float>& y, int i0, int len, double f, double fs)
    {
        const double wStep = 2.0 * kPi / (double) (len - 1);
        double re = 0.0, im = 0.0, wsum = 0.0;
        for (int i = 0; i < len; ++i)
        {
            const double w = 0.42 - 0.5 * std::cos (wStep * i) + 0.08 * std::cos (2.0 * wStep * i);   // Blackman
            const double ph = 2.0 * kPi * f * (double) i / fs;
            const double v = (double) y[(size_t) (i0 + i)] * w;
            re += v * std::cos (ph);
            im -= v * std::sin (ph);
            wsum += w;
        }
        return 2.0 * std::sqrt (re * re + im * im) / wsum;
    }

    struct Harmonics
    {
        double f1 = 0.0;
        double h[10] {};      // h[k] = k-th harmonic in % of fundamental (k = 2..9)
        double thd = 0.0;     // % (2..9)
    };

    Harmonics analyseHarmonics (const std::vector<float>& y, double fs, double f0, int nCycles = 48)
    {
        const int len = (int) std::llround ((double) nCycles * fs / f0);
        const int i0  = (int) y.size() - len - (int) (0.05 * fs);
        Harmonics h;
        h.f1 = dftAmplitude (y, i0, len, f0, fs);
        double sum = 0.0;
        for (int k = 2; k <= 9; ++k)
        {
            h.h[k] = 100.0 * dftAmplitude (y, i0, len, (double) k * f0, fs) / std::max (1.0e-12, h.f1);
            sum += h.h[k] * h.h[k];
        }
        h.thd = std::sqrt (sum);
        return h;
    }

    bool allFinite (const std::vector<float>& v)
    {
        for (float x : v)
            if (! std::isfinite (x))
                return false;
        return true;
    }

    double peakAbs (const std::vector<float>& v)
    {
        double p = 0.0;
        for (float x : v)
            p = std::max (p, (double) std::abs (x));
        return p;
    }

    double meanAbs (const std::vector<float>& v, int i0, int i1)
    {
        double s = 0.0;
        for (int i = i0; i < i1; ++i)
            s += std::abs ((double) v[(size_t) i]);
        return s / (double) std::max (1, i1 - i0);
    }

    //--------------------------------------------------------------------------
    //  Steady-state gain reduction for a sine at `lvlDb` dBFS RMS (peak amp = sqrt(2)*rms)
    //--------------------------------------------------------------------------
    struct SteadyResult
    {
        double grDb = 0.0;
        double outRmsDb = -100.0;
        double detDb = -100.0;
        double grSmoothed = 0.0;
        Harmonics harm;
        double peak = 0.0;
        std::vector<float> L;
    };

    Parameters baseParams()
    {
        Parameters p;
        p.dualInputDb = 0.0;
        p.thresholdL = p.thresholdR = -20.0;
        p.attackL = p.attackR = 40.0;
        p.recoveryL = p.recoveryR = 2;      // 0.6 s
        p.outputL = p.outputR = 0.0;
        p.mix = 1.0;
        p.hpSidechain = false; p.link = true;
        p.bypass = false; p.tbar = false;
        return p;
    }

    SteadyResult measureSteady (double fs, double lvlDb, const Parameters& p, double secs = 1.6,
                                double freq = 1000.0, bool analyse = false)
    {
        JavryVariMuDsp dsp;
        dsp.prepare (fs);
        dsp.setParameters (p);

        const double amp = std::pow (10.0, lvlDb / 20.0) * std::sqrt (2.0);
        // short raised-cosine fade-in (150 ms) so the static point settles without an
        // onset overshoot (a hard onset above threshold overshoots then releases)
        StereoSignal s = makeTone (fs, freq, amp, secs);
        {
            const int nFade = std::min ((int) s.L.size(), (int) (0.15 * fs));
            for (int i = 0; i < nFade; ++i)
            {
                const double t = (double) i / (double) nFade;
                const float g = (float) (t * t * (3.0 - 2.0 * t));
                s.L[(size_t) i] *= g;
                s.R[(size_t) i] *= g;
            }
        }
        runDsp (dsp, s);

        const int n = (int) s.L.size();
        const int i1 = n;
        const int i0 = n - (int) (0.30 * fs);
        SteadyResult r;
        r.outRmsDb  = rmsDb (s.L, i0, i1);
        r.grDb      = lvlDb - r.outRmsDb;
        r.detDb     = dsp.getDetectorLevelDb (0);
        r.grSmoothed = dsp.getGainReductionSmoothedDb (0);
        r.peak      = peakAbs (s.L);
        if (analyse)
            r.harm = analyseHarmonics (s.L, fs, freq, 48);
        r.L = std::move (s.L);
        return r;
    }

    //--------------------------------------------------------------------------
    //  Closed-loop attack time constant: small +1.5 dB step from a compressed
    //  steady state (x_over = 10 dB), log-linear fit of the remaining GR.
    //--------------------------------------------------------------------------
    double measureAttackTauMs (double fs, double attackMs, bool tbar)
    {
        JavryVariMuDsp dsp;
        dsp.prepare (fs);
        Parameters p = baseParams();
        p.attackL = p.attackR = attackMs;
        p.tbar = tbar;
        dsp.setParameters (p);

        const double thr = -20.0;
        const double amp0 = std::pow (10.0, (thr + 10.0) / 20.0) * std::sqrt (2.0);
        const double amp1 = std::pow (10.0, (thr + 11.5) / 20.0) * std::sqrt (2.0);

        double phase = 0.0;
        auto feed = [&] (double amp, int cnt, int block, std::vector<float>& traj, double dtStep)
        {
            std::vector<float> L ((size_t) block), R ((size_t) block);
            int done = 0;
            while (done < cnt)
            {
                const int c = std::min (block, cnt - done);
                for (int i = 0; i < c; ++i)
                {
                    const double v = amp * std::sin (phase);
                    phase += 2.0 * kPi * 1000.0 / fs;
                    L[(size_t) i] = (float) v; R[(size_t) i] = (float) v;
                }
                float* ch[2] = { L.data(), R.data() };
                dsp.processBlock (ch, 2, c);
                done += c;
                if (dtStep > 0.0)
                    traj.push_back ((float) dsp.getGainReductionSmoothedDb (0));
            }
        };

        feed (amp0, (int) (fs * 3.5), 256, *(new std::vector<float>()), 0.0);
        const double g0 = dsp.getGainReductionSmoothedDb (0);

        const int block = 48;                  // 1 ms at 48 kHz
        std::vector<float> traj;
        traj.reserve (600);
        feed (amp1, (int) (fs * 0.5), block, traj, 1.0);

        const double gInf = (double) traj.back();
        // log-linear regression over the region where the remaining part is 10 .. 70 %
        double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
        int cnt = 0;
        for (size_t k = 0; k < traj.size(); ++k)
        {
            const double f = (gInf - (double) traj[k]) / std::max (1.0e-9, gInf - g0);
            if (f > 0.10 && f < 0.70)
            {
                const double t = (double) k * (double) block / fs;
                const double y = std::log (f);
                sx += t; sy += y; sxx += t * t; sxy += t * y; ++cnt;
            }
        }
        if (cnt < 3)
            return -1.0;
        const double slope = ((double) cnt * sxy - sx * sy) / ((double) cnt * sxx - sx * sx);
        return -1000.0 / slope;               // seconds -> ms
    }

    //--------------------------------------------------------------------------
    //  RECOVERY: GR decay time (63.2 %) after the input drops below threshold.
    //--------------------------------------------------------------------------
    double measureRecoverySec (double fs, int recIdx)
    {
        JavryVariMuDsp dsp;
        dsp.prepare (fs);
        Parameters p = baseParams();
        p.recoveryL = p.recoveryR = recIdx;
        dsp.setParameters (p);

        const double thr = -20.0;
        const double amp   = std::pow (10.0, (thr + 18.0) / 20.0) * std::sqrt (2.0);   // GR ~ 5.4 dB
        const double ampLo = std::pow (10.0, (thr - 25.0) / 20.0) * std::sqrt (2.0);   // below threshold
        double phase = 0.0;

        auto feed = [&] (double a, int cnt)
        {
            std::vector<float> L (256), R (256);
            int done = 0;
            while (done < cnt)
            {
                const int c = std::min (256, cnt - done);
                for (int i = 0; i < c; ++i)
                {
                    const double v = a * std::sin (phase);
                    phase += 2.0 * kPi * 1000.0 / fs;
                    L[(size_t) i] = (float) v; R[(size_t) i] = (float) v;
                }
                float* ch[2] = { L.data(), R.data() };
                dsp.processBlock (ch, 2, c);
                done += c;
            }
        };

        feed (amp, (int) (fs * 3.0));
        const double gr0 = dsp.getGainReductionSmoothedDb (0);

        const int block = 48;                  // 1 ms
        std::vector<float> L ((size_t) block), R ((size_t) block);
        const double tMax = std::min (12.0, 1.2 * kRecoverySec[recIdx] + 0.5);
        for (int s = 0; s < (int) (tMax * fs / block); ++s)
        {
            for (int i = 0; i < block; ++i)
            {
                const double v = ampLo * std::sin (phase);
                phase += 2.0 * kPi * 1000.0 / fs;
                L[(size_t) i] = (float) v; R[(size_t) i] = (float) v;
            }
            float* ch[2] = { L.data(), R.data() };
            dsp.processBlock (ch, 2, block);
            if (dsp.getGainReductionSmoothedDb (0) <= gr0 * (1.0 - 0.6321))
                return (double) (s + 1) * (double) block / fs;
        }
        return -1.0;
    }

    //--------------------------------------------------------------------------
    //  Aliasing: 15 kHz tone, folded 3rd harmonic (with / without 8x OS)
    //--------------------------------------------------------------------------
    std::pair<double, double> measureAlias (double fs, double f0, double aliasFreq, double thrDb,
                                            bool tbar, bool os, double secs = 1.6)
    {
        JavryVariMuDsp dsp;
        dsp.prepare (fs, os);
        Parameters p = baseParams();
        p.thresholdL = p.thresholdR = thrDb;
        p.tbar = tbar;
        dsp.setParameters (p);

        StereoSignal s = makeTone (fs, f0, 0.5, secs);
        runDsp (dsp, s);
        const int n = (int) s.L.size();
        const int len = (int) std::llround (0.5 * fs);
        const int i0 = n - len - (int) (0.05 * fs);
        const double f1 = dftAmplitude (s.L, i0, len, f0, fs);
        const double al = dftAmplitude (s.L, i0, len, aliasFreq, fs);
        return { 20.0 * std::log10 (std::max (1.0e-15, al) / std::max (1.0e-15, f1)), f1 };
    }

    //==========================================================================
    void testHalfBandDesign()
    {
        std::printf ("\n=== 1. Half-band FIR design (257 taps, Kaiser beta = 10.5) ===\n");
        double g[128];
        designHalfBandTaps (g);

        std::vector<double> h (257, 0.0);
        h[128] = 0.5;
        double sum = 0.5;
        for (int k = 0; k < 128; ++k)
        {
            h[(size_t) (2 * k + 1)] = g[k];
            sum += g[k];
        }
        check (std::abs (sum - 1.0) < 1.0e-12, "DC gain = 1.0 (sum of taps)", fmt ("sum = %.12f", sum));

        double asym = 0.0;
        for (int j = 0; j < 257; ++j)
            asym = std::max (asym, std::abs (h[(size_t) j] - h[(size_t) (256 - j)]));
        check (asym < 1.0e-15, "symmetry h[j] == h[256-j]", fmt ("max asym = %.2e", asym));

        check (std::abs (h[128] - 0.5) < 1.0e-15, "centre tap = 0.5", fmt ("h[128] = %.15f", h[128]));
        double evenMax = 0.0;
        for (int j = 0; j < 257; j += 2)
            if (j != 128)
                evenMax = std::max (evenMax, std::abs (h[(size_t) j]));
        check (evenMax < 1.0e-15, "even taps (except centre) are zero (true half-band)", fmt ("max = %.2e", evenMax));

        auto magDb = [&] (double cyc)
        {
            double re = 0.0, im = 0.0;
            for (int j = 0; j < 257; ++j)
            {
                const double ph = 2.0 * kPi * cyc * (double) j;
                re += h[(size_t) j] * std::cos (ph);
                im -= h[(size_t) j] * std::sin (ph);
            }
            return 20.0 * std::log10 (std::max (1.0e-30, std::sqrt (re * re + im * im)));
        };

        double pbMax = 0.0;
        for (int i = 0; i <= 200; ++i)
            pbMax = std::max (pbMax, std::abs (magDb (0.227 * (double) i / 200.0)));
        check (pbMax < 0.01, "passband ripple 0 .. 0.227 cyc/sample <= 0.01 dB", fmt ("max dev %.5f dB", pbMax));

        const double atCut = magDb (0.25);
        check (std::abs (atCut - (-6.0206)) < 0.02, "half-band point 0.25 cyc = -6.02 dB", fmt ("%.4f dB", atCut));

        double sbMax = -300.0;
        for (int i = 0; i <= 454; ++i)
        {
            const double c = 0.273 + (0.5 - 0.273) * (double) i / 454.0;
            if (c < 0.4999)
                sbMax = std::max (sbMax, magDb (c));
        }
        check (sbMax <= -100.0, "stopband 0.273 .. 0.5 cyc/sample <= -100 dB", fmt ("worst %.1f dB", sbMax));
    }

    //==========================================================================
    void testRatesAndLatency()
    {
        std::printf ("\n=== 2. Oversampling & reported latency (impulse peak) ===\n");
        struct Cfg { double fs; int factor; int latency; } ;
        const Cfg cfgs[] = {
            {  44100.0, 8, 224 }, {  48000.0, 8, 224 },
            {  88200.0, 4, 192 }, {  96000.0, 4, 192 },
            { 176400.0, 2, 128 }, { 192000.0, 2, 128 },
            { 352800.0, 1,   0 }, { 384000.0, 1,   0 }
        };

        for (const auto& c : cfgs)
        {
            JavryVariMuDsp dsp;
            dsp.prepare (c.fs);
            Parameters p = baseParams();
            p.thresholdL = p.thresholdR = 6.0;      // no compression on the impulse
            dsp.setParameters (p);

            check (dsp.getOversamplingFactor() == c.factor,
                   fmt ("%.1f kHz: oversampling factor = %.0f", c.fs / 1000.0, (double) c.factor),
                   fmt ("got %.0f", (double) dsp.getOversamplingFactor()));
            const double internal = dsp.getInternalSampleRate();
            check (std::abs (internal - c.fs * c.factor) < 1.0 && internal >= 352700.0,
                   fmt ("  internal rate %.1f kHz (~352.8-384 kHz held)", internal / 1000.0));
            check (dsp.getLatencySamples() == c.latency,
                   fmt ("  reported latency = %.0f host samples (%.2f ms)", (double) c.latency,
                        1000.0 * c.latency / c.fs),
                   fmt ("got %.0f", (double) dsp.getLatencySamples()));

            const int total = c.latency + 4096;
            StereoSignal s;
            s.L.assign ((size_t) total, 0.0f);
            s.R.assign ((size_t) total, 0.0f);
            s.L[0] = 0.25f;
            s.R[0] = 0.25f;
            runDsp (dsp, s, 257);

            int peakIdx = 0;
            double peak = 0.0;
            for (int i = 0; i < total; ++i)
                if (std::abs ((double) s.L[(size_t) i]) > peak)
                {
                    peak = std::abs ((double) s.L[(size_t) i]);
                    peakIdx = i;
                }
            check (peakIdx == c.latency, "  impulse peak index == reported latency",
                   fmt ("peak index %.0f (latency %.0f), amp %.5f", (double) peakIdx, (double) c.latency, peak));
            check (peak > 0.01 && peak < 0.40, "  impulse response centred on reported latency", fmt ("peak %.5f", peak));
        }

        // oversampling disabled -> 1x, latency 0
        {
            JavryVariMuDsp dsp; dsp.prepare (48000.0, false);
            check (dsp.getOversamplingFactor() == 1 && dsp.getLatencySamples() == 0,
                   "oversampling disabled: 1x, latency 0");
        }
    }

    //==========================================================================
    void testBypass()
    {
        std::printf ("\n=== 3. Hard-wire BYPASS (bit-exact delayed dry) ===\n");
        const double fs = 48000.0;
        const int L = 224;

        JavryVariMuDsp dsp; dsp.prepare (fs);
        Parameters p = baseParams();
        p.bypass = true;
        p.dualInputDb = 12.0; p.outputL = p.outputR = 9.0; p.tbar = true;
        dsp.setParameters (p);

        const int n = 8192;
        StereoSignal s;
        s.L.resize ((size_t) n); s.R.resize ((size_t) n);
        StereoSignal in;
        in.L.resize ((size_t) n); in.R.resize ((size_t) n);
        unsigned int rng = 0x12345678u;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float v = ((float) (rng >> 8) / (float) (1u << 24)) * 1.2f - 0.6f;
            s.L[(size_t) i] = v; s.R[(size_t) i] = -v;
            in.L[(size_t) i] = v; in.R[(size_t) i] = -v;
        }
        runDsp (dsp, s);

        bool exactL = true, exactR = true, zeros = true;
        for (int i = 0; i < n; ++i)
        {
            const float want = (i >= L) ? in.L[(size_t) (i - L)] : 0.0f;
            if (s.L[(size_t) i] != want) exactL = false;
            const float wantR = (i >= L) ? in.R[(size_t) (i - L)] : 0.0f;
            if (s.R[(size_t) i] != wantR) exactR = false;
        }
        for (int i = 0; i < L; ++i)
            if (s.L[(size_t) i] != 0.0f || s.R[(size_t) i] != 0.0f) zeros = false;

        check (exactL && exactR, "BYPASS: output[n] == input[n-224] bit-exact (L and R)");
        check (zeros, "BYPASS: first 224 latency samples are exact zeros");

        // NaN/Inf never leaks through bypass
        {
            StereoSignal z;
            z.L.assign (1024, 0.0f); z.R.assign (1024, 0.0f);
            z.L[10] = std::numeric_limits<float>::quiet_NaN();
            z.L[11] = std::numeric_limits<float>::infinity();
            z.L[300] = 0.25f;
            runDsp (dsp, z);
            check (allFinite (z.L) && allFinite (z.R), "BYPASS: NaN/Inf input is sanitised (finite output)");
            check (z.L[(size_t) (300 + L)] == 0.25f, "BYPASS: valid sample still passes bit-exact after NaN");
        }

        // zero analog tolerance in bypass: identical L/R input -> identical L/R output
        {
            StereoSignal z = makeTone (fs, 1000.0, 0.25, 0.5);
            runDsp (dsp, z);
            const int i0 = 5000, i1 = 5000 + 4096;
            double maxDiff = 0.0;
            for (int i = i0; i < i1; ++i)
                maxDiff = std::max (maxDiff, std::abs ((double) z.L[(size_t) i] - (double) z.R[(size_t) i]));
            check (maxDiff == 0.0, "BYPASS: analog tolerance = 0 (identical L/R input -> identical L/R output)");
        }
    }

    //==========================================================================
    struct Curve
    {
        double gr[8] {};      // x_over = 3, 6, 10, 14, 18, 24, 30, 40
        double outDb[8] {};
        double det[8] {};
    };
    const double kXOver[8] = { 3.0, 6.0, 10.0, 14.0, 18.0, 24.0, 30.0, 40.0 };

    Curve measureCurve (double fs, bool tbar)
    {
        Curve c;
        for (int i = 0; i < 8; ++i)
        {
            Parameters p = baseParams();
            p.tbar = tbar; p.link = true;
            const SteadyResult r = measureSteady (fs, -20.0 + kXOver[i], p, 1.6);
            c.gr[i] = r.grSmoothed;      // dB (from the GR state)
            c.outDb[i] = r.outRmsDb;
            c.det[i] = r.detDb;
        }
        return c;
    }

    void testStaticCurves()
    {
        std::printf ("\n=== 4/5. COMPRESS gain-reduction curves + STD vs T-BAR (threshold -20 dBFS, 1 kHz) ===\n");
        const double fs = 48000.0;

        const Curve cs = measureCurve (fs, false);
        const Curve ct = measureCurve (fs, true);

        auto printCurve = [&] (const char* name, const Curve& c)
        {
            std::printf ("     %-14s", name);
            for (int i = 0; i < 8; ++i)
                std::printf (" %5.1f:%5.2f", kXOver[i], c.gr[i]);
            std::printf ("\n");
        };
        printCurve ("COMPRESS STD", cs);
        printCurve ("COMPRESS T-BAR", ct);

        // ---- COMPRESS only (v1.1): soft knee, ~1.5:1, variable ratio rising with level ----
        const double compRatioKnee = 4.0 / ((10.0 - cs.gr[2]) - (6.0 - cs.gr[1]));        // 6 -> 10 dB over
        const double compRatioDeep = 16.0 / ((40.0 - cs.gr[7]) - (24.0 - cs.gr[5]));      // 24 -> 40 dB over
        std::printf ("     COMPRESS STD secant ratio: knee(6-10 dB) %.2f:1, deep(24-40 dB) %.2f:1\n",
                     compRatioKnee, compRatioDeep);
        check (cs.gr[0] > 0.0 && cs.gr[0] < 0.4 && cs.gr[1] > 0.5 && cs.gr[1] < 1.3,
               "COMPRESS: soft knee (GR 0.1 dB at +3 dB, ~0.8 dB at +6 dB input over threshold)",
               fmt ("GR(3)=%.2f, GR(6)=%.2f dB", cs.gr[0], cs.gr[1]));
        check (compRatioKnee >= 1.40 && compRatioKnee <= 1.75,
               "COMPRESS: ~1.5:1 at the soft knee", fmt ("%.2f:1", compRatioKnee));
        check (compRatioDeep > compRatioKnee + 0.03 && compRatioDeep <= 2.0,
               "COMPRESS: variable ratio rises gradually with level",
               fmt ("knee %.2f:1 -> deep %.2f:1", compRatioKnee, compRatioDeep));
        check (cs.gr[4] >= 5.0 && cs.gr[4] <= 5.8,
               "COMPRESS: GR ~5.4 dB at +18 dB over threshold", fmt ("%.2f dB", cs.gr[4]));

        // ---- STD vs T-BAR: identical while GR <= 6 dB, diverging above ---------------
        double maxDiffLow = 0.0;
        for (int i = 0; i < 8; ++i)
            if (cs.gr[i] <= 6.0)
                maxDiffLow = std::max (maxDiffLow, std::abs (ct.gr[i] - cs.gr[i]));
        check (maxDiffLow <= 0.15, "STD vs T-BAR: near-identical while GR <= 6 dB (|diff| <= 0.15 dB)",
               fmt ("max |diff| = %.3f dB", maxDiffLow));

        const double dComp = ct.gr[7] - cs.gr[7];
        check (dComp >= 1.5, "STD vs T-BAR (COMPRESS, +40 dB over): T-BAR presses clearly deeper",
               fmt ("STD %.2f -> T-BAR %.2f dB (+%.2f dB)", cs.gr[7], ct.gr[7], dComp));

        // ---- harmonic character difference STD vs T-BAR at the same drive (COMPRESS) --
        {
            Parameters p = baseParams(); p.tbar = false;
            const SteadyResult a = measureSteady (fs, -2.0, p, 2.0, 1000.0, true);
            p.tbar = true;
            const SteadyResult b = measureSteady (fs, -2.0, p, 2.0, 1000.0, true);
            const double ratioA = a.harm.h[3] / std::max (1.0e-9, a.harm.h[2]);
            const double ratioB = b.harm.h[3] / std::max (1.0e-9, b.harm.h[2]);
            std::printf ("     COMPRESS -2 dBFS: STD GR %.2f THD %.3f %% (H2 %.3f, H3 %.3f, H3/H2 %.3f) | "
                         "T-BAR GR %.2f THD %.3f %% (H2 %.3f, H3 %.3f, H3/H2 %.3f)\n",
                         a.grSmoothed, a.harm.thd, a.harm.h[2], a.harm.h[3], ratioA,
                         b.grSmoothed, b.harm.thd, b.harm.h[2], b.harm.h[3], ratioB);
            check (b.harm.h[3] >= 1.05 * a.harm.h[3] && ratioB > ratioA,
                   "STD vs T-BAR: T-BAR carries more odd bite (H3 and H3/H2 higher at the same drive)",
                   fmt4 ("STD H3 %.3f %%, H3/H2 %.3f -> T-BAR H3 %.3f %%, H3/H2 %.3f",
                         a.harm.h[3], ratioA, b.harm.h[3], ratioB));
        }
    }

    //==========================================================================
    void testTimes()
    {
        std::printf ("\n=== 6. ATTACK (25 .. 70 ms) and RECOVERY (0.2 / 0.4 / 0.6 / 4 / 8 s) ===\n");
        const double fs = 48000.0;

        const double a25 = measureAttackTauMs (fs, 25.0, false);
        const double a40 = measureAttackTauMs (fs, 40.0, false);
        const double a70 = measureAttackTauMs (fs, 70.0, false);
        std::printf ("     COMPRESS attack knobs 25 / 40 / 70 ms -> measured closed-loop tau %.1f / %.1f / %.1f ms\n",
                     a25, a40, a70);
        check (a25 > 19.0 && a25 < 33.0, "ATTACK 25 ms: closed-loop time constant ~25 ms", fmt ("%.1f ms", a25));
        check (a40 > 33.0 && a40 < 50.0, "ATTACK 40 ms: closed-loop time constant ~40 ms", fmt ("%.1f ms", a40));
        check (a70 > 58.0 && a70 < 86.0, "ATTACK 70 ms: closed-loop time constant ~70 ms", fmt ("%.1f ms", a70));
        check (a70 / std::max (1.0, a25) > 2.4 && a70 / std::max (1.0, a25) < 3.3,
               "ATTACK slow/fast range (70 ms / 25 ms) = 2.8x", fmt ("%.2fx", a70 / std::max (1.0, a25)));

        // RECOVERY steps
        for (int r = 0; r < kNumRecoverySteps; ++r)
        {
            const double tau = kRecoverySec[r];
            const double meas = measureRecoverySec (fs, r);
            std::printf ("     RECOVERY step %d (%.1f s) -> GR decay t63 = %.3f s\n", r, tau, meas);
            const double tol = 0.015 + 0.04 * tau;
            check (meas > tau - tol && meas < tau + tol,
                   fmt ("RECOVERY %.1f s: GR decay time constant matches (t63)", tau),
                   fmt ("%.3f s (target %.1f s)", meas, tau));
        }
        check (kRecoverySec[0] == 0.2 && kRecoverySec[1] == 0.4 && kRecoverySec[2] == 0.6
               && kRecoverySec[3] == 4.0 && kRecoverySec[4] == 8.0,
               "RECOVERY step table = 0.2 / 0.4 / 0.6 / 4 / 8 s");
    }

    //==========================================================================
    void testHpSidechain()
    {
        std::printf ("\n=== 7. HP SC (100 Hz, -3 dB) side-chain filter ===\n");
        const double fs = 48000.0;

        // Side-chain level reading with no compression (threshold +6 dB -> GR = 0), so the
        // detector level is exactly input + filter response. Averaged over the last 0.5 s.
        auto scLevel = [&] (double freq, bool hpOn) -> double
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams();
            p.thresholdL = p.thresholdR = 6.0;
            p.hpSidechain = hpOn;
            dsp.setParameters (p);
            const double amp = std::pow (10.0, -6.0 / 20.0) * std::sqrt (2.0);
            StereoSignal s = makeTone (fs, freq, amp, 2.5);
            const int n = (int) s.L.size();
            const int block = 256;
            double acc = 0.0; int cnt = 0;
            for (int pos = 0; pos + block <= n; pos += block)
            {
                float* ch[2] = { s.L.data() + pos, s.R.data() + pos };
                dsp.processBlock (ch, 2, block);
                if (pos >= n - (int) (0.5 * fs)) { acc += dsp.getDetectorLevelDb (0); ++cnt; }
            }
            return acc / (double) std::max (1, cnt);
        };

        const double l50Off = scLevel (50.0, false),  l50On = scLevel (50.0, true);
        const double l100Off = scLevel (100.0, false), l100On = scLevel (100.0, true);
        const double l1kOff = scLevel (1000.0, false), l1kOn = scLevel (1000.0, true);
        std::printf ("     side-chain level (GR=0): 50 Hz %.2f -> %.2f dBFS (%.2f dB) | 100 Hz %.2f -> %.2f dBFS (%.2f dB) | "
                     "1 kHz %.2f -> %.2f dBFS (%.2f dB)\n",
                     l50Off, l50On, l50Off - l50On, l100Off, l100On, l100Off - l100On, l1kOff, l1kOn, l1kOff - l1kOn);

        check (std::abs ((l1kOff - l1kOn)) < 0.05, "HP SC on: 1 kHz side-chain level unchanged",
               fmt ("%.3f dB", l1kOff - l1kOn));
        check ((l100Off - l100On) > 2.8 && (l100Off - l100On) < 3.3,
               "HP SC: -3 dB at 100 Hz (2nd-order Butterworth)", fmt ("%.2f dB", l100Off - l100On));
        check ((l50Off - l50On) > 11.0 && (l50Off - l50On) < 13.5,
               "HP SC: ~-12.3 dB at 50 Hz (2nd order, 12 dB/oct)", fmt ("%.2f dB", l50Off - l50On));

        // Functional checks with compression active
        Parameters p = baseParams(); p.hpSidechain = false;
        const SteadyResult off1k = measureSteady (fs, -6.0, p, 1.6, 1000.0);
        p.hpSidechain = true;
        const SteadyResult on1k = measureSteady (fs, -6.0, p, 1.6, 1000.0);
        check (std::abs (on1k.grSmoothed - off1k.grSmoothed) < 0.05,
               "HP SC on: 1 kHz gain reduction unchanged", fmt ("%.3f vs %.3f dB", off1k.grSmoothed, on1k.grSmoothed));

        p.hpSidechain = false;
        const SteadyResult off50 = measureSteady (fs, -6.0, p, 2.5, 50.0);
        p.hpSidechain = true;
        const SteadyResult on50 = measureSteady (fs, -6.0, p, 2.5, 50.0);
        std::printf ("     50 Hz -6 dBFS: GR %.2f dB (HP SC off) -> %.2f dB (HP SC on)\n", off50.grSmoothed, on50.grSmoothed);
        check (off50.grSmoothed > 2.0 && on50.grSmoothed < 0.5 * off50.grSmoothed,
               "HP SC on: 50 Hz bass no longer triggers the side-chain (GR collapses)",
               fmt ("GR %.2f -> %.2f dB", off50.grSmoothed, on50.grSmoothed));
    }

    //==========================================================================
    void testLinkAndMs()
    {
        std::printf ("\n=== 8/9. Dedicated M-S matrix (fixed), LINK vs Mid/Side independent compression ===\n");
        const double fs = 48000.0;

        // stereo from Mid (M) and Side (S) tones: L = M + S, R = M - S
        auto runMS = [&] (JavryVariMuDsp& dsp, bool linkOn, double thrMid, double thrSide,
                          double ampMid, double ampSide, StereoSignal& out, double secs, double mix = 1.0)
        {
            dsp.prepare (fs);
            Parameters p = baseParams();
            p.link = linkOn; p.thresholdL = thrMid; p.thresholdR = thrSide; p.mix = mix;
            dsp.setParameters (p);
            const int n = (int) (fs * secs);
            out.L.resize ((size_t) n); out.R.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / fs;
                const double m = ampMid  * std::sin (2.0 * kPi * 1000.0 * t);
                const double s = ampSide * std::sin (2.0 * kPi * 1000.0 * t);
                out.L[(size_t) i] = (float) (m + s);
                out.R[(size_t) i] = (float) (m - s);
            }
            runDsp (dsp, out);
        };

        // RMS (dB) of the decoded Mid (a+b)/2 or Side (a-b)/2 over the last 0.3 s
        auto rmsMs = [&] (const std::vector<float>& a, const std::vector<float>& b, bool mid) -> double
        {
            const int n = (int) a.size();
            double sum = 0.0;
            for (int i = n - 14400; i < n; ++i)
            {
                const double v = (mid ? 0.5 * ((double) a[(size_t) i] + (double) b[(size_t) i])
                                      : 0.5 * ((double) a[(size_t) i] - (double) b[(size_t) i]));
                sum += v * v;
            }
            return 10.0 * std::log10 (std::max (1.0e-30, sum / 14400.0));
        };

        const double ampLoud  = std::pow (10.0, (-6.0) / 20.0) * std::sqrt (2.0);     // -6 dBFS RMS
        const double ampQuiet = std::pow (10.0, (-40.0) / 20.0) * std::sqrt (2.0);    // -40 dBFS RMS
        const int lat = 224;

        // ---- 1) M-S encode -> process -> decode round trip: DRY path == input delayed ----
        {
            StereoSignal ms;
            JavryVariMuDsp d;
            runMS (d, true, -20.0, -20.0, ampLoud, ampLoud * 0.5, ms, 1.2, 0.0);       // mix = DRY
            bool exact = true;
            for (int i = lat + 100; i < 20000; ++i)
            {
                const double t = (double) (i - lat) / fs;
                const double m = ampLoud * std::sin (2.0 * kPi * 1000.0 * t);
                const double sd = ampLoud * 0.5 * std::sin (2.0 * kPi * 1000.0 * t);
                const float wantL = (float) (m + sd), wantR = (float) (m - sd);
                if (ms.L[(size_t) i] != wantL || ms.R[(size_t) i] != wantR)
                    exact = false;
            }
            check (exact, "M-S: encode (L/R -> Mid/Side) -> decode (L = M+S, R = M-S) is bit-exact on the DRY path");
        }

        // ---- 2) LINK ON, pure Mid signal (L == R, Side = 0): shared link moves both meters --
        {
            StereoSignal out;
            JavryVariMuDsp d;
            runMS (d, true, -20.0, -20.0, ampLoud, 0.0, out, 1.6);
            const double midOut = rmsMs (out.L, out.R, true);
            const double grMid  = -6.0 - midOut + 0.03;          // Mid carries the +0.03 dB tolerance
            const double sideOut = rmsMs (out.L, out.R, false);
            const float m0 = d.getMeterGrDb (0), m1 = d.getMeterGrDb (1);
            std::printf ("     LINK ON, pure Mid (-6 dBFS): Mid GR %.2f dB | meters Mid %.2f / Side %.2f dB | Side out %.1f dBFS\n",
                         grMid, m0, m1, sideOut);
            check (grMid > 2.5 && std::abs (grMid - 3.76) < 0.35,
                   "M-S LINK on: pure Mid (L == R) is compressed by the Mid path (~3.76 dB GR at -6 dBFS)",
                   fmt ("GR %.2f dB", grMid));
            check (m0 > 2.5 && std::abs (m0 - m1) < 0.01f,
                   "LINK on: shared GR -> Mid and Side GR meters show the identical gain reduction",
                   fmt ("Mid %.2f dB, Side %.2f dB", m0, m1));
        }

        // ---- 3) LINK OFF: Mid and Side compress independently; meters show M GR / S GR -------
        {
            StereoSignal outM, outS;
            JavryVariMuDsp dM, dS;
            runMS (dM, false, -20.0, -20.0, ampLoud, ampQuiet, outM, 1.6);    // loud Mid, quiet Side
            const double midOutM  = rmsMs (outM.L, outM.R, true);
            const double sideOutM = rmsMs (outM.L, outM.R, false);
            const double grMidM   = -6.0 - midOutM + 0.03;
            const double grSideM  = -40.0 - sideOutM - 0.03;
            const float mMid = dM.getMeterGrDb (0), mSide = dM.getMeterGrDb (1);
            std::printf ("     LINK OFF (loud Mid, quiet Side): Mid GR %.2f dB (meter %.2f) | Side GR %.2f dB (meter %.3f)\n",
                         grMidM, mMid, grSideM, mSide);
            check (grMidM > 2.5 && grSideM > -0.15 && grSideM < 0.15,
                   "M-S LINK off: Mid compresses, Side passes untouched (independent Mid / Side compression)",
                   fmt ("Mid GR %.2f dB, Side GR %.2f dB", grMidM, grSideM));
            check (mMid > 2.5 && mSide == 0.0f,
                   "GR meters (LINK off): left = Mid GR (active), right = Side GR = 0.000 dB (below threshold)",
                   fmt ("Mid %.2f dB, Side %.3f dB", mMid, mSide));

            runMS (dS, false, -20.0, -20.0, ampQuiet, ampLoud, outS, 1.6);    // quiet Mid, loud Side
            const double midOutS  = rmsMs (outS.L, outS.R, true);
            const double sideOutS = rmsMs (outS.L, outS.R, false);
            const double grMidS   = -40.0 - midOutS + 0.03;
            const double grSideS  = -6.0 - sideOutS - 0.03;
            const float mMid2 = dS.getMeterGrDb (0), mSide2 = dS.getMeterGrDb (1);
            std::printf ("     LINK OFF (quiet Mid, loud Side): Mid GR %.2f dB (meter %.3f) | Side GR %.2f dB (meter %.2f)\n",
                         grMidS, mMid2, grSideS, mSide2);
            check (grSideS > 2.5 && grMidS > -0.15 && grMidS < 0.15,
                   "M-S LINK off: Side compresses, Mid passes untouched (right controls act on Side)",
                   fmt ("Mid GR %.2f dB, Side GR %.2f dB", grMidS, grSideS));
            check (mSide2 > 2.5 && mMid2 == 0.0f,
                   "GR meters (LINK off): left = Mid GR = 0.000 dB, right = Side GR (active)",
                   fmt ("Mid %.3f dB, Side %.2f dB", mMid2, mSide2));
        }

        // ---- 4) M-S matrix routing with split thresholds (LINK off, Mid -35, Side +6) --------
        {
            StereoSignal midMS, sideMS;
            JavryVariMuDsp dMid, dSide;
            runMS (dMid,  false, -35.0, 6.0, ampLoud, 0.0,     midMS,  1.6);   // pure Mid  (L == R)
            runMS (dSide, false, -35.0, 6.0, 0.0,     ampLoud, sideMS, 1.6);   // pure Side (R == -L)
            const double midOutDb  = rmsMs (midMS.L, midMS.R, true);
            const double midOutRDb = rmsMs (midMS.L, midMS.R, false);
            const double sideLDb   = rmsMs (sideMS.L, sideMS.R, true);
            const double sideOutDb = rmsMs (sideMS.L, sideMS.R, false);
            std::printf ("     split thresholds (Mid -35, Side +6): pure Mid out %.2f dBFS (GR %.2f) | pure Side out %.2f dBFS\n",
                         midOutDb, -6.0 - midOutDb + 0.03, sideOutDb);
            check (-6.0 - midOutDb + 0.03 > 8.0 && midOutRDb < -100.0,
                   "M-S: pure Mid (L == R) is routed to the Mid path (Mid threshold -35 compresses; L == R out, Side = 0)",
                   fmt ("Mid GR %.2f dB, Side out %.0f dBFS", -6.0 - midOutDb + 0.03, midOutRDb));
            check (std::abs (sideOutDb - (-6.0)) < 0.15 && sideLDb < -100.0,
                   "M-S: pure Side (L == -R) is routed to the Side path (Side threshold +6 leaves it untouched; Mid = 0)",
                   fmt ("Side out %.2f dBFS vs in -6.00 dBFS, Mid out %.0f dBFS", sideOutDb, sideLDb));
            check (dMid.getMeterGrDb (1) == 0.0f && dSide.getMeterGrDb (0) == 0.0f,
                   "M-S routing: inactive side of the matrix reads 0.000 dB on its GR meter");
        }
    }

    //==========================================================================
    void testMix()
    {
        std::printf ("\n=== 10. DRY / WET mix (0 %% / 50 %% / 100 %%) ===\n");
        const double fs = 48000.0;
        const double ampDb = -6.0;
        const double amp = std::pow (10.0, ampDb / 20.0) * std::sqrt (2.0);
        const int n = (int) (fs * 1.6);
        const int lat = 224;

        std::vector<float> dry, wet, mix50;
        {
            JavryVariMuDsp d; d.prepare (fs);
            Parameters p = baseParams(); p.mix = 1.0; d.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, amp, 1.6);
            runDsp (d, s);
            wet = s.L;
        }
        {
            JavryVariMuDsp d; d.prepare (fs);
            Parameters p = baseParams(); p.mix = 0.0; d.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, amp, 1.6);
            runDsp (d, s);
            dry = s.L;
        }
        {
            JavryVariMuDsp d; d.prepare (fs);
            Parameters p = baseParams(); p.mix = 0.5; d.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, amp, 1.6);
            runDsp (d, s);
            mix50 = s.L;
        }

        // 0 % -> delayed dry, bit-exact
        bool dryExact = true;
        for (int i = lat + 10; i < n; ++i)
        {
            const float want = (float) (amp * std::sin (2.0 * kPi * 1000.0 * (double) (i - lat) / fs));
            if (dry[i] != want) dryExact = false;
        }
        check (dryExact, "DRY/WET 0 %: output == input delayed by the reported latency, bit-exact");

        const double grWet = ampDb - rmsDb (wet, n - 14400, n);
        check (grWet > 2.5, "DRY/WET 100 %: full wet gain reduction", fmt ("GR %.2f dB", grWet));

        double maxErr = 0.0;
        for (int i = lat + 10; i < n; ++i)
            maxErr = std::max (maxErr, std::abs ((double) mix50[(size_t) i] - 0.5 * ((double) dry[(size_t) i] + (double) wet[(size_t) i])));
        check (maxErr < 1.0e-6, "DRY/WET 50 %: output == 0.5*(dry + wet)",
               fmt ("max |err| = %.2e", maxErr));
        check (rmsDb (mix50, n - 14400, n) < rmsDb (dry, n - 14400, n) - 0.5
               && rmsDb (mix50, n - 14400, n) > rmsDb (wet, n - 14400, n) + 0.5,
               "DRY/WET 50 %: level between dry and wet",
               fmt ("dry %.2f / 50pct %.2f / wet %.2f dBFS", rmsDb (dry, n - 14400, n), rmsDb (mix50, n - 14400, n),
                    rmsDb (wet, n - 14400, n)));
    }

    //==========================================================================
    void testHarmonics()
    {
        std::printf ("\n=== 11. Harmonic structure (COMPRESS: 2nd/3rd dominant, monotonic taper to 6th) ===\n");
        const double fs = 48000.0;

        struct Pt { double lvlDb; bool tbar; const char* name; };
        const Pt pts[] = {
            {  -2.0, false, "COMPRESS STD   -2 dBFS" },
            {   2.0, false, "COMPRESS STD   +2 dBFS" },
            {  -2.0, true,  "COMPRESS T-BAR  -2 dBFS" },
            {   2.0, true,  "COMPRESS T-BAR  +2 dBFS" }
        };

        for (const auto& pt : pts)
        {
            Parameters p = baseParams();
            p.tbar = pt.tbar;
            const SteadyResult r = measureSteady (fs, pt.lvlDb, p, 2.2, 1000.0, true);
            const Harmonics& h = r.harm;
            std::printf ("     %-26s GR %5.2f dB | THD %6.3f %% | H2 %6.3f H3 %6.3f H4 %6.3f H5 %6.3f H6 %6.3f | H7 %6.3f H8 %6.3f H9 %6.3f\n",
                         pt.name, r.grSmoothed, h.thd, h.h[2], h.h[3], h.h[4], h.h[5], h.h[6], h.h[7], h.h[8], h.h[9]);

            const bool taper = h.h[2] > h.h[3] && h.h[3] > h.h[4] && h.h[4] > h.h[5] && h.h[5] > h.h[6];
            const double dom23 = (h.h[2] * h.h[2] + h.h[3] * h.h[3]) / std::max (1.0e-12, h.thd * h.thd);
            const bool h6ok = h.h[6] >= 0.015 && h.h[7] < h.h[6] && h.h[8] < h.h[6] && h.h[9] < h.h[6];
            check (taper && dom23 > 0.80 && h6ok,
                   std::string (pt.name) + ": 6-harmonic taper H2>H3>H4>H5>H6, 2nd/3rd dominant, 7th+ suppressed",
                   fmt5 ("H2 %.3f > H3 %.3f > H4 %.3f > H5 %.3f > H6 %.3f (H7 < H6)", h.h[2], h.h[3], h.h[4], h.h[5], h.h[6]));
        }

        // THD grows monotonically with drive for both tube families (COMPRESS only in v1.1)
        struct Fam { bool tbar; const char* name; };
        const Fam fams[2] = { { false, "COMPRESS STD" }, { true, "COMPRESS T-BAR" } };
        for (const auto& f : fams)
        {
            double prev = -1.0; bool mono = true; double first = 0.0, last = 0.0;
            for (double lvl : { -14.0, -10.0, -6.0, -2.0, 2.0 })
            {
                Parameters p = baseParams();
                p.tbar = f.tbar;
                const SteadyResult r = measureSteady (fs, lvl, p, 1.8, 1000.0, true);
                if (prev < 0.0) first = r.harm.thd;
                if (prev > 0.0 && r.harm.thd <= prev) mono = false;
                prev = r.harm.thd; last = r.harm.thd;
            }
            check (mono, std::string (f.name) + ": THD grows monotonically with input drive (-14 -> +2 dBFS)",
                   fmt ("THD %.3f %% -> %.3f %%", first, last));
        }
    }

    //==========================================================================
    void testAliasing()
    {
        std::printf ("\n=== 12. Aliasing suppression (15 kHz tone, folded 3rd harmonic) ===\n");
        struct Case { double fs; double aliasFreq; };
        const Case cases[] = { { 44100.0, 900.0 }, { 48000.0, 3000.0 } };

        struct Setting { double thr; bool tbar; const char* name; };
        const Setting settings[] = {
            { -30.0, false, "COMPRESS STD deep GR" },
            { -24.0, false, "COMPRESS STD mid GR" },
            { -30.0, true,  "COMPRESS T-BAR deep GR" },
            { -24.0, true,  "COMPRESS T-BAR mid GR" }
        };

        for (const auto& c : cases)
        {
            for (const auto& st : settings)
            {
                const auto os   = measureAlias (c.fs, 15000.0, c.aliasFreq, st.thr, st.tbar, true);
                const auto noOs = measureAlias (c.fs, 15000.0, c.aliasFreq, st.thr, st.tbar, false);
                const double supp = noOs.first - os.first;
                std::printf ("     %.1f kHz %-24s: %6.1f dBc with 8x OS vs %6.1f dBc without -> suppression %5.1f dB\n",
                             c.fs / 1000.0, st.name, os.first, noOs.first, supp);
                check (os.first <= -100.0,
                       fmt ("%.1f kHz ", c.fs / 1000.0) + st.name + ": folded 3rd harmonic <= -100 dBc",
                       fmt ("%.1f dBc", os.first));
                check (supp >= 40.0,
                       fmt ("%.1f kHz ", c.fs / 1000.0) + st.name + ": 8x linear-phase FIR oversampling suppression >= 40 dB",
                       fmt ("%.1f dB", supp));
            }
        }
    }

    //==========================================================================
    void testMeters()
    {
        std::printf ("\n=== 13. Pure GR VU meters (left = Mid, right = Side) / COMPRESS only / no AUTO GAIN ===\n");
        const double fs = 48000.0;
        const double ampLoud = std::pow (10.0, (-6.0) / 20.0) * std::sqrt (2.0);

        auto metersZero = [] (JavryVariMuDsp& d) { return d.getMeterGrDb (0) == 0.0f && d.getMeterGrDb (1) == 0.0f; };

        // silence -> exact 0.000 dB on both GR meters
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams(); p.thresholdL = p.thresholdR = -40.0;
            dsp.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, 0.0, 1.0);
            runDsp (dsp, s);
            check (metersZero (dsp), "VU meters: silence -> Mid 0.000 dB / Side 0.000 dB");
        }

        // below threshold -> exact 0.000 dB
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams(); p.thresholdL = p.thresholdR = -20.0;
            dsp.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, std::pow (10.0, -30.0 / 20.0) * std::sqrt (2.0), 1.2);
            runDsp (dsp, s);
            check (metersZero (dsp), "VU meters: below threshold (-30 dBFS input, -20 dBFS threshold) -> 0.000 dB");
        }

        // BYPASS with loud input -> exact 0.000 dB
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams(); p.bypass = true; p.thresholdL = p.thresholdR = -40.0;
            dsp.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, ampLoud, 1.2);
            runDsp (dsp, s);
            check (metersZero (dsp), "VU meters: BYPASS with a loud input -> Mid 0.000 dB / Side 0.000 dB");
        }

        // loud signal -> needle shows GR (both channels, LINK on); after release into silence -> exact 0.000 dB
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams(); p.thresholdL = p.thresholdR = -20.0;
            p.recoveryL = p.recoveryR = 0;                       // 0.2 s release
            dsp.setParameters (p);
            StereoSignal s = makeTone (fs, 1000.0, ampLoud, 1.6);
            runDsp (dsp, s);
            const float durMid = dsp.getMeterGrDb (0), durSide = dsp.getMeterGrDb (1);
            check (durMid > 2.5f && durMid < 5.5f && std::abs (durMid - durSide) < 0.01f,
                   "VU meters: while compressing (-6 dBFS) the needles read gain reduction only (Mid == Side ~3.8 dB with LINK on)",
                   fmt ("Mid %.3f dB, Side %.3f dB", durMid, durSide));
            StereoSignal z = makeTone (fs, 1000.0, 0.0, 3.0);
            runDsp (dsp, z);
            check (metersZero (dsp), "VU meters: after release into silence the needles snap back to exact 0.000 dB",
                   fmt ("Mid %.4f dB, Side %.4f dB", dsp.getMeterGrDb (0), dsp.getMeterGrDb (1)));
        }

        // COMPRESS only + AUTO GAIN removed: classic compressor, output level drops by GR
        {
            Parameters p = baseParams();
            const SteadyResult r = measureSteady (fs, -6.0, p, 1.6);
            check (std::abs (r.grDb - 3.76) < 0.30,
                   "COMPRESS only / no AUTO GAIN: output is lower by the gain reduction (classic compressor balance, no makeup servo)",
                   fmt ("GR %.2f dB, out %.2f dBFS", r.grDb, r.outRmsDb));
        }
    }

    //==========================================================================
    void testDcAndSafety()
    {
        std::printf ("\n=== 14/15. DC blocker, stereo tolerance, NaN/Inf/denormal, hot input ===\n");
        const double fs = 48000.0;

        // DC input
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams();
            dsp.setParameters (p);
            StereoSignal t;
            const int n = (int) fs;
            t.L.assign ((size_t) n, 0.25f);
            t.R.assign ((size_t) n, 0.25f);
            runDsp (dsp, t);
            const double tail = meanAbs (t.L, n - (int) (0.1 * fs), n);
            check (tail < 1.0e-4, "DC input 0.25: output mean |y| < 1e-4 after 1 s (2.5 Hz DC blocker)",
                   fmt ("%.2e", tail));
        }
        // harmonics DC offset
        {
            Parameters p = baseParams();
            const SteadyResult r = measureSteady (fs, -2.0, p, 2.0);
            const int n = (int) r.L.size();
            double mean = 0.0;
            for (int i = n - 24000; i < n; ++i) mean += (double) r.L[(size_t) i];
            mean /= 24000.0;
            check (std::abs (mean) < 1.0e-4, "asymmetric tube harmonics: output DC offset < 1e-4", fmt ("mean %.2e", mean));
        }

        // M/S analog tolerance: Mid +0.03 dB, Side -0.03 dB (below threshold -> no GR)
        {
            Parameters p = baseParams();
            p.thresholdL = p.thresholdR = 6.0;      // no compression at -20 dBFS
            const double amp = std::pow (10.0, -20.0 / 20.0) * std::sqrt (2.0);
            const int n = (int) (fs * 2.0);
            const int len = (int) std::llround (0.5 * fs);
            const int i0 = n - len - (int) (0.05 * fs);

            JavryVariMuDsp dMid; dMid.prepare (fs); dMid.setParameters (p);
            StereoSignal mid = makeTone (fs, 1000.0, amp, 2.0);          // pure Mid (L == R)
            runDsp (dMid, mid);
            const double aMid = dftAmplitude (mid.L, i0, len, 1000.0, fs);

            JavryVariMuDsp dSide; dSide.prepare (fs); dSide.setParameters (p);
            StereoSignal side = makeTone (fs, 1000.0, amp, 2.0);         // pure Side (L = -R)
            for (int i = 0; i < n; ++i) side.R[(size_t) i] = -side.L[(size_t) i];
            runDsp (dSide, side);
            const double aSide = dftAmplitude (side.L, i0, len, 1000.0, fs);

            const double diff = linToDb (aMid / std::max (1.0e-12, aSide));
            check (std::abs (diff - 0.06) <= 0.015,
                   "M/S analog gain tolerance: Mid +0.03 dB, Side -0.03 dB (Mid - Side = +0.06 dB)",
                   fmt ("%.4f dB", diff));
        }

        // NaN / Inf / denormal inputs
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams();
            p.tbar = true; p.dualInputDb = 12.0;
            dsp.setParameters (p);
            StereoSignal t;
            t.L.assign (2048, 0.0f); t.R.assign (2048, 0.0f);
            t.L[10] = std::numeric_limits<float>::quiet_NaN();
            t.L[11] = std::numeric_limits<float>::infinity();
            t.L[12] = -std::numeric_limits<float>::infinity();
            t.L[100] = 1.0e-40f;
            t.R[200] = 1.0e-38f;
            for (int i = 500; i < 2048; ++i) { t.L[(size_t) i] = 0.5f * std::sin (0.1f * (float) i); t.R[(size_t) i] = t.L[(size_t) i]; }
            runDsp (dsp, t);
            check (allFinite (t.L) && allFinite (t.R), "NaN / Inf / denormal inputs -> finite output");
            double maxAbs = 0.0;
            for (int i = 600; i < 2048; ++i) maxAbs = std::max (maxAbs, (double) std::abs (t.L[(size_t) i]));
            check (maxAbs > 1.0e-3 && maxAbs < 10.0, "output recovers and stays bounded after NaN/Inf",
                   fmt ("peak %.4f", maxAbs));
        }

        // hot input + extreme settings: finite, GR capped at 40 dB
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams();
            p.tbar = true; p.dualInputDb = 12.0;
            p.thresholdL = p.thresholdR = -40.0; p.recoveryL = p.recoveryR = 3;
            dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 2.5, 2.0);       // +8 dBFS hot float input
            runDsp (dsp, t);
            const double pk = peakAbs (t.L);
            const double gr = dsp.getGainReductionSmoothedDb (0);
            check (allFinite (t.L) && allFinite (t.R) && pk < 10.0,
                   "+8 dBFS hot input, COMPRESS T-BAR, +12 dB drive, no NaN and bounded", fmt ("peak %.3f", pk));
            check (gr <= 40.0 + 1.0e-6, "gain reduction is capped at 40 dB", fmt ("GR %.2f dB", gr));
        }

        // 1x (no oversampling) still runs clean
        {
            JavryVariMuDsp dsp; dsp.prepare (fs, false);
            Parameters p = baseParams();
            dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, std::pow (10.0, -6.0 / 20.0) * std::sqrt (2.0), 1.6);
            runDsp (dsp, t);
            const double gr = dsp.getGainReductionSmoothedDb (0);
            check (allFinite (t.L) && std::abs (gr - 3.76) < 0.15, "1x mode (OS off): same compression behaviour as 8x",
                   fmt ("GR %.2f dB", gr));
        }

        // mono (1 channel) safety
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams();
            dsp.setParameters (p);
            std::vector<float> L (48000);
            for (int i = 0; i < 48000; ++i) L[(size_t) i] = (float) (0.5 * std::sin (2.0 * kPi * 1000.0 * (double) i / fs));
            int pos = 0;
            while (pos < 48000)
            {
                const int c = std::min (256, 48000 - pos);
                float* ch[2] = { L.data() + pos, nullptr };
                dsp.processBlock (ch, 1, c);
                pos += c;
            }
            check (allFinite (L) && dsp.getGainReductionSmoothedDb (0) > 2.0, "mono (1-channel) processing works",
                   fmt ("GR %.2f dB", dsp.getGainReductionSmoothedDb (0)));
        }
    }

    //==========================================================================
    // 16. GR = 0 always-on Manley Vari-Mu texture
    //     (nickel HF loss, low-level H2 warmth, 30 Hz flux boost suppression)
    //==========================================================================
    void testGrZeroTexture()
    {
        std::printf ("\n=== 16. GR = 0 analog texture: nickel HF loss, low-level H2 warmth, 30 Hz flux boost ===\n");
        const double fs = 48000.0;

        // ---- 16a. nickel-core HF loss: gentle first-order roll-off (~-0.68 dB @ 20 kHz) ----
        {
            double g2[3], g10[3], g18[3], g20[3];
            const double rates[3] = { 44100.0, 48000.0, 96000.0 };
            for (int i = 0; i < 3; ++i)
            {
                Parameters p = baseParams();
                p.thresholdL = p.thresholdR = 6.0;          // GR = 0
                double refG = 0.0;
                {
                    const SteadyResult r1 = measureSteady (rates[i], -30.0, p, 2.0, 1000.0, true);
                    refG = 20.0 * std::log10 (std::max (1.0e-12, r1.harm.f1) / std::sqrt (2.0)) - (-30.0);
                }
                auto gain = [&] (double f)
                {
                    const SteadyResult r = measureSteady (rates[i], -30.0, p, 2.0, f, true);
                    return (20.0 * std::log10 (std::max (1.0e-12, r.harm.f1) / std::sqrt (2.0)) - (-30.0)) - refG;
                };
                g2[i]  = gain (2000.0);
                g10[i] = gain (10000.0);
                g18[i] = gain (18000.0);
                g20[i] = gain (20000.0);
                std::printf ("     %.1f kHz host: 2k %+.3f | 10k %+.3f | 18k %+.3f | 20k %+.3f dB (rel 1 kHz, GR = 0)\n",
                             rates[i] / 1000.0, g2[i], g10[i], g18[i], g20[i]);
            }
            bool hfRange = true, hfMono = true, hfFlat = true;
            double mn = 1.0e9, mx = -1.0e9;
            for (int i = 0; i < 3; ++i)
            {
                if (g20[i] > -0.50 || g20[i] < -0.90) hfRange = false;
                if (! (g10[i] < g2[i] && g18[i] < g10[i] && g20[i] < g18[i])) hfMono = false;
                if (std::abs (g2[i]) > 0.03) hfFlat = false;
                mn = std::min (mn, g20[i]); mx = std::max (mx, g20[i]);
            }
            check (hfRange && hfFlat, "nickel-core HF loss: 2 kHz flat (|dev| <= 0.03 dB), 20 kHz -0.50 .. -0.90 dB",
                   fmt ("48 kHz: 2k %+.3f, 20k %+.3f dB", g2[1], g20[1]));
            check (hfMono && g10[1] <= -0.10 && g10[1] >= -0.30,
                   "nickel-core HF loss: smooth 1st-order roll-off (2k > 10k > 18k > 20k, -0.10 .. -0.30 dB @ 10 kHz)",
                   fmt ("10k %+.3f, 18k %+.3f, 20k %+.3f dB", g10[1], g18[1], g20[1]));
            check (mx - mn <= 0.05,
                   "nickel-core HF loss: sample-rate independent (44.1 / 48 / 96 kHz within 0.05 dB @ 20 kHz)",
                   fmt4 ("44.1k %+.3f, 48k %+.3f, 96k %+.3f dB (spread %.3f dB)", g20[0], g20[1], g20[2], mx - mn));
        }

        // ---- 16b. low-level even-order tube warmth (H2) at GR = 0, 1 kHz STD ----
        {
            struct Pt { double lvl; double lo; double hi; } pts[3] = {
                { -24.0, 0.045, 0.060 }, { -12.0, 0.180, 0.240 }, { -6.0, 0.350, 0.450 } };
            double h[3] = { 0.0, 0.0, 0.0 };
            bool rangeOk = true;
            for (int i = 0; i < 3; ++i)
            {
                Parameters p = baseParams();
                p.thresholdL = p.thresholdR = 6.0;          // GR = 0
                const SteadyResult r = measureSteady (fs, pts[i].lvl, p, 2.0, 1000.0, true);
                h[i] = r.harm.h[2];
                if (h[i] < pts[i].lo || h[i] > pts[i].hi) rangeOk = false;
            }
            check (rangeOk,
                   "GR = 0 tube warmth (STD 5670): H2 0.045-0.06 % @ -24, 0.18-0.24 % @ -12, 0.35-0.45 % @ -6 dBFS (1.6-2.0x)",
                   fmt ("H2 %.3f / %.3f / %.3f %%", h[0], h[1], h[2]));
            check (h[2] / std::max (1.0e-9, h[1]) > 1.8 && h[2] / std::max (1.0e-9, h[1]) < 2.1,
                   "GR = 0 tube warmth: H2 grows linearly with level (H2(-6)/H2(-12) = 2.0x, small-signal curvature)",
                   fmt ("%.2fx", h[2] / std::max (1.0e-9, h[1])));

            // heat guard: 0 dBFS must stay soft (no over-saturation / hard clip), low DC
            Parameters p = baseParams();
            p.thresholdL = p.thresholdR = 6.0;
            const SteadyResult r0 = measureSteady (fs, 0.0, p, 2.0, 1000.0, true);
            const int n = (int) r0.L.size();
            double mean = 0.0;
            for (int i = n - 24000; i < n; ++i) mean += (double) r0.L[(size_t) i];
            mean /= 24000.0;
            check (r0.harm.thd <= 4.5 && r0.peak < 2.2 && r0.harm.h[2] > r0.harm.h[3],
                   "GR = 0 at 0 dBFS: soft Class-A rounding only (THD <= 4.5 %, bounded peak, H2 > H3)",
                   fmt5 ("THD %.2f %%, peak %.3f, H2 %.2f %% / H3 %.2f %%, DC %.1e", r0.harm.thd, r0.peak, r0.harm.h[2], r0.harm.h[3], mean));
            check (std::abs (mean) < 1.0e-4, "GR = 0 at 0 dBFS: output DC offset < 1e-4", fmt ("mean %.2e", mean));
        }

        // ---- 16c. 30 Hz high-level flux boost suppressed, LF iron saturation texture kept ----
        {
            Parameters p = baseParams();
            p.thresholdL = p.thresholdR = 6.0;              // GR = 0
            auto at = [&] (double f, double lvl) { return measureSteady (fs, lvl, p, 2.0, f, true); };
            const SteadyResult g30m12 = at (30.0, -12.0), g30m6 = at (30.0, -6.0), g30z = at (30.0, 0.0);
            const SteadyResult g50m6 = at (50.0, -6.0), g100m6 = at (100.0, -6.0);
            const double gn30m12 = g30m12.outRmsDb + 12.0, gn30m6 = g30m6.outRmsDb + 6.0, gn30z = g30z.outRmsDb;
            const double gn50m6 = g50m6.outRmsDb + 6.0, gn100m6 = g100m6.outRmsDb + 6.0;
            std::printf ("     30 Hz gain: -12 %+.2f, -6 %+.2f, 0 %+.2f dB | 50 Hz -6 %+.2f dB | 100 Hz -6 %+.2f dB\n",
                         gn30m12, gn30m6, gn30z, gn50m6, gn100m6);
            std::printf ("     LF iron saturation: H3 30 Hz %.2f %%, 50 Hz %.2f %%, 100 Hz %.2f %% (at -6 dBFS)\n",
                         g30m6.harm.h[3], g50m6.harm.h[3], g100m6.harm.h[3]);
            check (gn30m6 <= 0.5 && gn30m6 >= -1.0,
                   "30 Hz -6 dBFS: flux boost suppressed - gain rise <= +0.5 dB (flat / natural roll-off)",
                   fmt ("%+.2f dB", gn30m6));
            check (gn30m12 <= 0.5 && gn30m12 >= -1.0 && gn30z <= 1.5,
                   "30 Hz: no flux inflation at -12 dBFS or 0 dBFS either (natural LF response)",
                   fmt ("-12 dBFS %+.2f dB, 0 dBFS %+.2f dB", gn30m12, gn30z));
            check (gn50m6 <= 0.5 && gn50m6 >= -0.6 && std::abs (gn100m6) <= 0.30,
                   "50 Hz / 100 Hz stay flat at -6 dBFS (within +0.5 / -0.6 and +-0.30 dB, tolerance included)",
                   fmt ("50 Hz %+.2f dB, 100 Hz %+.2f dB", gn50m6, gn100m6));
            check (g30m6.harm.h[3] >= 2.5 && g50m6.harm.h[3] >= 4.0 && g100m6.harm.h[3] >= 2.5,
                   "LF iron saturation texture retained: H3 >= 2.5 % (30 Hz) / 4.0 % (50 Hz) / 2.5 % (100 Hz) at -6 dBFS",
                   fmt ("H3 %.2f / %.2f / %.2f %%", g30m6.harm.h[3], g50m6.harm.h[3], g100m6.harm.h[3]));
        }
    }

}

int main()
{
    std::printf ("=============================================================\n");
    std::printf ("  Javry Vari-Mu - DSP verification (64-bit double)\n");
    std::printf ("=============================================================\n");

    testHalfBandDesign();
    testRatesAndLatency();
    testBypass();
    testStaticCurves();
    testTimes();
    testHpSidechain();
    testLinkAndMs();
    testMix();
    testHarmonics();
    testAliasing();
    testMeters();
    testDcAndSafety();
    testGrZeroTexture();

    std::printf ("\n=============================================================\n");
    std::printf ("  %d / %d checks passed, %d failed\n", gChecks - gFailures, gChecks, gFailures);
    for (const auto& n : gFailedNames)
        std::printf ("    FAILED: %s\n", n.c_str());
    std::printf ("=============================================================\n");
    return gFailures == 0 ? 0 : 1;
}
