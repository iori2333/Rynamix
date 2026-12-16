"""Draw the default theme's Mixer slider body and frame."""

from PIL import Image

WHITE = (244, 253, 254, 255)
AQUA = (149, 237, 239, 255)
CYAN = (101, 222, 231, 255)
DARK = (32, 156, 170, 255)
SIZE = (87, 242)
FRAME_BOUNDS = (17, 17, 70, 225)
BODY_BOUNDS = (21, 21, 66, 221)
BANDS = ((AQUA, 8), (CYAN, 11), (DARK, 5))
BARS = (7, 29, 4, 8)


def slider_parts():
    frame = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    x0, y0, x1, y1 = FRAME_BOUNDS
    frame.paste(WHITE, (x0, y0, x1, y1))

    body = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    ix0, iy0, ix1, iy1 = BODY_BOUNDS
    body.paste(DARK, (ix0, iy0, ix1, iy1))
    y = iy0
    for color, height in BANDS:
        body.paste(color, (ix0, y, ix1, y + height))
        y += height
    y = iy1
    for color, height in BANDS:
        y -= height
        body.paste(color, (ix0, y, ix1, y + height))
    count, width, height, gap = BARS
    total = count * height + (count - 1) * gap
    top = 121 - total // 2
    left = 43 - width // 2
    for i in range(count):
        y = top + i * (height + gap)
        body.paste(WHITE, (left, y, left + width, y + height))
    return {"body": body, "frame": frame}


def prepare_slider(outputs):
    parts = slider_parts()
    for key, path in outputs.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        parts[key].save(path)
