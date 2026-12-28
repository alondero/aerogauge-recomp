"""Reset a line of lettering found in a picture, letter by letter, in the HD typeface."""
from dataclasses import dataclass, field

import numpy as np
from PIL import Image, ImageDraw

from . import lettering, typeface
from .faces import FACES, fit_strokes, variants

SLANTS = (0.0, 0.2, 0.35, 0.5, 0.7, 0.9)
SLANT_COST = 0.15
FINE = 3
SPACE = 0.42
WIDTHS = {"I": 0.34, "i": 0.32, "l": 0.32, "j": 0.38, "!": 0.36, ".": 0.32, ",": 0.32, ":": 0.32, ";": 0.32, "'": 0.28,
          "-": 0.45, "1": 0.55, "f": 0.42, "t": 0.44, "r": 0.48, "J": 0.62, "L": 0.66, "E": 0.7, "F": 0.66, "T": 0.72,
          "M": 1.0, "W": 1.14, "m": 0.98, "w": 0.86, "s": 0.58, "c": 0.6, "k": 0.6, "S": 0.74, "/": 0.4, "(": 0.4,
          ")": 0.4}
LOW, DEEP = frozenset("acemnorsuvwxz"), frozenset("gpqy")


@dataclass
class Glyph:
    """One letter's ink box after undoing the line's slant."""
    character: str
    left: float
    top: float
    right: float
    bottom: float
    variant: int = 0


@dataclass
class Line:
    glyphs: list
    slant: float
    floor: float
    stem: float = 1.0
    bar: float = 1.0
    face: str = "round"
    height: float = 0.0
    likeness: float = 0.0
    color: np.ndarray = field(default_factory=lambda: np.zeros((3, 4)))


def natural_width(character):
    return WIDTHS.get(character, 0.66 if character.islower() else 0.8)


def straighten(cover, slant):
    """Shear the cover upright about its bottom row, returning it and the columns added at the left."""
    if not slant:
        return cover, 0
    height, width = cover.shape
    room = int(np.ceil(slant * height)) + 1
    upright = np.zeros((height, width + room), dtype=np.float32)
    columns = np.arange(width + room) - room
    for row in range(height):
        shifted = columns + slant * (height - row - 0.5)
        upright[row] = np.interp(shifted, np.arange(width), cover[row], left=0, right=0)
    return upright, room


def divide(profile, text):
    """Place one boundary before every character so cuts avoid ink and widths stay in proportion."""
    solid = np.flatnonzero(profile >= 0.15)
    if not len(solid):
        return None
    start, end = int(solid[0]), int(solid[-1]) + 1
    span = end - start
    ink = profile[start:end]
    if span < len(text):
        return None
    wanted = np.array([SPACE if character == " " else natural_width(character) for character in text])
    wanted = wanted / wanted.sum() * span
    total = np.concatenate([[0], np.cumsum(ink)])
    crossing = np.zeros(span + 1)
    crossing[1:-1] = np.minimum(ink[:-1], ink[1:])
    places = np.arange(span + 1)
    widths = places[None, :] - places[:, None]
    cost = np.full(span + 1, np.inf)
    cost[0] = 0
    choices = []
    for character, want in zip(text, wanted):
        step = 0.7 * ((widths - want) / (0.3 * want + 0.7)) ** 2
        if character == " ":
            step = 0.25 * step + 2.0 * (total[None, :] - total[:, None])
        else:
            step = step + 1.5 * np.maximum(0, 0.5 - (total[None, :] - total[:, None]))
        step = np.where(widths >= 1, step, np.inf)
        reached = cost[:, None] + step
        best = reached.argmin(axis=0)
        choices.append(best)
        cost = reached[best, places] + crossing
    points = [span]
    for best in reversed(choices):
        points.append(int(best[points[-1]]))
    return float(cost[span]), [start + point for point in reversed(points)]


def measure(profile, threshold=0.25):
    """Bound the ink in a profile to a fraction of a texel, dropping a neighbour's sliver at either end."""
    marked = np.concatenate([[False], profile >= threshold * profile.max(), [False]])
    edges = np.flatnonzero(np.diff(marked.astype(np.int8)))
    runs = list(zip(edges[::2], edges[1::2]))
    while len(runs) > 1 and profile[slice(*runs[0])].sum() < 0.12 * profile.sum() and runs[0][0] == 0:
        runs.pop(0)
    while len(runs) > 1 and profile[slice(*runs[-1])].sum() < 0.12 * profile.sum() and runs[-1][1] == len(profile):
        runs.pop()
    first, last = runs[0][0], runs[-1][1]
    level = max(np.median(profile[first:last]), 0.01)
    return first + 1 - min(1.0, profile[first] / level), last - 1 + min(1.0, profile[last - 1] / level)


def slant_options(cover, text, slants=SLANTS):
    """Return the most promising ways to slant and cut a line, best first."""
    height = cover.shape[0]
    options = []
    for slant in slants:
        upright, room = straighten(cover, slant)
        found = divide(upright.mean(axis=0) * 2.5, text)
        if found:
            options.append((found[0] + SLANT_COST * bool(slant), slant, found[1], upright, room))
    if not options:
        raise ValueError(f"no lettering found for {text!r}")
    options.sort(key=lambda option: option[0])
    chosen = options[:2]
    if len(chosen) == 2 and bool(chosen[0][1]) == bool(chosen[1][1]):
        chosen += [option for option in options[2:] if bool(option[1]) != bool(chosen[0][1])][:1]
    return [option[1:] for option in chosen]


def place(option, text, floor):
    """Measure the ink box of every character in one slanted and cut line."""
    slant, points, upright, room = option
    glyphs, missing = [], []
    for character, left, right in zip(text, points, points[1:]):
        if character == " ":
            continue
        part = upright[:, left:right]
        if part.max() < 0.2:
            missing.append(Glyph(character, left - room + 0.1, 0, right - room - 0.1, 0))
            glyphs.append(missing[-1])
            continue
        x0, x1 = measure(part.max(axis=0))
        y0, y1 = measure(part.max(axis=1))
        glyphs.append(Glyph(character, left - room + x0, y0, left - room + max(x1, x0 + 0.6), y1))
    found = [glyph for glyph in glyphs if glyph not in missing]
    if not found:
        raise ValueError(f"no lettering found for {text!r}")
    for glyph in missing:
        glyph.bottom = float(np.median([other.bottom for other in found]))
        glyph.top = glyph.bottom - 1 if glyph.character in ".," else float(np.median([other.top for other in found]))
    align(glyphs)
    small_caps = text.upper() == text
    height = float(np.median([glyph.bottom - glyph.top for glyph in found])) if small_caps else 0.0
    return Line(glyphs, slant, floor, height=height)


def align(glyphs):
    """Give letters of the same kind a common top and bottom when their ink nearly agrees."""
    groups = {}
    for glyph in glyphs:
        character = glyph.character
        kind = ("mark" if not character.isalnum() else "low" if character in LOW else "deep" if character in DEEP
                else "tall")
        groups.setdefault(kind, []).append(glyph)
    for kind, members in groups.items():
        if kind == "mark":
            continue
        for edge in ("top", "bottom"):
            values = np.array([getattr(glyph, edge) for glyph in members])
            shared = float(np.median(values))
            for glyph, value in zip(members, values):
                same = kind in ("low", "deep") and len(members) > 2
                if same or abs(value - shared) <= max(1.1, 0.12 * (glyph.bottom - glyph.top)):
                    setattr(glyph, edge, shared)
    if len(groups.get("low", ())) > 1:
        for glyph in groups.get("deep", ()):
            glyph.top = groups["low"][0].top


def glyph_outline(glyph, stem, bar, face, usual=None):
    width, height = glyph.right - glyph.left, glyph.bottom - glyph.top
    character = glyph.character
    if usual and height > 1.25 * usual and character.isupper():
        stem, bar = stem * (height / usual) ** 0.8, bar * (height / usual) ** 0.8
    drawings = variants(character, face)
    box = typeface.Box(width, height, *fit_strokes(character, width, height, stem, bar))
    return drawings[glyph.variant % len(drawings)](typeface.Outline(box)), len(drawings)


def paint(line, size, scale, glyphs=None, stem=None, bar=None, face=None):
    """Return the line's face as a mask over a width by height picture."""
    width, height = size
    mask = np.zeros((height * scale, width * scale), dtype=np.uint8)
    stem, bar, face = stem or line.stem, bar or line.bar, face or line.face
    for glyph in line.glyphs if glyphs is None else glyphs:
        outline, _ = glyph_outline(glyph, stem, bar, face, line.height)
        origin = glyph.left + line.slant * (line.floor - glyph.bottom), glyph.top
        drawn = typeface.render_layers(outline, scale, slant=line.slant, rounding=lettering.ROUNDING * bar,
                                       origin=origin, size=(width, height))
        mask = np.maximum(mask, np.asarray(drawn))
    return mask


def footprint(line, shape, top, scale, margin=1.2):
    """Mark the area each letter and its blur may cover, so nearby frames keep their ink."""
    area = Image.new("L", (shape[1], shape[0]))
    pen = ImageDraw.Draw(area)
    for glyph in line.glyphs:
        high, low = glyph.top - margin, glyph.bottom + margin
        lean = [line.slant * (line.floor - y) for y in (high, low)]
        corners = [(glyph.left - margin + lean[0], high), (glyph.right + margin + lean[0], high),
                   (glyph.right + margin + lean[1], low), (glyph.left - margin + lean[1], low)]
        pen.polygon([(x * scale, (y + top) * scale) for x, y in corners], fill=1)
    return np.asarray(area) > 0


def overlap(line, cover, glyphs, stem, bar, face):
    height, width = cover.shape
    drawn = lettering.shrink(paint(line, (width, height), FINE, glyphs, stem, bar, face), FINE) / 255
    left = max(0, int(min(glyph.left for glyph in glyphs)) - 1)
    right = int(max(glyph.right for glyph in glyphs) + line.slant * height) + 2
    source, drawn = cover[:, left:right], drawn[:, left:right]
    return drawn.sum() / max(source.sum(), 1e-6), np.minimum(source, drawn).sum() / np.maximum(source, drawn).sum()


def weigh(line, cover, weight=None):
    """Choose the face and bar weight by overlap, matching the source's total ink through the stem."""
    count = len(line.glyphs)
    first = max(0, count // 2 - 3)
    sample = line.glyphs[first:first + 6]
    height = float(np.median([glyph.bottom - glyph.top for glyph in line.glyphs]))
    cut = np.zeros_like(cover)
    left = max(0, int(sample[0].left) - 1)
    right = int(sample[-1].right + line.slant * cover.shape[0]) + 2
    cut[:, left:right] = cover[:, left:right]
    best = None
    for face in FACES if weight is None else ("round",):
        for ratio in (0.75, 1.0) if weight is None else (0.88,):
            low, high = (0.5, max(1.0, height * 0.5)) if weight is None else (weight, weight)
            for _ in range(5 if weight is None else 0):
                stem = (low + high) / 2
                share, _ = overlap(line, cut, sample, stem, stem * ratio, face)
                low, high = (stem, high) if share < 1 else (low, stem)
            stem = (low + high) / 2
            _, score = overlap(line, cut, sample, stem, stem * ratio, face)
            if best is None or score > best[0]:
                best = score, stem, stem * ratio, face
    line.likeness, line.stem, line.bar, line.face = best
    for glyph in line.glyphs:
        _, drawings = glyph_outline(glyph, line.stem, line.bar, line.face)
        if drawings > 1:
            scores = []
            for variant in range(drawings):
                glyph.variant = variant
                scores.append(overlap(line, cover, [glyph], line.stem, line.bar, line.face)[1])
            glyph.variant = int(np.argmax(scores))


def even_out(line):
    """Give I, i, l, and ! the line's stem when blur made the source look heavier."""
    for glyph in line.glyphs:
        width = glyph.right - glyph.left
        wanted = min(width, line.stem * 1.05)
        serifs = width >= max(0.42 * (glyph.bottom - glyph.top), 2.5 * line.stem)
        if glyph.character in "il!" or glyph.character == "I" and not serifs:
            middle = (glyph.left + glyph.right) / 2
            glyph.left, glyph.right = middle - wanted / 2, middle + wanted / 2
        elif glyph.character == "'":
            glyph.bottom = min(glyph.bottom, glyph.top + 0.36 * (line.height or line.floor))
        elif glyph.character == ".":
            size = max(1.2, line.bar * 1.1)
            glyph.top, glyph.left = max(glyph.top, glyph.bottom - size), max(glyph.left, glyph.right - size)
        elif glyph.character == "-":
            middle = np.median([other.top + other.bottom for other in line.glyphs if other is not glyph]) / 2
            glyph.top, glyph.bottom = middle - line.bar * 0.55, middle + line.bar * 0.55


def shade(line, cover, pixels):
    """Fit the letters' colors as one flat gradient across the line."""
    height, width = cover.shape
    solid = cover >= 0.85 * cover.max()
    rows, columns = np.nonzero(solid)
    values = pixels[solid].astype(np.float32)
    middle = np.median(values, axis=0)
    line.color = np.stack([middle, np.zeros(4), np.zeros(4)])
    if len(values) < 24:
        return
    design = np.stack([np.ones(len(rows)), (columns + 0.5) / width - 0.5, (rows + 0.5) / height - 0.5], axis=1)
    fitted = np.linalg.lstsq(design, values, rcond=None)[0]
    spread = [np.abs(values - guess).mean() for guess in (middle, design @ fitted)]
    if np.abs(fitted[1:, :3]).max() >= 25 and spread[1] < 0.6 * spread[0]:
        line.color = fitted


def gradient(line, size, scale):
    """Return the line's color at every pixel of its enlarged box."""
    width, height = size
    across = ((np.arange(width * scale) + 0.5) / (width * scale) - 0.5)[None, :, None]
    down = ((np.arange(height * scale) + 0.5) / (height * scale) - 0.5)[:, None, None]
    return np.clip(line.color[0] + across * line.color[1] + down * line.color[2], 0, 255).astype(np.float32)


def set_line(cover, pixels, text, slants=SLANTS, weight=None):
    """Set the text over its original, trying more than one slant when the spacing alone cannot tell."""
    lines = []
    for option in slant_options(cover, text, slants):
        line = place(option, text, cover.shape[0])
        weigh(line, cover, weight)
        lines.append(line)
    line = max(lines, key=lambda candidate: candidate.likeness)
    shade(line, cover, pixels)
    return line


def share_weight(lines):
    """Use one face and weight for the lines of a block, then even out its thin letters."""
    if len(lines) > 1:
        faces = [line.face for line in lines]
        face = max(set(faces), key=faces.count)
        stem, bar = np.mean([line.stem for line in lines]), np.mean([line.bar for line in lines])
        for line in lines:
            line.face, line.stem, line.bar = face, float(stem), float(bar)
    for line in lines:
        even_out(line)
