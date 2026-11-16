import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from pack import build
from prepare import prepare


class PackTests(unittest.TestCase):
    def test_prepare_copies_versioned_runtime_assets(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "assets"
            payloads = {
                "endings/failed.json": b'{"texture":"title.png"}',
                "endings/title.png": b"image",
                "bgm/result.ogg": b"result BGM",
                "bgm/unused.ogg": b"unused BGM",
                "audio/hit_muted.wav": b"hit",
                "library.json": b'{"songs":[]}',
                "songs/Test/song.json": b"song metadata",
            }
            for path, data in payloads.items():
                file = source / path
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_bytes(data)
            manifest = Path(temporary) / "roots.json"
            manifest.write_text(json.dumps({"resources": [
                "res://data/endings/failed.json", "res://audio/result.ogg",
                "res://audio/hit_muted.wav",
            ]}), encoding="utf-8")
            output = source / "v1"
            prepare(source, output, manifest)
            self.assertEqual({path: (source / path).read_bytes() for path in payloads}, payloads)
            self.assertEqual((output / "images/endings/title.png").read_bytes(), b"image")
            self.assertEqual(json.loads((output / "data/endings/failed.json").read_bytes()),
                             {"texture": "res://images/endings/title.png"})
            self.assertEqual({path.name for path in (output / "audio").iterdir()},
                             {"result.ogg", "hit_muted.wav"})
            self.assertEqual((output / "songs/Test/song.json").read_bytes(), b"song metadata")

    def test_selected_dependency_closure_and_reproducibility(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            files = {
                "data/endings/failed.json": json.dumps({"title": {"texture": "res://images/endings/title.png"}}).encode(),
                "images/endings/title.png": b"referenced texture",
                "images/endings/unused.png": b"unused texture",
                "songs/Test [_song_Test]/cover.png": b"cover",
                "songs/Test [_song_Test]/audio.ogg": b"audio",
                "songs/Test [_song_Test]/preview.ogg": b"preview",
                "songs/Test [_song_Test]/chart.json": b"{}",
                "original-apk.apk": b"unused original data",
            }
            for path, data in files.items():
                file = source / path
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_bytes(data)
            song = {"name": "Test", "dir": "Test [_song_Test]", "cover": "cover.png",
                    "audio": "audio.ogg", "preview": "preview.ogg", "charts": [{"file": "chart.json"}]}
            (source / "library.json").write_text(json.dumps({"version": 1, "songs": [song, {**song, "name": "Other", "dir": "Other"}]}), encoding="utf-8")
            manifest = root / "roots.json"
            manifest.write_text(json.dumps({"version": 1, "resources": ["res://data/endings/failed.json"]}), encoding="utf-8")
            first, second = root / "first.rpak", root / "second.rpak"
            build(source, manifest, first, ["_song_Test"])
            build(source, manifest, second, ["Test"])
            self.assertEqual(first.read_bytes(), second.read_bytes())
            with zipfile.ZipFile(first) as archive:
                self.assertEqual(set(archive.namelist()), {
                    "data/endings/failed.json", "images/endings/title.png", "library.json", "resource-index.json",
                    "songs/Test [_song_Test]/cover.png", "songs/Test [_song_Test]/audio.ogg",
                    "songs/Test [_song_Test]/preview.ogg", "songs/Test [_song_Test]/chart.json",
                })
                self.assertEqual(json.loads(archive.read("library.json"))["songs"], [song])
                self.assertEqual(archive.getinfo("songs/Test [_song_Test]/audio.ogg").compress_type, zipfile.ZIP_STORED)
                self.assertEqual(archive.getinfo("data/endings/failed.json").compress_type, zipfile.ZIP_DEFLATED)
            with self.assertRaisesRegex(ValueError, "Unknown song selectors"):
                build(source, manifest, second, ["unknown"])


if __name__ == "__main__":
    unittest.main()
