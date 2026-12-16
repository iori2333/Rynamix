"""Download and cache the open-source font files used by the default theme."""

import hashlib
from pathlib import Path
import shutil
import urllib.request

CACHE = Path(__file__).resolve().parents[3] / "work/fonts"
SOURCES = {
    "Orbitron-Variable.ttf": (
        "https://raw.githubusercontent.com/google/fonts/main/ofl/orbitron/Orbitron%5Bwght%5D.ttf",
        "f42db2dd16e642258e35782916eceb1dcdbea06fb958d77ad71dc5963587e8fd",
    ),
    "NotoSansSC-Medium.otf": (
        "https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/SubsetOTF/SC/NotoSansSC-Medium.otf",
        "7633f5a016d4dd95e685a69633d818aabc4644c4b08e26bd35b1b30c45ed5dda",
    ),
    "OFL-Orbitron.txt": (
        "https://raw.githubusercontent.com/google/fonts/main/ofl/orbitron/OFL.txt",
        "ab609b0e110d622435ff337cdf233288556e011bbf9bd0550be98846c0630819",
    ),
    "OFL-NotoSansSC.txt": (
        "https://raw.githubusercontent.com/google/fonts/main/ofl/notosanssc/OFL.txt",
        "1c05c68c34f9708415aada51f17e1b0092d2cea709bf4a94cd38114f9e73d7d9",
    ),
}


def _digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def _download(name, url, expected):
    target = CACHE / name
    target.parent.mkdir(parents=True, exist_ok=True)
    temporary = target.with_name(target.name + ".part")
    print(f"Downloading {name} from {url}", flush=True)
    try:
        request = urllib.request.Request(url, headers={"User-Agent": "rynamix-asset-tools"})
        with urllib.request.urlopen(request, timeout=120) as response, temporary.open("wb") as file:
            shutil.copyfileobj(response, file)
        actual = _digest(temporary)
        if actual != expected:
            raise ValueError(f"Checksum mismatch for {name}: expected {expected}, got {actual}")
        temporary.replace(target)
    finally:
        temporary.unlink(missing_ok=True)


def font_source(name):
    url, expected = SOURCES[name]
    target = CACHE / name
    if not target.is_file() or _digest(target) != expected:
        _download(name, url, expected)
    return target
