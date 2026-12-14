"""Generate the default theme's ending animations and textures."""

import json
import math
import random

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

from generate_default.font_sources import font_source

LINE_W = 1960
FONT_PX = 142
TRACKING = 10
WORD_GAP = 78


def _load_font(px):
    font = ImageFont.truetype(str(font_source("Orbitron-Variable.ttf")), px)
    font.set_variation_by_name(b"SemiBold")
    return font


def _word_mask(text, px, tracking):
    font = _load_font(px)
    ascent, descent = font.getmetrics()
    advance = [font.getlength(ch) for ch in text]
    total = sum(advance) + tracking * (len(text) - 1)
    pad = 8
    canvas = Image.new("L", (int(math.ceil(total)) + pad * 2, ascent + descent + pad * 2), 0)
    draw = ImageDraw.Draw(canvas)
    x = pad
    for ch, width in zip(text, advance):
        draw.text((x, pad + ascent), ch, font=font, fill=255, anchor="ls")
        x += width + tracking
    return canvas.crop(canvas.getbbox())


def _save_alpha(path, alpha):
    a = np.clip(alpha, 0, 1)
    rgba = np.zeros((a.shape[0], a.shape[1], 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.rint(a * 255).astype(np.uint8)
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(rgba, "RGBA").save(path)


def _save_mask(path, mask):
    rgba = np.zeros((mask.height, mask.width, 4), dtype=np.uint8)
    rgba[:, :, :3] = 255
    rgba[:, :, 3] = np.asarray(mask, dtype=np.uint8)
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(rgba, "RGBA").save(path)


def _make_title(directory, prefix, words, gap, scale=2, glow_pad=64):
    masks = [_word_mask(word, FONT_PX * scale, TRACKING * scale) for word in words]
    widths = [mask.width / scale for mask in masks]
    heights = [mask.height / scale for mask in masks]
    gap_px = gap * scale
    total_w = sum(mask.width for mask in masks) + gap_px * (len(masks) - 1)
    max_h = max(mask.height for mask in masks)
    combined = Image.new("L", (total_w, max_h), 0)
    cursor = 0
    for mask in masks:
        combined.paste(mask, (cursor, (max_h - mask.height) // 2))
        cursor += mask.width + gap_px
    pad_px = glow_pad * scale
    padded = Image.new("L", (total_w + pad_px * 2, max_h + pad_px * 2), 0)
    padded.paste(combined, (pad_px, pad_px))
    tight = np.asarray(padded.filter(ImageFilter.GaussianBlur(16)), dtype=np.float32) / 255
    wide = np.asarray(padded.filter(ImageFilter.GaussianBlur(44)), dtype=np.float32) / 255
    glow = np.clip(tight * .78 + wide * .45, 0, 1)
    glow = glow / max(1e-6, glow.max()) * .92
    glow_path = directory / f"{prefix}-glow.png"
    _save_alpha(glow_path, glow)
    entries = []
    for index, (mask, width, height) in enumerate(zip(masks, widths, heights)):
        path = directory / f"{prefix}-w{index + 1}.png"
        _save_mask(path, mask)
        entries.append((f"textures/{path.name}", (width, height)))
    glow_size = ((total_w + pad_px * 2) / scale, (max_h + pad_px * 2) / scale)
    return entries, (f"textures/{glow_path.name}", glow_size), widths, heights, gap


def _make_shared_textures(directory):
    # Full-width ruler ticks (major every 120 px, minor every 24 px).
    width, height = 1920, 14
    ticks = np.zeros((height, width), dtype=np.float32)
    for index in range(-40, 41):
        x = 960 + index * 24
        if x < 0 or x >= width:
            continue
        major = index % 5 == 0
        tick_h = 10 if major else 4
        tick_w = 2 if major else 1
        value = .85 if major else .42
        y0 = (height - tick_h) // 2
        x0 = max(0, x - tick_w // 2)
        x1 = min(width, x0 + tick_w)
        ticks[y0:y0 + tick_h, x0:x1] = value
    _save_alpha(directory / "ticks.png", ticks)

    # Faint vertical ruler grid aligned with the ticks.
    width, height = 1920, 8
    grid = np.zeros((height, width), dtype=np.float32)
    for index in range(-40, 41):
        x = 960 + index * 24
        if x < 0 or x >= width:
            continue
        major = index % 5 == 0
        tick_w = 2 if major else 1
        value = .80 if major else .30
        x0 = max(0, x - tick_w // 2)
        x1 = min(width, x0 + tick_w)
        grid[:, x0:x1] = value
    _save_alpha(directory / "grid.png", grid)

    # Hollow square particle.
    size = 64
    hollow = np.zeros((size, size), dtype=np.float32)
    border = 6
    hollow[border:size - border, border:size - border] = 1
    hollow[border * 2:size - border * 2, border * 2:size - border * 2] = 0
    _save_alpha(directory / "hollow.png", hollow)

    # Glint travelling along a rule: hot core with a soft halo.
    width, height = 256, 64
    y, x = np.mgrid[0:height, 0:width]
    nx = (x + .5) / width - .5
    dy = (y + .5) / height - .5
    envelope = np.exp(-((nx / .22) ** 2) * 1.9)
    vertical = np.exp(-((dy / .075) ** 2)) * .95 + np.exp(-((dy / .27) ** 2)) * .36
    alpha = envelope * vertical
    _save_alpha(directory / "glint.png", alpha / alpha.max())

    # Vertical light sweep.
    width, height = 256, 16
    _, x = np.mgrid[0:height, 0:width]
    nx = (x + .5) / width - .5
    alpha = np.exp(-((nx / .16) ** 2) * 1.8)
    _save_alpha(directory / "sweep.png", alpha / alpha.max())

    rgba = np.full((4, 4, 4), 255, dtype=np.uint8)
    Image.fromarray(rgba, "RGBA").save(directory / "solid.png")
    return {
        "solid": "textures/solid.png",
        "hollow": "textures/hollow.png",
        "grid": "textures/grid.png",
        "ticks": "textures/ticks.png",
        "glint": "textures/glint.png",
        "sweep": "textures/sweep.png",
    }


def _smooth(keys):
    return {"interpolation": "smoothStep", "keys": keys}


def _linear(keys):
    return {"keys": keys}


def _add_squares(layers, rng, palette, prefix, count, size_range, times, life_range,
                 drift_x, drift_y, peak_range, avoid=None, texture="solid"):
    for index in range(count):
        for _attempt in range(40):
            x = rng.uniform(120, 1800)
            y = rng.uniform(150, 930)
            if avoid is None or not (avoid[0] < x < avoid[1] and avoid[2] < y < avoid[3]):
                break
        start = rng.uniform(*times)
        life = rng.uniform(*life_range)
        end = start + life
        peak = rng.uniform(*peak_range)
        dx = rng.uniform(*drift_x)
        dy = rng.uniform(*drift_y)
        size = rng.uniform(*size_range)
        color = palette[rng.randrange(len(palette))]
        layers.append((f"{prefix}-{index + 1}", {
            "type": "sprite", "texture": texture, "order": 4, "size": [size, size],
            "pivot": [.5, .5], "color": list(color),
            "tracks": {
                "x": _linear([[start, x], [end, x + dx]]),
                "y": _linear([[start, y], [end, y + dy]]),
                "scaleX": _smooth([[start, .3], [start + .10, 1.05], [start + .22, 1],
                                   [end, .7]]),
                "scaleY": _smooth([[start, .3], [start + .10, 1.05], [start + .22, 1],
                                   [end, .7]]),
                "opacity": _smooth([[start, 0], [start + .10, peak],
                                    [end - .25, peak * .8], [end, 0]]),
            },
        }))


def _add_persistent_particles(layers, rng, accent, light, y_top, y_bot, duration):
    palette = [accent, accent, light, light, (1, 1, 1)]
    limit = duration - .6

    def twinkle(start, peak):
        keys = [[start, 0], [start + .16, peak]]
        time = start + .50
        high = rng.random() < .5
        while time < limit:
            keys.append([round(time, 3), peak * (1 if high else .58)])
            high = not high
            time += .34
        return _smooth(keys)

    for index in range(8):
        for _attempt in range(40):
            x = rng.uniform(110, 1810)
            y = rng.uniform(150, 930)
            if not (420 < x < 1500 and 440 < y < 640):
                break
        start = rng.uniform(.24, 1.95)
        size = rng.uniform(5, 11)
        peak = rng.uniform(.38, .68)
        dx = rng.uniform(-20, 20)
        dy = rng.uniform(-70, -28)
        color = palette[rng.randrange(len(palette))]
        layers.append((f"float-solid-{index + 1}", {
            "type": "sprite", "texture": "solid", "order": 4, "size": [size, size],
            "pivot": [.5, .5], "color": list(color),
            "tracks": {
                "x": _linear([[start, x], [duration, x + dx]]),
                "y": _linear([[start, y], [duration, y + dy]]),
                "scaleX": _smooth([[start, .4], [start + .16, 1.08], [start + .30, 1]]),
                "scaleY": _smooth([[start, .4], [start + .16, 1.08], [start + .30, 1]]),
                "opacity": twinkle(start, peak),
            },
        }))
    for index in range(4):
        for _attempt in range(40):
            x = rng.uniform(130, 1790)
            y = rng.uniform(170, 910)
            if not (430 < x < 1490 and 450 < y < 630):
                break
        start = rng.uniform(.28, 1.80)
        size = rng.uniform(11, 19)
        peak = rng.uniform(.30, .52)
        dx = rng.uniform(-18, 18)
        dy = rng.uniform(-56, -22)
        color = palette[rng.randrange(2, len(palette))]
        layers.append((f"float-ring-{index + 1}", {
            "type": "sprite", "texture": "hollow", "order": 4, "size": [size, size],
            "pivot": [.5, .5], "color": list(color),
            "tracks": {
                "x": _linear([[start, x], [duration, x + dx]]),
                "y": _linear([[start, y], [duration, y + dy]]),
                "scaleX": _smooth([[start, .4], [start + .16, 1.10], [start + .30, 1]]),
                "scaleY": _smooth([[start, .4], [start + .16, 1.10], [start + .30, 1]]),
                "opacity": twinkle(start, peak),
            },
        }))
    for edge, line_y, direction, base_start in (("top", y_top, -1, .30),
                                                ("bottom", y_bot, 1, .36)):
        for index in range(5):
            x = 140 + (index + .5) / 5 * 1640 + rng.uniform(-70, 70)
            start = rng.uniform(base_start, base_start + 1.15)
            size = rng.uniform(4, 8)
            peak = rng.uniform(.68, .95)
            dy = direction * rng.uniform(28, 58)
            dx = rng.uniform(-14, 14)
            color = light if rng.random() < .65 else (1, 1, 1)
            layers.append((f"rule-spark-{edge}-{index + 1}", {
                "type": "sprite", "texture": "solid", "blend": "add", "order": 9,
                "size": [size, size], "pivot": [.5, .5], "color": list(color),
                "tracks": {
                    "x": _linear([[start, x], [duration, x + dx]]),
                    "y": _linear([[start, line_y], [duration, line_y + dy]]),
                    "scaleX": _smooth([[start, .3], [start + .14, 1.15], [start + .26, 1]]),
                    "scaleY": _smooth([[start, .3], [start + .14, 1.15], [start + .26, 1]]),
                    "opacity": twinkle(start, peak),
                },
            }))


def _stage(accent, light, layers, y_top, y_bot, *, band_alpha, grid_opacity, tick_opacity,
           line_accent_opacity, line_core_opacity, line_core_color, overshoot, glint_peak_top,
           glint_peak_bot, sweep_peak, title_glow_peak, word_entries, word_tracks, word_color,
           glow, duration, shade, opacity, atlas, show_ruler=True, show_glint=True,
           show_sweep=True, simple_entrance=False):
    line_off = 540 - y_top
    band_h = 2 * line_off
    if simple_entrance:
        band_tracks = {
            "x": 960, "y": 540,
            "opacity": _smooth([[.04, 0], [.26, band_alpha]]),
        }
    else:
        band_tracks = {
            "x": 960, "y": 540,
            "scaleX": _smooth([[.06, .02], [.34, 1 + overshoot], [.46, 1]]),
            "scaleY": _smooth([[.06, .15], [.34, 1]]),
            "opacity": _smooth([[.06, 0], [.28, band_alpha], [1.15, band_alpha * .90],
                                [1.75, band_alpha * 1.06], [2.40, band_alpha * .94]]),
        }
    layers.append(("band", {
        "type": "sprite", "texture": "solid", "order": 0, "size": [LINE_W, band_h],
        "pivot": [.5, .5], "color": list(accent), "tracks": band_tracks,
    }))
    if show_ruler:
        layers.append(("grid", {
            "type": "sprite", "texture": "grid", "blend": "add", "order": 1,
            "size": [LINE_W, band_h], "pivot": [.5, .5], "color": list(light),
            "tracks": {
                "x": 960, "y": 540,
                "scaleX": _smooth([[.06, .02], [.34, 1 + overshoot], [.46, 1]]),
                "scaleY": _smooth([[.06, .15], [.34, 1]]),
                "opacity": _smooth([[.06, 0], [.28, grid_opacity],
                                    [1.15, grid_opacity * .88],
                                    [1.75, grid_opacity * 1.04],
                                    [2.40, grid_opacity * .88]]),
            },
        }))
        top_ticks_scale = [[.12, .02], [.38, 1 + overshoot * .5], [.48, 1]]
        bottom_ticks_scale = [[.16, .02], [.42, 1 + overshoot * .5], [.52, 1]]
        layers.append(("ticks-top", {
            "type": "sprite", "texture": "ticks", "order": 2, "size": [LINE_W, 14],
            "pivot": [.5, .5], "color": list(light),
            "tracks": {
                "x": 960, "y": y_top - 24,
                "scaleX": _smooth(top_ticks_scale),
                "opacity": _smooth([[.12, 0], [.22, tick_opacity]]),
            },
        }))
        layers.append(("ticks-bottom", {
            "type": "sprite", "texture": "ticks", "order": 2, "size": [LINE_W, 14],
            "pivot": [.5, .5], "color": list(light),
            "tracks": {
                "x": 960, "y": y_bot + 24,
                "scaleX": _smooth(bottom_ticks_scale),
                "opacity": _smooth([[.16, 0], [.26, tick_opacity]]),
            },
        }))
    if simple_entrance:
        for edge, y, start in (("top", y_top, .06), ("bottom", y_bot, .08)):
            layers.append((f"rule-{edge}-accent", {
                "type": "sprite", "texture": "solid", "order": 5, "size": [LINE_W, 5],
                "pivot": [.5, .5], "color": list(accent),
                "tracks": {
                    "x": 960, "y": y - 1.5,
                    "opacity": _smooth([[start, 0], [start + .18, line_accent_opacity]]),
                },
            }))
            layers.append((f"rule-{edge}-core", {
                "type": "sprite", "texture": "solid", "order": 6, "size": [LINE_W, 2],
                "pivot": [.5, .5], "color": list(line_core_color),
                "tracks": {
                    "x": 960, "y": y - 1.5,
                    "opacity": _smooth([[start + .02, 0],
                                        [start + .20, line_core_opacity]]),
                },
            }))
    else:
        top_scale = [[.10, .02], [.36, 1 + overshoot], [.46, 1]]
        bottom_scale = [[.14, .02], [.40, 1 + overshoot], [.50, 1]]
        for edge, y, scale_keys, start in (("top", y_top, top_scale, .10),
                                           ("bottom", y_bot, bottom_scale, .14)):
            layers.append((f"rule-{edge}-accent", {
                "type": "sprite", "texture": "solid", "order": 5, "size": [LINE_W, 5],
                "pivot": [.5, .5], "color": list(accent),
                "tracks": {
                    "x": 960, "y": y - 1.5,
                    "scaleX": _smooth(scale_keys),
                    "opacity": _smooth([[start, 0], [start + .08, line_accent_opacity]]),
                },
            }))
            layers.append((f"rule-{edge}-core", {
                "type": "sprite", "texture": "solid", "order": 6, "size": [LINE_W, 2],
                "pivot": [.5, .5], "color": list(line_core_color),
                "tracks": {
                    "x": 960, "y": y - 1.5,
                    "scaleX": _smooth(scale_keys),
                    "opacity": _smooth([[start + .01, 0],
                                        [start + .09, line_core_opacity]]),
                },
            }))
    if show_glint:
        layers.append(("glint-top", {
            "type": "sprite", "texture": "glint", "blend": "add", "order": 7,
            "size": [420, 40], "pivot": [.5, .5], "color": list(light),
            "tracks": {
                "x": _linear([[.48, -160], [1.08, 2080]]), "y": y_top,
                "opacity": _smooth([[.48, 0], [.56, glint_peak_top],
                                    [1.00, glint_peak_top], [1.08, 0]]),
            },
        }))
        layers.append(("glint-bottom", {
            "type": "sprite", "texture": "glint", "blend": "add", "order": 7,
            "size": [420, 40], "pivot": [.5, .5], "color": list(light),
            "tracks": {
                "x": _linear([[.60, 2080], [1.20, -160]]), "y": y_bot,
                "opacity": _smooth([[.60, 0], [.68, glint_peak_bot],
                                    [1.12, glint_peak_bot], [1.20, 0]]),
            },
        }))
    if show_sweep:
        layers.append(("sweep", {
            "type": "sprite", "texture": "sweep", "blend": "add", "order": 3,
            "size": [260, 1220], "pivot": [.5, .5], "color": list(light),
            "tracks": {
                "x": _smooth([[.34, -240], [.90, 2160]]), "y": 540,
                "opacity": _smooth([[.34, 0], [.46, sweep_peak],
                                    [.74, sweep_peak * .85], [.90, 0]]),
            },
        }))
    if simple_entrance:
        glow_tracks = {
            "x": 960, "y": 540,
            "opacity": _smooth([[.14, 0], [.38, title_glow_peak],
                                [1.10, title_glow_peak * .80],
                                [1.70, title_glow_peak * .72]]),
        }
    else:
        glow_tracks = {
            "x": 960, "y": 540,
            "scaleX": _smooth([[.10, 1], [.32, 1.025], [.56, 1], [1.15, 1.012],
                               [1.60, 1], [2.10, 1.012], [2.65, 1]]),
            "scaleY": _smooth([[.10, 1], [.32, 1.025], [.56, 1], [1.15, 1.012],
                               [1.60, 1], [2.10, 1.012], [2.65, 1]]),
            "opacity": _smooth([[.14, 0], [.34, title_glow_peak],
                                [.58, title_glow_peak * .76],
                                [1.10, title_glow_peak * .85],
                                [1.55, title_glow_peak * .66],
                                [2.00, title_glow_peak * .82],
                                [2.45, title_glow_peak * .62], [2.80, 0]]),
        }
    layers.append(("title-glow", {
        "type": "sprite", "texture": "titleglow", "blend": "add", "order": 8,
        "size": [glow[1][0], glow[1][1]], "pivot": [.5, .5], "color": list(accent),
        "tracks": glow_tracks,
    }))
    for index, ((_, (width, height)), tracks) in enumerate(zip(word_entries, word_tracks)):
        layers.append((f"word-{index + 1}", {
            "type": "sprite", "texture": f"word{index + 1}", "order": 10,
            "size": [width, height], "pivot": [.5, .5], "color": list(word_color),
            "tracks": tracks,
        }))
    atlas = {
        **atlas,
        "titleglow": glow[0],
    }
    for index, (relative, _) in enumerate(word_entries):
        atlas[f"word{index + 1}"] = relative
    needed = {layer["texture"] for _, layer in layers}
    textures = {name: atlas[name] for name in sorted(needed)}
    layer_map = {}
    for name, layer in layers:
        if name in layer_map:
            raise ValueError(f"Duplicate ending layer: {name}")
        layer_map[name] = layer
    return {
        "duration": duration, "tracks": {"shade": shade, "opacity": opacity},
        "textures": textures, "layers": layer_map,
    }


def _build_scenes(timing, textures_dir, atlas):
    success_timing = json.loads((timing / "success.json").read_bytes())
    failed_timing = json.loads((timing / "failed.json").read_bytes())
    ap_accent = (80 / 255, 229 / 255, 244 / 255)
    ap_light = (186 / 255, 245 / 255, 252 / 255)
    fc_accent = (120 / 255, 236 / 255, 170 / 255)
    fc_light = (203 / 255, 251 / 255, 224 / 255)
    fail_accent = (1.0, 79 / 255, 109 / 255)
    fail_light = (1.0, 172 / 255, 187 / 255)

    def success(accent, light, words, name, seed, timing):
        rng = random.Random(seed)
        entries, glow, widths, heights, gap = _make_title(
            textures_dir, name, words, WORD_GAP)
        assert gap == WORD_GAP
        total = widths[0] + gap + widths[1]
        left = 960 - total / 2
        x1 = left + widths[0] / 2
        x2 = left + widths[0] + gap + widths[1] / 2
        hmax = max(heights)
        line_off = hmax / 2 + 92
        y_top, y_bot = 540 - line_off, 540 + line_off
        layers = []
        tracks = [
            {
                "x": _smooth([[.10, x1 - 70], [.34, x1]]), "y": 540,
                "scaleX": _smooth([[.10, .92], [.30, 1.012], [.42, 1]]),
                "scaleY": _smooth([[.10, .84], [.30, 1.025], [.42, 1]]),
                "opacity": _smooth([[.10, 0], [.24, 1]]),
            },
            {
                "x": _smooth([[.16, x2 + 70], [.40, x2]]), "y": 540,
                "scaleX": _smooth([[.16, .92], [.36, 1.012], [.48, 1]]),
                "scaleY": _smooth([[.16, .84], [.36, 1.025], [.48, 1]]),
                "opacity": _smooth([[.16, 0], [.30, 1]]),
            },
        ]
        palette = [accent, accent, light, light, (1, 1, 1)]
        _add_squares(layers, rng, palette, f"{name}-ring", 5, (12, 22), (.25, 1.75),
                     (.70, 1.05), (-18, 18), (-30, -12), (.28, .52),
                     avoid=(420, 1500, 440, 640), texture="hollow")
        _add_squares(layers, rng, palette, f"{name}-square", 10, (6, 13), (.25, 1.95),
                     (.65, 1.05), (-18, 18), (-32, -12), (.38, .74),
                     avoid=(420, 1500, 440, 640))
        _add_persistent_particles(layers, rng, accent, light, y_top, y_bot,
                                  timing["duration"])
        return _stage(
            accent, light, layers, y_top, y_bot,
            band_alpha=.095, grid_opacity=.18, tick_opacity=.42,
            line_accent_opacity=.80, line_core_opacity=.96, line_core_color=light,
            overshoot=.008, glint_peak_top=.82, glint_peak_bot=.68, sweep_peak=.090,
            title_glow_peak=.60, word_entries=entries, word_tracks=tracks,
            word_color=(1, 1, 1), glow=glow, duration=timing["duration"],
            shade=timing["tracks"]["shade"], opacity=timing["tracks"]["opacity"],
            atlas=atlas)

    scenes = {
        "ap": success(ap_accent, ap_light, ("All", "Perfect"), "ap", 17, success_timing),
        "fc": success(fc_accent, fc_light, ("Full", "Combo"), "fc", 31, success_timing),
    }

    rng = random.Random(7)
    entries, glow, widths, heights, _ = _make_title(
        textures_dir, "failed", ("Failed",), 0)
    fail_h = heights[0]
    line_off = fail_h / 2 + 92
    y_top, y_bot = 540 - line_off, 540 + line_off
    layers = []
    fail_palette = [fail_accent, fail_light, fail_light, (1, .88, .9)]
    _add_squares(layers, rng, fail_palette, "failed-ring", 3, (12, 18), (.20, .95),
                 (.60, .85), (-14, 14), (-18, -8), (.20, .36),
                 avoid=(520, 1400, 460, 620), texture="hollow")
    _add_squares(layers, rng, fail_palette, "failed-square", 5, (5, 10), (.20, 1.05),
                 (.60, .90), (-14, 14), (-20, -8), (.28, .46),
                 avoid=(520, 1400, 460, 620))
    tracks = [{
        "x": 960, "y": 540,
        "opacity": _smooth([[.10, 0], [.36, 1]]),
    }]
    scenes["failed"] = _stage(
        fail_accent, fail_light, layers, y_top, y_bot,
        band_alpha=.070, grid_opacity=.13, tick_opacity=.26,
        line_accent_opacity=.62, line_core_opacity=.90,
        line_core_color=(1.0, .93, .94), overshoot=.004,
        glint_peak_top=.44, glint_peak_bot=.34, sweep_peak=.050,
        title_glow_peak=.38, word_entries=entries, word_tracks=tracks,
        word_color=(1, .94, .95), glow=glow, duration=failed_timing["duration"],
        shade=failed_timing["tracks"]["shade"],
        opacity=failed_timing["tracks"]["opacity"], atlas=atlas,
        show_ruler=False, show_glint=False, show_sweep=False, simple_entrance=True)
    return scenes


def prepare_endings(timing, outputs):
    from animations import write_definition

    base = outputs["ap"].parent
    if any(path.parent != base for path in outputs.values()):
        raise ValueError("Ending outputs must share a directory")
    textures = base / "textures"
    textures.mkdir(parents=True, exist_ok=True)
    atlas = _make_shared_textures(textures)
    scenes = _build_scenes(timing, textures, atlas)
    for kind, path in outputs.items():
        write_definition(path, scenes[kind])

    # Remove files left behind by the old extracted ending compiler.
    for name in ("_common.json", "mesh.bin"):
        stale = base / name
        if stale.is_file():
            stale.unlink()
    for name in ("ap.png", "fc.png", "glow.png", "failed.png", "banner.png",
                 "down.png", "mid.png", "rays.png", "up.png"):
        stale = textures / name
        if stale.is_file():
            stale.unlink()
