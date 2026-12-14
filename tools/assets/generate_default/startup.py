"""Generate the default theme's startup logo."""

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from generate_default.font_sources import font_source

TEXT = "Rynamix"
FONT_SIZE = 240
FONT_WEIGHT = 600
SUPERSAMPLE = 3
SLANT = math.tan(math.radians(12))
PADDING = 20
SHADOW_OFFSET = 6
SHADOW_ALPHA = .55
COLOR = (8, 40, 52)
SHADOW_COLOR = (26, 143, 163)


def _italic_mask(text, font_size, slant):
    font = ImageFont.truetype(str(font_source("Orbitron-Variable.ttf")), font_size * SUPERSAMPLE)
    font.set_variation_by_axes([FONT_WEIGHT])
    bbox = font.getbbox(text)
    pad = PADDING * SUPERSAMPLE
    width = bbox[2] - bbox[0] + pad * 2
    height = bbox[3] - bbox[1] + pad * 2
    upright = Image.new("L", (width, height), 0)
    draw = ImageDraw.Draw(upright)
    draw.text((pad - bbox[0], pad - bbox[1]), text, font=font, fill=255)
    skew = slant * height
    out_width = int(round(width + skew))
    sheared = upright.transform(
        (out_width, height), Image.Transform.AFFINE,
        (1, slant, -skew, 0, 1, 0), resample=Image.Resampling.BICUBIC)
    mask = np.asarray(sheared, dtype=np.float32) / 255
    ys, xs = np.nonzero(mask > .01)
    return mask[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def _shift(mask, dx, dy):
    out = np.zeros_like(mask)
    height, width = mask.shape
    src_y0 = max(0, -dy)
    src_y1 = min(height, height - dy)
    src_x0 = max(0, -dx)
    src_x1 = min(width, width - dx)
    dst_y0 = max(0, dy)
    dst_x0 = max(0, dx)
    out[dst_y0:dst_y0 + (src_y1 - src_y0), dst_x0:dst_x0 + (src_x1 - src_x0)] = (
        mask[src_y0:src_y1, src_x0:src_x1])
    return out


def _place(mask, canvas_size, offset):
    canvas = np.zeros(canvas_size, dtype=np.float32)
    x, y = offset
    h, w = mask.shape
    canvas[y:y + h, x:x + w] = mask
    return canvas


def startup_logo():
    mask = _italic_mask(TEXT, FONT_SIZE, SLANT)
    mask_h, mask_w = mask.shape
    pad = PADDING * SUPERSAMPLE
    extra = 8 * SUPERSAMPLE
    size = (mask_h + pad * 2 + extra, mask_w + pad * 2 + extra)
    ink = _place(mask, size, (pad, pad))
    shadow = _place(_shift(mask, SHADOW_OFFSET * SUPERSAMPLE, SHADOW_OFFSET * SUPERSAMPLE),
                    size, (pad, pad)) * SHADOW_ALPHA
    color = np.array(COLOR, dtype=np.float32) / 255
    shadow_color = np.array(SHADOW_COLOR, dtype=np.float32) / 255
    alpha = ink + shadow * (1 - ink)
    premultiplied = (color[None, None, :] * ink[..., None]
                     + shadow_color[None, None, :] * (shadow * (1 - ink))[..., None])

    out_w = int(round(size[1] / SUPERSAMPLE))
    out_h = int(round(size[0] / SUPERSAMPLE))

    def downsample(array):
        image = Image.fromarray(np.clip(array * 255, 0, 255).astype(np.uint8))
        return np.asarray(image.resize((out_w, out_h), Image.Resampling.LANCZOS),
                          dtype=np.float32) / 255

    small_alpha = downsample(alpha)
    rgb = np.stack([downsample(premultiplied[:, :, index]) for index in range(3)], axis=-1)
    rgb = np.where(small_alpha[..., None] > 1e-5,
                   rgb / np.maximum(small_alpha[..., None], 1e-5), 0)
    rgba = np.dstack([np.clip(rgb, 0, 1), np.clip(small_alpha, 0, 1)])
    return Image.fromarray(np.rint(rgba * 255).astype(np.uint8), "RGBA")


def prepare_startup(target):
    target.parent.mkdir(parents=True, exist_ok=True)
    startup_logo().save(target)
