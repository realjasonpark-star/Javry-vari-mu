# Javry Vari-Mu v1.1.0 (UI v1.2 — 830 × 352 spacious layout)

**Dedicated M-S mastering variable-bias (vari-mu) tube compressor — VST3 (Windows x64) · VST3 + AU (macOS Universal)**  
JasonPark Audio · FeelGhood Music · Javry series (`Javry Vari-Mu` VM-1)

A clean-room, circuit-equation model of the classic remote-cut-off tube compressor
(6386 / 5670 standard · 6BA6 × 4 T-Bar), dressed as a **dark-navy brushed-steel rack
faceplate** (v1.2: 830 × 352 window, 1660 × 704 design grid, centred layout): two 70 % warm
back-lit ivory VU **gain-reduction** meters (left **Mid**, right **Side**), an expanded charcoal
centre plate with ten CNC satin-titanium knobs, and one row of four metal toggles — silver
**Jasonpark** (Lobster) logo + **VARI-MU M-S COMPRESSOR**.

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

## UI (`Source/PluginEditor.*`, `Resources/panel_bg.png`) — v1.2 spacious 830 × 352 layout

**v1.2 spacious pass** (user: "그리고 vari-mu 의 ui도 가로크기를 이것과 같게 맞추고 배치를 중앙중심으로
그대로 이동" — same 830 px window width as Javry Opto v1.2) — `Resources/panel_bg.png` is rebuilt
by `tools/build_panel_v12.py`:

* **design grid 1408 × 704 → 1660 × 704** (+252 design px, +126 per side); window opens at
  **830 × 352 px**, aspect locked 1660 : 704, resizable 566 × 240 … 2490 × 1056.
* every element keeps its v1.1 size and relative spacing and simply **moves +126 design px in x**
  (old centre 704 → new centre 830); NO horizontal stretch of any element:

| Element | v1.1 (1408 grid) | v1.2 (1660 grid) |
|---|---|---|
| centre plate 736 × 582 | x 336–1072, y 86–668 | **x 462–1198, y 86–668** |
| knob columns (spacing 138) | 428 / 566 / 704 / 842 / 980 | **554 / 692 / 830 / 968 / 1106** |
| knob rows / value read-outs | cy 228 / 472 · y 320 / 566 | unchanged |
| toggle row (spacing 170, centred on 830) | 448 / 618 / 788 / 958 | **575 / 745 / 915 / 1085** (slot y 644, LED y 601) |
| rule line | x 372–1036, y 589 | **x 498–1162, y 589** |
| plate screws | (351 / 1057, 101 / 653) | **(477 / 1183, 101 / 653)** |
| VU tile centres / tile boxes | 174 / 1234 · (27.25–320.75) / (1086.75–1381.25) | **300 / 1360 · (153.25–446.75) / (1212.75–1507.25)** |
| VU pivots / glass | 177.05 / 1231.30 · x 48.25–305.85 / 1102.15–1360.45 | **303.05 / 1357.30 · x 174.25–431.85 / 1228.15–1486.45** (y unchanged) |
| header logo / caption centre | 704 | **830** |
| rack-ear slots (chassis) | photo ends | left kept, right **+252** → 1572–1640 (mirrors left 20–88) |

* chassis widening (`widen_paint()` in `tools/build_panel_v12.py`): the clean v1.1 chassis (old meters,
  old charcoal plate and watermark erased, header erased — 1408 grid) is widened to 1660 by splicing
  a **252 px band at old x 704..956**: left [0, 704) stays, right [704, 1408) moves to [956, 1660).
  Low frequency = normalised-convolution diffusion of the flanking paint + boundary tone correction;
  high frequency = a row-coherent clean donor slab (old x 150..402, same rows → top/bottom border,
  bevel and brush streaks line up) whose grain amplitude follows the real paint on both sides; both
  joins are smoothstep cross-faded over 30 px. **No stretch, no tile seam.** The splice band lies
  under the centre plate except for the thin top / bottom chassis strips.
* erased chassis paint (old meter / plate areas, header, splice band) is rebuilt with a cross-faded
  **quilt of clean photo grain donors** (below-meter paint + top band) instead of the v1.1 26 px
  repeating tile, so the exposed left / right margins show no repeating scratch motif.
* build-time audits (`tmp/varimu_v12/qa/layout_audit.txt`):
  * centre: plate, knob columns, toggle group, VU tile centres, plate screws, rule line and header all
    830.00 (VU tile bbox 830.25 — the two source housings differ by 1 px, inherited from v1.1);
  * overlaps 0: tile↔plate gap 15.25 / 14.75 px, chassis edge→tile 153.25 / 152.75 px, ear-slot→tile
    174 / 188 px, caption→plate 4 px, toggle ink span 502–1158 inside the plate;
  * splice seam: join columns' mean |dI/dx| 1.276 / 1.277 (L−1 1.493 / R+1 1.493) vs median 1.333, p95
    1.883; band grain std 5.08 vs neighbours 5.45 / 5.84; bottom-strip joins 0.955 / 1.306 vs local
    median 1.231 / 0.998 (no vertical edge);
  * editor ↔ builder 1:1 sync: every constant in `PluginEditor.h/.cpp` parsed and compared (0 mismatches).
* Editor draws live at 60 Hz: analog needles (left Mid GR, right Side GR; 0.70 × source geometry:
  pivots 303.05 / 1357.30, y 369.65; angle = 58° − GR·7.25°), glass gloss over the needles,
  engraved silver knob pointers (shadow + dark keyline + bright core + highlight + centre boss),
  18 px value read-outs at y 320 / 566, chrome toggle balls (Ø 19, ±23 px) + soft LED glow
  (LED y 601, slot y 644).
* Rebuild the faceplate + preview: `python3 tools/build_panel_v12.py` (needs Pillow, numpy, opencv).
  Outputs `Resources/panel_bg.png` (1660 × 704), `downloads/javry_vari_mu_v12_preview_830.png`
  (3320 × 1408, 2×) and QA crops under `tmp/varimu_v12/qa/`. `--audit` prints the geometry audits only.
* Preview: `downloads/javry_vari_mu_v12_preview_830.png` (v1.2 spacious layout); the v1.1 preview
  `downloads/javry_vari_mu_preview.png` stays for comparison.
* v1.1 builder `tools/build_panel.py` and its notes stay as the 1408-grid history:
  * silver **Jasonpark** Lobster emblem 58 px (×1.18) + **VARI-MU M-S COMPRESSOR** 16 px;
  * two 70 % VU meters (293.5 × 234 / 294.5 × 234 design px) with warm lamp glow, paper grain,
    inner shadow, 0–16 dB dial (0 at +58° / 16 at −58°), pivot hub dome, silver **Mid** / **Side**
    Lobster labels (no portrait / signature);
  * expanded centre plate 736 × 582 with ticks, titles, range captions, recovery step labels, ten
    **CNC satin-titanium knob bodies** (d = 92; pointers erased), four empty toggle slot recesses,
    LED sockets, rule line and 4 plate screws.
  * design grid 1408 × 704 (2:1), default window 704 × 352, resizable 480 × 240 … 2112 × 1056.
* DSP / processor sources are untouched by v1.2.

## Build

* Windows x64 (GitHub Actions, `windows-latest`): `ci/build_windows.ps1` → `dist/Javry_Vari_Mu_VST3_Windows_x64.zip`
* macOS Universal VST3 + AU (`macos-latest`): `bash ci/build_macos.sh` → `dist/Javry_Vari_Mu_VST3_AU_macOS_Universal.zip`
* Local Windows: `build_vst3.bat`
* JUCE 8.0.4 via FetchContent, C++20, Release. `.github/workflows/build-vst3.yml` is committed
  on `main` (tracked; `.gitignore` still lists `.github/` for local drafts).
* CMake project version / plugin version: **1.1.0**.
