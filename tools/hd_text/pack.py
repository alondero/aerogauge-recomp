"""Write RT64 texture-replacement packs."""
import json
import struct
import zipfile

import numpy as np
from PIL import Image

from . import rdp

MOD_ID = "aerogauge_hd_text"
MINIMUM_RECOMP_VERSION = "1.0.0"
DXGI_R8G8B8A8_UNORM = 28
ZIP_TIME = (1980, 1, 1, 0, 0, 0)


def mip_levels(pixels):
    """Halve down to one texel, weighting color by alpha so edges keep their hue."""
    levels = [pixels]
    while max(levels[-1].shape[:2]) > 1:
        source = levels[-1].astype(np.float32)
        height, width = source.shape[:2]
        source = np.pad(source, ((0, height > 1 and height % 2), (0, width > 1 and width % 2), (0, 0)), mode="edge")
        source = source[:max(1, height // 2) * 2 if height > 1 else 1, :max(1, width // 2) * 2 if width > 1 else 1]
        tall, wide = 2 if height > 1 else 1, 2 if width > 1 else 1
        blocks = source.reshape(source.shape[0] // tall, tall, source.shape[1] // wide, wide, 4)
        alpha = blocks[..., 3:]
        total = alpha.sum(axis=(1, 3))
        color = np.where(total > 0, (blocks[..., :3] * alpha).sum(axis=(1, 3)) / np.maximum(total, 1),
                         blocks[..., :3].mean(axis=(1, 3)))
        levels.append(np.round(np.concatenate([color, alpha.mean(axis=(1, 3))], axis=2)).astype(np.uint8))
    return levels


def encode_dds(pixels):
    levels = mip_levels(pixels)
    height, width = pixels.shape[:2]
    flags = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000
    pixel_format = struct.pack("<II4s5I", 32, 0x4, b"DX10", 0, 0, 0, 0, 0)
    header = struct.pack("<7I44x", 124, flags, height, width, width * 4, 0, len(levels))
    header += pixel_format + struct.pack("<5I", 0x1000 | 0x8 | 0x400000, 0, 0, 0, 0)
    extension = struct.pack("<5I", DXGI_R8G8B8A8_UNORM, 3, 0, 1, 0)
    return b"DDS " + header + extension + b"".join(level.tobytes() for level in levels)


def database(entries):
    textures = [{"path": path, "hashes": {"rt64": f"{digest:016x}"}, "shift": shift}
                for digest, (path, shift, _) in sorted(entries.items())]
    return {"configuration": {"autoPath": "rt64", "configurationVersion": 3, "hashVersion": rdp.HASH_VERSION,
                              "defaultOperation": "preload", "defaultShift": "none"},
            "textures": textures, "operationFilters": [], "shiftFilters": [], "extraFiles": []}


def manifest(version):
    return {"game_id": "aerogauge", "id": MOD_ID, "version": version, "display_name": "AeroGauge HD Text",
            "short_description": "Redraws the game's lettering for high resolutions.",
            "description": "Replaces the game's fonts with a high-resolution typeface modelled on the originals. "
                           "Load it above other texture packs.",
            "authors": ["AeroGauge Recompiled contributors"], "minimum_recomp_version": MINIMUM_RECOMP_VERSION,
            "enabled_by_default": True}


def write_pack(path, entries, version):
    """Entries map a hash to (path in pack, shift, RGBA pixels)."""
    files = {"mod.json": json.dumps(manifest(version), indent=2).encode(),
             "rt64.json": json.dumps(database(entries), indent=2).encode()}
    for name, _, pixels in entries.values():
        if name not in files:
            files[name] = encode_dds(pixels)
    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w") as archive:
        for name, data in files.items():
            info = zipfile.ZipInfo(name, ZIP_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, data)


def write_png(path, pixels):
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(pixels).save(path)
