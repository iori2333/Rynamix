"""Generate the default theme's startup logo and looping startup animation."""

import math
import random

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

SCENE_DURATION = 8.0  # 16 beats at 120 BPM (0.5s per beat)
BEAT = .5
CYAN = (36 / 255, 196 / 255, 216 / 255)
LIGHT = (149 / 255, 237 / 255, 239 / 255)
WHITE = (244 / 255, 253 / 255, 254 / 255)
EMERALD = (29 / 255, 196 / 255, 143 / 255)
CORAL = (244 / 255, 75 / 255, 105 / 255)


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
    # 4x4 pure white solid texture (tinted per layer).
    Image.fromarray(np.full((4, 4, 4), 255, dtype=np.uint8), "RGBA").save(directory / "solid.png")

    # Crisp right-angled hollow square particle.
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


def _track(keys, smooth=False):
    rounded = [[round(t, 4), round(v, 5)] for t, v in keys]
    if any(rounded[i][0] >= rounded[i + 1][0] for i in range(len(rounded) - 1)):
        raise ValueError(f"Non-monotonic keyframes: {rounded}")
    return {"interpolation": "smoothStep", "keys": rounded} if smooth else {"keys": rounded}


def _in_clear_zone(x, y):
    in_logo = 470 < x < 1450 and 350 < y < 610
    in_prompt = 660 < x < 1260 and 760 < y < 845
    return in_logo or in_prompt


def _pick_position(rng, margin_x=60, margin_y=60):
    for _ in range(50):
        x = rng.uniform(margin_x, 1920 - margin_x)
        y = rng.uniform(margin_y, 1080 - margin_y)
        if not _in_clear_zone(x, y):
            return x, y
    return rng.uniform(margin_x, 420), rng.uniform(margin_y, 1080 - margin_y)


def _sample_pulse(t, period, phase_offset=0.0, duty=.32):
    """Rhythmic beat pulse with snappy attack and smooth decay."""
    phase = ((t - phase_offset) % period) / period
    if phase >= duty:
        return 0.0
    attack = duty * .25
    if phase < attack:
        return phase / attack
    s = 1.0 - (phase - attack) / (duty - attack)
    return s * s


def _rhythmic_drift_tracks(start, life, x0, y0, dx, dy, peak, *,
                           scale_lo=.72, scale_hi=1.0, rot0=0.0, drot=0.0,
                           beat_period=BEAT * 2, beat_offset=0.0,
                           beat_scale=.35, beat_op=.45, sway_x=0.0,
                           duration=SCENE_DURATION):
    """Build seamlessly looping rhythmic tracks over [0, duration]."""
    fade_in = life * .16
    fade_out = life * .20

    def envelope(age):
        if age <= 0 or age >= life:
            return 0.0
        if age < fade_in:
            s = age / fade_in
            return s * s * (3 - 2 * s)
        if age > life - fade_out:
            s = (life - age) / fade_out
            return s * s * (3 - 2 * s)
        return 1.0

    def eval_at(t):
        age = (t - start) % duration
        if age >= life:
            return None
        p = age / life
        env = envelope(age)
        pulse = _sample_pulse(t, beat_period, beat_offset) if beat_period else 0.0
        x = x0 + dx * p + sway_x * math.sin(2 * math.pi * t / duration + start)
        y = y0 + dy * p
        scale = scale_lo + (scale_hi - scale_lo) * math.sin(p * math.pi) + beat_scale * pulse * env
        op = min(1.0, peak * env * (1.0 + beat_op * pulse))
        rot = rot0 + drot * p
        return x, y, scale, op, rot

    step = BEAT / 4.0  # 1/16 note resolution for crisp rhythmic groove
    times = {0.0, duration}
    t = 0.0
    while t < duration - 1e-4:
        times.add(round(t, 4))
        t += step
    for mark in (start, start + fade_in, start + life - fade_out, start + life):
        times.add(round(mark % duration, 4))
    ordered = sorted(times)
    xs, ys, ss, ops, rots = [], [], [], [], []
    for t in ordered:
        sample = eval_at(t)
        if sample is None:
            xs.append((t, x0))
            ys.append((t, y0))
            ss.append((t, scale_lo))
            ops.append((t, 0.0))
            rots.append((t, rot0))
        else:
            x, y, s, op, rot = sample
            xs.append((t, x))
            ys.append((t, y))
            ss.append((t, s))
            ops.append((t, op))
            rots.append((t, rot))
    for arr in (xs, ys, ss, ops, rots):
        arr[-1] = (duration, arr[0][1])

    tracks = {
        "x": _track(xs),
        "y": _track(ys),
        "scaleX": _track(ss),
        "scaleY": _track(ss),
        "opacity": _track(ops),
    }
    if drot != 0.0 or rot0 != 0.0:
        tracks["rotation"] = _track(rots)
    return tracks


def _beat_burst_tracks(beat_t, life, x0, y0, dx, dy, peak, s0, s_peak, s_end, rot0=0.0, drot=0.0):
    """Short punchy beat-synced spark or expanding hollow pulse inside [0, SCENE_DURATION]."""
    t0 = beat_t
    t_peak = min(SCENE_DURATION - .02, t0 + .09)
    t_end = min(SCENE_DURATION, t0 + life)
    tracks = {
        "x": _track([[t0, x0], [t_end, x0 + dx]]),
        "y": _track([[t0, y0], [t_end, y0 + dy]]),
        "scaleX": _track([[t0, s0], [t_peak, s_peak], [t_end, s_end]], smooth=True),
        "scaleY": _track([[t0, s0], [t_peak, s_peak], [t_end, s_end]], smooth=True),
        "opacity": _track([[t0, 0.0], [t_peak, peak], [t_end, 0.0]], smooth=True),
    }
    if drot != 0.0 or rot0 != 0.0:
        tracks["rotation"] = _track([[t0, rot0], [t_end, rot0 + drot]])
    return tracks


def startup_scene(atlas):
    """Build the default looping startup particle scene drawn over startup.background."""
    layers = {}

    rng = random.Random(2026)
    cool_palette = [CYAN, CYAN, LIGHT, LIGHT, WHITE]
    accent_palette = [CYAN, CYAN, LIGHT, WHITE, EMERALD, CORAL]

    # 1. Deep backdrop large geometric hollow & solid blocks (depth + downbeat breath).
    for index in range(12):
        x, y = _pick_position(rng, margin_x=100, margin_y=100)
        life = rng.uniform(5.8, 7.2)
        start = round(((index + .2) / 12.0) * SCENE_DURATION / BEAT) * BEAT
        start = max(.25, min(SCENE_DURATION - .25, start))
        size = round(rng.uniform(28.0, 48.0), 2)
        hollow = index % 3 != 0
        color = CYAN if index % 2 == 0 else LIGHT
        rot0 = rng.uniform(0, 90)
        drot = rng.choice((-1, 1)) * rng.uniform(25, 55)
        layers[f"particle-deep-{index + 1}"] = {
            "type": "sprite", "texture": "hollow" if hollow else "solid", "order": 1,
            "size": [size, size], "pivot": [.5, .5], "color": list(color),
            "tracks": _rhythmic_drift_tracks(
                start, life, x, y, rng.uniform(-24, 24), rng.uniform(-90, -45),
                rng.uniform(.14, .24) if hollow else rng.uniform(.08, .15),
                scale_lo=.80, scale_hi=1.05, rot0=rot0, drot=drot,
                beat_period=BEAT * 4, beat_offset=(index % 2) * BEAT * 2,
                beat_scale=.22, beat_op=.55, sway_x=rng.uniform(-14, 14)),
        }

    # 2. Ambient crisp micro-squares drifting steadily across the full field.
    for index in range(24):
        x, y = _pick_position(rng, margin_x=50, margin_y=60)
        life = rng.uniform(5.4, 7.0)
        start = ((index + .3) / 24.0) * SCENE_DURATION
        start = max(.2, min(SCENE_DURATION - .2, start))
        size = round(rng.uniform(4.5, 8.0), 2)
        color = cool_palette[rng.randrange(len(cool_palette))]
        layers[f"particle-dust-{index + 1}"] = {
            "type": "sprite", "texture": "solid", "order": 2,
            "size": [size, size], "pivot": [.5, .5], "color": list(color),
            "tracks": _rhythmic_drift_tracks(
                start, life, x, y, rng.uniform(-22, 22), rng.uniform(-125, -70),
                rng.uniform(.26, .52), scale_lo=.70, scale_hi=1.0,
                beat_period=BEAT * 2, beat_offset=(index % 4) * BEAT * .5,
                beat_scale=.28, beat_op=.35),
        }

    # 3. Midground rhythmic solid squares (pulse crisply on 120 BPM beats with note palette accents).
    for index in range(24):
        x, y = _pick_position(rng, margin_x=80, margin_y=90)
        life = rng.uniform(5.5, 7.0)
        start = round(((index + .5) / 24.0) * SCENE_DURATION / BEAT) * BEAT
        start = max(.25, min(SCENE_DURATION - .25, start))
        size = round(rng.uniform(8.5, 14.5), 2)
        color = accent_palette[rng.randrange(len(accent_palette))] if index % 4 == 0 else cool_palette[rng.randrange(len(cool_palette))]
        rot0 = 45.0 if index % 3 == 0 else 0.0
        drot = rng.choice((-1, 1)) * rng.uniform(20, 60) if index % 3 == 0 else 0.0
        layers[f"particle-solid-{index + 1}"] = {
            "type": "sprite", "texture": "solid", "order": 3,
            "size": [size, size], "pivot": [.5, .5], "color": list(color),
            "tracks": _rhythmic_drift_tracks(
                start, life, x, y, rng.uniform(-34, 34), rng.uniform(-180, -110),
                rng.uniform(.38, .66), scale_lo=.75, scale_hi=1.0,
                rot0=rot0, drot=drot,
                beat_period=BEAT if index % 2 == 0 else BEAT * 2,
                beat_offset=(index % 2) * BEAT,
                beat_scale=.48, beat_op=.55, sway_x=rng.uniform(-10, 10)),
        }

    # 4. Crisp rotating hollow squares pulsing in sync with the groove.
    for index in range(18):
        x, y = _pick_position(rng, margin_x=90, margin_y=90)
        life = rng.uniform(5.6, 7.1)
        start = max(.25, min(SCENE_DURATION - .25, ((index + .4) / 18.0) * SCENE_DURATION))
        size = round(rng.uniform(15.0, 26.0), 2)
        color = accent_palette[rng.randrange(len(accent_palette))] if index % 5 == 0 else cool_palette[rng.randrange(len(cool_palette))]
        rot0 = rng.uniform(0, 90)
        drot = rng.choice((-1, 1)) * rng.uniform(40, 85)
        layers[f"particle-hollow-{index + 1}"] = {
            "type": "sprite", "texture": "hollow", "order": 4,
            "size": [size, size], "pivot": [.5, .5], "color": list(color),
            "tracks": _rhythmic_drift_tracks(
                start, life, x, y, rng.uniform(-26, 26), rng.uniform(-130, -65),
                rng.uniform(.32, .56), scale_lo=.78, scale_hi=1.05,
                rot0=rot0, drot=drot,
                beat_period=BEAT * 2, beat_offset=(index % 2) * BEAT,
                beat_scale=.35, beat_op=.45),
        }

    # 5. Punchy 120 BPM beat sparks (popping brightly on every 0.5s beat).
    for beat_index in range(16):
        beat_t = beat_index * BEAT
        x, y = _pick_position(rng, margin_x=110, margin_y=120)
        size = round(rng.uniform(9.0, 14.0), 2)
        downbeat = beat_index % 4 == 0
        color = WHITE if downbeat else (LIGHT if beat_index % 2 == 0 else CYAN)
        life = min(.95, SCENE_DURATION - beat_t)
        layers[f"beat-spark-{beat_index + 1}"] = {
            "type": "sprite", "texture": "solid", "blend": "add", "order": 5,
            "size": [size, size], "pivot": [.5, .5], "color": list(color),
            "tracks": _beat_burst_tracks(
                beat_t, life, x, y, rng.uniform(-28, 28), rng.uniform(-135, -75),
                .90 if downbeat else .70, .25, 1.50 if downbeat else 1.25, .40,
                rot0=45.0 if downbeat else 0.0, drot=rng.choice((-1, 1)) * 55.0),
        }

    # 6. Expanding hollow square pulse blooms on every 2nd beat (1.0s groove).
    for pulse_index in range(8):
        beat_t = pulse_index * (BEAT * 2)
        x, y = _pick_position(rng, margin_x=140, margin_y=140)
        size = round(rng.uniform(20.0, 28.0), 2)
        color = WHITE if pulse_index % 4 == 0 else (CYAN if pulse_index % 2 == 0 else LIGHT)
        life = min(1.25, SCENE_DURATION - beat_t)
        layers[f"beat-ring-{pulse_index + 1}"] = {
            "type": "sprite", "texture": "hollow", "blend": "add", "order": 5,
            "size": [size, size], "pivot": [.5, .5], "color": list(color),
            "tracks": _beat_burst_tracks(
                beat_t, life, x, y, rng.uniform(-14, 14), rng.uniform(-55, -25),
                .68, .45, 1.55, 2.25,
                rot0=rng.uniform(0, 45), drot=rng.choice((-1, 1)) * 30.0),
        }

    return {
        "duration": SCENE_DURATION,
        "loop": True,
        "tracks": {"opacity": 1, "shade": 0},
        "textures": atlas,
        "layers": layers,
    }


def prepare_startup(target):
    target.parent.mkdir(parents=True, exist_ok=True)
    startup_logo().save(target)


def prepare_startup_animation(target):
    from ..theme import write_definition

    atlas = _write_scene_textures(target.parent / "textures")
    write_definition(target, startup_scene(atlas))
