#!/usr/bin/env python3
"""Stadiumz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

AMP page (fnKeyIndex 0):
  left   the belt-clip amp seen from above, as its owner's manual draws the control panel: the aux jack, the
         effects slider (Echo Off / Normal / Chorus Off, plus our Dry stop printed in amber), the mode slider
         (Dist / Edge / 1 Cln 2), the volume and power sliders with the red lamp, the guitar input and the two phones
         jacks. Our spin: the box sits on an arena stage under the light rig, the crowd's lighters up in the dark,
         and its face reads STADIUMZ. The two sliders are live (drag or tap for the menu).
  right  the control deck: four Q-Link columns of four, read top to bottom (house rule): PANEL (Input, Mode,
         Effects, Level), AMP (Sustain, Treble, Cab, Gate), DOUBLER (Rate, Depth, Delay, Width), ECHO (Echo, Time,
         Regen, Mix). The knob is the owner-rated A brushed knob (Swellz deck_128, ours).
BENT page (fnKeyIndex 1): tools/bent_board.py + tools/bent_spec.py.

No maker name, logo, product name or copied artwork anywhere.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    knob_overlay_data, menu_overlay_data, overlay_component)
import bent_board  # noqa: E402
import bent_spec   # noqa: E402
import gc_mark     # noqa: E402

FONT_NAME = "Titillium Web"
F_BLACKI = os.path.join(HERE, "fonts", "Barlow-BlackItalic.ttf")              # OFL (Barlow): the wordmark
F_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")         # OFL (Barlow): silkscreen
F_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")      # OFL (Barlow): labels

PARAMS = ["Level", "Effects", "Mode", "Input", "Sustain", "Treble", "Cab", "Gate", "Rate", "Depth", "Delay", "Width",
          "Echo", "Time", "Regen", "Mix", "Clock", "Starve", "Pump", "Howl", "Fold", "Warble", "Voice", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {"Effects": ["Echo Off", "Normal", "Chorus Off", "Dry"], "Mode": ["Dist", "Edge", "Cln 1", "Cln 2"],
           "Voice": ["LED", "Diode", "Fuzz"]}
BOOLS = ["Bend"]


def H(name):
    return "Parameter %d" % P[name]


W, HT = 1280, 628
SS = 2                                   # supersampling for the background
INK = (8, 8, 14)
WHITE = (244, 242, 236)
SOFT = (176, 172, 190)
AMBER = (255, 184, 72)
VALUE = (255, 206, 120)
PURPLE = (150, 96, 255)

# deck geometry
COLS = [("PANEL", ["Input", "Mode", "Effects", "Level"]),
        ("AMP", ["Sustain", "Treble", "Cab", "Gate"]),
        ("DOUBLER", ["Rate", "Depth", "Delay", "Width"]),
        ("ECHO", ["Echo", "Time", "Regen", "Mix"])]
DECK_X0, COL_PITCH = 612, 166
CELL_W, CELL_H = 142, 128
ROW_TOPS = (66, 202, 338, 474)
QPAD = 8
KNOB_S, KNOB_FRAMES = 70, 128
KNOB_Y = 32
NAME_H = 26
VAL_Y, VAL_H = 104, 24
NAMES = {"Input": "INPUT", "Mode": "MODE", "Effects": "EFFECTS", "Level": "LEVEL", "Sustain": "SUSTAIN",
         "Treble": "TREBLE", "Cab": "CAB", "Gate": "GATE", "Rate": "RATE", "Depth": "DEPTH", "Delay": "DELAY",
         "Width": "WIDTH", "Echo": "ECHO", "Time": "TIME", "Regen": "REGEN", "Mix": "MIX"}

# the box (top view)
BOX = (22, 118, 586, 408)
SLIDE_FX = (176, 186, 386, 238)      # slot rectangle of the effects slider (4 stops)
SLIDE_MODE = (176, 296, 386, 348)    # mode slider
THUMB_W = 40
# demo values for the previews (normalised 0..1, text)
NORM = {"Level": 24 / 36, "Effects": 1 / 3, "Mode": 0.0, "Input": 12 / 36, "Sustain": 0.51, "Treble": 0.5,
        "Cab": 0.5, "Gate": 0.2, "Rate": (1.7 - 0.1) / 5.9, "Depth": 0.5, "Delay": 15 / 25, "Width": 1.0,
        "Echo": 0.5, "Time": 50 / 150, "Regen": 0.4, "Mix": 1.0}
DEMO_TEXT = {"Level": "+0.0 dB", "Effects": "Normal", "Mode": "Dist", "Input": "+0.0 dB", "Sustain": "30 x",
             "Treble": "50 %", "Cab": "4.0 kHz", "Gate": "-80 dB", "Rate": "1.70 Hz", "Depth": "1.6 ms",
             "Delay": "20.0 ms", "Width": "100 %", "Echo": "50 %", "Time": "90 ms", "Regen": "40 %", "Mix": "100 %"}


def font(path, size):
    return ImageFont.truetype(path, int(round(size)))


def rgba(rgb, a=255):
    return tuple(int(v) for v in rgb) + (int(a),)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def tracked(d, xy, text, fnt, fill, track=1.5, anchor="mm"):
    widths = [d.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + track * (len(text) - 1)
    x = xy[0] - total / 2 if anchor[0] == "m" else (xy[0] - total if anchor[0] == "r" else xy[0])
    asc, desc = fnt.getmetrics()
    y = xy[1] - (asc + desc) / 2 + desc * 0.35
    for ch, w_ in zip(text, widths):
        d.text((x, y), ch, font=fnt, fill=fill)
        x += w_ + track
    return total


def S(v):
    return int(round(v * SS))


def layer(w=W, h=HT):
    return Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))


def noise(w, h, seed, sigma=1.0):
    rng = np.random.default_rng(seed)
    n = rng.standard_normal((h, w)).astype(np.float32)
    if sigma > 0:
        im = Image.fromarray(np.clip(n * 40 + 128, 0, 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(sigma))
        n = (np.asarray(im, np.float32) - 128) / 40.0
    return n


# ------------------------------------------------------------------------------------------------------------------
# Background: the arena, the box, the deck
# ------------------------------------------------------------------------------------------------------------------
def arena(im):
    w, h = im.size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    base = np.zeros((h, w, 3), np.float32)
    t = yy / h
    base += np.array([10, 8, 20], np.float32) * (1 - t[..., None]) + np.array([4, 4, 8], np.float32) * t[..., None]
    # the light rig: soft cones from above
    for (x0, col, spread, power) in ((90, (120, 70, 255), 0.22, 0.55), (300, (255, 120, 60), 0.16, 0.35),
                                     (470, (60, 170, 255), 0.20, 0.45)):
        sx = S(x0)
        dx = (xx - sx) / (S(40) + yy * spread)
        cone = np.exp(-dx * dx) * np.clip(1.0 - yy / (h * 1.05), 0, 1) ** 1.4
        base += cone[..., None] * np.array(col, np.float32) * power
    base += noise(w, h, 4, 0.8)[..., None] * 2.2
    im.alpha_composite(Image.fromarray(np.clip(base, 0, 255).astype(np.uint8), "RGB").convert("RGBA"))
    # rig lamps along the top
    d = ImageDraw.Draw(im)
    for x0, col in ((90, (190, 150, 255)), (300, (255, 190, 140)), (470, (150, 210, 255))):
        d.ellipse([S(x0 - 9), S(-6), S(x0 + 9), S(8)], fill=rgba(col))
    # truss
    for x in range(0, 600, 24):
        d.line([S(x), S(10), S(x + 12), S(2)], fill=(60, 58, 70, 255), width=S(1.2))
        d.line([S(x + 12), S(2), S(x + 24), S(10)], fill=(60, 58, 70, 255), width=S(1.2))
    d.line([0, S(10), S(600), S(10)], fill=(70, 68, 80, 255), width=S(1.5))
    d.line([0, S(2), S(600), S(2)], fill=(70, 68, 80, 255), width=S(1.5))


def crowd(im):
    """Silhouettes along the bottom left, lighters up."""
    lyr = layer()
    d = ImageDraw.Draw(lyr)
    rng = np.random.default_rng(12)
    y0 = 600
    x = -10
    while x < 600:
        r = rng.uniform(13, 18)
        hy = y0 - rng.uniform(18, 34)
        d.ellipse([S(x - r * 0.8), S(hy - r), S(x + r * 0.8), S(hy + r * 0.9)], fill=(3, 3, 6, 255))
        d.rounded_rectangle([S(x - r * 1.7), S(hy + r * 0.6), S(x + r * 1.7), S(HT + 20)], radius=S(r), fill=(3, 3, 6, 255))
        if rng.random() < 0.32:
            ax = x + rng.uniform(-6, 10)
            top = hy - rng.uniform(40, 62)
            d.line([S(x + 6), S(hy + 4), S(ax), S(top + 10)], fill=(3, 3, 6, 255), width=S(8))
            d.ellipse([S(ax - 5), S(top + 4), S(ax + 5), S(top + 16)], fill=(3, 3, 6, 255))
            glow = (255, 190, 90)
            g = layer()
            gd = ImageDraw.Draw(g)
            gd.ellipse([S(ax - 14), S(top - 22), S(ax + 14), S(top + 6)], fill=rgba(glow, 90))
            g = g.filter(ImageFilter.GaussianBlur(S(6)))
            lyr.alpha_composite(g)
            d.ellipse([S(ax - 3), S(top - 9), S(ax + 3), S(top + 3)], fill=(255, 230, 170, 255))
        x += rng.uniform(26, 40)
    im.alpha_composite(lyr)


def shadow(im, box, radius, blur=10, off=(0, 8), alpha=170):
    sh = layer()
    ImageDraw.Draw(sh).rounded_rectangle([S(box[0] + off[0]), S(box[1] + off[1]), S(box[2] + off[0]), S(box[3] + off[1])],
                                         radius=S(radius), fill=(0, 0, 0, alpha))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(S(blur))))


def plastic(w, h, seed, base=(26, 26, 30)):
    """Black textured plastic, lit from the top."""
    n = noise(w, h, seed, 0.6)
    yy = np.mgrid[0:h, 0:w][0].astype(np.float32) / h
    lum = 1.0 + 0.10 * (1 - yy) + 0.035 * n
    rgb = np.array(base, np.float32)[None, None, :] * lum[..., None]
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")


def jack(d, cx, cy, r):
    d.ellipse([S(cx - r - 4), S(cy - r - 4), S(cx + r + 4), S(cy + r + 4)], fill=(14, 14, 16, 255))
    d.ellipse([S(cx - r), S(cy - r), S(cx + r), S(cy + r)], fill=(150, 150, 156, 255))
    d.ellipse([S(cx - r + 3), S(cy - r + 3), S(cx + r - 3), S(cy + r - 3)], fill=(200, 200, 206, 255))
    d.ellipse([S(cx - r * 0.45), S(cy - r * 0.45), S(cx + r * 0.45), S(cy + r * 0.45)], fill=(6, 6, 8, 255))


def slot(d, box):
    x0, y0, x1, y1 = box
    d.rounded_rectangle([S(x0), S(y0), S(x1), S(y1)], radius=S(5), fill=(6, 6, 8, 255), outline=(70, 70, 76, 255), width=S(1.5))
    d.rounded_rectangle([S(x0 + 10), S((y0 + y1) / 2 - 3), S(x1 - 10), S((y0 + y1) / 2 + 3)], radius=S(3), fill=(32, 32, 36, 255))


def draw_box(im):
    x0, y0, x1, y1 = BOX
    shadow(im, BOX, 22, blur=14, off=(0, 14), alpha=200)
    # body
    body = plastic(S(x1 - x0), S(y1 - y0), 5)
    m = Image.new("L", body.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, body.width - 1, body.height - 1], radius=S(22), fill=255)
    im.paste(body, (S(x0), S(y0)), m)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([S(x0), S(y0), S(x1), S(y1)], radius=S(22), outline=(70, 70, 78, 255), width=S(2))
    d.rounded_rectangle([S(x0 + 3), S(y0 + 3), S(x1 - 3), S(y1 - 3)], radius=S(20), outline=(40, 40, 46, 255), width=S(1))
    # side grips (ribs)
    for gx in (x0 + 10, x1 - 22):
        for k in range(9):
            yy = y0 + 70 + k * 18
            d.rounded_rectangle([S(gx), S(yy), S(gx + 12), S(yy + 8)], radius=S(3), fill=(16, 16, 19, 255))
    # the control panel insert: graphite with a hairline frame
    px0, py0, px1, py1 = x0 + 34, y0 + 42, x1 - 34, y1 - 28
    d.rounded_rectangle([S(px0), S(py0), S(px1), S(py1)], radius=S(10), fill=(38, 38, 44, 255), outline=(96, 96, 106, 255), width=S(1.5))
    # section dividers (the manual's drawing has four)
    for sx in (162, 400, 478):
        d.line([S(sx), S(py0 + 6), S(sx), S(py1 - 6)], fill=(20, 20, 24, 255), width=S(2))
        d.line([S(sx + 2), S(py0 + 6), S(sx + 2), S(py1 - 6)], fill=(70, 70, 78, 255), width=S(1))
    # name strip on top of the box
    f = font(F_BLACKI, S(26))
    tracked(d, (S((x0 + x1) / 2), S(y0 + 22)), "STADIUMZ", f, rgba(WHITE), track=S(3))
    fs = font(F_MED, S(12))
    tracked(d, (S(x1 - 70), S(y0 + 24)), "HEADPHONE AMP", fs, rgba(SOFT), track=S(1.2))
    tracked(d, (S(x0 + 66), S(y0 + 24)), "GC-88", fs, rgba(SOFT), track=S(1.2))

    silk = rgba(WHITE)
    f13 = font(F_SEMI, S(13))
    f12 = font(F_MED, S(12))
    # aux jack
    jack(d, 110, 248, 22)
    for i, t in enumerate(("AUX", "STEREO", "INPUT")):
        tracked(d, (S(110), S(292 + i * 15)), t, f12, silk, track=S(0.8))
    # effects slider
    slot(d, SLIDE_FX)
    f14 = font(F_SEMI, S(14))
    for i, lines in enumerate((("ECHO", "OFF"), ("NORM",), ("CHORUS", "OFF"), ("DRY",))):
        cx = stop_x(SLIDE_FX, i)
        col = rgba(AMBER) if lines[0] == "DRY" else silk
        for k, t in enumerate(reversed(lines)):
            tracked(d, (S(cx), S(SLIDE_FX[1] - 12 - 15 * k)), t, f14, col, track=S(0.6))
    # mode slider
    slot(d, SLIDE_MODE)
    for i, t in enumerate(("DIST", "EDGE", "CLN 1", "CLN 2")):
        tracked(d, (S(stop_x(SLIDE_MODE, i)), S(SLIDE_MODE[3] + 15)), t, f14, silk, track=S(0.6))
    tracked(d, (S((SLIDE_FX[0] + SLIDE_FX[2]) / 2), S(262)), "EFFECTS  ·  MODE", f13, rgba(SOFT), track=S(1.2))
    # volume + power sliders, lamp
    vb = (412, 176, 468, 214)
    slot(d, vb)
    d.rounded_rectangle([S(vb[0] + 6), S(vb[1] + 5), S(vb[0] + 24), S(vb[3] - 5)], radius=S(3), fill=(190, 190, 196, 255))
    tracked(d, (S(440), S(164)), "VOL", f12, silk, track=S(0.8))
    tracked(d, (S(440), S(226)), "MAX -5 -10", font(F_MED, S(11)), silk, track=S(0.3))
    pb = (420, 300, 468, 336)
    slot(d, pb)
    d.rounded_rectangle([S(pb[0] + 5), S(pb[1] + 5), S(pb[0] + 21), S(pb[3] - 5)], radius=S(3), fill=(190, 190, 196, 255))
    tracked(d, (S(444), S(350)), "ON   OFF", f12, silk, track=S(0.6))
    lamp(im, 424, 262)
    # guitar input
    jack(d, 520, 248, 24)
    for i, t in enumerate(("GUIT", "KYBRD")):
        tracked(d, (S(520), S(206 - 15 + i * 15 - 10)), t, f12, silk, track=S(0.8))
    tracked(d, (S(520), S(296)), "INPUT", f12, silk, track=S(0.8))
    # phones jacks (outside the panel on the right edge, as on the box)
    d2 = ImageDraw.Draw(im)
    for yy in (210, 300):
        jack(d2, 562, yy, 12)
    # the belt clip shadow line at the bottom edge
    d.rounded_rectangle([S(x0 + 120), S(y1 - 14), S(x1 - 120), S(y1 - 6)], radius=S(4), fill=(14, 14, 16, 255))


def lamp(im, cx, cy):
    g = layer()
    gd = ImageDraw.Draw(g)
    gd.ellipse([S(cx - 16), S(cy - 16), S(cx + 16), S(cy + 16)], fill=(255, 40, 30, 120))
    im.alpha_composite(g.filter(ImageFilter.GaussianBlur(S(5))))
    d = ImageDraw.Draw(im)
    d.ellipse([S(cx - 7), S(cy - 7), S(cx + 7), S(cy + 7)], fill=(30, 8, 8, 255))
    d.ellipse([S(cx - 5), S(cy - 5), S(cx + 5), S(cy + 5)], fill=(255, 60, 44, 255))
    d.ellipse([S(cx - 2.5), S(cy - 3.5), S(cx + 1), S(cy - 0.5)], fill=(255, 220, 200, 255))
    tracked(d, (S(cx), S(cy + 18)), "L.E.D.", font(F_MED, S(10)), rgba(SOFT), track=S(0.4))


def stop_x(box, i, n=4):
    x0, _, x1, _ = box
    a = x0 + 6 + THUMB_W / 2
    b = x1 - 6 - THUMB_W / 2
    return a + (b - a) * i / (n - 1)


def wordmark(im):
    """STADIUMZ in chrome italic, a little stage-lit, and the Greasy.wtf mark."""
    f = font(F_BLACKI, S(62))
    txt = "STADIUMZ"
    lyr = layer()
    d = ImageDraw.Draw(lyr)
    tracked(d, (S(28), S(62)), txt, f, (255, 255, 255, 255), track=S(2), anchor="lm")
    a = np.asarray(lyr.split()[3], np.float32) / 255.0
    h, w = a.shape
    yy = np.mgrid[0:h, 0:w][0].astype(np.float32)
    y0, y1 = S(36), S(88)
    t = np.clip((yy - y0) / (y1 - y0), 0, 1)
    # chrome: bright sky, a dark horizon line, warm ground
    sky = np.array([236, 232, 255], np.float32)
    hz = np.array([70, 50, 140], np.float32)
    gnd = np.array([255, 196, 120], np.float32)
    k = (t < 0.52)[..., None]
    c1 = sky * (1 - t[..., None] / 0.52) + hz * (t[..., None] / 0.52)
    c2 = hz * (1 - (t[..., None] - 0.52) / 0.48) + gnd * ((t[..., None] - 0.52) / 0.48)
    col = np.where(k, c1, c2)
    chrome = Image.fromarray(np.dstack([np.clip(col, 0, 255), a * 255]).astype(np.uint8), "RGBA")
    # outline + glow
    glow = Image.fromarray((a * 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(S(6)))
    gl = Image.new("RGBA", lyr.size, rgba(PURPLE, 0))
    gl.putalpha(glow.point(lambda v: int(v * 0.8)))
    im.alpha_composite(gl)
    edge = Image.fromarray((a * 255).astype(np.uint8), "L").filter(ImageFilter.MaxFilter(5))
    ed = Image.new("RGBA", lyr.size, (12, 8, 28, 255))
    ed.putalpha(edge)
    im.alpha_composite(ed)
    im.alpha_composite(chrome)
    d = ImageDraw.Draw(im)
    tracked(d, (S(32), S(100)), "BELT-CLIP HEADPHONE AMP  ·  SUSTAIN · DIRT · DOUBLER · CHAMBER", font(F_SEMI, S(15)),
            rgba((210, 200, 240)), track=S(1.0), anchor="lm")
    # the 1984 signal flow, printed on the stage floor
    flow = ["SUSTAIN", "MID BAND", "LED CLIP", "SPEAKER", "DOUBLER", "CHAMBER"]
    f = font(F_SEMI, S(15))
    x = 30.0
    y = 448
    for i, t in enumerate(flow):
        w = d.textlength(t, font=f) / SS + 14
        d.rounded_rectangle([S(x), S(y - 12), S(x + w), S(y + 12)], radius=S(6), fill=(20, 16, 36, 230),
                            outline=rgba((120, 96, 200)), width=S(1))
        tracked(d, (S(x + w / 2), S(y)), t, f, rgba((226, 220, 250)), track=S(0.5))
        x += w
        if i < len(flow) - 1:
            d.line([S(x + 1), S(y), S(x + 7), S(y)], fill=rgba(AMBER), width=S(2))
            d.polygon([S(x + 7), S(y - 4), S(x + 11), S(y), S(x + 7), S(y + 4)], fill=rgba(AMBER))
            x += 12
    # the Greasy.wtf mark on the stage floor
    mk = gc_mark.mask(S(118))
    col = Image.new("RGBA", mk.size, (238, 232, 255, 255))
    col.putalpha(mk.point(lambda v: int(v * 0.92)))
    im.alpha_composite(col, (S(452), S(530)))


def deck(im):
    d = ImageDraw.Draw(im)
    # the deck panel: black tolex with a chrome rail
    x0, y0, x1, y1 = DECK_X0 - 18, 6, W - 6, HT - 6
    shadow(im, (x0, y0, x1, y1), 14, blur=8, off=(0, 4), alpha=160)
    tol = plastic(S(x1 - x0), S(y1 - y0), 9, base=(18, 17, 22))
    m = Image.new("L", tol.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, tol.width - 1, tol.height - 1], radius=S(14), fill=255)
    im.paste(tol, (S(x0), S(y0)), m)
    d.rounded_rectangle([S(x0), S(y0), S(x1), S(y1)], radius=S(14), outline=(120, 118, 132, 255), width=S(2))
    fh = font(F_SEMI, S(24))
    fn = font(F_SEMI, S(22))
    for c, (title, params) in enumerate(COLS):
        cx = col_x(c) + CELL_W / 2
        tracked(d, (S(cx), S(36)), title, fh, rgba(AMBER if c == 0 else WHITE), track=S(2.2))
        for r, p in enumerate(params):
            x, y = col_x(c), ROW_TOPS[r]
            # cell plate
            d.rounded_rectangle([S(x + 4), S(y + 2), S(x + CELL_W - 4), S(y + CELL_H - 2)], radius=S(10),
                                fill=(30, 29, 36, 255), outline=(58, 56, 68, 255), width=S(1))
            tracked(d, (S(x + CELL_W / 2), S(y + 16)), NAMES[p], fn, rgba(WHITE), track=S(1.4))
            # value window
            vx0, vx1 = x + 10, x + CELL_W - 10
            d.rounded_rectangle([S(vx0), S(y + VAL_Y), S(vx1), S(y + VAL_Y + VAL_H)], radius=S(5),
                                fill=(10, 9, 14, 255), outline=(66, 60, 50, 255), width=S(1))


def col_x(c):
    return DECK_X0 + c * COL_PITCH


def draw_page():
    im = Image.new("RGBA", (W * SS, HT * SS), rgba(INK))
    arena(im)
    crowd(im)
    wordmark(im)
    draw_box(im)
    deck(im)
    return im.resize((W, HT), Image.LANCZOS)


# ------------------------------------------------------------------------------------------------------------------
# Live parts
# ------------------------------------------------------------------------------------------------------------------
def slider_strip(box, frames=127, n=4):
    """The slider thumb at each of n stops, as a 127-frame strip (frame -> stop by rounding)."""
    w, h = box[2] - box[0], box[3] - box[1]
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for fi in range(frames):
        k = int(round(fi / (frames - 1) * (n - 1)))
        im = Image.new("RGBA", (w * 4, h * 4), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        cx = (stop_x(box, k, n) - box[0]) * 4
        tw, th = THUMB_W * 4, (h - 8) * 4
        sh = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(sh).rounded_rectangle([cx - tw / 2 + 6, 4 * 4 + 10, cx + tw / 2 + 6, 4 * 4 + th + 10], radius=16,
                                             fill=(0, 0, 0, 150))
        im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(10)))
        # chrome thumb with ridges
        x0, y0 = cx - tw / 2, 4 * 4
        grad = np.linspace(1.0, 0.55, int(th))[:, None] * np.ones((1, int(tw)))
        col = np.dstack([grad * 225, grad * 225, grad * 232]).astype(np.uint8)
        thumb = Image.fromarray(col, "RGB").convert("RGBA")
        m = Image.new("L", thumb.size, 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, thumb.width - 1, thumb.height - 1], radius=14, fill=255)
        im.paste(thumb, (int(x0), int(y0)), m)
        for k2 in range(-3, 4):
            xx = cx + k2 * 14
            d.line([xx, y0 + 14, xx, y0 + th - 14], fill=(60, 60, 66, 255), width=4)
            d.line([xx + 3, y0 + 14, xx + 3, y0 + th - 14], fill=(250, 250, 255, 200), width=2)
        d.rounded_rectangle([x0, y0, x0 + tw, y0 + th], radius=14, outline=(40, 40, 46, 255), width=4)
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, fi * h))
    return strip


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def label(kind, colour, height, just="horizontallyCentred verticallyCentred", style="SemiBold", handle="Data"):
    return Obj([("version", 1),
                ("textStyle", obj(("version", 1),
                                  ("font", obj(("version", 1), ("name", FONT_NAME), ("style", style), ("height", float(height)))),
                                  ("colour", colour), ("justification", just), ("case", "Original"))),
                ("type", kind), ("handleName", handle)])


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", argb(AMBER)),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def acts(overlay):
    return [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", overlay),
            action("Enter Pressed", "Show Overlay", "Data", overlay)]


def deck_widgets():
    wg = []
    for c, (_, params) in enumerate(COLS):
        for r, p in enumerate(params):
            wg.append(dict(kind="knob", param=p, x=col_x(c), y=ROW_TOPS[r], cw=CELL_W, ch=CELL_H, col=c, row=r))
    return wg


def panel_widgets():
    out = []
    for p, box, strip in (("Effects", SLIDE_FX, "slide_fx.png"), ("Mode", SLIDE_MODE, "slide_mode.png")):
        out.append(dict(kind="slider", param=p, x=box[0], y=box[1], cw=box[2] - box[0], ch=box[3] - box[1], strip=strip))
    return out


def column_qrect(c):
    boxes = [(wd["x"], wd["y"], wd["cw"], wd["ch"]) for wd in deck_widgets() if wd["col"] == c]
    l = min(b[0] for b in boxes) - QPAD
    t = min(b[1] for b in boxes) - QPAD
    r = max(b[0] + b[2] for b in boxes) + QPAD
    btm = max(b[1] + b[3] for b in boxes) + QPAD
    return "%d %d %d %d" % (l, t, r - l, btm - t)


def amp_rects():
    return [column_qrect(c) for c in range(4)]


def cell_def(overlay):
    children = [focus_child(CELL_W, CELL_H),
                entry("knob", "Knob", knob_filmstrip_data("knob_silver.png", KNOB_FRAMES),
                      "%d %d %d %d" % ((CELL_W - KNOB_S) // 2, KNOB_Y, KNOB_S, KNOB_S), "No", "Show", "Always"),
                entry("value", "Label", label("Value", argb(VALUE), 22.0),
                      "%d %d %d %d" % (10, VAL_Y, CELL_W - 20, VAL_H), "No", "Show", "Always")]
    return component_definition(acts(overlay), children, "00000000")


def slider_def(strip, w, h):
    children = [focus_child(w, h),
                entry("knob", "Knob", knob_filmstrip_data(strip, 127, "Horizontal"), "0 0 %d %d" % (w, h), "No", "Show", "Always")]
    return component_definition(acts("menu overlay"), children, "00000000")


def build_tui():
    defs = [("deck knob", cell_def("knob overlay")), ("deck menu", cell_def("menu overlay"))]
    for wd in panel_widgets():
        defs.append(("panel " + wd["strip"].split(".")[0], slider_def(wd["strip"], wd["cw"], wd["ch"])))
    bgc = "ff08080e"
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), bgc)))
    ch = []
    for wd in deck_widgets():
        p = wd["param"]
        ch.append(entry(p, "deck menu" if p in CHOICES else "deck knob", obj(("version", 1), ("handleName", "Data")),
                        "%d %d %d %d" % (wd["x"], wd["y"], wd["cw"], wd["ch"]), "Yes", "Hide", "Always",
                        remap=[("Data", H(p))]))
    for wd in panel_widgets():
        ch.append(entry(wd["param"] + " slider", "panel " + wd["strip"].split(".")[0], obj(("version", 1), ("handleName", "Data")),
                        "%d %d %d %d" % (wd["x"], wd["y"], wd["cw"], wd["ch"]), "Yes", "Hide", "Always",
                        remap=[("Data", H(wd["param"]))]))
    tabs = [obj(("version", 1), ("tabName", "AMP"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], ch, bgc, bg_image="bg_amp.png")),
                ("qlinkBoundsData", amp_rects()))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(chs))) for n, chs in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def qmap(groups):
    m = {}
    for c, params in enumerate(groups):
        for r, p in enumerate(params):
            m[13 + c - 4 * r] = P[p]
    return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))


def build_qlinks():
    cols = [params for _, params in COLS]
    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(cols))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"),
                   ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", qmap(cols)))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
def frame(img, k, frames):
    hh = img.height // frames
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def render_preview(bg, assets, qrect=None):
    im = bg.copy().convert("RGBA")
    d = ImageDraw.Draw(im)
    fv = font(F_SEMI, 21)
    for wd in deck_widgets():
        p = wd["param"]
        im.alpha_composite(frame(assets["knob_silver.png"], int(round(NORM[p] * (KNOB_FRAMES - 1))), KNOB_FRAMES),
                           (wd["x"] + (CELL_W - KNOB_S) // 2, wd["y"] + KNOB_Y))
        tracked(d, (wd["x"] + CELL_W / 2.0, wd["y"] + VAL_Y + VAL_H / 2.0), DEMO_TEXT[p], fv, rgba(VALUE), track=0.4)
    for wd in panel_widgets():
        im.alpha_composite(frame(assets[wd["strip"]], int(round(NORM[wd["param"]] * 126)), 127), (wd["x"], wd["y"]))
    if qrect:
        for q in qrect:
            x, y, w, h = map(int, q.split())
            d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        for i, (a, b) in enumerate(zip(names, PARAMS)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", the skin expects "%s"' % (i, a, b))
        sys.exit("make_skin: the plugin has %d parameters, the skin expects %d" % (len(names), len(PARAMS)))
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    bg = draw_page()
    bg.convert("RGB").save(os.path.join(a.out, "bg_amp.png"), optimize=True)
    save("knob_silver.png", Image.open(os.path.join(HERE, "assets", "knob_silver.png")).convert("RGBA"))
    save("slide_fx.png", slider_strip(SLIDE_FX))
    save("slide_mode.png", slider_strip(SLIDE_MODE))
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_tui()) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        render_preview(bg, assets, amp_rects()).convert("RGB").save(os.path.join(a.preview, "Stadiumz - AMP.png"))
        render_preview(bg, assets, None).convert("RGB").save(os.path.join(a.preview, "Stadiumz - AMP (clean).png"))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Stadiumz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
