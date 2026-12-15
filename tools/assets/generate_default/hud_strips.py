"""Generate the default segmented judgment lines and song progress textures."""

import argparse
from pathlib import Path

from PIL import Image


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
    return ("layout/progress/core/body.png", "layout/progress/core/head.png")


def write_hud_strips(output):
    written = []
    for name, ends, thickness in (
        ("piano", ("left", "right"), 7),
        ("side", ("bottom", "top"), 5),
    ):
        directory = output / "layout" / name / "core"
        directory.mkdir(parents=True, exist_ok=True)
        body = Image.new("RGBA", (1, thickness), "white")
        body.save(directory / "body.png")
        written.append(f"layout/{name}/core/body.png")
        cap = Image.new("RGBA", (16, thickness), "white")
        for part in ends:
            cap.save(directory / f"{part}.png")
            written.append(f"layout/{name}/core/{part}.png")
    written.extend(write_progress(output))
    return tuple(written)


if __name__ == "__main__":
    repository = Path(__file__).resolve().parents[3]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=repository / "assets/v1/themes/default")
    write_hud_strips(parser.parse_args().out)
