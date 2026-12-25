"""Generate the default theme's ending animations and textures."""

import json
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

from .font_sources import font_source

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

    size = 64
    hollow = np.zeros((size, size), dtype=np.float32)
    border = 6
    hollow[border:size - border, border:size - border] = 1
    hollow[border * 2:size - border * 2, border * 2:size - border * 2] = 0
    _save_alpha(directory / "hollow.png", hollow)

    width, height = 256, 64
    y, x = np.mgrid[0:height, 0:width]
    nx = (x + .5) / width - .5
    dy = (y + .5) / height - .5
    envelope = np.exp(-((nx / .22) ** 2) * 1.9)
    vertical = np.exp(-((dy / .075) ** 2)) * .95 + np.exp(-((dy / .27) ** 2)) * .36
    alpha = envelope * vertical
    _save_alpha(directory / "glint.png", alpha / alpha.max())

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
    return {"ease": "smooth", "keys": keys}


def _stage(accent, light, y_top, y_bot, *, band_alpha, grid_opacity, tick_opacity,
           line_accent_opacity, line_core_opacity, line_core_color, overshoot, glint_peak_top,
           glint_peak_bot, sweep_peak, title_glow_peak, word_entries, word_layers, word_color,
           glow, duration, shade, opacity, atlas, particle_layers, show_ruler=True,
           show_glint=True, show_sweep=True, simple_entrance=False):
    band_h = 2 * (540 - y_top)
    layers = {
        "shade": {
            "type": "fill", "order": -10, "color": "#000000", "opacity": shade,
        },
        **particle_layers,
    }

    if simple_entrance:
        layers["band"] = {
            "type": "fill", "order": 0, "size": [LINE_W, band_h],
            "pos": [960, 540], "color": list(accent),
            "opacity": {"from": 0, "to": band_alpha, "at": [.04, .26], "ease": "smooth"},
        }
        for edge, y, start in (("top", y_top, .06), ("bottom", y_bot, .08)):
            layers[f"rule-{edge}-accent"] = {
                "type": "fill", "order": 5, "size": [LINE_W, 5],
                "pos": [960, y - 1.5], "color": list(accent),
                "opacity": {"from": 0, "to": line_accent_opacity,
                            "at": [start, start + .18], "ease": "smooth"},
            }
            layers[f"rule-{edge}-core"] = {
                "type": "fill", "order": 6, "size": [LINE_W, 2],
                "pos": [960, y - 1.5], "color": list(line_core_color),
                "opacity": {"from": 0, "to": line_core_opacity,
                            "at": [start + .02, start + .20], "ease": "smooth"},
            }
    else:
        band_scale = [
            _smooth([[.06, .02], [.34, 1 + overshoot], [.46, 1]]),
            {"from": .15, "to": 1, "at": [.06, .34], "ease": "smooth"},
        ]
        stage_children = {
            "band": {
                "type": "fill", "order": 0, "size": [LINE_W, band_h],
                "color": list(accent),
                "opacity": _smooth([[.06, 0], [.28, band_alpha], [1.15, band_alpha * .90],
                                    [1.75, band_alpha * 1.06], [2.40, band_alpha * .94]]),
            },
        }
        if show_ruler:
            stage_children["grid"] = {
                "type": "sprite", "texture": "grid", "blend": "add", "order": 1,
                "size": [LINE_W, band_h], "color": list(light),
                "opacity": _smooth([[.06, 0], [.28, grid_opacity],
                                    [1.15, grid_opacity * .88],
                                    [1.75, grid_opacity * 1.04],
                                    [2.40, grid_opacity * .88]]),
            }
        layers["stage"] = {
            "type": "group", "order": 0, "pos": [960, 540], "scale": band_scale,
            "layers": stage_children,
        }
        if show_ruler:
            for edge, y, start in (("top", y_top - 24, .12), ("bottom", y_bot + 24, .16)):
                layers[f"ticks-{edge}"] = {
                    "type": "sprite", "texture": "ticks", "order": 2,
                    "size": [LINE_W, 14], "pos": [960, y], "color": list(light),
                    "scale": [_smooth([[start, .02], [start + .26, 1 + overshoot * .5],
                                       [start + .36, 1]]), 1],
                    "opacity": {"from": 0, "to": tick_opacity,
                                "at": [start, start + .10], "ease": "smooth"},
                }
        for edge, y, start in (("top", y_top, .10), ("bottom", y_bot, .14)):
            rule_scale = [_smooth([[start, .02], [start + .26, 1 + overshoot],
                                   [start + .36, 1]]), 1]
            layers[f"rule-{edge}-accent"] = {
                "type": "fill", "order": 5, "size": [LINE_W, 5],
                "pos": [960, y - 1.5], "color": list(accent), "scale": rule_scale,
                "opacity": {"from": 0, "to": line_accent_opacity,
                            "at": [start, start + .08], "ease": "smooth"},
            }
            layers[f"rule-{edge}-core"] = {
                "type": "fill", "order": 6, "size": [LINE_W, 2],
                "pos": [960, y - 1.5], "color": list(line_core_color), "scale": rule_scale,
                "opacity": {"from": 0, "to": line_core_opacity,
                            "at": [start + .01, start + .09], "ease": "smooth"},
            }

    if show_glint:
        layers["glint-top"] = {
            "type": "sprite", "texture": "glint", "blend": "add", "order": 7,
            "size": [420, 40], "color": list(light),
            "pos": [{"from": -160, "to": 2080, "at": [.48, 1.08]}, y_top],
            "opacity": _smooth([[.48, 0], [.56, glint_peak_top],
                                [1.00, glint_peak_top], [1.08, 0]]),
        }
        layers["glint-bottom"] = {
            "type": "sprite", "texture": "glint", "blend": "add", "order": 7,
            "size": [420, 40], "color": list(light),
            "pos": [{"from": 2080, "to": -160, "at": [.60, 1.20]}, y_bot],
            "opacity": _smooth([[.60, 0], [.68, glint_peak_bot],
                                [1.12, glint_peak_bot], [1.20, 0]]),
        }
    if show_sweep:
        layers["sweep"] = {
            "type": "sprite", "texture": "sweep", "blend": "add", "order": 3,
            "size": [260, 1220], "color": list(light),
            "pos": [{"from": -240, "to": 2160, "at": [.34, .90], "ease": "smooth"}, 540],
            "opacity": _smooth([[.34, 0], [.46, sweep_peak],
                                [.74, sweep_peak * .85], [.90, 0]]),
        }

    glow_layer = {
        "type": "sprite", "texture": "titleglow", "blend": "add", "order": 8,
        "size": [glow[1][0], glow[1][1]], "pos": [960, 540], "color": list(accent),
    }
    if simple_entrance:
        glow_layer["opacity"] = _smooth([[.14, 0], [.38, title_glow_peak],
                                         [1.10, title_glow_peak * .80],
                                         [1.70, title_glow_peak * .72]])
    else:
        glow_layer["scale"] = {"wave": "sine", "period": 0.95, "base": 1.008, "amp": 0.012}
        glow_layer["opacity"] = _smooth([[.14, 0], [.34, title_glow_peak],
                                         [.58, title_glow_peak * .76],
                                         [1.10, title_glow_peak * .85],
                                         [1.55, title_glow_peak * .66],
                                         [2.00, title_glow_peak * .82],
                                         [2.45, title_glow_peak * .62], [2.80, 0]])
    layers["title-glow"] = glow_layer

    for index, ((_, (width, height)), extra) in enumerate(zip(word_entries, word_layers)):
        layers[f"word-{index + 1}"] = {
            "type": "sprite", "texture": f"word{index + 1}", "order": 10,
            "size": [width, height], "color": list(word_color), **extra,
        }

    full_atlas = {**atlas, "titleglow": glow[0]}
    for index, (relative, _) in enumerate(word_entries):
        full_atlas[f"word{index + 1}"] = relative

    def collect_textures(node_map, out):
        for layer in node_map.values():
            if "texture" in layer:
                out.add(layer["texture"])
            if "layers" in layer:
                collect_textures(layer["layers"], out)

    needed = set()
    collect_textures(layers, needed)
    textures = {name: full_atlas[name] for name in sorted(needed)}
    return {
        "duration": duration,
        "space": {"size": [1920, 1080]},
        "opacity": opacity,
        "textures": textures,
        "layers": layers,
    }


def _ending_particles(accent, light, y_top, y_bot, *, rich=True):
    avoid = [[420, 440, 1080, 200]] if rich else [[520, 460, 880, 160]]
    layers = {
        "ambient-squares": {
            "type": "particles", "order": 4, "texture": "solid",
            "pos": [960, 540],
            "shape": {"type": "rect", "size": [1680, 780], "exclude": avoid},
            "emit": {"rate": 6 if rich else 3, "prewarm": False},
            "life": {"range": [0.7, 1.3]},
            "size": {"range": [5, 12] if rich else [5, 10]},
            "velocity": [{"range": [-16, 16]}, {"range": [-36, -14]}],
            "tint": {"between": [list(accent), list(light)]},
            "sizeOverLife": {"ease": "smooth", "keys": [[0, .35], [.14, 1.08], [1, .7]]},
            "alpha": {"fadeIn": .15, "fadeOut": .25, "peak": .62 if rich else .4},
        },
        "ambient-rings": {
            "type": "particles", "order": 4, "texture": "hollow",
            "pos": [960, 540],
            "shape": {"type": "rect", "size": [1640, 740], "exclude": avoid},
            "emit": {"rate": 3 if rich else 1.5, "prewarm": False},
            "life": {"range": [0.8, 1.3]},
            "size": {"range": [12, 21] if rich else [12, 18]},
            "velocity": [{"range": [-14, 14]}, {"range": [-30, -10]}],
            "tint": {"between": [list(light), [1, 1, 1]]},
            "sizeOverLife": {"ease": "smooth", "keys": [[0, .4], [.16, 1.08], [1, .75]]},
            "alpha": {"fadeIn": .15, "fadeOut": .25, "peak": .46 if rich else .3},
        },
    }
    if rich:
        for edge, line_y, direction in (("top", y_top, -1), ("bottom", y_bot, 1)):
            layers[f"rule-sparks-{edge}"] = {
                "type": "particles", "order": 9, "texture": "solid", "blend": "add",
                "pos": [960, line_y],
                "shape": {"type": "box", "size": [1640, 4]},
                "emit": {"rate": 3.5},
                "life": {"range": [0.9, 1.5]},
                "size": {"range": [4, 8]},
                "velocity": [{"range": [-12, 12]},
                             {"range": [direction * 22, direction * 48]}],
                "tint": {"between": [list(light), [1, 1, 1]]},
                "sizeOverLife": {"ease": "smooth", "keys": [[0, .3], [.16, 1.15], [1, .8]]},
                "alpha": {"fadeIn": .15, "fadeOut": .25, "peak": .85},
            }
    return layers


def _build_scenes(timing, textures_dir, atlas):
    success_timing = json.loads((timing / "success.json").read_bytes())
    failed_timing = json.loads((timing / "failed.json").read_bytes())
    ap_accent = (80 / 255, 229 / 255, 244 / 255)
    ap_light = (186 / 255, 245 / 255, 252 / 255)
    fc_accent = (120 / 255, 236 / 255, 170 / 255)
    fc_light = (203 / 255, 251 / 255, 224 / 255)
    fail_accent = (1.0, 79 / 255, 109 / 255)
    fail_light = (1.0, 172 / 255, 187 / 255)

    def success(accent, light, words, name, timing_data):
        entries, glow, widths, heights, gap = _make_title(
            textures_dir, name, words, WORD_GAP)
        assert gap == WORD_GAP
        total = widths[0] + gap + widths[1]
        left = 960 - total / 2
        x1 = left + widths[0] / 2
        x2 = left + widths[0] + gap + widths[1] / 2
        line_off = max(heights) / 2 + 92
        y_top, y_bot = 540 - line_off, 540 + line_off
        word_layers = [
            {
                "pos": [{"from": x1 - 70, "to": x1, "at": [.10, .34], "ease": "smooth"}, 540],
                "scale": [
                    _smooth([[.10, .92], [.30, 1.012], [.42, 1]]),
                    _smooth([[.10, .84], [.30, 1.025], [.42, 1]]),
                ],
                "opacity": {"from": 0, "to": 1, "at": [.10, .24], "ease": "smooth"},
            },
            {
                "pos": [{"from": x2 + 70, "to": x2, "at": [.16, .40], "ease": "smooth"}, 540],
                "scale": [
                    _smooth([[.16, .92], [.36, 1.012], [.48, 1]]),
                    _smooth([[.16, .84], [.36, 1.025], [.48, 1]]),
                ],
                "opacity": {"from": 0, "to": 1, "at": [.16, .30], "ease": "smooth"},
            },
        ]
        return _stage(
            accent, light, y_top, y_bot,
            band_alpha=.095, grid_opacity=.18, tick_opacity=.42,
            line_accent_opacity=.80, line_core_opacity=.96, line_core_color=light,
            overshoot=.008, glint_peak_top=.82, glint_peak_bot=.68, sweep_peak=.090,
            title_glow_peak=.60, word_entries=entries, word_layers=word_layers,
            word_color=(1, 1, 1), glow=glow, duration=timing_data["duration"],
            shade=timing_data["shade"], opacity=timing_data["opacity"],
            atlas=atlas, particle_layers=_ending_particles(accent, light, y_top, y_bot, rich=True))

    scenes = {
        "ap": success(ap_accent, ap_light, ("All", "Perfect"), "ap", success_timing),
        "fc": success(fc_accent, fc_light, ("Full", "Combo"), "fc", success_timing),
    }

    entries, glow, widths, heights, _ = _make_title(
        textures_dir, "failed", ("Failed",), 0)
    line_off = heights[0] / 2 + 92
    y_top, y_bot = 540 - line_off, 540 + line_off
    word_layers = [{
        "pos": [960, 540],
        "opacity": {"from": 0, "to": 1, "at": [.10, .36], "ease": "smooth"},
    }]
    scenes["failed"] = _stage(
        fail_accent, fail_light, y_top, y_bot,
        band_alpha=.070, grid_opacity=.13, tick_opacity=.26,
        line_accent_opacity=.62, line_core_opacity=.90,
        line_core_color=(1.0, .93, .94), overshoot=.004,
        glint_peak_top=.44, glint_peak_bot=.34, sweep_peak=.050,
        title_glow_peak=.38, word_entries=entries, word_layers=word_layers,
        word_color=(1, .94, .95), glow=glow, duration=failed_timing["duration"],
        shade=failed_timing["shade"], opacity=failed_timing["opacity"], atlas=atlas,
        particle_layers=_ending_particles(fail_accent, fail_light, y_top, y_bot, rich=False),
        show_ruler=False, show_glint=False, show_sweep=False, simple_entrance=True)
    return scenes


def prepare_endings(timing, outputs):
    from ..theme import write_definition

    base = outputs["ap"].parent
    if any(path.parent != base for path in outputs.values()):
        raise ValueError("Ending outputs must share a directory")
    textures = base / "textures"
    textures.mkdir(parents=True, exist_ok=True)
    atlas = _make_shared_textures(textures)
    scenes = _build_scenes(timing, textures, atlas)
    for kind, path in outputs.items():
        write_definition(path, scenes[kind])

    for name in ("_common.json", "mesh.bin"):
        stale = base / name
        if stale.is_file():
            stale.unlink()
    for name in ("ap.png", "fc.png", "glow.png", "failed.png", "banner.png",
                 "down.png", "mid.png", "rays.png", "up.png"):
        stale = textures / name
        if stale.is_file():
            stale.unlink()
