"""TMEM loading, texel decoding, and texture hashing as RT64 performs them."""
import struct
from dataclasses import dataclass

import numpy as np
import xxhash

HASH_VERSION = 5
TMEM_SIZE = 4096
PALETTE_START = 2048

FORMAT_RGBA, FORMAT_YUV, FORMAT_CI, FORMAT_IA, FORMAT_I = range(5)
SIZE_4, SIZE_8, SIZE_16, SIZE_32 = range(4)
TLUT_NONE, TLUT_RGBA16, TLUT_IA16 = 0, 0x8000, 0xC000


@dataclass(frozen=True)
class Tile:
    format: int
    size: int
    line: int
    width: int
    height: int
    tlut: int = TLUT_NONE
    tmem: int = 0
    palette: int = 0

    @property
    def row_bytes(self):
        stored_size = SIZE_16 if self.is_rgba32 else self.size
        return max(self.width << stored_size >> 1, 1)

    @property
    def is_rgba32(self):
        return self.format == FORMAT_RGBA and self.size == SIZE_32


class UnsupportedTile(ValueError):
    pass


def load_tile(tmem, source, image, image_width, size, line, left, top, right, bottom):
    """Copy texels left..right, top..bottom of an 8- or 16-bit image into TMEM address zero."""
    image_stride = image_width << size >> 1
    start = image + (left << size >> 1) + image_stride * top
    words = (right - left >> 4 - size) + 1
    for row in range(bottom - top + 1):
        swap = 4 if row & 1 else 0
        for word in range(words):
            address = row * line * 8 + word * 8
            data = source(start + row * image_stride + word * 8, 8)
            if swap:
                data = data[4:] + data[:4]
            for index, value in enumerate(data):
                tmem[(address + index) % TMEM_SIZE] = value


def load_palette(tmem, colors):
    for index, color in enumerate(colors):
        tmem[PALETTE_START + index * 8:PALETTE_START + index * 8 + 8] = struct.pack(">H", color) * 4


def hash_tile(tmem, tile):
    """Match RT64's TMEMHasher::hash, version 5."""
    digest = xxhash.xxh3_64()
    limit = PALETTE_START if tile.tlut or tile.is_rgba32 else TMEM_SIZE
    stride, row_bytes = tile.line * 8, tile.row_bytes
    start = tile.tmem * 8 % limit
    used = set()

    def add(address, count, half=0):
        data = bytes(tmem[half + address:half + address + count])
        digest.update(data)
        if tile.tlut:
            for value in set(data):
                used.update((value & 15, value >> 4) if tile.size == SIZE_4 else (value,))

    def add_wrapped(address, count, odd_row, half):
        if address + count > limit:
            first = limit - address
            add(address, first, half)
            address, count = 0, min(count - first, address)
        if not odd_row:
            add(address, count, half)
            return
        whole = count // 8 * 8
        if whole:
            add(address, whole, half)
        address, count = address + whole, count - whole
        if count > 4:
            add(address, count - 4, half)
            add(address + 4, 4, half)
        elif count:
            add(address + 4, count, half)

    for half in (0, limit) if tile.is_rgba32 else (0,):
        if stride > row_bytes:
            for row in range(tile.height):
                add_wrapped((start + row * stride) % limit, row_bytes, row & 1, half)
        else:
            add_wrapped(start, stride * (tile.height - 1) + row_bytes, False, half)

    if tile.tlut:
        palette = PALETTE_START + (tile.palette * 128 if tile.size == SIZE_4 else 0)
        for index in sorted(used):
            digest.update(bytes(tmem[palette + index * 8:palette + index * 8 + 8]))
    digest.update(struct.pack("<HHIHBB", tile.width, tile.height, tile.tlut, tile.line, tile.size, tile.format))
    return digest.intdigest()


def expand_color16(values, is_ia):
    if is_ia:
        shade, alpha = values >> 8, values & 255
        return np.stack([shade, shade, shade, alpha], axis=-1).astype(np.uint8)
    channels = [values >> shift & 31 for shift in (11, 6, 1)]
    return np.stack([channel << 3 | channel >> 2 for channel in channels] + [255 * (values & 1)],
                    axis=-1).astype(np.uint8)


def decode_tile(tmem, tile):
    """Return the tile's texels as a height by width by RGBA uint8 array."""
    if tile.size == SIZE_32 or tile.format == FORMAT_YUV:
        raise UnsupportedTile(f"format {tile.format} size {tile.size}")
    memory = np.frombuffer(bytes(tmem), np.uint8).astype(np.int32)
    limit = PALETTE_START if tile.tlut else TMEM_SIZE
    rows = np.arange(tile.height)[:, None]
    column = np.arange(tile.width)[None]
    start = tile.tmem * 8 + rows * tile.line * 8

    def read(offset):
        return memory[(start + offset ^ (rows & 1) * 4) % limit]

    if tile.size == SIZE_16:
        return expand_color16(read(column * 2) << 8 | read(column * 2 + 1), tile.format == FORMAT_IA)
    values = read(column) if tile.size == SIZE_8 else read(column >> 1) >> np.where(column & 1, 0, 4) & 15
    if tile.tlut:
        address = PALETTE_START + (values + (tile.palette * 16 if tile.size == SIZE_4 else 0)) * 8
        return expand_color16(memory[address] << 8 | memory[address + 1], tile.tlut == TLUT_IA16)
    alpha = values * 17 if tile.size == SIZE_4 else values
    shade = alpha
    if tile.format == FORMAT_IA and tile.size == SIZE_8:
        shade, alpha = (values >> 4) * 17, (values & 15) * 17
    elif tile.format == FORMAT_IA:
        bits = values >> 1
        shade, alpha = bits << 5 | bits << 2 | bits >> 1, 255 * (values & 1)
    return np.stack([shade, shade, shade, alpha], axis=-1).astype(np.uint8)
