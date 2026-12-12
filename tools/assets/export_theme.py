"""Export the built-in gameplay resources as an editable format v1 theme ZIP."""
import argparse
import json
from pathlib import Path
import zipfile

from pack import theme_files

REPOSITORY = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=REPOSITORY / "assets/v1")
    parser.add_argument("--output", type=Path, default=REPOSITORY / "themes/example.classic.zip")
    args = parser.parse_args()
    output = args.output
    if output.suffix.lower() != ".zip" or output.exists():
        parser.error("choose a new .zip file with --output")
    theme = args.source / "themes/default"
    manifest = json.loads((theme / "theme.json").read_text(encoding="utf-8"))
    if output.stem == manifest["id"]:
        parser.error("the built-in theme ID is reserved")
    manifest.update(id=output.stem, name="Classic")
    files = sorted(set(theme_files(manifest, theme)))
    for path in files:
        if not (theme / path).is_file():
            parser.error(f"missing {path}")
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "x") as archive:
        archive.writestr("theme.json", json.dumps(manifest, indent=2))
        for path in files:
            archive.write(theme / path, path)
    print(f"{output} ({len(files)} resources)")


if __name__ == "__main__":
    main()
