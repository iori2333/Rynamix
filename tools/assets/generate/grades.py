"""Generate the default theme's grade badges and badge backgrounds."""

import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

GRADES = "OYXSABCDEF"
BADGE_SIZE = 512
BADGE_SCALE = 2
BADGE_HEIGHT = 290.0
BADGE_THICKNESS = 46.0
BADGE_SLANT = math.tan(math.radians(12))
BADGE_EXTRUDE = 12
BADGE_FILL = (244 / 255, 253 / 255, 254 / 255)
BADGE_FILL_FAILED = (24 / 255, 28 / 255, 36 / 255)
BADGE_PALETTE = {
    "O": ((.38, .82, .90), (.18, .36, .48)),
    "Y": ((.95, .86, .48), (.46, .39, .16)),
    "X": ((.95, .52, .34), (.46, .21, .12)),
    "S": ((.95, .74, .36), (.46, .33, .14)),
    "A": ((.36, .84, .58), (.15, .38, .25)),
    "B": ((.24, .79, .86), (.10, .36, .42)),
    "C": ((.38, .68, .92), (.16, .32, .48)),
    "D": ((.46, .54, .88), (.20, .24, .46)),
    "E": ((.80, .48, .84), (.38, .20, .42)),
    "F": ((.94, .29, .41), (.44, .10, .16)),
}
OMEGA_OUTLINE = [
    (0.00, (.22, .82, .88)),
    (0.35, (.44, .64, .94)),
    (0.70, (.80, .50, .86)),
    (1.00, (.96, .74, .44)),
]
PERIOD = 6.0
BASE_SIZE = {"min": 820.0, "max": 950.0}
TIER_PROFILES = {
    "F": {
        "emission": 2 / PERIOD, "life": 4.8, "size": {"min": 760.0, "max": 840.0},
        "spin": {"min": -.01, "max": .01},
        "sizeScale": [[0, .96], [.50, .92], [1, .86]],
        "alpha": [[0, 0], [.25, .42], [.65, .30], [1, 0]],
        "motes": None,
    },
    "E": {
        "emission": 3 / PERIOD, "life": 4.4, "size": {"min": 790.0, "max": 900.0},
        "spin": {"min": -.03, "max": .03},
        "sizeScale": [[0, .88], [.50, .96], [1, 1.00]],
        "alpha": [[0, 0], [.22, .38], [.60, .30], [1, 0]],
        "motes": {"emission": 12 / PERIOD, "speed": {"min": 18.0, "max": 36.0},
                  "magnitude": [[0, 48.0], [.55, 22.0], [1, 8.0]]},
    },
    "D": {
        "emission": 3 / PERIOD, "life": 4.4, "size": {"min": 790.0, "max": 900.0},
        "spin": {"min": -.03, "max": .03},
        "sizeScale": [[0, .88], [.50, .96], [1, 1.00]],
        "alpha": [[0, 0], [.22, .38], [.60, .30], [1, 0]],
        "motes": {"emission": 12 / PERIOD, "speed": {"min": 18.0, "max": 36.0},
                  "magnitude": [[0, 48.0], [.55, 22.0], [1, 8.0]]},
    },
    "A": {
        "emission": 4 / PERIOD, "life": 4.0, "size": {"min": 840.0, "max": 980.0},
        "spin": {"min": -.06, "max": .06},
        "sizeScale": [[0, .78], [.48, 1.00], [1, 1.10]],
        "alpha": [[0, 0], [.18, .48], [.55, .38], [1, 0]],
        "motes": {"emission": 36 / PERIOD, "speed": {"min": 38.0, "max": 72.0},
                  "magnitude": [[0, 88.0], [.50, 34.0], [1, 12.0]]},
    },
    "S": {
        "emission": 5 / PERIOD, "life": 3.8, "size": {"min": 860.0, "max": 1020.0},
        "spin": {"min": -.08, "max": .08},
        "sizeScale": [[0, .72], [.45, 1.02], [1, 1.14]],
        "alpha": [[0, 0], [.16, .54], [.55, .42], [1, 0]],
        "motes": {"emission": 48 / PERIOD, "speed": {"min": 52.0, "max": 96.0},
                  "magnitude": [[0, 110.0], [.48, 42.0], [1, 16.0]]},
    },
    "X": {
        "emission": 5 / PERIOD, "life": 3.7, "size": {"min": 880.0, "max": 1060.0},
        "spin": {"min": -.09, "max": .09},
        "sizeScale": [[0, .66], [.42, 1.04], [1, 1.20]],
        "alpha": [[0, 0], [.15, .62], [.52, .48], [1, 0]],
        "motes": {"emission": 66 / PERIOD, "speed": {"min": 78.0, "max": 140.0},
                  "size": {"min": 22.0, "max": 42.0},
                  "magnitude": [[0, 155.0], [.45, 58.0], [1, 22.0]]},
    },
    "Y": {
        "emission": 6 / PERIOD, "life": 3.6, "size": {"min": 900.0, "max": 1100.0},
        "spin": {"min": -.10, "max": .10},
        "sizeScale": [[0, .62], [.40, 1.05], [1, 1.24]],
        "alpha": [[0, 0], [.14, .60], [.52, .46], [1, 0]],
        "motes": {"emission": 84 / PERIOD, "speed": {"min": 95.0, "max": 168.0},
                  "size": {"min": 22.0, "max": 44.0},
                  "magnitude": [[0, 185.0], [.42, 68.0], [1, 26.0]]},
    },
    "O": {
        "emission": 6 / PERIOD, "life": 3.6, "size": {"min": 920.0, "max": 1140.0},
        "spin": {"min": -.11, "max": .11},
        "sizeScale": [[0, .58], [.38, 1.06], [1, 1.28]],
        "alpha": [[0, 0], [.14, .64], [.50, .50], [1, 0]],
        "color": {
            "r": [[0, .42], [.35, .60], [.70, .96], [1, 1.00]],
            "g": [[0, .92], [.35, .66], [.70, .60], [1, .84]],
            "b": [[0, 1.00], [.35, 1.00], [.70, .88], [1, .50]],
        },
        "motes": {"emission": 108 / PERIOD, "speed": {"min": 110.0, "max": 195.0},
                  "size": {"min": 22.0, "max": 46.0},
                  "magnitude": [[0, 210.0], [.40, 76.0], [1, 30.0]]},
    },
}


def _save_alpha(path, alpha):
    a = np.clip(alpha, 0, 1)
    rgba = np.zeros((a.shape[0], a.shape[1], 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(a * 255).astype(np.uint8)
    Image.fromarray(rgba, "RGBA").save(path)


def halo_texture():
    """Single unified hard-edged square frame shared across all grades."""
    size = 768
    supersample = 2
    big = size * supersample
    center = big // 2
    crisp = Image.new("L", (big, big), 0)
    draw = ImageDraw.Draw(crisp)

    outer = 294
    stroke = max(1, int(round(2.0 * supersample)))
    extent = int(round(outer * supersample))
    draw.rectangle((center - extent, center - extent,
                    center + extent, center + extent),
                   outline=int(round(.80 * 255)), width=stroke)
    half_b = 12 * supersample // 2
    for sx in (-1, 1):
        for sy in (-1, 1):
            x = center + sx * extent
            y = center + sy * extent
            draw.rectangle((x - half_b, y - half_b,
                            x + half_b - 1, y + half_b - 1), fill=255)

    crisp_small = np.asarray(crisp.resize((size, size), Image.Resampling.LANCZOS),
                             dtype=np.float32) / 255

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


def mote_texture():
    """Soft-edged geometric square particle sprite shared by mote emitters."""
    size = 64
    canvas = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(canvas)
    half = 17
    center = size // 2
    draw.rectangle((center - half, center - half,
                    center + half - 1, center + half - 1), fill=255)
    soft = np.asarray(canvas.filter(ImageFilter.GaussianBlur(3.2)),
                      dtype=np.float32) / 255.0
    peak = float(soft.max())
    if peak > 0:
        soft /= peak
    y, x = np.mgrid[0:size, 0:size]
    edge = np.minimum(np.minimum(x, size - 1 - x), np.minimum(y, size - 1 - y))
    soft *= np.clip(edge / 3.0, 0.0, 1.0)
    rgba = np.zeros((size, size, 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(np.clip(soft, 0, 1) * 255).astype(np.uint8)
    return Image.fromarray(rgba, "RGBA")


def _rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def _chamfer_rect(x0, y0, x1, y1, tl=0, tr=0, br=0, bl=0):
    pts = []
    pts += [(x0, y0 + tl), (x0 + tl, y0)] if tl > 0 else [(x0, y0)]
    pts += [(x1 - tr, y0), (x1, y0 + tr)] if tr > 0 else [(x1, y0)]
    pts += [(x1, y1 - br), (x1 - br, y1)] if br > 0 else [(x1, y1)]
    pts += [(x0 + bl, y1), (x0, y1 - bl)] if bl > 0 else [(x0, y1)]
    return pts


def _glyph_shapes(symbol):
    """Unified hard-edged geometric glyph set sharing height, stroke weight, and chamfers."""
    height = BADGE_HEIGHT
    thickness = BADGE_THICKNESS
    ch = 36.0
    chi = 18.0
    mid = height / 2.0
    mid_top = mid - thickness / 2.0
    mid_bot = mid + thickness / 2.0

    if symbol == "O":
        # Architectural Omega (Ω): broad octagonal arch tapering cleanly to flat horizontal feet.
        width = 256.0
        foot_y = height - thickness
        arch_w = 220.0
        ax0 = (width - arch_w) / 2.0
        ax1 = ax0 + arch_w
        gap = 64.0
        gx0 = width / 2.0 - gap / 2.0
        gx1 = width / 2.0 + gap / 2.0
        pos = [
            [(ax0 + 44, 0), (ax1 - 44, 0),
             (ax1, 44), (ax1, 162),
             (gx1 + thickness, foot_y), (gx0 - thickness, foot_y),
             (ax0, 162), (ax0, 44)],
            _rect(0, foot_y, gx0, height),
            _rect(gx1, foot_y, width, height),
        ]
        cuts = [
            [(ax0 + thickness + 22, thickness), (ax1 - thickness - 22, thickness),
             (ax1 - thickness, thickness + 22), (ax1 - thickness, 150),
             (gx1, foot_y), (gx1, height + 20),
             (gx0, height + 20), (gx0, foot_y),
             (ax0 + thickness, 150), (ax0 + thickness, thickness + 22)],
        ]
        return pos, cuts

    if symbol == "Y":
        # Architectural Psi (Ψ): chamfered U-bowl with a balanced clean stem.
        width = 232.0
        bowl_bot = 194.0
        bch, bchi = 40.0, 20.0
        cx = width / 2.0
        pos = [
            _chamfer_rect(0, 0, width, bowl_bot, bl=bch, br=bch),
            _rect(cx - thickness / 2.0, 0, cx + thickness / 2.0, height),
        ]
        cuts = [
            _chamfer_rect(thickness, -20, cx - thickness / 2.0, bowl_bot - thickness, bl=bchi),
            _chamfer_rect(cx + thickness / 2.0, -20, width - thickness, bowl_bot - thickness, br=bchi),
        ]
        return pos, cuts

    if symbol == "X":
        # Diagonal arm widths compensated for the 12-degree italic shear.
        width = 234.0
        tw_back, tw_fwd = 50.0, 58.0
        pos = [
            [(0, 0), (tw_back, 0), (width, height), (width - tw_back, height)],
            [(width - tw_fwd, 0), (width, 0), (tw_fwd, height), (0, height)],
        ]
        return pos, []

    if symbol == "S":
        width = 216.0
        pos = [
            _chamfer_rect(0, 0, width, mid_bot, tl=ch, bl=24),
            _chamfer_rect(0, mid_top, width, height, tr=24, br=ch),
        ]
        cuts = [
            _chamfer_rect(thickness, thickness, width + 20, mid_top, tl=chi),
            _chamfer_rect(-20, mid_bot, width - thickness, height - thickness, br=chi),
        ]
        return pos, cuts

    if symbol == "A":
        width = 236.0
        leg_l, leg_r = 54.0, 48.0
        apex_w = 56.0
        ax0 = (width - apex_w) / 2.0
        ax1 = ax0 + apex_w
        bar_y0, bar_y1 = 172.0, 214.0
        pos = [
            [(ax0, 0), (ax0 + leg_l, 0), (leg_l, height), (0, height)],
            [(ax1 - leg_r, 0), (ax1, 0), (width, height), (width - leg_r, height)],
            _rect(44, bar_y0, width - 44, bar_y1),
        ]
        return pos, []

    if symbol == "B":
        # Single continuous outer contour with a flush waist notch (no protruding step).
        width = 218.0
        w_top = width - 10.0
        notch_x = w_top - 16.0
        pos = [[
            (0, 0), (w_top - ch, 0), (w_top, ch),
            (w_top, mid - 16.0), (notch_x, mid), (width, mid + 16.0),
            (width, height - ch), (width - ch, height), (0, height),
        ]]
        cuts = [
            _chamfer_rect(thickness, thickness, w_top - thickness, mid_top, tr=chi),
            _chamfer_rect(thickness, mid_bot, width - thickness, height - thickness, br=chi),
        ]
        return pos, cuts

    if symbol == "C":
        width = 212.0
        pos = [_chamfer_rect(0, 0, width, height, tl=ch, bl=ch)]
        cuts = [_chamfer_rect(thickness, thickness, width + 20, height - thickness, tl=chi, bl=chi)]
        return pos, cuts

    if symbol == "D":
        width = 218.0
        pos = [_chamfer_rect(0, 0, width, height, tr=ch + 10, br=ch + 10)]
        cuts = [_chamfer_rect(thickness, thickness, width - thickness, height - thickness,
                              tr=chi + 6, br=chi + 6)]
        return pos, cuts

    if symbol == "E":
        width = 204.0
        pos = [
            _rect(0, 0, thickness, height),
            _rect(0, 0, width, thickness),
            _rect(0, mid_top, width - 26, mid_bot),
            _rect(0, height - thickness, width, height),
        ]
        return pos, []

    if symbol == "F":
        width = 200.0
        pos = [
            _rect(0, 0, thickness, height),
            _rect(0, 0, width, thickness),
            _rect(0, mid_top, width - 26, mid_bot),
        ]
        return pos, []

    raise ValueError(symbol)


def _render_polys(pos, cuts, cx, cy):
    size = BADGE_SIZE * BADGE_SCALE
    hi = size * 2
    scale = BADGE_SCALE * 2
    height = BADGE_HEIGHT

    def project(poly):
        return [(((x + BADGE_SLANT * (height / 2.0 - y)) - cx) * scale + hi / 2.0,
                 (y - cy) * scale + hi / 2.0) for x, y in poly]

    canvas = Image.new("L", (hi, hi), 0)
    draw = ImageDraw.Draw(canvas)
    for poly in pos:
        draw.polygon(project(poly), fill=255)
    for poly in cuts:
        draw.polygon(project(poly), fill=0)
    return np.asarray(canvas.resize((size, size), Image.Resampling.LANCZOS),
                      dtype=np.float32) / 255.0


def _glyph_mask(symbol):
    pos, cuts = _glyph_shapes(symbol)
    height = BADGE_HEIGHT
    points = [(x + BADGE_SLANT * (height / 2.0 - y), y) for poly in pos for x, y in poly]
    cx = (min(x for x, _ in points) + max(x for x, _ in points)) / 2.0
    cy = (min(y for _, y in points) + max(y for _, y in points)) / 2.0
    mask = _render_polys(pos, cuts, cx, cy)
    if symbol != "F":
        return mask, None
    # Exact crisp inner inset polygon for F so corners stay sharp without EDT rounding.
    thickness = BADGE_THICKNESS
    width = 200.0
    mid = height / 2.0
    mid_top = mid - thickness / 2.0
    mid_bot = mid + thickness / 2.0
    border = 10.0
    inner_pos = [
        _rect(border, border, thickness - border, height - border),
        _rect(border, border, width - border, thickness - border),
        _rect(border, mid_top + border, width - 26 - border, mid_bot - border),
    ]
    return mask, _render_polys(inner_pos, [], cx, cy)


def _sweep_extrusion(mask, dx, dy):
    """Continuous 3D extrusion from (0, 0) to (dx, dy) without junction spikes."""
    steps = max(abs(dx), abs(dy))
    if steps == 0:
        return mask.copy()
    height, width = mask.shape
    out = mask.copy()
    for step in range(1, steps + 1):
        sx = int(round(dx * step / steps))
        sy = int(round(dy * step / steps))
        src_y0, src_y1 = max(0, -sy), min(height, height - sy)
        src_x0, src_x1 = max(0, -sx), min(width, width - sx)
        dst_y0, dst_x0 = max(0, sy), max(0, sx)
        region = out[dst_y0:dst_y0 + (src_y1 - src_y0), dst_x0:dst_x0 + (src_x1 - src_x0)]
        np.maximum(region, mask[src_y0:src_y1, src_x0:src_x1], out=region)
    return out


def _accent_rgb(symbol, accent, size, binary):
    accent = np.array(accent, dtype=np.float32)
    if symbol != "O":
        return np.broadcast_to(accent[None, None, :], (size, size, 3))
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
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
    glyph, inner_failed = _glyph_mask(symbol)
    binary = glyph > .5
    accent, shadow = BADGE_PALETTE[symbol]
    accent_rgb = _accent_rgb(symbol, accent, size, binary)
    shadow_rgb = np.array(shadow, dtype=np.float32)
    shift = BADGE_EXTRUDE * BADGE_SCALE
    extrude = _sweep_extrusion(glyph, shift, shift)

    premultiplied = np.zeros((size, size, 3), dtype=np.float32)
    alpha = np.zeros((size, size), dtype=np.float32)

    def over(rgb, coverage):
        nonlocal premultiplied, alpha
        c3 = coverage[..., None]
        premultiplied = rgb * c3 + premultiplied * (1 - c3)
        alpha = coverage + alpha * (1 - coverage)

    if symbol == "F":
        over(shadow_rgb[None, None, :], extrude)
        over(accent_rgb, glyph)
        over(np.array(BADGE_FILL_FAILED, dtype=np.float32)[None, None, :], inner_failed)
    else:
        over(accent_rgb, extrude)
        over(np.array(BADGE_FILL, dtype=np.float32)[None, None, :], glyph)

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


def _common_mote_emitter():
    return {
        "texture": "mote",
        "duration": 1,
        "tracks": {
            "life": {"min": 2.4, "max": 3.4},
            "speed": {"min": 28.0, "max": 54.0},
            "size": {"min": 20.0, "max": 38.0},
            "rotation": {"min": 0.0, "max": 2 * math.pi},
            "magnitude": {"interpolation": "smoothStep",
                          "keys": [[0, 70.0], [.52, 28.0], [1, 10.0]]},
            "velocity.x": 0.0, "limit.x": 1.0,
            "velocity.y": 0.0, "limit.y": 1.0,
            "velocity.z": 0.0, "limit.z": 1.0,
            "sizeScale": {"interpolation": "smoothStep",
                          "keys": [[0, .25], [.18, 1.0], [.72, .85], [1, .15]]},
            "spin": {"min": -.36, "max": .36},
            "color.r": {"keys": [[0, 1], [1, 1]]},
            "color.g": {"keys": [[0, 1], [1, 1]]},
            "color.b": {"keys": [[0, 1], [1, 1]]},
            "color.a": {"interpolation": "smoothStep",
                        "keys": [[0, 0], [.20, .62], [.68, .48], [1, 0]]},
        },
        "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1]},
        "shape": [0, 0, 0],
        "emitRadius": [210, 300],
        "velocityEnabled": False,
        "worldVelocity": False,
        "limitEnabled": True,
        "separateLimit": False,
        "dampen": 0.05,
        "emission": 24 / PERIOD,
    }


def _common_definition():
    return {
        "textures": {
            "particle": "textures/halo.png",
            "mote": "textures/mote.png",
        },
        "duration": 1,
        "tracks": {
            "life": 4.2,
            "speed": 0.0,
            "size": dict(BASE_SIZE),
            "rotation": {"min": 0.0, "max": 2 * math.pi},
            "magnitude": 1.0,
            "velocity.x": 0.0, "limit.x": 1.0,
            "velocity.y": 0.0, "limit.y": 1.0,
            "velocity.z": 0.0, "limit.z": 1.0,
            "sizeScale": {"interpolation": "smoothStep",
                          "keys": [[0, .82], [.48, .98], [1, 1.06]]},
            "spin": {"min": -.05, "max": .05},
            "color.r": {"keys": [[0, 1], [1, 1]]},
            "color.g": {"keys": [[0, 1], [1, 1]]},
            "color.b": {"keys": [[0, 1], [1, 1]]},
            "color.a": {"interpolation": "smoothStep",
                        "keys": [[0, 0], [.20, .44], [.58, .34], [1, 0]]},
        },
        "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1]},
        "shape": [1, 1, 1],
        "emission": 4 / PERIOD,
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
        "emitters": {
            "motes": _common_mote_emitter(),
        },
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
    mote_texture().save(textures / "mote.png")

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
            tracks = data.setdefault("tracks", {})
            tracks["life"] = profile["life"]
            tracks["size"] = dict(profile["size"])
            tracks["spin"] = dict(profile["spin"])
            tracks["sizeScale"] = {"interpolation": "smoothStep",
                                   "keys": profile["sizeScale"]}
            tracks["color.a"] = {"interpolation": "smoothStep",
                                 "keys": profile["alpha"]}
            if "color" in profile:
                for channel, keys in profile["color"].items():
                    tracks[f"color.{channel}"] = {"interpolation": "smoothStep",
                                                  "keys": keys}
            data["emission"] = profile["emission"]
            if "shape" in profile:
                data["shape"] = list(profile["shape"])
            if "motes" in profile:
                motes = profile["motes"]
                if motes is None:
                    data["emitters"] = {"motes": None}
                else:
                    emitter = {"emission": motes["emission"]}
                    mote_tracks = {}
                    if "speed" in motes:
                        mote_tracks["speed"] = dict(motes["speed"])
                    if "size" in motes:
                        mote_tracks["size"] = dict(motes["size"])
                    if "magnitude" in motes:
                        mote_tracks["magnitude"] = {
                            "interpolation": "smoothStep",
                            "keys": motes["magnitude"],
                        }
                    if "color" in profile:
                        for channel, keys in profile["color"].items():
                            mote_tracks[f"color.{channel}"] = {
                                "interpolation": "smoothStep",
                                "keys": keys,
                            }
                    if mote_tracks:
                        emitter["tracks"] = mote_tracks
                    data["emitters"] = {"motes": emitter}
        write_definition(outputs[symbol], data)

    for name in ("light.png", "halo-f.png", "halo-s.png", "halo-x.png",
                 "halo-y.png", "halo-o.png"):
        stale = textures / name
        if stale.is_file():
            stale.unlink()
