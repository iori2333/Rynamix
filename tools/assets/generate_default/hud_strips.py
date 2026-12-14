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


def write_progress(output):
    # Keep the square tip on the completed side of the progress point.
    width = 45
    center = width // 2
    body = Image.new("RGBA", (1, 5), "white")
    head = Image.new("RGBA", (width, body.height))
    head.paste("white", (0, 0, center + 1, body.height))

    directory = output / "layout/progress/core"
    directory.mkdir(parents=True, exist_ok=True)
    body.save(directory / "body.png")
    head.save(directory / "head.png")


def write_hud_strips(output):
    for name, ends, thickness in (
        ("piano", ("left", "right"), 7),
        ("side", ("bottom", "top"), 5),
    ):
        directory = output / "layout" / name / "core"
        directory.mkdir(parents=True, exist_ok=True)
        body = Image.new("RGBA", (1, thickness), "white")
        body.save(directory / "body.png")
        cap = Image.new("RGBA", (16, thickness), "white")
        for part in ends:
            cap.save(directory / f"{part}.png")
    write_progress(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=Path("work/asset-staging/hud"))
    write_hud_strips(parser.parse_args().out)
