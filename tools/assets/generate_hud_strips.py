"""Generate the default segmented judgment lines and song progress textures."""

import argparse
from pathlib import Path

from PIL import Image


def hud_image_path(name):
    for prefix, directory in (
        ("note-tap-", "notes/tap"), ("note-chain-", "notes/chain"),
        ("note-hold-", "notes/hold"), ("judgment-piano-", "layout/piano"),
        ("judgment-side-", "layout/side"), ("progress-", "layout/progress"),
        ("mixer-slider.", "layout"), ("_mp_noteEffect_", "notes"),
        ("_mp_note_effect_particle.", "notes"), ("grade_", "grade"),
    ):
        if name.startswith(prefix):
            return Path(directory) / name
    return Path(name)


def save_hud_image(output, name, image):
    path = hud_image_path(name)
    target = output / path
    target.parent.mkdir(parents=True, exist_ok=True)
    image.save(target)
    return path.as_posix()


def sample(stops, at):
    for (start, first), (end, last) in zip(stops, stops[1:]):
        if at <= end:
            t = (at - start) / (end - start)
            return tuple(a + (b - a) * t for a, b in zip(first, last))
    return stops[-1][1]


def color(glow_alpha):
    return .12, .92, 1, glow_alpha


def line_pixels(half_width, opacity, height):
    white = (1, 1, 1, 1)
    stops = ((0, color(0)), (.16, color(opacity * .2)),
             (.5 - half_width - .025, color(opacity)), (.5 - half_width, white),
             (.5 + half_width, white), (.5 + half_width + .025, color(opacity)),
             (.84, color(opacity * .2)), (1, color(0)))
    body = Image.new("RGBA", (1, height))
    body.putdata([tuple(round(channel * 255) for channel in sample(stops, y / (height - 1)))
                  for y in range(height)])
    return body


def progress_pixels():
    piano_height = 41 * 2 / 3
    core = (229 / 255, 249 / 255, 1, 1)
    height = 3 + .415 * piano_height
    vertical = ((0, core), (3, core), (3 + .025 * piano_height, color(.43)),
                (3 + .255 * piano_height, color(.43 * .2)), (height, color(0)))
    horizontal = ((-8, (1,)), (-4, (235 / 255,)), (0, (158 / 255,)),
                  (6, (65 / 255,)), (12, (14 / 255,)), (15, (0,)))
    rows = round(height * 4)
    columns = 23 * 4
    row_colors = [sample(vertical, height * y / (rows - 1)) for y in range(rows)]
    head_fade = [sample(horizontal, -8 + 23 * x / (columns - 1))[0] for x in range(columns)]

    body = Image.new("RGBA", (1, rows))
    body.putdata([tuple(round(channel * 255) for channel in rgba) for rgba in row_colors])
    head = Image.new("RGBA", (columns, rows))
    head.putdata([(round(r * 255), round(g * 255), round(b * 255), round(a * fade * 255))
                  for r, g, b, a in row_colors for fade in head_fade])
    return body, head


def write_hud_strips(output):
    for name, width, opacity, height in (("piano", .085, .43, 41), ("side", .064, .33, 39)):
        body = line_pixels(width, opacity, height * 4)
        cap = body.resize((16 * 4, body.height), Image.Resampling.NEAREST)
        save_hud_image(output, f"judgment-{name}-body.png", body)
        save_hud_image(output, f"judgment-{name}-start.png", cap)
        save_hud_image(output, f"judgment-{name}-end.png", cap)
    body, head = progress_pixels()
    save_hud_image(output, "progress-body.png", body)
    save_hud_image(output, "progress-head.png", head)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=Path("work/asset-staging/hud"))
    write_hud_strips(parser.parse_args().out)
