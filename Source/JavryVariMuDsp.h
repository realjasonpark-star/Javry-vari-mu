#pragma once

//==============================================================================
//  Javry Vari-Mu  -  core DSP  (juce-free, 64-bit double precision)   v1.1.0
//
//  Dedicated M-S mastering variable-bias (vari-mu) tube compressor in the
//  spirit of the classic 6386 / 5670 / 6BA6 remote-cut-off tube units.
//
//  v1.1.0 signal architecture (fixed, no mode switches):
//      input L/R -> M-S encode:  Mid  = (L + R) / 2   -> Left processing path
//                                Side = (L - R) / 2   -> Right processing path
//      -> independent (LINK off) or stereo-linked (LINK on) compression
//      -> M-S decode:  L = Mid + Side,  R = Mid - Side
//      -> output L/R.
//    * A pure Mid signal (L == R) travels only through the Left / Mid path.
//    * A pure Side signal (L == -R) travels only through the Right / Side path.
//    * Front-panel VU meters are dedicated gain-reduction meters:
//        left meter  = Mid GR (dB),  right meter = Side GR (dB)
//      (pure GR: 0.000 dB with no signal / below threshold / BYPASS).
//    * COMPRESS only (soft-knee 8 dB, ~1.5:1 then variable rising ratio;
//      T-BAR / STD tube families unchanged); LIMIT mode and AUTO GAIN removed.
//
//  Core chain (unchanged from the verified v1.0 DSP, all 64-bit double):
//   1. 8x oversampling with linear-phase half-band FIR stages (Kaiser
//      beta = 10.5, 257 taps, stop-band <= -107.5 dB from 0.273 cyc/sample,
//      pass-band ripple 0.00003 dB to 0.227 cyc/sample).
//        host 44.1 / 48 kHz    -> 8x  (352.8 / 384 kHz internal)
//        host 88.2 / 96 kHz    -> 4x  (352.8 / 384 kHz internal)
//        host 176.4 / 192 kHz  -> 2x  (352.8 / 384 kHz internal)
//        host 352.8 / 384 kHz  -> 1x
//   2. Full balanced Class-A tube chain at the internal rate, per M/S channel:
//        (a) input nickel stacked-core transformer: DC-killed (8 Hz HP) leaky
//            flux integrator (4 Hz core knee) with flux saturation
//            phi^3 / (1 + (phi/phi_s)^2) and hysteresis-loss term phi*|phi|
//            (partial self-consistency 0.25: no LF flux boost, flat-to-natural
//            roll-off, harmonics kept); plus a gentle first-order nickel-core
//            HF loss shelf (-0.34 dB @ 20 kHz per transformer, -0.68 dB in+out);
//        (b) variable-bias (vari-mu) gain cell: a remote-cut-off soft-plus
//            transfer  y = 2*(F(b) - F(b - k*x))/k,  F = softplus.
//            The grid bias b is driven by the feedback side-chain detector:
//                sigma(b) = 1 / (1 + e^-b)      transconductance (mu)
//                2*sigma(b) = 10^(-GR/20)       -> GR dB = -20 log10(2 sigma)
//            At GR = 0 the grid-swing curvature k = kTubeKClassA (0.045) keeps
//            the always-on Class-A even-order warmth: H2 0.05 % @ -24 dBFS,
//            0.20 % @ -12 dBFS, 0.40 % @ -6 dBFS (1 kHz, STD);
//        (c) Javry Class-A glue shaper: asymmetric C^3-continuous smooth-knee
//            6-harmonic soft saturator, H2 > H3 > H4 > H5 > H6, 7th+ suppressed;
//            STD (5670 pair) / T-BAR (6BA6 x 4) families diverge above 6 dB GR;
//        (d) output nickel stacked-core transformer (lighter);
//        (e) 2.5 Hz TPT DC blocker.
//   3. Feedback side-chain detector (per M/S channel):
//        12AL5 full-wave soft rectifier (contact potential 0.01 + thermal knee),
//        fast RMS power (tau 2 ms) -> smoothed level power (tau 6 ms) -> dB,
//        calibrated so a sine reads 20*log10(A/sqrt(2)) dBFS.
//        optional 100 Hz 2nd-order Butterworth HP SC (-3.01 dB at 100 Hz,
//        -12.3 dB at 50 Hz).
//   4. Static control law (feedback: the detector sees the gain-reduced signal):
//        u = level dB above threshold
//        COMPRESS : slope(u) = smoothstep(u/8) * (0.5 + 0.012 u)
//                   -> soft knee, 1.54:1 at the knee, 1.66:1 deep
//                      (GR 2.2 dB @ +10 dB, 5.3 dB @ +18 dB, 10.1 dB @ +30 dB)
//        tube shaping T(d) (identical for d <= 6 dB requested GR, diverging above):
//            STD  : 6 + 0.55 e + 0.45*12*(1 - e^(-e/12)),  e = d - 6
//            T-BAR: 6 + 2.40 e - 1.40*18*(1 - e^(-e/18))
//        GR is capped at 40 dB.
//   5. Timing: ATTACK 25..70 ms continuous (Mid / Side), RECOVERY 5 steps
//        0.2 / 0.4 / 0.6 / 4 / 8 s (Mid / Side); LINK on uses the Mid timing.
//   6. Parameters: DUAL INPUT (0..+12 dB), MID THRESHOLD / ATTACK / RECOVERY /
//      OUTPUT, SIDE THRESHOLD / ATTACK / RECOVERY / OUTPUT (-12..+24 dB),
//      DRY / WET; switches LINK, HP SC - 100 Hz, STD / T-BAR, BYPASS
//      (hard-wire, bit-exact delayed dry).
//      LINK on: shared detector (u = max(uMid, uSide)) and shared GR;
//      off: Mid and Side compress completely independently.
//   7. Micro analog tolerance in the M/S domain: Mid output +0.03 dB,
//      Side output -0.03 dB; exactly 0 in bypass (hard wire).
//   8. Safety: NaN/Inf/denormal guards, GR bounded, latency reported exactly
//      (224 / 192 / 128 / 0 host samples at 8x/4x/2x/1x), processBlock
//      performs no allocation and takes no locks.
//==============================================================================

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

namespace jvm
{
    constexpr double kPi   = 3.14159265358979323846;
    constexpr double kLn10 = 2.30258509299404568402;

    inline double dbToLin (double db) noexcept { return std::pow (10.0, db / 20.0); }
    inline double linToDb (double x) noexcept
    {
        return (x > 1.0e-12) ? 20.0 * std::log10 (x) : -240.0;
    }
    inline double clampd (double v, double lo, double hi) noexcept
    {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    /** Numerically safe softplus  F(u) = ln(1 + e^u). */
    inline double softplus (double u) noexcept
    {
        if (u > 28.0)  return u;
        if (u < -28.0) return std::exp (u);
        return std::log1p (std::exp (u));
    }

    /** Modified Bessel function of the first kind, order 0 (power series). */
    inline double besselI0 (double x) noexcept
    {
        const double y = x * 0.5;
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 80; ++k)
        {
            const double t = y / (double) k;
            term *= t * t;
            sum += term;
            if (term < 1.0e-18 * sum)
                break;
        }
        return sum;
    }

    inline double smoothstep01 (double t) noexcept
    {
        t = clampd (t, 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    }

    //==========================================================================
    //  Half-band FIR tap design (shared by the oversampling stages)
    //==========================================================================
    constexpr int    kHalfBandTaps      = 257;   // odd length, centre 128
    constexpr int    kHalfBandOddTaps   = 128;   // h[1], h[3], ... h[255]
    constexpr int    kHalfBandCenterLag = 64;    // low-rate samples
    constexpr double kHalfBandBeta      = 10.5;  // Kaiser window

    /** Designs the 128 odd taps g[k] = h[2k+1] of a 257-tap half-band
        low-pass (cut-off 0.25 cyc/sample). The centre tap is exactly 0.5. */
    inline void designHalfBandTaps (double g[kHalfBandOddTaps]) noexcept
    {
        constexpr int M = kHalfBandTaps / 2;              // 128
        const double i0b = besselI0 (kHalfBandBeta);

        double odd[128];
        double oddSum = 0.0;
        for (int k = 0; k < 128; ++k)
        {
            const int j = 2 * k + 1;
            const double n = (double) (j - M);
            const double r = n / (double) M;
            const double win = besselI0 (kHalfBandBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
            const double sinc = std::sin (kPi * 0.5 * n) / (kPi * 0.5 * n);
            odd[k] = sinc * win;
            oddSum += odd[k];
        }

        const double scale = 0.5 / oddSum;
        for (int k = 0; k < 128; ++k)
            g[k] = odd[k] * scale;
    }

    //==========================================================================
    //  Biquad (transposed direct form II, double precision)
    //==========================================================================
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = 0.0; z2 = 0.0; }

        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            if (! std::isfinite (y))
            {
                reset();
                return 0.0;
            }
            return y;
        }

        /** |H(e^{jw})| in dB at frequency f. */
        double magnitudeDb (double f, double fs) const noexcept
        {
            const double w = 2.0 * kPi * f / fs;
            const std::complex<double> zm1 (std::cos (w), -std::sin (w));
            const std::complex<double> zm2 = zm1 * zm1;
            const std::complex<double> num = b0 + b1 * zm1 + b2 * zm2;
            const std::complex<double> den = 1.0 + a1 * zm1 + a2 * zm2;
            return 20.0 * std::log10 (std::max (1.0e-30, std::abs (num) / std::max (1.0e-30, std::abs (den))));
        }
    };

    //==========================================================================
    //  Parameter block
    //==========================================================================
    constexpr int kNumRecoverySteps = 5;
    constexpr double kRecoverySec[kNumRecoverySteps] = { 0.2, 0.4, 0.6, 4.0, 8.0 };

    struct Parameters
    {
        double dualInputDb = 0.0;    // 0 .. +12 dB input drive
        double thresholdL  = -20.0;  // -40 .. +6 dBFS (RMS)
        double thresholdR  = -20.0;
        double attackL     = 40.0;   // 25 .. 70 ms
        double attackR     = 40.0;
        int    recoveryL   = 2;      // 0..4 -> 0.2 / 0.4 / 0.6 / 4 / 8 s
        int    recoveryR   = 2;
        double outputL     = 0.0;    // -12 .. +24 dB makeup
        double outputR     = 0.0;
        double mix         = 1.0;    // 0 .. 1 (dry / wet)
        bool   hpSidechain = false;  // 100 Hz -3 dB high-pass in the side-chain
        bool   link        = true;   // stereo link (Mid + Side shared GR)
        bool   bypass      = false;  // hard-wire bypass (bit-exact delayed dry)
        bool   tbar        = false;  // false = STD (5670), true = T-BAR (6BA6 x4)
        // v1.1: M-S matrix and COMPRESS mode are always active (no switches),
        // AUTO GAIN removed.
    };

    //==========================================================================
    //  Polyphase half-band oversampling stages
    //==========================================================================
    struct UpStageState
    {
        double hist[kHalfBandOddTaps] {};   // ring buffer of low-rate input
        int    pos = 0;                      // index of the newest sample

        void reset() noexcept
        {
            for (auto& v : hist) v = 0.0;
            pos = 0;
        }

        void upsample (const double* in, int n, double* out, const double* g) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                hist[pos] = in[i];
                out[2 * i] = hist[(pos - kHalfBandCenterLag) & 127];

                double acc = 0.0;
                int idx = pos;
                for (int k = 0; k < 128; ++k)
                {
                    acc += g[k] * hist[idx];
                    idx = (idx - 1) & 127;
                }
                out[2 * i + 1] = 2.0 * acc;
                pos = (pos + 1) & 127;
            }
        }
    };

    struct DownStageState
    {
        double hist[256] {};     // ring buffer of high-rate input
        int    pos = 0;          // index of the newest (even) sample

        void reset() noexcept
        {
            for (auto& v : hist) v = 0.0;
            pos = 0;
        }

        void downsample (const double* in, int nOut, double* out, const double* g) noexcept
        {
            for (int j = 0; j < nOut; ++j)
            {
                hist[pos] = in[2 * j];                       // even sample 2j
                double acc = 0.5 * hist[(pos - 128) & 255];
                int idx = (pos - 1) & 255;                   // lag 1
                for (int k = 0; k < 128; ++k)
                {
                    acc += g[k] * hist[idx];
                    idx = (idx - 2) & 255;
                }
                out[j] = acc;

                pos = (pos + 1) & 255;
                hist[pos] = in[2 * j + 1];                   // odd sample
                pos = (pos + 1) & 255;
            }
        }
    };

    //==========================================================================
    //  Transformer core model (nickel stacked core)
    //==========================================================================
    struct TransformerState
    {
        double hp    = 0.0;      // 8 Hz DC-killing HP state (flux input)
        double flux  = 0.0;      // 4 Hz leaky flux integrator state
        double gHp   = 0.0;      // TPT coefficient (8 Hz HP)
        double gFlux = 0.0;      // TPT coefficient (4 Hz leaky integrator)
        double scale = 25.0;     // flux normalisation (100 Hz / 4 Hz)
        double kSat  = 1.0;      // flux saturation depth
        double kHyst = 0.04;     // hysteresis-loss depth
        double invPhiS2 = 8.0;   // 1 / phi_s^2
        double roll  = 0.0;      // HF loss shelf 1-pole state (TPT low-pass leg)
        double gRoll = 0.0;      // TPT coefficient (kTrRollHz, internal rate)

        void reset() noexcept { hp = 0.0; flux = 0.0; roll = 0.0; }
    };

    //==========================================================================
    //  Per-channel state
    //==========================================================================
    struct ChannelState
    {
        // control
        double grDb      = 0.0;      // applied gain reduction (dB, >= 0)
        double fastPow   = 0.0;      // detector fast RMS power (tau 2 ms)
        double lvlPow    = 0.0;      // smoothed detector power (tau 6 ms, ripple-free level)
        double normP1    = 0.0;      // glue-shaper normalisation power (tau 3 ms)
        double normP2    = 0.0;      // glue-shaper normalisation power (tau 6 ms, ripple-free)
        double peakEst   = 0.0;      // glue-shaper normalisation peak estimate
        double detLvlDb  = -240.0;   // last detector level (dBFS)
        double meter1    = 0.0;      // VU ballistics stage 1
        double meter2    = 0.0;      // VU ballistics stage 2 (published)

        // control-tick cached values
        double ctrlSigma = 0.5;
        double ctrlBias  = 0.0;
        double ctrlSpB   = 0.6931471805599453;
        double ctrlD     = 1.41;   // glue-shaper drive gain (raw, GR driven)
        double ctrlK     = 0.045;    // tube grid-swing curvature (GR dependent; 0.045 at GR=0)

        // audio states
        Biquad           scHp;       // 100 Hz HP SC biquad
        TransformerState trIn, trOut;
        double           dcLp = 0.0; // 2.5 Hz DC blocker state

        void reset() noexcept
        {
            grDb = 0.0; fastPow = 0.0; lvlPow = 0.0; normP1 = 0.0; normP2 = 0.0; peakEst = 0.0; detLvlDb = -240.0;
            meter1 = 0.0; meter2 = 0.0;
            ctrlSigma = 0.5; ctrlBias = 0.0; ctrlSpB = 0.6931471805599453;
            ctrlD = 1.41;
            ctrlK = 0.045;
            scHp.reset();
            trIn.reset(); trOut.reset();
            dcLp = 0.0;
        }
    };

    //==========================================================================
    //  JavryVariMuDsp
    //==========================================================================
    class JavryVariMuDsp
    {
    public:
        static constexpr int    kMaxChannels   = 2;
        static constexpr int    kMaxStages     = 3;
        static constexpr double kGrMaxDb       = 40.0;      // hard GR ceiling
        static constexpr double kTubeKneeDb    = 6.0;       // STD / T-BAR diverge above this
        static constexpr double kTableUmax     = 60.0;      // dB above threshold
        static constexpr double kTableStep     = 0.01;
        static constexpr int    kTableN        = 6001;      // 0 .. 60 dB / 0.01
        static constexpr int    kCtrlDiv       = 8;         // control tick every 8 internal samples

        // ---- tube shaping (d = ideal requested GR dB -> realised GR dB) ------
        struct TubeShape { double f; double a; };
        static constexpr TubeShape kTubeStd  { 0.55, 12.0 };
        static constexpr TubeShape kTubeTbar { 2.40, 18.0 };

        // ---- tube core --------------------------------------------------------
        static constexpr double kTubeK       = 0.025;   // grid swing per unit signal (biased-back tube, GR >> 0)
        static constexpr double kTubeKClassA = 0.045;   // grid swing at the GR = 0 Class-A operating point (even-order warmth)
        static constexpr double kTubeKStd    = kTubeKClassA;   // GR = 0 values per tube family
        static constexpr double kTubeKTbar   = kTubeKClassA;

        // ---- glue shaper ------------------------------------------------------
        static constexpr double kKneeStdTp = 1.0343, kKneeStdCp = 1.8518, kKneeStdTn = 1.8842, kKneeStdCn = 2.5613;
        static constexpr double kKneeTbTp  = 1.0200, kKneeTbCp  = 1.8000, kKneeTbTn  = 1.5500, kKneeTbCn  = 2.2800;
        static constexpr double kGlueG0Std     = 3.0;    // drive at GR = 0 (dB, 5670 pair)
        static constexpr double kGlueBetaStd   = 0.28;   // drive growth per dB of GR (5670)
        static constexpr double kGlueG0Tbar    = 3.2;    // drive at GR = 0 (dB, 6BA6 x4 T-bar)
        static constexpr double kGlueBetaTbar  = 0.30;   // drive growth per dB of GR (T-bar)
        static constexpr double kGluePcapStd   = 2.05;   // normalised peak ceiling (5670 soft knee)
        static constexpr double kGluePcapTbar  = 1.85;   // (6BA6 x4: stays clear of the hard-knee region)
        static constexpr double kNormTau1Sec   = 0.003;  // peak-equivalent normalisation power (pole 1)
        static constexpr double kNormTau2Sec   = 0.006;  // peak-equivalent normalisation power (pole 2)
        static constexpr double kPeakFloor     = 1.0e-4; // -80 dBFS normalisation floor

        // ---- transformers -----------------------------------------------------
        static constexpr double kTrHpHz      = 8.0;      // flux input DC-killing HP
        static constexpr double kTrFluxHz    = 4.0;      // core knee (leaky integrator)
        static constexpr double kTrFluxRefHz = 100.0;
        static constexpr double kTrInKSat    = 1.20, kTrInKHyst  = 0.050, kTrInPhiS  = 0.35;
        static constexpr double kTrOutKSat   = 0.80, kTrOutKHyst = 0.040, kTrOutPhiS = 0.40;
        static constexpr double kTrFluxSelfCons = 0.25;  // flux integrator partial self-consistency (source-impedance share)
        static constexpr double kTrRollHz    = 50000.0;  // nickel-core HF loss shelf corner (per transformer)
        static constexpr double kTrRollDepth = 0.365;   // shelf depth per transformer (~ -0.34 dB @ 20 kHz each, -0.68 dB combined)

        // ---- DC blocker -------------------------------------------------------
        static constexpr double kDcBlockHz = 2.5;

        // ---- detector ---------------------------------------------------------
        static constexpr double kFastRmsTauSec = 0.002;  // fast RMS power smoothing
        static constexpr double kLevelTauSec   = 0.006;  // level smoothing (removes the 2f rectifier ripple)
        static constexpr double kDiodeVf       = 0.010;  // 12AL5 contact potential
        static constexpr double kDiodeSharp    = 40.0;   // thermal knee sharpness
        static constexpr double kScHpHz        = 100.0;  // HP SC -3 dB corner

        // ---- parameter smoothing ---------------------------------------------
        static constexpr double kParamTauSec   = 0.020;
        static constexpr double kMeterTauSec   = 0.09;   // VU needle (2-pole)
        static constexpr double kMeterZeroDb   = 2.0e-3; // needle snaps to exact 0 below this (GR meters)

        // ---- channel output gain tolerance -----------------------------------
        static constexpr double kTolGainDb[kMaxChannels] = { +0.03, -0.03 };

        JavryVariMuDsp() = default;

        //----------------------------------------------------------------------
        void prepare (double hostSampleRate, bool enableOversampling = true)
        {
            hostFs = (hostSampleRate > 0.0) ? hostSampleRate : 48000.0;

            if (! enableOversampling)
                factor = 1;
            else if (hostFs >= 300000.0)
                factor = 1;
            else if (hostFs >= 150000.0)
                factor = 2;
            else if (hostFs >= 75000.0)
                factor = 4;
            else
                factor = 8;

            stages = (factor == 8) ? 3 : (factor == 4) ? 2 : (factor == 2) ? 1 : 0;
            fsInt  = hostFs * (double) factor;
            osEnabled = (factor > 1);

            designHalfBandTaps (hbTaps);
            buildTables();
            calibrateDetector();

            // ---- rate dependent constants --------------------------------------
            fastCoef      = 1.0 - std::exp (-1.0 / (kFastRmsTauSec * fsInt));
            lvlCoef       = 1.0 - std::exp (-1.0 / (kLevelTauSec * fsInt));
            normCoef1     = 1.0 - std::exp (-1.0 / (kNormTau1Sec * fsInt));
            normCoef2     = 1.0 - std::exp (-1.0 / (kNormTau2Sec * fsInt));
            const double dtCtrl = (double) kCtrlDiv / fsInt;
            meterCoef     = 1.0 - std::exp (-dtCtrl / kMeterTauSec);

            const double wDc = 2.0 * kPi * kDcBlockHz;
            dcG = std::tan (wDc / (2.0 * fsInt));

            const double wFlux = 2.0 * kPi * kTrFluxHz;
            const double gFlux = std::tan (wFlux / (2.0 * fsInt));
            const double wHp   = 2.0 * kPi * kTrHpHz;
            const double gHp   = std::tan (wHp / (2.0 * fsInt));

            // nickel-core HF loss shelf: bilinear TPT one-pole leg, corner kTrRollHz.
            // When the internal rate is too low to place the corner (oversampling
            // off at <= 96 kHz hosts) the corner is re-warped so the loss at 20 kHz
            // matches the prototype's per-stage attenuation.
            double gRoll = 0.0;
            if (kTrRollHz < 0.43 * fsInt)
            {
                const double t = std::tan (kPi * kTrRollHz / fsInt);
                gRoll = t / (1.0 + t);
            }
            else
            {
                const double fRef = std::min (20000.0, 0.48 * fsInt);
                const double tRef = std::tan (kPi * fRef / fsInt);
                const double g = tRef * (kTrRollHz / fRef);
                gRoll = g / (1.0 + g);
            }

            // 100 Hz 2nd-order Butterworth high-pass, designed directly in its
            // TPT/SVF-friendly biquad form (bilinear, pre-warped at 100 Hz).
            {
                const double w0 = 2.0 * kPi * kScHpHz;
                const double kk = 1.0 / std::tan (w0 / (2.0 * fsInt));
                const double q  = 0.70710678118654752;
                const double k2 = kk * kk;
                const double a0 = k2 + kk / q + 1.0;
                Biquad hp;
                hp.b0 =  k2 / a0;
                hp.b1 = -2.0 * k2 / a0;
                hp.b2 =  k2 / a0;
                hp.a1 = (2.0 - 2.0 * k2) / a0;
                hp.a2 = (k2 - kk / q + 1.0) / a0;
                for (int ch = 0; ch < kMaxChannels; ++ch)
                {
                    chState[ch].scHp = hp;
                    chState[ch].trIn.gHp = gHp;    chState[ch].trIn.gFlux = gFlux;
                    chState[ch].trIn.scale = kTrFluxRefHz / kTrFluxHz;
                    chState[ch].trIn.kSat = kTrInKSat; chState[ch].trIn.kHyst = kTrInKHyst;
                    chState[ch].trIn.invPhiS2 = 1.0 / (kTrInPhiS * kTrInPhiS);
                    chState[ch].trIn.gRoll = gRoll;
                    chState[ch].trOut.gHp = gHp;   chState[ch].trOut.gFlux = gFlux;
                    chState[ch].trOut.scale = kTrFluxRefHz / kTrFluxHz;
                    chState[ch].trOut.kSat = kTrOutKSat; chState[ch].trOut.kHyst = kTrOutKHyst;
                    chState[ch].trOut.invPhiS2 = 1.0 / (kTrOutPhiS * kTrOutPhiS);
                    chState[ch].trOut.gRoll = gRoll;
                }
            }

            // ---- latency reported to the DAW (host samples) --------------------
            latencyHostSamples = (stages == 3) ? 224 : (stages == 2) ? 192 : (stages == 1) ? 128 : 0;

            // ---- scratch buffers (sized once here; never in processBlock) -----
            maxBlock = 256;
            const size_t sz = (size_t) maxBlock * (size_t) std::max (1, factor) + 16;
            dryDelayLen = std::max (1, latencyHostSamples);
            for (int ch = 0; ch < kMaxChannels; ++ch)
            {
                scratchA[ch].assign (sz, 0.0);
                scratchB[ch].assign (sz, 0.0);
                dryDelay[ch].assign ((size_t) dryDelayLen, 0.0);
                dryBuf[ch].assign ((size_t) maxBlock + 8, 0.0);
                wetLR[ch].assign ((size_t) maxBlock + 8, 0.0);
                inLR[ch].assign ((size_t) maxBlock + 8, 0.0);
            }

            prepared = true;
            reset();
        }

        //----------------------------------------------------------------------
        void reset() noexcept
        {
            for (int ch = 0; ch < kMaxChannels; ++ch)
            {
                chState[ch].reset();
                for (int s = 0; s < kMaxStages; ++s)
                {
                    upState[ch][s].reset();
                    downState[ch][s].reset();
                }
                for (auto& d : dryDelay[ch])   d = 0.0;
                for (auto& d : dryBuf[ch])     d = 0.0;
                for (auto& d : wetLR[ch])      d = 0.0;
                for (auto& d : inLR[ch])       d = 0.0;
                dryDelayPos[ch] = 0;
                grAtomic[ch].store (0.0f, std::memory_order_relaxed);
                meterAtomic[ch].store (0.0f, std::memory_order_relaxed);
            }
            paramInit = false;
            curDualInputDb = 0.0; curThreshold[0] = curThreshold[1] = -20.0;
            curAttack[0] = curAttack[1] = 40.0;
            curOutput[0] = curOutput[1] = 0.0;
            curMix = 1.0;
            wasBypassed = false;
            grShared = 0.0;
        }

        //----------------------------------------------------------------------
        void setParameters (const Parameters& p) noexcept
        {
            target.dualInputDb = clampd (p.dualInputDb, 0.0, 12.0);
            target.thresholdL  = clampd (p.thresholdL, -40.0, 6.0);
            target.thresholdR  = clampd (p.thresholdR, -40.0, 6.0);
            target.attackL     = clampd (p.attackL, 25.0, 70.0);
            target.attackR     = clampd (p.attackR, 25.0, 70.0);
            target.recoveryL   = std::clamp (p.recoveryL, 0, kNumRecoverySteps - 1);
            target.recoveryR   = std::clamp (p.recoveryR, 0, kNumRecoverySteps - 1);
            target.outputL     = clampd (p.outputL, -12.0, 24.0);
            target.outputR     = clampd (p.outputR, -12.0, 24.0);
            target.mix         = clampd (p.mix, 0.0, 1.0);
            target.hpSidechain = p.hpSidechain;
            target.link        = p.link;
            target.bypass      = p.bypass;
            target.tbar        = p.tbar;
        }

        bool   isPrepared()             const noexcept { return prepared; }
        int    getOversamplingFactor()  const noexcept { return factor; }
        double getInternalSampleRate()  const noexcept { return fsInt; }
        int    getLatencySamples()      const noexcept { return latencyHostSamples; }
        bool   isOversamplingEnabled()  const noexcept { return osEnabled; }
        double getHostSampleRate()      const noexcept { return hostFs; }

        /** Instantaneous gain reduction (dB) of the last processed sample. */
        float getGainReductionDb (int ch) const noexcept
        {
            return grAtomic[std::clamp (ch, 0, 1)].load (std::memory_order_acquire);
        }
        /** VU-ballistic gain reduction (dB) for the front-panel needle. */
        float getMeterGrDb (int ch) const noexcept
        {
            return meterAtomic[std::clamp (ch, 0, 1)].load (std::memory_order_acquire);
        }
        /** Detector level (dBFS RMS) of the last control tick - diagnostics/tests. */
        double getDetectorLevelDb (int ch) const noexcept { return chState[std::clamp (ch, 0, 1)].detLvlDb; }
        double getGainReductionSmoothedDb (int ch) const noexcept { return chState[std::clamp (ch, 0, 1)].grDb; }
        double getDetectorCalDb() const noexcept { return detCalDb; }

        //----------------------------------------------------------------------
        /** Host-rate processing. channelData[0..numChannels-1] are in/out. */
        void processBlock (float* channelData[kMaxChannels], int numChannels, int numSamples) noexcept
        {
            if (! prepared || numSamples <= 0 || numChannels <= 0)
                return;

            int done = 0;
            while (done < numSamples)
            {
                const int n = std::min (numSamples - done, maxBlock);
                processChunk (channelData, numChannels, done, n);
                done += n;
            }
        }

    private:
        //----------------------------------------------------------------------
        //  Static GR tables:  index = u (dB above threshold) / 0.01
        //----------------------------------------------------------------------
        void buildTables() noexcept
        {
            // v1.1 COMPRESS only: one soft-knee curve per tube family (STD / T-BAR)
            std::vector<double> d ((size_t) kTableN, 0.0);
            for (int i = 1; i < kTableN; ++i)
            {
                const double um = ((double) i - 0.5) * kTableStep;
                d[(size_t) i] = d[(size_t) i - 1] + idealSlope (um) * kTableStep;
            }

            for (int tube = 0; tube < 2; ++tube)
            {
                grTable[tube].resize ((size_t) kTableN);
                slTable[tube].resize ((size_t) kTableN);
                for (int i = 0; i < kTableN; ++i)
                    grTable[tube][(size_t) i] = std::min (kGrMaxDb, tubeShape (tube, d[(size_t) i]));
                for (int i = 0; i < kTableN; ++i)
                {
                    const int i0 = std::max (0, i - 1);
                    const int i1 = std::min (kTableN - 1, i + 1);
                    const double dv = (double) (i1 - i0) * kTableStep;
                    slTable[tube][(size_t) i]
                        = std::max (0.0, (grTable[tube][(size_t) i1] - grTable[tube][(size_t) i0]) / dv);
                }
            }
        }

        static double idealSlope (double u) noexcept
        {
            if (u <= 0.0)
                return 0.0;
            // COMPRESS: soft knee 8 dB, ~1.5:1 then variable ratio rising with level
            return smoothstep01 (u / 8.0) * (0.5 + 0.012 * u);
        }

        static double tubeShape (int tube, double d) noexcept
        {
            if (d <= kTubeKneeDb)
                return d;
            const TubeShape ts = (tube == 0) ? kTubeStd : kTubeTbar;
            const double e = d - kTubeKneeDb;
            return kTubeKneeDb + ts.f * e + (1.0 - ts.f) * ts.a * (1.0 - std::exp (-e / ts.a));
        }

        /** Calibrates the detector so a sine reads its true RMS level in dBFS. */
        void calibrateDetector() noexcept
        {
            const double amp = 0.25;
            const double freq = 1000.0;
            double p = 0.0;
            const int nSettle = (int) (fsInt * 0.05);
            const int nMean   = (int) (fsInt * 0.25);
            double acc = 0.0;
            const double coef = 1.0 - std::exp (-1.0 / (kFastRmsTauSec * fsInt));
            for (int i = 0; i < nSettle + nMean; ++i)
            {
                const double s = amp * std::sin (2.0 * kPi * freq * (double) i / fsInt);
                const double r = diodeRect (s);
                p += (r * r - p) * coef;
                if (i >= nSettle)
                    acc += p;
            }
            const double pMean = acc / (double) nMean;
            const double refRms = amp / std::sqrt (2.0);
            detCalDb = linToDb (refRms) - 10.0 * std::log10 (std::max (1.0e-30, pMean));
        }

        //----------------------------------------------------------------------
        inline double diodeRect (double s) const noexcept
        {
            const double a = std::abs (s);
            // silence gate (-80 dBFS peak): a truly silent input must read exactly 0,
            // not the 12AL5 contact-potential residual (so the GR meters rest at 0.000 dB
            // even with the threshold all the way down at -40 dBFS)
            if (a < 1.0e-4)
                return 0.0;
            // 12AL5 full-wave vacuum diode: soft conduction above the contact potential
            return softplus ((a - kDiodeVf) * kDiodeSharp) / kDiodeSharp;
        }

        /** One side of the C^3 smooth-knee soft limiter. */
        inline double skSide (double x, double t, double C) const noexcept
        {
            if (x <= t)
                return x;
            const double w = 2.0 * (C - t);
            if (x >= t + w)
                return C;
            const double u  = (x - t) / w;
            const double u2 = u * u;
            const double u3 = u2 * u;
            const double u4 = u2 * u2;
            const double u5 = u4 * u;
            const double u6 = u3 * u3;
            return t + w * (u - u6 + 3.0 * u5 - 2.5 * u4);
        }

        /** Javry Class-A glue shaper: asymmetric two-sided 6-harmonic knee. */
        inline double glueShaper (double x, bool tbar) const noexcept
        {
            const double tp = tbar ? kKneeTbTp : kKneeStdTp;
            const double cp = tbar ? kKneeTbCp : kKneeStdCp;
            const double tn = tbar ? kKneeTbTn : kKneeStdTn;
            const double cn = tbar ? kKneeTbCn : kKneeStdCn;
            if (x >= 0.0)
                return skSide (x, tp, cp);
            return -skSide (-x, tn, cn);
        }

        /** Nickel stacked-core transformer: flux saturation + hysteresis loss. */
        inline double transformer (TransformerState& tr, double x) const noexcept
        {
            // DC-killing first-order HP (8 Hz) so the flux never integrates DC
            {
                const double v = (x - tr.hp) * tr.gHp;
                const double hp = v + tr.hp;
                tr.hp = hp + v;
                x = x - hp;
            }
            // leaky flux integrator (4 Hz) -> normalised flux (1.0 at 100 Hz).
            // Partial self-consistency (kTrFluxSelfCons): the flux is driven by the
            // winding voltage blended toward the corrected secondary voltage, so the
            // core's own saturation voltage drop feeds back into its flux.  Without
            // this the (quadrature) flux drop term inflated the LF fundamental
            // (+2.07 dB at 30 Hz / -6 dBFS); at 0.25 the LF stays flat-to-natural
            // roll-off while the iron saturation harmonics remain.
            {
                const double xin = x;
                double flux = tr.flux;
                double y = xin;
                for (int it = 0; it < 2; ++it)
                {
                    const double xf = xin + kTrFluxSelfCons * (y - xin);
                    const double v = (xf - flux) * tr.gFlux;
                    const double lp = v + flux;
                    const double fluxNew = lp + v;
                    const double phi = lp * tr.scale;
                    const double phi2 = phi * phi;
                    const double sat = phi * phi2 / (1.0 + phi2 * tr.invPhiS2);
                    const double hyst = phi * std::abs (phi);
                    y = xin - (tr.kSat * sat + tr.kHyst * hyst);
                    if (it == 1)
                        flux = fluxNew;
                }
                tr.flux = flux;
                x = y;
            }

            // nickel stacked-core HF loss: first-order high-shelf cut (TPT one-pole
            // leg, bilinear at the internal rate): x -> (1 - a) x + a LP(x).
            // ~-0.34 dB per transformer at 20 kHz (-0.68 dB combined), smooth from
            // ~2 kHz upward, and only a very small low-frequency group delay (so the
            // reported half-band latency / impulse-peak alignment is unchanged).
            {
                const double v = (x - tr.roll) * tr.gRoll;
                const double lp = v + tr.roll;
                tr.roll = lp + v;
                x = x - kTrRollDepth * (x - lp);
            }
            return x;
        }

        //----------------------------------------------------------------------
        void processChunk (float* channelData[kMaxChannels], int numChannels,
                           int offset, int n) noexcept
        {
            const double dt = (double) n / hostFs;
            const int chCount = std::min (numChannels, kMaxChannels);

            // ---- parameter smoothing (chunk rate) ------------------------------
            if (! paramInit)
            {
                curDualInputDb = target.dualInputDb;
                curThreshold[0] = target.thresholdL; curThreshold[1] = target.thresholdR;
                curAttack[0] = target.attackL;       curAttack[1] = target.attackR;
                curOutput[0] = target.outputL;       curOutput[1] = target.outputR;
                curMix = target.mix;
                paramInit = true;
            }
            const double aP = 1.0 - std::exp (-dt / kParamTauSec);
            curDualInputDb += (target.dualInputDb - curDualInputDb) * aP;
            curThreshold[0] += (target.thresholdL - curThreshold[0]) * aP;
            curThreshold[1] += (target.thresholdR - curThreshold[1]) * aP;
            curAttack[0]    += (target.attackL - curAttack[0]) * aP;
            curAttack[1]    += (target.attackR - curAttack[1]) * aP;
            curOutput[0]    += (target.outputL - curOutput[0]) * aP;
            curOutput[1]    += (target.outputR - curOutput[1]) * aP;
            curMix          += (target.mix - curMix) * aP;

            // ---- hard-wire BYPASS: bit-exact delayed dry (M/S meters = 0) -------
            if (target.bypass)
            {
                if (! wasBypassed)
                {
                    // entering bypass: arm a clean restart of the gain-reduction state
                    for (int ch = 0; ch < chCount; ++ch)
                    {
                        chState[ch].grDb = 0.0;
                        chState[ch].fastPow = 0.0;
                        chState[ch].lvlPow = 0.0;
                        chState[ch].normP1 = 0.0;
                        chState[ch].normP2 = 0.0;
                        chState[ch].peakEst = 0.0;
                        chState[ch].meter1 = 0.0;
                        chState[ch].meter2 = 0.0;
                        grAtomic[ch].store (0.0f, std::memory_order_relaxed);
                        meterAtomic[ch].store (0.0f, std::memory_order_relaxed);
                    }
                    grShared = 0.0;
                    wasBypassed = true;
                }
                for (int ch = 0; ch < chCount; ++ch)
                {
                    float* io = channelData[ch];
                    double* ring = dryDelay[ch].data();
                    int pos = dryDelayPos[ch];
                    for (int i = 0; i < n; ++i)
                    {
                        const float in = io[offset + i];
                        const double dv = std::isfinite (in) ? (double) in : 0.0;
                        double outv = dv;
                        if (latencyHostSamples > 0)
                        {
                            outv = ring[pos];
                            ring[pos] = dv;
                            pos = (pos + 1 == dryDelayLen) ? 0 : (pos + 1);
                        }
                        io[offset + i] = (float) outv;
                    }
                    dryDelayPos[ch] = pos;
                }
                for (int ch = chCount; ch < kMaxChannels; ++ch)
                    if (channelData[ch] != nullptr)
                        for (int i = 0; i < n; ++i)
                            channelData[ch][offset + i] = 0.0f;
                return;
            }
            wasBypassed = false;

            const bool tbar      = target.tbar;
            const bool linkOn    = target.link;
            const bool hpSc      = target.hpSidechain;
            const int  tubeIdx   = tbar ? 1 : 0;

            const double driveLin = dbToLin (curDualInputDb);

            // ---- pass 1: read inputs, dry delay, M-S encode, weighted dry -------
            for (int ch = 0; ch < chCount; ++ch)
            {
                float* io = channelData[ch];
                double* in = inLR[ch].data();
                for (int i = 0; i < n; ++i)
                {
                    const float v = io[offset + i];
                    in[i] = std::isfinite (v) ? (double) v : 0.0;
                }
            }
            for (int ch = chCount; ch < kMaxChannels; ++ch)
                std::fill (inLR[ch].begin(), inLR[ch].begin() + n, 0.0);

            // dry delay (aligns the dry path with the oversampling latency)
            for (int ch = 0; ch < chCount; ++ch)
            {
                double* ring = dryDelay[ch].data();
                int pos = dryDelayPos[ch];
                double* dry = dryBuf[ch].data();
                for (int i = 0; i < n; ++i)
                {
                    const double dv = inLR[ch][(size_t) i];
                    double dly = dv;
                    if (latencyHostSamples > 0)
                    {
                        dly = ring[pos];
                        ring[pos] = dv;
                        pos = (pos + 1 == dryDelayLen) ? 0 : (pos + 1);
                    }
                    dry[i] = dly;
                }
                dryDelayPos[ch] = pos;
            }

            // Dedicated M-S encode (v1.1): Left path = Mid = (L+R)/2, Right path = Side = (L-R)/2
            if (chCount == 2)
            {
                double* l = inLR[0].data();
                double* r = inLR[1].data();
                for (int i = 0; i < n; ++i)
                {
                    const double m = 0.5 * (l[i] + r[i]);
                    const double s = 0.5 * (l[i] - r[i]);
                    l[i] = m;
                    r[i] = s;
                }
            }

            // ---- upsample each channel to the internal rate ----------------------
            double* intBuf[kMaxChannels]   = { nullptr, nullptr };
            double* otherBuf[kMaxChannels] = { nullptr, nullptr };
            int intLen = n;
            for (int ch = 0; ch < chCount; ++ch)
            {
                double* a = scratchA[ch].data();
                double* b = scratchB[ch].data();
                const double* src = inLR[ch].data();
                for (int i = 0; i < n; ++i)
                    a[i] = src[i] * driveLin;

                const double* cur = a;
                double* nxt = b;
                int len = n;
                for (int s = 0; s < stages; ++s)
                {
                    upState[ch][s].upsample (cur, len, nxt, hbTaps);
                    const double* prevCur = cur;
                    cur = nxt;
                    nxt = const_cast<double*> (prevCur);
                    len *= 2;
                }
                intBuf[ch]   = const_cast<double*> (cur);
                otherBuf[ch] = nxt;
                intLen = len;
            }

            // ---- gain-reduction state that the control loop runs on --------------
            // (linked: one shared GR state; independent: per-channel GR state)
            if (linkOn)
            {
                grShared = chState[0].grDb;
                for (int ch = 0; ch < chCount; ++ch)
                    chState[ch].grDb = grShared;
            }

            // pre-compute the per-tick control constants for the initial state
            for (int ch = 0; ch < chCount; ++ch)
                updateControlTick (ch, tubeIdx, linkOn, chCount, tbar);

            // ---- internal-rate chain: audio + feedback detector + control loop ----
            // (per-channel grid-swing curvature ctrlK: see updateControlTick)
            for (int i = 0; i < intLen; ++i)
            {
                for (int ch = 0; ch < chCount; ++ch)
                {
                    double* buf = intBuf[ch];
                    ChannelState& cs = chState[ch];
                    double x = buf[i];

                    // (a) input transformer
                    x = transformer (cs.trIn, x);

                    // (b) variable-bias (vari-mu) tube core (curvature ctrlK: 0.045 at GR=0
                    //     for the warm Class-A even-order texture, relaxing to 0.025 as
                    //     the tube is biased back by gain reduction)
                    const double kT = cs.ctrlK;
                    double y = (2.0 / kT) * (cs.ctrlSpB - softplus (cs.ctrlBias - kT * x));

                    // (c) Javry Class-A glue shaper: level-proportional drive that
                    //     grows with the tube bias (GR) - a hot signal or deep GR
                    //     pushes the Class-A stage into its soft knee - capped by
                    //     the peak-equivalent level so the knee never hard-limits.
                    cs.normP1 += (y * y - cs.normP1) * normCoef1;
                    cs.normP2 += (cs.normP1 - cs.normP2) * normCoef2;
                    cs.peakEst = std::sqrt (2.0 * std::max (cs.normP2, 0.0));
                    const double Dcap = (tbar ? kGluePcapTbar : kGluePcapStd) / std::max (cs.peakEst, kPeakFloor);
                    const double D = std::min (cs.ctrlD, Dcap);
                    y = glueShaper (y * D, tbar) / D;

                    // (d) output transformer
                    y = transformer (cs.trOut, y);

                    // (e) 2.5 Hz DC blocker
                    {
                        const double v = (y - cs.dcLp) * dcG;
                        const double lp = v + cs.dcLp;
                        y = y - lp;
                        cs.dcLp = lp + v;
                    }

                    if (! std::isfinite (y))
                    {
                        y = 0.0;
                        cs.dcLp = 0.0;
                        cs.trIn.reset();
                        cs.trOut.reset();
                    }
                    buf[i] = y;

                    // (f) feedback side-chain detector: 12AL5 rectifier -> fast RMS
                    const double s = hpSc ? cs.scHp.process (y) : y;
                    const double r = diodeRect (s);
                    cs.fastPow += (r * r - cs.fastPow) * fastCoef;
                    cs.lvlPow  += (cs.fastPow - cs.lvlPow) * lvlCoef;
                }

                // (g) control tick (every kCtrlDiv internal samples)
                if ((i & (kCtrlDiv - 1)) == kCtrlDiv - 1)
                {
                    const double dtCtrl = (double) kCtrlDiv / fsInt;
                    double uCommon = -1.0e9;
                    for (int ch = 0; ch < chCount; ++ch)
                    {
                        ChannelState& cs = chState[ch];
                        cs.detLvlDb = 10.0 * std::log10 (cs.lvlPow + 1.0e-30) + detCalDb;
                        const double u = cs.detLvlDb - curThreshold[ch];
                        if (u > uCommon)
                            uCommon = u;
                    }

                    auto lookup = [this, tubeIdx] (double u, double& grOut, double& slOut) noexcept
                    {
                        if (u <= 0.0) { grOut = 0.0; slOut = 0.0; return; }
                        const double x = std::min (u, kTableUmax) / kTableStep;
                        int idx = (int) x;
                        if (idx >= kTableN - 1) idx = kTableN - 2;
                        const double f = x - (double) idx;
                        const auto& gt = grTable[tubeIdx];
                        const auto& st = slTable[tubeIdx];
                        grOut = gt[(size_t) idx] + (gt[(size_t) idx + 1] - gt[(size_t) idx]) * f;
                        slOut = st[(size_t) idx] + (st[(size_t) idx + 1] - st[(size_t) idx]) * f;
                    };

                    if (linkOn)
                    {
                        double tgt = 0.0, sl = 0.0;
                        lookup (uCommon, tgt, sl);
                        // loop-gain compensation: evaluate the slope at the estimated
                        // equilibrium u* = u - (target - GR)/(1 + slope) so the closed
                        // loop time constant equals the ATTACK / RECOVERY knob value
                        double slComp = 0.0;
                        if (uCommon > 0.0)
                        {
                            double dummy = 0.0;
                            double uEq = uCommon - (tgt - grShared) / (1.0 + sl);
                            uEq = clampd (uEq, 0.0, kTableUmax);
                            lookup (uEq, dummy, slComp);
                        }
                        const int c0 = 0;
                        const double tauA = curAttack[c0] * 0.001;
                        const double tauR = kRecoverySec[std::clamp (target.recoveryL, 0, 4)];
                        const double tau  = (tgt > grShared) ? tauA : tauR;
                        const double tauEff = tau * (1.0 + slComp);
                        const double coef = 1.0 - std::exp (-dtCtrl / std::max (1.0e-8, tauEff));
                        const double grNew = grShared + (tgt - grShared) * coef;
                        grShared = std::isfinite (grNew) ? clampd (grNew, 0.0, kGrMaxDb) : 0.0;
                        if (tgt <= 0.0 && grShared < 1.0e-4)
                            grShared = 0.0;          // released into silence / below threshold -> exact 0 GR
                        for (int ch = 0; ch < chCount; ++ch)
                        {
                            chState[ch].grDb = grShared;
                            updateMeter (ch, dtCtrl);
                        }
                        grAtomic[0].store ((float) grShared, std::memory_order_release);
                        if (chCount > 1)
                            grAtomic[1].store ((float) grShared, std::memory_order_release);
                    }
                    else
                    {
                        for (int ch = 0; ch < chCount; ++ch)
                        {
                            ChannelState& cs = chState[ch];
                            double tgt = 0.0, sl = 0.0;
                            const double uCh = cs.detLvlDb - curThreshold[ch];
                            lookup (uCh, tgt, sl);
                            double slComp = 0.0;
                            if (uCh > 0.0)
                            {
                                double dummy = 0.0;
                                double uEq = uCh - (tgt - cs.grDb) / (1.0 + sl);
                                uEq = clampd (uEq, 0.0, kTableUmax);
                                lookup (uEq, dummy, slComp);
                            }
                            const double tauA = curAttack[ch] * 0.001;
                            const double tauR = kRecoverySec[std::clamp (ch == 0 ? target.recoveryL : target.recoveryR, 0, 4)];
                            const double tau  = (tgt > cs.grDb) ? tauA : tauR;
                            const double tauEff = tau * (1.0 + slComp);
                            const double coef = 1.0 - std::exp (-dtCtrl / std::max (1.0e-8, tauEff));
                            const double grNew = cs.grDb + (tgt - cs.grDb) * coef;
                            cs.grDb = std::isfinite (grNew) ? clampd (grNew, 0.0, kGrMaxDb) : 0.0;
                            if (tgt <= 0.0 && cs.grDb < 1.0e-4)
                                cs.grDb = 0.0;       // released into silence / below threshold -> exact 0 GR
                            grAtomic[ch].store ((float) cs.grDb, std::memory_order_release);
                            updateMeter (ch, dtCtrl);
                        }
                    }

                    // refresh the per-channel control-tick constants for the next block
                    for (int ch = 0; ch < chCount; ++ch)
                        updateControlTick (ch, tubeIdx, linkOn, chCount, tbar);
                }
            }

            if (linkOn)
                for (int ch = 0; ch < chCount; ++ch)
                    chState[ch].grDb = grShared;

            // ---- downsample each channel back to the host rate -------------------
            double* wetPtr[kMaxChannels] = { nullptr, nullptr };
            for (int ch = 0; ch < chCount; ++ch)
            {
                const double* cur = intBuf[ch];
                double* nxt = otherBuf[ch];
                int len = intLen;
                for (int s = stages - 1; s >= 0; --s)
                {
                    downState[ch][s].downsample (cur, len / 2, nxt, hbTaps);
                    const double* prevCur = cur;
                    cur = nxt;
                    nxt = const_cast<double*> (prevCur);
                    len /= 2;
                }
                wetPtr[ch] = const_cast<double*> (cur);
            }

            // ---- per-channel makeup gain (with +-0.03 dB tolerance, M/S domain) ----
            for (int ch = 0; ch < chCount; ++ch)
            {
                const double g = dbToLin (curOutput[ch]) * dbToLin (kTolGainDb[ch]);
                double* w = wetPtr[ch];
                for (int i = 0; i < n; ++i)
                    w[i] *= g;
            }

            // ---- M-S decode: L = Mid + Side, R = Mid - Side (mono passes through) --
            for (int i = 0; i < n; ++i)
            {
                if (chCount == 2)
                {
                    const double m = wetPtr[0][i];
                    const double s = wetPtr[1][i];
                    wetLR[0][(size_t) i] = m + s;
                    wetLR[1][(size_t) i] = m - s;
                }
                else
                {
                    wetLR[0][(size_t) i] = wetPtr[0][i];
                    if (chCount > 1)
                        wetLR[1][(size_t) i] = wetPtr[1][i];
                }
            }

            // ---- final mix: out = (1-mix)*dry + mix*wet (no auto gain) ------------
            const double mix = curMix;
            for (int ch = 0; ch < chCount; ++ch)
            {
                const double* wet = wetLR[ch].data();
                const double* dry = dryBuf[ch].data();
                float* io = channelData[ch];
                for (int i = 0; i < n; ++i)
                {
                    const double out = dry[i] * (1.0 - mix) + wet[i] * mix;
                    io[offset + i] = std::isfinite (out) ? (float) out : 0.0f;
                }
            }

            // channels beyond the processed count: silence
            for (int ch = chCount; ch < kMaxChannels; ++ch)
                if (channelData[ch] != nullptr)
                    for (int i = 0; i < n; ++i)
                        channelData[ch][offset + i] = 0.0f;
        }

        //----------------------------------------------------------------------
        /** Refreshes the per-control-tick constants of one channel from grDb. */
        inline void updateControlTick (int ch, int /*tubeIdx*/,
                                       bool /*linkOn*/, int /*chCount*/, bool tbar) noexcept
        {
            ChannelState& cs = chState[ch];
            const double c = kLn10 / 20.0;
            const double gr = clampd (cs.grDb, 0.0, kGrMaxDb);
            const double e  = std::exp (-c * gr);            // 10^(-GR/20)
            const double sigma = 0.5 * e;
            cs.ctrlSigma = sigma;
            cs.ctrlBias  = std::log (sigma / (1.0 - sigma));
            cs.ctrlSpB   = softplus (cs.ctrlBias);
            // grid-swing curvature: full Class-A warmth at GR = 0, relaxing toward the
            // biased-back value as transconductance 2*sigma falls (10^(-GR/10) = (2 sigma)^2)
            cs.ctrlK     = kTubeK + (kTubeKClassA - kTubeK) * (2.0 * sigma) * (2.0 * sigma);
            const double g0   = tbar ? kGlueG0Tbar   : kGlueG0Std;
            const double beta = tbar ? kGlueBetaTbar : kGlueBetaStd;
            cs.ctrlD     = std::exp ((g0 + (1.0 + beta) * gr) * c);
        }

        inline void updateMeter (int ch, double dtCtrl) noexcept
        {
            ChannelState& cs = chState[ch];
            cs.meter1 += (cs.grDb - cs.meter1) * meterCoef;
            cs.meter2 += (cs.meter1 - cs.meter2) * meterCoef;
            // pure GR meter: once the release has decayed (or with no GR at all) the
            // needle reads exactly 0.000 dB
            if (cs.grDb <= 0.0 && cs.meter2 < kMeterZeroDb)
            {
                cs.meter1 = 0.0;
                cs.meter2 = 0.0;
            }
            meterAtomic[ch].store ((float) cs.meter2, std::memory_order_release);
            (void) dtCtrl;
        }

        //----------------------------------------------------------------------
        // members
        //----------------------------------------------------------------------
        bool     prepared  = false;
        bool     osEnabled = true;
        int      factor    = 8;
        int      stages    = 3;
        int      maxBlock  = 256;
        double   hostFs    = 48000.0;
        double   fsInt     = 384000.0;
        int      latencyHostSamples = 224;

        double   hbTaps[kHalfBandOddTaps] {};
        double   dcG = 0.0;
        double   fastCoef = 0.0, lvlCoef = 0.0, normCoef1 = 0.0, normCoef2 = 0.0, meterCoef = 0.0;
        double   detCalDb = 0.0;

        // static COMPRESS GR tables (tube: 0 = STD, 1 = T-BAR)
        std::vector<double> grTable[2];
        std::vector<double> slTable[2];

        ChannelState   chState[kMaxChannels];
        UpStageState   upState[kMaxChannels][kMaxStages];
        DownStageState downState[kMaxChannels][kMaxStages];

        std::vector<double> scratchA[kMaxChannels], scratchB[kMaxChannels];
        std::vector<double> dryDelay[kMaxChannels];
        std::vector<double> dryBuf[kMaxChannels], wetLR[kMaxChannels], inLR[kMaxChannels];
        int dryDelayLen = 1;
        int dryDelayPos[kMaxChannels] = { 0, 0 };

        // parameters: targets (from the host) and chunk-smoothed currents
        Parameters target;
        double curDualInputDb = 0.0;
        double curThreshold[kMaxChannels] = { -20.0, -20.0 };
        double curAttack[kMaxChannels]    = { 40.0, 40.0 };
        double curOutput[kMaxChannels]    = { 0.0, 0.0 };
        double curMix = 1.0;
        bool   paramInit = false;
        bool   wasBypassed = false;
        double grShared = 0.0;

        // lock-free publication to the editor
        std::atomic<float> grAtomic[kMaxChannels];
        std::atomic<float> meterAtomic[kMaxChannels];
    };

} // namespace jvm
