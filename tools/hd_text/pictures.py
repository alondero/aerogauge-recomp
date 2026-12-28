"""Pictures the game draws from ROM: where they are, what they say, and their HD versions."""
import struct
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from scipy import ndimage

from . import artwork, lettering, rdp, rom_fonts, typesetting

CATALOGUE = Path(__file__).with_name("pictures.txt")
FORMATS = {"CI": rdp.FORMAT_CI, "IA": rdp.FORMAT_IA, "I": rdp.FORMAT_I}
SUPERSAMPLE = 3
FACE_EDGE = 0.12
LEAST_LIKENESS, CLEAR_LIKENESS = 0.42, 0.66
SHADOW_SHARE, SHADOW_LIKENESS, SHADOW_REACH = 0.1, 0.7, 3


class PictureError(ValueError):
    pass


@dataclass
class Wording:
    text: str
    box: tuple = None
    ink: np.ndarray = None
    ground: np.ndarray = None
    tiny: bool = False
    slanted: bool = False
    bar: bool = False
    weight: float = None


@dataclass
class Picture:
    address: int
    palette: int
    format: str
    bits: int
    width: int
    height: int
    tiles: list
    kind: str = "plain"
    wording: list = field(default_factory=list)
    cover: tuple = None

    shift = "half"

    @property
    def name(self):
        return f"{self.address:08x}"


@dataclass
class Sprite:
    """Race-screen art drawn from glyph records; several records can cut one picture into strips."""
    records: list
    kind: str = "plain"
    wording: list = field(default_factory=list)
    shift = "none"

    @property
    def name(self):
        return f"{self.records[0]:08x}"


def read_catalogue(path=CATALOGUE):
    """Read the pictures, whose lines are explained at the top of the file."""
    pictures = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        try:
            if line.startswith("sprite "):
                _, records, words = line.split(None, 2)
                picture = Sprite([int(record, 16) for record in records.split("+")])
            else:
                address, palette, texel, size, tiles, words = line.split(None, 5)
                width, height = map(int, size.split("x"))
                picture = Picture(int(address, 16), int(palette, 16), texel.rstrip("48"), int(texel[-1]), width,
                                  height, [tuple(map(int, tile.split("x"))) for tile in tiles.split(",")])
            if words.startswith("art under "):
                name, left, top = words.split()[2:]
                picture.cover, words = (name, int(left), int(top)), "art"
            if words in ("art", "plain"):
                picture.kind = words
            else:
                picture.kind, picture.wording = "type", [read_wording(part) for part in words.split("|")]
        except ValueError as error:
            raise PictureError(f"{path.name} line {number}: {error}") from error
        pictures.append(picture)
    return pictures


def read_wording(part):
    text, *marks = part.split("{")
    words = Wording(text.strip().replace("/n", "\n"))
    for mark in marks:
        mark = mark.rstrip("} ")
        if mark.startswith("#"):
            words.ink = read_color(mark)
        elif mark.startswith("on "):
            words.ground = read_color(mark[3:])
        elif mark in ("tiny", "slanted", "bar"):
            setattr(words, mark, True)
        elif mark.startswith("weight "):
            words.weight = float(mark.split()[1])
        else:
            words.box = tuple(map(int, mark.split(",")))
    return words


def read_color(text):
    if text == "clear":
        return np.zeros(4, np.float32)
    return np.array([*bytes.fromhex(text[1:]), 255], np.float32) / 255


def load(memory, picture):
    """Decode the whole picture as the game's artists stored it."""
    count = picture.width * picture.height
    data = np.frombuffer(memory.bytes(picture.address, count * picture.bits // 8), np.uint8)
    values = np.stack([data >> 4, data & 15], axis=1).ravel() if picture.bits == 4 else data
    values = values.reshape(picture.height, picture.width)
    if picture.format == "CI":
        table = rdp.expand_color16(np.array(read_palette(memory, picture)), False)
        return table[values]
    if picture.format == "I":
        return np.repeat((values * 17 if picture.bits == 4 else values)[..., None], 4, axis=2).astype(np.uint8)
    if picture.bits == 8:
        shade, alpha = (values >> 4) * 17, (values & 15) * 17
    else:
        shade, alpha = (values >> 1 << 5 | values >> 1 << 2 | values >> 2), (values & 1) * 255
    return np.stack([shade, shade, shade, alpha], axis=2).astype(np.uint8)


def read_palette(memory, picture):
    count = 1 << picture.bits
    return struct.unpack(f">{count}H", memory.bytes(picture.palette, count * 2))


def tile_hashes(memory, picture):
    """Yield (hash, left, top, width, height) for every tile the menus load, as aero_gfx_texture does.

    A menu loads a picture either in its tiles or, when it fits in texture memory, whole.
    """
    packed = picture.bits == 4
    tiles, room = list(picture.tiles), rdp.TMEM_SIZE // (2 if picture.format == "CI" else 1)
    if ((picture.width >> packed) + 7 & ~7) * picture.height <= room:
        tiles.append((picture.width, picture.height))
    for width, height in dict.fromkeys(tiles):
        line = (width >> packed) + 7 >> 3
        tile = rdp.Tile(FORMATS[picture.format], rdp.SIZE_4 if packed else rdp.SIZE_8, line, width, height,
                        rdp.TLUT_RGBA16 if picture.format == "CI" else rdp.TLUT_NONE)
        for top in range(0, picture.height, height):
            for left in range(0, picture.width, width):
                tmem = bytearray(rdp.TMEM_SIZE)
                rdp.load_tile(tmem, memory.bytes, picture.address, picture.width >> packed, rdp.SIZE_8, line,
                              left >> packed, top, left + width - 1 >> packed, top + height - 1)
                if picture.format == "CI":
                    rdp.load_palette(tmem, read_palette(memory, picture))
                yield rdp.hash_tile(tmem, tile), left, top, width, height


def cut(enlarged, scale, left, top, width, height):
    """Take one tile, reading on into the next row where the game's own load does."""
    rows, columns = enlarged.shape[0] // scale, enlarged.shape[1] // scale
    column = np.arange(left * scale, (left + width) * scale)
    row = np.arange(top * scale, (top + height) * scale)
    beyond = column // (columns * scale)
    return enlarged[np.minimum(row[:, None] + beyond[None] * scale, rows * scale - 1), column % (columns * scale)]


def commonest(colors):
    shades, counts = np.unique(np.round(colors * 8), axis=0, return_counts=True)
    near = np.abs(colors * 8 - shades[counts.argmax()]).max(axis=1) <= 0.75
    return np.median(colors[near], axis=0)


def color_pairs(values, ink=None, on=None):
    """List likely (letter color, ground color) pairs: tight or reversed lettering makes one guess unsafe."""
    flat = values.reshape(-1, 4)
    grounds = [commonest(np.concatenate([values[0], values[-1], values[:, 0], values[:, -1]])), commonest(flat)]
    if (flat[:, 3] < 0.12).mean() > 0.05:
        grounds.insert(0, np.zeros(4, np.float32))
    if on is not None:
        grounds = [on]
    pairs = []
    for ground in grounds:
        distance = np.linalg.norm(flat - ground, axis=1)
        face = np.median(flat[distance >= 0.88 * distance.max()], axis=0)
        if ink is not None:
            pairs.append((ink, ground))
        elif on is not None:
            pairs.append((face, ground))
        else:
            pairs += [(face, ground), (ground, face)]
    different = []
    for face, ground in pairs:
        known = any(np.abs(face - other[0]).max() + np.abs(ground - other[1]).max() < 0.1 for other in different)
        if np.linalg.norm(face - ground) >= 0.1 and not known:
            different.append((face, ground))
    if not different:
        raise PictureError("no lettering stands out from its background")
    return sorted(different, key=lambda pair: pair[1] is not grounds[0])


def find_cover(values, face, ground):
    """Score how much of each texel is lettering."""
    direction = face - ground
    length = float(direction @ direction)
    offset = values - ground
    along = offset @ direction / length
    across = np.linalg.norm(offset - along[..., None] * direction, axis=2) / length ** 0.5
    return np.clip((along - across - 0.5) * 1.5 + 0.5, 0, 1).astype(np.float32)


def read_lines(region, words):
    """Fit the wording under each color reading and keep the one whose letters match best."""
    values, texts = artwork.premultiply(region), words.text.split("\n")
    slants = typesetting.SLANTS[1:] if words.slanted else typesetting.SLANTS[:1 if words.bar else None]
    best, reason = None, None
    for face, ground in color_pairs(values, words.ink, words.ground):
        cover = find_cover(values, face, ground)
        try:
            rows = split_lines(cover, len(texts))
            lines = [typesetting.set_line(cover[top:bottom], region[top:bottom], text, slants, words.weight)
                     for text, top, bottom in zip(texts, rows, rows[1:])]
        except ValueError as error:
            reason = error
            continue
        edge = np.concatenate([cover[0], cover[-1], cover[:, 0], cover[:, -1]]).mean()
        score = min(line.likeness for line in lines) - max(0.0, edge - 0.5) / 2
        if best is None or score > best[0]:
            best = score, cover, rows, lines
        if score >= CLEAR_LIKENESS:
            break
    if best is None:
        raise PictureError(reason)
    if best[0] < LEAST_LIKENESS and not words.tiny:
        raise PictureError(f"it matches its original too poorly ({best[0]:.2f})")
    return best[1:]


def split_lines(cover, count):
    """Return the rows between lines of text, cutting where there is least ink."""
    if count == 1:
        return [0, cover.shape[0]]
    profile = cover.sum(axis=1)
    solid = np.flatnonzero(profile > 0.3)
    if not len(solid):
        raise PictureError("no lettering found")
    top, bottom = solid[0], solid[-1] + 1
    cuts = [0]
    for index in range(1, count):
        middle = top + (bottom - top) * index / count
        reach = (bottom - top) / count * 0.35
        rows = np.arange(int(middle - reach), int(middle + reach) + 1)
        cuts.append(int(rows[np.argmin(profile[rows] + 0.05 * np.abs(rows - middle))]))
    return cuts + [cover.shape[0]]


def widen(face, reach, scale):
    """Grow lettering by whole source texels towards the left, top, right, and bottom."""
    left, top, right, bottom = (texels * scale for texels in reach)
    padded = np.pad(face, ((bottom, top), (right, left)))
    grown = ndimage.maximum_filter(padded, (top + bottom + 1, left + right + 1), mode="constant",
                                   origin=((top + bottom) // 2 - top, (left + right) // 2 - left))
    return grown[bottom:bottom + face.shape[0], right:right + face.shape[1]]


def draw_shadow(region, cover, face, scale):
    """Return a clean outline or shadow in premultiplied color, if that is all there is besides the letters."""
    alpha = region[..., 3] / 255
    if (alpha * cover).sum() < 0.6 * cover.sum():
        return None
    dark = (alpha > 0.4) & (cover < 0.3)
    if (alpha < 0.12).mean() < 0.01 or dark.sum() < SHADOW_SHARE * cover.sum():
        return None
    if np.median(alpha[dark]) < 0.9:
        return None
    seen, (height, width) = alpha > 0.4, alpha.shape
    best = 0.0, None
    for reach in np.ndindex((SHADOW_REACH,) * 4):
        grown = widen(face, reach, scale)
        filled = grown.reshape(height, scale, width, scale).mean(axis=(1, 3)) > 0.5
        likeness = (filled & seen).sum() / max(1, (filled | seen).sum())
        if likeness > best[0]:
            best = likeness, grown
    if best[0] < SHADOW_LIKENESS:
        return None
    colors = region[dark]
    deepest = colors[colors[:, :3].sum(axis=1) <= np.median(colors[:, :3].sum(axis=1))]
    return artwork.premultiply(np.median(deepest, axis=0)[None, None]) * best[1][..., None]


def draw_bar(strip, face, scale):
    """Continue a plain bar behind lettering, with the soft dark edge its letters stand on."""
    halo = ndimage.gaussian_filter(face, scale * 0.6)
    bar = np.repeat(artwork.premultiply(strip).mean(axis=1, keepdims=True), face.shape[1], axis=1)
    bar[..., :3] *= 1 - 0.9 * np.minimum(1, 2.5 * halo[..., None])
    return bar


def reletter(region, enlarged, words, scale, strip=None):
    """Replace the lettering in one box of an enlarged picture; return the lines that were set."""
    cover, rows, placed = read_lines(region, words)
    face = np.zeros(enlarged.shape[:2], np.float32)
    color = np.zeros(enlarged.shape, np.float32)
    owned = np.zeros(face.shape, bool)
    typesetting.share_weight(placed)
    for line, top, bottom in zip(placed, rows, rows[1:]):
        size = region.shape[1], bottom - top
        span = np.s_[top * scale:bottom * scale]
        face[span] = lettering.shrink(typesetting.paint(line, size, scale * SUPERSAMPLE), SUPERSAMPLE) / 255
        color[span] = typesetting.gradient(line, size, scale)
        owned |= typesetting.footprint(line, face.shape, top, scale)
    if words.bar:
        color[...] = words.ink * 255
    ink = artwork.premultiply(color)
    if words.bar:
        return artwork.unpremultiply(ink * face[..., None] + draw_bar(strip, face, scale) * (1 - face[..., None])), placed
    shadow = draw_shadow(region, cover, face, scale)
    if shadow is not None:
        return artwork.unpremultiply(ink * face[..., None] + shadow * (1 - face[..., None])), placed
    old = artwork.resize(cover, scale)
    covered = ndimage.binary_dilation(old > FACE_EDGE, iterations=max(1, round(scale * 0.3)))
    covered &= owned
    surround = artwork.premultiply(enlarged)
    if not covered.all():
        nearest = ndimage.distance_transform_edt(covered, return_distances=False, return_indices=True)
        filled = surround[nearest[0], nearest[1]]
        soft = np.stack([ndimage.gaussian_filter(filled[..., channel], scale * 0.3) for channel in range(4)], axis=2)
        surround = np.where(covered[..., None], soft, surround)
    result = ink * face[..., None] + surround * (1 - face[..., None])
    return artwork.unpremultiply(result), placed


def sprite_tiles(memory, sprite):
    for record in sprite.records:
        yield rom_fonts.table_tile(memory, *struct.unpack(">Ihhhh", memory.bytes(record, rom_fonts.GLYPH_SIZE)))


def source_pixels(memory, picture):
    if isinstance(picture, Sprite):
        return np.concatenate([rdp.decode_tile(*drawn) for drawn in sprite_tiles(memory, picture)])
    return load(memory, picture)


def pieces(memory, picture, enlarged, scale):
    """Yield the hash of every texture the game cuts from the picture, with that part of the HD version."""
    if isinstance(picture, Sprite):
        top = 0
        for tmem, tile in sprite_tiles(memory, picture):
            yield rdp.hash_tile(tmem, tile), enlarged[top * scale:(top + tile.height) * scale]
            top += tile.height
        return
    for digest, *box in tile_hashes(memory, picture):
        yield digest, cut(enlarged, scale, *box)


def enlarge_under(source, cover, left, top, scale, enlarge):
    """Enlarge a picture whose covered part must leave no trace outside when the game hides it."""
    height, width = cover.shape[:2]
    hidden = source.copy()
    hidden[top:top + height, left:left + width] = cover
    result = enlarge(hidden, scale).copy()
    place = np.s_[top * scale:(top + height) * scale, left * scale:(left + width) * scale]
    result[place] = enlarge(source, scale)[place]
    return result


def redraw(picture, source, scale, enlarge=artwork.enlarge):
    """Return the HD version, how well each line matched, and a report line per wording left traced."""
    enlarged = enlarge(source, scale).copy()
    height, width = source.shape[:2]
    problems, likeness = [], []
    for words in picture.wording:
        left, top, right, bottom = words.box or (0, 0, width, height)
        if not (0 <= left < right <= width and 0 <= top < bottom <= height):
            raise PictureError(f"{picture.name} {words.text!r}: box is outside the picture")
        place = np.s_[top * scale:bottom * scale, left * scale:right * scale]
        try:
            strip = enlarged[place[0], -3 * scale:-scale]
            if words.bar and not words.text:
                bare = np.zeros(enlarged[place].shape[:2], np.float32)
                enlarged[place] = artwork.unpremultiply(draw_bar(strip, bare, scale))
                continue
            enlarged[place], lines = reletter(source[top:bottom, left:right], enlarged[place], words, scale, strip)
            likeness += [line.likeness for line in lines]
        except (PictureError, ValueError) as error:
            problems.append(f"{picture.name} {words.text!r} traced from the original: {error}")
    return enlarged, likeness, problems
