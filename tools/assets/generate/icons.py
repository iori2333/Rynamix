"""Copy the default theme's source SVG icons into built theme directories."""

import shutil
from pathlib import Path

ICON_SOURCE = Path(__file__).with_name("icons")


def prepare_icons(outputs):
    copied = set()

    for path in outputs.values():
        if path in copied:
            continue
        copied.add(path)
        source = ICON_SOURCE / path.name
        if not source.is_file():
            raise FileNotFoundError(f"Missing generated icon source: {source}")
        path.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, path)
