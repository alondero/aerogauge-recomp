"""Enlarge artwork with Real-ESRGAN where its model files are supplied, and by edge tracing otherwise."""
import tempfile
import zipfile
from pathlib import Path

import numpy as np
import xxhash
from PIL import Image
from scipy import ndimage

from . import artwork

MODEL = "realesrgan-x4plus"
MODEL_SCALE = 4
MARGIN = 10
SOFT_STEP = 40
HAZE_DETAIL = 0.35


class ModelError(ValueError):
    pass


def find_model(source):
    """Return the network's two files from a folder, or unpack them from the wheel that ships them."""
    source = Path(source)
    if source.is_file() and zipfile.is_zipfile(source):
        folder = Path(tempfile.mkdtemp(prefix="hd-text-model-"))
        with zipfile.ZipFile(source) as archive:
            for name in archive.namelist():
                if Path(name).name in (f"{MODEL}.param", f"{MODEL}.bin"):
                    (folder / Path(name).name).write_bytes(archive.read(name))
        source = folder
    paths = [source / f"{MODEL}.{kind}" for kind in ("param", "bin")]
    if not all(path.is_file() for path in paths):
        raise ModelError(f"no {MODEL}.param and {MODEL}.bin in {source}")
    return paths


class Network:
    def __init__(self, paths):
        try:
            import ncnn
        except ImportError as error:
            raise ModelError("--model needs the ncnn package") from error
        self.library, self.net = ncnn, ncnn.Net()
        self.net.opt.num_threads = 1
        self.net.opt.use_vulkan_compute = False
        if self.net.load_param(str(paths[0])) or self.net.load_model(str(paths[1])):
            raise ModelError(f"could not load {paths[0]}")

    def __call__(self, color):
        extractor = self.net.create_extractor()
        planes = np.ascontiguousarray(color.transpose(2, 0, 1).astype(np.float32))
        extractor.input("data", self.library.Mat(planes))
        failed, output = extractor.extract("output")
        if failed:
            raise ModelError("the network failed to run")
        return np.array(output).transpose(1, 2, 0)


def spread_color(pixels):
    """Fill see-through texels with their nearest visible color so that no dark fringe is learned."""
    seen = pixels[..., 3] > 0
    if seen.all() or not seen.any():
        return pixels[..., :3]
    rows, columns = ndimage.distance_transform_edt(~seen, return_distances=False, return_indices=True)
    return pixels[rows, columns, :3]


def pad(plane, margin, wrap):
    for axis, wrapped in ((0, wrap[1]), (1, wrap[0])):
        widths = [(0, 0)] * plane.ndim
        widths[axis] = (margin, margin)
        plane = np.pad(plane, widths, mode="wrap" if wrapped else "edge")
    return plane


def is_intensity(pixels):
    """Recognize a texture whose brightness is also its opacity."""
    return bool((pixels == pixels[..., :1]).all()) and pixels.min() < 255


def is_glow(pixels):
    """Tell glows and gradients, which must stay smooth, from drawn shapes."""
    steps = [np.abs(np.diff(pixels.astype(int), axis=axis)).max(initial=0) for axis in (0, 1)]
    return is_intensity(pixels) and max(steps) <= SOFT_STEP


def smooth(pixels, scale, wrap):
    plane = pad(pixels[..., 0].astype(np.float32), MARGIN, wrap)
    edge = MARGIN * scale
    plane = artwork.resize(ndimage.gaussian_filter(plane, 0.6), scale)[edge:-edge, edge:-edge]
    return np.repeat(np.clip(np.round(plane), 0, 255).astype(np.uint8)[..., None], 4, axis=2)


def soften(detail, pixels, scale):
    """Keep clouds and distant land hazy, and let neighboring sky tiles meet without a seam."""
    values = pad(pixels.astype(np.float32), MARGIN, (False, False))
    edge = MARGIN * scale
    planes = [artwork.resize(values[..., index], scale)[edge:-edge, edge:-edge] for index in range(4)]
    plain = np.clip(np.stack(planes, axis=2), 0, 255)
    reach = [np.minimum(np.arange(size), np.arange(size)[::-1]) / (2 * scale) for size in plain.shape[:2]]
    share = HAZE_DETAIL * np.clip(np.minimum(reach[0][:, None], reach[1][None]), 0, 1)[..., None]
    return np.round(plain + (detail - plain) * share).astype(np.uint8)


def match_color(detail, source, scale, wrap):
    """Shift the network's shades so that each source texel keeps its original average color."""
    height, width = source.shape[:2]
    average = detail.reshape(height, scale, width, scale, 3).mean(axis=(1, 3))
    error = pad(source - average, 4, wrap)
    planes = [artwork.resize(error[..., index], scale, Image.Resampling.BILINEAR) for index in range(3)]
    edge = 4 * scale
    return np.clip(detail + np.stack(planes, axis=2)[edge:-edge, edge:-edge], 0, 1)


class Upscaler:
    def __init__(self, model=None, cache=None):
        self.model, self.cache, self.network = model, cache, None

    def __getstate__(self):
        return {**self.__dict__, "network": None}

    def __call__(self, pixels, scale=MODEL_SCALE, wrap=(False, False)):
        if is_glow(pixels):
            return smooth(pixels, scale, wrap)
        if self.model is None:
            return artwork.enlarge(pixels, scale, wrap)
        name = xxhash.xxh3_64_hexdigest(repr((pixels.shape, wrap, MODEL)).encode() + pixels.tobytes())
        path = self.cache / f"{name}.png" if self.cache else None
        if path and path.exists():
            result = np.asarray(Image.open(path).convert("RGBA"))
        else:
            result = self.redraw(pixels, wrap)
            if path:
                path.parent.mkdir(parents=True, exist_ok=True)
                Image.fromarray(result).save(path)
        if scale == MODEL_SCALE:
            return result
        values = artwork.premultiply(result)
        size = pixels.shape[1] * scale, pixels.shape[0] * scale
        planes = [np.asarray(Image.fromarray(values[..., index]).resize(size, Image.Resampling.LANCZOS))
                  for index in range(4)]
        return artwork.unpremultiply(np.clip(np.stack(planes, axis=2), 0, 1))

    def redraw(self, pixels, wrap):
        if self.network is None:
            self.network = Network(self.model)
        color = (pixels[..., :3] if is_intensity(pixels) else spread_color(pixels)).astype(np.float32) / 255
        edge = MARGIN * MODEL_SCALE
        detail = np.clip(self.network(pad(color, MARGIN, wrap))[edge:-edge, edge:-edge], 0, 1)
        detail = np.round(match_color(detail, color, MODEL_SCALE, wrap) * 255).astype(np.uint8)
        if is_intensity(pixels):
            return np.repeat(detail[..., 1:2], 4, axis=2)
        alpha = artwork.enlarge(np.repeat(pixels[..., 3:], 4, axis=2), MODEL_SCALE, wrap)[..., 3:]
        return np.concatenate([detail, alpha], axis=2)
