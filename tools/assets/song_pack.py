"""Package one song directory as a standalone ZIP with song.json at its root."""

import argparse
from pathlib import Path

from tools.assets.pack import read_json, write_archive, dependency_closure, package_bga, relative_resources, remap_bga


def build_song(source, output):
    metadata = read_json(source / "song.json")
    paths = {"song.json"}
    for field in ("cover", "audio", "preview"):
        values = metadata[field]
        paths.update(value for value in (values if isinstance(values, list) else [values]) if value)
    paths.update(chart["file"] for chart in metadata["charts"])
    package = source.resolve().parent.parent if source.parent.name == "songs" else None
    files = dependency_closure(source, paths, {}, standalone_package=package)
    generated = {}
    if any(package_bga(video) for video in relative_resources(metadata)):
        remap_bga(metadata, lambda video: package_bga(video) or video)
        files.pop("song.json")
        generated["song.json"] = metadata
    return write_archive(output, files, generated)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True, help="Directory containing song.json")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    count, size = build_song(args.source, args.output)
    print(f"{args.output}: {count} resources, {size:,} source bytes")


if __name__ == "__main__":
    main()
