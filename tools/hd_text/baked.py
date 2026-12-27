"""Replace lettering drawn into pictures, located through RT64's texture dump and a label file."""
import json
from dataclasses import dataclass, field

import numpy as np
from PIL import Image, ImageDraw

from . import lettering, rdp

TLUT_MODES = {"None": rdp.TLUT_NONE, "RGBA16": rdp.TLUT_RGBA16, "IA16": rdp.TLUT_IA16}
NARROW = {"I": 0.45, "1": 0.6, " ": 0.6, ".": 0.35, ",": 0.35, ":": 0.35, "'": 0.3, "!": 0.35, "|": 0.3,
          "M": 1.2, "W": 1.2, "l": 0.4, "i": 0.4}
SHEETS_ACROSS, CELL, SHEET_ROWS = 6, (200, 150), 8


class LabelError(ValueError):
    pass


@dataclass
class Label:
    text: str
    tiles: list
    box: tuple = None
    shift: str = "none"
    letters: list = field(default_factory=list)
    style: lettering.Style = None


def load_dump(directory):
    """Decode every dumped texture, keyed by the hash in its file name."""
    textures = {}
    for info in sorted(directory.glob("*.v5.tile.json")):
        name = info.name.removesuffix(".tile.json")
        tmem = info.with_name(name + ".tmem")
        if not tmem.exists():
            continue
        data = json.loads(info.read_text())
        source = data["tile"]
        tile = rdp.Tile(source["fmt"], source["siz"], source["line"], data["width"], data["height"],
                        TLUT_MODES[data["tlut"]], source["tmem"], source["palette"])
        try:
            textures[int(name.split(".")[0], 16)] = rdp.decode_tile(tmem.read_bytes(), tile)
        except rdp.UnsupportedTile:
            continue
    return textures


def write_sheets(textures, directory):
    """Lay the pictures out with their hashes so a person can read which ones hold lettering."""
    directory.mkdir(parents=True, exist_ok=True)
    order = sorted(textures, key=lambda digest: (textures[digest].shape[:2], digest))
    per_sheet = SHEETS_ACROSS * SHEET_ROWS
    paths = []
    for start in range(0, len(order), per_sheet):
        page = order[start:start + per_sheet]
        rows = -(-len(page) // SHEETS_ACROSS)
        sheet = Image.new("RGBA", (SHEETS_ACROSS * CELL[0], rows * CELL[1]), (70, 90, 130, 255))
        pen = ImageDraw.Draw(sheet)
        for index, digest in enumerate(page):
            x, y = index % SHEETS_ACROSS * CELL[0], index // SHEETS_ACROSS * CELL[1]
            picture = Image.fromarray(textures[digest])
            zoom = max(1, min((CELL[0] - 8) // picture.width, (CELL[1] - 24) // picture.height, 6))
            picture = picture.resize((picture.width * zoom, picture.height * zoom), Image.Resampling.NEAREST)
            picture.thumbnail((CELL[0] - 8, CELL[1] - 24))
            sheet.alpha_composite(picture, (x + 4, y + 18))
            pen.text((x + 4, y + 3), f"{digest:016x}", fill=(255, 255, 255, 255))
        path = directory / f"sheet_{start // per_sheet + 1:02}.png"
        sheet.convert("RGB").save(path)
        paths.append(path)
    return paths


def read_labels(path):
    """Read single-picture labels keyed by hash and multi-tile labels under "mosaics"."""
    data = json.loads(path.read_text(encoding="utf-8"))
    labels = []
    for digest, entry in data.get("pictures", {}).items():
        entry = {"text": entry} if isinstance(entry, str) else entry
        if entry["text"]:
            labels.append(make_label(entry, [[digest]]))
    labels += [make_label(entry, entry["tiles"]) for entry in data.get("mosaics", [])]
    return labels


def make_label(entry, tiles):
    if not entry["text"].strip():
        raise LabelError("a label needs text")
    box = tuple(entry["box"]) if "box" in entry else None
    return Label(entry["text"], [[int(digest, 16) for digest in row] for row in tiles], box, entry.get("shift", "none"))


def assemble(label, textures):
    for row in label.tiles:
        for digest in row:
            if digest not in textures:
                raise LabelError(f"{label.text!r}: texture {digest:016x} is not in the dump")
    try:
        return np.concatenate([np.concatenate([textures[digest] for digest in row], axis=1) for row in label.tiles])
    except ValueError as error:
        raise LabelError(f"{label.text!r}: tiles do not line up") from error


def separate(pixels):
    """Return lettering on a transparent background, and that background with the lettering removed."""
    if (pixels[..., 3] < 32).mean() > 0.05:
        return pixels, np.zeros_like(pixels)
    values = pixels.astype(np.float32)
    mix = ((np.arange(pixels.shape[1]) + 0.5) / pixels.shape[1])[None, :, None]
    background = values[:, :1] * (1 - mix) + values[:, -1:] * mix
    difference = values[..., :3] - background[..., :3]
    distance = np.linalg.norm(difference, axis=2)
    if distance.max() < 24:
        raise LabelError("no lettering stands out from the background")
    face = np.median(difference[distance >= 0.8 * distance.max()], axis=0)
    cover = np.clip((difference @ face) / (face @ face), 0, 1)
    ink = np.median(values[distance >= 0.8 * distance.max()], axis=0)
    letters = np.zeros_like(values)
    letters[..., :3], letters[..., 3] = ink[:3], cover * 255
    return lettering.to_bytes(letters), lettering.to_bytes(background)


def runs(profile):
    solid = np.concatenate([[False], profile >= 0.2, [False]])
    edges = np.flatnonzero(np.diff(solid.astype(np.int8)))
    return list(zip(edges[::2], edges[1::2]))


def split_points(profile, characters):
    """Divide a line of ink between its characters, at real gaps when there is one per character."""
    found = runs(profile)
    if not found:
        raise LabelError("no lettering found")
    if len(found) == len(characters):
        return [0] + [(a[1] + b[0]) / 2 for a, b in zip(found, found[1:])] + [len(profile)], True
    widths = np.array([NARROW.get(character, 1.0) for character in characters])
    left, right = found[0][0], found[-1][1]
    points = left + np.cumsum(widths)[:-1] / widths.sum() * (right - left)
    reach = max(1, int((right - left) / len(characters) * 0.35))
    snapped = [0]
    for point in points:
        low = max(int(point) - reach, int(snapped[-1]) + 1)
        window = profile[low:int(point) + reach + 1]
        cost = window + 0.02 * np.abs(np.arange(low, low + len(window)) - point) if len(window) else np.zeros(1)
        snapped.append(low + int(np.argmin(cost)) + 0.5)
    return snapped + [len(profile)], False


def cut_letters(pixels, text):
    """Cut a picture of text into one masked crop per character."""
    cover = lettering.fill_coverage(pixels)
    lines = text.split("\n")
    rows, _ = split_points(cover.max(axis=1), ["x"] * len(lines))
    letters = []
    for line, top, bottom in zip(lines, rows, rows[1:]):
        top, bottom = int(top), int(np.ceil(bottom))
        letters += cut_line(pixels[top:bottom], cover[top:bottom], line, top)
    return letters


def cut_line(pixels, cover, line, top):
    height, width = cover.shape
    y, x = np.mgrid[:height, :width]
    packed = line.replace(" ", "")
    choices = []
    for shear in lettering.SHEARS:
        upright = np.round(x - shear * (height - 1 - y)).astype(int)
        upright -= upright.min()
        profile = np.zeros(upright.max() + 1, dtype=np.float32)
        np.maximum.at(profile, upright.ravel(), cover.ravel())
        points, exact = split_points(profile, packed)
        if exact:
            owner = np.searchsorted(points[1:-1], upright)
            break
        spaced, _ = split_points(profile, line)
        crossings = float(sum(profile[min(int(point), len(profile) - 1)] for point in spaced[1:-1]))
        choices.append((crossings, spaced, upright))
    else:
        _, points, upright = min(choices, key=lambda choice: choice[0])
        owner = np.searchsorted(points[1:-1], upright)
        packed = line
    letters = []
    for index, character in enumerate(packed):
        mine = owner == index
        if character == " " or not mine.any():
            continue
        columns = np.flatnonzero(mine.any(axis=0))
        left, right = columns[0], columns[-1] + 1
        letters.append(lettering.Letter(character, (pixels * mine[..., None])[:, left:right], int(left), top))
    return letters


def redraw(label, textures, scale):
    """Return the label's replacement textures keyed by hash."""
    source = assemble(label, textures)
    height, width = source.shape[:2]
    left, top, right, bottom = label.box or (0, 0, width, height)
    if not (0 <= left < right <= width and 0 <= top < bottom <= height):
        raise LabelError(f"{label.text!r}: box does not fit a {width} by {height} picture")
    ink, background = separate(source[top:bottom, left:right])
    label.letters = cut_letters(ink, label.text)
    label.style = lettering.fit(label.letters)
    drawn = lettering.render(label.letters, label.style, (right - left, bottom - top), scale)
    canvas = Image.fromarray(source).resize((width * scale, height * scale), Image.Resampling.NEAREST)
    patch = Image.fromarray(background).resize((drawn.shape[1], drawn.shape[0]), Image.Resampling.BICUBIC)
    if background[..., 3].any():
        patch.alpha_composite(Image.fromarray(drawn))
    else:
        patch = Image.fromarray(drawn)
    canvas.paste(patch, (left * scale, top * scale))
    result, pixels, y = {}, np.asarray(canvas), 0
    for row in label.tiles:
        x = 0
        for digest in row:
            rows, columns = textures[digest].shape[:2]
            result[digest] = pixels[y * scale:(y + rows) * scale, x * scale:(x + columns) * scale]
            x += columns
        y += textures[row[0]].shape[0]
    return result
