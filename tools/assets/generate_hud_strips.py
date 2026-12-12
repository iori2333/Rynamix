"""Generate the default segmented judgment lines and song progress textures."""

import argparse
from pathlib import Path

from PIL import Image


def hud_image_path(name):
    for prefix, directory in (
        ("note-tap-", "notes/tap"), ("note-chain-", "notes/chain"),
        ("note-hold-", "notes/hold"),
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


def line_glow(core_height, opacity, height):
    edge = .5 - core_height / (2 * height)
    stops = ((0, color(0)), (.16, color(opacity * .2)),
             (edge - .025, color(opacity)), (edge, (1, 1, 1, 1)))
    # The two layers can land on different pixel boundaries after scaling.
    # Extend the innermost glow color behind the opaque core.
    glow = Image.new("RGBA", (1, height))
    for y in range((height + 1) // 2):
        at = min((y + .5) / height, edge - .5 / height)
        rgba = sample(stops, at)
        pixel = tuple(round(channel * 255) for channel in rgba)
        glow.putpixel((0, y), pixel)
        glow.putpixel((0, height - 1 - y), pixel)
    return glow


def write_progress(output):
    # Both heads pivot at the progress point. The solid lead-in preserves the
    # original asymmetric fade without an asset-specific offset in the HUD.
    horizontal = ((-15, (1,)), (-8, (1,)), (-4, (235 / 255,)), (0, (158 / 255,)),
                  (6, (65 / 255,)), (12, (14 / 255,)), (15, (0,)))
    fade = [sample(horizontal, x + .5)[0] for x in range(-15, 15)]
    core = (229 / 255, 249 / 255, 1, 1)
    vertical = ((3, core), (3.68, color(.43)), (10, color(.43 * .2)), (14, color(0)))
    halo = [sample(vertical, y + .5) for y in range(3, 14)]
    # Overlap one row while keeping the top of the fading head transparent.
    glow = [(0, 0, 0, 0)] * 2 + [halo[0]] + halo
    for layer, rows in (("core", [core] * 3), ("glow", glow)):
        directory = output / "layout/progress" / layer
        directory.mkdir(parents=True, exist_ok=True)
        for part, weights in (("body", [1]), ("head", fade)):
            image = Image.new("RGBA", (len(weights), len(rows)))
            image.putdata([(round(r * 255), round(g * 255), round(b * 255), round(a * weight * 255))
                           for r, g, b, a in rows for weight in weights])
            image.save(directory / f"{part}.png")


def write_hud_strips(output):
    for name, ends, thickness, opacity, height in (
        ("piano", ("left", "right"), 7, .43, 41),
        ("side", ("bottom", "top"), 5, .33, 39),
    ):
        core = Image.new("RGBA", (1, thickness), "white")
        glow = line_glow(thickness, opacity, height)
        for layer, body in (("core", core), ("glow", glow)):
            directory = output / "layout" / name / layer
            directory.mkdir(parents=True, exist_ok=True)
            body.save(directory / "body.png")
            cap = body.resize((16, body.height), Image.Resampling.NEAREST)
            for part in ends:
                cap.save(directory / f"{part}.png")
    write_progress(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=Path("work/asset-staging/hud"))
    write_hud_strips(parser.parse_args().out)
