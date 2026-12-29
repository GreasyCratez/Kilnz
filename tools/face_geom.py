"""Kilnz geometry, shared by the 3D bake (render_box.py) and the skin (make_skin.py). No dependencies.

Everything is in MPC screen pixels (1280 x 628). The bake looks through an orthographic camera tilted TILT degrees at 100
px to the inch, set so that a point on the boxes' top faces lands exactly on its screen pixel. A knob's position here is
where the CENTRE OF ITS CAP is seen, so the pointer strips and the touch areas need no correction.
"""
import math

W, H = 1280, 628
PPI = 100.0
TILT = 14.0
BOX_H = 1.30
FACE = (26, 20, 716, 576)          # the machine
DECK = (736, 20, 1254, 576)        # the Q-Link box

KNOB_R = 23.0                      # the machine's knobs
KNOB_H = 0.52                      # inches: tall rubber caps
DECK_R = 26.0
SEL_R = 52.0
SEL_H = 0.46

# ---- the machine's face: control positions
VOLUME = (85, 119)
NAVI = (642, 121)
DATA = [(325 + i * 83, 269) for i in range(4)]
EQ = [(492, 378), (589, 378)]
LEVELS = [(108, 496), (203, 496), (300, 496)]      # Drive, Level, Mix
FREQ, RESO = (444, 496), (637, 496)
SEL = (202, 380)
FACE_KNOBS = [VOLUME, NAVI] + DATA + EQ + LEVELS + [FREQ, RESO]

GEAR = (254, 108, 40, 34)                           # x, y, w, h
PAGE_KEYS = [(60 + i * 63, 184, 52, 32) for i in range(4)]     # FLOW HEAT FX MOD
ACTIVE = (62, 262, 46, 38)
YES_NO = [(596, 184, 40, 32), (648, 184, 40, 32)]
ARROWS = [(494, 484, 40, 34), (545, 484, 40, 34)]
SCREEN = (332, 82, 568, 244)                        # the screen's surround
GLASS = (344, 101, 556, 210)
# circuit k (Clean Boost, Saturation, Glow, Mid Push going up the left; Crunch .. High Gain going down the right)
LAMPS = [(152, 424), (137, 394), (137, 364), (152, 334), (253, 334), (268, 364), (268, 394), (253, 424)]
FILTER_LAMPS = [(493 + i * 15.7, 462) for i in range(7)]
SCREWS = [(40, 36), (702, 36), (40, 562), (371, 562), (702, 562), (371, 36)]

# ---- the deck: four Q-Link columns of up to four
COL_X = [742 + i * 127 for i in range(4)]
COL_W = 124
ROW_Y0, ROW_P = 30, 135
CELL_W, CELL_H = 122, 132
NAME_DY, KNOB_DY, VAL_DY, VAL_H = 14, 66, 101, 28
# the left box of the other pages: a big screen
BIG = (26, 20, 716, 576)
BIG_SCREEN = (60, 60, 682, 500)
BIG_GLASS = (78, 92, 664, 482)


def cell(c, r):
    return COL_X[c] + 1, ROW_Y0 + ROW_P * r


def knob_centre(c, r):
    x, y = cell(c, r)
    return x + CELL_W / 2.0, y + KNOB_DY


def angle_to(c, p):
    """Degrees clockwise from 12 o'clock."""
    return math.degrees(math.atan2(p[0] - c[0], c[1] - p[1]))
