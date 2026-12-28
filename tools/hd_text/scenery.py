"""Find every texture the course, craft, and effect display lists draw, with the hashes RT64 sees."""
import struct
from dataclasses import dataclass, field

import numpy as np

from . import rdp, rom_fonts

SCENE_RANGES, SCENE_COUNT = 0x8008B220, 6
SET_IMAGE, SET_TILE, LOAD_TILE, LOAD_BLOCK = 0xFD, 0xF5, 0xF4, 0xF3
SET_TILE_SIZE, LOAD_PALETTE, SET_OTHER_MODE = 0xF2, 0xF0, 0xBA
PALETTE_MODE = 0x0E02
DRAWS = (0xB1, 0xB5, 0xBF, 0xE4, 0xE5)
END = 0xB8
CLAMP = 2

CRAFT_PALETTES, CRAFT_FAR_PALETTES = 0x8008F820, 0x8008F910
CRAFT_COUNT, PAINT_COUNT = 10, 6
CRAFT_START, CRAFT_GAP = 0x01020000, 0x1400
CRAFT_ORDER = (1, 2, 3, 4, 5, 6, 7, 8, 9, 0) + tuple(range(1, 10))
FAR_COLORS = 96

EFFECT_SHEETS = (
    ("blast", 0x010B9288, 128, 32, 32), ("flash", 0x010B8198, 128, 32, 32), ("flame", 0x80082DB8, 512, 64, 64),
    ("spark", 0x010B04A8, 32, 32, 32), ("splash", 0x010AAF68, 320, 64, 64),
)
SCROLLING_TILES = (
    (0x8009F268, 0x8009FA70, rdp.SIZE_4, 32, 64, 64), (0x80370E10, 0x80377D18, rdp.SIZE_8, 32, 64, 32),
)
SKY_START = 0x803A0000
CONTROLLER_LABELS = range(0x01017000, 0x0101F000)
SIGNS = {
    "course_183b90": (0x8035C4B8, 0x8036C5C8, 0x8036D5D8, 0x8036DDE0, 0x8036E5E8, 0x8036EDF0, 0x8036F5F8),
    "course_2b3f70": (0x80361398, 0x80368E20),
    "course_329af0": (
        0x8035D9B0, 0x8035E1B8, 0x8035F1C8, 0x8036A930, 0x8036B138, 0x8036FFC0, 0x803719D8, 0x80373600, 0x80373E08,
        0x80374C20, 0x80374EA8, 0x803756B0, 0x80375EB8, 0x80377ED8, 0x8037A308, 0x8037D0E8, 0x8037D8F0, 0x8037E900,
        0x8037F108, 0x8037FA18, 0x80380E30, 0x80384E70, 0x80386E48, 0x80387650, 0x80387B58, 0x8038E7D0, 0x8038EBD8,
        0x8038EFE0, 0x8038F7E8, 0x8038FFF0, 0x803907F8, 0x80391000, 0x80391808, 0x80392010, 0x803927F8),
    "course_20a520": (
        0x8035F588, 0x803609A8, 0x803625C8, 0x803651F8, 0x80366208, 0x80367218, 0x80375220, 0x803835C0, 0x803853E8,
        0x803863F8, 0x80386900, 0x80386E08, 0x80387610, 0x80387818),
}


@dataclass
class Texture:
    group: str
    address: int
    pixels: np.ndarray
    hashes: set = field(default_factory=set)
    wrap: tuple = (False, False)
    paint: int = None

    @property
    def has_text(self):
        """Every craft carries lettering somewhere, so its paint is kept together."""
        return (self.group.startswith("craft_") or self.address in CONTROLLER_LABELS
                or self.address in SIGNS.get(self.group, ()))

    @property
    def is_sky(self):
        """Course data ends with the sky and distant land."""
        return self.address >= SKY_START


@dataclass
class Draw:
    address: int
    tile: rdp.Tile
    tmem: bytes
    written: int
    wrap: tuple
    palette: int


def scenes(memory):
    """Yield a name and the game's memory while each course is loaded."""
    seen = set()
    for index in range(SCENE_COUNT):
        start, end = (memory.word(SCENE_RANGES + index * 8 + offset) for offset in (0, 4))
        if start in seen or not rom_fonts.ASSETS_ROM_END <= start < end <= len(memory.rom):
            continue
        seen.add(start)
        yield f"course_{start:06x}", memory.with_scene(start, end)


class Reader:
    """Replay the texture commands of every display list found in one block of cartridge data."""

    def __init__(self, memory, address, size):
        self.memory = memory
        words = struct.unpack(f">{size // 4}I", memory.bytes(address, size // 4 * 4))
        self.commands = list(zip(words[::2], words[1::2]))
        self.tmem = bytearray(rdp.TMEM_SIZE)
        self.tiles, self.image, self.written = {}, None, 0
        self.palette, self.palette_mode, self.pending = None, rdp.TLUT_RGBA16, None

    def draws(self):
        for upper, lower in self.commands:
            try:
                draw = self.step(upper >> 24, upper, lower)
            except (rom_fonts.RomError, rdp.UnsupportedTile, KeyError, struct.error):
                self.image = self.pending = None
                continue
            if draw is not None:
                yield draw

    def step(self, code, upper, lower):
        tile = lower >> 24 & 7
        if code == SET_IMAGE and not upper & 0x7F000:
            self.image = (lower, (upper & 0xFFF) + 1)
        elif code == SET_TILE:
            self.tiles[tile] = {
                "format": upper >> 21 & 7, "size": upper >> 19 & 3, "line": upper >> 9 & 0x1FF, "tmem": upper & 0x1FF,
                "palette": lower >> 20 & 15, "clamp": (lower >> 8 & 3, lower >> 18 & 3),
                "mask": (lower >> 4 & 15, lower >> 14 & 15)}
        elif code in (LOAD_BLOCK, LOAD_TILE, LOAD_PALETTE) and self.image:
            {LOAD_BLOCK: self.load_block, LOAD_TILE: self.load_tile, LOAD_PALETTE: self.load_palette}[code](
                self.tiles[tile], upper, lower)
        elif code == SET_OTHER_MODE and upper & 0xFFFF == PALETTE_MODE:
            self.palette_mode = lower
        elif code == SET_TILE_SIZE and tile != 7:
            left, top, right, bottom = (value >> 2 & 0x3FF for value in (upper >> 12, upper, lower >> 12, lower))
            self.pending = (self.tiles[tile], right - left + 1, bottom - top + 1)
        elif code == END:
            self.pending = None
        elif code in DRAWS and self.pending:
            pending, self.pending = self.pending, None
            return self.describe(*pending)
        return None

    def load_block(self, tile, _, lower):
        words, step = ((lower >> 12 & 0xFFF) >> 4 - tile["size"]) + 1, lower & 0xFFF
        data, start, position = self.memory.bytes(self.image[0], words * 8), tile["tmem"] * 8, 0
        for word in range(words):
            chunk = data[word * 8:word * 8 + 8]
            if position & 0x800:
                chunk = chunk[4:] + chunk[:4]
            place = (start + word * 8) % rdp.TMEM_SIZE
            self.tmem[place:place + 8] = chunk
            position += step
        self.source, self.written = self.image[0], start + words * 8

    def load_tile(self, tile, upper, lower):
        left, top, right, bottom = (value >> 2 & 0x3FF for value in (upper >> 12, upper, lower >> 12, lower))
        loaded = bytearray(rdp.TMEM_SIZE)
        rdp.load_tile(loaded, self.memory.bytes, *self.image, tile["size"], tile["line"], left, top, right, bottom)
        start, count = tile["tmem"] * 8, tile["line"] * 8 * (bottom - top + 1)
        self.tmem[start:start + count] = loaded[:count]
        self.source, self.written = self.image[0], start + count

    def load_palette(self, tile, _, lower):
        count = (lower >> 14 & 0x3FF) + 1
        colors = struct.unpack(f">{count}H", self.memory.bytes(self.image[0], count * 2))
        for index, color in enumerate(colors):
            place = (tile["tmem"] * 8 + index * 8) % rdp.TMEM_SIZE
            self.tmem[place:place + 8] = struct.pack(">H", color) * 4
        self.palette = self.image[0]

    def describe(self, tile, width, height):
        if width <= 0 or height <= 0 or not tile["line"] or tile["line"] * height > 1024:
            return None
        size = [min(extent, 1 << mask) if clamp & CLAMP and mask else 1 << mask if mask else extent
                for extent, clamp, mask in zip((width, height), tile["clamp"], tile["mask"])]
        indexed = tile["format"] == rdp.FORMAT_CI
        found = rdp.Tile(tile["format"], tile["size"], tile["line"], *size, self.palette_mode if indexed else 0,
                         tile["tmem"], tile["palette"])
        wrap = tuple(bool(mask) and not clamp & CLAMP for mask, clamp in zip(tile["mask"], tile["clamp"]))
        return Draw(self.source, found, bytes(self.tmem), self.written, wrap, self.palette if indexed else None)


def course_textures(memory):
    for name, scene in scenes(memory):
        start, _, size = scene.regions[-1]
        seen = {}
        for draw in Reader(scene, start, size).draws():
            digest = rdp.hash_tile(draw.tmem, draw.tile)
            if digest not in seen:
                seen[digest] = Texture(name, draw.address, rdp.decode_tile(draw.tmem, draw.tile), {digest}, draw.wrap)
        yield from seen.values()
        if name == next(scenes(memory))[0]:
            for scrolling in SCROLLING_TILES:
                yield scrolling_texture(scene, name, *scrolling)


def scrolling_texture(memory, name, image, palette, size, stride, width, height):
    line = width << size >> 4
    tmem = bytearray(rdp.TMEM_SIZE)
    rdp.load_tile(tmem, memory.bytes, image, stride, rdp.SIZE_8, line, 0, 0, (width << size >> 1) - 1, height - 1)
    count = 16 if size == rdp.SIZE_4 else 256
    rdp.load_palette(tmem, struct.unpack(f">{count}H", memory.bytes(palette, count * 2)))
    tile = rdp.Tile(rdp.FORMAT_CI, size, line, width, height, rdp.TLUT_RGBA16)
    return Texture(name, image, rdp.decode_tile(tmem, tile), {rdp.hash_tile(tmem, tile)}, (True, True))


def common_draws(memory):
    """Return the shared models' draws, craft parts grouped by craft and everything else alone."""
    region = memory.regions[1]
    craft, others, parts = [], [], {}
    for draw in Reader(memory, region[0], region[2]).draws():
        if draw.address >= CRAFT_START and draw.tile.format == rdp.FORMAT_CI:
            parts.setdefault((draw.address, draw.tile), draw)
        else:
            others.append(draw)
    previous = 0
    for draw in sorted(parts.values(), key=lambda draw: draw.address):
        if draw.address - previous > CRAFT_GAP:
            craft.append([])
        craft[-1].append(draw)
        previous = draw.address
    return craft, others


def craft_palettes(memory, craft, far):
    """Return the distinct paint palettes of a craft as color lists, close-up set first."""
    tables = [(CRAFT_PALETTES, 256), (CRAFT_FAR_PALETTES, FAR_COLORS)]
    found = {}
    for table, count in tables[1:] + tables[:1] if far else tables:
        for paint in range(PAINT_COUNT):
            address = memory.word(table + (craft * PAINT_COUNT + paint) * 4)
            found.setdefault((address, count), struct.unpack(f">{count}H", memory.bytes(address, count * 2)))
    return list(found.values())


def read_extent(tile):
    return tile.tmem * 8 + tile.line * 8 * (tile.height - 1) + tile.row_bytes


def craft_textures(memory):
    """Yield each craft texture once per paint.

    Some tiles are declared larger than their image, so their hash also covers whatever the texture
    drawn just before left behind. That can be any other one, so every possible remainder is listed.
    """
    groups, others = common_draws(memory)
    if len(groups) != len(CRAFT_ORDER):
        raise rom_fonts.RomError(f"found {len(groups)} craft models, expected {len(CRAFT_ORDER)}")
    before = {draw.tmem for draw in sum(groups, others)}
    for _, scene in scenes(memory):
        start, _, size = scene.regions[-1]
        before |= {draw.tmem for draw in Reader(scene, start, size).draws()}
    for index, (craft, draws) in enumerate(zip(CRAFT_ORDER, groups)):
        far = index >= CRAFT_COUNT
        for paint, colors in enumerate(craft_palettes(memory, craft, far)):
            for draw in draws:
                if draw.tile.palette * 16 + 16 <= len(colors):
                    yield paint_texture(draw, colors, before, draws, f"craft_{craft}" + "_far" * far, paint)


def paint_texture(draw, colors, before, neighbors, group, paint):
    """Color one craft part; what follows its image is cleared so that no stray texels show."""
    end = min(read_extent(draw.tile), rdp.PALETTE_START)
    shown, tmem = bytearray(draw.tmem), bytearray(draw.tmem)
    if end > draw.written:
        shown[draw.written:end] = bytes(draw.tmem[draw.written - draw.tile.line * 8 + index % (draw.tile.line * 8)]
                                        for index in range(end - draw.written))
    rdp.load_palette(shown, colors)
    rdp.load_palette(tmem, colors)
    hashes = set()
    remainders = {data[draw.written:end] for data in before}
    remainders |= {near.tmem[draw.written:near.written] + data[near.written:end] for near in neighbors
                   if draw.written < near.written < end for data in before}
    for remainder in remainders:
        tmem[draw.written:end] = remainder
        hashes.add(rdp.hash_tile(tmem, draw.tile))
    return Texture(group, draw.address, rdp.decode_tile(shown, draw.tile), hashes, draw.wrap, paint)


def common_textures(memory):
    seen = {}
    for draw in common_draws(memory)[1]:
        digest = rdp.hash_tile(draw.tmem, draw.tile)
        if digest not in seen:
            seen[digest] = Texture("common", draw.address, rdp.decode_tile(draw.tmem, draw.tile), {digest}, draw.wrap)
    yield from seen.values()


def effect_textures(memory):
    for name, image, width, height, frame in EFFECT_SHEETS:
        for left in range(0, width, frame):
            tmem = bytearray(rdp.TMEM_SIZE)
            rdp.load_tile(tmem, memory.bytes, image, width, rdp.SIZE_8, frame // 8, left, 0, left + frame - 1,
                          height - 1)
            tile = rdp.Tile(rdp.FORMAT_I, rdp.SIZE_8, frame // 8, frame, height)
            yield Texture("effects", image + left, rdp.decode_tile(tmem, tile), {rdp.hash_tile(tmem, tile)})


def all_textures(memory):
    """Yield every texture once, keeping the first drawing of any hash that two groups share."""
    known = set()
    for source in (common_textures, craft_textures, effect_textures, course_textures):
        for texture in source(memory):
            texture.hashes -= known
            if texture.hashes:
                known |= texture.hashes
                yield texture
