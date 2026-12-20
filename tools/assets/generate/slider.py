"""Draw the default theme's Mixer slider body and frame."""

from PIL import Image

WHITE = (244, 253, 254, 255)
CYAN = (36, 196, 216, 255)
SIZE = (87, 242)
FRAME_BOUNDS = (17, 17, 70, 225)
BODY_BOUNDS = (20, 20, 67, 222)
END_KEY = (3, 5)
BARS = (7, 29, 4, 8)


def slider_parts():
    frame = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    frame.paste(WHITE, FRAME_BOUNDS)

    body = Image.new("RGBA", SIZE, (0, 0, 0, 0))
    ix0, iy0, ix1, iy1 = BODY_BOUNDS
    body.paste(CYAN, (ix0, iy0, ix1, iy1))
    inset, thickness = END_KEY
    body.paste(WHITE, (ix0 + inset, iy0 + inset, ix1 - inset, iy0 + inset + thickness))
    body.paste(WHITE, (ix0 + inset, iy1 - inset - thickness, ix1 - inset, iy1 - inset))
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
