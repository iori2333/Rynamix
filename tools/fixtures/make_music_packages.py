"""Small music-package fixtures with overlapping resource and song IDs."""
import json
from pathlib import Path
import sys
import zipfile

from fixture_media import tone

root = Path(sys.argv[1])


def song(name, id="same-song-id"):
    return {"formatVersion": 1, "id": id, "name": name, "author": "Test Artist", "genre": "Test", "bpm": 120,
            "duration": 10, "defaultOrder": 1000, "cover": "", "preview": "", "audio": "",
            "charts": [{"file": "maps/chart.json", "id": "same-map-id", "difficulty": "NORMAL", "level": 1}]}


def package(id, name, songs, version="1.0"):
    return {"formatVersion": 1, "id": id, "name": name, "author": "Dynamix", "version": version, "songs": songs}


def chart(name):
    return {"song": name, "songId": "same-song-id", "mapId": "same-map-id", "difficulty": "NORMAL",
            "level": 1, "barPerMin": 30, "timeOffset": 0, "leftRegion": 2, "rightRegion": 2,
            "notes": [], "notesLeft": [], "notesRight": []}


def song_files(name, id="same-song-id"):
    return {f"songs/{id}/song.json": song(name, id), f"songs/{id}/maps/chart.json": chart(name)}


def write_files(directory, payloads):
    for path, data in payloads.items():
        target = directory / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")


write_files(root / "builtin", {"catalog.json": {"formatVersion": 1, "packages": ["res://packages/builtin/package.json"]}})
write_files(root / "builtin/packages/builtin", {
    "package.json": package("builtin", "Built-in", ["same-song-id"]), **song_files("Builtin"),
})
external = root / "external"
external.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(external / "external.one.zip", "w", compression=zipfile.ZIP_DEFLATED) as archive:
    for path, data in {
        "package.json": package("external.one", "External One", ["same-song-id", "second-song-id"]),
        **song_files("Package Alpha"), **song_files("Package Beta", "second-song-id"),
    }.items():
        archive.writestr(path, json.dumps(data, ensure_ascii=False, indent=2))
write_files(external / "external.two", {
    "package.json": package("external.two", "External Two", ["same-song-id"], "2.0"),
    **song_files("Package Gamma"),
})
(external / "ignored.txt").write_text("not a music package", encoding="utf-8")
(external / "not-a-package").mkdir(exist_ok=True)

precedence = root / "precedence"
write_files(precedence / "priority", {
    "package.json": package("priority", "Directory Wins", ["same-song-id"]),
    **song_files("Directory Wins"),
})
write_files(precedence / "literal.zip", {
    "package.json": package("literal.zip", "ZIP-named Directory", ["same-song-id"]),
    **song_files("ZIP-named Directory"),
})
for name, id in (("priority.zip", "priority"), ("literal.zip.zip", "literal.zip")):
    with zipfile.ZipFile(precedence / name, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        payloads = {"package.json": package(id, "Archive Must Not Override", ["same-song-id"]), **song_files("Wrong Archive")}
        for path, data in payloads.items():
            archive.writestr(path, json.dumps(data, ensure_ascii=False, indent=2))
        archive.writestr("songs/same-song-id/only-in-zip.bin", b"must not be visible")

singles = root / "singles"
singles.mkdir(exist_ok=True)
single = song("Standalone Song")
single.pop("defaultOrder")
single["audio"] = single["preview"] = "audio/test.wav"
with zipfile.ZipFile(singles / "standalone.zip", "w", compression=zipfile.ZIP_DEFLATED) as archive:
    archive.writestr("song.json", json.dumps(single, indent=2))
    archive.writestr("maps/chart.json", json.dumps(chart(single["name"]), indent=2))
    archive.writestr("audio/test.wav", tone(.1, rate=44100))
write_files(singles / "loose.single", {
    "song.json": song("Loose Single", "loose-song-id"),
    "maps/chart.json": chart("Loose Single"),
})

broken = root / "broken"
legacy = song_files("Legacy BGA", "legacy")
write_files(root, {"repaired.json": legacy["songs/legacy/song.json"]})
legacy["songs/legacy/song.json"]["bga"] = "old.mp4"
write_files(broken / "bad", {
    "package.json": package("bad", "Partial", ["same-song-id", "legacy"]),
    **song_files("Must roll back"), **legacy,
})
write_files(broken / "good", {
    "package.json": package("good", "Valid", ["same-song-id"]),
    **song_files("Unaffected"),
})
(root / "corrupt.zip").write_bytes(b"not a ZIP")
