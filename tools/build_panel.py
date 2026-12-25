#!/usr/bin/env python3
"""Javry Vari-Mu v1.1 (M-S mastering) - faceplate builder + live preview renderer.

Run from anywhere:  python3 scratch/vst3-javry-vari-mu/tools/build_panel.py
Needs: Pillow, numpy, opencv-python (cv2).

v1.1 = the approved M-S mastering design (downloads/javry_vari_mu_ms_preview_v2.png):
  * dedicated M-S compressor (always M-S), COMPRESS only, no AUTO GAIN;
  * header: silver Lobster "Jasonpark" 58 px (x1.18 stretch) + 16 px
    "VARI-MU M-S COMPRESSOR";
  * left / right 70 % VU meters (GR 0..16 dB, Mid / Side), warm lamp glow, paper
    grain, tapered needle, pivot cap, glass gloss, "Mid" / "Side" silver labels;
  * expanded centre plate 736 x 582 with ten CNC satin-titanium knobs (d=92,
    concentric lathe grooves, chamfer rim, 72-tooth knurled skirt, upper-left key
    light, engraved silver pointer); big 18 px value read-outs;
  * one row of four large toggles: LINK | HP SC - 100 Hz | STD / T-BAR | BYPASS
    (chrome ball + LED glow).

Outputs
  Resources/panel_bg.png                 static faceplate 1408 x 704 RGB (no live
                                         elements: knob pointers, value read-outs,
                                         toggle balls, LEDs, needles, glass gloss
                                         are all drawn by PluginEditor.cpp)
  downloads/javry_vari_mu_preview.png    v1.1 preview with the live elements (2816 x 1408)
  tmp/varimu_ms_preview/qa_build/*.png   QA crops + 1x preview
  tmp/varimu_ms_preview/work_build/*     intermediate build steps

Working canvas S = 2 (2816 x 1408); every coordinate below is in design px (1408 x 704)
and mirrors Source/PluginEditor.h exactly (knob centres, toggle slots, meter pivot,
dial angles, needle geometry, gloss profile).
"""
import math
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 2                       # working px per design px
W, H = 1408, 704
HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.abspath(os.path.join(HERE, '..', 'Resources'))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
SRC = f'{RES}/source_photo_dark_navy.jpg'                         # original 2U photo (1408 x 704)
OUT_BG = f'{RES}/panel_bg.png'                                     # static faceplate (1408 x 704)
OUT_2X = f'{ROOT}/tmp/varimu_ms_preview/panel_bg_v11_2x.png'       # static faceplate 2x
OUT_PREVIEW = f'{ROOT}/downloads/javry_vari_mu_preview.png'        # v1.1 live preview (2816 x 1408)
QA = f'{ROOT}/tmp/varimu_ms_preview/qa_build'
WORK = f'{ROOT}/tmp/varimu_ms_preview/work_build'

F_LOBSTER = f'{RES}/fonts/Lobster-Regular.ttf'
F_SANS = '/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf'
F_SANSB = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'

K = 4                       # supersample px per design px for the vector / knob layer

# ================================================================== source VU meter geometry (design px, before 70 % tile)
METER_L = dict(x0=54.0, y0=112.0, x1=422.0, y1=294.5, cx=238.0, py=291.0)
METER_R = dict(x0=985.0, y0=112.0, x1=1354.0, y1=294.5, cx=1169.5, py=291.0)
DIAL_R = 143.0
DIAL_HALF_DEG = 58.0
DIAL_MAX_DB = 16.0

# ================================================================== layout geometry (design px) - mirrors PluginEditor.h
PLATE = (336.0, 86.0, 1072.0, 668.0)          # x0, y0, x1, y1
PLATE_R = 5.0
COLS = [428.0, 566.0, 704.0, 842.0, 980.0]    # knob columns (spacing 138)
KNOB_R = 46.0                                 # knob body radius
TICK_IN = KNOB_R + 4.0
TICK_OUT = KNOB_R + 13.5
TICK_OUT_MAJ = KNOB_R + 17.0
STEP_LABEL_R = 78.0

ROW1_CY = 228.0
ROW2_CY = 472.0
TITLE_Y = {1: 116.0, 2: 366.0}
SUB_Y = {1: 134.5, 2: 385.0}
VALUE_Y = {1: 320.0, 2: 566.0}

F_TITLE = 16.8
TRACK_TITLE = -0.3
F_SUB = 14.5
F_VALUE = 18.0
F_STEP = 16.5

RULE_Y = 589.0
TOG_COLS = [448.0, 618.0, 788.0, 958.0]
TOG_LED_Y = 601.0
TOG_TITLE_Y = 619.0
TOG_SLOT_Y = 644.0
TOG_HALF_W = 30.0
TOG_HALF_H = 11.0
TOG_BALL_R = 9.5
TOG_BALL_DX = 23.0
F_TOG_TITLE = 17.0
F_TOG_LBL = 14.5

SCREWS = [(351.0, 101.0), (1057.0, 101.0), (351.0, 653.0), (1057.0, 653.0)]
SCREW_R = 7.2

METER_L_CROP = (24.0, 91.5, 443.5, 425.5)     # housing bbox in the source photo (design px)
METER_R_CROP = (963.0, 91.5, 1384.0, 425.5)
METER_SCALE = 0.70
METER_CX = (174.0, 1234.0)
METER_TOP = 230.0
LABEL_CY = 490.0
F_LOGO = 28.0
PREVIEW_NEEDLES = [3.2, 2.4]                  # Mid GR, Side GR shown in the preview state

# header (design px)
HEAD_X0, HEAD_X1 = 538.0, 868.0
HEAD_Y0, HEAD_Y1 = 18.0, 84.5
LOGO_SIZE = 58.0
LOGO_STRETCH = 1.18
LOGO_TOP = 7.0
CAP_SIZE = 16.0
CAP_TRACK = 2.0
CAP_CY = 74.0

COL_TITLE = (233, 234, 242)
COL_SUB = (203, 206, 218)
COL_VALUE = (241, 241, 247)
COL_STEP = (224, 226, 235)
COL_TOG_TITLE = (225, 227, 236)
COL_TOG_LBL = (205, 208, 220)
COL_TICK = (236, 237, 244)

# knob states: (id, col, row, kind, t_or_index, value text)
KNOBS = [
    ('midRecovery', 0, 1, 'disc', 2, '0.6 s'),
    ('midOutput',   1, 1, 'cont', (0.0 + 12.0) / 36.0, '0.0 dB'),
    ('dualInput',   2, 1, 'cont', 3.0 / 12.0, '+3.0 dB'),
    ('sideOutput',  3, 1, 'cont', (0.0 + 12.0) / 36.0, '0.0 dB'),
    ('sideRecovery', 4, 1, 'disc', 3, '4 s'),
    ('midThresh',   0, 2, 'cont', (-10.0 + 40.0) / 46.0, '-10.0 dB'),
    ('midAttack',   1, 2, 'cont', (30.0 - 25.0) / 45.0, '30 ms'),
    ('dryWet',      2, 2, 'cont', 1.0, '100 %'),
    ('sideAttack',  3, 2, 'cont', (50.0 - 25.0) / 45.0, '50 ms'),
    ('sideThresh',  4, 2, 'cont', (-16.0 + 40.0) / 46.0, '-16.0 dB'),
]
ROW_TITLES = {
    1: ['MID RECOVERY', 'MID OUTPUT', 'DUAL INPUT', 'SIDE OUTPUT', 'SIDE RECOVERY'],
    2: ['MID THRESHOLD', 'MID ATTACK', 'DRY / WET', 'SIDE ATTACK', 'SIDE THRESHOLD'],
}
ROW_SUBS = {
    1: [None, '-12...+24 dB', '0...+12 dB', '-12...+24 dB', None],
    2: ['-40...+6 dB', '25 - 70 ms', '0 - 100 %', '25 - 70 ms', '-40...+6 dB'],
}
RECOVERY_LABELS = [('0.2', -135.0), ('0.4', -63.0), ('0.6', 0.0), ('4', 63.0), ('8', 135.0)]

# toggles: (id, title, left label, right label, preview state_on(bool), led argb)
TOGGLES = [
    ('link',   'LINK',             'OFF', 'ON',    True,  0xff7df0c0),
    ('hpSc',   'HP SC - 100 Hz',   'OFF', 'ON',    True,  0xffffc76b),
    ('tbar',   'STD / T-BAR',      'STD', 'T-BAR', False, 0xffffa06e),
    ('bypass', 'BYPASS',           'OFF', 'ON',    False, 0xffff5c4a),
]

LAYER_BOX = (328.0, 78.0, 1080.0, 676.0)      # 4x vector layer region

def dial_angle(gr):
    """deg, 0 = up, positive clockwise.  0 dB -> +58 deg (right), 16 dB -> -58 deg (left)."""
    return DIAL_HALF_DEG - gr * (2.0 * DIAL_HALF_DEG / DIAL_MAX_DB)


def arc_pt(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def lum_of(a):
    return a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114


def load_canvas():
    im = Image.open(SRC).convert('RGB')
    assert im.size == (W, H), im.size
    return np.asarray(im.resize((W * S, H * S), Image.LANCZOS)).astype(np.float32)


def _paper_grain(h, w, seed, amp=1.3, row_amp=0.5, fiber_amp=0.7):
    """Vintage ivory paper grain: fine per-pixel noise + faint horizontal fibre streaks."""
    rng = np.random.default_rng(seed)
    g = rng.normal(0.0, amp, (h, w, 1)).astype(np.float32)
    g += rng.normal(0.0, row_amp, (h, 1, 1)).astype(np.float32)
    fib = rng.normal(0.0, 1.0, (h, w)).astype(np.float32)
    fib = cv2.GaussianBlur(fib, (0, 0), sigmaX=3.2, sigmaY=0.0)
    g += (fiber_amp * fib)[..., None]
    return g


def rebuild_glass_face(arr, m, seed=11):
    """Rebuild the VU meter glass interior from the photo's own lighting so that the old
    (AI-photo) dial marks disappear while the authentic warm lamp glow, glass bevel and
    corner vignette stay:
      1. ink mask of every old printed mark (morphological background + darkness),
         dilated and feathered -> alpha;
      2. lighting sheet = coarse-grid median of the clean pixels, bicubic-upsampled
         (keeps the top-centre amber lamp hot-spot, the darker top corners and the
         bottom-of-card shading);
      3. filled areas get lighting sheet + ivory paper grain (matched to the photo);
      4. extra bezel inner shadow (AO), corner vignette and a soft amber lamp bloom
         are layered on top for depth."""
    x0, y0, x1, y1 = m['x0'], m['y0'], m['x1'], m['y1']
    ins = 0.4
    X0, Y0 = int(round((x0 + ins) * S)), int(round((y0 + ins) * S))
    X1, Y1 = int(round((x1 + ins) * S)), int(round((y1 + ins) * S))
    w, h = X1 - X0, Y1 - Y0
    reg = arr[Y0:Y1, X0:X1].astype(np.float32).copy()

    # ---- 1. ink mask of the old dial (numbers, ticks, arc, brown zone, script,
    #         captions, needle, hub) + the bottom card band (rebuilt clean) ----------
    lum = lum_of(reg)
    lum8 = np.clip(lum, 0, 255).astype(np.uint8)
    bg = cv2.morphologyEx(lum8, cv2.MORPH_CLOSE,
                          cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (45, 45))).astype(np.float32)
    bg = cv2.GaussianBlur(bg, (0, 0), 4)
    ink = (lum < bg - 20.0) | (lum < 100.0)
    ix0, ix1 = int(2.4 * S), w - int(2.4 * S)
    iy0 = int(2.2 * S)
    keep_top = int((135.0 - y0) * S)               # above this: pure lamp glow from the photo
    ink[:max(keep_top, iy0), :] = False
    ink[:, :ix0] = False
    ink[:, ix1:] = False
    by0 = int(round((287.0 - y0) * S))
    band = np.zeros_like(ink)
    band[by0:, ix0:ix1] = True                     # old rule line + hub foot -> clean card
    ink |= band
    mask = cv2.dilate(ink.astype(np.uint8),
                      cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (int(6.0 * S) | 1, int(6.0 * S) | 1))) > 0
    mask[:max(keep_top, iy0), :] = False

    # ---- 2. lighting sheet: coarse grid median of the clean (non-ink) pixels --------
    GW, GH = 40, 25
    light = np.zeros((GH, GW, 3), np.float32)
    have = np.zeros((GH, GW), bool)
    for gy in range(GH):
        ya, yb = int(gy * h / GH), int((gy + 1) * h / GH)
        for gx in range(GW):
            xa, xb = int(gx * w / GW), int((gx + 1) * w / GW)
            cell = reg[ya:yb, xa:xb]
            cm = ~mask[ya:yb, xa:xb]
            pix = cell[cm]
            if len(pix) > 24:
                l = pix @ np.array([0.299, 0.587, 0.114], np.float32)
                sel = pix[l >= np.percentile(l, 55)]
                light[gy, gx] = np.median(sel, axis=0)
                have[gy, gx] = True
    for _ in range(8):
        for gy in range(GH):
            for gx in range(GW):
                if not have[gy, gx]:
                    nb = []
                    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        y2, x2 = gy + dy, gx + dx
                        if 0 <= y2 < GH and 0 <= x2 < GW and have[y2, x2]:
                            nb.append(light[y2, x2])
                    if nb:
                        light[gy, gx] = np.mean(nb, axis=0)
                        have[gy, gx] = True
    sheet = cv2.resize(light, (w, h), interpolation=cv2.INTER_CUBIC)
    sheet = cv2.GaussianBlur(sheet, (0, 0), 10)

    # ---- 3. composite: photo pixels kept outside the ink mask, sheet + grain inside --
    a = cv2.GaussianBlur(mask.astype(np.float32), (0, 0), 2.4)
    a = np.clip(a * 1.9, 0, 1)[..., None]
    grain = _paper_grain(h, w, seed + 5, amp=1.30, row_amp=0.45, fiber_amp=0.55)
    out = reg * (1 - a) + (sheet + grain) * a

    # ---- 4. depth: bezel inner shadow (AO), corner vignette, lamp bloom, ivory grain --
    yy = ((np.arange(h, dtype=np.float32) + 0.5) / h)[:, None]
    xx = ((np.arange(w, dtype=np.float32) + 0.5) / w)[None, :]
    d_side = np.minimum(xx, 1 - xx) * (w / S)        # design px from left/right glass edge
    d_top = yy * (h / S)
    d_bot = (1 - yy) * (h / S)
    d_cor = np.sqrt(d_side ** 2 + np.minimum(d_top, d_bot) ** 2)
    shade = (0.90 + 0.10 * np.clip(d_side / 11.0, 0, 1) ** 0.70)          # side bezel AO
    shade = shade * (0.90 + 0.10 * np.clip(d_top / 7.0, 0, 1) ** 0.85)    # top bezel AO
    shade = shade * (0.93 + 0.07 * np.clip(d_bot / 5.0, 0, 1))            # bottom edge shadow
    shade = shade * (1.0 - 0.16 * np.exp(-(d_cor / 15.0) ** 2))           # corner AO
    shade = shade * (1.0 - 0.045 * (((xx - 0.5) * 2) ** 2 * 0.6 + ((yy - 0.5) * 2) ** 2 * 0.4))  # vignette
    out *= shade[..., None]

    # deep warm amber lamp bloom under the top bezel (hot core + wide amber halo)
    halo = np.exp(-((xx - 0.5) / 0.30) ** 2) * np.exp(-np.clip(d_top - 1.0, 0, None) / 30.0)
    core = np.exp(-((xx - 0.5) / 0.17) ** 2) * np.exp(-((d_top - 1.5) / 7.5) ** 2)
    out += halo[..., None] * np.array([14, 5, -7], np.float32)
    out += core[..., None] * np.array([20, 9, -10], np.float32)

    # extra fine grain everywhere so the filled areas match the photo paper texture
    out += _paper_grain(h, w, seed + 23, amp=0.75, row_amp=0.25, fiber_amp=0.35) * a

    arr[Y0:Y1, X0:X1] = np.clip(out, 0, 255)
    return arr


def _gloss_alpha(u):
    """Glass-cover diagonal specular sheen profile (u: 0 = top-left, 1 = bottom-right).
    Shared shape with PluginEditor.cpp (paintGlassGloss)."""
    a = 0.050 * np.exp(-((u - 0.355) / 0.048) ** 2)
    a = a + 0.030 * np.exp(-((u - 0.405) / 0.012) ** 2)
    a = a + 0.034 * np.exp(-((u - 0.745) / 0.032) ** 2)
    a = a + 0.016 * np.exp(-((u - 0.775) / 0.010) ** 2)
    return a


def draw_glass_gloss(img):
    """Very subtle glass-cover overlay drawn AFTER the needle: diagonal specular
    reflection bands + faint bottom reflection lines (mirrors PluginEditor.cpp)."""
    for m in (METER_L, METER_R):
        x0, y0, x1, y1 = m['x0'], m['y0'], m['x1'], m['y1']
        X0, Y0 = int(round((x0 + 0.6) * S)), int(round((y0 + 0.6) * S))
        X1, Y1 = int(round((x1 - 0.6) * S)), int(round((y1 - 0.6) * S))
        w, h = X1 - X0, Y1 - Y0
        yy = ((np.arange(h, dtype=np.float32) + 0.5) / h)[:, None]
        xx = ((np.arange(w, dtype=np.float32) + 0.5) / w)[None, :]
        u = 0.40 * xx + 0.60 * yy
        a = _gloss_alpha(u)
        # bottom reflection lines (very soft) just above the glass bottom edge
        d_bot = yy * (h / S)
        hd = h / S
        ends = 1.0 - 0.65 * ((2 * xx - 1) ** 2) ** 1.2
        a = a + 0.060 * np.exp(-((d_bot - (hd - 4.8)) / 1.05) ** 2) * ends
        a = a + 0.032 * np.exp(-((d_bot - (hd - 2.7)) / 0.75) ** 2) * ends
        lay = np.zeros((h, w, 4), np.float32)
        lay[..., 0] = 251
        lay[..., 1] = 252
        lay[..., 2] = 255
        lay[..., 3] = np.clip(a, 0, 0.30) * 255.0
        im = Image.fromarray(np.clip(lay, 0, 255).astype(np.uint8), 'RGBA')
        img.alpha_composite(im, (X0, Y0))
    return img


def draw_meter_dial(base_rgba, m, seed=11):
    """Draw the clean VU dial at 4x design supersampling (crisp anti-aliased ink):
    brown 12..16 dB zone, arc, long/medium/short tick hierarchy, 0..16 numerals,
    'Javry' script, 'GAIN REDUCTION dB', 'VU', dial-card bottom rule and the
    pivoting hub dome; ink gets a subtle vintage print mottling."""
    SS = 4                                           # supersample px per design px
    pad = 3.0
    rx0, ry0 = m['x0'] - pad, m['y0'] - pad
    rx1, ry1 = m['x1'] + pad, m['y1'] + pad
    wpx, hpx = int(round((rx1 - rx0) * SS)), int(round((ry1 - ry0) * SS))
    lay = Image.new('RGBA', (wpx, hpx), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)

    cx, py = m['cx'], m['py']
    R = DIAL_R
    INK = (46, 33, 18)
    INK_SOFT = (72, 55, 33)
    RED = (126, 56, 32)

    def P(r, gr):
        x, y = arc_pt(cx, py, r, dial_angle(gr))
        return ((x - rx0) * SS, (y - ry0) * SS)

    def A(r, deg):
        x, y = arc_pt(cx, py, r, deg)
        return ((x - rx0) * SS, (y - ry0) * SS)

    def font_at(path, px):
        return ImageFont.truetype(path, int(round(px * SS)))

    def stamp_ink(cx_d, cy_d, s, fnt, fill, spacing=0.0):
        """Draw text so the centre of its ink bbox lands on (cx_d, cy_d) design px."""
        tw, th = int(480 * SS), int(120 * SS)
        mk = Image.new('L', (tw, th), 0)
        md = ImageDraw.Draw(mk)
        asc, desc = fnt.getmetrics()
        wl = sum(fnt.getlength(ch) + spacing * SS for ch in s) - spacing * SS
        ccx = (tw - wl) / 2.0
        for ch in s:
            md.text((ccx, th / 2.0 - (asc + desc) / 2.0 + asc), ch, font=fnt, fill=255)
            ccx += fnt.getlength(ch) + spacing * SS
        mn = np.asarray(mk).astype(np.float32) / 255.0
        ys, xs = np.where(mn > 0.03)
        x0_, x1_, y0_, y1_ = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        sub = mn[y0_:y1_, x0_:x1_]
        col = np.array(fill, np.float32)
        rgb = np.dstack([np.full_like(sub, col[0]), np.full_like(sub, col[1]), np.full_like(sub, col[2]),
                         np.clip(sub * 255.0, 0, 255)]).astype(np.uint8)
        X = int(round((cx_d - rx0) * SS - (x1_ - x0_) / 2.0))
        Y = int(round((cy_d - ry0) * SS - (y1_ - y0_) / 2.0))
        lay.alpha_composite(Image.fromarray(rgb, 'RGBA'), (X, Y))

    # --- brown zone 12..16 dB (inside the arc) -----------------------------------------
    steps = 64
    outer, inner = [], []
    for i in range(steps + 1):
        gr = 12.0 + 4.0 * i / steps
        outer.append(P(R - 1.5, gr))
        inner.append(P(R - 9.8, gr))
    d.polygon(outer + inner[::-1], fill=(147, 102, 64, 236))
    # thin darker rim along the zone's inner edge for crispness
    rim = [P(R - 9.8, 12.0 + 4.0 * i / steps) for i in range(steps + 1)]
    d.line(rim, fill=(112, 74, 44, 200), width=int(round(0.75 * SS)), joint='curve')

    # --- arc line (-58 .. +58 deg) -------------------------------------------------------
    pts = [A(R, -DIAL_HALF_DEG + 2 * DIAL_HALF_DEG * i / 240.0) for i in range(241)]
    d.line(pts, fill=INK + (255,), width=int(round(1.9 * SS)), joint='curve')
    for gr in (0.0, 16.0):
        ex, ey = P(R, gr)
        rr = 1.0 * SS
        d.ellipse([ex - rr, ey - rr, ex + rr, ey + rr], fill=(RED if gr == 16.0 else INK) + (255,))

    # --- ticks every 0.5 dB: strong long / medium / short hierarchy ---------------------
    for i in range(0, 33):
        gr = i * 0.5
        if i % 4 == 0:                 # even dB: long major
            r0, r1, wdt = R - 9.0, R + 12.5, 1.80
        elif i % 2 == 2:               # odd dB: medium
            r0, r1, wdt = R - 5.5, R + 9.5, 1.45
        else:                          # half dB: short
            r0, r1, wdt = R + 1.5, R + 8.5, 1.00
        if gr == 0.0 or gr == 16.0:    # end stops slightly bolder
            wdt += 0.55
            r1 += 1.6
        col = RED if gr >= 12.0 else INK
        p0 = P(r0, gr)
        p1 = P(r1, gr)
        d.line([p0, p1], fill=col + (255,), width=int(round(wdt * SS)))
        # rounded tick end
        rr = wdt * SS * 0.5
        d.ellipse([p1[0] - rr, p1[1] - rr, p1[0] + rr, p1[1] + rr], fill=col + (255,))

    # --- numerals 0..16 every 2 dB ---------------------------------------------------------
    f_num = font_at(F_SANSB, 23.5)
    for gr in range(0, 17, 2):
        nx_, ny_ = arc_pt(cx, py, R + 23.5, dial_angle(gr))
        stamp_ink(nx_, ny_, str(gr), f_num, RED if gr >= 14 else INK)

    # --- Javry script ------------------------------------------------------------------------
    f_logo = font_at(F_LOBSTER, 42.0)
    stamp_ink(cx, 233.5, 'Javry', f_logo, INK)

    # --- GAIN REDUCTION dB / VU ----------------------------------------------------------------
    f_cap = font_at(F_SANSB, 10.8)
    stamp_ink(cx, 266.5, 'GAIN REDUCTION  dB', f_cap, INK_SOFT, spacing=0.7)
    f_vu = font_at(F_SANSB, 19.5)
    stamp_ink(cx + 146.0, 249.0, 'VU', f_vu, INK_SOFT, spacing=1.0)

    # --- dial-card bottom rule line (thin warm ink rule + faint highlight below) -------------
    yl = (288.4 - ry0) * SS
    d.line([(m['x0'] + 2.0 - rx0) * SS, yl, (m['x1'] - 2.0 - rx0) * SS, yl],
           fill=(116, 90, 60, 170), width=int(round(1.0 * SS)))
    d.line([(m['x0'] + 2.0 - rx0) * SS, yl + 1.7 * SS, (m['x1'] - 2.0 - rx0) * SS, yl + 1.7 * SS],
           fill=(255, 246, 224, 46), width=int(round(0.8 * SS)))

    # --- pivot hub dome (clipped to the glass; sits on the card bottom edge) ------------------
    hub = Image.new('RGBA', (wpx, hpx), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hub)
    hcx, hcy = cx, 295.6

    def ell(rx, ry, fill, dx=0.0, dy=0.0):
        hd.ellipse([((hcx + dx - rx) - rx0) * SS, ((hcy + dy - ry) - ry0) * SS,
                    ((hcx + dx + rx) - rx0) * SS, ((hcy + dy + ry) - ry0) * SS], fill=fill)

    ell(24.5, 13.4, (64, 44, 22, 70))                 # soft contact shadow on the card
    ell(21.6, 11.4, (42, 29, 15, 255))                # dome rim
    ell(19.4, 9.9, (66, 47, 25, 255), dx=-0.5, dy=-0.4)   # lit upper shell
    ell(16.2, 8.0, (30, 21, 10, 255), dy=0.3)         # inner core
    # rim light on the dome's upper-left arc
    rl = Image.new('RGBA', (wpx, hpx), (0, 0, 0, 0))
    rld = ImageDraw.Draw(rl)
    rld.arc([((hcx - 20.6) - rx0) * SS, ((hcy - 10.6) - ry0) * SS,
             ((hcx + 20.6) - rx0) * SS, ((hcy + 10.6) - ry0) * SS],
            start=196, end=330, fill=(150, 116, 70, 120), width=int(round(0.7 * SS)))
    hub = Image.alpha_composite(hub, rl)
    # small specular glint
    hd = ImageDraw.Draw(hub)
    hd.ellipse([((hcx - 9.8) - rx0) * SS, ((hcy - 8.2) - ry0) * SS,
                ((hcx - 5.2) - rx0) * SS, ((hcy - 6.1) - ry0) * SS], fill=(206, 172, 122, 34))
    # clip the hub to the glass rectangle so its lower half disappears behind the card edge
    clipm = Image.new('L', (wpx, hpx), 0)
    ImageDraw.Draw(clipm).rectangle([(m['x0'] - rx0) * SS, (m['y0'] - ry0) * SS,
                                     (m['x1'] - rx0) * SS, (m['y1'] - ry0) * SS], fill=255)
    hub.putalpha(Image.composite(hub.getchannel('A'), Image.new('L', (wpx, hpx), 0), clipm))
    lay = Image.alpha_composite(lay, hub)

    # --- vintage ink mottling: modulate ink density with fine print-grain noise --------------
    rng = np.random.default_rng(seed + 101)
    ns = (max(2, hpx // 3), max(2, wpx // 3))
    n = rng.normal(0.0, 1.0, ns).astype(np.float32)
    n = cv2.GaussianBlur(n, (0, 0), 1.1)
    n = cv2.resize(n, (wpx, hpx), interpolation=cv2.INTER_LINEAR)
    n = np.clip(1.0 + 0.075 * n, 0.70, 1.0)
    la = np.asarray(lay).astype(np.float32)
    la[..., 3] *= n
    lay = Image.fromarray(np.clip(la, 0, 255).astype(np.uint8), 'RGBA')

    # --- downsample 4x -> 2x (design x S) and composite on the canvas --------------------------
    w2, h2 = int(round((rx1 - rx0) * S)), int(round((ry1 - ry0) * S))
    lay2 = lay.resize((w2, h2), Image.LANCZOS)
    out = base_rgba.copy()
    out.alpha_composite(lay2, (int(round(rx0 * S)), int(round(ry0 * S))))
    return out


def step_watermark(base_rgba):
    """Remove the bottom-right diamond watermark (✦) with zero trace.

    The mark is masked from the photo itself (bright pixels over the brushed navy,
    largest blob only, dilated to swallow the anti-aliased edge), then each masked row
    is rebuilt with the local anchor interpolation PLUS real brushed-steel detail
    (high-pass residual) borrowed from a clean patch of the same chassis (donor shifted
    +70 / -60 design px, chosen where there is no signature / scratch):
      fill(x) = detail_donor(x) + linear(anchor_L - detail_donor(a), anchor_R - detail_donor(b))
    so the fill matches the surrounding pixels at both row ends exactly while the
    horizontal brush streaks run straight through - no rectangle, no seam, no blur patch."""
    arr = np.asarray(base_rgba.convert('RGB')).astype(np.float32)

    bx0, by0, bx1, by1 = 1250.0, 546.0, 1326.0, 622.0       # design-px search box around the mark
    X0, Y0, X1, Y1 = [int(round(v * S)) for v in (bx0, by0, bx1, by1)]
    sub = arr[Y0:Y1, X0:X1]
    lum = lum_of(sub)
    bg = float(np.median(lum))
    m = (lum > bg + 22.0).astype(np.uint8)
    num, lbl, stats, _ = cv2.connectedComponentsWithStats(m, 8)
    if num > 1:
        best = 1 + int(np.argmax(stats[1:, cv2.CC_STAT_AREA]))
        m = (lbl == best).astype(np.uint8)
    m = cv2.dilate(m, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (int(3.4 * S) | 1, int(3.4 * S) | 1)))
    mask = np.zeros(arr.shape[:2], bool)
    mask[Y0:Y1, X0:X1] = m > 0

    # high-pass detail (brushed streaks) for the rows we need
    sigma = 6.0 * S
    k = int(sigma * 3) | 1
    smooth = cv2.GaussianBlur(arr, (k, 1), sigmaX=sigma, sigmaY=0)
    detail = arr - smooth

    DONOR_DX, DONOR_DY = 70 * S, -60 * S
    out = arr.copy()
    pad = 3 * S
    for yy in np.where(mask.any(axis=1))[0]:
        xs = np.where(mask[yy])[0]
        runs, st, pv = [], xs[0], xs[0]
        for x in xs[1:]:
            if x == pv + 1:
                pv = x
            else:
                runs.append((st, pv)); st = x; pv = x
        runs.append((st, pv))
        for a_, b_ in runs:
            L = arr[yy, a_ - pad:a_].mean(axis=0)
            R = arr[yy, b_ + 1:b_ + 1 + pad].mean(axis=0)
            n = b_ - a_ + 1
            t = (np.arange(n, dtype=np.float32) + 0.5) / n
            dxs = np.arange(a_, b_ + 1) + DONOR_DX
            dys = np.full(n, yy + DONOR_DY)
            d_ = detail[dys, dxs]
            Lp = L - d_[0]
            Rp = R - d_[-1]
            base = Lp[None, :] * (1 - t[:, None]) + Rp[None, :] * t[:, None]
            out[yy, a_:b_ + 1] = base + d_

    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')


def text_mask(text, font_path, size_d, spacing_d=0.0, k=K):
    """Rasterise text with per-char tracking, return (float mask cropped to ink bbox)."""
    fnt = ImageFont.truetype(font_path, int(round(size_d * k)))
    asc, desc = fnt.getmetrics()
    widths = [fnt.getlength(ch) for ch in text]
    total = sum(widths) + spacing_d * k * max(0, len(text) - 1)
    img = Image.new('L', (int(total) + 12 * k, asc + desc + 12 * k), 0)
    d = ImageDraw.Draw(img)
    x = 6.0 * k
    for ch, w in zip(text, widths):
        d.text((x, 6.0 * k), ch, font=fnt, fill=255)
        x += w + spacing_d * k
    a = np.asarray(img)
    ys, xs = np.where(a > 6)
    return a[ys.min():ys.max() + 1, xs.min():xs.max() + 1].astype(np.float32) / 255.0


def sdf_rrect(X, Y, x0, y0, x1, y1, r):
    xc, yc = (x0 + x1) / 2.0, (y0 + y1) / 2.0
    hw, hh = (x1 - x0) / 2.0, (y1 - y0) / 2.0
    dx = np.abs(X - xc) - (hw - r)
    dy = np.abs(Y - yc) - (hh - r)
    return np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - r


def header_erase(arr, x0, y0, x1, y1, feather=(9.0, 3.0, 9.0, 1.5), seed=31):
    """Replace the old header lettering band with a matched brushed-navy fill.
    base = per-row linear interpolation of the clean columns just outside the rect,
    + horizontal streak texture whose correlation/amplitude were measured on the neighbouring
    chassis (row-mean std ~2.3, residual std ~3.5 after the fill), so no smooth 'patch' shows."""
    X0, Y0, X1, Y1 = [int(round(v * S)) for v in (x0, y0, x1, y1)]
    h2, w2 = Y1 - Y0, X1 - X0
    pad = int(round(22 * S))
    Lcol = arr[Y0:Y1, X0 - pad:X0 - 2].mean(axis=1).astype(np.float32)     # (h2, 3)
    Rcol = arr[Y0:Y1, X1 + 2:X1 + pad].mean(axis=1).astype(np.float32)
    Lcol = cv2.GaussianBlur(Lcol[:, None, :], (0, 0), sigmaX=0.01, sigmaY=1.4 * S).reshape(h2, 3)
    Rcol = cv2.GaussianBlur(Rcol[:, None, :], (0, 0), sigmaX=0.01, sigmaY=1.4 * S).reshape(h2, 3)
    tx = np.linspace(0.0, 1.0, w2, dtype=np.float32)[None, :, None]
    base = Lcol[:, None, :] * (1 - tx) + Rcol[:, None, :] * tx

    rng = np.random.default_rng(seed)

    def norm_noise(sx, sy):
        n = rng.normal(0, 1, (h2, w2)).astype(np.float32)
        n = cv2.GaussianBlur(n, (0, 0), sigmaX=sx * S, sigmaY=sy * S)
        return n / (n.std() + 1e-6)

    streak = 2.0 * norm_noise(14.0, 0.55) + 1.5 * norm_noise(40.0, 0.4)
    rowjit = rng.normal(0, 1.6, (h2, 1)).astype(np.float32)
    pix = rng.normal(0, 1.5, (h2, w2)).astype(np.float32)
    tex = streak + rowjit + pix
    fill = base + tex[..., None] * np.array([1.0, 1.0, 1.03], np.float32)

    xd = (np.arange(X0, X1) + 0.5) / S
    yd = (np.arange(Y0, Y1) + 0.5) / S
    xl, xt, xr, xb = feather
    ax = np.clip((xd - x0) / xl, 0, 1) * np.clip((x1 - xd) / xr, 0, 1)
    ay = np.clip((yd - y0) / xt, 0, 1) * np.clip((y1 - yd) / xb, 0, 1)
    a = (ay[:, None] * ax[None, :]).astype(np.float32)
    a = a * a * (3 - 2 * a)
    a = a[..., None]
    arr[Y0:Y1, X0:X1] = arr[Y0:Y1, X0:X1] * (1 - a) + fill * a
    return arr


def step_logo_and_caption(arr):
    """v2 header: erase the source serif logo + subtitle band with a matched brushed fill,
    then stamp (1) a larger, horizontally stretched 'Jasonpark' silver Lobster emblem and
    (2) the compact 16 px 'VARI-MU M-S COMPRESSOR' caption at knob-title scale."""
    arr = header_erase(arr, HEAD_X0, HEAD_Y0, HEAD_X1, HEAD_Y1, seed=31)
    img = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')

    # --- big stretched "Jasonpark" (ink top anchored at LOGO_TOP, centred on x 704)
    patch, ox, oy, w_in, h_in = silver_lobster_patch('Jasonpark', LOGO_SIZE, LOGO_STRETCH)
    X = int(round(704.0 * S - ox))
    Y = int(round(LOGO_TOP * S - (oy - h_in / 2.0)))
    img.alpha_composite(patch, (X, Y))
    print(f'header logo Jasonpark ink {w_in / S:.1f} x {h_in / S:.1f} design px (size {LOGO_SIZE}, stretch {LOGO_STRETCH})')

    # --- compact caption "VARI-MU M-S COMPRESSOR"
    cap = 'VARI-MU M-S COMPRESSOR'
    mk = text_mask(cap, F_SANSB, CAP_SIZE, CAP_TRACK, k=K)          # 4x / design
    hh, ww = mk.shape
    mk2 = cv2.resize(mk, (int(round(ww * S / K)), int(round(hh * S / K))), interpolation=cv2.INTER_AREA)
    h2, w2 = mk2.shape
    tt = np.linspace(0.0, 1.0, h2, dtype=np.float32)[:, None]
    top_c = np.array([240, 242, 250], np.float32)
    bot_c = np.array([192, 197, 216], np.float32)
    colr = top_c[None, :] * (1 - tt) + bot_c[None, :] * tt              # (h2, 3)
    rgb = np.repeat(colr[:, None, :], w2, axis=1)
    pad = int(round(3 * S))
    pw_, ph_ = w2 + 2 * pad, h2 + 2 * pad
    lay = np.zeros((ph_, pw_, 4), np.float32)
    lay[pad:pad + h2, pad:pad + w2, :3] = rgb
    lay[pad:pad + h2, pad:pad + w2, 3] = mk2 * 255.0
    lay_img = Image.fromarray(np.clip(lay, 0, 255).astype(np.uint8), 'RGBA')
    sh = np.zeros((ph_, pw_, 4), np.float32)
    sh[pad:pad + h2, pad:pad + w2, :3] = [6, 7, 14]
    sh[pad:pad + h2, pad:pad + w2, 3] = mk2 * 255.0 * 0.62
    sh_img = Image.fromarray(sh.astype(np.uint8), 'RGBA').filter(ImageFilter.GaussianBlur(0.9 * S))
    cap_img = Image.new('RGBA', (pw_, ph_), (0, 0, 0, 0))
    cap_img.alpha_composite(sh_img, (int(round(0.8 * S)), int(round(1.3 * S))))
    cap_img.alpha_composite(lay_img)
    Xc = int(round(704.0 * S - (pad + w2 / 2.0)))
    Yc = int(round(CAP_CY * S - (pad + h2 / 2.0)))
    img.alpha_composite(cap_img, (Xc, Yc))
    print(f'caption "{cap}" ink {w2 / S:.1f} x {h2 / S:.1f} design px (size {CAP_SIZE}, track {CAP_TRACK})')
    arr = np.asarray(img.convert('RGB')).astype(np.float32)
    return arr


def chassis_fill(arr, x0, y0, x1, y1, feathers, seed=1):
    """Replace a rect of the chassis with synthesised brushed navy matched to the photo:
    base(x,y) = B(x) * f(y) where B = measured horizontal profile (rows 490..540, below the meters)
    and f = measured vertical lighting factor; plus brushed streak texture."""
    xl, xt, xr, xb = feathers
    X0, Y0, X1, Y1 = int(round(x0 * S)), int(round(y0 * S)), int(round(x1 * S)), int(round(y1 * S))
    h2, w2 = Y1 - Y0, X1 - X0

    # horizontal profile B(x): median over clean chassis rows below the meters (490..540 design)
    Bpx = np.median(arr[490 * S:540 * S, :, :], axis=0).astype(np.float32)     # (Wpx, 3)
    # smooth slightly in x to avoid single-pixel scratches
    Bpx = cv2.GaussianBlur(Bpx[None, :, :], (0, 0), sigmaX=4.0).reshape(-1, 3)
    B = Bpx[X0:X1]                                                            # (w2, 3)

    ys = (np.arange(Y0, Y1) + 0.5) / S                                        # design y per pixel row
    yctrl = [82, 92, 104, 116, 130, 160, 190, 220, 250, 280, 310, 340, 370, 400, 430, 460, 490, 520, 550, 580, 610, 640, 670, 692]
    fctrl = [1.62, 1.60, 1.54, 1.42, 1.34, 1.32, 1.25, 1.19, 1.16, 1.15, 1.16, 1.13, 1.14, 1.06, 1.04, 0.99, 0.92, 0.95, 0.95, 0.97, 0.95, 0.94, 0.84, 0.80]
    f = np.interp(ys, yctrl, fctrl).astype(np.float32)                        # (h2,)
    base = B[None, :, :] * f[:, None, None]                                   # (h2, w2, 3)

    rng = np.random.default_rng(seed)
    streak = rng.normal(0, 1, (h2, w2)).astype(np.float32)
    streak = cv2.GaussianBlur(streak, (0, 0), sigmaX=5.0 * S, sigmaY=0.45 * S)
    streak = streak / (streak.std() + 1e-6) * 1.2
    rowjit = rng.normal(0, 1, (h2, 1)).astype(np.float32) * 0.8
    pix = rng.normal(0, 1, (h2, w2)).astype(np.float32) * 0.8
    tex = (streak + rowjit + pix)[..., None] * np.array([1.0, 1.0, 1.12], np.float32)

    # mirror-tiled high-pass detail from the clean chassis band directly above the hole
    # (same scratches / specks / brushed grain as the photo so the top seam disappears)
    band_bot_px = Y0                                # = design y0
    band_top_px = max(0, int(round((y0 - 26.0) * S)))
    donor = arr[band_top_px:band_bot_px, X0:X1].astype(np.float32)
    donor_hp = donor - cv2.GaussianBlur(donor, (0, 0), sigmaX=7.0 * S, sigmaY=5.0 * S)
    B = donor.shape[0]
    idx = np.arange(h2)
    t = idx % B                                     # straight tile (no mirror -> no symmetry line at the seam)
    detail = donor_hp[t]                            # (h2, w2, 3)
    fill = base + tex + 0.92 * detail

    # feather mask (design px widths inside each edge)
    xd = (np.arange(X0, X1) + 0.5) / S
    yd = (np.arange(Y0, Y1) + 0.5) / S
    ax = np.clip((xd - x0) / max(xl, 1e-3), 0, 1) * np.clip((x1 - xd) / max(xr, 1e-3), 0, 1)
    ay = np.clip((yd - y0) / max(xt, 1e-3), 0, 1) * np.clip((y1 - yd) / max(xb, 1e-3), 0, 1)
    a = (ay[:, None] * ax[None, :]).astype(np.float32)
    # smoothstep
    a = a * a * (3 - 2 * a)
    a = a[..., None]
    arr[Y0:Y1, X0:X1] = arr[Y0:Y1, X0:X1] * (1 - a) + fill * a
    return arr


def build_plate(base_rgb):
    """Return a new float RGB canvas with the expanded centre plate (surface + edge + shadow)."""
    px0, py0, px1, py1 = PLATE
    M = 8.0                                                  # working margin (shadow / rim light)
    bx0, by0, bx1, by1 = px0 - M, py0 - M, px1 + M, py1 + M
    X0, Y0, X1, Y1 = [int(round(v * S)) for v in (bx0, by0, bx1, by1)]
    h2, w2 = Y1 - Y0, X1 - X0
    X = ((np.arange(X0, X1) + 0.5) / S)[None, :]
    Y = ((np.arange(Y0, Y1) + 0.5) / S)[:, None]

    # --- plate base colour: measured row gradient of the original plate (clean rows)
    yctrl = [86, 92, 104, 118, 150, 170, 210, 260, 300, 340, 400, 440, 480, 560, 630, 668]
    ctrl = np.array([[84, 86, 100], [74, 76, 90], [70, 71, 83], [69, 70, 82], [67, 68, 80],
                     [65, 66, 78], [58, 59, 71], [52, 53, 64], [49, 50, 61], [46, 47, 57],
                     [40, 41, 51], [35, 36, 45], [34, 34, 43], [34, 34, 42], [33, 33, 41], [32, 32, 40]], np.float32)
    yd = Y[:, 0]
    col = np.stack([np.interp(yd, yctrl, ctrl[:, c]) for c in range(3)], axis=1)   # (h2, 3)
    plate = np.repeat(col[:, None, :], w2, axis=1).astype(np.float32)
    # gentle horizontal vignette
    plate *= (1.0 - 0.045 * ((X - 704.0) / 368.0) ** 2)[..., None]

    # --- brushed texture
    rng = np.random.default_rng(77)
    streak = rng.normal(0, 1, (h2, w2)).astype(np.float32)
    streak = cv2.GaussianBlur(streak, (0, 0), sigmaX=6.0 * S, sigmaY=0.4 * S)
    streak = streak / (streak.std() + 1e-6) * 1.9
    rowjit = rng.normal(0, 1, (h2, 1)).astype(np.float32) * 0.9
    pix = rng.normal(0, 1, (h2, w2)).astype(np.float32) * 0.9
    plate += (streak + rowjit + pix)[..., None]

    # --- rounded-rect mask + edge treatment
    dist = sdf_rrect(X, Y, px0, py0, px1, py1, PLATE_R)
    alpha = np.clip(0.5 - dist * S, 0, 1)[..., None]

    # inner dark outline (first ~1.1 px) and inner top highlight (next ~1.6 px)
    e_dark = np.clip(1.0 + dist / 1.0, 0, 1)
    plate = plate * (1 - e_dark[..., None] * 0.78) + np.array([13, 13, 19], np.float32) * (e_dark[..., None] * 0.78)
    top_w = np.clip((py0 + 12.0 - Y) / 8.0, 0, 1)
    h_top = np.exp(-((dist + 1.9) / 0.65) ** 2) * top_w
    plate += h_top[..., None] * np.array([50, 52, 66], np.float32)
    side_w = np.clip((np.abs(X - 704.0) - 350.0) / 8.0, 0, 1)
    h_side = np.exp(-((dist + 1.9) / 0.7) ** 2) * side_w
    plate += h_side[..., None] * np.array([18, 19, 26], np.float32)
    bot_w = np.clip((Y - (py1 - 8.0)) / 5.0, 0, 1)
    plate += (np.exp(-((dist + 1.9) / 0.7) ** 2) * bot_w)[..., None] * np.array([-6, -6, -6], np.float32)

    # --- compose: drop shadow -> bottom chamfer highlight -> plate
    out = base_rgb.copy()
    sub = out[Y0:Y1, X0:X1]

    sh = np.clip(0.5 - (sdf_rrect(X, Y - 3.0, px0, py0, px1, py1, PLATE_R)) * S / 1.0, 0, 1).astype(np.float32)
    sh = cv2.GaussianBlur(sh, (0, 0), sigmaX=4.6 * S, sigmaY=4.6 * S)
    sh = np.clip(sh * 0.72, 0, 1)[..., None]
    sub = sub * (1 - sh) + np.array([5, 5, 11], np.float32) * sh

    # bright chamfer line just below the bottom edge
    hl = np.exp(-((dist - 0.9) / 0.62) ** 2) * bot_w * (1 - alpha[..., 0])
    sub = sub * (1 - 0.75 * hl[..., None]) + np.array([112, 116, 136], np.float32) * (0.75 * hl[..., None])

    sub = sub * (1 - alpha) + plate * alpha
    out[Y0:Y1, X0:X1] = np.clip(sub, 0, 255)
    return out


class Layer:
    def __init__(self, box):
        self.x0, self.y0, self.x1, self.y1 = box
        self.w = int(round((self.x1 - self.x0) * K))
        self.h = int(round((self.y1 - self.y0) * K))
        self.img = Image.new('RGBA', (self.w, self.h), (0, 0, 0, 0))
        self.draw = ImageDraw.Draw(self.img)

    def px(self, xd, yd):
        return (xd - self.x0) * K, (yd - self.y0) * K

    def text(self, cx_d, cy_d, s, font_path, size_d, color, spacing_d=0.0, align='center', alpha=255.0):
        m = text_mask(s, font_path, size_d, spacing_d)
        h, w = m.shape
        if align == 'center':
            X = (cx_d - self.x0) * K - w / 2.0
        elif align == 'right':
            X = (cx_d - self.x0) * K - w
        else:
            X = (cx_d - self.x0) * K
        Y = (cy_d - self.y0) * K - h / 2.0
        rgba = np.dstack([np.full_like(m, color[0]), np.full_like(m, color[1]), np.full_like(m, color[2]),
                          np.clip(m * alpha, 0, 255)]).astype(np.uint8)
        patch = Image.fromarray(rgba, 'RGBA')
        self.img.alpha_composite(patch, (int(round(X)), int(round(Y))))
        return w / K

    def composite_patch(self, rgba_arr, cx_d, cy_d):
        """rgba_arr: uint8 (h,w,4) patch at K px/design, centred on (cx_d, cy_d)."""
        h, w = rgba_arr.shape[:2]
        X = int(round((cx_d - self.x0) * K - w / 2.0))
        Y = int(round((cy_d - self.y0) * K - h / 2.0))
        # clip to layer
        sx0, sy0 = max(0, -X), max(0, -Y)
        sx1, sy1 = w - max(0, X + w - self.w), h - max(0, Y + h - self.h)
        if sx1 <= sx0 or sy1 <= sy0:
            return
        patch = Image.fromarray(rgba_arr[sy0:sy1, sx0:sx1], 'RGBA')
        self.img.alpha_composite(patch, (X + sx0, Y + sy0))

    def line(self, p0, p1, width_d, color, caps=True):
        a = self.px(*p0)
        b = self.px(*p1)
        wpx = max(1, int(round(width_d * K)))
        self.draw.line([a, b], fill=color, width=wpx)
        if caps:
            r = wpx / 2.0
            for (px, py) in (a, b):
                self.draw.ellipse([px - r, py - r, px + r, py + r], fill=color)

    def rounded_rule(self, x0, x1, y, thick_d, color):
        px0, py = self.px(x0, y)
        px1, _ = self.px(x1, y)
        t = thick_d * K
        self.draw.rounded_rectangle([px0, py - t / 2.0, px1, py + t / 2.0], radius=t / 2.0, fill=color)

    def down(self):
        return self.img.resize((self.w // 2, self.h // 2), Image.LANCZOS)


def arc_xy(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def draw_ticks(layer, cx, cy, disc):
    col = COL_TICK + (245,)
    if disc:
        for i in range(5):
            ang = -135.0 + 67.5 * i
            layer.line(arc_xy(cx, cy, TICK_IN, ang), arc_xy(cx, cy, TICK_OUT + 1.0, ang), 4.0, col)
    else:
        for i in range(21):
            ang = -135.0 + 13.5 * i
            maj = (i % 5 == 0)
            r_out = TICK_OUT_MAJ if maj else TICK_OUT
            layer.line(arc_xy(cx, cy, TICK_IN, ang), arc_xy(cx, cy, r_out, ang),
                       4.2 if maj else 3.5, col)


def knob_patch(R, ang_deg, seed=0, with_pointer=True):
    """v2: CNC-machined satin-titanium knob (brighter than v1's dark plastic).
      - top face: lathe-turned satin metal — concentric micro-grooves + fine radial grain
        + anisotropic conic sheen, key light from the UPPER-LEFT (LIT = -45 deg)
      - crisp bright chamfer rim (CNC bevel) around the face, lit on the key side
      - dimensional knurled skirt (72 teeth, per-tooth light/shade, machined bead + crease)
      - small turned centre hub, dark outer outline + lit outer bevel
      - deeper drop shadow + contact AO
      - pointer: engraved silver line = dark keyline + soft shadow + bright inlaid core
    Returns RGBA uint8 patch at K px/design, centred on the knob axis. Extent = R + 10 design px."""
    E = R + 10.0
    n = int(round(2 * E * K))
    xs = (np.arange(n) + 0.5) / K - E
    ys = (np.arange(n) + 0.5) / K - E
    X, Y = np.meshgrid(xs.astype(np.float32), ys.astype(np.float32))
    r = np.hypot(X, Y)
    th = np.arctan2(X, -Y)

    rng = np.random.default_rng(seed)
    # fine radial brush grain (anisotropic satin streaks, low amplitude)
    s = np.zeros_like(th)
    for kk in range(1, 48):
        s += rng.normal(0, 1.0 / (kk ** 0.75)) * np.cos(kk * th + rng.uniform(0, 2 * np.pi))
    s = s / (s.std() + 1e-6)

    LIT = math.radians(-45.0)                       # key light: upper-left
    lit = np.maximum(0.0, np.cos(th - LIT))         # 1 on lit side, 0 behind
    lit_p = np.maximum(0.0, np.cos(th - LIT - math.pi))

    face_r = 0.775 * R        # top face edge
    cham_r = 0.815 * R        # chamfer outer edge (= knurl top inner edge)
    hub_r = 0.185 * R

    # ---------------- top face: satin titanium, lathe-turned
    rn = r / face_r
    dirn = (-X - Y) / (2.0 * R)                     # +0.7 upper-left .. -0.7 lower-right
    face_v = 0.84 + 0.30 * dirn - 0.07 * rn ** 2
    sheen = 0.38 * lit ** 3.0 + 0.20 * np.exp(-((th - LIT) / 0.26) ** 2) + 0.07 * lit_p ** 2.0
    sheen *= (0.55 + 0.45 * np.clip(rn * 1.25, 0, 1))
    fade_c = np.clip((r - 2.0) / 6.0, 0, 1)
    grooves = (0.62 * np.sin(r * (2 * math.pi / 1.35) + 0.6)
               + 0.26 * np.sin(r * (2 * math.pi / 0.72) + 2.1)
               + 0.12 * np.sin(r * (2 * math.pi / 2.6) + 1.3)) * fade_c
    face_v = face_v + sheen + 0.036 * grooves + 0.032 * s
    face_col = np.array([138.0, 142.0, 153.0], np.float32)
    face = face_v[..., None] * face_col

    # dish lip: soft crease just inside the face edge + lit catch
    lip_d = np.exp(-((r - (face_r - 1.6)) / 0.75) ** 2)
    face = face * (1.0 - 0.22 * lip_d[..., None])
    lip_h = np.exp(-((r - (face_r - 0.75)) / 0.5) ** 2) * (0.25 + 0.75 * lit ** 1.5)
    face = face + lip_h[..., None] * np.array([110, 116, 130], np.float32)

    # ---------------- chamfer ring: CNC bright bevel
    tc = np.clip((r - face_r) / (cham_r - face_r), 0.0, 1.0)
    prof = np.clip(np.sin(np.pi * tc), 0, 1) ** 0.75
    c_v = 0.30 + prof * (0.28 + 1.05 * lit ** 1.25 + 0.20 * lit_p ** 2.0)
    chamfer = c_v[..., None] * np.array([160.0, 164.0, 176.0], np.float32)
    c_spec = np.exp(-((th - LIT) / 0.34) ** 2) * prof
    chamfer = chamfer + c_spec[..., None] * np.array([95, 98, 110], np.float32)

    # ---------------- knurled skirt
    N = 72
    teeth = (0.5 + 0.5 * np.cos(N * th)) ** 1.6
    sk_w = np.clip((r - cham_r) / (R - cham_r), 0.0, 1.0)
    sk_light = 0.52 + 0.62 * lit ** 1.15 + 0.06 * lit_p ** 2
    sk_v = (0.40 + 0.66 * teeth) * sk_light * (0.88 + 0.20 * sk_w)
    sk_v = sk_v + 0.04 * np.sin(r * (2 * math.pi / 0.8))
    skirt = sk_v[..., None] * np.array([120.0, 124.0, 136.0], np.float32)

    crease_sk = np.exp(-((r - cham_r) / 0.55) ** 2)
    skirt = skirt * (1.0 - 0.45 * crease_sk[..., None])
    bead = np.exp(-((r - (cham_r + 1.0)) / 0.5) ** 2) * (0.20 + 0.80 * lit ** 1.4)
    skirt = skirt + bead[..., None] * np.array([90, 95, 109], np.float32)

    rim_dark = np.exp(-((r - (R - 0.55)) / 0.55) ** 2)
    rim_hi = np.exp(-((r - (R - 1.7)) / 0.55) ** 2) * (0.15 + 0.85 * lit ** 2.2)
    skirt = skirt * (1.0 - 0.62 * rim_dark[..., None])
    skirt = skirt + rim_hi[..., None] * np.array([115, 120, 135], np.float32)

    # ---------------- centre hub (small turned cap)
    hub_t = np.clip(r / hub_r, 0, 1)
    hub_v = (0.90 + 0.26 * dirn - 0.10 * hub_t ** 2 + 0.22 * lit ** 2.5 + 0.04 * s
             + 0.03 * np.sin(r * (2 * math.pi / 0.9)))
    hub = hub_v[..., None] * np.array([146.0, 150.0, 161.0], np.float32)
    hub_ring = np.exp(-((r - (hub_r - 0.5)) / 0.55) ** 2)
    hub = hub * (1.0 - 0.40 * hub_ring[..., None])
    hub_hi = np.exp(-((r - (hub_r - 1.3)) / 0.55) ** 2) * (0.25 + 0.75 * lit ** 1.2)
    hub = hub + hub_hi[..., None] * np.array([90, 95, 107], np.float32)
    hub_ao = np.exp(-((r - (hub_r + 0.4)) / 0.65) ** 2)
    face = face * (1.0 - 0.30 * hub_ao[..., None])

    # ---------------- assemble zones
    rgb = face
    rgb = np.where((r >= face_r)[..., None], chamfer, rgb)
    rgb = np.where((r >= cham_r)[..., None], skirt, rgb)
    rgb = np.where((r < hub_r)[..., None], hub, rgb)

    a_body = np.clip((R - r) * K + 0.5, 0, 1)

    # deeper cast shadow (soft, shifted down) + contact AO
    sh = np.clip(((R + 3.4) - np.hypot(X, Y - 3.4)) * K, 0, 1).astype(np.float32)
    sh = cv2.GaussianBlur(sh, (0, 0), sigmaX=4.2 * K, sigmaY=4.2 * K) * 0.66
    sh2 = np.clip((R + 1.3 - np.hypot(X, Y - 1.2)) * K, 0, 1).astype(np.float32)
    sh2 = cv2.GaussianBlur(sh2, (0, 0), sigmaX=1.3 * K, sigmaY=1.3 * K) * 0.52
    a_sh = np.clip(sh + sh2, 0, 0.9)

    out_a = a_body + a_sh * (1 - a_body)
    out_rgb = np.where(a_body[..., None] > 0.01,
                       rgb * a_body[..., None] + np.array([4, 4, 9], np.float32) * (1 - a_body[..., None]),
                       np.array([4, 4, 9], np.float32))

    patch = np.dstack([np.clip(out_rgb, 0, 255), np.clip(out_a * 255.0, 0, 255)]).astype(np.uint8)
    img = Image.fromarray(patch, 'RGBA')
    if not with_pointer:
        return np.asarray(img)

    # ---------------- engraved pointer: shadow + dark keyline + inlaid bright silver core
    a = math.radians(ang_deg)
    dx, dy = math.sin(a), -math.cos(a)
    r0, r1 = 3.6, 0.875 * R
    c = E * K
    pw = 4.2 * K

    def P(rr, ox=0.0, oy=0.0):
        return (c + dx * rr * K + ox * K, c + dy * rr * K + oy * K)

    def draw_line(layer, width, fill, ox=0.0, oy=0.0):
        d = ImageDraw.Draw(layer)
        d.line([P(r0, ox, oy), P(r1, ox, oy)], fill=fill, width=int(round(width)))
        for rr in (r0, r1):
            px_, py_ = P(rr, ox, oy)
            d.ellipse([px_ - width / 2, py_ - width / 2, px_ + width / 2, py_ + width / 2], fill=fill)

    sh_img = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    draw_line(sh_img, pw + 0.6 * K, (5, 6, 11, 150), 1.2, 1.6)
    sh_img = sh_img.filter(ImageFilter.GaussianBlur(0.35 * K))
    img = Image.alpha_composite(img, sh_img)

    key = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    draw_line(key, pw + 1.9 * K, (22, 24, 32, 215))
    img = Image.alpha_composite(img, key)

    pl = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    draw_line(pl, pw, (232, 235, 243, 255))
    draw_line(pl, pw * 0.52, (255, 255, 255, 240), -0.35, -0.5)
    img = Image.alpha_composite(img, pl)

    boss = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    bd = ImageDraw.Draw(boss)
    rb = 3.0 * K
    bd.ellipse([c - rb, c - rb, c + rb, c + rb], fill=(250, 250, 252, 255))
    bd.ellipse([c - rb * 0.45, c - rb * 0.45, c + rb * 0.45, c + rb * 0.45], fill=(188, 192, 204, 255))
    img = Image.alpha_composite(img, boss)
    return np.asarray(img)


def slot_patch(hw, hh):
    """Toggle slot recess (stadium): dark vertical gradient, inner top shadow, bottom rim highlight."""
    m = 6.0
    ex, ey = hw + m, hh + m
    n_w, n_h = int(round(2 * ex * K)), int(round(2 * ey * K))
    xs = (np.arange(n_w) + 0.5) / K - ex
    ys = (np.arange(n_h) + 0.5) / K - ey
    X, Y = np.meshgrid(xs.astype(np.float32), ys.astype(np.float32))
    dist = sdf_rrect(X, Y, -hw, -hh, hw, hh, hh)
    a = np.clip(0.5 - dist * K, 0, 1)

    t = np.clip((Y + hh) / (2 * hh), 0, 1)
    c0 = np.array([8, 8, 13], np.float32)
    c1 = np.array([25, 25, 33], np.float32)
    c2 = np.array([44, 44, 56], np.float32)
    low = c0[None, None, :] * (1 - t[..., None] / 0.55) + c1[None, None, :] * (t[..., None] / 0.55)
    high = c1[None, None, :] * (1 - (t[..., None] - 0.55) / 0.45) + c2[None, None, :] * ((t[..., None] - 0.55) / 0.45)
    col = np.where((t < 0.55)[..., None], low, high)

    # inner top shadow, bottom rim highlight, outer top bevel
    top_sh = np.exp(-((Y + hh - 1.8) / 1.5) ** 2)
    col = col * (1 - 0.55 * top_sh[..., None])
    fade_x = np.clip((X + hw - 2.0) / 12.0, 0, 1) * np.clip((hw - 2.0 - X) / 6.0, 0, 1)
    rim = np.exp(-((Y - (hh - 1.6)) / 0.8) ** 2) * fade_x
    col = col * (1 - 0.85 * rim[..., None]) + np.array([204, 207, 222], np.float32) * (0.85 * rim[..., None])
    bevel = np.exp(-((dist + 0.5) / 0.5) ** 2) * np.clip(-Y / hh, 0, 1) * 0.35
    col = col * (1 - bevel[..., None]) + np.array([120, 122, 138], np.float32) * bevel[..., None]

    # cast shadow under the slot
    sh_m = np.clip(0.5 - sdf_rrect(X, Y - 2.0, -hw + 1.5, -hh, hw - 1.5, hh, hh) * K, 0, 1).astype(np.float32)
    sh_m = cv2.GaussianBlur(sh_m, (0, 0), sigmaX=1.6 * K, sigmaY=1.6 * K) * 0.62

    a_tot = a + sh_m * (1 - a)
    rgb = np.where(a[..., None] > 0.01, col * a[..., None] + np.array([2, 2, 8], np.float32) * (1 - a[..., None]),
                   np.array([2, 2, 8], np.float32))
    return np.dstack([np.clip(rgb, 0, 255), np.clip(a_tot * 255, 0, 255)]).astype(np.uint8)


def ball_patch(r):
    rr = int(r * K) + 3
    yy, xx = np.mgrid[0:2 * rr, 0:2 * rr].astype(np.float32)
    dxn = (xx - rr) / rr
    dyn = (yy - rr) / rr
    dist = np.sqrt(dxn * dxn + dyn * dyn)
    hl = np.exp(-(((dxn + 0.32) ** 2 + (dyn + 0.36) ** 2) / 0.16))
    shade = 0.30 + 0.80 * hl - 0.30 * np.clip(dist, 0, 1) ** 1.3
    bal = np.clip(1.0 - (dist - 0.94) * 14.0, 0, 1)
    patch = np.zeros((2 * rr, 2 * rr, 4), np.float32)
    patch[..., 0] = np.clip(215 * shade, 0, 255)
    patch[..., 1] = np.clip(218 * shade, 0, 255)
    patch[..., 2] = np.clip(232 * shade, 0, 255)
    patch[..., 3] = bal * 255
    return patch.astype(np.uint8), rr


def screw_patch(r):
    """Small dark countersunk panel screw (bezel + brushed silver head + slot)."""
    n = int(round(2 * (r + 2.0) * K))
    c = n / 2.0
    xs = (np.arange(n) + 0.5) / K - (r + 2.0)
    ys = (np.arange(n) + 0.5) / K - (r + 2.0)
    X, Y = np.meshgrid(xs.astype(np.float32), ys.astype(np.float32))
    rho = np.hypot(X, Y)
    th = np.arctan2(X, -Y)
    a = np.clip((r - rho) * K + 0.5, 0, 1)
    # bezel ring (r*0.66 .. r): dark metal with top-left lit
    lit = 0.5 + 0.5 * np.cos(th - math.radians(315.0))
    bez = (0.30 + 0.42 * lit)[..., None] * np.array([120, 122, 132], np.float32)
    # silver head (rho < 0.66 r): radial gradient bright at top-left
    hr = rho / (0.66 * r)
    hlit = np.exp(-(((X + 0.28 * r) ** 2 + (Y + 0.28 * r) ** 2) / (0.42 * r) ** 2))
    head_v = 0.42 + 0.75 * hlit - 0.22 * hr ** 2
    head = np.clip(head_v, 0, 1.2)[..., None] * np.array([196, 198, 208], np.float32)
    rgb = np.where((rho <= 0.66 * r)[..., None], head, bez)
    # slot line
    ang = math.radians(-24.0)
    dx, dy = math.sin(ang), -math.cos(ang)
    dline = np.abs(-(X * dy) + (Y * dx))
    along = np.abs(X * dx + Y * dy)
    slot = np.clip(1.6 - dline / 0.72, 0, 1) * (along < 0.62 * r)
    rgb = rgb * (1 - 0.85 * slot[..., None]) + np.array([16, 17, 21], np.float32) * (0.85 * slot[..., None])
    slot_hi = np.clip(1.6 - np.abs(-(X * dy) + (Y * dx) + 0.75) / 0.5, 0, 1) * (along < 0.6 * r)
    rgb = rgb * (1 - 0.35 * slot_hi[..., None]) + np.array([150, 152, 162], np.float32) * (0.35 * slot_hi[..., None])
    # rim outline
    edge = np.exp(-((rho - (r - 0.6)) / 0.55) ** 2)
    rgb = rgb * (1 - 0.7 * edge[..., None]) + np.array([10, 10, 14], np.float32) * (0.7 * edge[..., None])
    return np.dstack([np.clip(rgb, 0, 255), a * 255]).astype(np.uint8)


def build_plate_layer(with_values=True, with_pointers=True, with_balls=True):
    """Plate art at 4x.  Static faceplate: with_values=False, with_pointers=False,
    with_balls=False (the editor draws read-outs, pointers, balls and LEDs live)."""
    layer = Layer(LAYER_BOX)

    # --- separator rule above the toggle row
    layer.rounded_rule(372.0, 1036.0, RULE_Y, 1.7, (150, 152, 168, 150))

    # --- knobs: ticks + texts + knob body
    for i, (kid, col, row, kind, tval, val) in enumerate(KNOBS):
        cx = COLS[col]
        cy = ROW1_CY if row == 1 else ROW2_CY
        disc = (kind == 'disc')
        draw_ticks(layer, cx, cy, disc)
        # row titles / subs
        layer.text(cx, TITLE_Y[row], ROW_TITLES[row][col], F_SANSB, F_TITLE, COL_TITLE, TRACK_TITLE)
        sub = ROW_SUBS[row][col]
        if sub:
            layer.text(cx, SUB_Y[row], sub, F_SANSB, F_SUB, COL_SUB)
        # step labels around recovery knobs
        if disc:
            for lab, ang in RECOVERY_LABELS:
                lx, ly = arc_xy(cx, cy, STEP_LABEL_R, ang)
                layer.text(lx, ly, lab, F_SANSB, F_STEP, COL_STEP)
        # value readout (live in the plugin)
        if with_values:
            layer.text(cx, VALUE_Y[row], val, F_SANSB, F_VALUE, COL_VALUE)
        # knob body
        if disc:
            ang = -135.0 + 67.5 * int(tval)
        else:
            ang = -135.0 + 270.0 * tval
        layer.composite_patch(knob_patch(KNOB_R, ang, seed=100 + i, with_pointer=with_pointers), cx, cy)

    # --- toggles
    for i, (tid, title, l_lab, r_lab, on, argb) in enumerate(TOGGLES):
        tx = TOG_COLS[i]
        layer.text(tx, TOG_TITLE_Y, title, F_SANSB, F_TOG_TITLE, COL_TOG_TITLE, 0.15)
        layer.text(tx - (TOG_HALF_W + 9.0), TOG_SLOT_Y, l_lab, F_SANSB, F_TOG_LBL, COL_TOG_LBL, 0.2, align='right')
        layer.text(tx + (TOG_HALF_W + 9.0), TOG_SLOT_Y, r_lab, F_SANSB, F_TOG_LBL, COL_TOG_LBL, 0.2, align='left')
        layer.composite_patch(slot_patch(TOG_HALF_W, TOG_HALF_H), tx, TOG_SLOT_Y)
        # chrome ball (with its own soft shadow) - live in the plugin
        if not with_balls:
            continue
        bx = tx + (TOG_BALL_DX if on else -TOG_BALL_DX)
        by = TOG_SLOT_Y - 0.8
        # shadow
        sn = int(round(2 * (TOG_BALL_R + 4.0) * K))
        sxs = (np.arange(sn) + 0.5) / K - (TOG_BALL_R + 4.0)
        sX, sY = np.meshgrid(sxs.astype(np.float32), sxs.astype(np.float32))
        sh = np.clip((TOG_BALL_R - np.hypot(sX - 0.7, sY - 1.3)) * K, 0, 1).astype(np.float32)
        sh = cv2.GaussianBlur(sh, (0, 0), sigmaX=1.2 * K, sigmaY=1.2 * K) * 0.72
        sh_patch = np.dstack([np.full_like(sh, 2), np.full_like(sh, 2), np.full_like(sh, 8),
                              np.clip(sh * 255 * (sh > 0.004), 0, 255)]).astype(np.uint8)
        layer.composite_patch(sh_patch, bx, by)
        bp_, rr = ball_patch(TOG_BALL_R)
        # composite centred ball patch (ball_patch centred on its own centre)
        X = int(round((bx - layer.x0) * K - rr))
        Y = int(round((by - layer.y0) * K - rr))
        layer.img.alpha_composite(Image.fromarray(bp_, 'RGBA'), (X, Y))

    # --- plate corner screws
    sp = screw_patch(SCREW_R)
    for (sx, sy) in SCREWS:
        layer.composite_patch(sp, sx, sy)

    return layer


def build_meter_image():
    """Full-size (2x) meters from the source photo: rebuilt ivory glass + new dial + needle + gloss."""
    arr = load_canvas()
    for name, m, seed in (('L', METER_L, 11), ('R', METER_R, 17)):
        arr = rebuild_glass_face(arr, m, seed)
    img = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    for name, m, seed in (('L', METER_L, 11), ('R', METER_R, 17)):
        img = draw_meter_dial(img, m, seed)

    return img


def draw_needles(img, grs):
    S4 = S * 2
    shl2 = Image.new('RGBA', img.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(shl2)
    lay4 = Image.new('RGBA', (img.size[0] * 2, img.size[1] * 2), (0, 0, 0, 0))
    d4 = ImageDraw.Draw(lay4)
    for ch, m in enumerate((METER_L, METER_R)):
        gr = max(0.0, min(DIAL_MAX_DB, grs[ch]))
        ang = dial_angle(gr)
        a = math.radians(ang)
        dx, dy = math.sin(a), -math.cos(a)
        nx, ny = math.cos(a), math.sin(a)
        px_, py_ = m['cx'], m['py']
        L = DIAL_R - 3.2
        w0, w1 = 2.15, 0.55
        P0 = (px_ + nx * w0, py_ + ny * w0)
        P1 = (px_ - nx * w0, py_ - ny * w0)
        P2 = (px_ + dx * L - nx * w1, py_ + dy * L - ny * w1)
        P3 = (px_ + dx * L + nx * w1, py_ + dy * L + ny * w1)
        sd.polygon([((x + 1.9) * S, (y + 1.45) * S) for x, y in (P0, P1, P2, P3)], fill=(26, 18, 9, 125))
        d4.polygon([(x * S4, y * S4) for x, y in (P0, P1, P2, P3)], fill=(24, 17, 11, 255))
        bx_, by_ = px_ + dx * 5.0, py_ + dy * 5.0
        tx_, ty_ = px_ + dx * (L - 7.0), py_ + dy * (L - 7.0)
        d4.line([bx_ * S4, by_ * S4, tx_ * S4, ty_ * S4], fill=(84, 64, 40, 85), width=int(round(0.5 * S4)))

        def E(rx, ry_, fill, dx_=0.0, dy_=0.0):
            d4.ellipse([(px_ + dx_ - rx) * S4, (py_ + dy_ - ry_) * S4,
                        (px_ + dx_ + rx) * S4, (py_ + dy_ + ry_) * S4], fill=fill)
        E(4.3, 4.3, (18, 13, 7, 255))
        E(3.0, 3.0, (86, 64, 38, 255), dx_=-0.4, dy_=-0.7)
        E(1.5, 1.4, (158, 126, 82, 200), dx_=-0.7, dy_=-1.1)
        E(0.6, 0.6, (240, 218, 174, 215), dx_=-0.7, dy_=-1.2)
    shl2 = shl2.filter(ImageFilter.GaussianBlur(1.15 * S))
    img = Image.alpha_composite(img, shl2)
    return Image.alpha_composite(img, lay4.resize(img.size, Image.LANCZOS))


def meter_tile(meter_img, crop_design):
    """Crop the meter housing, apply a rounded-rect alpha mask, scale to 70 %."""
    x0, y0, x1, y1 = crop_design
    X0, Y0, X1, Y1 = [int(round(v * S)) for v in (x0, y0, x1, y1)]
    sub = meter_img.crop((X0, Y0, X1, Y1))
    w, h = sub.size
    xs = (np.arange(w) + 0.5) / S + x0
    ys = (np.arange(h) + 0.5) / S + y0
    XX, YY = np.meshgrid(xs.astype(np.float32), ys.astype(np.float32))
    dist = sdf_rrect(XX, YY, x0 + 0.3, y0 + 0.3, x1 - 0.3, y1 - 0.3, 5.5)
    a = np.clip(0.5 - dist * S, 0, 1)
    rgba = np.asarray(sub).astype(np.float32)
    rgba[..., 3] = a * 255.0
    sub = Image.fromarray(rgba.astype(np.uint8), 'RGBA')
    nw, nh = int(round(w * METER_SCALE)), int(round(h * METER_SCALE))
    return sub.resize((nw, nh), Image.LANCZOS), nw / S, nh / S


def composite_meters(base_img, meter_img):
    """Shadow + 70 % meter tiles at their new positions. Returns (img, geometry dict)."""
    geo = {}
    for idx, (crop, cx, tag) in enumerate(((METER_L_CROP, METER_CX[0], 'L'), (METER_R_CROP, METER_CX[1], 'R'))):
        tile, tw, th = meter_tile(meter_img, crop)
        x0 = cx - tw / 2.0
        y0 = METER_TOP
        # soft shadow on the chassis
        sh = Image.new('RGBA', base_img.size, (0, 0, 0, 0))
        sd = ImageDraw.Draw(sh)
        sd.rounded_rectangle([(x0 + 1.5) * S, (y0 + 5.0) * S, (x0 + tw - 1.5) * S, (y0 + th + 4.0) * S],
                             radius=5 * S, fill=(3, 3, 9, 170))
        sh = sh.filter(ImageFilter.GaussianBlur(5.0 * S))
        base_img = Image.alpha_composite(base_img, sh)
        base_img.alpha_composite(tile, (int(round(x0 * S)), int(round(y0 * S))))
        geo[tag] = dict(x0=x0, y0=y0, w=tw, h=th)
        print(f'meter {tag}: x {x0:.1f}..{x0 + tw:.1f}, y {y0:.1f}..{y0 + th:.1f}  ({tw:.1f} x {th:.1f} design px)')
    return base_img, geo


def silver_lobster_patch(text, size_d, stretch_x=1.0):
    """Silver-embossed Lobster wordmark patch (RGBA, S px/design) with dark engraved keyline +
    soft drop shadow, matching the top 'Jasonpark' logo finish.
    stretch_x widens the glyphs horizontally (mock italic-axis stretch for the master emblem).
    Returns (PIL RGBA patch, ox, oy, ink_w, ink_h): ox/oy = ink centre inside the patch in S px,
    ink_w / ink_h = ink size in S px."""
    k = K
    fnt = ImageFont.truetype(F_LOBSTER, int(round(size_d * k)))
    tw, th = int(700 * k * max(1.0, stretch_x)), int(240 * k)
    mask = Image.new('L', (tw, th), 0)
    md = ImageDraw.Draw(mask)
    asc, desc = fnt.getmetrics()
    wlen = fnt.getlength(text)
    md.text((tw / 2 - wlen / 2, th / 2 - (asc + desc) / 2), text, font=fnt, fill=255)
    m = np.asarray(mask).astype(np.float32) / 255.0
    if abs(stretch_x - 1.0) > 1e-3:
        nw = int(round(tw * stretch_x))
        m = cv2.resize(m, (nw, th), interpolation=cv2.INTER_CUBIC)
    ys, xs = np.where(m > 0.02)
    ink_t, ink_b = ys.min(), ys.max()
    x0i, x1i = xs.min(), xs.max()
    # crop with padding
    px0, px1 = max(0, x0i - 8 * k), min(m.shape[1], x1i + 8 * k)
    py0, py1 = max(0, ink_t - 8 * k), min(th, ink_b + 8 * k)
    mc = m[py0:py1, px0:px1]
    hh, ww = mc.shape

    # dark keyline (ring around glyphs)
    ed = cv2.GaussianBlur(mc, (0, 0), 0.7 * k)
    d1 = cv2.dilate((ed > 0.35).astype(np.float32), np.ones((3, 3), np.uint8))
    ring = np.clip(d1 - (mc > 0.3), 0, 1)
    ring = cv2.GaussianBlur(ring, (0, 0), 0.45 * k)

    # silver fill gradient (top bright -> bottom cool grey) + highlight band
    yy = np.arange(hh, dtype=np.float32)[:, None]
    tt = np.clip((yy - (ink_t - py0)) / max(1.0, (ink_b - ink_t)), 0, 1)
    top_c = np.array([252, 253, 255], np.float32)
    bot_c = np.array([174, 182, 206], np.float32)
    col = top_c[None, None, :] * (1 - tt[..., None]) + bot_c[None, None, :] * tt[..., None]
    col = np.repeat(col, ww, axis=1)
    col += (np.exp(-((tt - 0.30) / 0.11) ** 2) * 14.0)[..., None]

    out = Image.new('RGBA', (ww, hh), (0, 0, 0, 0))
    # drop shadow
    sh = np.zeros((hh, ww, 4), np.float32)
    sh[..., 0:3] = 5
    sh[..., 3] = np.clip(mc * 255.0, 0, 255)
    sh_img = Image.fromarray(sh.astype(np.uint8), 'RGBA').filter(ImageFilter.GaussianBlur(1.5 * k * 0.5))
    out.alpha_composite(sh_img, (int(1.4 * k), int(2.2 * k)))
    # keyline
    kd = np.dstack([np.full_like(ring, 6), np.full_like(ring, 8), np.full_like(ring, 18), np.clip(ring * 150.0, 0, 255)]).astype(np.uint8)
    out.alpha_composite(Image.fromarray(kd, 'RGBA'))
    # silver fill
    fill = np.dstack([np.clip(col, 0, 255), np.clip(mc * 255.0, 0, 255)]).astype(np.uint8)
    out.alpha_composite(Image.fromarray(fill, 'RGBA'))

    # ink centre in this cropped patch
    cy_ink = (ink_t + ink_b) / 2.0 - py0
    cx_ink = (x0i + x1i) / 2.0 - px0
    # downsample patch k -> S
    dw, dh = int(round(ww * S / k)), int(round(hh * S / k))
    out2 = out.resize((dw, dh), Image.LANCZOS)
    ox = cx_ink * S / k
    oy = cy_ink * S / k
    w_in = (x1i - x0i + 1) * S / k
    h_in = (ink_b - ink_t + 1) * S / k
    return out2, ox, oy, w_in, h_in


def silver_lobster(base_img, cx_d, cy_d, text, size_d, stretch_x=1.0):
    """Composite the silver Lobster wordmark so its ink centre lands on (cx_d, cy_d)."""
    patch, ox, oy, w_in, h_in = silver_lobster_patch(text, size_d, stretch_x)
    X = int(round(cx_d * S - ox))
    Y = int(round(cy_d * S - oy))
    base_img.alpha_composite(patch, (X, Y))
    return w_in / S, h_in / S


def draw_leds(img, states):
    for tx, (on, argb) in zip(TOG_COLS, states):
        col = ((argb >> 16) & 255, (argb >> 8) & 255, argb & 255)
        ly = TOG_LED_Y
        if on:
            glow = Image.new('RGBA', img.size, (0, 0, 0, 0))
            gd = ImageDraw.Draw(glow)
            gd.ellipse([(tx - 17) * S, (ly - 17) * S, (tx + 17) * S, (ly + 17) * S], fill=col + (165,))
            glow = glow.filter(ImageFilter.GaussianBlur(4.0 * S))
            img = Image.alpha_composite(img, glow)
            lay = Image.new('RGBA', img.size, (0, 0, 0, 0))
            ld = ImageDraw.Draw(lay)
            ld.ellipse([(tx - 8.2) * S, (ly - 8.2) * S, (tx + 8.2) * S, (ly + 8.2) * S],
                       fill=tuple(int(c * 0.9 + 25) for c in col) + (235,))
            ld.ellipse([(tx - 4.4) * S, (ly - 5.2) * S, (tx + 0.6) * S, (ly - 0.6) * S], fill=(255, 255, 255, 215))
            img = Image.alpha_composite(img, lay)
        else:
            lay = Image.new('RGBA', img.size, (0, 0, 0, 0))
            ld = ImageDraw.Draw(lay)
            ld.ellipse([(tx - 8.2) * S, (ly - 8.2) * S, (tx + 8.2) * S, (ly + 8.2) * S],
                       fill=tuple(int(c * 0.22 + 20) for c in col) + (130,))
            ld.ellipse([(tx - 4.4) * S, (ly - 5.2) * S, (tx + 0.6) * S, (ly - 0.6) * S], fill=(255, 255, 255, 130))
            img = Image.alpha_composite(img, lay)
    return img


# ================================================================== main
def build_base(with_live=False):
    """Render the 2x canvas.  with_live=False -> static faceplate (no needles, no
    gloss, no pointers / values / balls / LEDs); with_live=True -> full preview."""
    os.makedirs(QA, exist_ok=True)
    os.makedirs(WORK, exist_ok=True)

    # 1) source -> logo + caption
    arr = load_canvas()
    arr = step_logo_and_caption(arr)
    if not with_live:
        Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).save(f'{WORK}/01_logo_caption.png')

    # 2) clear the old meters + old plate area on the chassis
    arr = chassis_fill(arr, 22.6, 82.0, 452.0, 508.0, feathers=(0.8, 8.0, 4.0, 9.0), seed=3)
    arr = chassis_fill(arr, 952.0, 82.0, 1386.0, 508.0, feathers=(4.0, 8.0, 2.0, 9.0), seed=4)
    tmp = step_watermark(Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA'))
    arr = np.asarray(tmp.convert('RGB')).astype(np.float32)
    if not with_live:
        Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).save(f'{WORK}/02_chassis_clean.png')

    # 3) expanded centre plate surface
    arr = build_plate(arr)
    if not with_live:
        Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).save(f'{WORK}/03_plate.png')

    base = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')

    # 4) plate vector layer at 4x -> downsample to 2x -> composite
    layer = build_plate_layer(with_values=with_live, with_pointers=with_live, with_balls=with_live)
    lay2 = layer.down()
    base.alpha_composite(lay2, (int(round(layer.x0 * S)), int(round(layer.y0 * S))))
    if with_live:
        base.save(f'{WORK}/04_plate_art.png')

    # 5) LEDs (preview only - live in the plugin)
    if with_live:
        base = draw_leds(base, [(t[4], t[5]) for t in TOGGLES])

    # 6) VU meters (70 %), needles + gloss (preview only), shadow, placed left/right
    meter_img = build_meter_image()
    if with_live:
        meter_img = draw_needles(meter_img, PREVIEW_NEEDLES)
        meter_img = draw_glass_gloss(meter_img)
    base, geo = composite_meters(base, meter_img)
    if not with_live:
        Image.fromarray(np.asarray(base.convert('RGB'))).save(f'{WORK}/05_meters.png')

    # 7) Mid / Side silver Lobster labels below the meters
    wl, hl = silver_lobster(base, METER_CX[0], LABEL_CY, 'Mid', F_LOGO)
    wr, hr = silver_lobster(base, METER_CX[1], LABEL_CY, 'Side', F_LOGO)
    print(f'Mid label ink {wl:.1f} x {hl:.1f} | Side label ink {wr:.1f} x {hr:.1f} (design px)')

    return base, geo


def save_panel(base_rgba):
    out = base_rgba.convert('RGB')
    out.save(OUT_2X)
    out.resize((W, H), Image.LANCZOS).save(OUT_BG, optimize=True)
    print('saved', OUT_BG, f'({W} x {H})')


def save_preview(base_rgba):
    out = base_rgba.convert('RGB')
    out.save(OUT_PREVIEW, optimize=True)
    print('saved', OUT_PREVIEW, out.size)

    qa = [
        ('qa_header', (330, 0, 1080, 92)),
        ('qa_header_full', (0, 0, 1408, 100)),
        ('qa_mid_label', (24, 425, 330, 600)),
        ('qa_side_label', (1080, 425, 1384, 600)),
        ('qa_top_center', (330, 78, 1080, 350)),
        ('qa_row1', (330, 86, 1080, 340)),
        ('qa_row2', (330, 340, 1080, 600)),
        ('qa_toggles', (330, 570, 1080, 680)),
        ('qa_meter_left', (0, 190, 350, 560)),
        ('qa_meter_right', (1060, 190, 1408, 560)),
        ('qa_knob_mid_recovery', (340, 90, 520, 340)),
        ('qa_knob_drywet', (620, 340, 790, 600)),
        ('qa_knob_zoom', (658, 426, 750, 518)),
        ('qa_knob_row1_zoom', (520, 182, 612, 274)),
        ('qa_plate_corner', (330, 80, 480, 190)),
    ]
    for name, (x0, y0, x1, y1) in qa:
        out.crop((x0 * S, y0 * S, x1 * S, y1 * S)).save(f'{QA}/{name}.png')
    out.resize((W, H), Image.LANCZOS).save(f'{QA}/preview_1x.png')


if __name__ == '__main__':
    static_base, geo = build_base(with_live=False)
    save_panel(static_base)
    preview_base, _ = build_base(with_live=True)
    save_preview(preview_base)
