"""Enlarge low-resolution artwork with clean contours instead of blur or blocks."""
import numpy as np
from PIL import Image
from scipy import ndimage

SOFTEN = 0.42
CONTRAST = 3.4


def premultiply(pixels):
    values = pixels.astype(np.float32) / 255
    values[..., :3] *= values[..., 3:]
    return values


def unpremultiply(values):
    alpha = values[..., 3:]
    color = np.where(alpha > 1e-3, values[..., :3] / np.maximum(alpha, 1e-3), 0)
    return np.clip(np.round(np.concatenate([color, alpha], axis=2) * 255), 0, 255).astype(np.uint8)


def resize(plane, scale, method=Image.Resampling.BICUBIC):
    height, width = plane.shape
    return np.asarray(Image.fromarray(plane.astype(np.float32)).resize((width * scale, height * scale), method))


def enlarge(pixels, scale, wrap=(False, False)):
    """Upscale by pushing each soft edge back to the two shades it runs between."""
    values = premultiply(pixels)
    margin = 4
    for axis, wrapped in ((0, wrap[1]), (1, wrap[0])):
        widths = [(0, 0)] * 3
        widths[axis] = (margin, margin)
        values = np.pad(values, widths, mode="wrap" if wrapped else "edge")
    planes = []
    for channel in range(4):
        plane = values[..., channel]
        soft = resize(ndimage.gaussian_filter(plane, SOFTEN), scale)
        low = resize(ndimage.minimum_filter(plane, 3), scale, Image.Resampling.BILINEAR)
        high = resize(ndimage.maximum_filter(plane, 3), scale, Image.Resampling.BILINEAR)
        middle, reach = (low + high) / 2, np.maximum(high - low, 1e-4) / 2
        steep = np.tanh((soft - middle) / reach * CONTRAST) / np.tanh(CONTRAST)
        planes.append(np.clip(middle + reach * steep, 0, 1))
    result = np.stack(planes, axis=2)[margin * scale:-margin * scale, margin * scale:-margin * scale]
    result[..., :3] = np.minimum(result[..., :3], result[..., 3:])
    return unpremultiply(result)
