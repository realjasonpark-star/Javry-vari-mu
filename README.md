# Javry Vari-Mu

**Stereo variable-bias (vari-mu) tube limiter / compressor — VST3 (Windows x64) · VST3 + AU (macOS Universal)**  
JasonPark Audio · FeelGhood Music · Javry series (`Javry Vari-Mu` VM-1)

A clean-room, circuit-equation model of the classic remote-cut-off tube stereo limiters
(6386 / 5670 standard · 6BA6 × 4 T-Bar), dressed as a **2U dark-navy brushed-steel rack
faceplate** with two large warm back-lit ivory VU meters, a charcoal control plate, ten knurled
knobs and seven toggles — silver **Jasonpark** (Lobster) logo, the drawn portrait emblem
under the left meter and the **JasonPark** signature under the right meter.

---

## Controls

| Control | Range | Notes |
|---|---|---|
| **DUAL INPUT** | 0 … +12 dB | input drive into the tube stage (also drives the Class-A glue) |
| **THRESHOLD** L/R | −40 … +6 dBFS (RMS) | side-chain threshold (in M-S: L = Mid, R = Side) |
| **ATTACK** L/R | 25 … 70 ms | slow tube attack, continuous |
| **RECOVERY** L/R | 0.2 / 0.4 / 0.6 / 4 / 8 s | 5-step release |
| **OUTPUT** L/R | −12 … +24 dB | makeup gain (channel tolerance ±0.03 dB) |
| **DRY / WET** | 0 … 100 % | parallel compression |
| **COMPRESS / LIMIT** | toggle | COMPRESS ≈ 1.5:1 soft knee (variable ratio rising with level) · LIMIT 4:1 → ~9:1 (STD) / ~19–27:1 (T-BAR) |
| **L-R / M-S** | toggle | stereo / mid-side matrix (L controls → Mid, R controls → Side) |
| **LINK** | toggle | stereo link: shared detector (max of L/R) and shared GR |
| **HP SC** | toggle | 100 Hz 2nd-order (−3.01 dB @ 100 Hz, −12.3 dB @ 50 Hz) side-chain high-pass |
| **AUTO GAIN** | toggle | ISO 226 equal-loudness servo (restores weighted loudness lost by GR; default off) |
| **STD / T-BAR** | toggle | 5670 standard pair vs 6BA6 × 4 T-Bar array — identical ≤ 6 dB GR, divergent above |
| **BYPASS** | toggle | hard-wire bypass: bit-exact delayed dry, zero analog tolerance |

## DSP chain (`Source/JavryVariMuDsp.h`, juce-free, 64-bit `double`)

```
input -> input nickel transformer (8 Hz HP, 4 Hz leaky flux with partial self-consistency,
         flux saturation + hysteresis, first-order nickel HF loss shelf)
      -> vari-mu tube gain cell  y = 2/k * (F(b) - F(b - k x)),  F = softplus,
         k = 0.045 at GR = 0 (Class-A even-order warmth) relaxing to 0.025 as the tube is biased back
         sigma(b) = 1/(1 + e^-b),  2 sigma = 10^(-GR/20)      (feedback bias from the detector)
      -> Javry Class-A glue shaper (C3 smooth-knee 6-harmonic soft saturator, H2>H3>H4>H5>H6)
      -> output nickel transformer (same model + HF loss shelf)
      -> 2.5 Hz DC blocker -> (per-channel ±0.03 dB tolerance) -> M-S decode -> makeup
      -> DRY/WET -> ISO-226 AUTO GAIN servo
 ```

* **GR = 0 always-on analog texture** (what you hear the moment the plug-in is inserted, threshold untouched):
  * **nickel-core HF loss** — first-order shelf in each transformer (bilinear at the internal rate,
    corner 50 kHz, depth 0.365): −0.18 dB @ 10 kHz, −0.40 dB @ 15 kHz, **−0.68 dB @ 20 kHz**, −0.81 dB @ 22 kHz;
    44.1 / 48 / 96 kHz hosts within 0.012 dB (20 kHz). With oversampling off the corner is re-warped so the
    20 kHz loss still matches (~−0.75 dB).
  * **low-level even-order tube warmth** — grid-swing curvature `k = 0.045` at the GR = 0 Class-A operating
    point relaxing as `10^(-GR/10)` to `0.025` when the tube is biased back (so the static GR curves are
    unchanged): 1 kHz STD **H2 0.050 % @ −24 dBFS, 0.200 % @ −12 dBFS, 0.399 % @ −6 dBFS** (1.8× the earlier
    value), 0 dBFS THD 3.74 % (soft Class-A rounding only, peak 1.41, DC < 5e-9).
  * **LF flux boost suppressed** — the flux integrator is 25 % self-consistent (`kTrFluxSelfCons = 0.25`):
    the core's own saturation drop feeds back into its flux, so **30 Hz gain is −0.58 dB @ −12 dBFS,
    −0.07 dB @ −6 dBFS, +0.89 dB @ 0 dBFS** (was +0.63 / +2.07 / +4.79 dB) while the iron saturation
    harmonics stay (H3 6.3 % @ 30 Hz, 5.9 % @ 50 Hz, 3.9 % @ 100 Hz at −6 dBFS); 50/100 Hz flat ±0.25 dB.

* **8× oversampling**: linear-phase half-band FIR (Kaiser β = 10.5, 257 taps, stop-band
  ≤ −107.5 dB from 0.273 cyc/sample, pass-band ripple 0.00003 dB to 0.227 cyc/sample).
  Host 44.1/48 k → 8×, 88.2/96 k → 4×, 176.4/192 k → 2×, 352.8/384 k → 1×.
* **Feedback side-chain detector**: 12AL5-style soft rectifier (contact potential 0.01 +
  thermal knee) → 2 ms fast RMS → 6 ms level smoothing → dBFS (calibrated: a sine of
  amplitude A reads `20 log10(A/√2)`).
* **Control law** (u = level above threshold): `COMPRESS slope = smoothstep(u/8)·(0.5 + 0.012u)`;
  `LIMIT slope = smoothstep(u/2)·(3 + 10(1 − e^(−u/3)))`; tube shaping identical ≤ 6 dB and
  `STD: 6 + 0.55e + 0.45·12(1 − e^(−e/12))`, `T-BAR: 6 + 2.40e − 1.40·18(1 − e^(−e/18))` above.
  GR capped at 40 dB.
* **Timing**: GR smoothing `tau_eff = tau·(1 + slope(u*))` with `u* = u − (target − GR)/(1 + slope(u))`
  → closed-loop time constant follows the ATTACK / RECOVERY knob in every mode and ratio.
* **Glue shaper drive**: `D = 10^((g0 + (1+β)·GR)/20)`, capped by the peak-equivalent level
  (`STD: g0 3.0 dB, β 0.28, P ≤ 2.05` · `T-BAR: g0 3.2 dB, β 0.30, P ≤ 1.85`).
* **Latency**: 224 / 192 / 128 / 0 host samples (8× / 4× / 2× / 1×), reported with
  `setLatencySamples`; no allocation, no locks in `processBlock`.
* **Safety**: NaN/Inf/denormal guards, bounded GR, mono & stereo buses.

## Verification (`tests/dsp_test.cpp`, no JUCE)

```
zig c++ -std=c++20 -O2 -Wall -Wextra -I Source tests/dsp_test.cpp -o JavryVariMuDspTest
./JavryVariMuDspTest          # 153 checks, ~60 s
```

or with CMake: `cmake -B build -DJAVRY_VARI_MU_BUILD_TESTS=ON && cmake --build build --target JavryVariMuDspTest`.

Highlights (see the test output for all 153 checks):

| Check | Result |
|---|---|
| half-band FIR | DC gain 1.0, symmetry exact, 0.25 cyc −6.02 dB, stop-band −107.5 dB |
| latency = impulse peak | 224 / 192 / 128 / 0 samples at 44.1–48 k / 88.2–96 k / 176.4–192 k / 352.8–384 k |
| BYPASS | bit-exact `out[n] = in[n − L]`, zero tolerance, NaN-sanitised |
| COMPRESS curve | soft knee 0.81 dB @ +6 dB, 1.54:1 (6–10 dB over) → 1.66:1 deep, GR 5.3 dB @ +18 dB |
| LIMIT curve | 4.2 dB @ +6 dB, 8.9–9.1:1 (STD) · 9.2:1 knee → 18.8:1 (18–30 dB over) → 27.4:1 deep (T-BAR) |
| STD vs T-BAR | ≤ 0.15 dB apart while GR ≤ 6 dB; +1.9 dB deeper at +40 dB over; THD 0.54 % → 0.79 %, H3/H2 0.22 → 0.38 at LIMIT −6 dBFS |
| ATTACK | 25/40/70 ms knobs → 21.3 / 36.0 / 65.6 ms (COMPRESS), 16.1 / 59.9 ms (LIMIT) |
| RECOVERY | 0.215 / 0.415 / 0.615 / 4.015 / 8.015 s (t63) |
| HP SC | −3.07 dB @ 100 Hz, −12.58 dB @ 50 Hz, 0.00 dB @ 1 kHz |
| LINK / L-R | linked: both channels same GR (L 3.73 / R 3.79 dB); unlinked: R 0.03 dB |
| M-S | round trip exact, pure Mid = L-R result, Side passes with the R controls |
| DRY/WET | 0 % bit-exact dry, 50 % = 0.5·(dry + wet) to 3e-8, 100 % full wet |
| harmonics | H2 > H3 > H4 > H5 > H6 taper, 7th+ suppressed, THD monotonic with drive (4 families) |
| aliasing (15 kHz → folded 3rd) | −156 … −190 dBc @ 44.1/48 k with 8× OS (−65 … −115 dBc without) |
| ISO 226 weighting | rms 0.40 dB / max 0.81 dB over 29 bands; AUTO GAIN restores ±0.1 dB |
| DC / tolerance / safety | DC < 1.6e-7, DC offset −7e-10, L−R = +0.060 dB, hot input & NaN clean |
| GR = 0 texture | HF loss −0.68 dB @ 20 kHz (44.1/48/96 k spread 0.012 dB); H2 0.050 / 0.200 / 0.399 % @ −24/−12/−6 dBFS; 0 dBFS THD 3.74 %; 30 Hz −6 dBFS gain −0.07 dB (H3 3.9 % kept) |

## UI (`Source/PluginEditor.*`, `Resources/panel_bg.png`)

* Native design grid **1408 × 704** (2:1, 2U), default window 704 × 352, resizable 480 × 240 …
  2112 × 1056 with a locked aspect ratio; all drawing/hit-tests are in design coordinates.
* `Resources/panel_bg.png` — static photo-real faceplate, retouched from the dark-navy 2U photo
  (`Resources/source_photo_dark_navy.jpg`): rack slots, screws, silver **Jasonpark** (Lobster)
  / **VARI-MU LIMITER COMPRESSOR**, two back-lit ivory VU dials with the clean **0–16 dB**
  gain-reduction scale (ticks every 0.5 dB, brown 12–16 dB zone, 0 at +58° / 16 at −58°,
  "Javry" script, "GAIN REDUCTION dB", "VU", pivot hub dome), charcoal plate with legends
  (fixed `8` recovery step, fixed `HP SC - 100 Hz`), knurled knob bodies, empty toggle slots
  and LED sockets, silver portrait emblem (`Resources/face_emblem_*.png`) under the left meter
  and signature (`Resources/signature_jasonpark_*.png`) under the right meter.
* Editor draws live: analog needles (VU ballistics from the DSP, 60 Hz, angle = 58° − GR·7.25°),
  knob pointers with value read-outs, chrome toggle balls + soft LEDs.
* Rebuild the faceplate + preview: `python3 tools/build_panel.py` (needs Pillow, numpy, opencv).
* Preview: `downloads/javry_vari_mu_preview.png` (2816 × 1408, 2×).

## Build

* Windows x64 (GitHub Actions, `windows-latest`): `ci/build_windows.ps1` → `dist/Javry_Vari_Mu_VST3_Windows_x64.zip`
* macOS Universal VST3 + AU (`macos-latest`): `bash ci/build_macos.sh` → `dist/Javry_Vari_Mu_VST3_AU_macOS_Universal.zip`
* Local Windows: `build_vst3.bat`
* JUCE 8.0.4 via FetchContent, C++20, Release. Workflow drafts: `drafts/javry-vari-mu-workflow/`
  (`.github/` is git-ignored in this repo; copy the yml from the draft when pushing).
* Recommended GitHub repository name: **`Javry-Vari-Mu`**
