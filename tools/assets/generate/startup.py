"""Generate the default theme's startup logo and looping startup animation."""

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from .font_sources import font_source

TEXT = "Rynamix"
FONT_SIZE = 240
FONT_WEIGHT = 600
SUPERSAMPLE = 3
SLANT = math.tan(math.radians(12))
PADDING = 20
SHADOW_OFFSET = 6
SHADOW_ALPHA = .65
COLOR = (244, 253, 254)
SHADOW_COLOR = (36, 196, 216)

SCENE_BPM = 120
SCENE_DURATION = 8.0  # 16 beats at 120 BPM (0.5s per beat)
CYAN = "#24C4D8"
LIGHT = "#95EDEF"
WHITE = "#F4FDFE"
EMERALD = "#1DC48F"
CLEAR_ZONES = [
    [470, 350, 980, 260],  # logo clear zone
    [660, 760, 600, 85],   # prompt clear zone
]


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
    shift = SHADOW_OFFSET * SUPERSAMPLE
    extra = max(8 * SUPERSAMPLE, shift)
    size = (mask_h + pad * 2 + extra, mask_w + pad * 2 + extra)
    ink = _place(mask, size, (pad, pad))
    shadow = _place(mask, size, (pad + shift, pad + shift)) * SHADOW_ALPHA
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


def _save_alpha(path, alpha):
    a = np.clip(alpha, 0, 1)
    rgba = np.zeros((a.shape[0], a.shape[1], 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(a * 255).astype(np.uint8)
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(rgba, "RGBA").save(path)


def _write_scene_textures(directory):
    directory.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.full((4, 4, 4), 255, dtype=np.uint8), "RGBA").save(directory / "solid.png")

    size, border = 64, 8
    hollow = np.zeros((size, size), dtype=np.float32)
    hollow[4:size - 4, 4:size - 4] = 1
    hollow[4 + border:size - 4 - border, 4 + border:size - 4 - border] = 0
    _save_alpha(directory / "hollow.png", hollow)

    for stale_name in ("ticks.png", "glint.png"):
        stale = directory / stale_name
        if stale.is_file():
            stale.unlink()

    return {
        "solid": "textures/solid.png",
        "hollow": "textures/hollow.png",
    }


def startup_scene(atlas):
    """Build the default looping startup particle scene using unified semantic layers."""
    def pulse_scale(base_lo, base_hi, every, amp, *, duty=0.40, attack=0.35, stagger=2):
        pulse = {"every": every, "amp": amp, "duty": duty, "attack": attack, "stagger": stagger}
        return {
            "add": [
                {"ease": "smooth", "keys": [[0, base_lo], [0.5, base_hi], [1, base_lo]]},
                {"mul": [{"fadeIn": 0.16, "fadeOut": 0.2}, {"pulse": pulse}]},
            ],
        }

    def pulse_alpha(peak, every, amp, *, duty=0.40, attack=0.35, stagger=2):
        pulse = {"every": every, "amp": amp, "duty": duty, "attack": attack, "stagger": stagger}
        return {
            "mul": [
                {"fadeIn": 0.16, "fadeOut": 0.2, "peak": peak},
                {"add": [1, {"pulse": pulse}]},
            ],
        }

    return {
        "duration": SCENE_DURATION,
        "loop": True,
        "bpm": SCENE_BPM,
        "space": {"size": [1920, 1080]},
        "textures": atlas,
        "presets": {
            "ambient": {
                "type": "particles",
                "pos": [960, 540],
                "shape": {"type": "rect", "size": [1760, 920], "exclude": CLEAR_ZONES},
                "emit": {"prewarm": True},
                "angle": {"range": [0, 90]},
            },
            "beatBurst": {
                "type": "particles",
                "pos": [960, 540],
                "blend": "add",
                "shape": {"type": "rect", "size": [1680, 840], "exclude": CLEAR_ZONES},
                "emit": {"prewarm": True},
                "angle": {"range": [0, 45]},
            },
        },
        "layers": {
            "particle-deep": {
                "extends": "ambient",
                "order": 1,
                "texture": "hollow",
                "emit": {"rate": 1.5},
                "life": {"range": [5.8, 7.2]},
                "size": {"range": [28, 48]},
                "velocity": [
                    {"mul": [{"range": [-12, 12]}, {"wave": "sine", "period": "16b"}]},
                    {"range": [-14, -7]},
                ],
                "spin": {"range": [-8, 8]},
                "tint": {"between": [CYAN, LIGHT]},
                "sizeOverLife": pulse_scale(0.80, 1.05, "4b", 0.17, duty=0.42, attack=0.32, stagger=2),
                "alpha": pulse_alpha(0.18, "4b", 0.42, duty=0.42, attack=0.32, stagger=2),
            },
            "particle-dust": {
                "extends": "ambient",
                "order": 2,
                "texture": "solid",
                "emit": {"rate": 3.0},
                "life": {"range": [5.4, 7.0]},
                "size": {"range": [4.5, 8.0]},
                "angle": 0,
                "velocity": [{"range": [-4, 4]}, {"range": [-20, -11]}],
                "tint": {"between": [CYAN, WHITE]},
                "sizeOverLife": pulse_scale(0.70, 1.00, "2b", 0.18, stagger=4),
                "alpha": pulse_alpha(0.39, "2b", 0.22, stagger=4),
            },
            "particle-solid": {
                "extends": "ambient",
                "order": 3,
                "texture": "solid",
                "emit": {"rate": 3.0},
                "life": {"range": [5.5, 7.0]},
                "size": {"range": [8.5, 14.5]},
                "velocity": [
                    {"mul": [{"range": [-8, 8]}, {"wave": "sine", "period": "16b"}]},
                    {"range": [-28, -17]},
                ],
                "spin": {"range": [-9, 9]},
                "tint": {"between": [CYAN, EMERALD]},
                "sizeOverLife": pulse_scale(0.75, 1.00, "2b", 0.30, stagger=2),
                "alpha": pulse_alpha(0.52, "2b", 0.35, stagger=2),
            },
            "particle-hollow": {
                "extends": "ambient",
                "order": 4,
                "texture": "hollow",
                "emit": {"rate": 2.25},
                "life": {"range": [5.6, 7.1]},
                "size": {"range": [15, 26]},
                "velocity": [{"range": [-5, 5]}, {"range": [-21, -10]}],
                "spin": {"range": [-12, 12]},
                "tint": {"between": [CYAN, LIGHT]},
                "sizeOverLife": pulse_scale(0.78, 1.05, "2b", 0.22, stagger=2),
                "alpha": pulse_alpha(0.44, "2b", 0.28, stagger=2),
            },
            "beat-sparks": {
                "extends": "beatBurst",
                "order": 5,
                "texture": "solid",
                "emit": {"onBeat": "1b", "burst": 1},
                "life": 0.9,
                "size": {"range": [9, 14]},
                "velocity": [{"range": [-30, 30]}, {"range": [-140, -80]}],
                "spin": {"range": [-55, 55]},
                "tint": {"between": [CYAN, WHITE]},
                "sizeOverLife": {"ease": "smooth", "keys": [[0, 0.25], [0.1, 1.35], [1, 0.4]]},
                "alpha": {"ease": "smooth", "keys": [[0, 0], [0.1, 0.8], [1, 0]]},
            },
            "beat-rings": {
                "extends": "beatBurst",
                "order": 5,
                "texture": "hollow",
                "emit": {"onBeat": "2b", "burst": 1},
                "life": 1.2,
                "size": {"range": [20, 28]},
                "velocity": [{"range": [-14, 14]}, {"range": [-50, -22]}],
                "spin": {"range": [-30, 30]},
                "tint": {"between": [CYAN, WHITE]},
                "sizeOverLife": {"ease": "smooth", "keys": [[0, 0.45], [0.1, 1.55], [1, 2.25]]},
                "alpha": {"ease": "smooth", "keys": [[0, 0], [0.1, 0.68], [1, 0]]},
            },
        },
    }


def prepare_startup(target):
    target.parent.mkdir(parents=True, exist_ok=True)
    startup_logo().save(target)


def prepare_startup_animation(target):
    from ..theme import write_definition

    atlas = _write_scene_textures(target.parent / "textures")
    write_definition(target, startup_scene(atlas))
