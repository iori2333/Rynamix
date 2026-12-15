"""Generate the shared Rynamix application icon for all platforms.

The large cover icon is used by launcher icons and the Windows executable;
the simplified small icon is used for desktop title bars and small ICO sizes.
"""

import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from tools.assets.generate_default.font_sources import font_source

REPOSITORY = Path(__file__).resolve().parents[1]
ANDROID_RES = REPOSITORY / "android/app/src/main/res"
DESKTOP_ICO = REPOSITORY / "desktop/app_icon.ico"
DESKTOP_ICON_DATA = REPOSITORY / "packages/rdnx-platform/src/desktop/app_icon_data.inc"
HARMONY_ICONS = (
    REPOSITORY / "harmonyos/AppScope/resources/base/media/app_icon.png",
    REPOSITORY / "harmonyos/entry/src/main/resources/base/media/app_icon.png",
)

DESIGN_SIZE = 1024
COVER_MARK_HEIGHT = 590
COVER_SHADOW_OFFSET = 26
SMALL_MARK_HEIGHT = 0.66
SMALL_SHADOW_OFFSET = 0.035
SMALL_CENTER_Y = 0.485
SLANT = math.tan(math.radians(12))
FONT_WEIGHT = 900
INK_COLOR = (239, 250, 255)
SHADOW_COLOR = (80, 229, 236)
ADAPTIVE_VISIBLE_FRACTION = 72 / 108


def _background(size, stripes=True):
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / (size - 1)
    top = np.array([7, 18, 28], dtype=np.float32)
    bottom = np.array([11, 40, 51], dtype=np.float32)
    t = np.clip(x * 0.5 + y * 0.5, 0, 1)
    rgb = top[None, None, :] * (1 - t[..., None]) + bottom[None, None, :] * t[..., None]

    glow = np.clip(1 - np.sqrt((x - 0.78) ** 2 + (y - 0.28) ** 2) / 0.78, 0, 1) ** 2
    rgb += glow[..., None] * np.array([9, 48, 60], dtype=np.float32) * 0.5

    if stripes:
        period = 0.34
        band = (x * 0.85 - y * 0.52 + 0.1) % period
        signed = np.minimum(band, 0.042 - band)
        alpha = np.clip(signed / (1.2 / size) + 0.5, 0, 1)
        rgb += alpha[..., None] * np.array([22, 78, 92], dtype=np.float32) * 0.35

    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")


def _mark_mask(height):
    font_px = max(12, int(height * 4))
    font = ImageFont.truetype(str(font_source("Orbitron-Variable.ttf")), font_px)
    font.set_variation_by_axes([FONT_WEIGHT])
    bbox = font.getbbox("R")
    width = bbox[2] - bbox[0]
    glyph_height = bbox[3] - bbox[1]
    pad = max(4, font_px // 12)
    upright = Image.new("L", (width + pad * 2, glyph_height + pad * 2), 0)
    ImageDraw.Draw(upright).text((pad - bbox[0], pad - bbox[1]), "R", font=font, fill=255)
    skew = SLANT * upright.height
    sheared = upright.transform(
        (int(round(upright.width + skew)), upright.height),
        Image.Transform.AFFINE,
        (1, SLANT, -skew, 0, 1, 0),
        resample=Image.Resampling.BICUBIC,
    )
    alpha = np.asarray(sheared)
    ys, xs = np.nonzero(alpha > 4)
    mask = Image.fromarray(alpha[ys.min():ys.max() + 1, xs.min():xs.max() + 1], "L")
    width = max(1, int(round(mask.width * height / mask.height)))
    return mask.resize((width, height), Image.Resampling.LANCZOS)


def _draw_mark(canvas, center_x, center_y, height, shadow_offset):
    mask = _mark_mask(int(round(height)))
    x = int(round(center_x - mask.width / 2))
    y = int(round(center_y - mask.height / 2))
    offset = int(round(shadow_offset))

    shadow_alpha = Image.new("L", canvas.size, 0)
    shadow_alpha.paste(mask, (x + offset, y + offset))
    core_alpha = Image.new("L", canvas.size, 0)
    core_alpha.paste(mask, (x, y))

    shadow = Image.new("RGBA", canvas.size, SHADOW_COLOR + (255,))
    shadow.putalpha(shadow_alpha)
    core = Image.new("RGBA", canvas.size, INK_COLOR + (255,))
    core.putalpha(core_alpha)
    canvas.alpha_composite(shadow)
    canvas.alpha_composite(core)


def _rounded(icon, radius_ratio=0.21):
    size = icon.width
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        (0, 0, size - 1, size - 1), radius=int(round(size * radius_ratio)), fill=255
    )
    icon.putalpha(mask)
    return icon


def cover_icon(size, rounded=False):
    icon = _background(size, stripes=True)
    scale = size / DESIGN_SIZE
    _draw_mark(
        icon,
        size * 0.5,
        size * 0.492,
        COVER_MARK_HEIGHT * scale,
        COVER_SHADOW_OFFSET * scale,
    )
    if rounded:
        _rounded(icon, 0.2)
    return icon


def adaptive_background(size):
    return _background(size, stripes=True)


def adaptive_foreground(size):
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    visible = size * ADAPTIVE_VISIBLE_FRACTION
    origin = (size - visible) / 2
    scale = visible / DESIGN_SIZE
    _draw_mark(
        layer,
        origin + DESIGN_SIZE * 0.5 * scale,
        origin + DESIGN_SIZE * 0.492 * scale,
        COVER_MARK_HEIGHT * scale,
        COVER_SHADOW_OFFSET * scale,
    )
    return layer


def small_icon(size):
    supersample = 8
    canvas_size = size * supersample
    icon = _background(canvas_size, stripes=False)
    _draw_mark(
        icon,
        canvas_size * 0.5,
        canvas_size * SMALL_CENTER_Y,
        canvas_size * SMALL_MARK_HEIGHT,
        canvas_size * SMALL_SHADOW_OFFSET,
    )
    _rounded(icon, 0.21)
    return icon.resize((size, size), Image.Resampling.LANCZOS)


def _save_ico(target):
    sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
    frames = {}
    for size in sizes:
        frames[size] = small_icon(size) if size <= 48 else cover_icon(size, rounded=True)
    target.parent.mkdir(parents=True, exist_ok=True)
    frames[256].save(
        target,
        format="ICO",
        sizes=[(size, size) for size in sizes],
        append_images=[frames[size] for size in sizes if size != 256],
    )


def _save_icon_data(target, size=32):
    data = small_icon(size).tobytes()
    rows = []
    for offset in range(0, len(data), 16):
        chunk = ", ".join(f"0x{value:02x}" for value in data[offset:offset + 16])
        rows.append(f"    {chunk},")
    text = (
        "// Generated by tools.app_icon. Do not edit.\n"
        "#pragma once\n"
        "namespace dnx::platform::app_icon {\n"
        f"inline constexpr int kSize = {size};\n"
        "inline constexpr unsigned char kRgba[kSize * kSize * 4] = {\n"
        + "\n".join(rows)
        + "\n};\n"
        "} // namespace dnx::platform::app_icon\n"
    )
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(text, encoding="utf-8", newline="\n")


def _save_png(image, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    image.save(target, format="PNG", optimize=True)


def generate():
    densities = {
        "mdpi": 48,
        "hdpi": 72,
        "xhdpi": 96,
        "xxhdpi": 144,
        "xxxhdpi": 192,
    }
    for density, size in densities.items():
        _save_png(
            cover_icon(size, rounded=True),
            ANDROID_RES / f"mipmap-{density}" / "ic_launcher.png",
        )

    adaptive_size = 432
    _save_png(
        adaptive_background(adaptive_size),
        ANDROID_RES / "drawable-xxxhdpi" / "ic_launcher_background.png",
    )
    _save_png(
        adaptive_foreground(adaptive_size),
        ANDROID_RES / "drawable-xxxhdpi" / "ic_launcher_foreground.png",
    )
    adaptive_xml = ANDROID_RES / "mipmap-anydpi-v26" / "ic_launcher.xml"
    adaptive_xml.parent.mkdir(parents=True, exist_ok=True)
    adaptive_xml.write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
        '    <background android:drawable="@drawable/ic_launcher_background" />\n'
        '    <foreground android:drawable="@drawable/ic_launcher_foreground" />\n'
        "</adaptive-icon>\n",
        encoding="utf-8",
        newline="\n",
    )

    for target in HARMONY_ICONS:
        _save_png(cover_icon(1024), target)

    _save_ico(DESKTOP_ICO)
    _save_icon_data(DESKTOP_ICON_DATA)


if __name__ == "__main__":
    generate()
