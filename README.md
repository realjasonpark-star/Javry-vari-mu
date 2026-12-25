# Javry Vari-Mu v1.1.0

**Dedicated M-S mastering variable-bias (vari-mu) tube compressor — VST3 (Windows x64) · VST3 + AU (macOS Universal)**  
JasonPark Audio · FeelGhood Music · Javry series (`Javry Vari-Mu` VM-1)

A clean-room, circuit-equation model of the classic remote-cut-off tube compressor
(6386 / 5670 standard · 6BA6 × 4 T-Bar), dressed as a **2U dark-navy brushed-steel rack
faceplate**: two 70 % warm back-lit ivory VU **gain-reduction** meters (left **Mid**, right
**Side**), an expanded charcoal centre plate with ten CNC satin-titanium knobs, and one row of
four metal toggles — silver **Jasonpark** (Lobster) logo + **VARI-MU M-S COMPRESSOR**.

## v1.1.0 — M-S mastering

* **Dedicated M-S signal path (always on, no L-R / M-S switch)**
  input L/R → **Mid = (L+R)/2** on the Left path, **Side = (L-R)/2** on the Right path →
  independent (LINK off) or stereo-linked (LINK on) compression → **L = Mid+Side, R = Mid−Side**.
  Mid knobs: `MID RECOVERY`, `MID OUTPUT`, `MID THRESHOLD`, `MID ATTACK`.
  Side knobs: `SIDE OUTPUT`, `SIDE RECOVERY`, `SIDE ATTACK`, `SIDE THRESHOLD`.
* **VU meters = Mid GR / Side GR (dB)**, pure gain reduction: the needle rests at **0.000 dB**
  with no signal, below threshold, in BYPASS, and after the release has decayed.
* **COMPRESS only** (COMPRESS / LIMIT switch removed) and **AUTO GAIN removed**
  (ISO 226 loudness servo removed; output drops by the gain reduction — classic balance).
* Four toggles: **LINK** · **HP SC - 100 Hz** · **STD / T-BAR** · **BYPASS**.

## Controls

| Control | Range | Notes |
|---|---|---|
| **DUAL INPUT** | 0 … +12 dB | input drive into the tube stage (also drives the Class-A glue) |
| **MID / SIDE THRESHOLD** | −40 … +6 dBFS (RMS) | side-chain threshold per M/S path |
| **MID / SIDE ATTACK** | 25 … 70 ms | slow tube attack, continuous |
| **MID / SIDE RECOVERY** | 0.2 / 0.4 / 0.6 / 4 / 8 s | 5-step release |
| **MID / SIDE OUTPUT** | −12 … +24 dB | M/S makeup gain (M/S tolerance ±0.03 dB) |
| **DRY / WET** | 0 … 100 % | parallel compression (L/R dry mix against M-S decoded wet) |
| **LINK** | toggle | shared detector (max of Mid/Side) and shared GR; Mid timing (attack/recovery) |
| **HP SC - 100 Hz** | toggle | 100 Hz 2nd-order (−3.01 dB @ 100 Hz, −12.3 dB @ 50 Hz) side-chain high-pass |
| **STD / T-BAR** | toggle | 5670 standard pair vs 6BA6 × 4 T-Bar array — identical ≤ 6 dB GR, divergent above |
| **BYPASS** | toggle | hard-wire bypass: bit-exact delayed dry, zero analog tolerance |

## DSP chain (`Source/JavryVariMuDsp.h`, juce-free, 64-bit `double`)

```
input L/R -> M-S encode: Mid (L path) = (L + R) / 2,  Side (R path) = (L - R) / 2
          -> input nickel transformer (8 Hz HP, 4 Hz leaky flux with partial self-consistency,
             flux saturation + hysteresis, first-order nickel HF loss shelf)
          -> vari-mu tube gain cell  y = 2/k * (F(b) - F(b - k x)),  F = softplus,
             k = 0.045 at GR = 0 (Class-A even-order warmth) relaxing to 0.025 as the tube is biased back
             sigma(b) = 1/(1 + e^-b),  2 sigma = 10^(-GR/20)      (feedback bias from the detector)
          -> Javry Class-A glue shaper (C3 smooth-knee 6-harmonic soft saturator, H2>H3>H4>H5>H6)
          -> output nickel transformer (same model + HF loss shelf)
          -> 2.5 Hz DC blocker -> M/S ±0.03 dB tolerance -> M-S decode: L = Mid + Side, R = Mid - Side
          -> DRY/WET (no AUTO GAIN)
```

* **GR = 0 always-on analog texture** (unchanged from v1.0):
  * **nickel-core HF loss** — first-order shelf in each transformer (bilinear at the internal rate,
    corner 50 kHz, depth 0.365): −0.18 dB @ 10 kHz, −0.40 dB @ 15 kHz, **−0.68 dB @ 20 kHz**, −0.81 dB @ 22 kHz;
    44.1 / 48 / 96 kHz hosts within 0.012 dB (20 kHz).
  * **low-level even-order tube warmth** — 1 kHz STD **H2 0.050 % @ −24 dBFS, 0.200 % @ −12 dBFS,
    0.398 % @ −6 dBFS**, 0 dBFS THD 3.74 % (soft Class-A rounding only, peak 1.41, DC < 5e-9).
  * **LF flux boost suppressed** — **30 Hz gain −0.58 dB @ −12 dBFS, −0.07 dB @ −6 dBFS,
    +0.89 dB @ 0 dBFS**, iron saturation harmonics kept (H3 3.92 % @ 30 Hz, 5.90 % @ 50 Hz,
    3.89 % @ 100 Hz at −6 dBFS); 50/100 Hz flat ±0.25 dB.
* **8× oversampling**: linear-phase half-band FIR (Kaiser β = 10.5, 257 taps, stop-band
  ≤ −107.5 dB from 0.273 cyc/sample, pass-band ripple 0.00003 dB to 0.227 cyc/sample).
  Host 44.1/48 k → 8×, 88.2/96 k → 4×, 176.4/192 k → 2×, 352.8/384 k → 1×.
* **Feedback side-chain detector** (per M/S channel): 12AL5-style soft rectifier (contact potential
  0.01 + thermal knee, −80 dBFS silence gate so silence reads exactly 0) → 2 ms fast RMS →
  6 ms level smoothing → dBFS (calibrated: a sine of amplitude A reads `20 log10(A/√2)`).
* **Control law** (u = level above threshold): `COMPRESS slope = smoothstep(u/8)·(0.5 + 0.012u)`;
  tube shaping identical ≤ 6 dB and `STD: 6 + 0.55e + 0.45·12(1 − e^(−e/12))`,
  `T-BAR: 6 + 2.40e − 1.40·18(1 − e^(−e/18))` above. GR capped at 40 dB.
* **Timing**: GR smoothing `tau_eff = tau·(1 + slope(u*))` with `u* = u − (target − GR)/(1 + slope(u))`
  → closed-loop time constant follows the ATTACK / RECOVERY knob.
* **Glue shaper drive**: `D = 10^((g0 + (1+β)·GR)/20)`, capped by the peak-equivalent level
  (`STD: g0 3.0 dB, β 0.28, P ≤ 2.05` · `T-BAR: g0 3.2 dB, β 0.30, P ≤ 1.85`).
* **Latency**: 224 / 192 / 128 / 0 host samples (8× / 4× / 2× / 1×), reported with
  `setLatencySamples`; no allocation, no locks in `processBlock`.
* **Safety**: NaN/Inf/denormal guards, bounded GR, mono & stereo buses.

## Verification (`tests/dsp_test.cpp`, no JUCE)

```
zig c++ -std=c++20 -O2 -Wall -Wextra -I Source tests/dsp_test.cpp -o JavryVariMuDspTest
./JavryVariMuDspTest          # 137 checks, 0 failed, 0 warnings
```

or with CMake: `cmake -B build -DJAVRY_VARI_MU_BUILD_TESTS=ON && cmake --build build --target JavryVariMuDspTest`.
Full log: `tests/dsp_test_result.txt`.

Highlights (see the test output for all 137 checks):

| Check | Result |
|---|---|
| half-band FIR | DC gain 1.0, symmetry exact, 0.25 cyc −6.02 dB, stop-band −107.5 dB |
| latency = impulse peak | 224 / 192 / 128 / 0 samples at 44.1–48 k / 88.2–96 k / 176.4–192 k / 352.8–384 k |
| BYPASS | bit-exact `out[n] = in[n − L]`, zero tolerance, NaN-sanitised, GR meters 0.000 dB |
| COMPRESS curve | soft knee 0.14 dB @ +3 dB, 0.81 dB @ +6 dB, 1.54:1 (6–10 dB over) → 1.66:1 deep, GR 5.28 dB @ +18 dB |
| STD vs T-BAR | ≤ 0.15 dB apart while GR ≤ 6 dB (max 0.006); +1.84 dB deeper at +40 dB over; more odd bite (H3/H2 0.551 → 0.595 at −2 dBFS) |
| ATTACK | 25/40/70 ms knobs → 21.3 / 36.0 / 65.6 ms closed loop |
| RECOVERY | 0.215 / 0.415 / 0.615 / 4.015 / 8.015 s (t63) |
| HP SC | −3.07 dB @ 100 Hz, −12.58 dB @ 50 Hz, 0.00 dB @ 1 kHz |
| M-S matrix | DRY encode→decode bit-exact; pure Mid (L=R) → Mid path; pure Side (L=−R) → Side path |
| LINK on / off | on: shared GR, Mid meter == Side meter; off: Mid and Side compress independently, inactive meter reads 0.000 dB |
| GR meters | silence / below threshold / BYPASS / after release → exact 0.000 dB; −6 dBFS → 3.757 dB |
| DRY/WET | 0 % bit-exact dry, 50 % = 0.5·(dry + wet) to 3e-8, 100 % full wet |
| harmonics | H2 > H3 > H4 > H5 > H6 taper, 7th+ suppressed, THD monotonic with drive (STD & T-BAR) |
| aliasing (15 kHz → folded 3rd) | −157 … −172 dBc @ 44.1/48 k with 8× OS (46.7 … 62.8 dB suppression) |
| no AUTO GAIN | −6 dBFS in → out −9.73 dBFS (exactly GR below input) |
| DC / tolerance / safety | DC < 1.8e-8, DC offset 6e-10, Mid−Side = +0.060 dB, hot input & NaN clean, GR cap 40 dB |
| GR = 0 texture | HF loss −0.680 dB @ 20 kHz (44.1/48/96 k spread 0.012 dB); H2 0.050 / 0.200 / 0.398 % @ −24/−12/−6 dBFS; 0 dBFS THD 3.74 %; 30 Hz −6 dBFS gain −0.07 dB (H3 3.92 % kept) |

## UI (`Source/PluginEditor.*`, `Resources/panel_bg.png`)

* Native design grid **1408 × 704** (2:1, 2U), default window 704 × 352, resizable 480 × 240 …
  2112 × 1056 with a locked aspect ratio; all drawing/hit-tests are in design coordinates.
* `Resources/panel_bg.png` — static photo-real faceplate (built by `tools/build_panel.py` v1.1,
  identical to the approved `downloads/javry_vari_mu_ms_preview_v2.png` design):
  * silver **Jasonpark** Lobster emblem 58 px (×1.18) + **VARI-MU M-S COMPRESSOR** 16 px;
  * two 70 % VU meters (293.5 × 234 / 294.5 × 234 design px) with warm lamp glow, paper grain,
    inner shadow, 0–16 dB dial (0 at +58° / 16 at −58°), pivot hub dome, silver **Mid** / **Side**
    Lobster labels (no portrait / signature);
  * expanded centre plate 736 × 582 (x 336–1072, y 86–668) with ticks, titles, range captions,
    recovery step labels, ten **CNC satin-titanium knob bodies** (d = 92, concentric lathe grooves,
    chamfer rim, 72-tooth knurled skirt, upper-left key light; pointers erased), four empty toggle
    slot recesses, LED sockets, rule line and 4 plate screws.
* Editor draws live at 60 Hz: analog needles (left Mid GR, right Side GR; 0.70 × source geometry:
  pivots 177.05 / 1231.30, y 369.65; angle = 58° − GR·7.25°), glass gloss over the needles,
  engraved silver knob pointers (shadow + dark keyline + bright core + highlight + centre boss),
  18 px value read-outs at y 320 / 566, chrome toggle balls (Ø 19, ±23 px) + soft LED glow
  (LED y 601, slot y 644).
* Rebuild the faceplate + preview: `python3 tools/build_panel.py` (needs Pillow, numpy, opencv).
  Outputs `Resources/panel_bg.png` (1408 × 704), `downloads/javry_vari_mu_preview.png`
  (2816 × 1408, 2×) and QA crops under `tmp/varimu_ms_preview/qa_build/`.
* Preview: `downloads/javry_vari_mu_preview.png` (v1.1 final, pixel-identical to the approved
  `downloads/javry_vari_mu_ms_preview_v2.png`).

## Build

* Windows x64 (GitHub Actions, `windows-latest`): `ci/build_windows.ps1` → `dist/Javry_Vari_Mu_VST3_Windows_x64.zip`
* macOS Universal VST3 + AU (`macos-latest`): `bash ci/build_macos.sh` → `dist/Javry_Vari_Mu_VST3_AU_macOS_Universal.zip`
* Local Windows: `build_vst3.bat`
* JUCE 8.0.4 via FetchContent, C++20, Release. `.github/workflows/build-vst3.yml` is committed
  on `main` (tracked; `.gitignore` still lists `.github/` for local drafts).
* CMake project version / plugin version: **1.1.0**.
