#!/usr/bin/env python3
"""Javry Vari-Mu v2 - dark-navy 2U faceplate retouch + live preview renderer.

Run from anywhere:  python3 scratch/vst3-javry-vari-mu/tools/build_panel.py
Needs: Pillow, numpy, opencv-python (cv2).

Inputs (Resources/)
  source_photo_dark_navy.jpg       original 2U photo sent by 재선님 (1408 x 704)
  face_emblem_alpha.png            portrait emblem ink alpha (from the Javry Gold 2U panel)
  signature_jasonpark_alpha.png    JasonPark signature alpha (from scratch/sig/sign_rgba.png)
  fonts/Lobster-Regular.ttf        existing "Jasonpark" logo face

Outputs
  Resources/panel_bg.png           retouched faceplate, 1408 x 704 RGB (static hardware only)
  downloads/javry_vari_mu_preview.png   preview with live elements drawn, 2816 x 1408 (2x)

Working canvas S = 2 (2816 x 1408); every coordinate below is in design px (1408 x 704).
Geometry here mirrors Source/PluginEditor.h exactly (knob centres, toggle slots, dial angles).
"""
import math
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 2
W, H = 1408, 704
HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.abspath(os.path.join(HERE, '..', 'Resources'))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
SRC = f'{RES}/source_photo_dark_navy.jpg'                       # original dark-navy 2U photo (1408 x 704)
OUT_BG = f'{RES}/panel_bg.png'                                   # retouched faceplate (1408 x 704)
OUT_PREVIEW = f'{ROOT}/downloads/javry_vari_mu_preview.png'      # preview with live elements (2816 x 1408)
OUT_2X = f'{ROOT}/tmp/varimu_v2/panel_bg_2x.png'
QA = f'{ROOT}/tmp/varimu_v2/qa'
WORK = f'{ROOT}/tmp/varimu_v2/work'

# original assets found in the earlier plugins, copied into Resources/
FACE_ALPHA = f'{RES}/face_emblem_alpha.png'                      # ink coverage of the portrait (from Javry Gold 2U panel)
SIGN_ALPHA = f'{RES}/signature_jasonpark_alpha.png'              # trimmed alpha of the JasonPark signature (scratch/sig/sign_rgba.png)

F_LOBSTER = f'{RES}/fonts/Lobster-Regular.ttf'                   # existing Jasonpark logo face (OFL)
F_SANS = '/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf'
F_SANSB = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'

# ================================================================== shared geometry
# --- VU meter dials (gear = gain reduction dB, 0 at right +58 deg, 16 at left -58 deg)
METER_L = dict(x0=54.0, y0=112.0, x1=422.0, y1=294.5, cx=238.0, py=291.0)
METER_R = dict(x0=985.0, y0=112.0, x1=1354.0, y1=294.5, cx=1169.5, py=291.0)
DIAL_R = 143.0
DIAL_HALF_DEG = 58.0
DIAL_MAX_DB = 16.0


def dial_angle(gr):
    """deg, 0 = up, positive clockwise.  0 dB -> +58 deg (right), 16 dB -> -58 deg (left)."""
    return DIAL_HALF_DEG - gr * (2.0 * DIAL_HALF_DEG / DIAL_MAX_DB)


def arc_pt(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


# --- ten knobs on the centre plate (measured from the photo)
KNOBS = [
    # (col, row, id, cx, cy, discrete)
    ('recoveryL', 0, 0, 509.8, 178.2, True),
    ('outputL',   1, 0, 607.2, 177.2, False),
    ('dualInput', 2, 0, 704.2, 179.2, False),
    ('outputR',   3, 0, 801.2, 177.8, False),
    ('recoveryR', 4, 0, 898.5, 178.2, True),
    ('thresholdL', 0, 1, 509.5, 397.5, False),
    ('attackL',    1, 1, 606.2, 396.8, False),
    ('mix',        2, 1, 703.5, 397.8, False),
    ('attackR',    3, 1, 801.2, 395.8, False),
    ('thresholdR', 4, 1, 898.2, 396.8, False),
]
KNOB_PTR_R0 = 2.6
KNOB_PTR_R1 = 20.6
KNOB_PTR_W = 3.2
KNOB_CAP_R = 23.0

# value read-out row centres (measured from the printed values in the photo)
VALUE_Y = {0: 224.0, 1: 439.5}
VALUE_FONT_H = 11.2

# --- seven toggle switches
TOGGLES = [
    # (id, x, slot_y, led_y, ledArgb)
    ('limit',    560.0, 283.5, 257.0, 0xffffb248),
    ('midSide',  849.0, 283.5, 257.0, 0xffc9b6ff),
    ('link',     560.0, 516.5, 487.0, 0xff7df0c0),
    ('autoGain', 705.5, 516.5, 487.0, 0xff8fe8ff),
    ('hpSc',     849.0, 516.5, 487.0, 0xffffc76b),
    ('tbar',     560.0, 590.0, 561.5, 0xffffa06e),
    ('bypass',   849.0, 590.0, 561.5, 0xffff5c4a),
]
TOG_HALF_W = 20.5
TOG_HALF_H = 7.5
TOG_BALL_R = 6.8
TOG_BALL_DX = 16.5

# --- channel LEDs: (not present on the dark-navy photo) -> keep off-screen? no: use the meter glasses corners? (unused)

# ================================================================== helpers
def load_canvas():
    im = Image.open(SRC).convert('RGB')
    assert im.size == (W, H), im.size
    return np.asarray(im.resize((W * S, H * S), Image.LANCZOS)).astype(np.float32)


def font(path, px):
    return ImageFont.truetype(path, int(round(px * S)))


def text_w(fnt, s, spacing=0.0):
    if not s:
        return 0.0
    if spacing == 0:
        return fnt.getlength(s)
    return sum(fnt.getlength(ch) + spacing * S for ch in s) - spacing * S


def stamp_text_ink_center(base_rgba, cx, cy, s, fnt, fill, spacing=0.0, alpha=255):
    """Draw text so that the CENTRE OF ITS INK BBOX lands exactly on (cx, cy)."""
    tw, th = int(420 * S), int(90 * S)
    mask = Image.new('L', (tw, th), 0)
    md = ImageDraw.Draw(mask)
    asc, desc = fnt.getmetrics()
    wlen = text_w(fnt, s, spacing)
    if spacing == 0:
        md.text((10 * S, 20 * S - (asc + desc) / 2.0 + asc), s, font=fnt, fill=255)
    else:
        ccx = 10 * S
        for ch in s:
            md.text((ccx, 20 * S - (asc + desc) / 2.0 + asc), ch, font=fnt, fill=255)
            ccx += fnt.getlength(ch) + spacing * S
    m = np.asarray(mask).astype(np.float32) / 255.0
    ys, xs = np.where(m > 0.05)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    sub = m[y0:y1, x0:x1]
    lay = np.dstack([np.full_like(sub, fill[0]), np.full_like(sub, fill[1]), np.full_like(sub, fill[2]),
                     np.clip(sub * alpha, 0, 255)]).astype(np.uint8)
    X = int(round(cx * S - (x1 - x0) / 2.0))
    Y = int(round(cy * S - (y1 - y0) / 2.0))
    base_rgba.alpha_composite(Image.fromarray(lay, 'RGBA'), (X, Y))
    return base_rgba


def draw_text(draw, x, y, s, fnt, fill, anchor='mm', spacing=0.0, alpha=255):
    """x,y design px; anchor 'mm' centre, 'lm' left-middle, 'rm' right-middle."""
    w = text_w(fnt, s, spacing)
    asc, desc = fnt.getmetrics()
    tx = x * S
    if anchor[0] == 'm':
        tx -= w / 2.0
    elif anchor[0] == 'r':
        tx -= w
    ty = y * S - (asc + desc) / 2.0
    col = (fill[0], fill[1], fill[2], alpha)
    if spacing == 0:
        draw.text((tx, ty), s, font=fnt, fill=col)
    else:
        cx = tx
        for ch in s:
            draw.text((cx, ty), ch, font=fnt, fill=col)
            cx += fnt.getlength(ch) + spacing * S


def brushed_fill(arr, x0, y0, x1, y1, src_dx=None, feather=3.0, seed=5):
    """Row-wise horizontal fill of a rect (design px): every row is linearly interpolated
    between the clean columns just outside the rect, so the horizontal brushed-metal
    streaks run straight through.  feather = soft blend of the top/bottom rows."""
    X0, Y0, X1, Y1 = int(round(x0 * S)), int(round(y0 * S)), int(round(x1 * S)), int(round(y1 * S))
    w = X1 - X0
    out = arr.copy()
    fpx = max(1, int(round(feather * S)))
    pad = int(7 * S)
    ramp = np.linspace(0, 1, fpx + 2, dtype=np.float32)[1:-1]
    wy = np.ones(Y1 - Y0, np.float32)
    wy[:fpx] = ramp
    wy[-fpx:] = ramp[::-1]
    rng = np.random.default_rng(seed)
    t = np.linspace(0, 1, w, dtype=np.float32)[:, None]
    for yy in range(Y0, Y1):
        L = arr[yy, X0 - pad:X0 - 1].mean(axis=0)
        R = arr[yy, X1 + 2:X1 + 1 + pad].mean(axis=0)
        fill = L[None, :] * (1 - t) + R[None, :] * t
        # fine brushed grain: per-row jitter + per-pixel noise
        fill = fill + rng.normal(0.0, 1.0, (1, 1)).astype(np.float32) + rng.normal(0.0, 0.9, (w, 1)).astype(np.float32)
        wv = wy[yy - Y0]
        out[yy, X0:X1] = arr[yy, X0:X1] * (1 - wv) + fill * wv
    return out


def rect_fill(arr, x0, y0, x1, y1, exclude_circle=None, seed=1, grain=1.0):
    """Smooth 2-D push-pull fill of a rect (design px) + brushed grain.
    Fills from ALL four sides, so soft shadows / gradients around the erased mark survive."""
    X0, Y0, X1, Y1 = int(round(x0 * S)), int(round(y0 * S)), int(round(x1 * S)), int(round(y1 * S))
    mask = np.zeros(arr.shape[:2], bool)
    mask[Y0:Y1, X0:X1] = True
    if exclude_circle is not None:
        cx, cy, r = exclude_circle
        yy, xx = np.mgrid[Y0:Y1, X0:X1].astype(np.float32)
        d2 = ((xx + 0.5) / S - cx) ** 2 + ((yy + 0.5) / S - cy) ** 2
        mask[Y0:Y1, X0:X1] &= (d2 > r * r)
    out = pyramid_fill(arr, mask, noise=0.0, seed=seed)
    rng = np.random.default_rng(seed + 101)
    h, w = Y1 - Y0, X1 - X0
    n = rng.normal(0.0, 1.3, (h, 1, 1)).astype(np.float32) + rng.normal(0.0, 0.9, (h, w, 1)).astype(np.float32)
    sub = out[Y0:Y1, X0:X1]
    m = mask[Y0:Y1, X0:X1]
    sub[m] = sub[m] + n[m] * grain
    return out


def pyramid_fill(arr, mask, noise=0.0, seed=1):
    """Smooth push-pull inpaint of masked pixels (mask: bool HxW, True = fill)."""
    img = arr.astype(np.float32)
    m = mask.astype(np.float32)                     # 1 = hole
    valid = 1.0 - m
    # build pyramid
    pyr = []
    v = valid.copy()
    cur = img * v[..., None]
    pyr.append((cur, v))
    while min(v.shape) > 4:
        cur = cv2.resize(cur, (max(1, cur.shape[1] // 2), max(1, cur.shape[0] // 2)), interpolation=cv2.INTER_AREA)
        v = cv2.resize(v, (max(1, v.shape[1] // 2), max(1, v.shape[0] // 2)), interpolation=cv2.INTER_AREA)
        cur = cur * 0 + cur  # already weighted
        pyr.append((cur, v))
    # top-down
    cur, v = pyr[-1]
    filled = cur / np.maximum(v[..., None], 1e-4)
    # where still invalid at coarsest level, use plain mean
    mean = img[valid > 0.5].mean(axis=0) if (valid > 0.5).any() else np.zeros(3, np.float32)
    bad = (v < 1e-3)
    filled[bad] = mean
    for lv in range(len(pyr) - 2, -1, -1):
        cur, v = pyr[lv]
        h, w = v.shape
        up = cv2.resize(filled, (w, h), interpolation=cv2.INTER_LINEAR)
        own = cur / np.maximum(v[..., None], 1e-4)
        wv = np.clip(v, 0, 1)[..., None]
        filled = own * wv + up * (1 - wv)
    out = img.copy()
    out[mask] = filled[mask]
    if noise > 0:
        rng = np.random.default_rng(seed)
        n = rng.normal(0, noise, size=(mask.sum(), 1)).astype(np.float32)
        out[mask] += n
    return out


def brushed_fill_mask_smart(arr, mask):
    """Fill arbitrary (text-ish) mask: horizontal row interpolation (brushed) + gentle blend."""
    out = arr.copy()
    ys = np.where(mask.any(axis=1))[0]
    for yy in ys:
        xs = np.where(mask[yy])[0]
        # split into runs
        runs = []
        st = xs[0]; prev = xs[0]
        for x in xs[1:]:
            if x == prev + 1:
                prev = x
            else:
                runs.append((st, prev)); st = x; prev = x
        runs.append((st, prev))
        for a, b in runs:
            pad = int(5 * S)
            L = out[yy, max(0, a - pad):a - 1].mean(axis=0) if a > pad else arr[yy, a - 1]
            R = out[yy, b + 2:b + 1 + pad].mean(axis=0) if b + 1 + pad < arr.shape[1] else arr[yy, b + 1]
            n = b - a + 1
            t = np.linspace(0, 1, n, dtype=np.float32)[:, None]
            out[yy, a:b + 1] = L[None, :] * (1 - t) + R[None, :] * t
    return out


def lum_of(a):
    return a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114


# ================================================================== 1. top logo
def step_top_logo(arr):
    # erase the photo's serif "JASONPARK" (photo: x 590..818, y 25..59)
    arr = rect_fill(arr, 584.0, 17.0, 824.0, 63.0, seed=21)

    # ---- "Jasonpark" in the existing Lobster face (same as Javry Gold / EQ-01 top logo)
    FSZ = 44.0
    fnt = font(F_LOBSTER, FSZ)
    s = 'Jasonpark'
    tw, th = int(340 * S), int(96 * S)
    mask = Image.new('L', (tw, th), 0)
    md = ImageDraw.Draw(mask)
    asc, desc = fnt.getmetrics()
    wlen = fnt.getlength(s)
    md.text((tw / 2 - wlen / 2, th / 2 - (asc + desc) / 2), s, font=fnt, fill=255)
    m = np.asarray(mask).astype(np.float32) / 255.0
    ys, xs = np.where(m > 0.02)
    ink_t, ink_b = ys.min(), ys.max()          # ink rows inside the mask
    # place the ink so it sits between the chassis top edge and the caption line (y 66)
    target_top = 16.0
    Y_off = int(round(target_top * S - ink_t))
    X_off = int(round(704.0 * S - (xs.min() + xs.max() + 1) / 2.0))

    base = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')

    # soft dark drop shadow below-right
    sh = np.zeros((th, tw, 4), np.float32)
    sh[..., 0:3] = 6
    sh[..., 3] = np.clip(m * 255.0, 0, 255)
    sh_img = Image.fromarray(sh.astype(np.uint8), 'RGBA').filter(ImageFilter.GaussianBlur(1.6 * S * 0.5))
    base.alpha_composite(sh_img, (X_off + int(1.4 * S), Y_off + int(2.2 * S)))

    # engraved dark keyline around the glyphs
    ed = cv2.GaussianBlur(m, (0, 0), 0.7 * S)
    ring = np.clip(cv2.dilate((ed > 0.35).astype(np.float32), np.ones((3, 3), np.uint8)) - (m > 0.3), 0, 1)
    ring = cv2.GaussianBlur(ring, (0, 0), 0.4 * S)
    kd = np.dstack([np.full_like(ring, 6), np.full_like(ring, 8), np.full_like(ring, 18), ring * 150.0]).astype(np.uint8)
    base.alpha_composite(Image.fromarray(kd, 'RGBA'), (X_off, Y_off))

    # silver fill: vertical gradient + top highlight band
    yy = np.arange(th, dtype=np.float32)[:, None]
    tt = np.clip((yy - ink_t) / max(1.0, (ink_b - ink_t)), 0, 1)
    top_c = np.array([251, 252, 255], np.float32)
    bot_c = np.array([176, 184, 208], np.float32)
    col = top_c[None, None, :] * (1 - tt[..., None]) + bot_c[None, None, :] * tt[..., None]
    col += (np.exp(-((tt - 0.28) / 0.10) ** 2) * 14.0)[..., None]
    col = np.repeat(col, tw, axis=1)
    fill = np.dstack([np.clip(col, 0, 255), m * 255.0]).astype(np.uint8)
    base.alpha_composite(Image.fromarray(fill, 'RGBA'), (X_off, Y_off))
    arr = np.asarray(base.convert('RGB')).astype(np.float32)
    return arr


# ================================================================== 2. VU meters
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


def step_meters(base_rgba):
    arr = np.asarray(base_rgba.convert('RGB')).astype(np.float32)
    for name, m in (('L', METER_L), ('R', METER_R)):
        arr = rebuild_glass_face(arr, m, seed=11 if name == 'L' else 17)
    cleaned = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    cleaned.save(f'{WORK}/meters_clean.png')
    for name, m in (('L', METER_L), ('R', METER_R)):
        cleaned = draw_meter_dial(cleaned, m, seed=11 if name == 'L' else 17)
    return cleaned


# ================================================================== 3. centre plate
def knob_pointer_mask(arr, cx, cy, r=KNOB_CAP_R - 0.5):
    X0, X1 = int((cx - r) * S), int((cx + r) * S) + 1
    Y0, Y1 = int((cy - r) * S), int((cy + r) * S) + 1
    sub = arr[Y0:Y1, X0:X1]
    lum = lum_of(sub)
    yy, xx = np.mgrid[Y0:Y1, X0:X1].astype(np.float32)
    dist = np.sqrt(((xx + 0.5) / S - cx) ** 2 + ((yy + 0.5) / S - cy) ** 2)
    med = cv2.medianBlur(lum.astype(np.uint8), 31).astype(np.float32)
    ptr = (lum > med + 38) & (dist < r)
    ptr = cv2.dilate(ptr.astype(np.uint8), cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (int(2.6 * S) | 1, int(2.6 * S) | 1)))
    full = np.zeros(arr.shape[:2], bool)
    full[Y0:Y1, X0:X1] = ptr > 0
    return full


def draw_slot(lay, tx, sy):
    """Empty toggle slot recess (stadium): dark vertical gradient + bottom rim highlight."""
    bx0, by0, bx1, by1 = tx - TOG_HALF_W, sy - TOG_HALF_H, tx + TOG_HALF_W, sy + TOG_HALF_H
    wpx, hpx = int(round((bx1 - bx0) * S)), int(round((by1 - by0) * S))
    v = np.linspace(0, 1, hpx, dtype=np.float32)[:, None]
    c0 = np.array([9, 9, 14], np.float32)
    c1 = np.array([26, 26, 33], np.float32)
    c2 = np.array([46, 46, 57], np.float32)
    col = np.where(v < 0.55, c0[None, :] * (1 - v / 0.55) + c1[None, :] * (v / 0.55),
                   c1[None, :] * (1 - (v - 0.55) / 0.45) + c2[None, :] * ((v - 0.55) / 0.45))
    gimg = Image.fromarray(np.clip(np.repeat(col[:, None, :], wpx, axis=1), 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    rmask = Image.new('L', (wpx, hpx), 0)
    ImageDraw.Draw(rmask).rounded_rectangle([0, 0, wpx - 1, hpx - 1], radius=int(TOG_HALF_H * S), fill=255)
    lay.paste(gimg, (int(round(bx0 * S)), int(round(by0 * S))), rmask)
    # rim highlight on the lower edge (bright, fading at the left end like the photo)
    rim = Image.new('RGBA', lay.size, (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    rd.rounded_rectangle([bx0 * S, by0 * S, bx1 * S, by1 * S], radius=TOG_HALF_H * S,
                         outline=(206, 208, 224, 200), width=int(round(1.35 * S)))
    ra = np.asarray(rim).astype(np.float32)
    Yg = np.arange(lay.size[1], dtype=np.float32)[:, None] / S
    Xg = np.arange(lay.size[0], dtype=np.float32)[None, :] / S
    fade_y = np.clip((Yg - (sy + 1.0)) / 3.2, 0, 1)
    fade_x = np.clip((Xg - (tx - 14.0)) / 10.0, 0, 1)
    ra[..., 3] *= (fade_y * fade_x)
    rim = Image.fromarray(np.clip(ra, 0, 255).astype(np.uint8), 'RGBA')
    lay.alpha_composite(rim)
    # top inner shadow
    d = ImageDraw.Draw(lay)
    d.rounded_rectangle([(tx - TOG_HALF_W + 1.0) * S, (sy - TOG_HALF_H + 0.4) * S,
                         (tx + TOG_HALF_W - 1.0) * S, (sy - TOG_HALF_H + 3.4) * S],
                        radius=3.0 * S, fill=(0, 0, 0, 150))
    # soft shadow thrown on the plate just under the slot
    sh = Image.new('RGBA', lay.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle([(tx - TOG_HALF_W + 1) * S, (sy + TOG_HALF_H - 1.5) * S,
                          (tx + TOG_HALF_W - 1) * S, (sy + TOG_HALF_H + 3.5) * S],
                         radius=4 * S, fill=(2, 2, 8, 150))
    sh = sh.filter(ImageFilter.GaussianBlur(1.6 * S))
    lay.alpha_composite(sh)


def step_plate(base_rgba):
    arr = np.asarray(base_rgba.convert('RGB')).astype(np.float32)

    # ---- (a) erase the baked white knob pointers
    pm = np.zeros(arr.shape[:2], bool)
    for (kid, col, row, cx, cy, disc) in KNOBS:
        pm |= knob_pointer_mask(arr, cx, cy)
    arr = pyramid_fill(arr, pm, noise=1.0, seed=3)
    Image.fromarray((pm * 255).astype(np.uint8)).save(f'{QA}/mask_knob_pointers.png')

    # ---- (b) erase printed value read-outs (live values are drawn by the editor)
    for (kid, col, row, cx, cy, disc) in KNOBS:
        if row == 0:
            arr = rect_fill(arr, cx - 28.0, 215.5, cx + 28.0, 231.5, seed=int(cx))
        else:
            arr = rect_fill(arr, cx - 31.0, 431.5, cx + 31.0, 446.5, seed=int(cx))

    # ---- (c) RECOVERY step label typo: "2" -> "8" (left & right)
    for (gx, gy) in ((543.3, 212.8), (929.3, 212.8)):
        arr = rect_fill(arr, gx - 4.3, gy - 4.6, gx + 5.2, gy + 5.4, seed=int(gx))

    # ---- (d) HP SC caption typo: "HP SC - 100 fIz" -> "HP SC - 100 Hz"
    arr = rect_fill(arr, 806.0, 493.8, 890.0, 508.5, exclude_circle=(849.0, 487.0, 8.6), seed=77)

    # ---- (e) toggle levers: erase baked chrome ball + slot, rebuild the empty recess
    for (tid, tx, sy, ly, argb) in TOGGLES:
        arr = rect_fill(arr, tx - 27.0, sy - 9.5, tx + 25.0, sy + 24.0, seed=int(tx))

    out = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    out.save(f'{WORK}/plate_clean.png')

    # ---- draw the new slot recesses, the "8" labels and the fixed HP caption
    lay = Image.new('RGBA', out.size, (0, 0, 0, 0))
    for (tid, tx, sy, ly, argb) in TOGGLES:
        draw_slot(lay, tx, sy)
    out = Image.alpha_composite(out, lay)

    # step labels "8" (centred on the ink of the erased "2", same cap height / tone as "0.2" / "0.4")
    f_step = font(F_SANSB, 11.6)
    for (gx, gy) in ((543.3, 212.8), (929.3, 212.8)):
        out = stamp_text_ink_center(out, gx, gy, '8', f_step, (202, 204, 214))

    # HP SC caption
    f_cap = font(F_SANSB, 10.2)
    out = stamp_text_ink_center(out, 847.5, 499.6, 'HP SC - 100 Hz', f_cap, (222, 222, 234), spacing=0.12)
    return out


# ================================================================== 4. watermark, face, signature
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


def extract_face_alpha():
    """Ink coverage (0..1) of the drawn portrait (Resources/face_emblem_alpha.png,
    extracted from the Javry Gold Saturator 2U panel: Resources/face_emblem_source.png)."""
    return np.asarray(Image.open(FACE_ALPHA).convert('L')).astype(np.float32) / 255.0


def extract_sign_alpha():
    """Alpha of the JasonPark signature (Resources/signature_jasonpark_source.png ->
    trimmed alpha in Resources/signature_jasonpark_alpha.png)."""
    return np.asarray(Image.open(SIGN_ALPHA).convert('L')).astype(np.float32) / 255.0


def stamp_alpha(base_rgba, alpha, cx, cy, height_px, color_top, color_bot, shadow=True, emboss=True):
    """Resize alpha to height_px (design px) preserving aspect and composite as silk-screen print."""
    ha, wa = alpha.shape
    th, tw = int(round(height_px * S)), int(round(wa * (height_px / ha)))
    al = cv2.resize(alpha.astype(np.float32), (tw, th), interpolation=cv2.INTER_AREA)
    yy = np.linspace(0, 1, th, dtype=np.float32)[:, None, None]
    col = np.array(color_top, np.float32) * (1 - yy) + np.array(color_bot, np.float32) * yy
    col = np.repeat(col, tw, axis=1)

    X0 = int(round(cx * S - tw / 2))
    Y0 = int(round(cy * S - th / 2))

    base = base_rgba.copy()
    if shadow:
        sh = np.zeros((th + 12, tw + 12, 4), np.float32)
        sh[6:6 + th, 6:6 + tw, 0:3] = 4
        sh[6:6 + th, 6:6 + tw, 3] = np.clip(al * 0.62, 0, 1) * 255
        sh_img = Image.fromarray(sh.astype(np.uint8), 'RGBA').filter(ImageFilter.GaussianBlur(1.1 * S * 0.6))
        base.alpha_composite(sh_img, (X0 - 6 + int(1.2 * S), Y0 - 6 + int(1.5 * S)))

    if emboss:
        hl = np.zeros((th + 8, tw + 8, 4), np.float32)
        hl[4:4 + th, 4:4 + tw, 0:3] = 255
        hl[4:4 + th, 4:4 + tw, 3] = np.clip(al * 0.30, 0, 1) * 255
        hl_img = Image.fromarray(hl.astype(np.uint8), 'RGBA').filter(ImageFilter.GaussianBlur(0.5 * S * 0.6))
        base.alpha_composite(hl_img, (X0 - 4 - int(0.5 * S), Y0 - 4 - int(0.6 * S)))

    layer = np.dstack([np.clip(col, 0, 255), np.clip(al, 0, 1) * 255.0]).astype(np.uint8)
    base.alpha_composite(Image.fromarray(layer, 'RGBA'), (X0, Y0))
    return base


def step_face_sign(base_rgba):
    fa = extract_face_alpha()
    sa = extract_sign_alpha()
    Image.fromarray((fa * 255).astype(np.uint8)).save(f'{WORK}/face_alpha.png')
    Image.fromarray((sa * 255).astype(np.uint8)).save(f'{WORK}/sign_alpha.png')

    # left VU meter bottom -> face emblem (silver silk-screen)
    base_rgba = stamp_alpha(base_rgba, fa, 238.0, 556.0, 176.0,
                            (240, 242, 250), (204, 210, 228), shadow=True, emboss=True)
    # right VU meter bottom -> JasonPark signature
    base_rgba = stamp_alpha(base_rgba, sa, 1169.5, 556.0, 112.0,
                            (244, 245, 252), (208, 212, 230), shadow=True, emboss=True)
    return base_rgba


# ================================================================== 5. live preview
def render_preview(base_rgba, state):
    """Draw the live elements (needles, knob pointers, values, toggle balls, LEDs) on an RGBA copy."""
    img = base_rgba.copy()
    lay = Image.new('RGBA', img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)

    # ---- VU needles: soft drop shadow -> tapered black needle -> glossy pivot cap
    S4 = S * 2                                             # 4x design supersampling for AA edges
    shl2 = Image.new('RGBA', img.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(shl2)
    lay4 = Image.new('RGBA', (img.size[0] * 2, img.size[1] * 2), (0, 0, 0, 0))
    d4 = ImageDraw.Draw(lay4)
    for ch, m in enumerate((METER_L, METER_R)):
        gr = max(0.0, min(DIAL_MAX_DB, state['needles'][ch]))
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

        # soft drop shadow (below / right offset, blurred)
        sd.polygon([((x + 1.9) * S, (y + 1.45) * S) for x, y in (P0, P1, P2, P3)], fill=(26, 18, 9, 125))

        # tapered needle body + faint centre sheen (4x layer)
        d4.polygon([(x * S4, y * S4) for x, y in (P0, P1, P2, P3)], fill=(24, 17, 11, 255))
        bx_, by_ = px_ + dx * 5.0, py_ + dy * 5.0
        tx_, ty_ = px_ + dx * (L - 7.0), py_ + dy * (L - 7.0)
        d4.line([bx_ * S4, by_ * S4, tx_ * S4, ty_ * S4], fill=(84, 64, 40, 85), width=int(round(0.5 * S4)))

        # glossy pivot cap (domed metal cap at the needle foot)
        def E(rx, ry_, fill, dx_=0.0, dy_=0.0):
            d4.ellipse([(px_ + dx_ - rx) * S4, (py_ + dy_ - ry_) * S4,
                        (px_ + dx_ + rx) * S4, (py_ + dy_ + ry_) * S4], fill=fill)
        E(4.3, 4.3, (18, 13, 7, 255))
        E(3.0, 3.0, (86, 64, 38, 255), dx_=-0.4, dy_=-0.7)
        E(1.5, 1.4, (158, 126, 82, 200), dx_=-0.7, dy_=-1.1)
        E(0.6, 0.6, (240, 218, 174, 215), dx_=-0.7, dy_=-1.2)

    shl2 = shl2.filter(ImageFilter.GaussianBlur(1.15 * S))
    img = Image.alpha_composite(img, shl2)
    img = Image.alpha_composite(img, lay4.resize(img.size, Image.LANCZOS))

    # ---- glass cover: subtle diagonal speculars + bottom reflection lines (over needle)
    img = draw_glass_gloss(img)

    # ---- knob pointers
    lay = Image.new('RGBA', img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    for (kid, col, row, cx, cy, disc) in KNOBS:
        t = state['knobs'][kid]
        if disc:
            i = int(round(t * 4))
            ang = -135 + 270 * i / 4.0
        else:
            ang = -135 + 270 * t
        p0 = arc_pt(cx, cy, KNOB_PTR_R0, ang)
        p1 = arc_pt(cx, cy, KNOB_PTR_R1, ang)
        d.line([(p0[0] + 1.2) * S, (p0[1] + 1.4) * S, (p1[0] + 1.2) * S, (p1[1] + 1.4) * S],
               fill=(4, 4, 10, 170), width=int(round(KNOB_PTR_W * 1.1 * S)))
        d.line([p0[0] * S, p0[1] * S, p1[0] * S, p1[1] * S], fill=(246, 243, 232, 255),
               width=int(round(KNOB_PTR_W * S)))
        d.ellipse([(cx - 2.4) * S, (cy - 2.4) * S, (cx + 2.4) * S, (cy + 2.4) * S], fill=(240, 236, 226, 255))
    img = Image.alpha_composite(img, lay)

    # ---- value read-outs
    lay = Image.new('RGBA', img.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    f_val = font(F_SANSB, VALUE_FONT_H)
    for (kid, col, row, cx, cy, disc) in KNOBS:
        s = state['text'].get(kid, '')
        draw_text(d, cx, VALUE_Y[row], s, f_val, (238, 236, 230), 'mm', spacing=0.25)
    img = Image.alpha_composite(img, lay)

    # ---- toggles: chrome ball + LED
    LED = {t[0]: t[4] for t in TOGGLES}
    for (tid, tx, sy, ly, argb) in TOGGLES:
        on = bool(state['toggles'].get(tid, False))
        col = ((argb >> 16) & 255, (argb >> 8) & 255, argb & 255)
        bx = tx + (TOG_BALL_DX if on else -TOG_BALL_DX)
        by = sy - 0.6
        # ball shadow
        sh = Image.new('RGBA', img.size, (0, 0, 0, 0))
        sd = ImageDraw.Draw(sh)
        r = TOG_BALL_R
        sd.ellipse([(bx - r + 0.8) * S, (by - r + 1.4) * S, (bx + r + 0.8) * S, (by + r + 1.4) * S],
                   fill=(2, 2, 8, 190))
        sh = sh.filter(ImageFilter.GaussianBlur(1.2 * S * 0.5))
        img = Image.alpha_composite(img, sh)

        # chrome ball (radial gradient baked in a small RGBA patch)
        rr = int(r * S) + 2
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
        pimg = Image.fromarray(patch.astype(np.uint8), 'RGBA')
        lay2 = Image.new('RGBA', img.size, (0, 0, 0, 0))
        lay2.paste(pimg, (int(bx * S) - rr, int(by * S) - rr), pimg)
        img = Image.alpha_composite(img, lay2)

        # LED
        ledlay = Image.new('RGBA', img.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(ledlay)
        if on:
            ld.ellipse([(tx - 13) * S, (ly - 13) * S, (tx + 13) * S, (ly + 13) * S], fill=col + (150,))
            ledlay = ledlay.filter(ImageFilter.GaussianBlur(3.0 * S))
            img = Image.alpha_composite(img, ledlay)
            ledlay = Image.new('RGBA', img.size, (0, 0, 0, 0))
            ld = ImageDraw.Draw(ledlay)
            ld.ellipse([(tx - 5.6) * S, (ly - 5.6) * S, (tx + 5.6) * S, (ly + 5.6) * S],
                       fill=tuple(int(c * 0.9 + 25) for c in col) + (235,))
            ld.ellipse([(tx - 3.0) * S, (ly - 3.6) * S, (tx + 0.4) * S, (ly - 0.4) * S], fill=(255, 255, 255, 215))
        else:
            ld.ellipse([(tx - 5.6) * S, (ly - 5.6) * S, (tx + 5.6) * S, (ly + 5.6) * S],
                       fill=tuple(int(c * 0.22 + 20) for c in col) + (120,))
            ld.ellipse([(tx - 3.0) * S, (ly - 3.6) * S, (tx + 0.4) * S, (ly - 0.4) * S], fill=(255, 255, 255, 130))
        img = Image.alpha_composite(img, ledlay)

    return img


# ================================================================== main
def build_bg():
    os.makedirs(WORK, exist_ok=True)
    os.makedirs(QA, exist_ok=True)
    arr = load_canvas()
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).save(f'{WORK}/00_source_2x.png')

    arr = step_top_logo(arr)
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).save(f'{WORK}/01_top_logo.png')

    base = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    base = step_meters(base)
    base.save(f'{WORK}/02_meters.png')

    base = step_plate(base)
    base.save(f'{WORK}/03_plate.png')

    base = step_watermark(base)
    base = step_face_sign(base)
    base.save(f'{WORK}/04_final_2x.png')
    return base


def save_panel(base_rgba):
    out = base_rgba.convert('RGB').resize((W, H), Image.LANCZOS)
    out.save(OUT_BG, optimize=True)
    base_rgba.convert('RGB').save(OUT_2X)
    print('saved', OUT_BG)


def default_state():
    return {
        'needles': [3.2, 2.4],
        'knobs': {
            'recoveryL': 2 / 4.0, 'outputL': (0.0 + 12.0) / 36.0, 'dualInput': 3.0 / 12.0,
            'outputR': (0.0 + 12.0) / 36.0, 'recoveryR': 3 / 4.0,
            'thresholdL': (-10.0 + 40.0) / 46.0, 'attackL': (30.0 - 25.0) / 45.0,
            'mix': 1.0, 'attackR': (50.0 - 25.0) / 45.0, 'thresholdR': (-16.0 + 40.0) / 46.0,
        },
        'toggles': {'limit': False, 'midSide': False, 'link': True, 'hpSc': False,
                    'tbar': False, 'autoGain': False, 'bypass': False},
        'text': {
            'recoveryL': '0.6 s', 'outputL': '0.0 dB', 'dualInput': '+3.0 dB', 'outputR': '0.0 dB',
            'recoveryR': '4 s', 'thresholdL': '-10.0 dB', 'attackL': '30 ms', 'mix': '100 %',
            'attackR': '50 ms', 'thresholdR': '-16.0 dB',
        },
    }


def save_preview(base_rgba, state=None):
    state = state or default_state()
    prev = render_preview(base_rgba, state)
    prev.convert('RGB').save(OUT_PREVIEW, optimize=True)
    print('saved', OUT_PREVIEW)
    return prev


if __name__ == '__main__':
    base = build_bg()
    save_panel(base)
    prev = save_preview(base)
