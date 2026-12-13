"""Draw the default theme's hit flashes, with the origin on the judgment line."""

import numpy as np
from PIL import Image

COLORS = {
    "perfect": (255, 198, 76),
    "good": (88, 238, 160),
    "miss": (255, 79, 109),
    "mixer": (80, 229, 244),
}


def flash_image(kind, size, pivot, span):
    width, height = size
    # Local x is distance from the center, y points back into the playfield.
    x = np.abs(np.arange(width) + .5 - width * pivot[0])
    y = (height * pivot[1] - np.arange(height) - .5)[:, None]
    half = span / 2
    across = x / half
    rise = np.clip(y / (height * pivot[1]), 0, 1)
    edge = np.clip((width / 2 - x) / (width / 2 - half), 0, 1)
    tail = np.clip(1 + y / (height * (1 - pivot[1])), 0, 1)
    mixer = kind == "mixer"
    miss = kind == "miss"

    # A continuous band across the note, fading away from the judgment line.
    # The longer falloff on hits keeps the upper part of the flash visible.
    wash = edge ** 2 * (1 - rise) ** (2.2 if miss else 1.8) * tail ** 3
    rim = edge * np.exp(-np.abs(y) / 18)
    alpha = (.68 if miss else .82) * wash + .52 * rim
    white = .86 * np.exp(-np.abs(y) / 11) * edge

    bar = (across < .96) & (np.abs(y) < 10)
    if miss:
        # Only a miss breaks the band at the center.
        alpha *= np.clip((across - .10) * 6, 0, 1)
        white *= .32
        bar &= across > .17
    alpha[bar] = .98

    # Paired right-angle corners frame the hit. They move with the bar as
    # scaleX opens the flash, without adding another sprite or draw call.
    offset = x - half
    top = 62 if mixer else 28
    corner = ((offset >= 0) & (offset < 5) & (y >= -6) & (y < top))
    corner |= ((offset >= -16) & (offset < 5) & (y >= top - 4) & (y < top))
    alpha[corner] = 1
    white[corner] = .28 if miss else .92

    tint = np.array(COLORS[kind])
    rgb = tint + (255 - tint) * np.clip(white, 0, 1)[..., None]
    rgba = np.dstack((rgb, np.clip(alpha, 0, 1) * 255))
    return Image.fromarray(np.rint(rgba).astype(np.uint8))
