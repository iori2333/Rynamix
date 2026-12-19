import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from contextlib import ExitStack

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.assets.generate.prepare import prepare_resources
from tools.assets.pack import build, build_music_package, decoration_images, read_library
from tools.assets.song_pack import build_song


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


class AssetPackTests(unittest.TestCase):
    def test_standalone_song_zip(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "song"
            metadata = {"id": "solo", "cover": "cover.png", "audio": ["audio.ogg"],
                        "preview": "audio.ogg", "charts": [{"file": "map.json"}],
                        "bga": {"file": "bga/loop.webm"}}
            write_json(source / "song.json", metadata)
            write_json(source / "map.json", {})
            write_json(source / "bga/animation.json", {"version": 1})
            (source / "bga/loop.webm").write_bytes(b"video")
            (source / "bga/loop.intro.webm").write_bytes(b"intro")
            for name in ("cover.png", "audio.ogg", "unused.bin"):
                (source / name).write_bytes(name.encode())
            archive_path = root / "bundles/arbitrary-name.zip"
            build_song(source, archive_path)
            with zipfile.ZipFile(archive_path) as archive:
                self.assertEqual(json.loads(archive.read("song.json")), metadata)
                self.assertEqual(set(archive.namelist()),
                                 {"song.json", "map.json", "cover.png", "audio.ogg", "resource-index.json",
                                  "bga/loop.webm"})
                self.assertEqual(archive.getinfo("audio.ogg").compress_type, zipfile.ZIP_STORED)
                self.assertEqual(archive.getinfo("bga/loop.webm").compress_type, zipfile.ZIP_STORED)
            with ExitStack() as stack:
                catalog = read_library(root / "core", stack, root / "bundles")
                self.assertEqual(catalog["packages"], [])
                self.assertEqual(catalog["songs"], [])

    def test_package_shared_bga_survives_archive_exports(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "assets"
            package = source / "packages/waves"
            meta = {"id": "waves", "name": "Waves", "author": "Author", "version": "1",
                    "songs": ["one", "two"]}
            write_json(package / "package.json", meta)
            video = "bga/stage.mov"
            for id in meta["songs"]:
                song = package / "songs" / id
                write_json(song / "song.json",
                           {"id": id, "name": id, "cover": "cover.png", "audio": "music.ogg",
                            "preview": "music.ogg", "charts": [{"file": "map.json"}],
                            "bga": {"file": "package:" + video, "loop": {"start": 0.25, "end": 3}}})
                write_json(song / "map.json", {})
                for name in ("cover.png", "music.ogg"):
                    (song / name).write_bytes(b"fixture")
            shared = package / video
            shared.parent.mkdir()
            shared.write_bytes(b"video and loop metadata")
            manifest = root / "roots.json"
            write_json(manifest, {"resources": []})
            resources = root / "resources.rpak"
            build(source, manifest, resources, ["one", "two"])
            with zipfile.ZipFile(resources) as archive:
                self.assertEqual([path for path in archive.namelist() if path.endswith(".mov")],
                                 ["packages/waves/" + video])
            music = root / "collection.zip"
            build_music_package(source, music, "collection", "Collection", "Author", "1", ["one", "two"])
            with zipfile.ZipFile(music) as archive:
                self.assertEqual([path for path in archive.namelist() if path.endswith(".mov")], [video])
                selected = json.loads(archive.read("songs/two/song.json"))
                self.assertEqual(selected["bga"], {"file": "package:" + video, "loop": {"start": 0.25, "end": 3}})
                self.assertEqual(archive.read(video), shared.read_bytes())
            standalone = root / "standalone.zip"
            build_song(package / "songs/one", standalone)
            with zipfile.ZipFile(standalone) as archive:
                self.assertEqual(json.loads(archive.read("song.json"))["bga"],
                                 {"file": video, "loop": {"start": 0.25, "end": 3}})
                self.assertEqual(archive.read(video), shared.read_bytes())

    def test_decoration_clips_require_frame_tracks(self):
        clip = {"name": "idle", "images": ["a.png"], "duration": 1}
        for data in ({"clips": [clip]}, {"actions": {"idle": clip}}):
            with self.assertRaisesRegex(ValueError, "frame track"):
                list(decoration_images(data))

    def test_external_rank_references(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            output = root / "external"
            stages = [{"packageId": name, "songId": "track", "chartId": "hard"}
                      for name in ("album", "other")]
            for name in ("album", "course"):
                package = source / "packages" / name
                write_json(package / "package.json", {
                    "id": name, "name": name, "author": "", "version": "1",
                    "songs": ["track"] if name == "album" else [], "ranks": [name]})
                write_json(package / "ranks" / name / "rank.json", {
                    "id": name, "formatVersion": 1, "name": name, "stages": stages,
                    "cover": "cover.png", "preview": "package:preview.ogg"})
                (package / "ranks" / name / "cover.png").write_bytes(b"cover")
                (package / "preview.ogg").write_bytes(name.encode())
            track = source / "packages/album/songs/track"
            write_json(track / "song.json", {"id": "track", "name": "Track", "charts": [
                {"id": "hard", "file": "chart.json"}], "audio": "music.ogg", "cover": "", "preview": ""})
            write_json(track / "chart.json", {})
            (track / "music.ogg").write_bytes(b"music")

            for name in ("album", "course"):
                build_music_package(source, output / f"{name}.zip", name, name, "", "1", package_ids=[name])
                with zipfile.ZipFile(output / f"{name}.zip") as archive:
                    self.assertEqual(json.loads(archive.read("package.json"))["ranks"], [name])
                    rank = json.loads(archive.read(f"ranks/{name}/rank.json"))
                    self.assertEqual(rank["stages"], stages)
                    self.assertEqual(archive.read("preview.ogg"), name.encode())

            for selected in (["album"], ["album", "course"]):
                combined = root / "combined.zip"
                build_music_package(source, combined, "combined", "Combined", "", "1", package_ids=selected)
                with zipfile.ZipFile(combined) as archive:
                    self.assertEqual(json.loads(archive.read("package.json"))["ranks"], selected)
                    for name in selected:
                        rank = json.loads(archive.read(f"ranks/{name}/rank.json"))
                        self.assertEqual(rank["stages"], [{**stages[0], "packageId": "combined"}, stages[1]])
                        self.assertEqual(archive.read(rank["preview"].removeprefix("package:")), name.encode())
                        self.assertEqual(archive.read(f"ranks/{name}/cover.png"), b"cover")

    def test_package_and_song_decoration_exports(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "assets"
            bundles = root / "bundles"
            bundles.mkdir()
            for package_id, kind, song_id in (("first", "titles", "one"), ("second", "characters", "two")):
                package = source / "packages" / package_id
                decoration = package / "decorations" / kind / "item"
                metadata = {"id": package_id, "name": package_id, "author": "", "version": "1",
                            "songs": [song_id], "decorations": {kind: ["item"]}}
                write_json(package / "package.json", metadata)
                write_json(decoration / "decoration.json", {"id": "item", "name": "Item",
                                                           "preview": "thumb.png", "images": ["frame.png"],
                                                           "clips": [{"name": "idle", "duration": 1, "tracks": {"frame": 0},
                                                                      "images": ["idle.png"]}],
                                                           "events": ["edge"], "start": "rest",
                                                           "actions": {"rest": {"clip": "idle",
                                                                                "transitions": [{"to": "rest", "at": 1}]}}})
                for name in ("thumb.png", "frame.png", "idle.png", "unused.png"):
                    (decoration / name).write_bytes(package_id.encode())
                song = package / "songs" / song_id
                write_json(song / "song.json", {"id": song_id, "name": song_id, "cover": "cover.png",
                                                "audio": "music.ogg", "preview": "music.ogg",
                                                "charts": [{"file": "map.json"}],
                                                "decorations": {"characters": ["other"]}})
                write_json(song / "map.json", {})
                decoration = song / "decorations/characters/other"
                write_json(decoration / "decoration.json", {"id": "other", "name": "Other",
                                                           "preview": "preview.png", "layers": [
                    {"image": "body.png"}, {"actions": {"idle": {"images": ["frame.png"],
                                                                  "duration": 0.5, "tracks": {"frame": 0}}}}]})
                for file in (song / "cover.png", song / "music.ogg", decoration / "preview.png",
                             decoration / "body.png", decoration / "frame.png"):
                    file.write_bytes(b"data")
                if package_id == "second":
                    with zipfile.ZipFile(bundles / "second.zip", "w") as archive:
                        for file in package.rglob("*"):
                            if file.is_file():
                                archive.write(file, file.relative_to(package).as_posix())
                    (package / "package.json").unlink()
            package = source / "packages/first"
            metadata = json.loads((package / "package.json").read_text())
            metadata["ranks"] = ["test-rank"]
            write_json(package / "package.json", metadata)
            rank = package / "ranks/test-rank"
            write_json(rank / "rank.json", {
                "id": "test-rank", "cover": "cover.png", "preview": "preview.ogg",
                "rewards": [{"grade": "B", "decorations": {"titles": ["reward"]}}]})
            write_json(rank / "decorations/titles/reward/decoration.json",
                       {"id": "reward", "image": "badge.png"})
            (rank / "cover.png").write_bytes(b"cover")
            (rank / "preview.ogg").write_bytes(b"preview")
            (rank / "decorations/titles/reward/badge.png").write_bytes(b"reward")
            manifest = root / "roots.json"
            write_json(manifest, {"resources": []})
            output = root / "resources.rpak"
            build(source, manifest, output, [], package_ids=["first"])
            with zipfile.ZipFile(output) as archive:
                descriptor = json.loads(archive.read("packages/first/package.json"))
                self.assertEqual(archive.read(
                    "packages/first/ranks/test-rank/decorations/titles/reward/badge.png"), b"reward")
                self.assertIn(
                    "packages/first/ranks/test-rank/decorations/titles/reward/decoration.json",
                    archive.namelist())
                self.assertEqual(descriptor["decorations"], {"titles": ["item"]})
                self.assertEqual(archive.read("packages/first/decorations/titles/item/frame.png"), b"first")
                self.assertEqual(archive.read("packages/first/decorations/titles/item/idle.png"), b"first")
                self.assertNotIn("packages/first/decorations/titles/item/unused.png", archive.namelist())
            build_music_package(source, output, "merged", "Merged", "Author", "1",
                                package_ids=["first", "second"], bundles=bundles)
            with zipfile.ZipFile(output) as archive:
                descriptor = json.loads(archive.read("package.json"))
                self.assertEqual(descriptor["decorations"], {"titles": ["item"], "characters": ["item"]})
                self.assertEqual(descriptor["ranks"], ["test-rank"])
                self.assertEqual(archive.read("ranks/test-rank/decorations/titles/reward/badge.png"), b"reward")
                self.assertEqual(archive.read("decorations/titles/item/frame.png"), b"first")
                self.assertEqual(archive.read("decorations/characters/item/frame.png"), b"second")
                self.assertEqual(archive.read("decorations/characters/item/idle.png"), b"second")
                self.assertIn("songs/two/decorations/characters/other/frame.png", archive.namelist())
            build_music_package(source, output, "one", "One", "Author", "1", selectors=["one"])
            with zipfile.ZipFile(output) as archive:
                self.assertNotIn("decorations", json.loads(archive.read("package.json")))
                self.assertNotIn("ranks", json.loads(archive.read("package.json")))
                self.assertFalse(any(name.startswith("ranks/") for name in archive.namelist()))
                self.assertIn("songs/one/decorations/characters/other/preview.png", archive.namelist())
            build_song(source / "packages/first/songs/one", output)
            with zipfile.ZipFile(output) as archive:
                self.assertIn("decorations/characters/other/frame.png", archive.namelist())
            write_json(source / "packages/first/decorations/titles/item/decoration.json", {"id": "wrong"})
            with self.assertRaisesRegex(ValueError, "decoration ID must match item"):
                build(source, manifest, output, [], package_ids=["first"])

    def test_selective_core_and_external_archives(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            package = {"id": "test", "name": "Test Pack", "author": "Author", "version": "1",
                       "songs": ["_song_Test", "_song_Other"]}
            write_json(source / "packages/index.json", {"formatVersion": 1, "packages": ["res://packages/test/package.json"]})
            write_json(source / "packages/test/package.json", package)
            for id, name in (("_song_Test", "Test"), ("_song_Other", "Other")):
                folder = source / "packages/test/songs" / id
                write_json(folder / "song.json", {"id": id, "name": name, "defaultOrder": 2 if name == "Test" else 1,
                    "cover": "cover.png", "audio": "audio.ogg", "preview": "preview.ogg", "charts": [{"file": "chart.json"}]})
                write_json(folder / "chart.json", {})
                for file in ("cover.png", "audio.ogg", "preview.ogg"):
                    (folder / file).write_bytes(name.encode())
            write_json(source / "data/common.json", {"title": {"texture": "res://images/endings/title.png"}})
            image = source / "images/endings/title.png"
            image.parent.mkdir(parents=True, exist_ok=True)
            image.write_bytes(b"referenced")
            (image.parent / "unused.png").write_bytes(b"unused")
            manifest = root / "roots.json"
            write_json(manifest, {"resources": ["res://data/common.json"]})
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
                self.assertEqual(set(json.loads(archive.read("package.json"))), {"formatVersion", "id", "name", "author", "version", "songs"})
                self.assertEqual(json.loads(archive.read("package.json"))["songs"], ["_song_Test"])
                self.assertIn("songs/_song_Test/song.json", archive.namelist())
                self.assertFalse(any(name.startswith(("fonts/", "images/", "data/")) for name in archive.namelist()))
            build(source, manifest, second, [], package_ids=["test"])
            with zipfile.ZipFile(second) as archive:
                self.assertEqual(json.loads(archive.read("packages/test/package.json"))["songs"], ["_song_Other", "_song_Test"])
            with self.assertRaisesRegex(ValueError, "Unknown song selectors"):
                build(source, manifest, second, ["unknown"])
            (source / "packages/test/package.json").write_text("invalid", encoding="utf-8")
            build(source, manifest, second, [])
            with zipfile.ZipFile(second) as archive:
                self.assertEqual(json.loads(archive.read("packages/index.json"))["packages"], [])
                self.assertIn("images/endings/title.png", archive.namelist())
                self.assertFalse(any(name.startswith("packages/test/") for name in archive.namelist()))

    def test_default_theme_survives_preparation_and_packaging(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            assets = root / "assets"
            default = root / "default"
            theme = "themes/default/"
            manifest = root / "roots.json"
            tap = "notes/tap/note-tap-body.png"
            write_json(manifest, {"resources": ["res://themes/default/theme.json"]})
            write_json(default / "theme.json", {
                "id": "default", "formatVersion": 1,
                "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {}},
                "notes": {"hold": {"patternOpacity": .75},
                          "tap": {"normal": {"left": "notes/tap/note-tap-left.png",
                                             "body": tap,
                                             "right": "notes/tap/note-tap-right.png"}}}})
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", default):
                prepare_resources(assets, manifest)
            write_json(assets / "packages/index.json", {"formatVersion": 1, "packages": []})
            output = root / "core.rpak"
            build(assets, manifest, output, [])
            with zipfile.ZipFile(output) as archive:
                packed = json.loads(archive.read(theme + "theme.json"))
                self.assertEqual(packed["id"], "default")
                self.assertEqual(packed["notes"]["hold"]["patternOpacity"], .75)
                self.assertGreater(len(archive.read(theme + tap)), 0)
                self.assertFalse(any(name.startswith("images/hud/notes/") for name in archive.namelist()))

    def test_optional_manifest_resources_are_included_only_when_present(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "assets"
            manifest = root / "roots.json"
            write_json(manifest, {
                "formatVersion": 1,
                "resources": ["res://themes/default/theme.json"],
                "optional": ["res://tutorial/tutorial.json", "res://tutorial/advanced.json"],
            })
            write_json(source / "themes/default/theme.json", {"id": "default", "formatVersion": 1})
            write_json(source / "packages/index.json", {"formatVersion": 1, "packages": []})
            without_tutorial = root / "without-tutorial.rpak"
            build(source, manifest, without_tutorial, [])
            with zipfile.ZipFile(without_tutorial) as archive:
                names = set(archive.namelist())
                self.assertIn("themes/default/theme.json", names)
                self.assertFalse(any(name.startswith("tutorial/") for name in names))

            write_json(source / "tutorial/tutorial.json", {"audio": "tutorial.ogg"})
            (source / "tutorial/tutorial.ogg").write_bytes(b"music")
            with_tutorial = root / "with-tutorial.rpak"
            build(source, manifest, with_tutorial, [])
            with zipfile.ZipFile(with_tutorial) as archive:
                names = set(archive.namelist())
                self.assertIn("tutorial/tutorial.json", names)
                self.assertIn("tutorial/tutorial.ogg", names)
                self.assertNotIn("tutorial/advanced.json", names)


if __name__ == "__main__":
    unittest.main()
