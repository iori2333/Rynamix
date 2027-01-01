"""Create an external music package without common game assets."""
import argparse
from pathlib import Path

from tools.assets.pack import REPOSITORY, build_music_package


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=REPOSITORY / "assets/v1")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--bundles", type=Path, default=REPOSITORY / "bundles")
    parser.add_argument("--id", required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--author", default="")
    parser.add_argument("--version", type=int, default=1)
    selection = parser.add_mutually_exclusive_group(required=True)
    selection.add_argument("--song", action="append")
    selection.add_argument("--package", action="append")
    args = parser.parse_args()
    songs, count, size = build_music_package(
        args.source, args.output, args.id, args.name, args.author, args.version,
        args.song or [], args.package or [], args.bundles,
    )
    print(f"{args.output}: {songs} songs, {count} resources, {size:,} source bytes")


if __name__ == "__main__":
    main()
