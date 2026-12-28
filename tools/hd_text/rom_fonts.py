"""Find every character the USA ROM can draw and the exact texture RT64 sees for it."""
import copy
import struct
from dataclasses import dataclass

import numpy as np
import xxhash

from . import rdp

ROM_SIZE = 8 * 1024 * 1024
USA_XXH3 = 0x89EA0690F3E22201

STATIC_ROM, STATIC_RAM = 0x1000, 0x80000400
ASSETS_ROM, ASSETS_ROM_END, ASSETS_RAM = 0xC88D0, 0x183B90, 0x80270800
OVERLAY_RAM = 0x80330800
SCENE_OVERLAY_RANGE = 0x8008B258
SEGMENT_1_SOURCE = 0x8008B840

FORMAT_TABLE = 0x8008C914
FORMAT_COUNT, FORMAT_SIZE = 10, 12
PACKED_FORMATS = (4, 7, 9)
WRAP_CLAMP = 2
GLYPH_SIZE = 12

FONTS = {
    "boot_caption": 0x8008BC38,
    "large": 0x8008BEBC,
    "notice": 0x8008C0EC,
    "message": 0x8008C31C,
    "small": 0x8008C540,
    "place": 0x8008C5F0,
    "time": 0x8008C6A0,
    "race_clock": 0x8008C8C4,
    "lap_clock": 0x8008C8CC,
    "small_clock": 0x8008C8D4,
}
LAP_GAUGE = 0x80082B40
CREDITS_FONT_POINTER = 0x80082828
FONT_SEARCH = (0x80081E00, 0x8008D000)

PAK_FONT = 0x8008FB08
PAK_TEXT_PALETTE = 0x80092C10
PAK_NOTE_PALETTES = 0x80092C30
PAK_PALETTE_SIZE, PAK_INK = 0x20, 1
PAK_WHITE, PAK_RED, PAK_YELLOW = 0xFFFF, 0xF801, 0xFFC1
PAK_BLINK_ART = 8
PAK_GLYPH_WIDTH, PAK_GLYPH_HEIGHT, PAK_IMAGE_WIDTH, PAK_ROWS = 10, 14, 112, 16
PAK_FIRST = 0x10
PAK_CHARACTERS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!\"#'*+,-./:=?@"


class RomError(ValueError):
    pass


@dataclass(frozen=True)
class SourceGlyph:
    font: str
    character: str
    hash: int
    pixels: np.ndarray
    shift: str


def normalize(data):
    if data[:4] == b"\x37\x80\x40\x12":
        swapped = bytearray(data)
        swapped[0::2], swapped[1::2] = data[1::2], data[0::2]
        return bytes(swapped)
    if data[:4] == b"\x40\x12\x37\x80":
        return np.frombuffer(data, dtype="<u4").astype(">u4").tobytes()
    return data


def read_rom(path):
    data = path.read_bytes()
    if len(data) != ROM_SIZE:
        raise RomError(f"{path} is {len(data)} bytes, expected {ROM_SIZE}")
    data = normalize(data)
    digest = xxhash.xxh3_64_intdigest(data)
    if digest != USA_XXH3:
        raise RomError(f"{path} is not AeroGauge (USA): XXH3-64 {digest:016x}, expected {USA_XXH3:016x}")
    return data


class GameMemory:
    """Resolve the game's RAM and segmented addresses to bytes in the ROM image."""

    def __init__(self, rom):
        self.rom = rom
        self.regions = [(STATIC_RAM, STATIC_ROM, ASSETS_ROM - STATIC_ROM),
                        (ASSETS_RAM, ASSETS_ROM, ASSETS_ROM_END - ASSETS_ROM)]
        start, end = self.word(SCENE_OVERLAY_RANGE), self.word(SCENE_OVERLAY_RANGE + 4)
        if ASSETS_ROM_END <= start < end <= len(rom):
            self.regions.append((OVERLAY_RAM, start, end - start))
        self.segment_1 = self.word(SEGMENT_1_SOURCE) or ASSETS_RAM

    def with_scene(self, start, end):
        """Return the same memory with another cartridge range loaded where scenes go."""
        memory = copy.copy(self)
        memory.regions = self.regions[:2] + [(OVERLAY_RAM, start, end - start)]
        return memory

    def bytes(self, address, count):
        if address >> 24 == 1:
            address = self.segment_1 + (address & 0xFFFFFF)
        elif address >> 24 == 4:
            address = OVERLAY_RAM + (address & 0xFFFFFF)
        for ram, rom, size in self.regions:
            if ram <= address and address + count <= ram + size:
                offset = address - ram + rom
                return self.rom[offset:offset + count]
        raise RomError(f"no cartridge data for address 0x{address:08X}")

    def word(self, address):
        return struct.unpack(">I", self.bytes(address, 4))[0]

    def string(self, address, limit=256):
        text = bytearray()
        while len(text) < limit:
            value = self.bytes(address + len(text), 1)[0]
            if value == 0:
                return bytes(text)
            text.append(value)
        raise RomError(f"unterminated text at 0x{address:08X}")


def single_bit_index(value):
    return value.bit_length() - 1 if value and not value & value - 1 else 0


def table_tile(memory, texture, left, top, width, height):
    """Replay aero_draw_character's texture load for one glyph record."""
    image, format_index, stride = struct.unpack(">IIH", memory.bytes(texture, 10))
    clamp_x, clamp_y = memory.bytes(texture + 0x14, 2)
    if format_index >= FORMAT_COUNT:
        raise RomError(f"texture 0x{texture:08X} has format {format_index}")
    bytes_per_texel, code, size = struct.unpack(
        ">fII", memory.bytes(FORMAT_TABLE + format_index * FORMAT_SIZE, FORMAT_SIZE))
    code, size = code & 7, size & 3
    tmem = bytearray(rdp.TMEM_SIZE)
    if format_index in PACKED_FORMATS:
        load_line = (width >> 1) + 7 >> 3
        rdp.load_tile(tmem, memory.bytes, image, stride >> 1, rdp.SIZE_8, load_line, left >> 1, top,
                      left + width - 1 >> 1, top + height - 1)
    else:
        load_line = int(width * bytes_per_texel) + 7 >> 3
        rdp.load_tile(tmem, memory.bytes, image, stride, size, load_line, left, top, left + width - 1,
                      top + height - 1)
    line = int(width * bytes_per_texel) + 7 >> 3
    mask_x = 0 if clamp_x == WRAP_CLAMP else single_bit_index(width)
    mask_y = 0 if clamp_y == WRAP_CLAMP else single_bit_index(height)
    return tmem, rdp.Tile(code, size, line, 1 << mask_x if mask_x else width, 1 << mask_y if mask_y else height)


def read_font(memory, font):
    characters = memory.string(memory.word(font))
    glyphs = memory.word(font + 4)
    if not characters:
        raise RomError(f"font 0x{font:08X} has no characters")
    for index, code in enumerate(characters):
        texture, left, top, width, height = struct.unpack(">Ihhhh", memory.bytes(glyphs + index * GLYPH_SIZE, GLYPH_SIZE))
        if not (0 < width <= 128 and 0 < height <= 128 and left >= 0 and top >= 0):
            raise RomError(f"font 0x{font:08X} glyph {index} has an impossible size")
        yield chr(code), table_tile(memory, texture, left, top, width, height)


def discover_fonts(memory):
    """Return named fonts plus any other table in the data segment with a font's exact shape."""
    fonts = dict(FONTS)
    known = {*FONTS.values(), LAP_GAUGE}
    candidates = [("credits", memory.word(CREDITS_FONT_POINTER))]
    candidates += [(f"font_{address:08x}", address) for address in range(*FONT_SEARCH, 4)]
    for name, address in candidates:
        if address in known or not is_font(memory, address):
            continue
        fonts[name] = address
        known.add(address)
    return fonts


def is_font(memory, address):
    try:
        text = memory.string(memory.word(address))
        if len(text) < 2 or len(set(text)) != len(text) or any(code < 0x20 or code > 0x7E for code in text):
            return False
        return sum(1 for _ in read_font(memory, address)) == len(text)
    except (RomError, struct.error):
        return False


def all_glyphs(memory):
    """Return every readable character and a line for each font that could not be read."""
    glyphs, problems = list(pak_glyphs(memory)), []
    for name, address in discover_fonts(memory).items():
        try:
            glyphs += table_glyphs(memory, {name: address})
        except (RomError, rdp.UnsupportedTile, struct.error) as error:
            problems.append(f"{name}: NOT REPLACED, {error}")
    return glyphs, problems


def table_glyphs(memory, fonts):
    for name, address in fonts.items():
        for character, (tmem, tile) in read_font(memory, address):
            yield SourceGlyph(name, character, rdp.hash_tile(tmem, tile), rdp.decode_tile(tmem, tile), "none")


def pak_palettes(memory):
    """Yield (font, colors drawn, colors hashed), with the inks aero_pak_menu.c sets while it runs."""
    def read(address, ink=None):
        colors = list(struct.unpack(">16H", memory.bytes(address, PAK_PALETTE_SIZE)))
        if ink is not None:
            colors[PAK_INK] = ink
        return colors

    note, selected, warning = (PAK_NOTE_PALETTES + index * PAK_PALETTE_SIZE for index in range(3))
    for font, colors in (("pak_text", read(PAK_TEXT_PALETTE)), ("pak_note", read(note, PAK_WHITE)),
                         ("pak_warning", read(warning, PAK_RED))):
        yield font, colors, colors
    for blue in range(32):
        art = blue * PAK_BLINK_ART // 32
        shown = round((art + 0.5) * 32 / PAK_BLINK_ART - 0.5)
        yield (f"pak_selected_{art}", read(selected, PAK_YELLOW | shown << 1), read(selected, PAK_YELLOW | blue << 1))


def pak_glyphs(memory):
    line = (PAK_GLYPH_WIDTH >> 1) + 7 >> 3
    tile = rdp.Tile(rdp.FORMAT_CI, rdp.SIZE_4, line, PAK_GLYPH_WIDTH, PAK_GLYPH_HEIGHT, rdp.TLUT_RGBA16)
    palettes = list(pak_palettes(memory))
    for index, character in enumerate(PAK_CHARACTERS, PAK_FIRST):
        left = index // PAK_ROWS * PAK_GLYPH_WIDTH
        top = index % PAK_ROWS * PAK_GLYPH_HEIGHT
        tmem = bytearray(rdp.TMEM_SIZE)
        rdp.load_tile(tmem, memory.bytes, PAK_FONT, PAK_IMAGE_WIDTH >> 1, rdp.SIZE_8, line, left >> 1, top,
                      left + PAK_GLYPH_WIDTH - 1 >> 1, top + PAK_GLYPH_HEIGHT - 1)
        for font, shown, hashed in palettes:
            rdp.load_palette(tmem, shown)
            pixels = rdp.decode_tile(tmem, tile)
            rdp.load_palette(tmem, hashed)
            yield SourceGlyph(font, character, rdp.hash_tile(tmem, tile), pixels, "half")
