#!/usr/bin/env python3
"""Javry Vari-Mu 2U (1408x704 design grid) panel builder + preview renderer.

Outputs
  scratch/vst3-javry-vari-mu/Resources/panel_bg.png   1408x704 RGB (static faceplate)
  downloads/javry_vari_mu_preview.png                 2816x1408 RGB (preview, live elements drawn)

Working scale S = 2 (all geometry is written in design px and multiplied by S).
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 2
W, H = 1408, 704

ROOT = '/workspace'
BASE_AI = f'{ROOT}/tmp/varimu_art/base_ai.png'
OUT_BG = f'{ROOT}/scratch/vst3-javry-vari-mu/Resources/panel_bg.png'
OUT_PREVIEW = f'{ROOT}/downloads/javry_vari_mu_preview.png'
SRC_BG = f'{ROOT}/tmp/varimu_art/panel_bg_2x.png'

F_LOBSTER = f'{ROOT}/tmp/fonts/Lobster-Regular.ttf'
F_SANS = '/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf'
F_SANSB = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
F_MONO = '/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf'

# ------------------------------------------------------------------ geometry
CORNER = 16
SLOTS = [(48, 36), (1360, 36), (48, 668), (1360, 668)]
SLOT_W, SLOT_H = 58, 26

METER_L = dict(x0=26, y0=92, x1=446, y1=428, px=236, py=404, R=236)
METER_R = dict(x0=962, y0=92, x1=1382, y1=428, px=1172, py=404, R=236)

PX0, PY0, PX1, PY1 = 456, 86, 952, 634
COLS = [512, 608, 704, 800, 896]
ROW1_Y, ROW2_Y = 180, 396
KNOB_R = 24
TICK_R0, TICK_R1 = 31, 37

VALUE_Y_ROW1, VALUE_Y_ROW2 = 224, 440

# toggles: (x, y, caption_or_None, left, right, param)
TOGGLES = [
    (560, 284, None, 'COMPRESS', 'LIMIT', 'limit'),
    (848, 284, None, 'L-R', 'M-S', 'midSide'),
    (560, 516, 'LINK', 'OFF', 'ON', 'link'),
    (704, 516, 'AUTO GAIN - ISO 226', 'OFF', 'ON', 'autoGain'),
    (848, 516, 'HP SC - 100 Hz', 'OFF', 'ON', 'hpSidechain'),
    (560, 590, None, 'STD', 'T-BAR', 'tbar'),
    (848, 590, 'BYPASS', 'OFF', 'ON', 'bypass'),
]

# knobs (column index, row, label, caption, kind)
KNOBS = [
    (0, 1, 'RECOVERY', '', 'disc', 'recoveryL'),
    (1, 1, 'OUTPUT', '-12...+24 dB', 'cont', 'outputL'),
    (2, 1, 'DUAL INPUT', '0...+12 dB', 'cont', 'dualInput'),
    (3, 1, 'OUTPUT', '-12...+24 dB', 'cont', 'outputR'),
    (4, 1, 'RECOVERY', '', 'disc', 'recoveryR'),
    (0, 2, 'THRESHOLD', '-40...+6 dB', 'cont', 'thresholdL'),
    (1, 2, 'ATTACK', '25 - 70 ms', 'cont', 'attackL'),
    (2, 2, 'DRY / WET', '0 - 100 %', 'cont', 'mix'),
    (3, 2, 'ATTACK', '25 - 70 ms', 'cont', 'attackR'),
    (4, 2, 'THRESHOLD', '-40...+6 dB', 'cont', 'thresholdR'),
]

# ------------------------------------------------------------------ colours
C_TEXT_LIGHT = (236, 229, 248)
C_TEXT_DIM = (176, 164, 198)
C_ENGRAVE = (76, 62, 99)
C_ENGRAVE_HI = (232, 222, 246)
C_RED = (196, 40, 44)


def font(path, px):
    return ImageFont.truetype(path, int(round(px * S)))


def px(v):
    return v * S


def new_layer(size=None):
    if size is None:
        size = (W * S, H * S)
    return Image.new('RGBA', size, (0, 0, 0, 0))


def composite(base, layer):
    return Image.alpha_composite(base, layer)


# ------------------------------------------------------------------ text helpers
def text_w(fnt, s, spacing=0.0):
    if not s:
        return 0.0
    if spacing == 0:
        return fnt.getlength(s)
    tot = 0.0
    for ch in s:
        tot += fnt.getlength(ch) + spacing * S
    return tot - spacing * S


def draw_text(draw, x, y, s, fnt, fill, anchor='mm', spacing=0.0, alpha=255):
    """x,y in design px. anchor: 'mm' centre, 'lm' left-middle, 'rm' right-middle."""
    if not s:
        return
    w = text_w(fnt, s, spacing)
    asc, desc = fnt.getmetrics()
    tw = px(x)
    if anchor[0] == 'm':
        tw -= w / 2.0
    elif anchor[0] == 'r':
        tw -= w
    ty = px(y) - (asc + desc) / 2.0
    col = (fill[0], fill[1], fill[2], alpha)
    if spacing == 0:
        draw.text((tw, ty), s, font=fnt, fill=col)
    else:
        cx = tw
        for ch in s:
            draw.text((cx, ty), ch, font=fnt, fill=col)
            cx += fnt.getlength(ch) + spacing * S


def draw_text_emboss(draw, x, y, s, fnt, dark, light, anchor='mm', spacing=0.0, off=1.1,
                     dark_alpha=235, light_alpha=150):
    draw_text(draw, x + off, y + off, s, fnt, light, anchor, spacing, light_alpha)
    draw_text(draw, x, y, s, fnt, dark, anchor, spacing, dark_alpha)


# ------------------------------------------------------------------ shapes
def rrect(draw, x0, y0, x1, y1, r, fill=None, outline=None, width=1):
    draw.rounded_rectangle([px(x0), px(y0), px(x1), px(y1)], radius=px(r), fill=fill,
                           outline=outline, width=int(round(px(width))))


def vgrad(w, h, top, bot):
    """vertical gradient RGBA image (w,h in pixels)."""
    t = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    col = (np.array(top, np.float32)[None, :] * (1 - t) + np.array(bot, np.float32)[None, :] * t)
    arr = np.repeat(col[:, None, :], w, axis=1)
    return arr  # (h,w,3) float


def add_radial(arr, cx, cy, R, color, strength, counter=False):
    """Add a radial color glow to arr (H,W,3 float32). coords in design px."""
    h, w = arr.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    dx = (xx - cx * S) / (R * S)
    dy = (yy - cy * S) / (R * S)
    d = np.sqrt(dx * dx + dy * dy)
    m = np.clip(1.0 - d, 0.0, 1.0) ** 2.0 * strength
    c = np.array(color, np.float32)
    if counter:
        arr[:] = arr * (1 - m[..., None]) + c[None, None, :] * m[..., None]
    else:
        arr[:] = arr + m[..., None] * c[None, None, :] * 0.0 + (c[None, None, :] - arr) * 0.0  # no-op
    return arr


# ------------------------------------------------------------------ chassis
def build_chassis():
    ai = Image.open(BASE_AI).convert('RGB').resize((W * S, H * S), Image.LANCZOS)
    arr = np.asarray(ai).astype(np.float32)

    # colour grade: lilac / lavender target (#B8A8CE ~ #9C8AB5), slightly more blue-violet
    mean = arr.mean(axis=(0, 1))
    target = np.array([178.0, 160.0, 200.0], np.float32)
    arr = arr * (target / mean)[None, None, :]

    # global lighting: soft top highlight, deeper bottom shadow, gentle vignette
    yy = np.linspace(0.0, 1.0, H * S, dtype=np.float32)[:, None]
    xx = np.linspace(0.0, 1.0, W * S, dtype=np.float32)[None, :]
    light = 1.0 + 0.10 * np.exp(-((yy - 0.06) / 0.16) ** 2) - 0.16 * np.clip((yy - 0.72) / 0.28, 0, 1) ** 1.6
    vig = 1.0 - 0.10 * (((xx - 0.5) * 2) ** 2 * 0.5 + ((yy - 0.5) * 2) ** 2 * 0.5)
    arr = arr * (light * vig)[..., None]
    # cool highlight sheen top-left, warm shadow bottom-right
    arr[..., 2] += 6.0 * np.exp(-((yy - 0.05) / 0.2) ** 2)
    arr[..., 0] -= 4.0 * np.clip((yy - 0.8) / 0.2, 0, 1)
    arr = np.clip(arr, 0, 255)

    # subtle brushed metal enhancement: fine horizontal streak noise
    rng = np.random.default_rng(7)
    streak = rng.normal(0.0, 1.0, size=(H * S, 1)).astype(np.float32)
    streak = np.repeat(streak, W * S, axis=1)
    streak_img = Image.fromarray(np.clip(streak * 30 + 128, 0, 255).astype(np.uint8), 'L').filter(
        ImageFilter.GaussianBlur(0.6))
    st = (np.asarray(streak_img).astype(np.float32) - 128.0) / 30.0
    arr = np.clip(arr + st[..., None] * 2.2, 0, 255)

    img = Image.fromarray(arr.astype(np.uint8), 'RGB').convert('RGBA')

    # rounded-corner alpha mask
    mask = Image.new('L', (W * S, H * S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W * S - 1, H * S - 1], radius=px(CORNER), fill=255)
    img.putalpha(mask)

    lay = new_layer()
    d = ImageDraw.Draw(lay)

    # chassis bevel: light top/left edge, dark bottom/right edge
    d.rounded_rectangle([px(1.2), px(1.2), W * S - px(1.2), H * S - px(1.2)], radius=px(CORNER),
                        outline=(255, 250, 255, 110), width=int(px(1.6)))
    d.rounded_rectangle([px(2.6), px(2.6), W * S - px(2.6), H * S - px(2.6)], radius=px(CORNER - 1),
                        outline=(60, 46, 80, 70), width=int(px(1.0)))
    img = composite(img, lay)

    # rack mounting slots (stadium cut-outs with inner shadow + rim highlight)
    for (sx, sy) in SLOTS:
        x0, y0, x1, y1 = sx - SLOT_W / 2, sy - SLOT_H / 2, sx + SLOT_W / 2, sy + SLOT_H / 2
        lay = new_layer()
        d = ImageDraw.Draw(lay)
        # rim highlight (lower-right) and dark upper-left inner
        d.rounded_rectangle([px(x0 - 1.6), px(y0 - 1.6), px(x1 + 1.6), px(y1 + 1.6)], radius=px(SLOT_H / 2 + 1.6),
                            fill=(236, 228, 248, 140))
        img = composite(img, lay)
        lay = new_layer()
        d = ImageDraw.Draw(lay)
        d.rounded_rectangle([px(x0), px(y0), px(x1), px(y1)], radius=px(SLOT_H / 2), fill=(14, 10, 22, 255))
        d.rounded_rectangle([px(x0 + 0.5), px(y0 + 0.5), px(x1 - 0.5), px(y1 - 0.5)], radius=px(SLOT_H / 2),
                            outline=(70, 55, 95, 255), width=int(px(1.2)))
        # inner top shadow
        d.rounded_rectangle([px(x0 + 3), px(y0 + 1.2), px(x1 - 3), px(y0 + 7)], radius=px(3), fill=(0, 0, 0, 120))
        img = composite(img, lay)

    return img


# ------------------------------------------------------------------ screws
def draw_screw(img, cx, cy, r=4.6):
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    d.ellipse([px(cx - r - 1.2), px(cy - r - 1.2), px(cx + r + 1.2), px(cy + r + 1.2)], fill=(30, 20, 44, 90))
    d.ellipse([px(cx - r), px(cy - r), px(cx + r), px(cy + r)], fill=(228, 222, 236, 255))
    d.ellipse([px(cx - r * 0.82), px(cy - r * 0.82), px(cx + r * 0.82), px(cy + r * 0.82)],
              fill=(120, 108, 140, 255))
    d.ellipse([px(cx - r * 0.62), px(cy - r * 0.62), px(cx + r * 0.62), px(cy + r * 0.62)],
              fill=(190, 182, 204, 255))
    # cross slot
    d.line([px(cx - r * 0.5), px(cy), px(cx + r * 0.5), px(cy)], fill=(48, 38, 66, 255), width=int(px(1.3)))
    d.line([px(cx), px(cy - r * 0.5), px(cx), px(cy + r * 0.5)], fill=(48, 38, 66, 255), width=int(px(1.3)))
    return composite(img, lay)


# ------------------------------------------------------------------ meter
def arc_pt(cx, cy, r, deg):
    """deg: 0 = up (12 o'clock), positive clockwise."""
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def meter_angle(db):
    return 50.0 - db * (100.0 / 16.0)


def draw_meter(img, m):
    x0, y0, x1, y1 = m['x0'], m['y0'], m['x1'], m['y1']
    cx, py, R = m['px'], m['py'], m['R']

    # drop shadow of the bezel
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    d.rounded_rectangle([px(x0 + 1), px(y0 + 4), px(x1 + 3), px(y1 + 7)], radius=px(12), fill=(20, 12, 34, 150))
    lay = lay.filter(ImageFilter.GaussianBlur(px(4)))
    img = composite(img, lay)

    # bezel
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    rrect(d, x0, y0, x1, y1, 11, fill=(52, 44, 64, 255))
    img = composite(img, lay)
    # bezel gradient (dark plum-metal)
    gx = vgrad((x1 - x0) * S, (y1 - y0) * S, (74, 62, 90), (30, 24, 40))
    gimg = Image.fromarray(gx.astype(np.uint8), 'RGB').convert('RGBA')
    bmask = Image.new('L', ((x1 - x0) * S, (y1 - y0) * S), 0)
    ImageDraw.Draw(bmask).rounded_rectangle([0, 0, (x1 - x0) * S - 1, (y1 - y0) * S - 1], radius=px(11), fill=255)
    img.paste(gimg, (px(x0), px(y0)), bmask)

    lay = new_layer()
    d = ImageDraw.Draw(lay)
    # bezel highlight edge
    d.rounded_rectangle([px(x0 + 1.2), px(y0 + 1.2), px(x1 - 1.2), px(y1 - 1.2)], radius=px(10),
                        outline=(210, 200, 232, 90), width=int(px(1.4)))
    d.rounded_rectangle([px(x0 + 5), px(y0 + 5), px(x1 - 5), px(y1 - 5)], radius=px(7),
                        outline=(12, 8, 20, 200), width=int(px(2.2)))
    img = composite(img, lay)

    # face (ivory backlight)
    fx0, fy0, fx1, fy1 = x0 + 9, y0 + 9, x1 - 9, y1 - 9
    fw, fh = (fx1 - fx0) * S, (fy1 - fy0) * S
    face = vgrad(fw, fh, (250, 242, 222), (228, 214, 186)).astype(np.float32)
    # warm backlight glow centre-top
    yy, xx = np.mgrid[0:fh, 0:fw].astype(np.float32)
    dxn = (xx - fw * 0.5) / (fw * 0.5)
    dyn = (yy - fh * 0.35) / (fh * 0.6)
    glow = np.exp(-(dxn * dxn * 1.2 + dyn * dyn * 1.6))
    face += glow[..., None] * np.array([16, 12, 0], np.float32)
    # edge shading (inset shadow)
    ex = np.minimum(xx, fw - 1 - xx) / (18 * S)
    ey = np.minimum(yy, fh - 1 - yy) / (18 * S)
    edge = np.clip(np.minimum(ex, ey), 0, 1)
    face *= (0.78 + 0.22 * edge ** 0.6)[..., None]
    face_img = Image.fromarray(np.clip(face, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    fmask = Image.new('L', (fw, fh), 0)
    ImageDraw.Draw(fmask).rounded_rectangle([0, 0, fw - 1, fh - 1], radius=px(5), fill=255)
    img.paste(face_img, (px(fx0), px(fy0)), fmask)

    lay = new_layer()
    d = ImageDraw.Draw(lay)

    # ---- scale arc
    N_T = 16 * 4   # 0.25 dB steps
    pts_out, pts_in = [], []
    for i in range(N_T + 1):
        dbv = 16.0 * i / N_T
        a = meter_angle(dbv)
        pts_out.append((px(arc_pt(cx, py, R + 3, a)[0]), px(arc_pt(cx, py, R + 3, a)[1])))
        pts_in.append((px(arc_pt(cx, py, R - 1, a)[0]), px(arc_pt(cx, py, R - 1, a)[1])))
    # red zone arc (12 .. 16 dB)
    red_out, red_in = [], []
    for i in range(0, 17):
        dbv = 12.0 + 4.0 * i / 16
        a = meter_angle(dbv)
        red_out.append((px(arc_pt(cx, py, R + 3.5, a)[0]), px(arc_pt(cx, py, R + 3.5, a)[1])))
        red_in.append((px(arc_pt(cx, py, R - 1.5, a)[0]), px(arc_pt(cx, py, R - 1.5, a)[1])))
    d.polygon(red_out + red_in[::-1], fill=C_RED + (235,))
    # main arc (0 .. 12 dB)
    main_out, main_in = [], []
    for i in range(0, 49):
        dbv = 12.0 * i / 48
        a = meter_angle(dbv)
        main_out.append((px(arc_pt(cx, py, R + 3, a)[0]), px(arc_pt(cx, py, R + 3, a)[1])))
        main_in.append((px(arc_pt(cx, py, R - 1, a)[0]), px(arc_pt(cx, py, R - 1, a)[1])))
    d.polygon(main_out + main_in[::-1], fill=(28, 22, 34, 255))

    # ticks
    f_num = font(F_SANSB, 10.5)
    f_num_s = font(F_SANSB, 8.6)
    for dbv in range(0, 17):
        a = meter_angle(dbv)
        major = (dbv % 2 == 0)
        r_in = R - (11 if major else 6)
        p0 = arc_pt(cx, py, r_in, a)
        p1 = arc_pt(cx, py, R - 1.5, a)
        col = C_RED + (255,) if dbv > 12 else (28, 22, 34, 255)
        d.line([px(p0[0]), px(p0[1]), px(p1[0]), px(p1[1])], fill=col, width=int(px(1.8 if major else 1.1)))
        if major and dbv <= 12:
            lp = arc_pt(cx, py, R + 13.5, a)
            draw_text(d, lp[0], lp[1], str(dbv), f_num, (28, 22, 34), 'mm')
            dy = 1.0 if False else 0
            # fine ticks between integers
    for q in range(0, 64):
        dbv = q * 0.25
        if abs(dbv - round(dbv)) < 1e-6:
            continue
        a = meter_angle(dbv)
        p0 = arc_pt(cx, py, R - 3.5, a)
        p1 = arc_pt(cx, py, R - 1.5, a)
        col = C_RED + (255,) if dbv > 12 else (28, 22, 34, 255)
        d.line([px(p0[0]), px(p0[1]), px(p1[0]), px(p1[1])], fill=col, width=int(px(0.9)))
    # red peak numbers 14 / 16
    for dbv in (14, 16):
        a = meter_angle(dbv)
        lp = arc_pt(cx, py, R + 13.5, a)
        draw_text(d, lp[0], lp[1], str(dbv), f_num_s, C_RED, 'mm')

    # text on the face
    f_logo = font(F_LOBSTER, 46)
    draw_text(d, cx, 322, 'Javry', f_logo, (34, 26, 42), 'mm')
    f_cap = font(F_SANSB, 9.6)
    draw_text(d, cx, 366, 'GAIN REDUCTION  dB', f_cap, (58, 44, 70), 'mm', spacing=2.6)
    f_vu = font(F_SANSB, 19)
    draw_text(d, cx + 156, 330, 'VU', f_vu, (44, 34, 56), 'mm', spacing=1.5)
    # small model mark
    f_tiny = font(F_SANS, 6.8)
    draw_text(d, cx, 382, 'JAVRY AUDIO  VM-1', f_tiny, (110, 96, 120), 'mm', spacing=1.4)

    img = composite(img, lay)

    # glass reflection
    lay = new_layer()
    ga = np.zeros((H * S, W * S, 4), np.float32)
    yy, xx = np.mgrid[0:fh, 0:fw].astype(np.float32)
    diag = (xx / fw) * 0.7 + (yy / fh) * 0.5
    band = np.exp(-((diag - 0.42) / 0.10) ** 2) * 0.10 + np.exp(-((diag - 0.62) / 0.03) ** 2) * 0.05
    ga[px(fy0):px(fy0) + fh, px(fx0):px(fx0) + fw, 0] = 255
    ga[px(fy0):px(fy0) + fh, px(fx0):px(fx0) + fw, 1] = 255
    ga[px(fy0):px(fy0) + fh, px(fx0):px(fx0) + fw, 2] = 255
    ga[px(fy0):px(fy0) + fh, px(fx0):px(fx0) + fw, 3] = band * 255.0 * (fmask_arr(fw, fh) / 255.0)
    gl = Image.fromarray(np.clip(ga, 0, 255).astype(np.uint8), 'RGBA')
    img = composite(img, gl)

    # pivot hub (drawn over the face)
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    d.ellipse([px(cx - 10.5), px(py - 10.5), px(cx + 10.5), px(py + 10.5)], fill=(26, 20, 34, 255))
    d.ellipse([px(cx - 7.5), px(py - 7.5), px(cx + 7.5), px(py + 7.5)], fill=(78, 68, 96, 255))
    d.ellipse([px(cx - 3.4), px(py - 3.4), px(cx + 3.4), px(py + 3.4)], fill=(182, 172, 200, 255))
    img = composite(img, lay)
    return img


def fmask_arr(fw, fh):
    m = Image.new('L', (fw, fh), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, fw - 1, fh - 1], radius=px(5), fill=255)
    return np.asarray(m).astype(np.float32)


# ------------------------------------------------------------------ knob body
def draw_knob_body(img, cx, cy, r=KNOB_R):
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    # cast shadow
    d.ellipse([px(cx - r - 2), px(cy - r + 1.5), px(cx + r + 3.5), px(cy + r + 5.5)], fill=(8, 4, 16, 170))
    lay = lay.filter(ImageFilter.GaussianBlur(px(2.6)))
    img = composite(img, lay)

    # outer knurled ring
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    d.ellipse([px(cx - r), px(cy - r), px(cx + r), px(cy + r)], fill=(92, 84, 108, 255))
    n = 72
    for i in range(n):
        a0 = 2 * math.pi * i / n
        a1 = a0 + math.pi / n * 0.9
        p0 = (px(cx + (r - 4.5) * math.cos(a0)), px(cy + (r - 4.5) * math.sin(a0)))
        p1 = (px(cx + (r - 0.6) * math.cos(a0)), px(cy + (r - 0.6) * math.sin(a0)))
        p2 = (px(cx + (r - 4.5) * math.cos(a1)), px(cy + (r - 4.5) * math.sin(a1)))
        p3 = (px(cx + (r - 0.6) * math.cos(a1)), px(cy + (r - 0.6) * math.sin(a1)))
        shade = 206 if (i % 2 == 0) else 124
        col = (shade, shade - 8, min(255, shade + 16), 255)
        d.polygon([p0, p1, p3, p2], fill=col)
    # outer rim light
    d.ellipse([px(cx - r), px(cy - r), px(cx + r), px(cy + r)], outline=(236, 230, 248, 180), width=int(px(1.4)))
    img = composite(img, lay)

    # bevel ring + cap
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    d.ellipse([px(cx - r + 4.2), px(cy - r + 4.2), px(cx + r - 4.2), px(cy + r - 4.2)], fill=(48, 42, 60, 255))
    d.ellipse([px(cx - r + 5.2), px(cy - r + 5.2), px(cx + r - 5.2), px(cy + r - 5.2)], fill=(112, 102, 132, 255))
    img = composite(img, lay)

    # cap: dark gunmetal disc with soft radial highlight (top-left)
    cw = int(px(2 * (r - 6)))
    cap = np.zeros((cw, cw, 4), np.float32)
    yy, xx = np.mgrid[0:cw, 0:cw].astype(np.float32)
    c0 = (cw - 1) / 2.0
    dx = (xx - c0) / (cw / 2.0)
    dy = (yy - c0) / (cw / 2.0)
    dist = np.sqrt(dx * dx + dy * dy)
    inside = (dist <= 1.0)
    hl = np.exp(-(((dx + 0.30) ** 2 + (dy + 0.34) ** 2) / 0.10))
    shade = 0.42 + 0.45 * hl - 0.22 * np.clip(dist, 0, 1) ** 1.5
    base = np.array([126, 118, 148], np.float32)
    for c in range(3):
        cap[..., c] = base[c] * shade * (1.25 if c == 2 else 1.0)
    cap[..., 3] = np.where(inside, 255.0, 0.0)
    # antialias edge
    edge = np.clip((1.0 - dist) * (cw / 2.0), 0, 1)
    cap[..., 3] = np.minimum(cap[..., 3], edge * 255.0)
    capimg = Image.fromarray(np.clip(cap, 0, 255).astype(np.uint8), 'RGBA')
    img.alpha_composite(capimg, (int(px(cx - (r - 6))), int(px(cy - (r - 6)))))
    return img


def draw_knob_ticks(d, cx, cy, kind):
    r0, r1 = TICK_R0, TICK_R1
    if kind == 'disc':
        for i in range(5):
            ang = -135 + 270 * i / 4.0
            p0 = arc_pt(cx, cy, r0 - 1, ang)
            p1 = arc_pt(cx, cy, r1 + 2, ang)
            d.line([px(p0[0]), px(p0[1]), px(p1[0]), px(p1[1])], fill=(214, 204, 232, 235), width=int(px(2.0)))
    else:
        for i in range(21):
            ang = -135 + 270 * i / 20.0
            major = (i % 5 == 0)
            p0 = arc_pt(cx, cy, r0 - (0 if major else 2.5), ang)
            p1 = arc_pt(cx, cy, r1 + (1.5 if major else 0), ang)
            d.line([px(p0[0]), px(p0[1]), px(p1[0]), px(p1[1])],
                   fill=(214, 204, 232, 235 if major else 150), width=int(px(1.7 if major else 1.0)))


# ------------------------------------------------------------------ center plate
def draw_plate(img):
    # drop shadow
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    d.rounded_rectangle([px(PX0 + 2), px(PY0 + 6), px(PX1 + 4), px(PY1 + 9)], radius=px(18), fill=(24, 14, 40, 160))
    lay = lay.filter(ImageFilter.GaussianBlur(px(5)))
    img = composite(img, lay)

    # plate body gradient
    pw, ph = (PX1 - PX0) * S, (PY1 - PY0) * S
    g = vgrad(pw, ph, (52, 42, 64), (26, 20, 34)).astype(np.float32)
    yy, xx = np.mgrid[0:ph, 0:pw].astype(np.float32)
    # subtle top sheen and brushed texture
    g += (np.exp(-((yy - ph * 0.03) / (ph * 0.10)) ** 2) * 10.0)[..., None]
    rng = np.random.default_rng(11)
    br = rng.normal(0, 1, (ph, 1)).astype(np.float32) * 1.6
    g = np.clip(g + br[..., None], 0, 255)
    pimg = Image.fromarray(g.astype(np.uint8), 'RGB').convert('RGBA')
    pmask = Image.new('L', (pw, ph), 0)
    ImageDraw.Draw(pmask).rounded_rectangle([0, 0, pw - 1, ph - 1], radius=px(16), fill=255)
    img.paste(pimg, (px(PX0), px(PY0)), pmask)

    lay = new_layer()
    d = ImageDraw.Draw(lay)
    # plate edge highlights
    d.rounded_rectangle([px(PX0 + 1), px(PY0 + 1), px(PX1 - 1), px(PY1 - 1)], radius=px(15),
                        outline=(168, 152, 200, 110), width=int(px(1.5)))
    d.rounded_rectangle([px(PX0 + 3), px(PY0 + 3), px(PX1 - 3), px(PY1 - 3)], radius=px(13),
                        outline=(10, 6, 18, 170), width=int(px(1.4)))

    # ---- knob labels, captions, ticks
    f_lab = font(F_SANSB, 11.2)
    f_cap = font(F_SANS, 8.6)
    for (col, row, lab, cap, kind, pid) in KNOBS:
        cx = COLS[col]
        cy = ROW1_Y if row == 1 else ROW2_Y
        lab_y = 118 if row == 1 else 334
        cap_y = 133.5 if row == 1 else 349.5
        draw_text(d, cx, lab_y, lab, f_lab, C_TEXT_LIGHT, 'mm', spacing=1.4)
        if cap:
            draw_text(d, cx, cap_y, cap, f_cap, C_TEXT_DIM, 'mm', spacing=0.6)
        draw_knob_ticks(d, cx, cy, kind)
        if kind == 'disc':
            f_step = font(F_SANSB, 8.4)
            for i, s in enumerate(['0.2', '0.4', '0.6', '4', '8']):
                ang = -135 + 270 * i / 4.0
                tp = arc_pt(cx, cy, 46.5, ang)
                draw_text(d, tp[0], tp[1], s, f_step, C_TEXT_DIM, 'mm')

    # ---- toggles: slot recess + labels + captions
    f_tog = font(F_SANSB, 9.6)
    f_togc = font(F_SANSB, 7.9)
    for (tx, ty, cap, left, right, pid) in TOGGLES:
        if cap:
            draw_text(d, tx, ty - 15.5, cap, f_togc, C_TEXT_DIM, 'mm', spacing=1.3)
        draw_text(d, tx - 30, ty + 0.5, left, f_tog, C_TEXT_LIGHT, 'rm')
        draw_text(d, tx + 30, ty + 0.5, right, f_tog, C_TEXT_LIGHT, 'lm')
        # lever slot
        d.rounded_rectangle([px(tx - 23), px(ty - 8), px(tx + 23), px(ty + 8)], radius=px(8),
                            fill=(14, 10, 22, 255), outline=(96, 82, 122, 200), width=int(px(1.2)))
        d.rounded_rectangle([px(tx - 21), px(ty - 6.4), px(tx + 21), px(ty + 6.4)], radius=px(6.4),
                            outline=(6, 4, 12, 220), width=int(px(1.2)))
        # LED recess
        d.ellipse([px(tx - 5.6), px(ty - 28 - 5.6), px(tx + 5.6), px(ty - 28 + 5.6)], fill=(18, 13, 26, 255),
                  outline=(100, 88, 126, 220), width=int(px(1.2)))
        d.ellipse([px(tx - 3.2), px(ty - 28 - 3.2), px(tx + 3.2), px(ty - 28 + 3.2)], fill=(40, 32, 52, 255))

    # divider between the knob rows and the bottom switch strip
    d.line([px(PX0 + 26), px(468), px(PX1 - 26), px(468)], fill=(150, 136, 180, 55), width=int(px(1.0)))
    d.line([px(PX0 + 26), px(469.4), px(PX1 - 26), px(469.4)], fill=(8, 4, 14, 120), width=int(px(1.0)))

    img = composite(img, lay)

    # knob bodies on top
    for (col, row, lab, cap, kind, pid) in KNOBS:
        cx = COLS[col]
        cy = ROW1_Y if row == 1 else ROW2_Y
        img = draw_knob_body(img, cx, cy)

    # plate corner screws
    for (sx, sy) in [(PX0 + 20, PY0 + 20), (PX1 - 20, PY0 + 20), (PX0 + 20, PY1 - 20), (PX1 - 20, PY1 - 20)]:
        img = draw_screw(img, sx, sy, 4.4)
    return img


# ------------------------------------------------------------------ chassis prints
def draw_prints(img):
    lay = new_layer()
    d = ImageDraw.Draw(lay)

    # header
    f_logo = font(F_LOBSTER, 40)
    draw_text_emboss(d, 704, 42, 'Jasonpark', f_logo, C_ENGRAVE, C_ENGRAVE_HI, 'mm', off=1.3)
    f_head = font(F_SANSB, 13.0)
    draw_text_emboss(d, 704, 72, 'VARI-MU LIMITER COMPRESSOR', f_head, C_ENGRAVE, C_ENGRAVE_HI, 'mm',
                     spacing=4.2, off=1.0)

    # under-meter blocks
    f_ch = font(F_SANSB, 14.5)
    f_spec = font(F_SANS, 9.4)
    f_specb = font(F_SANSB, 9.4)
    left_lines = [
        ('PUSH-PULL CLASS-A VARIABLE MU', f_specb),
        ('5751 / 12AX7 DRIVER  -  12BH7 OUTPUT', f_spec),
        ('6386 / 5670 REMOTE CUT-OFF  -  12AL5 RECTIFIER', f_spec),
        ('NICKEL STACKED CORE TRANSFORMER  -  600 OHM', f_spec),
        ('8x LINEAR-PHASE OVERSAMPLING  -  64-BIT', f_spec),
    ]
    right_lines = [
        ('T-BAR 6BA6 x4 OPTION  /  5670 STANDARD', f_specb),
        ('5751 / 12AX7 DRIVER  -  12BH7 OUTPUT', f_spec),
        ('6386 / 6BA6 REMOTE CUT-OFF  -  12AL5 RECTIFIER', f_spec),
        ('NICKEL STACKED CORE TRANSFORMER  -  600 OHM', f_spec),
        ('8x LINEAR-PHASE OVERSAMPLING  -  64-BIT', f_spec),
    ]
    for i, (s, f) in enumerate(left_lines):
        draw_text_emboss(d, 70, 480 + i * 16.5, s, f, C_ENGRAVE, C_ENGRAVE_HI, 'lm', spacing=0.5, off=0.8,
                         dark_alpha=215, light_alpha=120)
    for i, (s, f) in enumerate(right_lines):
        draw_text_emboss(d, 1006, 480 + i * 16.5, s, f, C_ENGRAVE, C_ENGRAVE_HI, 'lm', spacing=0.5, off=0.8,
                         dark_alpha=215, light_alpha=120)
    draw_text_emboss(d, 70, 452, 'LEFT  /  MID', f_ch, C_ENGRAVE, C_ENGRAVE_HI, 'lm', spacing=2.2, off=1.0)
    draw_text_emboss(d, 1006, 452, 'RIGHT  /  SIDE', f_ch, C_ENGRAVE, C_ENGRAVE_HI, 'lm', spacing=2.2, off=1.0)

    f_note = font(F_SANS, 8.6)
    draw_text_emboss(d, 70, 578, 'VARIABLE-MU LIMITER COMPRESSOR  -  MODEL VM-1', f_note, C_ENGRAVE, C_ENGRAVE_HI,
                     'lm', spacing=1.0, off=0.8, dark_alpha=190, light_alpha=110)
    draw_text_emboss(d, 70, 594, 'JAVRY AUDIO  -  FEELGHOOD MUSIC', f_note, C_ENGRAVE, C_ENGRAVE_HI, 'lm',
                     spacing=1.0, off=0.8, dark_alpha=190, light_alpha=110)
    draw_text_emboss(d, 1006, 578, 'STEREO VARIABLE-BIAS TUBE LIMITER  -  2U', f_note, C_ENGRAVE, C_ENGRAVE_HI,
                     'lm', spacing=1.0, off=0.8, dark_alpha=190, light_alpha=110)
    draw_text_emboss(d, 1006, 594, 'MASTERING GRADE  -  CLASS A  -  TRANSFORMER BALANCED', f_note, C_ENGRAVE,
                     C_ENGRAVE_HI, 'lm', spacing=1.0, off=0.8, dark_alpha=190, light_alpha=110)

    # bottom centre: FeelGhood Music
    f_fgm = font(F_LOBSTER, 28)
    draw_text_emboss(d, 704, 668, 'FeelGhood Music', f_fgm, C_ENGRAVE, C_ENGRAVE_HI, 'mm', off=1.1)

    # channel LED recesses (under meters)
    for lx in (48, 984):
        d.ellipse([px(lx - 5.4), px(452 - 5.4), px(lx + 5.4), px(452 + 5.4)], fill=(24, 16, 34, 255),
                  outline=(104, 90, 130, 220), width=int(px(1.2)))
        d.ellipse([px(lx - 3.0), px(452 - 3.0), px(lx + 3.0), px(452 + 3.0)], fill=(46, 38, 60, 255))

    img = composite(img, lay)

    # chassis edge screws (left / right columns)
    for sx in (13.5, W - 13.5):
        for sy in (128, 292, 462, 626):
            img = draw_screw(img, sx, sy, 4.2)
    return img


# ------------------------------------------------------------------ live elements (preview + editor mirror)
def draw_live(img, state):
    """state: dict with needles (db per channel), knob values (0..1 per param),
       toggles (bool per param), text (label under each knob), chan_led (0..1 each)."""
    lay = new_layer()
    d = ImageDraw.Draw(lay)

    LED_COL = {
        'limit': (255, 178, 72), 'midSide': (201, 182, 255), 'link': (125, 240, 192),
        'hpSidechain': (255, 199, 107), 'tbar': (255, 160, 110), 'autoGain': (143, 232, 255),
        'bypass': (255, 92, 74),
    }

    # needles
    for ch, m in enumerate([METER_L, METER_R]):
        db = state['needles'][ch]
        ang = meter_angle(max(0.0, min(16.0, db)))
        a = math.radians(ang)
        dx, dy = math.sin(a), -math.cos(a)
        nx, ny = math.cos(a), math.sin(a)
        pxp, pyp = m['px'], m['py']
        L = 230.0
        w0, w1 = 2.3, 0.9
        # shadow
        off = 1.6
        sh = [(pxp + nx * w0 + off, pyp + ny * w0 + off * 0.6), (pxp - nx * w0 + off, pyp - ny * w0 + off * 0.6),
              (pxp + dx * L - nx * w1 + off, pyp + dy * L - ny * w1 + off * 0.6),
              (pxp + dx * L + nx * w1 + off, pyp + dy * L + ny * w1 + off * 0.6)]
        d.polygon([(px(x), px(y)) for x, y in sh], fill=(30, 20, 30, 70))
        needle = [(pxp + nx * w0, pyp + ny * w0), (pxp - nx * w0, pyp - ny * w0),
                  (pxp + dx * L - nx * w1, pyp + dy * L - ny * w1),
                  (pxp + dx * L + nx * w1, pyp + dy * L + ny * w1)]
        d.polygon([(px(x), px(y)) for x, y in needle], fill=(22, 16, 24, 255))
        # hub cap
        d.ellipse([px(pxp - 5.2), px(pyp - 5.2), px(pxp + 5.2), px(pyp + 5.2)], fill=(40, 32, 50, 255))
        d.ellipse([px(pxp - 2.2), px(pyp - 2.2), px(pxp + 2.2), px(pyp + 2.2)], fill=(200, 190, 216, 255))

    # knob pointers
    for (col, row, lab, cap, kind, pid) in KNOBS:
        cx = COLS[col]
        cy = ROW1_Y if row == 1 else ROW2_Y
        t = state['knobs'][pid]
        if kind == 'disc':
            i = int(round(t * 4))
            ang = -135 + 270 * i / 4.0
            t = i / 4.0
        else:
            ang = -135 + 270 * t
        p0 = arc_pt(cx, cy, 3.0, ang)
        p1 = arc_pt(cx, cy, 19.5, ang)
        # shadow
        d.line([px(p0[0] + 1.2), px(p0[1] + 1.4), px(p1[0] + 1.2), px(p1[1] + 1.4)], fill=(6, 4, 12, 170),
               width=int(px(3.6)))
        d.line([px(p0[0]), px(p0[1]), px(p1[0]), px(p1[1])], fill=(246, 241, 255, 255), width=int(px(3.2)))
        d.ellipse([px(cx - 2.3), px(cy - 2.3), px(cx + 2.3), px(cy + 2.3)], fill=(236, 228, 250, 255))

    img = composite(img, lay)

    # value texts under knobs
    lay = new_layer()
    d = ImageDraw.Draw(lay)
    f_val = font(F_SANSB, 10.2)
    for (col, row, lab, cap, kind, pid) in KNOBS:
        cx = COLS[col]
        vy = VALUE_Y_ROW1 if row == 1 else VALUE_Y_ROW2
        s = state['text'].get(pid, '')
        draw_text(d, cx, vy, s, f_val, (244, 238, 255), 'mm', spacing=0.4)
    img = composite(img, lay)

    # toggles: levers + LEDs
    for (tx, ty, cap, left, right, pid) in TOGGLES:
        on = bool(state['toggles'].get(pid, False))
        lx = tx + (11.0 if on else -11.0)
        # lever shadow
        lay = new_layer()
        d = ImageDraw.Draw(lay)
        d.ellipse([px(lx - 8.5), px(ty - 10.5), px(lx + 8.5), px(ty + 12.5)], fill=(4, 2, 10, 190))
        lay = lay.filter(ImageFilter.GaussianBlur(px(1.6)))
        img = composite(img, lay)
        # lever body: chrome bat
        lay = new_layer()
        d = ImageDraw.Draw(lay)
        n_y = 22
        for k in range(n_y):
            tt = k / (n_y - 1.0)
            y = ty - 10.5 + tt * 21.0
            wdt = 7.2 * math.sin(math.pi * (0.12 + 0.82 * tt)) ** 0.6
            shade = int(70 + 165 * (1.0 - tt) ** 1.3)
            col = (min(255, shade + 22), min(255, shade + 12), min(255, shade + 40), 255)
            d.line([px(lx - wdt), px(y), px(lx + wdt), px(y)], fill=col, width=int(px(1.05)))
        # highlight streak
        d.line([px(lx - 2.6), px(ty - 7.0), px(lx - 2.8), px(ty + 1.5)], fill=(255, 252, 255, 150), width=int(px(1.5)))
        d.ellipse([px(lx - 6.8), px(ty - 10.2), px(lx + 6.8), px(ty + 10.2)], outline=(40, 30, 56, 220), width=int(px(1.0)))
        img = composite(img, lay)

        # LED
        col = LED_COL.get(pid, (190, 180, 255))
        if on:
            glow = new_layer()
            gd = ImageDraw.Draw(glow)
            gd.ellipse([px(tx - 11), px(ty - 28 - 11), px(tx + 11), px(ty - 28 + 11)], fill=col + (120,))
            glow = glow.filter(ImageFilter.GaussianBlur(px(3.4)))
            img = composite(img, glow)
            lay = new_layer()
            d = ImageDraw.Draw(lay)
            d.ellipse([px(tx - 4.3), px(ty - 28 - 4.3), px(tx + 4.3), px(ty - 28 + 4.3)],
                      fill=tuple(int(c * 0.9 + 25) for c in col) + (255,))
            d.ellipse([px(tx - 2.0), px(ty - 28 - 2.4), px(tx + 0.6), px(ty - 28 - 0.2)], fill=(255, 255, 255, 210))
            img = composite(img, lay)
        else:
            lay = new_layer()
            d = ImageDraw.Draw(lay)
            d.ellipse([px(tx - 4.3), px(ty - 28 - 4.3), px(tx + 4.3), px(ty - 28 + 4.3)],
                      fill=tuple(int(c * 0.28 + 18) for c in col) + (255,))
            d.ellipse([px(tx - 2.4), px(ty - 28 - 2.8), px(tx + 0.2), px(ty - 28 - 0.6)], fill=(255, 255, 255, 70))
            img = composite(img, lay)

    # channel LEDs under meters
    for ch, lx in enumerate((48, 984)):
        b = state['chan_led'][ch]
        col = (150, 226, 255)
        if b > 0.02:
            glow = new_layer()
            gd = ImageDraw.Draw(glow)
            gd.ellipse([px(lx - 12), px(452 - 12), px(lx + 12), px(452 + 12)], fill=col + (int(120 * b),))
            glow = glow.filter(ImageFilter.GaussianBlur(px(3.2)))
            img = composite(img, glow)
        lay = new_layer()
        d = ImageDraw.Draw(lay)
        cc = tuple(int(c * (0.25 + 0.75 * b) + 12 * b) for c in col) + (255,)
        d.ellipse([px(lx - 4.0), px(452 - 4.0), px(lx + 4.0), px(452 + 4.0)], fill=cc)
        if b > 0.05:
            d.ellipse([px(lx - 2.0), px(452 - 2.4), px(lx + 0.4), px(452 - 0.4)], fill=(255, 255, 255, int(190 * b)))
        img = composite(img, lay)
    return img


# ------------------------------------------------------------------ main
def main():
    os.makedirs(os.path.dirname(OUT_BG), exist_ok=True)
    os.makedirs(os.path.dirname(OUT_PREVIEW), exist_ok=True)
    os.makedirs(os.path.dirname(SRC_BG), exist_ok=True)

    img = build_chassis()
    img = draw_prints(img)
    img = draw_meter(img, METER_L)
    img = draw_meter(img, METER_R)
    img = draw_plate(img)

    # static background source (2x) -> Resources/panel_bg.png (1408x704)
    img.convert('RGB').save(SRC_BG)
    bg = img.convert('RGB').resize((W, H), Image.LANCZOS)
    # restore rounded-corner transparency (alpha) on the downsampled panel
    alpha = Image.new('L', (W, H), 0)
    ImageDraw.Draw(alpha).rounded_rectangle([0, 0, W - 1, H - 1], radius=CORNER, fill=255)
    bg.putalpha(alpha)
    bg.save(OUT_BG)
    print('saved', OUT_BG, bg.size)

    # ---- preview state (live elements)
    state = {
        'needles': [3.2, 2.4],
        'knobs': {
            'recoveryL': 2 / 4.0, 'outputL': (0.0 + 12.0) / 36.0, 'dualInput': 3.0 / 12.0,
            'outputR': (0.0 + 12.0) / 36.0, 'recoveryR': 3 / 4.0,
            'thresholdL': (-16.0 + 40.0) / 46.0, 'attackL': (30.0 - 25.0) / 45.0,
            'mix': 1.0, 'attackR': (50.0 - 25.0) / 45.0, 'thresholdR': (-16.0 + 40.0) / 46.0,
        },
        'toggles': {'limit': False, 'midSide': False, 'link': True, 'hpSidechain': False,
                    'tbar': False, 'autoGain': False, 'bypass': False},
        'text': {
            'recoveryL': '0.6 s', 'outputL': '0.0 dB', 'dualInput': '+3.0 dB', 'outputR': '0.0 dB',
            'recoveryR': '4.0 s', 'thresholdL': '-16.0 dB', 'attackL': '30 ms', 'mix': '100 %',
            'attackR': '50 ms', 'thresholdR': '-16.0 dB',
        },
        'chan_led': [0.9, 0.8],
    }
    prev = draw_live(img.copy(), state)
    prev.convert('RGB').save(OUT_PREVIEW)
    print('saved', OUT_PREVIEW, prev.size)

    # QA crops
    qa = f'{ROOT}/tmp/varimu_art/qa'
    os.makedirs(qa, exist_ok=True)
    prev.convert('RGB').resize((W, H), Image.LANCZOS).save(f'{qa}/preview_1x.png')
    prev.convert('RGB').crop((0, 0, 900 * S // 1, 470 * S)).save(f'{qa}/crop_left_meter.png')
    prev.convert('RGB').crop((900, 0, 2816, 1000)).save(f'{qa}/crop_right.png')
    prev.convert('RGB').crop((880, 160, 1930, 1280)).save(f'{qa}/crop_plate.png')
    prev.convert('RGB').crop((0, 900, 2816, 1408)).save(f'{qa}/crop_bottom.png')


if __name__ == '__main__':
    main()
