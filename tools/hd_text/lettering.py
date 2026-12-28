"""Fit the HD typeface to source glyphs and render them in the source's own colors."""
from dataclasses import dataclass, field

import numpy as np
from PIL import Image, ImageFilter

from . import typeface
from .faces import FACES, fit_strokes, variants

LEAST_LIKENESS = {True: 0.0, False: 0.45}
CLOSE_LIKENESS = 0.55
SUPERSAMPLE = 4
ROUNDING = 0.1
SHEARS = (0.0, 0.15, 0.3, 0.45)


@dataclass
class Letter:
    """One source character: its RGBA texels and where they sit in the texture being replaced."""
    character: str
    pixels: np.ndarray
    left: int = 0
    top: int = 0
    fill: np.ndarray = None
    ink: tuple = None
    variant: int = None
    likeness: float = 0.0
    spans: dict = field(default_factory=dict)


@dataclass
class Style:
    stem: float = 1.0
    bar: float = 1.0
    shear: float = 0.0
    face: str = "square"
    color: np.ndarray = field(default_factory=lambda: np.zeros((2, 4)))
    outline_color: np.ndarray = None
    outline_reach: tuple = (0.0, 0.0, 0.0, 0.0)
    opaque: bool = False


def fill_coverage(pixels):
    """Separate a glyph's bright face from its dark outline and its background."""
    values = pixels.astype(np.float32) / 255
    light, alpha = values[..., :3].max(axis=2), values[..., 3]
    visible = light * (alpha > 0.1)
    if alpha.max() < 0.1:
        return np.zeros_like(alpha)
    if visible.max() < 0.15:
        return alpha / alpha.max()
    return np.minimum(light / visible.max(), alpha / alpha.max())


def ink_box(coverage):
    """Bound the ink to a fraction of a texel, reading a faint edge texel as partial coverage."""
    def span(profile):
        solid = np.flatnonzero(profile >= 0.2)
        if not len(solid):
            return None
        first, last = solid[0], solid[-1]
        inner = max(np.median(profile[solid]), 0.01)
        return (first + 1 - min(1.0, profile[first] / inner), last + min(1.0, profile[last] / inner))
    columns, rows = span(coverage.max(axis=0)), span(coverage.max(axis=1))
    if columns is None or rows is None:
        return None
    return columns[0], rows[0], columns[1], rows[1]


def is_blank(pixels):
    return ink_box(fill_coverage(pixels)) is None


def upright_span(letter, shear):
    """Measure the glyph's horizontal ink after undoing a slant about its baseline."""
    if not shear:
        return letter.ink[0], letter.ink[2]
    if shear not in letter.spans:
        detail = 8
        _, top, _, bottom = letter.ink
        rows, columns = letter.fill.shape
        room = int(np.ceil(shear * rows)) + 1
        upright = np.zeros((rows, columns + room), dtype=np.float32)
        wide = np.zeros((columns + room) * detail, dtype=np.float32)
        for row in range(int(top), min(rows, int(np.ceil(bottom)))):
            shift = round(shear * max(bottom - row - 0.5, 0) * detail)
            wide[:] = 0
            wide[room * detail - shift:room * detail - shift + columns * detail] = np.repeat(letter.fill[row], detail)
            upright[row] = wide.reshape(-1, detail).mean(axis=1)
        left, _, right, _ = ink_box(upright) or letter.ink
        letter.spans[shear] = left - room, right - room
    return letter.spans[shear]


def outline_for(letter, stem, bar, shear, face, variant):
    left, right = upright_span(letter, shear)
    top, bottom = letter.ink[1], letter.ink[3]
    width, height = max(right - left, 0.5), max(bottom - top, 0.5)
    box = typeface.Box(width, height, *fit_strokes(letter.character, width, height, stem, bar))
    return variants(letter.character, face)[variant](typeface.Outline(box)), (left, top), shear


def likeness(letter, stem, bar, shear, face, variant, detail=4):
    outline, origin, slant = outline_for(letter, stem, bar, shear, face, variant)
    height, width = letter.fill.shape
    drawn = typeface.coverage(outline, (width, height), origin, slant, detail)
    return float(np.minimum(drawn, letter.fill).sum() / max(np.maximum(drawn, letter.fill).sum(), 1e-6))


def best_variant(letter, stem, bar, shear, face, detail=4):
    scores = [likeness(letter, stem, bar, shear, face, index, detail)
              for index in range(len(variants(letter.character, face)))]
    index = int(np.argmax(scores))
    return scores[index], index


def fit_weights(letters, face):
    """Return the overlap with the source font and the stem, bar, and shear that give the most of it."""
    designed = [letter for letter in letters if variants(letter.character, face)]
    body = [letter for letter in designed if letter.character.isalnum()] or designed
    if not body:
        return 0.0, 1.0, 1.0, 0.0
    sample = body[::max(1, len(body) // 16)][:20]
    height = float(np.median([letter.ink[3] - letter.ink[1] for letter in sample]))
    thinnest, thickest = max(0.6, height * 0.07), max(1.0, height * 0.34)

    def score(stem, bar, shear):
        return sum(best_variant(letter, stem, bar, shear, face)[0] for letter in sample)

    weights = np.linspace(thinnest, thickest, 6)
    best = max((score(weight, weight * 0.9, shear) - 0.02 * bool(shear) * len(sample), weight, weight * 0.9, shear)
               for shear in SHEARS for weight in weights)[1:]
    step = (thickest - thinnest) / 10
    while step > 0.06:
        stem, bar, shear = best
        nearby = [(max(0.5, stem + dx * step), max(0.5, bar + dy * step), max(0.0, shear + ds * step * 0.1))
                  for dx, dy, ds in ((0, 0, 0), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1))
                  if shear or not ds]
        best = max(nearby, key=lambda candidate: score(*candidate))
        if best == (stem, bar, shear):
            step /= 2
    return score(*best), *best


def fit_color(letters):
    """Fit one vertical color ramp to the glyph faces, which drops per-texel dither and scanlines."""
    samples, heights, weights = [], [], []
    for letter in letters:
        solid = letter.fill >= 0.75 * letter.fill.max()
        rows = np.nonzero(solid)[0]
        top, bottom = letter.ink[1], letter.ink[3]
        samples.append(letter.pixels[solid].astype(np.float32))
        heights.append(np.clip((rows + 0.5 - top) / max(bottom - top, 1), 0, 1))
        weights.append(letter.fill[solid])
    values, position, weight = np.concatenate(samples), np.concatenate(heights), np.concatenate(weights)
    if np.ptp(position) < 0.5:
        return np.repeat(np.average(values, axis=0, weights=weight)[None], 2, axis=0)
    design = np.stack([1 - position, position], axis=1) * np.sqrt(weight)[:, None]
    ramp = np.linalg.lstsq(design, values * np.sqrt(weight)[:, None], rcond=None)[0]
    return np.clip(ramp, 0, 255)


def fit_outline(letters):
    """Measure how far the dark surround reaches past the face on each side."""
    reaches, colors = [], []
    for letter in letters:
        alpha = letter.pixels[..., 3].astype(np.float32) / 255
        dark = (alpha > 0.15) & (letter.fill < 0.3)
        if dark.sum() < 0.15 * (letter.fill > 0.5).sum():
            reaches.append((0.0,) * 4)
            continue
        left, top, right, bottom = ink_box(np.where(dark, alpha / alpha[dark].max(), letter.fill))
        ink = letter.ink
        reaches.append((ink[0] - left, ink[1] - top, right - ink[2], bottom - ink[3]))
        colors.append(np.median(letter.pixels[dark], axis=0))
    reach = tuple(max(0.0, float(value)) for value in np.median(np.array(reaches), axis=0))
    if not colors or max(reach) < 0.3:
        return None, (0.0,) * 4
    return np.median(np.array(colors), axis=0), reach


def fit(letters):
    """Fill in every letter's fit and return the style shared by the font."""
    for letter in letters:
        letter.fill = fill_coverage(letter.pixels)
        letter.ink = ink_box(letter.fill)
    letters = [letter for letter in letters if letter.ink]
    if not letters:
        raise ValueError("no ink to fit")
    (_, stem, bar, shear), face = max((fit_weights(letters, face), face) for face in FACES)
    for letter in letters:
        if variants(letter.character, face):
            letter.likeness, letter.variant = best_variant(letter, stem, bar, shear, face, 8)
    outline_color, reach = fit_outline(letters)
    opaque = outline_color is not None and all(letter.pixels[..., 3].min() == 255 for letter in letters)
    return Style(float(stem), float(bar), float(shear), face, fit_color(letters), outline_color, reach, opaque)


def is_drawn(letter):
    """Trust a letter or digit's identity over a poor match; a symbol slot may hold any picture."""
    return letter.variant is not None and letter.likeness >= LEAST_LIKENESS[letter.character.isalnum()]


def describe(letters):
    smoothed = "".join(letter.character for letter in letters if not is_drawn(letter))
    loose = "".join(letter.character for letter in letters if is_drawn(letter) and letter.likeness < CLOSE_LIKENESS)
    text = f"likeness {np.mean([letter.likeness for letter in letters]):.2f}"
    text += f", check by eye: {loose}" if loose else ""
    return text + (f", smoothed from the original: {smoothed}" if smoothed else "")


def trace(coverage, scale):
    """Smooth a source glyph the typeface does not cover into a clean high-resolution edge."""
    height, width = coverage.shape
    padded = np.pad(coverage, 1)
    image = Image.fromarray(np.round(padded * 255).astype(np.uint8))
    image = image.resize(((width + 2) * scale, (height + 2) * scale), Image.Resampling.BICUBIC)
    image = image.filter(ImageFilter.GaussianBlur(scale * 0.35))
    pixels = np.asarray(image)[scale:-scale, scale:-scale]
    return np.where(pixels >= 118, 255, 0).astype(np.uint8)


def letter_mask(letter, style, scale):
    if not is_drawn(letter):
        return trace(letter.fill, scale)
    outline, origin, slant = outline_for(letter, style.stem, style.bar, style.shear, style.face, letter.variant)
    height, width = letter.fill.shape
    return np.asarray(typeface.render_layers(outline, scale, slant=slant, rounding=ROUNDING * style.bar,
                                             origin=origin, size=(width, height)))


def spread(mask, reach, scale):
    """Grow a mask by a separate distance on each side."""
    left, top, right, bottom = (round(distance * scale) for distance in reach)
    grown = mask > 0
    for axis, before, after in ((1, left, right), (0, top, bottom)):
        size = grown.shape[axis]
        total = np.cumsum(np.insert(grown.astype(np.int32), 0, 0, axis=axis), axis=axis)
        first = np.clip(np.arange(size) - after, 0, size)
        last = np.clip(np.arange(size) + before + 1, 0, size)
        grown = np.take(total, last, axis=axis) > np.take(total, first, axis=axis)
    return grown


def shrink(mask, factor):
    height, width = mask.shape
    return mask.astype(np.float32).reshape(height // factor, factor, width // factor, factor).mean(axis=(1, 3))


def render(letters, style, size, scale):
    """Draw letters into a transparent width by height texture enlarged by scale."""
    width, height = size
    fine = scale * SUPERSAMPLE
    face = np.zeros((height * fine, width * fine), dtype=bool)
    ramp = np.zeros((height * scale, width * scale, 4), dtype=np.float32)
    ramp[:] = style.color.mean(axis=0)
    for letter in letters:
        if letter.ink is None:
            continue
        rows, columns = letter.fill.shape
        place = np.s_[letter.top * fine:(letter.top + rows) * fine, letter.left * fine:(letter.left + columns) * fine]
        face[place] |= letter_mask(letter, style, fine) > 127
        top, bottom = letter.ink[1], letter.ink[3]
        position = np.clip(((np.arange(rows * scale) + 0.5) / scale - top) / max(bottom - top, 1), 0, 1)[:, None]
        shades = style.color[0] * (1 - position) + style.color[1] * position
        ramp[letter.top * scale:(letter.top + rows) * scale,
             letter.left * scale:(letter.left + columns) * scale] = shades[:, None]
    face_cover = shrink(face, SUPERSAMPLE)[..., None]
    face_alpha = ramp[..., 3:] / 255 * face_cover
    if style.outline_color is None:
        return to_bytes(np.concatenate([ramp[..., :3], face_alpha * 255], axis=2))
    surround = shrink(spread(face, style.outline_reach, fine), SUPERSAMPLE)[..., None]
    outline_alpha = style.outline_color[3] / 255 * np.maximum(surround - face_cover, 0)
    if style.opaque:
        outline_alpha = 1 - face_alpha
    alpha = face_alpha + outline_alpha
    color = (ramp[..., :3] * face_alpha + style.outline_color[:3] * outline_alpha) / np.maximum(alpha, 1e-6)
    color = np.where(alpha > 0, color, style.outline_color[:3])
    return to_bytes(np.concatenate([color, alpha * 255], axis=2))


def to_bytes(values):
    return np.clip(np.round(values), 0, 255).astype(np.uint8)
