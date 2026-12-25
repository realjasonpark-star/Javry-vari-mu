//==============================================================================
//  Javry Vari-Mu - numeric DSP verification (pure C++, no JUCE)
//
//    Build (Zig Clang / any C++20 compiler):
//      zig c++ -std=c++20 -O2 -Wall -Wextra -I Source tests/dsp_test.cpp -o JavryVariMuDspTest
//    Run:
//      ./JavryVariMuDspTest
//
//  Checks
//    1. Half-band FIR design (257 taps, Kaiser beta 10.5): symmetry, DC gain,
//       passband ripple <= 0.01 dB to 0.227 cyc, stopband <= -100 dB from
//       0.273 cyc, -6.02 dB at 0.25 cyc.
//    2. Oversampling / latency at 44.1k..384k: factor 8/4/2/1, internal rate
//       ~352.8-384 kHz, reported latency == impulse peak position (224/192/128/0).
//    3. Hard-wire BYPASS: bit-exact delayed dry, zero analog tolerance,
//       NaN/Inf input never leaks through.
//    4. Static gain-reduction curves: COMPRESS (~1.5:1 soft knee, variable
//       ratio rising with level) vs LIMIT (4:1 -> ~9:1 STD / 20:1 T-BAR,
//       sharp knee); LIMIT clearly stronger than COMPRESS.
//    5. STD (5670) vs T-BAR (6BA6x4): identical while GR <= 6 dB; clearly
//       different above 6 dB GR (GR curve, differential ratio, harmonics).
//    6. ATTACK 25 / 40 / 70 ms (closed-loop time constant) and RECOVERY
//       0.2 / 0.4 / 0.6 / 4 / 8 s (GR decay time).
//    7. HP SC 100 Hz (-3 dB) side-chain filter: bass GR reduction, no change at 1 kHz.
//    8. LINK stereo (shared GR) vs L-R independent (unlinked).
//    9. M-S encode/decode completeness; M-S Mid/Side routing.
//   10. DRY/WET 0 % / 50 % / 100 %.
//   11. Harmonic structure: H2 > H3 > H4 > H5 > H6 taper, 7th+ suppressed,
//       2nd/3rd dominant, THD rises with gain reduction.
//   12. 8x linear-phase oversampling aliasing suppression (<= -100 dBc).
//   13. ISO 226 equal-loudness weighting filter accuracy + AUTO GAIN servo.
//   14. DC blocker (2.5 Hz) and DC offset of the asymmetric harmonics.
//   15. Stereo analog tolerance (+-0.03 dB), NaN/Inf/denormal safety, hot input,
//       extreme settings (GR capped at 40 dB).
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
        p.limit = false; p.midSide = false; p.hpSidechain = false; p.link = true;
        p.bypass = false; p.tbar = false; p.autoGain = false;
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
    double measureAttackTauMs (double fs, double attackMs, bool limit, bool tbar)
    {
        JavryVariMuDsp dsp;
        dsp.prepare (fs);
        Parameters p = baseParams();
        p.attackL = p.attackR = attackMs;
        p.limit = limit; p.tbar = tbar;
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
                                            bool limit, bool tbar, bool os, double secs = 1.6)
    {
        JavryVariMuDsp dsp;
        dsp.prepare (fs, os);
        Parameters p = baseParams();
        p.thresholdL = p.thresholdR = thrDb;
        p.limit = limit; p.tbar = tbar;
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
        p.dualInputDb = 12.0; p.outputL = p.outputR = 9.0; p.limit = true; p.tbar = true;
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

    Curve measureCurve (double fs, bool limit, bool tbar)
    {
        Curve c;
        for (int i = 0; i < 8; ++i)
        {
            Parameters p = baseParams();
            p.limit = limit; p.tbar = tbar; p.link = true;
            const SteadyResult r = measureSteady (fs, -20.0 + kXOver[i], p, 1.6);
            c.gr[i] = r.grSmoothed;      // dB (from the GR state)
            c.outDb[i] = r.outRmsDb;
            c.det[i] = r.detDb;
        }
        return c;
    }

    void testStaticCurves()
    {
        std::printf ("\n=== 4. Static gain-reduction curves (threshold -20 dBFS, 1 kHz) ===\n");
        const double fs = 48000.0;

        const Curve cs = measureCurve (fs, false, false);
        const Curve ct = measureCurve (fs, false, true);
        const Curve ls = measureCurve (fs, true,  false);
        const Curve lt = measureCurve (fs, true,  true);

        auto printCurve = [&] (const char* name, const Curve& c)
        {
            std::printf ("     %-14s", name);
            for (int i = 0; i < 8; ++i)
                std::printf (" %5.1f:%5.2f", kXOver[i], c.gr[i]);
            std::printf ("\n");
        };
        printCurve ("COMPRESS STD", cs);
        printCurve ("COMPRESS T-BAR", ct);
        printCurve ("LIMIT STD", ls);
        printCurve ("LIMIT T-BAR", lt);

        // ---- COMPRESS: soft knee, ~1.5:1, variable ratio rising with level ---------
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

        // ---- LIMIT: sharp knee, 4:1..~9:1 (STD) / 4:1..20:1 (T-BAR) ---------------
        const double limKneeRatioS = 4.0 / ((10.0 - ls.gr[2]) - (6.0 - ls.gr[1]));       // 6 -> 10 dB over
        const double limDeepRatioS = 16.0 / ((40.0 - ls.gr[7]) - (24.0 - ls.gr[5]));     // 24 -> 40 dB over
        const double limKneeRatioT = 4.0 / ((10.0 - lt.gr[2]) - (6.0 - lt.gr[1]));
        const double limDeepRatioT = 16.0 / ((40.0 - lt.gr[7]) - (24.0 - lt.gr[5]));
        const double limMidRatioT  = 12.0 / ((30.0 - lt.gr[6]) - (18.0 - lt.gr[4]));   // 18 -> 30 dB over
        std::printf ("     LIMIT STD  secant ratio: knee %.2f:1, deep %.2f:1\n", limKneeRatioS, limDeepRatioS);
        std::printf ("     LIMIT T-BAR secant ratio: knee %.2f:1, 18-30 dB over %.2f:1, deep(24-40) %.2f:1\n",
                     limKneeRatioT, limMidRatioT, limDeepRatioT);

        check (ls.gr[1] > 3.5 && ls.gr[1] < 5.0,
               "LIMIT: sharp knee (GR ~4.2 dB at +6 dB over threshold, vs 0.8 dB COMPRESS)",
               fmt ("GR(6)=%.2f dB", ls.gr[1]));
        check (limKneeRatioS >= 6.0 && limKneeRatioS <= 12.0,
               "LIMIT STD: steep ratio at the knee (4:1 .. 20:1 family)", fmt ("%.2f:1", limKneeRatioS));
        check (limMidRatioT >= 15.0 && limMidRatioT <= 22.0 && limDeepRatioT >= 18.0 && limDeepRatioT <= 30.0,
               "LIMIT T-BAR: ratio climbs to ~19:1 (18-30 dB over) and beyond (27:1 at 24-40 dB over)",
               fmt ("18-30 dB: %.2f:1, 24-40 dB: %.2f:1", limMidRatioT, limDeepRatioT));
        check (limDeepRatioS >= 6.5 && limDeepRatioS <= 12.0,
               "LIMIT STD: deep ratio ~8-10:1 (standard 5670 pair)", fmt ("%.2f:1", limDeepRatioS));
        check (ls.gr[4] >= 13.0 && ls.gr[4] <= 17.0 && ls.gr[7] >= 30.0 && ls.gr[7] <= 37.0,
               "LIMIT STD: GR 14.9 dB @ +18 dB, 34.1 dB @ +40 dB over threshold",
               fmt ("GR(18)=%.2f, GR(40)=%.2f dB", ls.gr[4], ls.gr[7]));

        // ---- LIMIT vs COMPRESS ------------------------------------------------------
        bool limitStronger = true;
        for (int i = 2; i < 8; ++i)
            if (ls.gr[i] < 1.8 * cs.gr[i]) limitStronger = false;
        check (limitStronger, "LIMIT GR >= 1.8x COMPRESS GR at every level above +10 dB over threshold",
               fmt ("e.g. +18 dB: %.2f vs %.2f dB", ls.gr[4], cs.gr[4]));
        check (ls.outDb[7] < -10.0 && cs.outDb[7] > 2.0,
               "LIMIT holds the output near threshold (+40 dB in -> -14.1 dBFS out) while COMPRESS rides up",
               fmt ("LIMIT out %.2f dBFS, COMPRESS out %.2f dBFS", ls.outDb[7], cs.outDb[7]));

        // ---- STD vs T-BAR: identical while GR <= 6 dB, diverging above ---------------
        double maxDiffLow = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            if (cs.gr[i] <= 6.0) maxDiffLow = std::max (maxDiffLow, std::abs (ct.gr[i] - cs.gr[i]));
            if (ls.gr[i] <= 6.0) maxDiffLow = std::max (maxDiffLow, std::abs (lt.gr[i] - ls.gr[i]));
        }
        check (maxDiffLow <= 0.15, "STD vs T-BAR: near-identical while GR <= 6 dB (|diff| <= 0.15 dB)",
               fmt ("max |diff| = %.3f dB", maxDiffLow));

        const double dComp = ct.gr[7] - cs.gr[7];
        const double dLim  = lt.gr[7] - ls.gr[7];
        const double dLim30 = lt.gr[6] - ls.gr[6];
        check (dComp >= 1.5, "STD vs T-BAR (COMPRESS, +40 dB over): T-BAR presses clearly deeper",
               fmt ("STD %.2f -> T-BAR %.2f dB (+%.2f dB)", cs.gr[7], ct.gr[7], dComp));
        check (dLim >= 1.5 && dLim30 >= 0.8, "STD vs T-BAR (LIMIT, deep): T-BAR presses clearly deeper",
               fmt5 ("+40 dB over: STD %.2f vs T-BAR %.2f (+%.2f dB); +30 dB: +%.2f dB; %.0f", 
                     ls.gr[7], lt.gr[7], dLim, dLim30, 0.0));

        // ---- harmonic character difference STD vs T-BAR at the same drive -------------
        {
            Parameters p = baseParams(); p.limit = true; p.tbar = false;
            const SteadyResult a = measureSteady (fs, -6.0, p, 2.0, 1000.0, true);
            p.tbar = true;
            const SteadyResult b = measureSteady (fs, -6.0, p, 2.0, 1000.0, true);
            const double ratioA = a.harm.h[3] / std::max (1.0e-9, a.harm.h[2]);
            const double ratioB = b.harm.h[3] / std::max (1.0e-9, b.harm.h[2]);
            std::printf ("     LIMIT -6 dBFS: STD THD %.3f %% (H2 %.3f, H3 %.3f, H3/H2 %.3f) | T-BAR THD %.3f %% "
                         "(H2 %.3f, H3 %.3f, H3/H2 %.3f)\n",
                         a.harm.thd, a.harm.h[2], a.harm.h[3], ratioA, b.harm.thd, b.harm.h[2], b.harm.h[3], ratioB);
            check (b.harm.thd >= 1.20 * a.harm.thd && ratioB > ratioA,
                   "STD vs T-BAR: deeper harmonic character (6BA6 pentode array: more odd bite, higher THD)",
                   fmt4 ("STD THD %.3f %%, H3/H2 %.3f -> T-BAR THD %.3f %%, H3/H2 %.3f",
                         a.harm.thd, ratioA, b.harm.thd, ratioB));
        }
    }

    //==========================================================================
    void testTimes()
    {
        std::printf ("\n=== 6. ATTACK (25 .. 70 ms) and RECOVERY (0.2 / 0.4 / 0.6 / 4 / 8 s) ===\n");
        const double fs = 48000.0;

        const double a25 = measureAttackTauMs (fs, 25.0, false, false);
        const double a40 = measureAttackTauMs (fs, 40.0, false, false);
        const double a70 = measureAttackTauMs (fs, 70.0, false, false);
        std::printf ("     COMPRESS attack knobs 25 / 40 / 70 ms -> measured closed-loop tau %.1f / %.1f / %.1f ms\n",
                     a25, a40, a70);
        check (a25 > 19.0 && a25 < 33.0, "ATTACK 25 ms: closed-loop time constant ~25 ms", fmt ("%.1f ms", a25));
        check (a40 > 33.0 && a40 < 50.0, "ATTACK 40 ms: closed-loop time constant ~40 ms", fmt ("%.1f ms", a40));
        check (a70 > 58.0 && a70 < 86.0, "ATTACK 70 ms: closed-loop time constant ~70 ms", fmt ("%.1f ms", a70));
        check (a70 / std::max (1.0, a25) > 2.4 && a70 / std::max (1.0, a25) < 3.3,
               "ATTACK slow/fast range (70 ms / 25 ms) = 2.8x", fmt ("%.2fx", a70 / std::max (1.0, a25)));

        // LIMIT mode keeps the slow tube attack (loop-gain compensated)
        const double l25 = measureAttackTauMs (fs, 25.0, true, false);
        const double l70 = measureAttackTauMs (fs, 70.0, true, false);
        std::printf ("     LIMIT attack knobs 25 / 70 ms -> measured %.1f / %.1f ms\n", l25, l70);
        check (l25 > 14.0 && l25 < 34.0 && l70 > 44.0 && l70 < 92.0 && l70 / std::max (1.0, l25) > 2.3,
               "ATTACK stays slow in LIMIT mode too (25 / 70 ms knobs -> ~16 / 60 ms, steep-curve overshoot speeds the tail)",
               fmt ("%.1f / %.1f ms", l25, l70));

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
        std::printf ("\n=== 8/9. LINK stereo vs L-R independent, M-S encode/decode ===\n");
        const double fs = 48000.0;

        // ---- LINK on: loud L only -> both channels receive the same GR ---------------
        auto runLR = [&] (JavryVariMuDsp& dsp, bool linkOn, double thrL, double thrR, double ampL, double ampR,
                          StereoSignal& out, double secs, bool midSide = false, double mix = 1.0)
        {
            dsp.prepare (fs);
            Parameters p = baseParams();
            p.link = linkOn; p.thresholdL = thrL; p.thresholdR = thrR;
            p.midSide = midSide; p.mix = mix;
            dsp.setParameters (p);
            const int n = (int) (fs * secs);
            out.L.resize ((size_t) n); out.R.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / fs;
                out.L[(size_t) i] = (float) (ampL * std::sin (2.0 * kPi * 1000.0 * t));
                out.R[(size_t) i] = (float) (ampR * std::sin (2.0 * kPi * 1000.0 * t));
            }
            runDsp (dsp, out);
        };

        const double ampLoud = std::pow (10.0, (-6.0) / 20.0) * std::sqrt (2.0);     // -6 dBFS RMS
        const double ampQuiet = std::pow (10.0, (-40.0) / 20.0) * std::sqrt (2.0);   // -40 dBFS RMS

        StereoSignal linkOut, dualOut;
        {
            JavryVariMuDsp d1;
            runLR (d1, true, -20.0, -20.0, ampLoud, ampQuiet, linkOut, 1.6);
            const int n = (int) linkOut.L.size();
            const double grL = -6.0 - rmsDb (linkOut.L, n - 14400, n);
            const double grR = -40.0 - rmsDb (linkOut.R, n - 14400, n);
            std::printf ("     LINK ON : L GR %.2f dB, R GR %.2f dB (R is -40 dBFS, below threshold)\n", grL, grR);
            check (grL > 2.5 && grR > 2.5 && std::abs (grL - grR) < 0.15,
                   "LINK on: both channels receive the identical gain reduction",
                   fmt ("L %.2f dB, R %.2f dB", grL, grR));
        }
        {
            JavryVariMuDsp d2;
            runLR (d2, false, -20.0, -20.0, ampLoud, ampQuiet, dualOut, 1.6);
            const int n = (int) dualOut.L.size();
            const double grL = -6.0 - rmsDb (dualOut.L, n - 14400, n);
            const double grR = -40.0 - rmsDb (dualOut.R, n - 14400, n);
            std::printf ("     LINK OFF: L GR %.2f dB, R GR %.2f dB\n", grL, grR);
            check (grL > 2.5 && std::abs (grR) < 0.15,
                   "LINK off (L-R): channels independent - quiet R is not compressed",
                   fmt ("L %.2f dB, R %.2f dB", grL, grR));
        }

        // ---- M-S: encode -> process -> decode completeness -----------------------------
        {
            StereoSignal ms, lr;
            JavryVariMuDsp da, db;
            runLR (da, true, -20.0, -20.0, ampLoud, ampLoud * 0.5, ms, 1.2, true, 0.0);       // mix = DRY
            runLR (db, true, -20.0, -20.0, ampLoud, ampLoud * 0.5, lr, 1.2, false, 0.0);
            bool complete = true;
            for (size_t i = 0; i < ms.L.size(); ++i)
            {
                if (std::abs (ms.L[i] - lr.L[i]) > 1.0e-7f || std::abs (ms.R[i] - lr.R[i]) > 1.0e-7f)
                    complete = false;
            }
            check (complete, "M-S: encode -> decode round trip is exact (DRY pass equals L-R dry pass)");

            // also compare against the undelayed input (delayed by the latency)
            bool matchesInput = true;
            const int lat = 224;
            for (int i = lat + 100; i < 20000; ++i)
            {
                const double t = (double) (i - lat) / fs;
                const float wantL = (float) (ampLoud * std::sin (2.0 * kPi * 1000.0 * t));
                const float wantR = (float) (ampLoud * 0.5 * std::sin (2.0 * kPi * 1000.0 * t));
                if (std::abs (ms.L[(size_t) i] - wantL) > 1.0e-6f || std::abs (ms.R[(size_t) i] - wantR) > 1.0e-6f)
                    matchesInput = false;
            }
            check (matchesInput, "M-S: decoded DRY equals the original L / R (L=M+S, R=M-S)");
        }

        // ---- pure Mid signal (L == R, S = 0): M-S mode == L-R mode ----------------------
        {
            StereoSignal ms, lr;
            JavryVariMuDsp da, db;
            runLR (da, true, -20.0, -20.0, ampLoud, ampLoud, ms, 1.6, true, 1.0);
            runLR (db, true, -20.0, -20.0, ampLoud, ampLoud, lr, 1.6, false, 1.0);
            double pwMs = 0.0, pwLr = 0.0;
            for (size_t i = 0; i < ms.L.size(); ++i)
            {
                pwMs += (double) ms.L[i] * (double) ms.L[i];
                pwLr += (double) lr.L[i] * (double) lr.L[i];
            }
            const double devDb = 10.0 * std::log10 (pwMs / std::max (1.0e-30, pwLr));
            check (std::abs (devDb) < 0.01,
                   "M-S with a pure Mid signal (L==R): L equals the L-R processing result (Mid uses the L channel)",
                   fmt ("%.4f dB", devDb));
        }

        // ---- M-S routing: LINK off, Mid threshold -35 (compress), Side threshold +6 (open) --------
        {
            auto runStereo = [&] (bool midSide, double ampL, double ampR, StereoSignal& out, JavryVariMuDsp& dsp)
            {
                dsp.prepare (fs);
                Parameters p = baseParams();
                p.link = false; p.midSide = midSide;
                p.thresholdL = -35.0; p.thresholdR = 6.0;
                dsp.setParameters (p);
                const int n = (int) (fs * 1.6);
                out.L.resize ((size_t) n); out.R.resize ((size_t) n);
                for (int i = 0; i < n; ++i)
                {
                    const double v = std::sin (2.0 * kPi * 1000.0 * (double) i / fs);
                    out.L[(size_t) i] = (float) (ampL * v);
                    out.R[(size_t) i] = (float) (ampR * v);
                }
                runDsp (dsp, out);
            };
            const double inDb = -6.0;
            StereoSignal midMS, sideMS, sideLR;
            JavryVariMuDsp dMid, dSide, dSideLR;
            runStereo (true,  ampLoud,  ampLoud, midMS, dMid);     // pure Mid  (L == R)
            runStereo (true,  ampLoud, -ampLoud, sideMS, dSide);   // pure Side (R == -L)
            runStereo (false, ampLoud, -ampLoud, sideLR, dSideLR); // L-R mode, same material

            const int n = (int) midMS.L.size();
            const double outMidDb = rmsDb (midMS.L, n - 14400, n);
            const double grMid = inDb - outMidDb + 0.03;            // Mid channel carries the +0.03 dB tolerance
            const double outSideDb = rmsDb (sideMS.L, n - 14400, n);
            const double outSideRDb = rmsDb (sideMS.R, n - 14400, n);
            const double outLRL = rmsDb (sideLR.L, n - 14400, n);
            const double outLRR = rmsDb (sideLR.R, n - 14400, n);
            std::printf ("     M-S LINK off (thr L=-35, R=+6): pure Mid -> GR %.2f dB | pure Side -> %.2f dBFS (R %.2f dBFS)\n",
                         grMid, outSideDb, outSideRDb);
            std::printf ("     L-R same settings on the Side material: L %.2f dBFS (thr -35), R %.2f dBFS (thr +6)\n",
                         outLRL, outLRR);
            check (grMid > 8.0 && std::abs (rmsDb (midMS.L, n - 14400, n) - rmsDb (midMS.R, n - 14400, n)) < 0.05,
                   "M-S + LINK off: pure Mid is compressed (uses the L controls, threshold -35), L == R",
                   fmt ("Mid GR %.2f dB", grMid));
            check (std::abs (outSideDb - inDb) < 0.1 && std::abs (outSideRDb - inDb) < 0.1,
                   "M-S + LINK off: pure Side passes untouched (uses the R controls, threshold +6)",
                   fmt ("Side out %.2f dBFS vs in %.2f dBFS", outSideDb, inDb));
            check (outLRL < inDb - 8.0 && std::abs (outLRR - inDb) < 0.15,
                   "L-R mode, same material: L channel (thr -35) is compressed instead -> M-S matrix routes L->Mid, R->Side",
                   fmt ("L out %.2f dBFS, R out %.2f dBFS", outLRL, outLRR));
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
        std::printf ("\n=== 11. Harmonic structure (2nd/3rd dominant, monotonic taper to 6th) ===\n");
        const double fs = 48000.0;

        struct Pt { double lvlDb; bool limit; bool tbar; const char* name; };
        const Pt pts[] = {
            {  -2.0, false, false, "COMPRESS STD   -2 dBFS" },
            {   2.0, false, false, "COMPRESS STD   +2 dBFS" },
            {  -2.0, false, true,  "COMPRESS T-BAR  -2 dBFS" },
            {  -6.0, true,  false, "LIMIT STD      -6 dBFS" },
            {  -2.0, true,  false, "LIMIT STD      -2 dBFS" },
            {  -6.0, true,  true,  "LIMIT T-BAR    -6 dBFS" },
            {  -2.0, true,  true,  "LIMIT T-BAR    -2 dBFS" }
        };


        for (const auto& pt : pts)
        {
            Parameters p = baseParams();
            p.limit = pt.limit; p.tbar = pt.tbar;
            const SteadyResult r = measureSteady (fs, pt.lvlDb, p, 2.2, 1000.0, true);
            const Harmonics& h = r.harm;
            const auto dbc = [&] (int k) { return 20.0 * std::log10 (std::max (1.0e-12, h.h[k] / 100.0)); };
            std::printf ("     %-26s GR %5.2f dB | THD %6.3f %% | H2 %6.3f H3 %6.3f H4 %6.3f H5 %6.3f H6 %6.3f | H7 %6.3f H8 %6.3f H9 %6.3f\n",
                         pt.name, r.grSmoothed, h.thd, h.h[2], h.h[3], h.h[4], h.h[5], h.h[6], h.h[7], h.h[8], h.h[9]);

            const bool taper = h.h[2] > h.h[3] && h.h[3] > h.h[4] && h.h[4] > h.h[5] && h.h[5] > h.h[6];
            const double dom23 = (h.h[2] * h.h[2] + h.h[3] * h.h[3]) / std::max (1.0e-12, h.thd * h.thd);
            const bool h6ok = h.h[6] >= 0.015 && h.h[7] < h.h[6] && h.h[8] < h.h[6] && h.h[9] < h.h[6];
            check (taper && dom23 > 0.80 && h6ok,
                   std::string (pt.name) + ": 6-harmonic taper H2>H3>H4>H5>H6, 2nd/3rd dominant, 7th+ suppressed",
                   fmt5 ("H2 %.3f > H3 %.3f > H4 %.3f > H5 %.3f > H6 %.3f (H7 < H6)", h.h[2], h.h[3], h.h[4], h.h[5], h.h[6]));
            (void) dbc;

        }

        // THD grows monotonically with drive for each of the four tube/mode families
        struct Fam { bool limit; bool tbar; const char* name; };
        const Fam fams[4] = { { false, false, "COMPRESS STD" }, { false, true, "COMPRESS T-BAR" },
                              { true, false, "LIMIT STD" }, { true, true, "LIMIT T-BAR" } };
        for (const auto& f : fams)
        {
            double prev = -1.0; bool mono = true; double first = 0.0, last = 0.0;
            for (double lvl : { -14.0, -10.0, -6.0, -2.0, 2.0 })
            {
                Parameters p = baseParams();
                p.limit = f.limit; p.tbar = f.tbar;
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

        struct Setting { double thr; bool limit; bool tbar; const char* name; };
        const Setting settings[] = {
            { -30.0, true,  true,  "LIMIT  T-BAR deep GR" },
            { -24.0, true,  false, "LIMIT  STD   mid GR"  },
            { -30.0, false, false, "COMPRESS STD mid GR"  },
            { -24.0, false, true,  "COMPRESS T-BAR mid GR" }
        };

        for (const auto& c : cases)
        {
            for (const auto& st : settings)
            {
                const auto os   = measureAlias (c.fs, 15000.0, c.aliasFreq, st.thr, st.limit, st.tbar, true);
                const auto noOs = measureAlias (c.fs, 15000.0, c.aliasFreq, st.thr, st.limit, st.tbar, false);
                const double supp = noOs.first - os.first;
                std::printf ("     %.1f kHz %-20s: %6.1f dBc with 8x OS vs %6.1f dBc without -> suppression %5.1f dB\n",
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
    void testIsoAndAutoGain()
    {
        std::printf ("\n=== 13. ISO 226 equal-loudness weighting + AUTO GAIN servo ===\n");
        const double fTab[] = { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500,
                                630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000 };
        const double wTab[] = { -44.2, -39.2, -34.4, -29.8, -25.8, -22.1, -18.6, -15.6, -12.8, -10.1, -7.9, -5.9,
                                -4.1, -2.6, -1.4, -0.5, 0.2, 0.0, -2.3, -3.5, -0.3, 2.4, 3.3, 2.1, -1.2, -6.6, -11.5, -12.4 };
        const int nTab = (int) (sizeof (fTab) / sizeof (fTab[0]));

        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            Iso226Weighting w; w.setup (fs);
            double sumSq = 0.0, maxAbs = 0.0, worstF = 0.0;
            for (int i = 0; i < nTab; ++i)
            {
                const double err = w.magnitudeDb (fTab[i]) - wTab[i];
                sumSq += err * err;
                if (std::abs (err) > std::abs (maxAbs)) { maxAbs = err; worstF = fTab[i]; }
            }
            const double rms = std::sqrt (sumSq / (double) nTab);
            check (std::abs (w.magnitudeDb (1000.0)) < 0.005, fmt ("%.0f Hz host: ISO weighting 1 kHz reference = 0.00 dB", fs / 1000.0),
                   fmt ("%.4f dB", w.magnitudeDb (1000.0)));
            check (rms <= 0.8 && std::abs (maxAbs) <= 2.2,
                   fmt ("%.0f Hz host: ISO 226 average curve matched (29 bands, 20 Hz - 10 kHz)", fs / 1000.0),
                   fmt ("rms %.2f dB, max %.2f dB @ %.0f Hz", rms, maxAbs, worstF));
        }

        // ---- AUTO GAIN servo: ISO-226 weighted loudness restored -------------------------
        const double fs = 48000.0;
        for (double freq : { 100.0, 1000.0, 4000.0 })
        {
            Parameters p = baseParams();
            p.autoGain = true;
            p.thresholdL = p.thresholdR = -20.0;

            JavryVariMuDsp dsp; dsp.prepare (fs);
            dsp.setParameters (p);
            const double lvlDb = -6.0;
            const double amp = std::pow (10.0, lvlDb / 20.0) * std::sqrt (2.0);
            StereoSignal s = makeTone (fs, freq, amp, 9.0);
            runDsp (dsp, s);
            const int n = (int) s.L.size();
            const double outDb = rmsDb (s.L, n - 48000, n);
            std::printf ("     AUTO GAIN %5.0f Hz: input %.2f dBFS -> output %.2f dBFS (servo %+.2f dB)\n",
                         freq, lvlDb, outDb, dsp.getServoGainDb());
            check (std::abs (outDb - lvlDb) <= 0.5,
                   fmt ("AUTO GAIN %.0f Hz: ISO-226 weighted loudness restored to the input level (+-0.5 dB)", freq),
                   fmt ("%+.2f dB", outDb - lvlDb));
        }

        // auto gain off: output is lower by the gain reduction
        {
            Parameters p = baseParams();
            p.autoGain = false;
            const SteadyResult r = measureSteady (fs, -6.0, p, 1.6);
            check (std::abs (r.grDb - 3.76) < 0.3, "AUTO GAIN off: classic compressor behaviour (output lower by GR)",
                   fmt ("GR %.2f dB", r.grDb));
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

        // stereo tolerance +0.03 / -0.03 dB (below threshold -> no GR)
        {
            Parameters p = baseParams();
            p.thresholdL = p.thresholdR = 6.0;      // no compression at -20 dBFS
            const SteadyResult r = measureSteady (fs, -20.0, p, 2.0);
            const int n = (int) r.L.size();
            JavryVariMuDsp dsp; dsp.prepare (fs); dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, std::pow (10.0, -20.0 / 20.0) * std::sqrt (2.0), 2.0);
            runDsp (dsp, t);
            const int len = (int) std::llround (0.5 * fs);
            const int i0 = n - len - (int) (0.05 * fs);
            const double aL = dftAmplitude (t.L, i0, len, 1000.0, fs);
            const double aR = dftAmplitude (t.R, i0, len, 1000.0, fs);
            const double diff = linToDb (aL / std::max (1e-12, aR));
            check (std::abs (diff - 0.06) <= 0.015, "L/R analog gain tolerance: L - R = +0.06 dB (+0.03 / -0.03)",
                   fmt ("%.4f dB", diff));
        }

        // NaN / Inf / denormal inputs
        {
            JavryVariMuDsp dsp; dsp.prepare (fs);
            Parameters p = baseParams();
            p.limit = true; p.tbar = true; p.dualInputDb = 12.0;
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
            p.limit = true; p.tbar = true; p.dualInputDb = 12.0;
            p.thresholdL = p.thresholdR = -40.0; p.recoveryL = p.recoveryR = 3;
            dsp.setParameters (p);
            StereoSignal t = makeTone (fs, 1000.0, 2.5, 2.0);       // +8 dBFS hot float input
            runDsp (dsp, t);
            const double pk = peakAbs (t.L);
            const double gr = dsp.getGainReductionSmoothedDb (0);
            check (allFinite (t.L) && allFinite (t.R) && pk < 10.0,
                   "+8 dBFS hot input, LIMIT T-BAR, +12 dB drive, no NaN and bounded", fmt ("peak %.3f", pk));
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
    testIsoAndAutoGain();
    testDcAndSafety();
    testGrZeroTexture();

    std::printf ("\n=============================================================\n");
    std::printf ("  %d / %d checks passed, %d failed\n", gChecks - gFailures, gChecks, gFailures);
    for (const auto& n : gFailedNames)
        std::printf ("    FAILED: %s\n", n.c_str());
    std::printf ("=============================================================\n");
    return gFailures == 0 ? 0 : 1;
}
