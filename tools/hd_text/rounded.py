"""Round companion face: monoline letters swept along paths with an elliptical pen.

Paths live in a unit square that maps to the pen's centre line, so a glyph keeps
its stem and bar weights at any width and height.
"""
from . import typeface
from .typeface import GLYPHS as SQUARE

GLYPHS = {}
ROUND, SHARP = 1, 0
BOWL = ((0, 0), (1, 0), (1, 1), (0, 1))


def glyph(characters):
    def register(draw):
        for character in characters:
            GLYPHS.setdefault(character, []).append(draw)
        return draw
    return register


def reuse(characters, name):
    for character in characters:
        GLYPHS.setdefault(character, []).append(
            next(draw for draw in SQUARE[character] if draw.__name__ == name))


for characters, name in (("I|", "plain_bar"), ("I", "serif_i"), ("L", "square_l"), ("T", "square_t"), ("H", "square_h"),
                         ("E", "square_e"), ("F", "square_f"), ("Vv", "pointed_v"), ("Xx", "crossed_x"),
                         ("Y", "forked_y"), ("Zz", "diagonal_z"), ("N", "diagonal_n"), ("M", "pointed_m"),
                         ("i", "dotted_stem"), ("!", "exclamation"), (".-_", "solid_mark"), ("'", "slanted_mark"),
                         (",", "comma"),
                         (":", "colon"), (";", "semicolon"), ("/", "slash"), ("+", "plus"), ("=", "equals"),
                         ("\"", "quotes"), ("%", "percent"), ("#", "number_sign"), ("*", "asterisk"),
                         ("(", "left_parenthesis"), (")", "right_parenthesis"), ("&", "ampersand"),
                         ("K", "cut_k")):
    reuse(characters, name)


def line(o, *points, closed=False, reach=0.5):
    """Sweep the pen along points (x, y) or (x, y, SHARP), rounding every other corner."""
    b = o.box
    across, down = max(b.width - b.stem, 0), max(b.height - b.bar, 0)
    placed = [(b.stem / 2 + point[0] * across, b.bar / 2 + point[1] * down, point[2] if len(point) > 2 else ROUND)
              for point in points]
    return o.sweep(placed, closed, reach)


def tip(o, reach=0.27):
    """Keep a terminal clear of its neighbouring stroke as the bars get heavier."""
    return min(reach, max(0.04, 0.42 - 1.15 * o.box.bar / o.box.height))


@glyph("Oo0")
def bowl(o):
    return line(o, *BOWL, closed=True)


@glyph("Cc")
def open_bowl(o):
    end = tip(o)
    return line(o, (1, end), (1, 0), (0, 0), (0, 1), (1, 1), (1, 1 - end))


@glyph("G")
def spurred_bowl(o):
    return line(o, (1, tip(o, 0.22)), (1, 0), (0, 0), (0, 1), (1, 1), (1, 0.55, SHARP), (0.55, 0.55))


@glyph("Ss")
def curved_s(o):
    end = tip(o, 0.2)
    return line(o, (1, end), (1, 0), (0, 0), (0, 0.48), (1, 0.52), (1, 1), (0, 1), (0, 1 - end))


@glyph("D")
def full_d(o):
    return line(o, (0, 0, SHARP), (1, 0), (1, 1), (0, 1, SHARP), closed=True)


@glyph("B")
def double_bowl(o):
    line(o, (0, 0, SHARP), (0.92, 0), (0.92, 0.47), (0, 0.47, SHARP), closed=True)
    return line(o, (0, 0.47, SHARP), (1, 0.47), (1, 1), (0, 1, SHARP), closed=True)


@glyph("P")
def upper_p(o):
    line(o, (0, 0, SHARP), (1, 0), (1, 0.56), (0, 0.56, SHARP), closed=True)
    return line(o, (0, 0), (0, 1))


@glyph("R")
def legged_r(o):
    b = o.box
    line(o, (0, 0, SHARP), (1, 0), (1, 0.52), (0, 0.52, SHARP), closed=True)
    line(o, (0, 0), (0, 1))
    waist = b.bar / 2 + 0.52 * (b.height - b.bar)
    start = max(b.width * 0.48, b.stem)
    foot = b.width + b.stem * 0.08
    return o.polygon((start - b.stem * 0.4, waist), (start + b.stem * 0.75, waist), (foot, b.height),
                     (foot - b.stem * 1.12, b.height))


@glyph("A")
def pointed_a(o):
    b = o.box
    middle, half = b.width / 2, min(b.stem * 0.62, b.width / 2)
    foot = min(b.stem * 1.05, b.width * 0.45)
    o.polygon((middle - half, 0), (middle + half, 0), (b.width, b.height), (b.width - foot, b.height),
              (middle, b.height * 0.2), (foot, b.height), (0, b.height))
    top = b.height * 0.62
    inset = b.width * 0.5 * (1 - top / b.height) + foot * 0.4
    return o.rect(inset, top, b.width - inset, top + b.bar * 0.85)


@glyph("J")
def hooked_j(o):
    return line(o, (1, 0), (1, 1), (0, 1), (0, 0.68))


@glyph("Q")
def tailed_q(o):
    b = o.box
    line(o, *BOWL, closed=True)
    return o.polygon((b.width * 0.52, b.height * 0.62), (b.width * 0.52 + b.stem, b.height * 0.62),
                     (b.width, b.height), (b.width - b.stem, b.height))


@glyph("U")
def cup(o):
    return line(o, (0, 0), (0, 1), (1, 1), (1, 0))


@glyph("Ww")
def pointed_w(o):
    b = o.box
    stem = min(b.stem, b.width * 0.25)
    half, middle = stem / 2, b.width / 2
    feet = b.width * 0.27, b.width * 0.73
    o.polygon((0, 0), (stem, 0), (feet[0] + half, b.height), (feet[0] - half, b.height))
    o.polygon((middle - half, 0), (middle + half, 0), (feet[0] + half, b.height), (feet[0] - half, b.height))
    o.polygon((middle - half, 0), (middle + half, 0), (feet[1] + half, b.height), (feet[1] - half, b.height))
    return o.polygon((b.width - stem, 0), (b.width, 0), (feet[1] + half, b.height), (feet[1] - half, b.height))


@glyph("1")
def flagged_one(o):
    b = o.box
    left = b.width - b.stem
    o.rect(left, 0, b.width, b.height)
    return o.polygon((left + b.stem * 0.2, 0), (b.width, 0), (b.width, b.bar), (left, b.height * 0.14 + b.bar * 0.8),
                     (0, b.height * 0.18 + b.bar), (0, b.height * 0.18))


@glyph("1")
def based_one(o):
    b = o.box
    left = (b.width - b.stem) * 0.55
    o.rect(left, 0, left + b.stem, b.height).rect(0, b.height - b.bar, b.width, b.height)
    return o.polygon((left, 0), (left + b.stem, 0), (left, b.height * 0.2 + b.bar * 0.7), (0, b.height * 0.32),
                     (0, b.height * 0.18))


@glyph("2")
def curved_two(o):
    b = o.box
    line(o, (0, 0.27), (0, 0), (1, 0), (1, 0.48), (0.62, 0.62), (0, 0.98, SHARP))
    return o.rect(0, b.height - b.bar, b.width, b.height)


@glyph("3")
def curved_three(o):
    end = tip(o, 0.22)
    line(o, (0, end), (0, 0), (0.96, 0), (0.96, 0.47), (0.35, 0.47))
    return line(o, (0.35, 0.47), (1, 0.47), (1, 1), (0, 1), (0, 1 - end))


@glyph("4")
def sloped_four(o):
    b = o.box
    right = b.width * 0.98 - b.stem * 0.35
    left = right - b.stem
    level = b.height * 0.62
    o.rect(left, 0, right, b.height).rect(0, level, b.width, level + b.bar)
    return o.polygon((left - b.stem * 0.1, 0), (right, 0), (b.stem * 0.95, level + b.bar * 0.5), (0, level + b.bar * 0.5),
                     (0, level - b.bar * 0.1))


@glyph("5")
def curved_five(o):
    line(o, (0.95, 0, SHARP), (0.08, 0, SHARP), (0.02, 0.46, SHARP))
    return line(o, (0.02, 0.44), (0.3, 0.38), (1, 0.38), (1, 1), (0, 1), (0, 1 - tip(o, 0.22)))


@glyph("6")
def curved_six(o):
    line(o, (0, 0.42), (1, 0.42), (1, 1), (0, 1), closed=True)
    return line(o, (0.97, tip(o, 0.2)), (0.97, 0), (0, 0), (0, 0.72))


@glyph("7")
def sloped_seven(o):
    b = o.box
    foot = b.width * 0.24
    o.rect(0, 0, b.width, b.bar)
    return o.polygon((b.width - b.stem * 1.15, b.bar * 0.8), (b.width, b.bar * 0.8), (foot + b.stem, b.height),
                     (foot, b.height))


@glyph("8")
def curved_eight(o):
    line(o, (0.05, 0), (0.95, 0), (0.95, 0.47), (0.05, 0.47), closed=True)
    return line(o, (0, 0.47), (1, 0.47), (1, 1), (0, 1), closed=True)


@glyph("9")
def curved_nine(o):
    line(o, (0, 0), (1, 0), (1, 0.58), (0, 0.58), closed=True)
    return line(o, (1, 0.28), (1, 1), (0.03, 1), (0.03, 1 - tip(o, 0.2)))


@glyph("a")
def two_storey_a(o):
    line(o, (0.06, tip(o, 0.2)), (0.06, 0), (0.94, 0), (0.94, 1))
    return line(o, (0.94, 0.45), (0, 0.45), (0, 1), (0.94, 1), closed=True)


@glyph("b")
def ascending_b(o):
    line(o, (0, 0), (0, 1))
    return line(o, (0, 0.3), (1, 0.3), (1, 1), (0, 1), closed=True)


@glyph("d")
def ascending_d(o):
    line(o, (1, 0), (1, 1))
    return line(o, (0, 0.3), (1, 0.3), (1, 1), (0, 1), closed=True)


@glyph("e")
def curved_e(o):
    return line(o, (0, 0.5, SHARP), (1, 0.5, SHARP), (1, 0), (0, 0), (0, 1), (0.96, 1), (0.96, 1 - tip(o, 0.2)))


@glyph("f")
def hooked_f(o):
    b = o.box
    line(o, (1, 0), (0.38, 0), (0.38, 1))
    return o.rect(0, b.height * 0.27, b.width, b.height * 0.27 + b.bar)


@glyph("g")
def hooked_g(o):
    line(o, (0, 0), (1, 0), (1, 0.7), (0, 0.7), closed=True)
    return line(o, (1, 0), (1, 1), (0.04, 1), (0.04, 0.9))


@glyph("h")
def arched_h(o):
    line(o, (0, 0), (0, 1))
    return line(o, (0, 0.6), (0, 0.29), (1, 0.29), (1, 1))


@glyph("j")
def dotted_j(o):
    b = o.box
    stem = min(b.stem, b.width)
    o.rect(b.width - stem, 0, b.width, min(b.bar, b.height * 0.16))
    return line(o, (1, 0.24), (1, 1), (0, 1))


@glyph("k")
def ascending_k(o):
    b = o.box
    top, half = b.height * 0.3, b.height * 0.62
    reach = min(b.stem * 1.2, b.width * 0.5)
    joint = min(b.stem * 0.75, b.width * 0.4)
    o.rect(0, 0, b.stem, b.height)
    o.polygon((b.width - reach, top), (b.width, top), (joint + reach, half + b.bar * 0.4), (joint, half + b.bar * 0.4))
    return o.polygon((joint + b.stem * 0.3, half - b.bar * 0.4), (joint + b.stem * 0.3 + reach, half - b.bar * 0.4),
                     (b.width, b.height), (b.width - reach, b.height))


@glyph("l")
def tall_l(o):
    b = o.box
    return o.rect(0, 0, b.width, b.height)


@glyph("m")
def double_arch(o):
    b = o.box
    stem = min(b.stem, b.width * 0.24)
    slim = typeface.Outline(typeface.Box(b.width, b.height, stem, b.bar), o.layers)
    line(slim, (0, 0), (0, 1))
    line(slim, (0, 0.5), (0, 0), (0.5, 0), (0.5, 1))
    line(slim, (0.5, 0.5), (0.5, 0), (1, 0), (1, 1))
    return o


@glyph("n")
def arch(o):
    line(o, (0, 0), (0, 1))
    return line(o, (0, 0.5), (0, 0), (1, 0), (1, 1))


@glyph("p")
def descending_p(o):
    line(o, (0, 0), (0, 1))
    return line(o, (0, 0), (1, 0), (1, 0.72), (0, 0.72), closed=True)


@glyph("q")
def descending_q(o):
    line(o, (1, 0), (1, 1))
    return line(o, (0, 0), (1, 0), (1, 0.72), (0, 0.72), closed=True)


@glyph("r")
def short_arch(o):
    line(o, (0, 0), (0, 1))
    return line(o, (0, 0.5), (0, 0), (1, 0))


@glyph("t")
def crossed_t(o):
    b = o.box
    line(o, (0.35, 0), (0.35, 1), (1, 1))
    return o.rect(0, b.height * 0.22, b.width, b.height * 0.22 + b.bar)


@glyph("u")
def lower_u(o):
    line(o, (1, 0), (1, 1))
    return line(o, (0, 0), (0, 1), (1, 1), (1, 0.5))


@glyph("y")
def tailed_y(o):
    b = o.box
    turn = b.height * 0.72
    half = b.stem / 2
    middle = b.width * 0.5
    o.polygon((0, 0), (b.stem, 0), (middle + half, turn), (middle - half, turn))
    return o.polygon((b.width - b.stem, 0), (b.width, 0), (middle + half * 0.2, b.height), (b.width * 0.12, b.height),
                     (b.width * 0.12, b.height - b.bar), (middle - half * 1.2, b.height - b.bar))


@glyph("?")
def curved_question(o):
    b = o.box
    dot = min(b.bar, b.height * 0.2)
    line(o, (0, 0.24), (0, 0), (1, 0), (1, 0.4), (0.5, 0.5), (0.5, 0.68))
    return o.rect(b.width / 2 - b.stem / 2, b.height - dot, b.width / 2 + b.stem / 2, b.height)
