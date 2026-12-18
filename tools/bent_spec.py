"""bent_spec.py - Stadiumz's BENT page. The belt-clip amp opened up on the bench: two bucket brigades, the FET
compressor, the LED clipper and its eight AA cells, after a bender got to them.

Drawn by tools/bent_board.py. Midnight-purple arena mask, a pair of headphones as the mascot, REV GC-88.
"""

import bent_board as bb

bb.MASKS.setdefault("arena", dict(sub=(14, 10, 30), pour=(48, 30, 96), hi=(74, 52, 140), hi2=(110, 84, 186),
                                  hatch=(80, 58, 150), panel=(10, 8, 22), line=(240, 236, 252),
                                  dim=(196, 186, 226), edge=(6, 4, 16), bevel=(56, 40, 112)))

_mascot_mask = bb.mascot_mask


def _phones_mask(kind, x, y, s=1.0):
    """Headphones: a headband arc and two cups, each cup a record."""
    if kind != "phones":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        ax, ay = T(cx, cy)
        bb._ell(d, ax, ay, rx * s, ry * s, fill)

    a0, a1 = T(20, 10), T(190, 200)
    d.arc([bb.P(a0[0]), bb.P(a0[1]), bb.P(a1[0]), bb.P(a1[1])], 180, 360, fill=255, width=bb.PW(14 * s))
    for cx in (30, 180):
        d.rounded_rectangle([bb.P(T(cx - 26, 96)[0]), bb.P(T(cx - 26, 96)[1]), bb.P(T(cx + 26, 176)[0]),
                             bb.P(T(cx + 26, 176)[1])], radius=bb.P(18 * s), fill=255)
        ell(cx, 136, 18, 18, 0)
        ell(cx, 136, 11, 11)
        ell(cx, 136, 4, 4, 0)
    return m, [], []


bb.mascot_mask = _phones_mask

COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


POTS_Y = 78
CHIPS = ((520, 300), (720, 300))       # the doubler's BBD and the six-tap echo BBD
FET = (470, 200)
LEDS = (640, 200)
CELLS = (690, 430)


def _fet(d, x, y, label):
    bb.silk_rect(d, (x - 16, y - 14, x + 16, y + 14), r=2)
    bb.silk_text(d, (x - 10, y - 6), label, 11)
    for dx in (-8, 0, 8):
        bb.solder_joint(d, x + dx, y + 22, 3.5)


def parts(d, lyr):
    _ = lyr
    for x, lab in zip((470, 600, 730), ("VOL", "MODE", "FX")):
        bb.pot(d, x, POTS_Y, 20, "")
        bb.silk_text(d, (x + 24, POTS_Y - 28), lab, 12)
    _fet(d, FET[0], FET[1], "Q101")
    bb.silk_text(d, (FET[0] - 30, FET[1] + 36), "COMP", 12)
    bb.led(d, LEDS[0], LEDS[1], 9)
    bb.led(d, LEDS[0] + 30, LEDS[1], 9)
    bb.silk_text(d, (LEDS[0] - 14, LEDS[1] + 18), "D3 D4", 11)
    bb.dip(d, CHIPS[0][0], CHIPS[0][1], 8, 70, 28, lines=("BBD",))
    bb.silk_text(d, (CHIPS[0][0] - 40, CHIPS[0][1] + 30), "DOUBLER", 12)
    bb.dip(d, CHIPS[1][0], CHIPS[1][1], 14, 110, 30, lines=("BBD 6-TAP",))
    bb.silk_text(d, (CHIPS[1][0] - 40, CHIPS[1][1] + 32), "CHAMBER", 12)
    bb.dip(d, 620, 400, 8, 64, 28, lines=("CLOCK",))
    bb.battery_9v(d, CELLS[0], CELLS[1], 130, 72)
    bb.silk_text(d, (CELLS[0] + 10, CELLS[1] - 18), "BT1  8xAA", 13, bold=True)
    bb.resistor(d, 360, 470, 500)
    bb.film_box(d, 470, 430, 28, 14, "C106")


SPEC = dict(
    mask="arena",
    title="STADIUMZ",
    rev="REV GC-88",
    mascot=("phones", 790, 70, 0.5),
    seed=88,
    top=[
        dict(kind="knob", param="Clock", name="Clock", pad_dx=LPAD, to=(620 - 30, 400),
             path=bb.route_hv(lpad(0), (620 - 30, 400))),
        dict(kind="knob", param="Starve", name="Starve", pad_dx=LPAD, to=(CELLS[0] - 30, CELLS[1]),
             path=bb.route_hv(lpad(1), (CELLS[0] - 30, CELLS[1]))),
        dict(kind="knob", param="Pump", name="Pump", pad_dx=LPAD, to=(FET[0] - 10, FET[1]),
             path=bb.route_hv(lpad(2), (FET[0] - 10, FET[1]))),
        dict(kind="knob", param="Howl", name="Howl", pad_dx=LPAD, to=(CHIPS[1][0] - 40, CHIPS[1][1] + 10),
             path=bb.route_hv(lpad(3), (CHIPS[1][0] - 40, CHIPS[1][1] + 10))),
    ],
    bottom=[
        dict(kind="knob", param="Fold", name="Fold", pad_dx=RPAD, to=(LEDS[0] + 30, LEDS[1]),
             path=bb.route_hv(rpad(0), (LEDS[0] + 30, LEDS[1]))),
        dict(kind="knob", param="Warble", name="Warble", pad_dx=RPAD, to=(CHIPS[0][0] + 30, CHIPS[0][1]),
             path=bb.route_hv(rpad(1), (CHIPS[0][0] + 30, CHIPS[0][1]))),
        dict(kind="seg", param="Voice", name="Voice", options=["LED", "Diode", "Fuzz"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(470, POTS_Y + 24), (470, 160), (FET[0], 160), (FET[0], FET[1] - 16)],
        [(FET[0] + 16, FET[1]), (LEDS[0] - 10, LEDS[1])],
        [(LEDS[0] + 40, LEDS[1]), (CHIPS[0][0], 240), (CHIPS[0][0], CHIPS[0][1] - 16)],
        [(CHIPS[0][0] + 36, CHIPS[0][1]), (CHIPS[1][0] - 56, CHIPS[1][1])],
        [(CELLS[0] - 66, CELLS[1]), (620, CELLS[1]), (620, 416)],
    ],
    parts=parts,
    tape=[(CHIPS[1][0], CHIPS[1][1], 40, 14, -6, 76)],
    wires=[
        ((620, 424), (660, 380), (700, 330), (CHIPS[1][0] + 8, CHIPS[1][1] + 8), (240, 190, 50)),
    ],
    leads=[],
    glue=[(470, 448, 16, 8)],
    kapton=[],
    sticker=(850, 396),
    notes=[
        (360, 440, "slow the clock", 18, -4),
        (372, 528, "starve the cells", 18, 3),
        (336, 244, "let the FET breathe", 18, -3),
        (694, 190, "fold the LEDs", 18, 4),
        (820, 260, "wobble the BBD", 18, -3),
        (842, 584, "flip it", 20, -5),
    ],
    arrows=[[(900, 560), (920, 552), (944, 540)]],
    skulls=[(910, 318, 9)],
    stars=[(640, 150)],
    tag=(880, 456),
    legend=(360, 566),
)

PRODUCT = "Stadiumz"
TABS = ["AMP", "BENT"]
ACTIVE = 1
DEMO = {"Clock": (0.3, "30 %"), "Starve": (0.0, "Off"), "Pump": (0.45, "45 %"), "Howl": (0.0, "Off"),
        "Fold": (0.2, "20 %"), "Warble": (0.6, "60 %"), "Voice": (1, ""), "Bend": (1, "")}
