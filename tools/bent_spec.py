"""bent_spec.py - Kilnz's BENT page: the machine's analog board after a circuit bender got to it (drawn by
tools/bent_board.py, the family's shared board; this file only says what is on Kilnz's board).

The board: an input buffer, the drive circuit, a diode pair, the filter chip, a clock and the supply. The bends:
  STARVE  a resistor in the supply                      -> the circuit runs out of headroom and splats
  LEAK    the output soldered back to the input         -> it feeds on itself, only while you play
  HUM     a lifted ground                               -> mains hum that rides on the sound
  JOINT   a cold solder joint                           -> it lets go now and then
  CLOCK   the sample clock divided                      -> fewer and fewer samples
  HEAT    the case shut and left to cook                -> bias and cutoff wander, more the longer it plays
  DIODES  the clipping pair swapped                     -> Stock, Germanium, LEDs
  BEND    the toggle that switches all of it in (down = the stock box)
Kiln-red solder mask ("ember"), a cat asleep on a bottle kiln in the copper, REV GC-172.

Q-Links in COLUMNS: left column (bank 1) Starve, Leak, Hum, Joint; right column (bank 2) Clock, Heat, Diodes, BEND.
"""

import math

import bent_board as bb

# ---- Kilnz's own mascot (added to the shared board's tables at import)
_mascot_mask = bb.mascot_mask


def _cat_mask(kind, x, y, s=1.0):
    """A cat curled up to the warmth on top of a bottle kiln with a fire in its mouth."""
    if kind != "kilncat":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    K = bb.K

    def T(px, py):
        return (x + px * s, y + py * s)

    def P(px, py):
        return (T(px, py)[0] * K, T(px, py)[1] * K)

    def poly(pts, fill=255):
        d.polygon([P(*q) for q in pts], fill=fill)

    def ell(cx, cy, rx, ry, fill=255):
        d.ellipse([P(cx - rx, cy - ry), P(cx + rx, cy + ry)], fill=fill)

    # the kiln: a brick dome on a plinth
    d.pieslice([P(20, 62), P(180, 214)], 180, 360, fill=255)
    poly([(20, 136), (180, 136), (180, 150), (20, 150)])
    ell(100, 136, 25, 30, 0)                                   # the fire mouth
    poly([(75, 136), (125, 136), (125, 150), (75, 150)], 0)
    poly([(84, 150), (80, 134), (91, 138), (94, 118), (103, 132), (110, 122), (112, 137), (120, 132), (116, 150)])
    for yy, x0, x1 in ((90, 50, 150), (112, 28, 74), (112, 126, 172)):     # brick courses
        d.line([P(x0, yy), P(x1, yy)], fill=0, width=int(3 * s * K))
    # the cat on top
    ell(108, 50, 34, 20)                                       # curled body
    ell(70, 42, 19, 17)                                        # head
    poly([(53, 36), (54, 14), (70, 27)])                       # ears
    poly([(70, 27), (86, 14), (87, 36)])
    d.line([P(138, 52), P(158, 58), P(160, 76), P(146, 84)], fill=255, width=int(10 * s * K), joint="curve")   # tail
    extras = [([T(58, 41), T(62, 44), T(66, 41)], 2), ([T(74, 41), T(78, 44), T(82, 41)], 2),      # eyes shut
              ([T(56, 49), T(40, 46)], 1), ([T(56, 52), T(41, 55)], 1), ([T(84, 49), T(100, 46)], 1), ([T(84, 52), T(99, 55)], 1)]
    dots = [(*T(70, 49), 2.4 * s)]
    return m, extras, dots


bb.mascot_mask = _cat_mask
bb.MASKS["ember"] = dict(sub=(40, 16, 12), pour=(116, 46, 30), hi=(140, 60, 38), hi2=(176, 86, 52), hatch=(170, 80, 50),
                         panel=(26, 12, 10), line=(250, 232, 220), dim=(238, 210, 194), edge=(30, 12, 8), bevel=(160, 78, 52))

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


_control_layout = bb.control_layout


def _layout_48(ctl, row, col):
    """The BANK segments at 50 px tall (the shared board draws them 40 px, under the 48 px touch minimum)."""
    out = _control_layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":
            wd["y"] -= 3
            wd["h"] = 50
    return out


bb.control_layout = _layout_48


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
IN = (410, 120)          # the codec
DIO = (520, 120)         # its coupling capacitor
ADC = (640, 150)         # the effects DSP (SPILL)
LATCH = (640, 262)       # the address counter (SKIP)
DAC = (640, 374)         # the sample RAM (BURN, BANK)
XTAL = (850, 120)        # the master clock (WARP)
DIV = (840, 220)         # the clock divider (CLOCK)
VCF = (440, 374)         # the output amp
REG = (820, 330)         # the supply (MOTOR)
RSAG = (770, 420)        # the resistor put in it


def parts(d, lyr):
    _ = lyr
    bb.dip(d, IN[0], IN[1], 8, 80, 36, ["BUFFER"], print_size=12)
    bb.silk_text(d, (IN[0] - 46, IN[1] - 44), "U1", 13)
    bb.ceramic(d, DIO[0], DIO[1], 8, "C1")
    bb.silk_text(d, (DIO[0] - 18, DIO[1] + 16), "10n", 12)
    bb.dip(d, ADC[0], ADC[1], 14, 150, 48, ["DRIVE", "CIRCUIT"], print_size=13)
    bb.silk_text(d, (ADC[0] - 98, ADC[1] - 14), "U2", 14)
    bb.dip(d, LATCH[0], LATCH[1], 14, 150, 44, ["DIODE PAIR"], print_size=12)
    bb.silk_text(d, (LATCH[0] - 98, LATCH[1] - 14), "U3", 14)
    bb.dip(d, DAC[0], DAC[1], 14, 150, 44, ["FILTER"], print_size=13)
    bb.silk_text(d, (DAC[0] - 98, DAC[1] - 14), "U4", 14)
    bb.crystal(d, XTAL[0], XTAL[1], "16.93")
    bb.silk_text(d, (XTAL[0] - 30, XTAL[1] - 34), "Y1", 13)
    bb.dip(d, DIV[0], DIV[1], 8, 96, 40, ["CLOCK", "DIVIDER"], print_size=12)
    bb.dip(d, VCF[0], VCF[1], 8, 100, 40, ["LINE", "OUT"], print_size=12)
    bb.silk_text(d, (VCF[0] - 56, VCF[1] - 46), "U5", 13)
    bb.electrolytic(d, REG[0], REG[1], 20, "220u", col=(30, 30, 34))
    bb.silk_text(d, (REG[0] + 26, REG[1] - 18), "5V", 12)
    bb.resistor(d, RSAG[0], RSAG[0] + 70, RSAG[1])


def on_tape(d, lyr):
    _ = lyr
    # DIODES: three taped jumpers (Stock, Germanium, LEDs)
    for x, label, col in ((640, "STK", (30, 60, 140)), (724, "GER", (220, 110, 40)), (808, "LED", (200, 60, 50))):
        bb.film_box(d, x, 540, 46, 24, label, col)
        bb.leads(d, (x - 12, 552), (x - 16, 564), 2)
        bb.leads(d, (x + 12, 552), (x + 16, 564), 2)


PRODUCT = "Kilnz"
TABS = ["HEAT", "FLOW", "FX", "MOD", "BENT"]
ACTIVE = 4
DEMO = {"Starve": (0.45, "0.45"), "Leak": (0.3, "0.30"), "Hum": (0.0, "0.00"), "Cold Joint": (0.25, "0.25"), "Lost Clock": (0.4, "0.40"),
        "Overheat": (0.0, "0.00"), "Diodes": (1, ""), "Bend": (1, "")}


def _knob(param, pad, to):
    left = pad[0] < 600
    return dict(kind="knob", param=param, name=param, pad_dx=LPAD if left else RPAD, to=to, path=bb.route_hv(pad, to))


SPEC = dict(
    mask="ember",
    title="KILNZ",
    rev="REV GC-172",
    mascot=("kilncat", 354, 434, 0.96),
    seed=172,
    top=[
        _knob("Starve", lpad(0), (LATCH[0] - 70, LATCH[1] - 24)),
        _knob("Leak", lpad(1), (XTAL[0] - 10, XTAL[1] + 30)),
        dict(_knob("Hum", lpad(2), (LATCH[0] - 70, LATCH[1] + 26)),
             path=[lpad(2), (352, 434), (520, 434), (520, 288), (LATCH[0] - 70, LATCH[1] + 26)]),
        dict(kind="knob", param="Cold Joint", name="Cold Joint"),      # no trace: the mascot lies where it would run
    ],
    bottom=[
        _knob("Lost Clock", rpad(0), (LATCH[0] + 70, LATCH[1] - 24)),
        _knob("Overheat", rpad(1), (LATCH[0] + 60, LATCH[1] + 26)),
        dict(kind="seg", param="Diodes", name="Diodes", options=["Stock", "Germ", "LEDs"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(IN[0] + 42, IN[1]), (DIO[0] - 8, DIO[1])],
        [(DIO[0] + 8, DIO[1]), (560, DIO[1]), (560, ADC[1])],
        [(XTAL[0], XTAL[1] + 20), (XTAL[0], DIV[1] - 22)],
        [(DIV[0] - 50, DIV[1]), (730, DIV[1]), (730, ADC[1])],
        [(DAC[0] - 78, DAC[1]), (VCF[0] + 52, VCF[1])],
        [(REG[0], REG[1] + 22), (REG[0], RSAG[1])],
    ] + [[(ADC[0] - 60 + i * 20, ADC[1] + 26), (ADC[0] - 60 + i * 20, LATCH[1] - 24)] for i in range(7)]
      + [[(LATCH[0] - 60 + i * 20, LATCH[1] + 24), (LATCH[0] - 60 + i * 20, DAC[1] - 24)] for i in range(7)],
    parts=parts,
    tape=[(724, 544, 262, 46, 0.8, 90), (REG[0] + 10, REG[1] + 34, 84, 24, -4.0, 18)],
    on_tape=on_tape,
    wires=[
        ((DAC[0] - 60, DAC[1] + 24), (520, 440), (350, 300), (IN[0] - 30, IN[1] + 22), (240, 200, 40)),            # SPILL
        ((LATCH[0] + 60, LATCH[1] - 24), (760, 200), (760, 320), (DAC[0] + 60, DAC[1] - 22), (226, 60, 60)),       # SKIP
        ((LATCH[0] + 40, LATCH[1] - 24), (700, 190), (780, 260), (DAC[0] + 40, DAC[1] - 22), (236, 236, 236)),     # SKIP
    ],
    leads=[],
    glue=[(XTAL[0], XTAL[1], 24, 20), (RSAG[0] + 35, RSAG[1], 44, 20)],
    kapton=[(LATCH[0] + 30, LATCH[1] + 34, 56, 14, 6, 21)],
    notes=[
        (738, 52, "back to the input", 18, -3),
        (428, 262, "supply starved", 18, -3),
        (790, 452, "ground lifted", 18, 2),
        (396, 208, "feeds itself", 18, -2),
        (640, 490, "swapped diodes", 19, -2, bb.PAINT_RED),
        (556, 462, "warm spot", 19, -4),
    ],
    arrows=[],
    skulls=[(1150, 120, 10)],
    stars=[(372, 52), (944, 440)],
    tag=(856, 480),
    legend=(540, 578),
)
