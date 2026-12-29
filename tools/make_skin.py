#!/usr/bin/env python3
"""Kilnz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

Page 1 (HEAT) is the machine itself, a dark slate box with every control live, beside a second box with four Q-Link
columns, both on a butcher-block desk. The other pages keep the column box and put a large copy of the screen on the left.
tools/chassis/plate_*.png are path-traced plates of our own model (tools/render_box.py, Blender); all print, lamps,
screen pictures and knob dots are drawn here. Positions: tools/face_geom.py; what is on which column: tools/pages.py.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402  (registers Kilnz's mascot, solder mask and two-column layout)
import face_geom as G  # noqa: E402
import pages as PG  # noqa: E402
import gc_mark  # noqa: E402

W, HT = G.W, G.H
SS = 3
INK = (232, 234, 237)
SOFT = (174, 180, 190)
DIM = (136, 142, 152)
ORANGE = (255, 122, 48)
RED = (255, 72, 56)
SCR = (168, 206, 255)          # the screen's blue-white
SCR_DIM = (92, 124, 176)
SCR_BG = (13, 21, 42)
VALUE = (206, 226, 255)
FONTS = os.path.join(HERE, "fonts")
F_SEMI = os.path.join(FONTS, "BarlowSemiCondensed-SemiBold.ttf")
F_MED = os.path.join(FONTS, "BarlowSemiCondensed-Medium.ttf")
F_BLACK = os.path.join(FONTS, "ArchivoBlack-Regular.ttf")

PARAMS, P, CHOICES, DEFAULTS, DISPLAYS, KINDS = [], {}, {}, {}, {}, {}
BLOCKS = ["BITS", "HEAT", "WARB", "COMP", "BASS", "CHO", "DEL", "REV"]
BLOCK_ON = ["Bits On", None, "Warble On", "Comp On", "Bass Focus", "Chorus On", "Delay On", "Reverb On"]
ORDERS = [[0, 1, 2, 3, 4, 5, 6, 7], [1, 0, 2, 3, 4, 5, 6, 7], [3, 0, 1, 2, 4, 5, 6, 7], [0, 1, 2, 4, 5, 6, 7, 3], [5, 6, 7, 0, 1, 2, 3, 4],
          [0, 6, 1, 2, 3, 4, 5, 7], [0, 2, 3, 5, 6, 7, 1, 4], [2, 1, 6, 3, 4, 5, 7, 0], [1, 2, 3, 4, 5, 6, 7, 0], [4, 0, 1, 2, 3, 5, 6, 7]]   # as in src/kz_params.h
CIRCUITS = ["Clean Boost", "Saturation", "Glow", "Mid Push", "Crunch", "Distortion", "Fuzz", "High Gain"]


def H(name):
    return "Parameter %d" % P[name]


def rgba(c, a=255):
    return (c[0], c[1], c[2], a)


def argb(c, a=255):
    return "%02x%02x%02x%02x" % (a, c[0], c[1], c[2])


_fonts = {}


def font(path, size):
    k = (path, round(size * SS))
    if k not in _fonts:
        _fonts[k] = ImageFont.truetype(path, k[1])
    return _fonts[k]


class Print:
    """A supersampled transparent sheet."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im)

    def text(self, xy, s, size, col, path=F_SEMI, anchor="mm", track=0.0, a=255):
        f = font(path, size)
        x, y = xy[0] * SS, xy[1] * SS
        if track:
            widths = [self.d.textlength(c, font=f) + track * SS for c in s]
            total = sum(widths) - track * SS
            x -= total / 2 if anchor[0] == "m" else total if anchor[0] == "r" else 0
            for c, wd in zip(s, widths):
                self.d.text((x, y), c, font=f, fill=rgba(col, a), anchor="l" + anchor[1])
                x += wd
        else:
            self.d.text((x, y), s, font=f, fill=rgba(col, a), anchor=anchor)

    def width(self, s, size, path=F_SEMI):
        return self.d.textlength(s, font=font(path, size)) / SS

    def line(self, pts, col, width=1.2, a=255):
        self.d.line([(x * SS, y * SS) for x, y in pts], fill=rgba(col, a), width=max(1, round(width * SS)), joint="curve")

    def dot(self, x, y, r, col, a=255):
        self.d.ellipse([(x - r) * SS, (y - r) * SS, (x + r) * SS, (y + r) * SS], fill=rgba(col, a))

    def rect(self, box, radius=0, fill=None, outline=None, width=1.2):
        q = [v * SS for v in box]
        self.d.rounded_rectangle(q, radius=radius * SS, fill=fill, outline=outline, width=max(1, round(width * SS)))

    def flat(self):
        return self.im.resize((self.w, self.h), Image.LANCZOS)


def glow(w, h, draw, col, blur=3.0, strength=1.0):
    """A lit shape with a soft halo: draw(ImageDraw on a mask at SS)."""
    m = Image.new("L", (w * SS, h * SS), 0)
    draw(ImageDraw.Draw(m), SS)
    m = m.resize((w, h), Image.LANCZOS)
    halo = m.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: min(255, int(v * 1.5 * strength)))
    out = Image.new("RGBA", (w, h), rgba(col, 0))
    out.putalpha(halo)
    core = Image.new("RGBA", (w, h), rgba(col))
    core.putalpha(m)
    out.alpha_composite(core)
    return out


def stack(frames):
    out = Image.new("RGBA", (frames[0].width, frames[0].height * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        out.paste(f, (0, i * frames[0].height))
    return out


# ---- knob marks ------------------------------------------------------------------------------------------------
CT = math.cos(math.radians(G.TILT))


def dot_strip(r, frames=127):
    """The white dot on a cap, from 7 o'clock round to 5 o'clock."""
    s = int(2 * r) + 4
    fr = []
    for i in range(frames):
        a = math.radians(-135 + 270 * i / (frames - 1))
        cx, cy = s / 2 + math.sin(a) * r * 0.55, s / 2 - math.cos(a) * r * 0.55 * CT
        p = Print(s, s)
        p.dot(cx, cy, r * 0.155, (240, 242, 246))
        fr.append(p.flat())
    return stack(fr)


def selector_angles():
    return [G.angle_to(G.SEL, q) for q in G.LAMPS]


def selector_strip():
    s = int(2 * G.SEL_R) + 4
    fr = []
    for ang in selector_angles():
        a = math.radians(ang)
        p = Print(s, s)
        pt = lambda t: (s / 2 + math.sin(a) * G.SEL_R * t, s / 2 - math.cos(a) * G.SEL_R * t * CT)
        p.line([pt(0.30), pt(0.66)], (232, 70, 44), 4.2)
        p.dot(*pt(0.66), 2.1, (232, 70, 44))
        p.dot(*pt(0.30), 2.1, (232, 70, 44))
        fr.append(p.flat())
    return stack(fr)


# ---- lamps, keys, screen strips --------------------------------------------------------------------------------
LAMP_BOX = (128, 322, 278, 438)


def circuit_lamps():
    x0, y0, x1, y1 = LAMP_BOX
    fr = []
    for k in range(8):
        lx, ly = G.LAMPS[k][0] - x0, G.LAMPS[k][1] - y0
        fr.append(glow(x1 - x0, y1 - y0, lambda d, s: d.ellipse([(lx - 5) * s, (ly - 5) * s, (lx + 5) * s, (ly + 5) * s], fill=255), ORANGE, 4.0))
    return stack(fr)


FL_BOX = (482, 452, 598, 474)


def filter_lamps():
    x0, y0, x1, y1 = FL_BOX
    fr = []
    for k in range(7):
        lx, ly = G.FILTER_LAMPS[k][0] - x0, G.FILTER_LAMPS[k][1] - y0
        fr.append(glow(x1 - x0, y1 - y0, lambda d, s: d.ellipse([(lx - 3.6) * s, (ly - 3.6) * s, (lx + 3.6) * s, (ly + 3.6) * s], fill=255), ORANGE, 3.0))
    return stack(fr)


def active_images():
    """The ACTIVE key: lit white with an orange dot when on, dark when bypassed. 70 x 54, the key centred."""
    w, h = 70, 54
    x, y, kw, kh = G.ACTIVE
    ox, oy = (w - kw) / 2, (h - kh) / 2
    on = glow(w, h, lambda d, s: d.rounded_rectangle([(ox + 1) * s, (oy + 2) * s, (ox + kw - 1) * s, (oy + kh) * s], radius=6 * s, fill=255), (246, 236, 226), 4.0, 0.7)
    p = Print(w, h)
    p.dot(w / 2, h / 2 + 1, 5.5, ORANGE)
    on.alpha_composite(p.flat())
    p = Print(w, h)
    p.dot(w / 2, h / 2 + 1, 5.0, (96, 90, 84))
    return on, p.flat()


def gear_icon(p, cx, cy, r, col):
    pts = []
    for i in range(48):
        a = math.tau * i / 48
        rr = r if (i // 3) % 2 == 0 else r * 0.74
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    p.line(pts + [pts[0]], col, 1.7)
    p.d.ellipse([(cx - r * 0.33) * SS, (cy - r * 0.33) * SS, (cx + r * 0.33) * SS, (cy + r * 0.33) * SS], outline=rgba(col), width=round(1.6 * SS))


def gear_images():
    w, h = 56, 52
    on = Print(w, h)
    gear_icon(on, w / 2, h / 2 + 1, 10.5, ORANGE)
    off = Print(w, h)
    gear_icon(off, w / 2, h / 2 + 1, 10.5, INK)
    return on.flat(), off.flat()


def yn_images(word):
    w, h = 48, 52
    out = []
    for col in (ORANGE, INK):
        p = Print(w, h)
        p.text((w / 2, h / 2 + 1), word, 16, col, track=0.6)
        out.append(p.flat())
    return out


def deck_key(words):
    """(on, off) for a lit toggle on the column box: the whole cell is the touch area, the 64 x 44 key at the knob's place."""
    w, h = G.CELL_W, G.CELL_H
    x, y = w // 2, G.KNOB_DY
    out = []
    for lit in (True, False):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        if lit:
            im = glow(w, h, lambda d, s: d.rounded_rectangle([(x - 10) * s, (y - 17) * s, (x + 10) * s, (y - 13) * s], radius=2 * s, fill=255), ORANGE, 4.0)
        p = Print(w, h)
        if not lit:
            p.rect((x - 10, y - 17, x + 10, y - 13), 2, fill=rgba((74, 62, 56)))
        p.text((x, y + 5), words[0] if lit else words[1], 20, INK if lit else SOFT, track=0.6)
        im.alpha_composite(p.flat())
        out.append(im)
    return out


# the little flow diagram on the machine's screen: 2 rows of 4 boxes
MINI = (346, 128, 208, 54)
BIG_SLOT = (128, 54)


def mini_slots():
    return [(2 + i % 4 * 53, 2 + (i // 4) * 30, 46, 20) for i in range(8)]


def mini_box(p, x, y, w, h, b, lit):
    p.rect((x, y, x + w, y + h), 2, fill=rgba(SCR) if lit else rgba(SCR_BG), outline=rgba(SCR if lit else SCR_DIM), width=1.1)
    p.text((x + w / 2, y + h / 2), BLOCKS[b], 13.5, SCR_BG if lit else SCR_DIM, track=0.4)


def mini_flow():
    """Every block dim, HEAT lit: the order for each Flow setting."""
    fr = []
    for order in ORDERS:
        p = Print(MINI[2], MINI[3])
        for s, (x, y, w, h) in enumerate(mini_slots()):
            mini_box(p, x, y, w, h, order[s], order[s] == 1)
            if s % 4 < 3:
                p.line([(x + w + 1, y + h / 2), (x + w + 6, y + h / 2)], SCR, 1.2)
        p.line([(2 + 3 * 53 + 23, 23), (2 + 3 * 53 + 23, 27), (25, 27), (25, 31)], SCR, 1.0)
        fr.append(p.flat())
    return stack(fr)


def mini_lit(slot, b):
    """Block b lit in its slot, for the settings that put it there."""
    x, y, w, h = mini_slots()[slot]
    fr = []
    for order in ORDERS:
        p = Print(w + 2, h + 2)
        if order[slot] == b:
            mini_box(p, 1, 1, w, h, b, True)
        fr.append(p.flat())
    return stack(fr)


def big_slot_xy(s):
    return 98 + s % 4 * 140, 156 + (s // 4) * 96


# the blocks a page edits are the ones its screen lights (FLOW: HEAT, the one that is always in)
EDITS = {"FLOW": (1,), "BITS WARBLE": (0, 2, 4), "COMP CHORUS": (3, 5), "DELAY REVERB": (6, 7)}
SLOT_TAG = {"FLOW": "", "BITS WARBLE": "_1", "COMP CHORUS": "_2", "DELAY REVERB": "_3"}


def big_slot_strip(slot, lit=(1,)):
    fr = []
    w, h = BIG_SLOT
    for order in ORDERS:
        b = order[slot]
        p = Print(w, h)
        p.rect((2, 2, w - 2, h - 2), 5, fill=rgba(SCR) if b in lit else rgba((24, 40, 74)), outline=rgba(SCR if b in lit else SCR_DIM), width=1.6)
        p.text((w / 2, h / 2), BLOCK_FULL[b], 21, SCR_BG if b in lit else SCR_DIM, track=0.8)
        fr.append(p.flat())
    return stack(fr)


BLOCK_FULL = ["BITS", "HEAT", "WARBLE", "COMP", "BASS", "CHORUS", "DELAY", "REVERB"]


def block_lamp():
    out = []
    for lit in (False, True):
        if lit:
            out.append(glow(16, 16, lambda d, s: d.ellipse([4 * s, 4 * s, 12 * s, 12 * s], fill=255), SCR, 2.5))
        else:
            p = Print(16, 16)
            p.d.ellipse([4.5 * SS, 4.5 * SS, 11.5 * SS, 11.5 * SS], outline=rgba(SCR_DIM), width=round(1.2 * SS))
            out.append(p.flat())
    return stack(out)


def bass_lamp():
    one = block_lamp()
    off, on = one.crop((0, 0, 16, 16)), one.crop((0, 16, 16, 32))
    return stack([off, on, on])


WAVE_BOX = (96, 162, 550, 214)
LFO_BOX = [(96, 172, 550, 100), (96, 298, 550, 100)]

# ---- each FX page's own two pictures, each following one of its knobs ------------------------------------------
GFX_W, GFX_H, GFX_N = 262, 112, 11
GFX_X, GFX_CAP, GFX_Y = (98, 382), 342, 362
GFX = {"BITS WARBLE": (("BITS CRUSH  (rate)", "Bits On", "Bits SRR", "crush"), ("WARBLE  (depth)", "Warble On", "Warble Depth", "warble")),
       "COMP CHORUS": (("COMPRESSOR  (ratio)", "Comp On", "Comp Ratio", "curve"), ("CHORUS  (depth)", "Chorus On", "Chorus Depth", "voices")),
       "DELAY REVERB": (("DELAY  (feedback)", "Delay On", "Delay Feed", "taps"), ("REVERB  (decay)", "Reverb On", "Rev Decay", "tail"))}


def gfx_strip(what):
    w, h, fr = GFX_W, GFX_H, []
    mid = h / 2
    for n in range(GFX_N):
        v = n / (GFX_N - 1.0)
        p = Print(w, h)
        p.rect((1, 1, w - 1, h - 1), 4, outline=rgba(SCR_DIM), width=1.0)
        if what == "crush":
            p.line([(i, mid - math.sin(i / (w - 16) * math.tau * 2) * (mid - 12)) for i in range(8, w - 8, 2)], SCR_DIM, 1.2)
            step = int(2 + 30 * v)
            pts = []
            for i in range(8, w - 8, step):
                y = mid - math.sin(i / (w - 16) * math.tau * 2) * (mid - 12)
                pts += [(i, y), (min(w - 8, i + step), y)]
            p.line(pts, SCR, 2.2)
        elif what == "warble":
            p.line([(8, mid), (w - 8, mid)], SCR_DIM, 1.0)
            p.line([(i, mid - math.sin(i / 7.0 + 7.0 * v * math.sin(i / 34.0)) * (mid - 16)) for i in range(8, w - 8)], SCR, 2.0)
        elif what == "curve":
            x0, y0, x1, y1, knee = 66, h - 8, w - 66, 8, 0.45
            p.line([(x0, y0), (x1, y1)], SCR_DIM, 1.2)
            kx, ky = x0 + (x1 - x0) * knee, y0 + (y1 - y0) * knee
            ratio = 1.0 + 19.0 * v * v
            p.line([(x0, y0), (kx, ky), (x1, ky + (y1 - y0) * (1 - knee) / ratio)], SCR, 2.6)
        elif what == "voices":
            p.line([(i, mid - math.sin(i / 16.0) * 30) for i in range(8, w - 8)], SCR, 2.2)
            for sign in (1, -1):
                p.line([(i, mid - math.sin(i / 16.0 + sign * 1.5 * v * (1 + 0.5 * math.sin(i / 47.0))) * 30) for i in range(8, w - 8)], SCR_DIM, 1.6)
        elif what == "taps":
            fb, a = 0.15 + 0.8 * v, 1.0
            p.line([(8, h - 10), (w - 8, h - 10)], SCR_DIM, 1.0)
            for i in range(9):
                p.line([(16 + i * 28, h - 10), (16 + i * 28, h - 10 - a * (h - 24))], SCR, 5.0)
                a *= fb
        else:
            p.line([(8, h - 10), (w - 8, h - 10)], SCR_DIM, 1.0)
            tau = 14 + 110 * v * v
            for i in range(12, w - 8, 4):
                a = math.exp(-(i - 12) / tau) * (0.55 + 0.45 * abs(math.sin(i * 12.9898) * 43758.5453 % 1.0))
                p.line([(i, h - 10), (i, h - 10 - a * (h - 22))], SCR, 2.0)
        fr.append(p.flat())
    return stack(fr)


def wave_value(w, t):
    p = t % 1.0
    if w == 0:
        return 4 * p if p < 0.25 else 2 - 4 * p if p < 0.75 else 4 * p - 4
    if w == 1:
        return math.sin(math.tau * p)
    if w == 2:
        return 1.0 if p < 0.5 else -1.0
    if w == 3:
        return 1 - 2 * p
    if w == 4:
        return (1 - p) ** 4
    if w == 5:
        return p
    return [0.3, -0.7, 0.9, -0.2, 0.55, -0.95, 0.1, 0.75][int(t * 4) % 8]


def wave_strip():
    _, _, w, h = LFO_BOX[0]
    fr = []
    for k in range(7):
        p = Print(w, h)
        p.line([(0, h / 2), (w, h / 2)], SCR_DIM, 1.0)
        for i in range(1, 8):
            p.line([(i * w / 8, h / 2 - 5), (i * w / 8, h / 2 + 5)], SCR_DIM, 1.0)
        p.line([(i, h / 2 - wave_value(k, 2.0 * i / w) * (h / 2 - 8)) for i in range(1, w - 1)], SCR, 2.6)
        fr.append(p.flat())
    return stack(fr)


def env_strip():
    _, _, w, h = WAVE_BOX
    fr = []
    for mode in range(3):
        p = Print(w, h)
        base = h - 14
        gate = [(10, base), (80, base), (80, base - 36), (300, base - 36), (300, base), (w - 10, base)]
        p.line(gate, SCR_DIM, 1.4)
        if mode == 0:
            pts = [(10, base), (80, base)] + [(80 + i, base - 150 * (1 - math.exp(-i / 40))) for i in range(0, 221, 5)] + [(300 + i, base - 150 * math.exp(-i / 60)) for i in range(0, w - 310, 5)]
        elif mode == 1:
            pts = [(10, base), (80, base), (150, base - 150)] + [(150 + i, base - 150 * math.exp(-i / 70)) for i in range(0, w - 160, 5)]
        else:
            pts = [(10, base), (80, base)]
            for i in range(0, 221, 3):
                lvl = 90 + 50 * abs(math.sin(i / 23.0)) * (0.5 + 0.5 * math.cos(i / 61.0))
                pts.append((80 + i, base - lvl * (1 - math.exp(-i / 18))))
            end = base - pts[-1][1]                  # let go from where the follower is, with no jump
            pts += [(300 + i, base - end * math.exp(-i / 40)) for i in range(0, w - 310, 5)]
        p.line(pts, SCR, 2.6)
        p.text((190, base - 18), "sound", 18, SCR_DIM, F_MED)
        fr.append(p.flat())
    return stack(fr)


# ---- page backgrounds ------------------------------------------------------------------------------------------
def engrave(p, cx, cy, r):
    """The two small dots at the ends of a knob's travel."""
    for a in (-135, 135):
        t = math.radians(a)
        p.dot(cx + math.sin(t) * (r + 9), cy - math.cos(t) * (r + 9) * CT + 3, 1.5, SOFT)


def curve(p, k, cx, cy):
    """The seven filter shapes, drawn small."""
    w, h = 6.0, 7.0
    l, r, t, b, m = cx - w, cx + w, cy - h / 2, cy + h / 2, cy
    shapes = [
        [(l, t + 1), (cx, t + 1), (cx + 2, m), (cx + 4, b), ],
        [(l, t + 1), (cx - 2, t + 1), (r, b)],
        [(l, b), (cx - 2, t), (cx + 2, t), (r, b)],
        [(l, b), (cx + 2, t + 1), (r, t + 1)],
        [(cx - 4, b), (cx - 2, m), (cx, t + 1), (r, t + 1)],
        [(l, t), (cx - 3, t), (cx, b), (cx + 3, t), (r, t)],
        [(l, b), (cx - 3, b), (cx, t), (cx + 3, b), (r, b)],
    ]
    p.line(shapes[k], INK, 1.2)


def key_text(p, k, text, lit, size=15.0):
    x, y, w, h = k
    p.text((x + w / 2, y + h / 2 + 3), text, size, RED if lit else INK, track=0.5)


def face_print(im, p, page_key):
    for x, t in zip((66, 128, 190, 262, 330, 398, 462, 520, 590), ("PHONES", "OUT L/R", "IN L/R", "CONTROL IN", "MIDI IN", "MIDI OUT", "MIDI THRU", "USB", "DC IN")):
        p.text((x + 12, 33), t, 10.5, DIM, track=0.4)
    p.text((677, 33), "POWER", 10.5, DIM, track=0.4)
    p.text((G.VOLUME[0], 158), "Main Volume", 15, INK)
    p.text((G.NAVI[0], 158), "Navigation", 15, INK)
    for k, (key, t) in enumerate(zip(G.PAGE_KEYS, ("FLOW", "HEAT", "FX", "MOD"))):
        key_text(p, key, t, k == page_key)
    for (x, y, w, h), t in zip(G.YES_NO, ("YES", "NO")):
        pass                                            # their words are the buttons' own pictures
    p.text((G.ACTIVE[0] + G.ACTIVE[2] + 14, G.ACTIVE[1] + G.ACTIVE[3] / 2 + 3), "Active", 15, INK, anchor="lm")

    def header(x0, x1, y, t):
        tw = p.width(t, 13) + 3.2 * len(t)
        cx = (x0 + x1) / 2
        p.text((cx, y), t, 13, INK, track=3.2)
        p.line([(x0, y), (cx - tw / 2 - 8, y)], DIM, 1.0)
        p.line([(cx + tw / 2 + 8, y), (x1, y)], DIM, 1.0)

    header(52, 356, 314, "CHARACTER")
    header(52, 356, 448, "HEAT LEVELS")
    header(422, 694, 314, "EQUALIZER")
    header(422, 694, 440, "FILTER")
    for k, (lx, ly) in enumerate(G.LAMPS):
        name = CIRCUITS[k]
        left = k < 4
        tx = 50 if left else 290
        tw = p.width(name, 14.5)
        p.text((tx, ly), name, 14.5, INK, anchor="lm")
        if left:
            a, b = tx + tw + 5, lx - 9
        else:
            a, b = lx + 9, tx - 5
        x = a
        while x < b:
            p.dot(x, ly + 1, 0.8, DIM)
            x += 4.2
    for (x, y), t in zip(G.LEVELS, ("Drive", "Level", "Mix")):
        p.text((x, y + 42), t, 15, INK)
        engrave(p, x, y, G.KNOB_R)
    for (x, y), t in zip((G.FREQ, G.RESO), ("Frequency", "Resonance")):
        p.text((x, y + 42), t, 15, INK)
        engrave(p, x, y, G.KNOB_R)
    for (x, y), t in zip(G.EQ, ("Low", "High")):
        p.text((x, y + 40), t, 15, INK)
        p.line([(x, y - 38), (x, y - 32)], INK, 1.4)
        engrave(p, x, y, G.KNOB_R)
    for k, (x, y) in enumerate(G.FILTER_LAMPS):
        curve(p, k, x, y + 13)
    for (x, y, w, h), t in zip(G.ARROWS, ("<", ">")):
        cx, cy, d = x + w / 2, y + h / 2 + 3, 1 if t == ">" else -1
        p.line([(cx - 4 * d, cy - 8), (cx + 5 * d, cy), (cx - 4 * d, cy + 8)], INK, 2.0)
    for a, b in ((496, 516), (564, 584)):
        p.line([(a if a < 540 else b, 522), (a if a < 540 else b, 530), (b if a < 540 else a, 530)], DIM, 1.0)
    p.text((539.5, 531), "Bypass", 13.5, INK)
    p.text((539.5, 550), "Filter Type", 15, INK)
    # the screen's surround: our words and the name, as the machine wears them
    p.text((G.GLASS[0] + 2, 92), "Stereo Heat Processor", 13.5, INK, anchor="lm", track=0.3)
    p.text((G.GLASS[0], 228), "Kilnz", 27, (246, 247, 250), F_BLACK, anchor="lm")
    # the screen's fixed lines: a title bar, and the names of the four knobs under the screen
    p.rect((G.GLASS[0] + 2, G.GLASS[1] + 2, G.GLASS[2] - 2, G.GLASS[1] + 24), 1, fill=rgba(SCR))
    p.text((G.GLASS[0] + 8, G.GLASS[1] + 13), "FLOW", 15, SCR_BG, anchor="lm", track=0.8)
    for i, t in enumerate(("ENV", "LFO", "PAN", "DIRT")):
        p.text((372 + i * 52, 198), t, 14, SCR, track=0.6)
    gc_mark.stamp(im, 609, 52, 66, INK)


def deck_print(im, p, columns):
    for c, col in enumerate(columns):
        for r, (kind, name, label) in enumerate(col):
            x, y = G.cell(c, r)
            size = 17.0
            while p.width(label, size) + 0.5 * len(label) > G.CELL_W - 8 and size > 13:
                size -= 0.5
            p.text((x + G.CELL_W / 2, y + G.NAME_DY), label, size, INK, track=0.5)
            if kind == "knob":
                p.rect((x + 13, y + G.VAL_DY, x + G.CELL_W - 13, y + G.VAL_DY + G.VAL_H), 5, fill=rgba(SCR_BG), outline=rgba((74, 82, 100)), width=1.0)
                engrave(p, *G.knob_centre(c, r), G.DECK_R)


NOTES = {
    "FLOW": ["The order of the blocks. HEAT is always in;", "the lamps below show which others are on."],
    "ENV": ["AR rises and falls, AD fires once, Follow tracks.", "A and B are two places a source can move."],
    "LFO": ["Speed x multiplier = 128 is one turn a bar.", "A BPM multiplier follows the tempo."],
}
TITLES = {"FLOW": "FLOW", "BITS WARBLE": "FX 1  BITS  WARBLE  BASS", "COMP CHORUS": "FX 2  COMPRESSOR  CHORUS",
          "DELAY REVERB": "FX 3  DELAY  REVERB", "ENV": "MOD  ENVELOPE", "LFO": "MOD  LFO 1  AND  2"}
PAGE_KEY = {0: 1, 1: 0, 2: 2, 3: 3}                       # function key -> which of FLOW HEAT FX MOD is lit


def big_print(im, p, name, fkey, sub):
    a, b, c, d = G.BIG_GLASS
    p.rect((a + 10, b + 10, c - 10, b + 48), 3, fill=rgba(SCR))
    p.text((a + 22, b + 29), TITLES[name], 26, SCR_BG, anchor="lm", track=1.0)
    for i, ln in enumerate(NOTES.get(name, ())):
        p.text((a + 22, d - 52 + i * 28), ln, 21, SCR, F_MED, anchor="lm")
    if name in EDITS:
        for s in range(8):
            x, y = big_slot_xy(s)
            if s % 4 < 3:
                p.line([(x + 129, y + 27), (x + 139, y + 27)], SCR, 2.0)
        p.line([(582, 211), (582, 232), (162, 232), (162, 251)], SCR, 1.6)
    if name == "FLOW":
        for i in range(8):
            p.text((128 + i * 70, 368), BLOCKS[i], 17, SCR, track=0.4)
        p.text((a + 22, 342), "ON NOW", 17, SCR_DIM, anchor="lm", track=1.5)
    if name in GFX:
        for x, (cap, _, _, _) in zip(GFX_X, GFX[name]):
            p.text((x + 24, GFX_CAP), cap, 17, SCR, anchor="lm", track=0.6)
    if name == "LFO":
        for i, box in enumerate(LFO_BOX):
            p.text((box[0], box[1] - 12), "LFO %d" % (i + 1), 17, SCR_DIM, anchor="lm", track=1.5)
    # the machine's page keys, so it is plain which page this is
    for k, t in enumerate(("FLOW", "HEAT", "FX", "MOD")):
        lit = k == PAGE_KEY[fkey]
        p.text((110 + k * 92, 529), t, 20, RED if lit else SOFT, track=1.0)
        if lit:
            p.line([(92 + k * 92, 544), (128 + k * 92, 544)], RED, 2.4)
    if sub or fkey in (2, 3):
        p.text((520, 529), "page %d of %d" % (sub + 1, 3 if fkey == 2 else 2), 18, SOFT)
    p.text((60, 41), "Kilnz", 20, INK, F_BLACK, anchor="lm")
    gc_mark.stamp(im, 612, 516, 66, INK)


def draw_page(name, fkey, sub, columns):
    im = Image.open(os.path.join(HERE, "chassis", "plate_%s.png" % PG.PLATE[name])).convert("RGBA")
    p = Print(W, HT)
    if name == "HEAT":
        face_print(im, p, 1)
    else:
        big_print(im, p, name, fkey, sub)
    deck_print(im, p, columns)
    im.alpha_composite(p.flat())
    return im


# ------------------------------------------------------------------------------------------------------------------
# Everything live on a page: pictures first, touch areas and knobs last
# ------------------------------------------------------------------------------------------------------------------
FS_FACE = int(2 * G.KNOB_R) + 4
FS_DECK = int(2 * G.DECK_R) + 4
FS_SEL = int(2 * G.SEL_R) + 4
FCELL = 66
FACE_MAP = [("Volume", G.VOLUME), ("Flow", G.NAVI), ("Env Amt", G.DATA[0]), ("LFO Amt", G.DATA[1]), ("Freq Pan", G.DATA[2]), ("Dirt", G.DATA[3]),
            ("EQ Low", G.EQ[0]), ("EQ High", G.EQ[1]), ("Drive", G.LEVELS[0]), ("Level", G.LEVELS[1]), ("Mix", G.LEVELS[2]),
            ("Frequency", G.FREQ), ("Resonance", G.RESO)]
ASSET_MAKERS = {}


def around(cx, cy, w, h):
    return int(round(cx - w / 2.0)), int(round(cy - h / 2.0)), w, h


def widgets(name, columns):
    wg, top = [], []

    def lamp(param, box, strip, frames, make, cond=None, tag=""):
        x, y, w, h = box
        wg.append(dict(kind="lamp", param=param, x=x, y=y, cw=w, ch=h, strip=strip, frames=frames, make=make, cond=cond, tag=tag))

    def button(param, box, on, off, bid=1, group=1, cond=None, tag="", make=None):
        x, y, w, h = box
        top.append(dict(kind="button", param=param, x=x, y=y, cw=w, ch=h, on=on, off=off, bid=bid, group=group, cond=cond, tag=tag, make=make))

    if name == "HEAT":
        lamp("Circuit", (LAMP_BOX[0], LAMP_BOX[1], LAMP_BOX[2] - LAMP_BOX[0], LAMP_BOX[3] - LAMP_BOX[1]), "circuit_lamps.png", 8, circuit_lamps)
        lamp("Filter Type", (FL_BOX[0], FL_BOX[1], FL_BOX[2] - FL_BOX[0], FL_BOX[3] - FL_BOX[1]), "filter_lamps.png", 7, filter_lamps, cond=(1, 2, "Filter On"))
        lamp("Flow", MINI, "mini_flow.png", len(ORDERS), mini_flow)
        for s, (sx, sy, sw, sh) in enumerate(mini_slots()):
            for b in sorted({o[s] for o in ORDERS}):
                on = BLOCK_ON[b]
                if on is None:
                    continue
                for c in ([(1, 3), (2, 3)] if on == "Bass Focus" else [(1, 2)]):
                    lamp("Flow", (MINI[0] + sx - 1, MINI[1] + sy - 1, sw + 2, sh + 2), "mini_%d_%d.png" % (s, b), len(ORDERS),
                         (lambda s=s, b=b: mini_lit(s, b)), cond=(c[0], c[1], on), tag="lit%d_%d_%d" % (s, b, c[0]))
        lamp("Flow", MINI, "mini_flow.png", len(ORDERS), mini_flow, cond=(0, 2, "FX Blocks"), tag="fxoff")
        wg.append(dict(kind="value", param="Flow", x=G.GLASS[0] + 46, y=G.GLASS[1] + 3, cw=G.GLASS[2] - G.GLASS[0] - 50, ch=22, height=22.0, colour=argb(SCR_BG), dark=True))
        for q, (cx, cy) in FACE_MAP:
            top.append(dict(kind="fknob", param=q, x=around(cx, cy, FCELL, FCELL)[0], y=around(cx, cy, FCELL, FCELL)[1], cw=FCELL, ch=FCELL))
        top.append(dict(kind="sel", param="Circuit", x=G.SEL[0] - 56, y=G.SEL[1] - 56, cw=112, ch=112))
        ax, ay, aw, ah = G.ACTIVE
        button("Active", (ax + aw // 2 - 35, ay + ah // 2 - 27, 70, 54), "active_on.png", "active_off.png")
        gx, gy, gw, gh = G.GEAR
        button("Quality", (gx + gw // 2 - 28, gy + gh // 2 - 26, 56, 52), "gear_on.png", "gear_off.png")
        for (x, y, w, h), word, bid in zip(G.YES_NO, ("YES", "NO"), (1, 0)):
            button("FX Blocks", (x + w // 2 - 24, y + h // 2 - 26, 48, 52), "%s_on.png" % word.lower(), "%s_off.png" % word.lower(), bid, 2, tag=word)
        for t in range(7):
            for j, ((x, y, w, h), step) in enumerate(zip(G.ARROWS, (-1, 1))):
                button("Filter Type", ((487, 544)[j], 478, 48, 48), "clear_48x48.png", "clear_48x48.png", (t + step) % 7, 7, cond=(t, 7, "Filter Type"), tag="arrow%d_%d" % (j, t))
        button("Filter On", (487, 527, 106, 48), "clear_106x48.png", "clear_106x48.png", tag="bypass")
    else:
        if name in ("ENV",):
            lamp("Env Mode", WAVE_BOX, "env.png", 3, env_strip)
        elif name == "LFO":
            for i, box in enumerate(LFO_BOX):
                lamp("LFO%d Wave" % (i + 1), box, "wave.png", 7, wave_strip)
        else:
            for s in range(8):
                x, y = big_slot_xy(s)
                lamp("Flow", (x, y, BIG_SLOT[0], BIG_SLOT[1]), "slot%d%s.png" % (s, SLOT_TAG[name]), len(ORDERS),
                     (lambda s=s, lit=EDITS[name]: big_slot_strip(s, lit)), tag="slot%d" % s)
            wg.append(dict(kind="value", param="Flow", x=430, y=106, cw=220, ch=30, height=26.0, colour=argb(SCR_BG), dark=True))
            for x, (_, on, q, what) in zip(GFX_X, GFX.get(name, ())):
                lamp(on, (x, GFX_CAP - 8, 16, 16), "block_lamp.png", 2, block_lamp, cond=(1, 2, "FX Blocks"))
                lamp(q, (x, GFX_Y, GFX_W, GFX_H), "gfx_%s.png" % what, GFX_N, (lambda what=what: gfx_strip(what)))
            for i, on in enumerate(BLOCK_ON if name == "FLOW" else ()):
                x = 128 + i * 70 - 8
                if on is None:
                    p_on = "Active"
                    lamp(p_on, (x, 388, 16, 16), "block_lamp.png", 2, block_lamp)
                    continue
                lamp(on, (x, 388, 16, 16), "bass_lamp.png" if on == "Bass Focus" else "block_lamp.png", 3 if on == "Bass Focus" else 2,
                     bass_lamp if on == "Bass Focus" else block_lamp, cond=(1, 2, "FX Blocks"))
    for c, col in enumerate(columns):
        for r, (kind, q, label) in enumerate(col):
            x, y = G.cell(c, r)
            if kind == "knob":
                top.append(dict(kind="knob", param=q, x=x, y=y, cw=G.CELL_W, ch=G.CELL_H))
            else:
                button(q, (x, y, G.CELL_W, G.CELL_H), "key_on.png", "key_off.png", make=lambda: deck_key(("ON", "OFF")), tag="deck")
    return wg + top


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def label(colour, height, just="horizontallyCentred verticallyCentred"):
    return obj(("version", 1),
               ("textStyle", obj(("version", 1),
                                 ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(height)))),
                                 ("colour", colour), ("justification", just), ("case", "Original"))),
               ("type", "Value"), ("handleName", "Data"))


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "14ffffff"), ("outlineColour", "c0ffffff"),
                                       ("backgroundInset", 3.0), ("outlineThickness", 1.0)), "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


ACTS = [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
        action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


def knob_cell():
    w, h = G.CELL_W, G.CELL_H
    return component_definition(ACTS, [
        focus_child(w, h),
        entry("knob", "Knob", knob_filmstrip_data("dot_deck.png", 127), "%d %d %d %d" % ((w - FS_DECK) // 2, G.KNOB_DY - FS_DECK // 2, FS_DECK, FS_DECK), "No", "Show", "Always"),
        entry("value", "Label", label(argb(VALUE), 22.0), "14 %d %d %d" % (G.VAL_DY, w - 28, G.VAL_H), "No", "Show", "Always")], "00000000")


def face_knob():
    return component_definition(ACTS, [
        focus_child(FCELL, FCELL),
        entry("knob", "Knob", knob_filmstrip_data("dot_face.png", 127), "%d %d %d %d" % ((FCELL - FS_FACE) // 2, (FCELL - FS_FACE) // 2, FS_FACE, FS_FACE), "No", "Show", "Always")], "00000000")


def sel_knob():
    return component_definition(ACTS, [
        focus_child(112, 112),
        entry("knob", "Knob", knob_filmstrip_data("selector.png", 8), "%d %d %d %d" % ((112 - FS_SEL) // 2, (112 - FS_SEL) // 2, FS_SEL, FS_SEL), "No", "Show", "Always")], "00000000")


def cond_kw(wd):
    if not wd.get("cond"):
        return {}
    i, n, q = wd["cond"]
    return dict(invalidating=["IndexedEnabling/%d/%d/%s" % (i, n, H(q))])


def children_for(wgs, defs):
    ch = []
    data = obj(("version", 1), ("handleName", "Data"))
    for i, wd in enumerate(wgs):
        p, k = wd["param"], wd["kind"]
        remap = [("Data", H(p))]
        bounds = "%d %d %d %d" % (wd["x"], wd["y"], wd["cw"], wd["ch"])
        nm = "%s %s %d" % (p, wd.get("tag") or k, i)
        if k == "button":
            ch.append(entry(nm, "Button", button_data(wd["on"], wd["off"], wd["bid"], wd["group"]), bounds, "No", "Hide", "Always", remap=remap, **cond_kw(wd)))
        elif k == "lamp":
            ch.append(entry(nm, "Image", obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", wd["strip"]),
                                             ("numFrames", wd["frames"]), ("handleName", "Data")), bounds, "No", "Hide", "Always", remap=remap, **cond_kw(wd)))
        elif k == "value":
            ch.append(entry(nm, "Label", label(wd["colour"], wd["height"]), bounds, "No", "Hide", "Always", remap=remap))
        else:
            name = {"knob": "knob_cell", "fknob": "face_knob", "sel": "sel_knob"}[k]
            if name not in defs:
                defs[name] = {"knob": knob_cell, "fknob": face_knob, "sel": sel_knob}[k]()
            ch.append(entry(nm if k != "knob" else p, name, data, bounds, "Yes", "Hide", "Always", remap=remap))
    return ch


def column_rects(columns):
    out = []
    for c, col in enumerate(columns):
        if col:
            x, y = G.cell(c, 0)
            out.append("%d %d %d %d" % (x, y - 3, G.CELL_W, G.ROW_P * (len(col) - 1) + G.CELL_H + 6))
    return out


def build_tui():
    defs, tabs = {}, []
    bgc = "ff5e4330"
    for name, fkey, sub, columns in PG.PAGES:
        ch = children_for(widgets(name, columns), defs)
        tabs.append(obj(("version", 1), ("tabName", name), ("fnKeyIndex", fkey), ("fnKeySubIndex", sub),
                        ("componentDefinition", component_definition([], ch, bgc, bg_image="bg_%s.png" % slug(name))),
                        ("qlinkBoundsData", column_rects(columns))))
    all_defs = list(defs.items()) + [("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    all_defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 4), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    repl = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    repl += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in PARAMS if KINDS[n] == "bool" and n not in CHOICES]
    return obj(("pageData", obj(("version", 1),
                                ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                                             ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in all_defs]))),
                                ("replacementStrings", repl), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))


def slug(name):
    return name.lower().replace(" ", "_")


def build_qlinks():
    def qmap(cols):
        """Column c of the 4 x 4 grid, read top to bottom (Q-Links 13, 9, 5, 1 for the first)."""
        m = {13 + c - 4 * r: P[p] for c, params in enumerate(cols) for r, p in enumerate(params)}
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    def names(columns):
        return [[q for _, q, _ in col] for col in columns]

    maps = [obj(("Tab", fkey + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(names(cols)))) for _, fkey, sub, cols in PG.PAGES]
    maps.append(obj(("Tab", 5), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC)))))
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", maps))), ("Program Mode Q-Links", qmap(names(PG.PAGES[0][3]))))


def check_params(path):
    with open(path, encoding="utf-8") as f:
        params = json.load(f)["params"]
    for i, p in enumerate(params):
        n = p["name"]
        PARAMS.append(n)
        P[n], KINDS[n] = i, p.get("kind")
        DEFAULTS[n] = float(p.get("default") or 0.0)
        DISPLAYS[n] = p.get("display", "")
        if p.get("kind") == "choice" and p.get("choices"):
            CHOICES[n] = list(p["choices"])
    missing = [q for _, _, _, cols in PG.PAGES for col in cols for _, q, _ in col if q not in P]
    if missing:
        sys.exit("make_skin: unknown parameters %s" % missing)


# ------------------------------------------------------------------------------------------------------------------
# Previews: a lit demo state (normalised values)
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Delay On": (1.0, "On"), "Reverb On": (1.0, "On"), "Comp On": (1.0, "On"), "Frequency": (0.66, "1.9 kHz"), "Resonance": (0.32, "41"),
        "Env Amt": (0.62, "+15")}


def norm(p):
    return DEMO[p][0] if p in DEMO else DEFAULTS.get(p, 0.0)


def disp(p):
    return DEMO[p][1] if p in DEMO else DISPLAYS.get(p, "")


def frame(img, value, frames):
    hh, k = img.height // frames, int(round(value * (frames - 1)))
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


def visible(wd):
    if not wd.get("cond"):
        return True
    i, n, q = wd["cond"]
    return int(round(norm(q) * (n - 1))) == i


def render_preview(bg, wgs, assets, qrects=()):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    for wd in wgs:
        p, k = wd["param"], wd["kind"]
        if not visible(wd):
            continue
        if k == "lamp":
            im.alpha_composite(frame(assets[wd["strip"]], norm(p), wd["frames"]), (wd["x"], wd["y"]))
        elif k == "value":
            f = ImageFont.truetype(F_SEMI, int(wd["height"] * 0.82))
            d.text((wd["x"] + wd["cw"] / 2, wd["y"] + wd["ch"] / 2), disp(p), font=f, fill=rgba(SCR_BG if wd.get("dark") else SCR), anchor="mm")
        elif k == "button":
            n = CHOICES.get(p)
            idx = int(round(norm(p) * ((len(n) if n else 2) - 1)))
            on = idx == wd["bid"] if wd["group"] > 1 else norm(p) >= 0.5
            im.alpha_composite(assets[wd["on"] if on else wd["off"]], (wd["x"], wd["y"]))
        elif k == "sel":
            im.alpha_composite(frame(assets["selector.png"], norm(p), 8), (wd["x"] + (112 - FS_SEL) // 2, wd["y"] + (112 - FS_SEL) // 2))
        elif k == "fknob":
            im.alpha_composite(frame(assets["dot_face.png"], norm(p), 127), (wd["x"] + (FCELL - FS_FACE) // 2, wd["y"] + (FCELL - FS_FACE) // 2))
        elif k == "knob":
            im.alpha_composite(frame(assets["dot_deck.png"], norm(p), 127), (wd["x"] + (G.CELL_W - FS_DECK) // 2, wd["y"] + G.KNOB_DY - FS_DECK // 2))
            d.text((wd["x"] + wd["cw"] / 2, wd["y"] + G.VAL_DY + G.VAL_H / 2), disp(p), font=ImageFont.truetype(F_SEMI, 19), fill=rgba(VALUE), anchor="mm")
    for qr in qrects:
        x, y, w, h = map(int, qr.split())
        d.rounded_rectangle([x, y, x + w, y + h], radius=8, outline=(255, 162, 26, 255), width=2)
    return im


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

    def save(nm, im):
        assets[nm] = im
        im.save(os.path.join(a.out, nm), optimize=True)

    save("dot_face.png", dot_strip(G.KNOB_R))
    save("dot_deck.png", dot_strip(G.DECK_R))
    save("selector.png", selector_strip())
    on, off = active_images()
    save("active_on.png", on)
    save("active_off.png", off)
    on, off = gear_images()
    save("gear_on.png", on)
    save("gear_off.png", off)
    for word in ("YES", "NO"):
        on, off = yn_images(word)
        save("%s_on.png" % word.lower(), on)
        save("%s_off.png" % word.lower(), off)
    on, off = deck_key(("ON", "OFF"))
    save("key_on.png", on)
    save("key_off.png", off)
    for w, h in ((48, 48), (106, 48)):
        save("clear_%dx%d.png" % (w, h), Image.new("RGBA", (w, h), (0, 0, 0, 0)))
    bgs = {}
    for name, fkey, sub, columns in PG.PAGES:
        bgs[name] = draw_page(name, fkey, sub, columns)
        bgs[name].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % slug(name)), optimize=True)
        for wd in widgets(name, columns):
            if wd["kind"] == "lamp" and wd["strip"] not in assets:
                save(wd["strip"], wd["make"]())
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)
    for n, fn in (("TUI.json", build_tui), ("Q-Links.json", build_qlinks)):
        with open(os.path.join(a.out, n), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(fn()) + "\n")
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for i, (name, fkey, sub, columns) in enumerate(PG.PAGES):
            for suffix, rects in ((" (qlinks)", column_rects(columns)), ("", ())):
                render_preview(bgs[name], widgets(name, columns), assets, rects).convert("RGB").save(os.path.join(a.preview, "%d-%s%s.png" % (i + 1, name.replace(" ", "-"), suffix)))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "8-BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    mem = sum(v.width * v.height * 4 for v in assets.values())
    print("make_skin: %d files, %.1f KB, %.1f MB of pictures unpacked (without backgrounds)" % (len(os.listdir(a.out)), total / 1024, mem / 1e6))


if __name__ == "__main__":
    main()
