"""Theme manifest validation and animation definition output helpers."""

import json
from pathlib import Path, PurePosixPath
import re

REPOSITORY = Path(__file__).resolve().parents[2]
HUD_COLORS = {"score", "combo", "title", "subtitle", "icon", "topGradient", "healthGradient",
              "apGlow", "fcGlow", "missGlow", "pauseOverlay"}
NOTE_STYLE_RANGES = {
    "notes.hold.tailPivot": (0, 1),
    "notes.hold.patternLength": (1, 65536),
    "notes.hold.patternOpacity": (0, 1),
    "notes.hold.chordLength": (0, 65536),
}


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def check_relative_path(path):
    if (not isinstance(path, str) or any(c in path for c in ("\\", ":", "\0"))
            or any(part in ("", ".", "..") for part in path.split("/"))):
        raise ValueError(f"Invalid resource path: {path}")
    return path


def write_definition(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n",
                    encoding="utf-8", newline="\n")


def animation_files(root, path):
    # Mirror readAnimationJson: each base resolves beside the referring file.
    seen = set()
    chain = []
    while True:
        if path in seen or len(seen) >= 16:
            raise ValueError(f"Cyclic or too deep animation inheritance: {path}")
        seen.add(path)
        yield path
        data = read_json(root / path)
        if not isinstance(data, dict):
            raise ValueError(f"Invalid animation definition: {path}")
        directory = PurePosixPath(path).parent
        definitions = data.get("textures", {})
        if definitions is not None and not isinstance(definitions, dict):
            raise ValueError(f"Invalid animation textures: {path}")
        chain.append((directory, definitions, data))
        if "_base" not in data:
            break
        path = (directory / check_relative_path(data["_base"])).as_posix()

    # References are relative to their declaring file. Only package the final bindings.
    assets = {}
    variant_assets = []
    for directory, definitions, data in reversed(chain):
        if definitions is None:
            assets.clear()
        else:
            for name, value in definitions.items():
                if value is None:
                    assets.pop(name, None)
                else:
                    assets[name] = (directory / check_relative_path(value)).as_posix()
        variants = data.get("variants")
        if isinstance(variants, dict):
            for variant in variants.values():
                if not isinstance(variant, dict):
                    continue
                vtex = variant.get("textures")
                if isinstance(vtex, dict):
                    for value in vtex.values():
                        if value is not None:
                            variant_assets.append((directory / check_relative_path(value)).as_posix())
    yield from assets.values()
    for path in variant_assets:
        if path not in assets.values():
            yield path
    for directory, _, data in chain:
        if "vertices" in data:
            if data["vertices"] is not None:
                yield (directory / check_relative_path(data["vertices"])).as_posix()
            break


def theme_files(manifest, root=None):
    def walk(section, prefix, depth=1):
        if not isinstance(section, dict) or depth > 4:
            raise ValueError("Invalid theme section")
        for key, value in section.items():
            if not key or "." in key:
                raise ValueError(f"Invalid theme member: {key}")
            name = f"{prefix}.{key}"
            if name == "animations.notes":
                raise ValueError("Unsupported animation group: notes")
            if name == "notes.hold.pattern" and (not isinstance(value, dict) or set(value) != {"normal", "holding"}
                                                  or not all(isinstance(path, str) for path in value.values())):
                raise ValueError("Hold patterns require normal and holding textures")
            if name in ("audio.effects.hit", "audio.effects.chain") and isinstance(value, dict):
                if not value or not set(value).issubset({"perfect", "good"}) or not all(
                        isinstance(path, str) for path in value.values()):
                    raise ValueError(f"Hit sound variants require perfect and/or good paths: {name}")
            if name == "animations.startup" and value is None:
                continue
            if name == "startup.background":
                if not isinstance(value, str) or not re.fullmatch(r"#[0-9a-fA-F]{8}", value):
                    raise ValueError(f"Invalid startup background color: {value}")
                continue
            if name in NOTE_STYLE_RANGES:
                low, high = NOTE_STYLE_RANGES[name]
                if type(value) not in (int, float) or not low <= value <= high:
                    raise ValueError(f"Invalid theme style: {name}")
            elif isinstance(value, dict):
                yield from walk(value, name, depth + 1)
            else:
                yield check_relative_path(value)

    if manifest.get("formatVersion") != 1:
        raise ValueError("Unsupported theme format")
    hud = manifest.get("hud", {})
    if not isinstance(hud, dict) or not isinstance(hud.get("colors", {}), dict):
        raise ValueError("Invalid HUD settings")
    for key, color in hud.get("colors", {}).items():
        if key not in HUD_COLORS or not isinstance(color, str) or not re.fullmatch(r"#[0-9a-fA-F]{8}", color):
            raise ValueError(f"Invalid HUD color: {key}")
    for section in ("notes", "layout", "fonts", "animations", "audio", "icons", "startup"):
        for path in walk(manifest.get(section, {}), section):
            if root is not None and section == "animations":
                yield from animation_files(root, path)
            else:
                yield path
