"""Generate the built-in default runtime assets in assets/v1."""

import argparse
import json
from pathlib import Path
import shutil

from .endings import prepare_endings
from .flashes import prepare_flashes
from .fonts import prepare_fonts
from .grades import prepare_grades
from .hits import prepare_hit
from .hud_strips import write_hud_strips
from .icons import prepare_icons
from .music import prepare_music
from .notes import prepare_notes
from .slider import prepare_slider
from .startup import prepare_startup
from ..theme import REPOSITORY, read_json, theme_files

AUTHORED = Path(__file__).resolve().parents[1] / "authored"
AUDIO_SOURCES = {
    "effects": {"hit": "audio/hit.ogg", "chain": "audio/hit_chain.ogg", "failed": "audio/failed.ogg"},
}


def original_path(path):
    if path.startswith("themes/default/"):
        part = path.removeprefix("themes/default/")
        return part if part.startswith("fonts/") else "hud/" + part
    return path


def prepare_resources(source, output, manifest, prefix=""):
    roots = [uri.removeprefix("res://") for uri in read_json(manifest)["resources"]]
    theme = AUTHORED / "themes/default/theme.json"
    animations = theme.parent / "animations"
    generated = set()
    sources = {"themes/default/theme.json": theme}
    definition = None
    if "themes/default/theme.json" in roots:
        definition = read_json(theme)
        roots.extend("themes/default/" + item for item in theme_files(definition))

        for group, entries in definition.get("audio", {}).items():
            if group == "music":
                continue
            for key, path in entries.items():
                sources["themes/default/" + path] = source / AUDIO_SOURCES[group][key]

        def outputs(group):
            paths = {key: "themes/default/" + path for key, path in group.items()}
            if not any(path.startswith(prefix) for path in paths.values()):
                return {}
            generated.update(paths.values())
            return {key: output / path for key, path in paths.items()}

        if icons := outputs(definition.get("icons", {})):
            prepare_icons(icons)
        if music := outputs(definition.get("audio", {}).get("music", {})):
            prepare_music(music)
        if slider := outputs(definition["layout"]["slider"]):
            prepare_slider(slider)
        if fonts := outputs(definition.get("fonts", {})):
            prepare_fonts(fonts)
        if startup := outputs(definition.get("startup", {})):
            prepare_startup(startup["logo"])
        if any(path.startswith(prefix) and path.startswith("themes/default/layout/")
               for path in roots):
            written = write_hud_strips(output / "themes/default")
            generated.update("themes/default/" + path for path in written)
        if "notes" in definition and "themes/default/".startswith(prefix):
            notes = prepare_notes(output / "themes/default", definition["notes"])
            generated.update("themes/default/" + path for path in notes)
        clips = definition["animations"]
        if files := outputs(clips["ending"]):
            prepare_endings(animations / "ending", files)
        if files := outputs(clips["grade"]):
            prepare_grades(source / "hud/grade", files)
        if hits := outputs(clips["hit"]):
            prepare_hit(animations / "hit", hits)
        if flashes := outputs(clips["flash"]):
            prepare_flashes(animations / "flash", flashes)
    for path in roots:
        if not path.startswith(prefix):
            continue
        target = output / path
        if path in generated:
            if not target.is_file():
                raise FileNotFoundError(target)
            continue
        original = sources.get(path)
        if original is None:
            relative = original_path(path)
            original = AUTHORED / "images" / relative
            if not original.is_file():
                original = source / relative
        if not original.is_file():
            raise FileNotFoundError(f"Missing source for res://{path}: {original}")
        target.parent.mkdir(parents=True, exist_ok=True)
        if original.resolve() != target.resolve():
            shutil.copy2(original, target)


def write_package_index(output):
    target = Path(output) / "packages/index.json"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps({"version": 3, "packages": []}, indent=2) + "\n",
                      encoding="utf-8", newline="\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=REPOSITORY / "work/asset-staging")
    parser.add_argument("--output", type=Path, default=REPOSITORY / "assets/v1")
    parser.add_argument("--manifest", type=Path, default=REPOSITORY / "packages/rdnx/resources.json")
    subset = parser.add_mutually_exclusive_group()
    subset.add_argument("--animations-only", action="store_true",
                        help="Only assemble animation data and the default theme manifest")
    subset.add_argument("--notes-only", action="store_true", help="Redraw the built-in note textures")
    subset.add_argument("--fonts-only", action="store_true", help="Regenerate the built-in theme fonts")
    subset.add_argument("--slider-only", action="store_true", help="Redraw the built-in Mixer slider textures")
    subset.add_argument("--startup-only", action="store_true", help="Redraw the built-in startup logo")
    subset.add_argument("--icons-only", action="store_true", help="Copy the built-in theme icons")
    subset.add_argument("--music-only", action="store_true", help="Fill missing built-in theme music placeholders")
    args = parser.parse_args()
    if args.notes_only:
        root = args.output / "themes/default"
        prepare_notes(root, read_json(root / "theme.json")["notes"])
    elif args.slider_only:
        root = args.output / "themes/default"
        prepare_slider({key: root / path for key, path in read_json(root / "theme.json")["layout"]["slider"].items()})
    elif args.startup_only:
        root = args.output / "themes/default"
        prepare_startup(root / read_json(root / "theme.json")["startup"]["logo"])
    elif args.icons_only:
        root = args.output / "themes/default"
        prepare_icons({key: root / path for key, path in read_json(root / "theme.json")["icons"].items()})
    elif args.music_only:
        root = args.output / "themes/default"
        prepare_music({key: root / path for key, path in read_json(root / "theme.json")["audio"]["music"].items()})
    elif args.fonts_only:
        root = args.output / "themes/default"
        prepare_fonts({key: root / path for key, path in read_json(root / "theme.json")["fonts"].items()})
    elif args.animations_only:
        prepare_resources(args.source, args.output, args.manifest,
                          ("themes/default/theme.json", "themes/default/animations/"))
    else:
        prepare_resources(args.source, args.output, args.manifest, "themes/default/")
        write_package_index(args.output)


if __name__ == "__main__":
    main()
