"""Generate the default theme's grade badges and badge backgrounds."""

import json
import math
import random
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import distance_transform_edt

GRADES = "OYXSABCDEF"
BADGE_SIZE = 512
BADGE_SCALE = 2
BADGE_HEIGHT = 300.0
BADGE_THICKNESS = 48.0
BADGE_SLANT = math.tan(math.radians(12))
BADGE_FILL = (240 / 255, 250 / 255, 252 / 255)
BADGE_FILL_FAILED = (.02, .02, .025)
BADGE_PALETTE = {
    "O": ((.55, .52, .80), (.17, .16, .30)),
    "Y": ((.78, .72, .42), (.36, .32, .16)),
    "X": ((.80, .48, .34), (.38, .20, .14)),
    "S": ((.80, .66, .38), (.38, .30, .15)),
    "A": ((.47, .70, .52), (.20, .34, .24)),
    "B": ((.43, .72, .72), (.18, .33, .34)),
    "C": ((.48, .65, .80), (.20, .30, .40)),
    "D": ((.46, .52, .76), (.19, .22, .38)),
    "E": ((.72, .50, .72), (.32, .20, .34)),
    "F": ((.62, .15, .19), (.24, .05, .08)),
}
OMEGA_STRETCH = 1.28
OMEGA_SHIFT = -16.0
OMEGA_OUTLINE = [
    (0.0, (.30, .78, .82)),
    (0.25, (.36, .60, .86)),
    (0.50, (.58, .48, .86)),
    (0.75, (.82, .46, .68)),
    (1.0, (.88, .66, .40)),
]
PERIOD = 4.0
TIERS = {
    "S": {"count": 3, "solid": (5, 9), "hollow": (9, 12), "alpha": (.40, .60),
          "hollow_ratio": .25, "seed": 11},
    "X": {"count": 5, "solid": (5, 10), "hollow": (10, 13), "alpha": (.48, .70),
          "hollow_ratio": .30, "seed": 17},
    "Y": {"count": 8, "solid": (6, 11), "hollow": (10, 14), "alpha": (.58, .80),
          "hollow_ratio": .33, "seed": 23},
    "O": {"count": 11, "solid": (6, 12), "hollow": (11, 15), "alpha": (.68, .90),
          "hollow_ratio": .35, "seed": 31},
}
BASE_SIZE = {"min": 840.0, "max": 1000.0}
TIER_PROFILES = {
    "S": {"emission": 5 / PERIOD},
    "X": {"emission": 6 / PERIOD, "size": {"min": 850.0, "max": 1010.0},
          "alpha": (.50, .41)},
    "Y": {"emission": 7 / PERIOD, "size": {"min": 860.0, "max": 1020.0},
          "alpha": (.52, .42)},
    "O": {"emission": 8 / PERIOD, "size": {"min": 870.0, "max": 1030.0},
          "alpha": (.54, .44)},
}


def _save_alpha(path, alpha):
    a = np.clip(alpha, 0, 1)
    rgba = np.zeros((a.shape[0], a.shape[1], 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(a * 255).astype(np.uint8)
    Image.fromarray(rgba, "RGBA").save(path)


def halo_texture(tier=None):
    size = 768
    supersample = 2
    big = size * supersample
    center = big // 2
    crisp = Image.new("L", (big, big), 0)
    draw = ImageDraw.Draw(crisp)

    def outline(half, width, alpha):
        stroke = max(1, int(round(width * supersample)))
        x0 = center - int(round(half * supersample))
        y0 = center - int(round(half * supersample))
        x1 = center + int(round(half * supersample))
        y1 = center + int(round(half * supersample))
        draw.rectangle((x0, y0, x1, y1), outline=int(round(alpha * 255)), width=stroke)

    outer = 296
    outline(outer, 2.0, .78)
    outline(240, 1.5, .20)
    block = 14
    for sx in (-1, 1):
        for sy in (-1, 1):
            x = center + sx * outer * supersample
            y = center + sy * outer * supersample
            half = block * supersample // 2
            draw.rectangle((x - half, y - half, x + half - 1, y + half - 1), fill=255)
    crisp_small = np.asarray(crisp.resize((size, size), Image.Resampling.LANCZOS),
                             dtype=np.float32) / 255

    if tier:
        config = TIERS[tier]
        rng = random.Random(config["seed"])
        motes = Image.new("L", (size, size), 0)
        mote_draw = ImageDraw.Draw(motes)
        for index in range(config["count"]):
            angle = (index * 360 / config["count"] + rng.uniform(-10, 10) + 15) % 360
            radius = rng.uniform(252, 342)
            hollow = rng.random() < config["hollow_ratio"]
            extent = rng.uniform(*(config["hollow"] if hollow else config["solid"]))
            alpha = rng.uniform(*config["alpha"])
            radians = math.radians(angle)
            cx = size / 2 + math.cos(radians) * radius
            cy = size / 2 + math.sin(radians) * radius
            x0 = round(cx - extent / 2)
            y0 = round(cy - extent / 2)
            x1 = x0 + round(extent) - 1
            y1 = y0 + round(extent) - 1
            value = int(round(alpha * 255))
            if hollow:
                border = max(2, round(extent * .26))
                mote_draw.rectangle((x0, y0, x1, y1), outline=value, width=border)
            else:
                mote_draw.rectangle((x0, y0, x1, y1), fill=value)
        mote_small = np.asarray(motes.filter(ImageFilter.GaussianBlur(.35)),
                                dtype=np.float32) / 255
        crisp_small = np.maximum(crisp_small, mote_small)

    y, x = np.mgrid[0:size, 0:size]
    nx = (x + .5) / size * 2 - 1
    ny = (y + .5) / size * 2 - 1
    q = np.maximum(np.abs(nx), np.abs(ny))
    aura = np.exp(-((q / .58) ** 4)) * .085
    aura *= np.clip((.90 - q) / .24, 0, 1)
    alpha = np.clip(np.maximum(crisp_small, aura), 0, 1)
    rgba = np.zeros((size, size, 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(alpha * 255).astype(np.uint8)
    return Image.fromarray(rgba, "RGBA")


def _rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def _tri(a, b, c):
    return [a, b, c]


def _corner_cut(poly, index, dist):
    count = len(poly)
    point = poly[index]
    prev = poly[(index - 1) % count]
    nxt = poly[(index + 1) % count]

    def along(other):
        dx, dy = other[0] - point[0], other[1] - point[1]
        length = math.hypot(dx, dy)
        t = min(dist / length, .45)
        return (point[0] + dx * t, point[1] + dy * t)

    return [point, along(prev), along(nxt)]


def _glyph_shapes(symbol):
    height = BADGE_HEIGHT
    thickness = BADGE_THICKNESS
    mid = height / 2
    mid_top = mid - thickness / 2
    mid_bot = mid + thickness / 2
    if symbol == "E":
        uw = 205
        pos = [
            _rect(0, 0, thickness, height),
            _rect(0, 0, uw, thickness),
            _rect(0, mid_top, 162, mid_bot),
            _rect(0, height - thickness, uw, height),
        ]
        cuts = [
            _tri((uw - 26, 0), (uw, 0), (uw, thickness)),
            _tri((uw, height), (uw - 26, height), (uw, height - thickness)),
            _tri((142, mid_top), (162, mid_top), (162, mid_bot)),
        ]
        return pos, cuts
    if symbol == "F":
        uw = 195
        pos = [
            _rect(0, 0, thickness, height),
            _rect(0, 0, uw, thickness),
            _rect(0, mid_top, 152, mid_bot),
        ]
        cuts = [
            _tri((uw - 26, 0), (uw, 0), (uw, thickness)),
            _tri((132, mid_top), (152, mid_top), (152, mid_bot)),
        ]
        return pos, cuts
    if symbol == "C":
        uw = 210
        pos = [
            _rect(0, 0, thickness, height),
            _rect(0, 0, uw, thickness),
            _rect(0, height - thickness, uw, height),
        ]
        cuts = [
            _tri((uw - 30, 0), (uw, 0), (uw, thickness)),
            _tri((uw, height), (uw - 30, height), (uw, height - thickness)),
        ]
        return pos, cuts
    if symbol == "D":
        uw = 225
        ch = 54
        chi = 28
        pos = [[(0, 0), (uw - ch, 0), (uw, ch), (uw, height - ch),
                (uw - ch, height), (0, height)]]
        cuts = [
            [(thickness, thickness), (uw - thickness - chi, thickness),
             (uw - thickness, thickness + chi),
             (uw - thickness, height - thickness - chi),
             (uw - thickness - chi, height - thickness),
             (thickness, height - thickness)],
        ]
        return pos, cuts
    if symbol == "B":
        uw = 220
        upper = uw - 30
        pos = [
            _rect(0, 0, thickness, height),
            _rect(0, 0, upper, thickness),
            _rect(upper - thickness, 0, upper, mid_top),
            _rect(0, mid_top, uw, mid_bot),
            _rect(uw - thickness, mid_top, uw, height),
            _rect(0, height - thickness, uw, height),
        ]
        cuts = [
            _tri((upper - 24, 0), (upper, 0), (upper, 24)),
        ]
        return pos, cuts
    if symbol == "S":
        uw = 215
        pos = [
            _rect(0, 0, uw, thickness),
            _rect(0, 0, thickness, mid_bot),
            _rect(0, mid_top, uw, mid_bot),
            _rect(uw - thickness, mid_top, uw, height),
            _rect(0, height - thickness, uw, height),
        ]
        cuts = [
            _tri((uw - 30, 0), (uw, 0), (uw, thickness)),
            _tri((0, height - thickness), (0, height), (30, height)),
        ]
        return pos, cuts
    if symbol == "A":
        uw = 250
        leg = 58
        left_top = 93
        pos = [
            [(left_top, 0), (left_top + leg, 0), (leg, height), (0, height)],
            [(uw - left_top - leg, 0), (uw - left_top, 0),
             (uw, height), (uw - leg, height)],
            _rect(74, 176, 176, 224),
        ]
        return pos, []
    if symbol == "X":
        uw = 220
        tw = 64
        q1 = [(0, 0), (tw, 0), (uw, height), (uw - tw, height)]
        q2 = [(uw - tw, 0), (uw, 0), (tw, height), (0, height)]
        cuts = [
            _corner_cut(q1, 0, 22),
            _corner_cut(q1, 2, 22),
            _corner_cut(q2, 1, 22),
            _corner_cut(q2, 3, 22),
        ]
        return [q1, q2], cuts
    if symbol == "O":
        aw = 200
        foot = 34
        outer_ch = 38
        inner_ch = 20
        pos = [
            [(outer_ch, 0), (aw - outer_ch, 0), (aw, outer_ch), (aw, height),
             (0, height), (0, outer_ch)],
            [(-foot + 12, height - thickness), (thickness, height - thickness),
             (thickness, height), (-foot, height)],
            [(aw - thickness, height - thickness),
             (aw + foot - 12, height - thickness),
             (aw + foot, height), (aw - thickness, height)],
        ]
        cuts = [
            [(thickness + inner_ch, thickness), (aw - thickness - inner_ch, thickness),
             (aw - thickness, thickness + inner_ch),
             (aw - thickness, height + 20), (thickness, height + 20),
             (thickness, thickness + inner_ch)],
        ]
        return pos, cuts
    if symbol == "Y":
        uw = 220
        u_bottom = 228
        stem_x0 = uw / 2 - thickness / 2
        stem_x1 = stem_x0 + thickness
        pos = [
            _rect(0, 0, thickness, u_bottom),
            _rect(uw - thickness, 0, uw, u_bottom),
            _rect(0, u_bottom - thickness, uw, u_bottom),
            _rect(stem_x0, 0, stem_x1, height),
            _rect(uw / 2 - 44, height - 24, uw / 2 + 44, height),
        ]
        cuts = [
            _tri((0, 0), (24, 0), (0, 24)),
            _tri((uw, 0), (uw - 24, 0), (uw, 24)),
        ]
        return pos, cuts
    raise ValueError(symbol)


def _glyph_mask(symbol):
    pos, cuts = _glyph_shapes(symbol)
    height = BADGE_HEIGHT
    pre_points = [point for poly in pos for point in poly]
    center_x = (min(x for x, _ in pre_points) + max(x for x, _ in pre_points)) / 2
    stretch = OMEGA_STRETCH if symbol == "O" else 1.0

    def shear(x, y):
        x = center_x + (x - center_x) * stretch
        return (x + BADGE_SLANT * (height / 2 - y), y)

    pos_sheared = [[shear(x, y) for x, y in poly] for poly in pos]
    cuts_sheared = [[shear(x, y) for x, y in poly] for poly in cuts]
    all_points = [point for poly in pos_sheared for point in poly]
    min_x = min(x for x, _ in all_points)
    max_x = max(x for x, _ in all_points)
    min_y = min(y for _, y in all_points)
    max_y = max(y for _, y in all_points)
    cx = (min_x + max_x) / 2
    cy = (min_y + max_y) / 2
    size = BADGE_SIZE * BADGE_SCALE
    canvas = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(canvas)
    offset_x = (OMEGA_SHIFT if symbol == "O" else 0.0) * BADGE_SCALE

    def project(poly):
        return [((x - cx) * BADGE_SCALE + size / 2 + offset_x,
                 (y - cy) * BADGE_SCALE + size / 2) for x, y in poly]

    for poly in pos_sheared:
        draw.polygon(project(poly), fill=255)

    for poly in cuts_sheared:
        points = project(poly)
        draw.polygon(points, fill=0)
        # Clear antialiased slivers left along cut edges before outline dilation.
        draw.line(points + [points[0]], fill=0, width=4)

    return np.asarray(canvas, dtype=np.float32) / 255


def _shift_mask(mask, dx, dy):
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


def _blur_mask(mask, radius):
    image = Image.fromarray(np.rint(np.clip(mask, 0, 1) * 255).astype(np.uint8), "L")
    image = image.filter(ImageFilter.GaussianBlur(radius))
    return np.asarray(image, dtype=np.float32) / 255


def _outline_gradient(symbol, accent, size, binary):
    accent = np.array(accent, dtype=np.float32)
    top = accent * .82 + .18
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    t = np.clip((yy / (size - 1) + xx / (size - 1)) / 2, 0, 1)[..., None]
    if symbol != "O":
        return top * (1 - t) + accent * t
    ys, xs = np.nonzero(binary)
    x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
    local = np.clip(((xx - x0) / max(x1 - x0, 1)
                     + (yy - y0) / max(y1 - y0, 1)) / 2, 0, 1)
    colors = np.zeros((size, size, 3), dtype=np.float32)
    for (start, c0), (end, c1) in zip(OMEGA_OUTLINE, OMEGA_OUTLINE[1:]):
        weight = np.clip((local - start) / (end - start), 0, 1)[..., None]
        inside = ((local >= start) & (local <= end))[..., None]
        segment = (np.array(c0, dtype=np.float32) * (1 - weight)
                   + np.array(c1, dtype=np.float32) * weight)
        colors = np.where(inside, segment, colors)
    return colors


def badge_texture(symbol):
    size = BADGE_SIZE * BADGE_SCALE
    glyph = _glyph_mask(symbol)
    binary = glyph > .5
    distance = distance_transform_edt(~binary)
    outline = (distance <= 8 * BADGE_SCALE).astype(np.float32)
    accent, shadow = BADGE_PALETTE[symbol]
    accent = np.array(accent, dtype=np.float32)
    shadow = np.array(shadow, dtype=np.float32)
    outline_rgb = _outline_gradient(symbol, accent, size, binary)
    offset = 9 * BADGE_SCALE
    shadow_mask = _shift_mask(outline, offset, offset) * .92
    glow_mask = _blur_mask(outline, 10 * BADGE_SCALE) * .30

    premultiplied = np.zeros((size, size, 3), dtype=np.float32)
    alpha = np.zeros((size, size), dtype=np.float32)

    def over(rgb, coverage):
        nonlocal premultiplied, alpha
        c3 = coverage[..., None]
        premultiplied = rgb * c3 + premultiplied * (1 - c3)
        alpha = coverage + alpha * (1 - coverage)

    over(accent[None, None, :], glow_mask)
    over(shadow[None, None, :], shadow_mask)
    over(outline_rgb, outline)
    fill = BADGE_FILL_FAILED if symbol == "F" else BADGE_FILL
    over(np.array(fill, dtype=np.float32)[None, None, :], glyph)

    def downsample(channel):
        image = Image.fromarray(np.clip(channel * 255, 0, 255).astype(np.uint8))
        image = image.resize((BADGE_SIZE, BADGE_SIZE), Image.Resampling.LANCZOS)
        return np.asarray(image, dtype=np.float32) / 255

    small_premultiplied = np.stack([downsample(premultiplied[:, :, i])
                                    for i in range(3)], axis=-1)
    small_alpha = downsample(alpha)
    rgb = np.where(small_alpha[..., None] > 1e-5,
                   small_premultiplied / np.maximum(small_alpha[..., None], 1e-5), 0)
    rgba = np.dstack([np.clip(rgb, 0, 1), np.clip(small_alpha, 0, 1)])
    return Image.fromarray(np.rint(rgba * 255).astype(np.uint8), "RGBA")


def _color(values):
    return [float(values[0]), float(values[1]), float(values[2]), 1.0]


def _common_definition():
    return {
        "textures": {"particle": "textures/halo.png"},
        "duration": 1,
        "tracks": {
            "life": 2.2,
            "speed": 0.0,
            "size": dict(BASE_SIZE),
            "rotation": {"min": 0.0, "max": 2 * math.pi},
            "magnitude": 1.0,
            "velocity.x": 0.0, "limit.x": 1.0,
            "velocity.y": 0.0, "limit.y": 1.0,
            "velocity.z": 0.0, "limit.z": 1.0,
            "sizeScale": {"interpolation": "smoothStep",
                          "keys": [[0, .80], [.45, .99], [1, 1.08]]},
            "spin": {"min": -.14, "max": .14},
            "color.r": {"keys": [[0, 1], [1, 1]]},
            "color.g": {"keys": [[0, 1], [1, 1]]},
            "color.b": {"keys": [[0, 1], [1, 1]]},
            "color.a": {"interpolation": "smoothStep",
                        "keys": [[0, 0], [.18, .48], [.55, .40], [1, 0]]},
        },
        "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1]},
        "shape": [1, 1, 1],
        "emission": 5 / PERIOD,
        "startColor": [1.0, 1.0, 1.0, 1.0],
        "startColorMinimum": [1.0, 1.0, 1.0, 1.0],
        "velocityEnabled": False,
        "worldVelocity": False,
        "limitEnabled": False,
        "separateLimit": False,
        "dampen": 1.0,
        "referenceSize": 540,
        "glowOffset": [0, 0],
        "glowScale": .8,
        "textWhiteMix": .55,
        "prewarm": True,
        "blend": "add",
    }


GRADE_COLORS = {
    "A": {"min": [0.0, 1.0, 0.0],
          "max": [0.10588235408067703, 0.7137255072593689, 0.0]},
    "B": {"min": [0.0, 1.0, 0.0],
          "max": [0.04313725605607033, 0.8392156958580017, 1.0]},
    "C": {"min": [0.47843137383461, 1.0, 0.9137254953384399],
          "max": [0.04313725605607033, 0.4470588266849518, 1.0]},
    "D": {"min": [0.0, 0.33725491166114807, 1.0],
          "max": [0.0, 0.09019608050584793, 1.0]},
    "E": {"min": [0.8196078538894653, 0.0, 1.0],
          "max": [1.0, 0.0, 0.686274528503418]},
    "F": {"min": [0.0, 0.0, 0.0],
          "max": [1.0, 0.04313725605607033, 0.04313725605607033]},
    "S": {"min": [0.8941176533699036, 1.0, 0.22745098173618317],
          "max": [1.0, 0.6980392336845398, 0.04313725605607033]},
    "X": {"min": [1.0, 0.0, 0.0],
          "max": [1.0, 0.3921568691730499, 0.0]},
    "Y": {"min": [1.0, 1.0, 1.0],
          "max": [1.0, 0.9725490212440491, 0.0]},
}


def prepare_grades(outputs):
    from ..theme import write_definition

    base = next(iter(outputs.values())).parent
    if any(path.parent != base for path in outputs.values()):
        raise ValueError("Grade outputs must share a directory")
    textures = base / "textures"
    textures.mkdir(parents=True, exist_ok=True)

    halo_texture().save(textures / "halo.png")
    for tier in TIERS:
        halo_texture(tier).save(textures / f"halo-{tier.lower()}.png")

    for symbol in GRADES:
        badge_texture(symbol).save(textures / f"{symbol}.png")

    write_definition(base / "_common.json", _common_definition())
    for symbol in GRADES:
        data = {"_base": "_common.json",
                "textures": {"badge": f"textures/{symbol}.png"}}
        if symbol == "O":
            data["startColor"] = [1.0, 1.0, 1.0, 1.0]
            data["startColorMinimum"] = [1.0, 1.0, 1.0, 1.0]
        else:
            data["startColor"] = _color(GRADE_COLORS[symbol]["max"])
            data["startColorMinimum"] = _color(GRADE_COLORS[symbol]["min"])
        if symbol in TIER_PROFILES:
            profile = TIER_PROFILES[symbol]
            data.setdefault("tracks", {})["size"] = dict(profile.get("size", BASE_SIZE))
            data["emission"] = profile["emission"]
            if symbol in TIERS:
                data.setdefault("textures", {})["particle"] = (
                    f"textures/halo-{symbol.lower()}.png")
            if "alpha" in profile:
                peak, mid = profile["alpha"]
                data["tracks"]["color.a"] = {
                    "interpolation": "smoothStep",
                    "keys": [[0, 0], [.18, peak], [.55, mid], [1, 0]],
                }
        write_definition(outputs[symbol], data)

    stale = textures / "light.png"
    if stale.is_file():
        stale.unlink()
