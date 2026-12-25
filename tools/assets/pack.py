"""Build a resource archive from runtime roots and selected library entries."""

import argparse
from contextlib import ExitStack
import hashlib
import json
import math
from pathlib import Path, PurePosixPath
import zipfile

from tools.assets.theme import check_relative_path, read_json, theme_files

REPOSITORY = Path(__file__).resolve().parents[2]
DECORATION_SLOTS = ("characters", "backgrounds", "foregrounds", "titles")


def referenced_resources(value):
    if isinstance(value, str) and value.startswith("res://"):
        yield value[6:]
    elif isinstance(value, dict):
        for child in value.values():
            yield from referenced_resources(child)
    elif isinstance(value, list):
        for child in value:
            yield from referenced_resources(child)


def relative_resources(data):
    bga = data.get("bga")
    for entry in bga if isinstance(bga, list) else [bga]:
        if entry is None:
            continue
        if not isinstance(entry, dict) or not isinstance(entry.get("file"), str) or not entry["file"]:
            raise ValueError("BGA requires a non-empty file")
        if "loop" in entry:
            loop = entry["loop"]
            if (not isinstance(loop, dict) or any(type(loop.get(key)) not in (float, int)
                                                  for key in ("start", "end"))
                    or not 0 <= loop["start"] < loop["end"] or not math.isfinite(loop["end"])):
                raise ValueError(f"Invalid BGA loop: {loop}")
        yield entry["file"]


def package_bga(video):
    if video.startswith("package:bga/"):
        path = video.removeprefix("package:")
        if not PurePosixPath(path).name or "\\" in path or ".." in PurePosixPath(path).parts:
            raise ValueError(f"Invalid package BGA path: {video}")
        return path
    return None


def remap_bga(data, transform):
    def remap(entry):
        return None if entry is None else {**entry, "file": transform(entry["file"])}
    bga = data["bga"]
    data["bga"] = [remap(entry) for entry in bga] if isinstance(bga, list) else remap(bga)


def decoration_path(value):
    path = PurePosixPath(value)
    if not path.name or path.is_absolute() or ".." in path.parts or "\\" in value or ":" in value:
        raise ValueError(f"Invalid decoration resource path: {value}")
    return path


def sprite_images(clip):
    if "frames" in clip:
        frames = clip["frames"]
        if not isinstance(frames, list) or not frames:
            raise ValueError("Decoration clip requires non-empty frames")
        return frames
    if "frame" not in clip.get("tracks", {}):
        raise ValueError("Decoration clip requires non-empty frames")
    return clip["images"]


def decoration_images(data):
    yield from (data[key] for key in ("preview", "image") if key in data)
    yield from data.get("images", ())
    clips = data.get("clips")
    if isinstance(clips, dict):
        for clip in clips.values():
            yield from sprite_images(clip)
    elif isinstance(clips, list):
        for clip in clips:
            yield from sprite_images(clip)
    for action in data.get("actions", {}).values():
        if "frames" in action or "images" in action or "tracks" in action:
            yield from sprite_images(action)
    for layer in data.get("layers", ()):
        yield from decoration_images(layer)


def decoration_resources(root, manifest):
    decorations = manifest.get("decorations", {})
    for slot in DECORATION_SLOTS:
        for id in decorations.get(slot, ()):
            if decoration_path(id).name != id:
                raise ValueError(f"Invalid decoration ID: {id}")
            path = PurePosixPath("decorations", slot, id, "decoration.json")
            yield path.as_posix()
            data = read_json(root.joinpath(*path.parts))
            if data.get("id") != id:
                raise ValueError(f"{path}: decoration ID must match {id}")
            for image in decoration_images(data):
                yield (path.parent / decoration_path(image)).as_posix()


def dependency_closure(source, roots, package_directories, standalone_package=None):
    pending = list(roots)
    files = {}
    while pending:
        path = pending.pop()
        if path in files:
            continue
        parts = PurePosixPath(path).parts
        if len(parts) > 2 and parts[0] == "packages" and parts[1] in package_directories:
            file = package_directories[parts[1]].joinpath(*parts[2:])
        else:
            file = source / path
        files[path] = file
        if path.endswith(".json"):
            data = read_json(file)
            if len(parts) == 3 and parts[0] == "themes" and parts[2] == "theme.json":
                pending.extend(str(PurePosixPath(path).parent / item) for item in theme_files(data, file.parent))
                continue
            if len(parts) == 2 and parts[0] == "tutorial" and "audio" in data:
                pending.append(str(PurePosixPath(path).parent / check_relative_path(data["audio"])))
                continue
            pending.extend(referenced_resources(data))
            if "decorations" in data:
                pending.extend(str(PurePosixPath(path).parent / asset)
                               for asset in decoration_resources(file.parent, data))
            for reward in data.get("rewards", ()):
                pending.extend(str(PurePosixPath(path).parent / asset)
                               for asset in decoration_resources(file.parent, reward))
            for video in relative_resources(data):
                if shared := package_bga(video):
                    if len(parts) >= 5 and parts[0] == "packages" and parts[2] == "songs":
                        pending.append(str(PurePosixPath(*parts[:2]) / shared))
                    elif path == "song.json" and standalone_package is not None:
                        files[shared] = standalone_package / shared
                    else:
                        raise ValueError(f"Package BGA has no package root: {path}")
                else:
                    pending.append(str(PurePosixPath(path).parent / video))
    return files


def read_library(source, stack, bundles=None):
    candidates = [(path.parent.name, path.parent) for path in sorted((source / "packages").glob("*/package.json"))]
    if bundles is not None:
        entries = list(bundles.iterdir())
        directories = {path.name: path for path in entries if path.is_dir()}
        selected = {name: path for name, path in directories.items() if (path / "package.json").is_file()}
        for path in sorted(entries):
            if path.is_file() and path.suffix.lower() == ".zip" and path.stem not in directories:
                selected.setdefault(path.stem, path)
        for name, path in sorted(selected.items()):
            directory = path if path.is_dir() else zipfile.Path(stack.enter_context(zipfile.ZipFile(path)))
            candidates.append((name, directory))
    packages = []
    songs = []
    seen = set()
    for name, directory in candidates:
        if not (directory / "package.json").is_file() and (directory / "song.json").is_file():
            continue
        manifest = read_json(directory / "package.json")
        id = manifest["id"]
        if id != name:
            raise ValueError(f"Package ID does not match source name: {name}")
        if id in seen:
            raise ValueError(f"Duplicate package ID: {id}")
        seen.add(id)
        root = f"packages/{id}/songs"
        package = {key: manifest[key] for key in ("id", "name", "author", "version")}
        for key in ("decorations", "ranks"):
            if key in manifest:
                package[key] = manifest[key]
        packages.append({**package, "root": root, "manifest": f"res://packages/{id}/package.json",
                         "directory": directory})
        for song_id in manifest["songs"]:
            metadata = read_json(directory / "songs" / song_id / "song.json")
            songs.append({**metadata, "package": id})
    return {"formatVersion": 1, "packages": packages, "songs": songs}


def collect(source, manifest, selectors, all_songs, stack, package_ids=(), include_core=True, bundles=None):
    manifest_data = read_json(manifest) if include_core else {}
    files = {uri.removeprefix("res://") for uri in manifest_data.get("resources", ())}
    for uri in manifest_data.get("optional", ()):
        relative = uri.removeprefix("res://")
        if (source / relative).is_file():
            files.add(relative)

    if not (selectors or all_songs or package_ids):
        return dependency_closure(source, files, {}), {"formatVersion": 1, "packages": [], "songs": []}

    library = read_library(source, stack, bundles)
    selected = []
    package_roots = {package["id"]: package["root"] for package in library["packages"]}
    unmatched = set(selectors)
    unknown_packages = set(package_ids) - {package["id"] for package in library["packages"]}
    if unknown_packages:
        raise ValueError("Unknown package IDs: " + ", ".join(sorted(unknown_packages)))
    for song in library["songs"]:
        keys = {song["id"], song["name"]}
        matches = keys.intersection(selectors)
        if all_songs or matches or song["package"] in package_ids:
            selected.append(song)
            unmatched.difference_update(matches)
            base = package_roots[song["package"]] + "/" + song["id"] + "/"
            files.add(base + "song.json")
            for key in ("cover", "audio", "preview"):
                values = song[key] if isinstance(song[key], list) else [song[key]]
                files.update(base + value for value in values if value)
            files.update(base + chart["file"] for chart in song["charts"])
    if unmatched:
        raise ValueError("Unknown song selectors: " + ", ".join(sorted(unmatched)))
    library["songs"] = selected
    selected_packages = {song["package"] for song in selected}.union(package_ids)
    library["packages"] = [package for package in library["packages"]
                           if all_songs or package["id"] in selected_packages]
    for package in library["packages"]:
        if all_songs or package["id"] in package_ids:
            files.update(f"packages/{package['id']}/{path}"
                         for path in decoration_resources(package["directory"], package))
            for rank_id in package.get("ranks", ()):
                if decoration_path(rank_id).name != rank_id:
                    raise ValueError(f"Invalid rank ID: {rank_id}")
                rank_path = PurePosixPath("ranks", rank_id, "rank.json")
                rank = read_json(package["directory"].joinpath(*rank_path.parts))
                base = PurePosixPath("packages", package["id"])
                files.add((base / rank_path).as_posix())
                for key in ("cover", "preview"):
                    media = rank[key]
                    if media.startswith("package:"):
                        path = base / decoration_path(media.removeprefix("package:"))
                    else:
                        path = base / rank_path.parent / decoration_path(media)
                    files.add(path.as_posix())
        else:
            package.pop("decorations", None)
            package.pop("ranks", None)
    return dependency_closure(source, files, {package["id"]: package["directory"] for package in library["packages"]}), library


def write_archive(output, files, generated):
    payloads = dict(sorted(files.items()))
    output.parent.mkdir(parents=True, exist_ok=True)
    records = []
    with zipfile.ZipFile(output, "w", allowZip64=True) as archive:
        def write(path, data):
            # Fixed timestamps/order make the archive reproducible.
            if path.endswith(".json"):
                data = (json.dumps(json.loads(data), ensure_ascii=False, indent=2) + "\n").encode("utf-8")
            info = zipfile.ZipInfo(path, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.compress_type = zipfile.ZIP_DEFLATED if path.endswith((".json", ".ttf")) else zipfile.ZIP_STORED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, data, compresslevel=6)
            records.append({"id": "res://" + path, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})

        for path, file in payloads.items():
            write(path, file.read_bytes())
        for path, data in sorted(generated.items()):
            write(path, (json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))
        index = {"formatVersion": 1, "resources": records}
        info = zipfile.ZipInfo("resource-index.json", date_time=(1980, 1, 1, 0, 0, 0))
        info.create_system = 3
        info.external_attr = 0o100644 << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        archive.writestr(info, json.dumps(index, ensure_ascii=False, indent=2).encode("utf-8"))
    return len(records), sum(record["size"] for record in records)


def build(source, manifest, output, selectors, all_songs=False, package_ids=(), bundles=None):
    with ExitStack() as stack:
        files, library = collect(source, manifest, selectors, all_songs, stack, package_ids, bundles=bundles)
        generated = {"packages/index.json": {"formatVersion": 1, "packages": [package["manifest"] for package in library["packages"]]}}
        for package in library["packages"]:
            songs = [song for song in library["songs"] if song["package"] == package["id"]]
            generated[f"packages/{package['id']}/package.json"] = package_manifest(package, songs)
        count, size = write_archive(output, files, generated)
    return len(library["songs"]), count, size


def package_manifest(metadata, songs):
    manifest = {"formatVersion": 1, **{key: metadata[key] for key in ("id", "name", "author", "version")}}
    manifest["songs"] = [song["id"] for song in sorted(songs, key=lambda song: (song.get("defaultOrder", float("inf")), song["id"]))]
    for key in ("decorations", "ranks"):
        if key in metadata:
            manifest[key] = metadata[key]
    return manifest


def merge_package_entries(manifest, packages):
    for package in packages:
        for slot, ids in package.get("decorations", {}).items():
            if slot not in DECORATION_SLOTS or not ids:
                continue
            entries = manifest.setdefault("decorations", {}).setdefault(slot, [])
            if duplicates := set(entries).intersection(ids):
                raise ValueError(f"Duplicate {slot} decoration IDs in merged packages: {', '.join(sorted(duplicates))}")
            entries.extend(ids)
        for rank_id in package.get("ranks", ()):
            ranks = manifest.setdefault("ranks", [])
            if rank_id in ranks:
                raise ValueError(f"Duplicate rank ID in merged packages: {rank_id}")
            ranks.append(rank_id)


def write_music_package(output, metadata, packages, songs, files):
    manifest = package_manifest(metadata, songs)
    if len(set(manifest["songs"])) != len(songs):
        raise ValueError("Duplicate song IDs in merged packages")
    merge_package_entries(manifest, packages)
    generated = {"package.json": manifest}
    mappings = {}
    included = {(song["package"], song["id"]) for song in songs}
    merged = len(packages) > 1

    for package in packages:
        package_id = package["id"]
        prefix = f"packages/{package_id}/"
        payloads = {path.removeprefix(prefix): file for path, file in files.items()
                    if path.startswith(prefix)}
        # Shared media can use the same relative path in different packages.
        def move_shared(reference):
            if not reference.startswith("package:"):
                return reference
            path = decoration_path(reference.removeprefix("package:")).as_posix()
            if not merged:
                return reference
            target = (f"bga/{package_id}/{path.removeprefix('bga/')}" if path.startswith("bga/")
                      else f"shared/{package_id}/{path}")
            mappings[target] = payloads[path]
            return "package:" + target

        for path, file in payloads.items():
            if not merged or path.startswith(("songs/", "ranks/", "decorations/")):
                mappings[path] = file

        if merged:
            for song in songs:
                if song["package"] == package_id and any(package_bga(v) for v in relative_resources(song)):
                    path = f"songs/{song['id']}/song.json"
                    data = read_json(mappings.pop(path))
                    remap_bga(data, move_shared)
                    generated[path] = data

        for rank_id in package.get("ranks", ()):
            path = f"ranks/{rank_id}/rank.json"
            rank = read_json(mappings.pop(path))
            for key in ("cover", "preview"):
                rank[key] = move_shared(rank[key])
            for stage in rank.get("stages", ()):
                if (stage["packageId"], stage["songId"]) in included:
                    stage["packageId"] = manifest["id"]
            generated[path] = rank

    count, size = write_archive(output, mappings, generated)
    return len(songs), count, size


def build_music_package(source, output, package_id, name, author, version,
                        selectors=(), package_ids=(), bundles=None):
    with ExitStack() as stack:
        files, library = collect(source, None, selectors, False, stack, package_ids, include_core=False, bundles=bundles)
        metadata = {"id": package_id, "name": name, "author": author, "version": version}
        return write_music_package(output, metadata, library["packages"], library["songs"], files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=REPOSITORY / "assets/v1")
    parser.add_argument("--manifest", type=Path, default=REPOSITORY / "packages/rdnx/resources.json")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--bundles", type=Path)
    selection = parser.add_mutually_exclusive_group(required=True)
    selection.add_argument("--song", action="append", help="Exact song name or _song_ID; repeatable")
    selection.add_argument("--all-songs", action="store_true")
    selection.add_argument("--package", action="append", help="Music package ID; repeatable")
    selection.add_argument("--core-only", action="store_true", help="Only common runtime assets, without songs")
    args = parser.parse_args()
    songs, count, size = build(args.source, args.manifest, args.output, args.song or [], args.all_songs, args.package or [], args.bundles)
    print(f"{args.output}: {songs} songs, {count} resources, {size:,} source bytes -> {args.output.stat().st_size:,} archive bytes")


if __name__ == "__main__":
    main()
