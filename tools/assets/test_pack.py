import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from contextlib import ExitStack

from pack import build, build_music_package, read_library
from prepare import prepare, prepare_library
from song_pack import build_song


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


class PackTests(unittest.TestCase):
    def test_standalone_song_zip(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "song"
            metadata = {"id": "solo", "cover": "cover.png", "audio": ["audio.ogg"],
                        "preview": "audio.ogg", "charts": [{"file": "map.json"}],
                        "bga": "bga/animation.json"}
            write_json(source / "song.json", metadata)
            write_json(source / "map.json", {})
            write_json(source / "bga/animation.json", {"version": 1, "layers": [{"image": "images/star.png"}],
                       "white": "images/white.png", "meshes": [{"image": "images/tunnel.png"}]})
            (source / "bga/images").mkdir(parents=True)
            (source / "bga/images/star.png").write_bytes(b"star")
            (source / "bga/images/white.png").write_bytes(b"white")
            (source / "bga/images/tunnel.png").write_bytes(b"tunnel")
            for name in ("cover.png", "audio.ogg", "unused.bin"):
                (source / name).write_bytes(name.encode())
            archive_path = root / "bundles/arbitrary-name.zip"
            build_song(source, archive_path)
            with zipfile.ZipFile(archive_path) as archive:
                self.assertEqual(json.loads(archive.read("song.json")), metadata)
                self.assertEqual(set(archive.namelist()),
                                 {"song.json", "map.json", "cover.png", "audio.ogg", "resource-index.json", "bga/animation.json", "bga/images/star.png", "bga/images/white.png", "bga/images/tunnel.png"})
                self.assertEqual(archive.getinfo("audio.ogg").compress_type, zipfile.ZIP_STORED)
            with ExitStack() as stack:
                catalog = read_library(root / "core", stack, root / "bundles")
                self.assertEqual(catalog["packages"], [])
                self.assertEqual(catalog["songs"], [])

    def test_original_descending_indices_reverse_across_packages(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary)
            songs = [
                {"dir": "new", "defaultOrder": 0},
                {"dir": "middle", "defaultOrder": 5},
                {"dir": "old", "defaultOrder": 9},
            ]
            write_json(source / "library.json", {"songs": songs})
            for song in songs:
                write_json(source / "songs" / song["dir"] / "song.json",
                           {"id": song["dir"], "package": "Package1" if song["dir"] != "old" else None})
            library = prepare_library(source)
            self.assertEqual({song["id"]: song["defaultOrder"] for song in library["songs"]},
                             {"new": 9, "middle": 4, "old": 0})
            self.assertEqual(prepare_library(source), library)

    def test_prepare_copies_and_uses_id_directories(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "assets"
            payloads = {
                "endings/failed.json": b'{"texture":"title.png"}',
                "endings/title.png": b"image", "bgm/result.ogg": b"result",
                "bgm/unused.ogg": b"unused", "audio/hit.ogg": b"hit",
                "bgm/tutorial6.ogg": b"tutorial music", "tutorial.json": b'{"mapId":"_map_tutorial"}',
                "library.json": b'{"songs":[{"dir":"Test","name":"Test","defaultOrder":1}]}',
                "songs/Test/song.json": b'{"id":"test","package":null}',
            }
            for name, data in payloads.items():
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            manifest = Path(temporary) / "roots.json"
            write_json(manifest, {"resources": ["res://data/endings/failed.json", "res://audio/result.ogg", "res://audio/hit.ogg", "res://data/tutorial.json", "res://audio/tutorial6.ogg"]})
            output = source / "v1"
            bundles = Path(temporary) / "bundles"
            prepare(source, output, manifest, bundles)
            self.assertEqual({name: (source / name).read_bytes() for name in payloads}, payloads)
            self.assertEqual((output / "images/endings/title.png").read_bytes(), b"image")
            self.assertEqual({p.name for p in (output / "audio").iterdir()}, {"result.ogg", "hit.ogg", "tutorial6.ogg"})
            self.assertEqual((output / "audio/tutorial6.ogg").read_bytes(), b"tutorial music")
            self.assertEqual(json.loads((output / "data/tutorial.json").read_bytes()), {"mapId": "_map_tutorial"})
            descriptor = json.loads((bundles / "unclassified/package.json").read_bytes())
            self.assertEqual(set(descriptor), {"id", "name", "author", "version", "songs"})
            self.assertEqual(descriptor["songs"], ["test"])
            self.assertEqual(descriptor["author"], "Dynamix")
            self.assertEqual(json.loads((bundles / "unclassified/songs/test/song.json").read_bytes())["id"], "test")

    def test_selective_core_and_external_archives(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            package = {"id": "test", "name": "Test Pack", "author": "Dynamix", "version": "1", "songs": ["_song_Test", "_song_Other"]}
            write_json(source / "packages/index.json", {"version": 3, "packages": ["res://packages/test/package.json"]})
            write_json(source / "packages/test/package.json", package)
            for id, name in (("_song_Test", "Test"), ("_song_Other", "Other")):
                folder = source / "packages/test/songs" / id
                write_json(folder / "song.json", {"id": id, "name": name, "defaultOrder": 2 if name == "Test" else 1,
                    "cover": "cover.png", "audio": "audio.ogg", "preview": "preview.ogg", "charts": [{"file": "chart.json"}]})
                write_json(folder / "chart.json", {})
                for file in ("cover.png", "audio.ogg", "preview.ogg"):
                    (folder / file).write_bytes(name.encode())
            write_json(source / "data/endings/failed.json", {"title": {"texture": "res://images/endings/title.png"}})
            image = source / "images/endings/title.png"
            image.parent.mkdir(parents=True, exist_ok=True)
            image.write_bytes(b"referenced")
            (image.parent / "unused.png").write_bytes(b"unused")
            manifest = root / "roots.json"
            write_json(manifest, {"resources": ["res://data/endings/failed.json"]})
            first, second = root / "first.rpak", root / "second.rpak"
            build(source, manifest, first, ["_song_Test"])
            build(source, manifest, second, ["Test"])
            self.assertEqual(first.read_bytes(), second.read_bytes())
            with zipfile.ZipFile(first) as archive:
                names = set(archive.namelist())
                self.assertIn("images/endings/title.png", names)
                self.assertNotIn("images/endings/unused.png", names)
                self.assertFalse(any("_song_Other" in name for name in names))
                self.assertEqual(json.loads(archive.read("packages/test/package.json"))["songs"], ["_song_Test"])
                self.assertEqual(archive.getinfo("packages/test/songs/_song_Test/audio.ogg").compress_type, zipfile.ZIP_STORED)
            external = root / "external.rpak"
            build_music_package(source, external, "external.demo", "Demo", "Tester", "1.0", ["_song_Test"])
            with zipfile.ZipFile(external) as archive:
                self.assertEqual(set(json.loads(archive.read("package.json"))), {"id", "name", "author", "version", "songs"})
                self.assertEqual(json.loads(archive.read("package.json"))["songs"], ["_song_Test"])
                self.assertIn("songs/_song_Test/song.json", archive.namelist())
                self.assertFalse(any(name.startswith(("fonts/", "images/", "data/")) for name in archive.namelist()))
            build(source, manifest, second, [], package_ids=["test"])
            with zipfile.ZipFile(second) as archive:
                self.assertEqual(json.loads(archive.read("packages/test/package.json"))["songs"], ["_song_Other", "_song_Test"])
            with self.assertRaisesRegex(ValueError, "Unknown song selectors"):
                build(source, manifest, second, ["unknown"])


if __name__ == "__main__":
    unittest.main()
