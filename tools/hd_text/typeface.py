"""Parametric AeroGauge HD typeface.

Each glyph is a stack of polygons in a width by height box, built from the
vertical stem and horizontal bar weights of the source font it replaces.
"""
from dataclasses import dataclass, field

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


@dataclass(frozen=True)
class Box:
    width: float
    height: float
    stem: float
    bar: float

    @property
    def cut(self):
        return min(self.stem, self.bar) * 0.55

    @property
    def middle(self):
        return (self.height - self.bar) / 2


@dataclass
class Outline:
    box: Box
    layers: list = field(default_factory=list)

    def polygon(self, *points, ink=1):
        self.layers.append((ink, points))
        return self

    def rect(self, left, top, right, bottom, ink=1):
        if right > left and bottom > top:
            self.polygon((left, top), (right, top), (right, bottom), (left, bottom), ink=ink)
        return self

    def erase(self, left, top, right, bottom):
        return self.rect(left, top, right, bottom, ink=0)

    def panel(self, left, top, right, bottom, cuts=""):
        c = self.box.cut
        nw, ne, se, sw = (c if name in cuts.split() else 0 for name in ("nw", "ne", "se", "sw"))
        return self.polygon((left + nw, top), (right - ne, top), (right, top + ne), (right, bottom - se),
                            (right - se, bottom), (left + sw, bottom), (left, bottom - sw), (left, top + nw))

    def ring(self, left, top, right, bottom, cuts=""):
        self.panel(left, top, right, bottom, cuts)
        return self.erase(left + self.box.stem, top + self.box.bar, right - self.box.stem, bottom - self.box.bar)

    def stroke(self, start, end, thickness):
        (x0, y0), (x1, y1) = start, end
        half = thickness / 2
        return self.polygon((x0 - half, y0), (x0 + half, y0), (x1 + half, y1), (x1 - half, y1))

    def sweep(self, points, closed=False, reach=0.5):
        """Drag an elliptical pen along points (x, y, rounded), squaring off ends and sharp corners."""
        half_stem, half_bar = self.box.stem / 2, self.box.bar / 2
        path = round_corners(points, closed, reach)
        for (x0, y0), (x1, y1) in zip(path, path[1:]):
            across, down = (x1 - x0) / half_stem, (y1 - y0) / half_bar
            length = np.hypot(across, down)
            if length < 1e-6:
                continue
            dx, dy = -down / length * half_stem, across / length * half_bar
            self.polygon((x0 + dx, y0 + dy), (x1 + dx, y1 + dy), (x1 - dx, y1 - dy), (x0 - dx, y0 - dy))
        for x, y in path[1:-1]:
            self.polygon(*((x + half_stem * np.cos(turn), y + half_bar * np.sin(turn))
                           for turn in np.linspace(0, 2 * np.pi, 24, endpoint=False)))
        squared = [point for point in points if not point[2]] + ([] if closed else [points[0], points[-1]])
        for x, y, _ in squared:
            self.rect(x - half_stem, y - half_bar, x + half_stem, y + half_bar)
        return self


ELLIPTICAL = 1.2


def round_corners(points, closed, reach, steps=10):
    """Replace every rounded corner with an elliptical arc reaching towards the next corners."""
    path = []
    count = len(points)
    for index, (x, y, rounded) in enumerate(points):
        if not rounded or not closed and index in (0, count - 1):
            path.append((x, y))
            continue
        before, after = points[index - 1], points[(index + 1) % count]
        arms = []
        for neighbour, last in ((before, not closed and index == 1), (after, not closed and index == count - 2)):
            across, down = neighbour[0] - x, neighbour[1] - y
            length = max(np.hypot(across, down), 1e-6)
            arms.append((across / length, down / length, length * (1.0 if last or not neighbour[2] else reach)))
        radius = min(arm[2] for arm in arms) * ELLIPTICAL
        ends = [(x + across * min(limit, radius), y + down * min(limit, radius)) for across, down, limit in arms]
        for turn in np.linspace(0, np.pi / 2, steps):
            before_weight, after_weight = 1 - np.sin(turn), 1 - np.cos(turn)
            path.append((x + (ends[0][0] - x) * before_weight + (ends[1][0] - x) * after_weight,
                         y + (ends[0][1] - y) * before_weight + (ends[1][1] - y) * after_weight))
    return path + path[:1] if closed else path


GLYPHS = {}
ALL_CORNERS = "nw ne se sw"


def glyph(characters):
    def register(draw):
        for character in characters:
            GLYPHS.setdefault(character, []).append(draw)
        return draw
    return register


def render_layers(outline, scale, padding=0.0, slant=0.0, rounding=0.0, origin=(0.0, 0.0), size=None):
    box = outline.box
    if size is None:
        size = (box.width + abs(slant) * box.height + 2 * padding, box.height + 2 * padding)
        origin = (padding, padding)
    pixels = (max(1, round(size[0] * scale)), max(1, round(size[1] * scale)))
    margin = int(np.ceil(rounding * scale * 3))
    mask = Image.new("L", (pixels[0] + 2 * margin, pixels[1] + 2 * margin), 0)
    pen = ImageDraw.Draw(mask)
    for ink, points in outline.layers:
        placed = [((origin[0] + x + slant * (box.height - y)) * scale + margin, (origin[1] + y) * scale + margin)
                  for x, y in points]
        fill_polygon(pen, placed, 255 if ink else 0)
    if rounding > 0:
        blurred = mask.filter(ImageFilter.GaussianBlur(float(rounding * scale)))
        mask = blurred.point([0 if level < 128 else 255 for level in range(256)])
    return mask.crop((margin, margin, margin + pixels[0], margin + pixels[1]))


def fill_polygon(pen, points, value):
    xs = [round(x) for x, _ in points]
    ys = [round(y) for _, y in points]
    if len(points) == 4 and len(set(xs)) <= 2 and len(set(ys)) <= 2:
        if max(xs) > min(xs) and max(ys) > min(ys):
            pen.rectangle((min(xs), min(ys), max(xs) - 1, max(ys) - 1), fill=value)
        return
    pen.polygon([(x - 0.5, y - 0.5) for x, y in points], fill=value)


def coverage(outline, size, origin, slant=0.0, detail=8, rounding=0.0):
    mask = render_layers(outline, detail, slant=slant, rounding=rounding, origin=origin, size=size)
    width, height = round(size[0]), round(size[1])
    pixels = np.asarray(mask, dtype=np.float32) / 255.0
    return pixels[:height * detail, :width * detail].reshape(height, detail, width, detail).mean(axis=(1, 3))


@glyph("0O")
def closed_box(o):
    b = o.box
    return o.ring(0, 0, b.width, b.height, ALL_CORNERS)


@glyph("0")
def heavy_zero(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, ALL_CORNERS)
    return o.erase(b.stem, b.bar * 1.25, b.width - b.stem, b.height - b.bar)


@glyph("O0D")
def sharp_box(o):
    b = o.box
    return o.ring(0, 0, b.width, b.height)


@glyph("1")
def slab_one(o):
    b = o.box
    right = b.width / 2 + b.stem * 0.6
    left = right - b.stem
    flag = max(0.0, left - b.stem * 0.6)
    o.panel(flag, 0, right, b.bar, "nw")
    o.rect(left, 0, right, b.height)
    return o.rect(0, b.height - b.bar, b.width, b.height)


@glyph("1Il|")
def plain_bar(o):
    b = o.box
    return o.rect(0, 0, b.width, b.height)


@glyph("1")
def flag_one(o):
    b = o.box
    o.panel(0, 0, b.width, b.bar, "nw")
    return o.rect(b.width - b.stem, 0, b.width, b.height)


@glyph("I")
def serif_i(o):
    b = o.box
    middle = b.width / 2
    o.rect(0, 0, b.width, b.bar).rect(0, b.height - b.bar, b.width, b.height)
    return o.rect(middle - b.stem / 2, 0, middle + b.stem / 2, b.height)


@glyph("2Z")
def square_two(o):
    b = o.box
    o.panel(0, 0, b.width, b.bar, "ne")
    o.rect(b.width - b.stem, b.cut, b.width, b.middle + b.bar)
    o.panel(0, b.middle, b.width, b.middle + b.bar, "nw")
    o.rect(0, b.middle + b.cut, b.stem, b.height)
    return o.rect(0, b.height - b.bar, b.width, b.height)


@glyph("3")
def square_three(o):
    b = o.box
    o.panel(b.width - b.stem, 0, b.width, b.height, "ne se")
    o.panel(0, 0, b.width, b.bar, "ne")
    o.rect(b.width * 0.12, b.middle, b.width, b.middle + b.bar)
    return o.panel(0, b.height - b.bar, b.width, b.height, "se")


@glyph("4")
def open_four(o):
    b = o.box
    middle = b.height * 0.46
    o.rect(0, 0, b.stem, middle + b.bar / 2)
    o.rect(0, middle, b.width, middle + b.bar)
    return o.rect(b.width - b.stem, 0, b.width, b.height)


@glyph("4")
def crossed_four(o):
    b = o.box
    middle = b.height * 0.55
    column = b.width * 0.86 - b.stem
    o.rect(0, 0, b.stem, middle + b.bar)
    o.rect(0, middle, b.width, middle + b.bar)
    return o.rect(column, 0, column + b.stem, b.height)


@glyph("5S")
def square_five(o):
    b = o.box
    o.rect(0, 0, b.width, b.bar)
    o.rect(0, 0, b.stem, b.middle + b.bar)
    o.panel(0, b.middle, b.width, b.middle + b.bar, "ne")
    o.rect(b.width - b.stem, b.middle + b.cut, b.width, b.height - b.cut)
    return o.panel(0, b.height - b.bar, b.width, b.height, "se")


@glyph("Ss")
def sharp_s(o):
    b = o.box
    o.rect(0, 0, b.width, b.bar).rect(0, 0, b.stem, b.middle + b.bar)
    o.rect(0, b.middle, b.width, b.middle + b.bar)
    o.rect(b.width - b.stem, b.middle, b.width, b.height)
    return o.rect(0, b.height - b.bar, b.width, b.height)


@glyph("6b")
def open_six(o):
    b = o.box
    top = b.height * 0.40
    o.rect(0, 0, b.stem, b.height - b.cut)
    return o.ring(0, top, b.width, b.height, "ne se sw")


@glyph("6")
def closed_six(o):
    b = o.box
    o.panel(0, 0, b.width, b.bar, "nw").rect(0, b.cut, b.stem, b.height - b.cut)
    return o.ring(0, b.middle, b.width, b.height, "ne se sw")


@glyph("7")
def square_seven(o):
    b = o.box
    o.panel(0, 0, b.width, b.bar, "ne")
    return o.rect(b.width - b.stem, b.cut, b.width, b.height)


@glyph("7")
def hooked_seven(o):
    b = o.box
    square_seven(o)
    return o.rect(0, 0, b.stem, b.height * 0.42)


@glyph("8")
def inset_eight(o):
    b = o.box
    inset = min(b.stem, b.width * 0.08)
    o.ring(inset, 0, b.width - inset, b.middle + b.bar, "nw ne")
    return o.ring(0, b.middle, b.width, b.height, "se sw")


@glyph("8")
def stacked_eight(o):
    b = o.box
    o.ring(0, 0, b.width, b.middle + b.bar, "nw ne")
    return o.ring(0, b.middle, b.width, b.height, "se sw")


@glyph("9")
def square_nine(o):
    b = o.box
    bottom = b.height * 0.60
    o.ring(0, 0, b.width, bottom, "nw ne sw")
    o.rect(b.width - b.stem, b.cut, b.width, b.height - b.cut)
    return o.panel(b.width * 0.12, b.height - b.bar, b.width, b.height, "se")


@glyph("9q")
def open_nine(o):
    b = o.box
    o.ring(0, 0, b.width, b.height * 0.60, "nw ne sw")
    return o.rect(b.width - b.stem, b.cut, b.width, b.height)


@glyph("A")
def square_a(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "nw ne")
    o.erase(b.stem, b.bar, b.width - b.stem, b.middle)
    return o.erase(b.stem, b.middle + b.bar, b.width - b.stem, b.height)


@glyph("A")
def low_bar_a(o):
    b = o.box
    middle = b.height * 0.56
    o.panel(0, 0, b.width, b.height, "nw ne")
    o.erase(b.stem, b.bar, b.width - b.stem, middle)
    return o.erase(b.stem, middle + b.bar, b.width - b.stem, b.height)


@glyph("B")
def square_b(o):
    b = o.box
    o.ring(0, 0, b.width - b.cut, b.middle + b.bar, "ne")
    return o.ring(0, b.middle, b.width, b.height, "se ne")


@glyph("Cc")
def square_c(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "nw sw")
    return o.erase(b.stem, b.bar, b.width, b.height - b.bar)


@glyph("D")
def square_d(o):
    b = o.box
    return o.ring(0, 0, b.width, b.height, "ne se")


@glyph("E")
def square_e(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height).rect(0, 0, b.width, b.bar)
    o.rect(0, b.middle, b.width * 0.94, b.middle + b.bar)
    return o.rect(0, b.height - b.bar, b.width, b.height)


@glyph("F")
def square_f(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height).rect(0, 0, b.width, b.bar)
    return o.rect(0, b.middle, b.width * 0.9, b.middle + b.bar)


@glyph("G")
def square_g(o):
    b = o.box
    square_c(o)
    o.rect(b.width - b.stem, b.middle, b.width, b.height)
    return o.rect(b.width * 0.5, b.middle, b.width, b.middle + b.bar)


@glyph("H")
def square_h(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height).rect(b.width - b.stem, 0, b.width, b.height)
    return o.rect(0, b.middle, b.width, b.middle + b.bar)


@glyph("J")
def square_j(o):
    b = o.box
    o.panel(b.width - b.stem, 0, b.width, b.height, "se")
    o.panel(0, b.height - b.bar, b.width, b.height, "se sw")
    return o.rect(0, b.height * 0.6, b.stem, b.height - b.cut)


@glyph("K")
def cut_k(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height)
    o.rect(0, b.middle, b.width * 0.55, b.middle + b.bar)
    half = b.height / 2
    reach = min(b.stem * 1.25, b.width * 0.5)
    joint = min(b.stem * 0.8, b.width * 0.4)
    o.polygon((b.width - reach, 0), (b.width, 0), (joint + reach, half), (joint, half))
    return o.polygon((joint, half), (joint + reach, half), (b.width, b.height), (b.width - reach, b.height))


@glyph("K")
def square_k(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height)
    o.rect(0, b.middle, b.width - b.cut, b.middle + b.bar)
    o.rect(b.width - b.stem - b.cut, 0, b.width - b.cut, b.middle)
    return o.rect(b.width - b.stem, b.middle + b.bar * 0.5, b.width, b.height)


@glyph("J")
def capped_j(o):
    b = o.box
    middle = b.width * 0.6
    o.rect(b.width * 0.12, 0, b.width, b.bar).rect(middle - b.stem / 2, 0, middle + b.stem / 2, b.height - b.cut)
    o.panel(0, b.height - b.bar, middle + b.stem / 2, b.height, "se sw")
    return o.rect(0, b.height * 0.68, min(b.stem, middle - b.stem / 2), b.height - b.cut)


@glyph("L")
def square_l(o):
    b = o.box
    return o.rect(0, 0, b.stem, b.height).rect(0, b.height - b.bar, b.width, b.height)


@glyph("Mm")
def square_m(o):
    b = o.box
    middle = b.width / 2
    o.panel(0, 0, b.width, b.bar, "nw ne")
    o.rect(0, b.cut, b.stem, b.height).rect(b.width - b.stem, b.cut, b.width, b.height)
    return o.rect(middle - b.stem / 2, 0, middle + b.stem / 2, b.height * 0.7)


@glyph("M")
def full_square_m(o):
    b = o.box
    square_m(o)
    return o.rect(b.width / 2 - b.stem / 2, 0, b.width / 2 + b.stem / 2, b.height)


@glyph("M")
def pointed_m(o):
    b = o.box
    depth = b.height * 0.62
    o.rect(0, 0, b.stem, b.height).rect(b.width - b.stem, 0, b.width, b.height)
    o.polygon((0, 0), (b.stem, 0), (b.width / 2 + b.stem / 2, depth), (b.width / 2 - b.stem / 2, depth))
    return o.polygon((b.width - b.stem, 0), (b.width, 0), (b.width / 2 + b.stem / 2, depth),
                     (b.width / 2 - b.stem / 2, depth))


@glyph("N")
def diagonal_n(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height).rect(b.width - b.stem, 0, b.width, b.height)
    return o.polygon((0, 0), (b.stem, 0), (b.width, b.height), (b.width - b.stem, b.height))


@glyph("Nn")
def arched_n(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "ne")
    return o.erase(b.stem, b.bar, b.width - b.stem, b.height)


@glyph("P")
def square_p(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height)
    return o.ring(0, 0, b.width, b.height * 0.55 + b.bar / 2, "ne se")


@glyph("Q")
def square_q(o):
    b = o.box
    closed_box(o)
    x, y = b.width * 0.56, b.height * 0.56
    return o.polygon((x, y), (x + b.stem, y), (b.width - b.cut, b.height - b.cut / 2),
                     (b.width - b.stem - b.cut / 2, b.height))


@glyph("R")
def square_r(o):
    b = o.box
    bottom = b.height * 0.52 + b.bar / 2
    o.rect(0, 0, b.stem, b.height)
    o.ring(0, 0, b.width, bottom, "ne se")
    start = b.width * 0.42
    return o.polygon((start, bottom - b.bar), (start + b.stem, bottom - b.bar), (b.width, b.height),
                     (b.width - b.stem, b.height))


@glyph("T")
def square_t(o):
    b = o.box
    o.rect(0, 0, b.width, b.bar)
    return o.rect(b.width / 2 - b.stem / 2, 0, b.width / 2 + b.stem / 2, b.height)


@glyph("Uu")
def square_u(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "se sw")
    return o.erase(b.stem, 0, b.width - b.stem, b.height - b.bar)


@glyph("Vv")
def pointed_v(o):
    b = o.box
    foot = b.width / 2
    half = min(b.stem * 0.62, foot)
    o.polygon((0, 0), (b.stem, 0), (foot + half, b.height), (foot - half, b.height))
    return o.polygon((b.width - b.stem, 0), (b.width, 0), (foot + half, b.height), (foot - half, b.height))


@glyph("Ww")
def square_w(o):
    b = o.box
    middle = b.width / 2
    o.panel(0, b.height - b.bar, b.width, b.height, "se sw")
    o.rect(0, 0, b.stem, b.height - b.cut).rect(b.width - b.stem, 0, b.width, b.height - b.cut)
    return o.rect(middle - b.stem / 2, b.height * 0.3, middle + b.stem / 2, b.height)


@glyph("Xx")
def crossed_x(o):
    b = o.box
    reach = min(b.stem * 1.15, b.width * 0.48)
    o.polygon((0, 0), (reach, 0), (b.width, b.height), (b.width - reach, b.height))
    return o.polygon((b.width - reach, 0), (b.width, 0), (reach, b.height), (0, b.height))


@glyph("Y")
def square_y(o):
    b = o.box
    middle = b.width / 2
    o.rect(0, 0, b.stem, b.middle + b.bar).rect(b.width - b.stem, 0, b.width, b.middle + b.bar)
    o.panel(0, b.middle, b.width, b.middle + b.bar, "se sw")
    return o.rect(middle - b.stem / 2, b.middle, middle + b.stem / 2, b.height)


@glyph("Y")
def forked_y(o):
    b = o.box
    middle, half = b.width / 2, b.stem / 2
    fork = b.height * 0.5
    o.polygon((0, 0), (b.stem, 0), (middle + half, fork), (middle - half, fork))
    o.polygon((b.width - b.stem, 0), (b.width, 0), (middle + half, fork), (middle - half, fork))
    return o.rect(middle - half, fork - b.bar * 0.3, middle + half, b.height)


@glyph("Zz")
def diagonal_z(o):
    b = o.box
    reach = min(b.stem * 1.2, b.width * 0.6)
    o.rect(0, 0, b.width, b.bar).rect(0, b.height - b.bar, b.width, b.height)
    return o.polygon((b.width - reach, b.bar * 0.8), (b.width, b.bar * 0.8), (reach, b.height - b.bar * 0.8),
                     (0, b.height - b.bar * 0.8))


@glyph("a")
def lower_a(o):
    b = o.box
    o.panel(0, 0, b.width, b.bar, "ne").rect(b.width - b.stem, b.cut, b.width, b.height)
    return o.ring(0, b.middle, b.width, b.height, "nw sw")


@glyph("d")
def lower_d(o):
    b = o.box
    o.rect(b.width - b.stem, 0, b.width, b.height)
    return o.ring(0, b.height * 0.3, b.width, b.height, "nw sw")


@glyph("e")
def lower_e(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "nw ne sw")
    o.erase(b.stem, b.bar, b.width - b.stem, b.middle)
    return o.erase(b.stem, b.middle + b.bar, b.width, b.height - b.bar)


@glyph("f")
def lower_f(o):
    b = o.box
    left = min(b.width * 0.22, b.width - b.stem)
    o.panel(left, 0, b.width, b.bar, "nw").rect(left, b.cut, left + b.stem, b.height)
    return o.rect(0, b.height * 0.3, b.width, b.height * 0.3 + b.bar)


@glyph("g")
def lower_g(o):
    b = o.box
    o.ring(0, 0, b.width, b.height * 0.72, "nw sw")
    o.rect(b.width - b.stem, 0, b.width, b.height - b.cut)
    return o.panel(b.width * 0.1, b.height - b.bar, b.width, b.height, "se")


@glyph("h")
def lower_h(o):
    b = o.box
    top = b.height * 0.3
    o.rect(0, 0, b.stem, b.height).panel(0, top, b.width, top + b.bar, "ne")
    return o.rect(b.width - b.stem, top + b.cut, b.width, b.height)


@glyph("!")
def exclamation(o):
    b = o.box
    dot = min(max(b.bar, b.stem * 0.7), b.height * 0.22)
    return o.rect(0, 0, b.width, b.height - dot * 1.7).rect(0, b.height - dot, b.width, b.height)


@glyph("ij")
def dotted_stem(o):
    b = o.box
    if b.width > b.stem * 1.6:
        return slab_i(o)
    dot = min(b.bar, b.height * 0.22)
    return o.rect(0, 0, b.width, dot).rect(0, dot * 1.9, b.width, b.height)


@glyph("i")
def slab_i(o):
    b = o.box
    left, dot = (b.width - b.stem) / 2, min(b.bar, b.height * 0.2)
    top = dot * 1.9
    o.rect(left, 0, left + b.stem, dot).rect(0, top, left + b.stem, top + b.bar)
    return o.rect(left, top, left + b.stem, b.height).rect(0, b.height - b.bar, b.width, b.height)


@glyph("j")
def hooked_j(o):
    b = o.box
    left, dot = b.width - b.stem, min(b.bar, b.height * 0.2)
    top = dot * 1.9
    o.rect(left, 0, b.width, dot).rect(max(0, left - b.stem * 0.6), top, b.width, top + b.bar)
    o.rect(left, top, b.width, b.height - b.cut)
    return o.panel(0, b.height - b.bar, b.width, b.height, "se")


@glyph("l")
def flagged_l(o):
    b = o.box
    left = (b.width - b.stem) / 2
    return o.rect(0, 0, left + b.stem, b.bar).rect(left, 0, left + b.stem, b.height)


@glyph("l")
def slab_l(o):
    b = o.box
    return flagged_l(o).rect(0, b.height - b.bar, b.width, b.height)


@glyph("k")
def lower_k(o):
    b = o.box
    top = b.height * 0.3
    middle = (top + b.height - b.bar) / 2
    reach, joint = min(b.stem * 1.25, b.width * 0.5), b.stem * 0.8
    o.rect(0, 0, b.stem, b.height).rect(0, middle, b.width * 0.55, middle + b.bar)
    half = middle + b.bar / 2
    o.polygon((b.width - reach, top), (b.width, top), (joint + reach, half), (joint, half))
    return o.polygon((joint, half), (joint + reach, half), (b.width, b.height), (b.width - reach, b.height))


@glyph("p")
def lower_p(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height)
    return o.ring(0, 0, b.width, b.height * 0.74, "ne se")


@glyph("r")
def lower_r(o):
    b = o.box
    return o.rect(0, 0, b.stem, b.height).panel(0, 0, b.width, b.bar, "nw")


@glyph("t")
def lower_t(o):
    b = o.box
    left = min(b.width * 0.22, b.width - b.stem)
    o.panel(left, 0, left + b.stem, b.height, "sw").rect(0, b.height * 0.25, b.width, b.height * 0.25 + b.bar)
    return o.panel(left, b.height - b.bar, b.width, b.height, "sw")


@glyph("y")
def lower_y(o):
    b = o.box
    o.rect(0, 0, b.stem, b.height * 0.7).rect(b.width - b.stem, 0, b.width, b.height - b.cut)
    o.panel(0, b.height * 0.7 - b.bar, b.width, b.height * 0.7, "sw")
    return o.panel(b.width * 0.1, b.height - b.bar, b.width, b.height, "se")


@glyph(".-_'`")
def solid_mark(o):
    b = o.box
    return o.rect(0, 0, b.width, b.height)


@glyph("'")
def slanted_mark(o):
    b = o.box
    return o.polygon((b.width * 0.3, 0), (b.width, 0), (b.width * 0.6, b.height), (0, b.height))


@glyph(",")
def comma(o):
    b = o.box
    head = min(b.height * 0.62, b.width)
    left = min(b.width * 0.3, b.width - b.stem) if b.width > b.stem else 0
    o.rect(0, 0, b.width, head)
    return o.polygon((left, head), (b.width, head), (b.width * 0.55, b.height), (left * 0.5, b.height))


@glyph(":")
def colon(o):
    b = o.box
    dot = min(b.height * 0.42, max(b.bar, b.width))
    return o.rect(0, 0, b.width, dot).rect(0, b.height - dot, b.width, b.height)


@glyph(";")
def semicolon(o):
    b = o.box
    dot = b.height * 0.3
    o.rect(0, 0, b.width, dot)
    return o.polygon((b.width * 0.2, b.height * 0.55), (b.width, b.height * 0.55), (b.width * 0.6, b.height),
                     (0, b.height))


@glyph("/")
def slash(o):
    b = o.box
    reach = min(b.stem, b.width * 0.7)
    return o.polygon((b.width - reach, 0), (b.width, 0), (reach, b.height), (0, b.height))


@glyph("+")
def plus(o):
    b = o.box
    half = min(b.stem, b.bar * 1.5) / 2
    o.rect(0, b.middle, b.width, b.middle + b.bar)
    return o.rect(b.width / 2 - half, 0, b.width / 2 + half, b.height)


@glyph("=")
def equals(o):
    b = o.box
    bar = min(b.bar, b.height * 0.4)
    return o.rect(0, 0, b.width, bar).rect(0, b.height - bar, b.width, b.height)


@glyph("\"")
def quotes(o):
    b = o.box
    tick = min(b.stem, b.width * 0.38)
    return o.rect(0, 0, tick, b.height).rect(b.width - tick, 0, b.width, b.height)


@glyph("?")
def question(o):
    b = o.box
    middle, dot = b.width / 2, min(max(b.bar, b.stem * 0.7), b.height * 0.2)
    turn = b.height * 0.42
    o.panel(0, 0, b.width, b.bar, "nw ne").rect(b.width - b.stem, b.cut, b.width, turn + b.bar)
    o.rect(0, b.cut, b.stem, b.height * 0.28)
    o.rect(middle - b.stem / 2, turn, b.width, turn + b.bar)
    o.rect(middle - b.stem / 2, turn, middle + b.stem / 2, b.height - dot * 1.7)
    return o.rect(middle - b.stem / 2, b.height - dot, middle + b.stem / 2, b.height)


@glyph("(")
def left_parenthesis(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "nw sw")
    return o.erase(min(b.stem, b.width * 0.7), b.bar, b.width, b.height - b.bar)


@glyph(")")
def right_parenthesis(o):
    b = o.box
    o.panel(0, 0, b.width, b.height, "ne se")
    return o.erase(0, b.bar, b.width - min(b.stem, b.width * 0.7), b.height - b.bar)


@glyph("%")
def percent(o):
    b = o.box
    dot_x, dot_y = b.width * 0.34, b.height * 0.34
    o.rect(0, 0, dot_x, dot_y).rect(b.width - dot_x, b.height - dot_y, b.width, b.height)
    reach = min(b.stem, b.width * 0.3)
    return o.polygon((b.width - reach, 0), (b.width, 0), (reach, b.height), (0, b.height))


@glyph("#")
def number_sign(o):
    b = o.box
    stem, bar = min(b.stem, b.width * 0.22), min(b.bar, b.height * 0.2)
    for center in (0.32, 0.68):
        o.rect(b.width * center - stem / 2, 0, b.width * center + stem / 2, b.height)
        o.rect(0, b.height * center - bar / 2, b.width, b.height * center + bar / 2)
    return o


@glyph("*")
def asterisk(o):
    b = o.box
    stem, bar = min(b.stem, b.width * 0.3), min(b.bar, b.height * 0.3)
    o.rect(b.width / 2 - stem / 2, 0, b.width / 2 + stem / 2, b.height)
    o.rect(0, b.height / 2 - bar / 2, b.width, b.height / 2 + bar / 2)
    o.polygon((0, 0), (stem, 0), (b.width, b.height), (b.width - stem, b.height))
    return o.polygon((b.width - stem, 0), (b.width, 0), (stem, b.height), (0, b.height))


@glyph("&")
def ampersand(o):
    b = o.box
    inset = b.width * 0.15
    o.ring(0, b.middle, b.width - inset, b.height, "nw sw")
    o.ring(inset, 0, b.width - inset, b.middle + b.bar, "nw ne")
    o.erase(b.width - inset - b.stem, b.middle + b.bar, b.width - inset, b.height * 0.68)
    return o.polygon((b.width * 0.45, b.middle), (b.width * 0.45 + b.stem, b.middle), (b.width, b.height),
                     (b.width - b.stem, b.height))
