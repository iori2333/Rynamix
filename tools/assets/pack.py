"""Build a resource archive from runtime roots and selected library entries."""

import argparse
import hashlib
import json
from pathlib import Path
import zipfile


REPOSITORY = Path(__file__).resolve().parents[2]


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def referenced_resources(value):
    if isinstance(value, str) and value.startswith("res://"):
        yield value[6:]
    elif isinstance(value, dict):
        for child in value.values():
            yield from referenced_resources(child)
    elif isinstance(value, list):
        for child in value:
            yield from referenced_resources(child)


def dependency_closure(source, roots):
    pending = list(roots)
    files = set()
    while pending:
        path = pending.pop()
        if path in files:
            continue
        files.add(path)
        if path.endswith(".json"):
            pending.extend(referenced_resources(read_json(source / path)))
    return files


def collect(source, manifest, selectors, all_songs):
    roots = read_json(manifest)["resources"]
    files = {uri.removeprefix("res://") for uri in roots}

    library = read_json(source / "library.json")
    # Directory names contain stable song IDs from the original library.
    selected = []
    unmatched = set(selectors)
    for song in library["songs"]:
        keys = {song["name"], song["dir"]}
        if "[_song_" in song["dir"]:
            keys.add(song["dir"].rsplit("[", 1)[1].removesuffix("]"))
        matches = keys.intersection(selectors)
        if all_songs or matches:
            selected.append(song)
            unmatched.difference_update(matches)
            base = "songs/" + song["dir"] + "/"
            files.update(base + song[key] for key in ("cover", "audio", "preview") if song[key])
            files.update(base + chart["file"] for chart in song["charts"])
    if unmatched:
        raise ValueError("Unknown song selectors: " + ", ".join(sorted(unmatched)))
    library["songs"] = selected
    return dependency_closure(source, files), library


def build(source, manifest, output, selectors, all_songs=False):
    files, library = collect(source, manifest, selectors, all_songs)
    payloads = {path: source / path for path in sorted(files)}
    output.parent.mkdir(parents=True, exist_ok=True)
    records = []
    with zipfile.ZipFile(output, "w", allowZip64=True) as archive:
        def write(path, data):
            # Fixed timestamps/order make the archive reproducible.
            info = zipfile.ZipInfo(path, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.compress_type = zipfile.ZIP_DEFLATED if path.endswith((".json", ".ttf")) else zipfile.ZIP_STORED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data, compresslevel=6)
            records.append({"id": "res://" + path, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})

        for path, file in payloads.items():
            write(path, file.read_bytes())
        write("library.json", (json.dumps(library, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8"))
        index = {"version": 1, "resources": records}
        info = zipfile.ZipInfo("resource-index.json", date_time=(1980, 1, 1, 0, 0, 0))
        info.create_system = 3
        info.external_attr = 0o100644 << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        archive.writestr(info, json.dumps(index, ensure_ascii=False, separators=(",", ":")).encode("utf-8"))
    return len(library["songs"]), len(records), sum(record["size"] for record in records)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=REPOSITORY / "assets/v1")
    parser.add_argument("--manifest", type=Path, default=REPOSITORY / "packages/rdnx-app/resources.json")
    parser.add_argument("--output", type=Path, required=True)
    selection = parser.add_mutually_exclusive_group(required=True)
    selection.add_argument("--song", action="append", help="Exact song name, directory, or _song_ID; repeatable")
    selection.add_argument("--all-songs", action="store_true")
    args = parser.parse_args()
    songs, count, size = build(args.source, args.manifest, args.output, args.song or [], args.all_songs)
    print(f"{args.output}: {songs} songs, {count} resources, {size:,} source bytes -> {args.output.stat().st_size:,} archive bytes")


if __name__ == "__main__":
    main()
