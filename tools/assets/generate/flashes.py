"""Draw the default theme's hit flashes, with the origin on the judgment line."""

import json

import numpy as np
from PIL import Image

COLORS = {
    "perfect": (80, 229, 244),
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
    mixer = kind == "mixer"
    rise = np.clip(y / (height * pivot[1]), 0, 1)
    taper = .25 if mixer else 0
    edge_half = half * (1 - taper * rise)
    edge_outer = width / 2 * (1 - taper * rise)
    edge = np.clip((edge_outer - x) / np.maximum(edge_outer - edge_half, 1e-6), 0, 1)
    tail = np.clip(1 + y / (height * (1 - pivot[1])), 0, 1)

    # Every result shares this profile; only the tint below differs. The slow
    # falloff and dense alpha keep the color strong far up the playfield.
    wash = edge ** 2 * (1 - rise) ** 1.15 * tail ** 1.8
    rim = edge * np.exp(-np.abs(y) / 28)
    white = .38 * np.exp(-np.abs(y) / 13) * edge
    if mixer:
        # The rotated Mixer flash ends at a screen edge; fade both ends cleanly.
        fade = (1 - rise) * tail
        rim *= fade
        white *= fade
    alpha = .95 * wash + .65 * rim

    # The Mixer keeps only the tapered glow; ordinary flashes keep the bar.
    if not mixer:
        bar = (x < half * .96) & (np.abs(y) < 10)
        alpha[bar] = 1
        white[bar] = .9

    tint = np.array(COLORS[kind])
    rgb = tint + (255 - tint) * np.clip(white, 0, 1)[..., None]
    if kind == "miss":
        rgb[bar] = (7, 25, 35)
    rgba = np.dstack((rgb, np.clip(alpha, 0, 1) * 255))
    return Image.fromarray(np.rint(rgba).astype(np.uint8))


def prepare_flashes(source, outputs):
    from ..theme import check_relative_path, write_definition

    for kind, path in outputs.items():
        data = json.loads((source / f"{kind}.json").read_bytes())
        beam = data["layers"]["beam"]
        base_size = beam["size"]
        pivot = beam.get("pivot", [0.5, 0.5])
        ref_width = data.get("space", {}).get("referenceWidth")
        variants = data.get("variants", {})
        for name, relative in data["textures"].items():
            target = path.parent / check_relative_path(relative)
            target.parent.mkdir(parents=True, exist_ok=True)
            v_beam = variants.get(name, {}).get("layers", {}).get("beam", {})
            size = v_beam.get("size", base_size)
            span = size[0] * 2 / 3 if kind == "mixer" or ref_width is None else ref_width
            flash_image(name, size, pivot, span).save(target)
        write_definition(path, data)
