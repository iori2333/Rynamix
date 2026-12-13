import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from contextlib import ExitStack

from install_bga import install as install_bga, rewrite_archives, write_bga_directory
from install_song_decorations import install as install_song_decorations
from pack import build, build_music_package, decoration_images, read_library, theme_files, write_archive
from prepare import prepare, prepare_library, prepare_resources, prepare_slider
from song_pack import build_song
from song_metadata import bga_assets, published_video_valid


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


class PackTests(unittest.TestCase):
    def test_animation_inheritance_dependencies(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = {"formatVersion": 1, "animations": {"ending": {"ap": "fx/ap.json"}}}
            write_json(root / "fx/ap.json", {"_base": "templates/custom.json", "textures": {"title": "ap.png"}})
            write_json(root / "fx/templates/custom.json", {"_base": "_common.json"})
            base = root / "fx/templates/_common.json"
            write_json(base, {"duration": 1, "vertices": "mesh.bin",
                              "textures": {"title": "unused.png", "glow": "light.png"}})
            self.assertEqual(list(theme_files(manifest, root)),
                             ["fx/ap.json", "fx/templates/custom.json", "fx/templates/_common.json",
                              "fx/ap.png", "fx/templates/light.png", "fx/templates/mesh.bin"])
            for invalid in ("custom.json", "../outside.json", "/outside.json", "C:/outside.json"):
                write_json(base, {"_base": invalid})
                with self.assertRaises(ValueError):
                    list(theme_files(manifest, root))

    def test_theme_note_style(self):
        hold = {"pattern": {"normal": "fill.png", "holding": "active.png"}, "tailPivot": .6, "chordLength": 0,
                "patternOpacity": 0, "patternLength": 128}
        theme = {"formatVersion": 1, "notes": {"hold": hold}}
        self.assertEqual(list(theme_files(theme)), ["fill.png", "active.png"])
        for key, value in (("tailPivot", -1), ("patternLength", 0), ("chordLength", True),
                           ("patternOpacity", [1, 1]), ("patternOpacity", "fake.png")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                list(theme_files({"formatVersion": 1, "notes": {"hold": {key: value}}}))

    def test_hud_colors_are_not_resources(self):
        theme = {"formatVersion": 1, "hud": {"colors": {
            "combo": "#aabbCC00", "icon": "#12345678",
            "apGlow": "#FFDD99FF", "fcGlow": "#8FEDACFF", "missGlow": "#B45C7500"}}}
        self.assertEqual(list(theme_files(theme)), [])
        for colors in ({"score": "#ff00ab"}, {"icon": "#1234567g"}, {"title": 42},
                       {"difficulty": "#FFFFFFFF"}, ["#FFFFFFFF"]):
            with self.subTest(colors=colors), self.assertRaises(ValueError):
                list(theme_files({"formatVersion": 1, "hud": {"colors": colors}}))

    def test_hud_strip_layers(self):
        from PIL import Image
        from generate_hud_strips import write_hud_strips
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            write_hud_strips(root)
            layout = {}
            for name, parts, height in (
                ("piano", ("left", "body", "right"), 7),
                ("side", ("bottom", "body", "top"), 5),
                ("progress", ("body", "head"), 5),
            ):
                paths = {part: f"layout/{name}/core/{part}.png" for part in parts}
                layout[name] = {"core": paths}
                for part, path in paths.items():
                    with Image.open(root / path) as image:
                        if part == "head":
                            self.assertEqual(image.size, (45, height))
                            self.assertEqual(image.getchannel("A").getbbox(), (0, 0, 23, height))
                        else:
                            self.assertEqual(image.size, (1 if part == "body" else 16, height))
                            self.assertEqual(image.getextrema(), ((255, 255),) * 4)
            files = theme_files({"formatVersion": 1, "layout": layout})
            self.assertEqual(set(files), {path.relative_to(root).as_posix()
                                          for path in root.glob("layout/*/*/*.png")})

    def test_mixer_layers(self):
        from PIL import Image
        slider = {"body": "core.png", "frame": "rim.png"}
        theme = {"formatVersion": 1, "layout": {"slider": slider}}
        self.assertEqual(list(theme_files(theme)), ["core.png", "rim.png"])
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = Image.new("RGBA", (87, 242), (255, 64, 32, 128))
            source.save(root / "slider.png")
            prepare_slider(root / "slider.png", root / "core.png", root / "rim.png")
            with Image.open(root / "core.png") as body, Image.open(root / "rim.png") as frame:
                self.assertEqual(body.getchannel("A").getbbox(), (17, 17, 70, 225))
                for layer in (body, frame):
                    self.assertEqual(layer.convert("RGB").tobytes(), source.convert("RGB").tobytes())
                self.assertEqual(Image.alpha_composite(frame, body).tobytes(), source.tobytes())

    def test_particle_canvas_axes(self):
        from animations import negate, transform
        source = {"position": {"x": 10, "y": 50, "z": -3},
                  "rotation": {"x": .5, "y": .5, "z": .5, "w": .5}}
        self.assertEqual(transform(source), {"position": [10, -50, -3], "rotation": [-.5, .5, -.5, .5]})
        curve = {"interpolation": "hermite", "keys": [[.25, 42, 3, -6]]}
        self.assertEqual(negate({"min": 2, "max": curve}), {
            "min": {"interpolation": "hermite", "keys": [[.25, -42, -3, 6]]}, "max": -2})

    def test_hold_patterns(self):
        from PIL import Image

        with self.assertRaises(ValueError):
            list(theme_files({"formatVersion": 1, "animations": {"notes": {"holding": "pulse.json"}}}))
        with self.assertRaises(ValueError):
            list(theme_files({"formatVersion": 1, "notes": {"hold": {"pattern": {"normal": "fill.png"}}}}))
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            theme = Path("themes/default")
            pattern = {"holding": "held.png", "normal": "fill.png"}
            manifest = {"formatVersion": 1, "layout": {"slider": {}}, "notes": {"hold": {"pattern": pattern}},
                        "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {}}}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(root / "authored" / theme / "theme.json", manifest)
            with patch("prepare.AUTHORED", root / "authored"):
                prepare_resources(root / "staging", root / "assets", root / "roots.json", "themes/default/")
            output = root / "assets" / theme
            self.assertEqual(set(theme_files(manifest, output)), {"fill.png", "held.png"})
            with Image.open(output / "fill.png") as normal, Image.open(output / "held.png") as held:
                self.assertEqual(normal.size, held.size)
                self.assertEqual(normal.getchannel("A").tobytes(), held.getchannel("A").tobytes())
                self.assertGreater(normal.getpixel((0, 0))[0], normal.getpixel((0, 0))[1])
                self.assertGreater(held.getpixel((0, 0))[1], held.getpixel((0, 0))[0])
                for tile in (normal, held):
                    last = tile.height - 1
                    self.assertEqual(tile.crop((0, 0, tile.width, 1)).tobytes(),
                                     tile.crop((0, last, tile.width, last + 1)).tobytes())

    def test_default_note_joins(self):
        from generate_notes import note_parts

        notes = note_parts()
        hold = notes["hold"]
        for strip in (*notes["tap"].values(), notes["chain"]["normal"],
                      hold["head"], hold["headChord"], hold["tail"]):
            left, body, right = (strip[part] for part in ("left", "body", "right"))
            self.assertEqual(left.height, body.height)
            self.assertEqual(right.height, body.height)
            self.assertEqual(left.crop((left.width - 1, 0, left.width, left.height)).tobytes(), body.tobytes())
            self.assertEqual(right.crop((0, 0, 1, right.height)).tobytes(), body.tobytes())
        for normal, chord in ((notes["tap"]["normal"], notes["tap"]["chord"]),
                              (hold["head"], hold["headChord"])):
            for key in normal:
                self.assertEqual(normal[key].size, chord[key].size)
        emblem = notes["chain"]["emblem"]
        body = notes["chain"]["normal"]["body"]
        top = (emblem.height - body.height) // 2
        for x in (0, emblem.width - 1):
            self.assertEqual(emblem.crop((x, top, x + 1, top + body.height)).tobytes(), body.tobytes())

    def test_default_flashes_use_authored_geometry_and_generated_textures(self):
        from PIL import Image

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging, assets, authored = root / "staging", root / "assets", root / "authored"
            theme = Path("themes/default")
            paths = {"normal": "fx/normal.json", "mixer": "fx/slider.json"}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(authored / theme / "theme.json", {"formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": paths, "hit": {}, "grade": {}, "ending": {}}})
            states = ("perfect", "good", "miss")
            normal = {
                "textures": {key: f"art/{key}.png" for key in states},
                "referenceWidth": 192, "padYOffset": -96, "pivot": [.5, .75],
                "judgments": {key: {"size": [320, 160], "pianoYOffset": 0, "padXOffset": 0}
                              for key in states},
            }
            mixer = {"textures": {"mixer": "slider.png"}, "size": [384, 240], "pivot": [.5, .75]}
            for name, definition in (("normal", normal), ("mixer", mixer)):
                definition.update(duration=.25, tracks={"opacity": 1, "scaleX": 1})
                write_json(authored / theme / f"animations/flash/{name}.json", definition)
            with patch("prepare.AUTHORED", authored):
                prepare_resources(staging, assets, root / "roots.json")
            for name, definition in (("normal", normal), ("mixer", mixer)):
                clip = assets / theme / paths[name]
                self.assertEqual(json.loads(clip.read_bytes()), definition)
                for key, texture in definition["textures"].items():
                    with Image.open(clip.parent / texture) as image:
                        self.assertEqual(image.size, (384, 240) if key == "mixer" else (320, 160))
                        alpha = image.getchannel("A")
                        self.assertEqual(alpha.tobytes(), alpha.transpose(Image.Transpose.FLIP_LEFT_RIGHT).tobytes())
                        self.assertGreater(alpha.getpixel((image.width // 2 + 64, image.height * 3 // 4)), 200)
                        self.assertEqual(alpha.getpixel((0, 0)), 0)
                        self.assertEqual(alpha.getpixel((image.width // 2, image.height * 3 // 4)) == 0,
                                         key == "miss")
                        if key != "miss":
                            # Above the impact, the light spans the note without separate rays.
                            x, y = image.width // 4, image.height // 2
                            band = image.crop((x, y, image.width - x, y + 1))
                            self.assertTrue(all(lo == hi for lo, hi in band.getextrema()))
                            self.assertGreater(band.getpixel((0, 0))[3], 0)

    def test_default_theme_survives_preparation_and_packaging(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging = root / "staging"
            assets = root / "assets"
            theme = "themes/default/"
            manifest = root / "roots.json"
            tap = "notes/tap/note-tap-body.png"
            write_json(manifest, {"resources": ["res://" + theme + tap]})
            notes = staging / "hud/notes/tap"
            notes.mkdir(parents=True)
            (notes / "note-tap-body.png").write_bytes(b"tap")
            with patch("prepare.AUTHORED", root / "authored"):
                prepare_resources(staging, assets, manifest)
            write_json(assets / theme / "theme.json", {"id": "default", "formatVersion": 1,
                "animations": {"flash": {"normal": "fx/normal.json"}},
                "notes": {"hold": {"patternOpacity": .75},
                          "tap": {"normal": {"left": tap, "body": tap, "right": tap}}}})
            write_json(assets / theme / "fx/normal.json", {"_base": "_common.json"})
            write_json(assets / theme / "fx/_common.json", {"textures": {"perfect": "art.png"}})
            (assets / theme / "fx/art.png").write_bytes(b"flash")
            write_json(manifest, {"resources": ["res://themes/default/theme.json"]})
            write_json(assets / "packages/index.json", {"version": 3, "packages": []})
            output = root / "core.rpak"
            build(assets, manifest, output, [])
            with zipfile.ZipFile(output) as archive:
                packed = json.loads(archive.read(theme + "theme.json"))
                self.assertEqual(packed["id"], "default")
                self.assertEqual(packed["notes"]["hold"]["patternOpacity"], .75)
                self.assertEqual(archive.read(theme + "fx/art.png"), b"flash")
                self.assertEqual(archive.read(theme + "notes/tap/note-tap-body.png"), b"tap")
                self.assertFalse(any(name.startswith("images/hud/notes/") for name in archive.namelist()))

    def test_install_song_decorations_preserves_existing_song_metadata_and_index(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "assets"
            bundles = root / "bundles"
            work = root / "work"
            entries = [("Phase1Free", "dynamix", "One"), ("Package1", "dynamix.package-001", "Two")]
            write_json(source / "library.json", {"songs": [
                {"dir": id, "defaultOrder": order} for order, (_, _, id) in enumerate(entries)
            ]})
            decoration = {"id": "item", "name": "Item", "preview": "image.png"}
            decorations = {"characters": ["item"]}
            for original, package, song_id in entries:
                song = source / "songs" / song_id
                write_json(song / "song.json", {"id": song_id, "package": original, "decorations": decorations})
                descriptor = song / "decorations/characters/item/decoration.json"
                write_json(descriptor, decoration)
                descriptor.with_name("image.png").write_bytes(b"image")
            base = {"charts": [{"file": "hidden.json"}], "bga": {"file":"bga/loop.webm"}}
            package = {"id": "dynamix", "songs": ["one", "hidden"]}
            write_json(bundles / "dynamix/package.json", package)
            loose_song = bundles / "dynamix/songs/one/song.json"
            write_json(loose_song, {"id": "one", **base})
            hidden = bundles / "dynamix/songs/hidden/song.json"
            write_json(hidden, {"id": "hidden", **base})
            archive = bundles / "dynamix.package-001.zip"
            prefix = "songs/Two/"
            write_archive(archive, {}, {"package.json": {"id": "dynamix.package-001", "songs": ["Two"]},
                                       prefix + "song.json": {"id": "Two", **base},
                                       prefix + "hidden.json": {"existing": True}})
            before = archive.read_bytes()
            install_song_decorations(source, bundles, work)

            self.assertEqual(json.loads(loose_song.read_bytes()), {"id": "one", **base, "decorations": decorations})
            self.assertEqual(json.loads(hidden.read_bytes()), {"id": "hidden", **base})
            self.assertEqual((loose_song.parent / "decorations/characters/item/image.png").read_bytes(), b"image")
            with zipfile.ZipFile(archive) as installed:
                index = json.loads(installed.read("resource-index.json"))
                records = {entry["id"]: entry["sha256"] for entry in index["resources"]}
                self.assertEqual(json.loads(installed.read(prefix + "song.json")),
                                 {"id": "Two", **base, "decorations": decorations})
                self.assertEqual(json.loads(installed.read(prefix + "hidden.json")), {"existing": True})
                self.assertEqual(json.loads(installed.read(prefix + "decorations/characters/item/decoration.json")),
                                 decoration)
                self.assertEqual(records, {"res://" + name: hashlib.sha256(installed.read(name)).hexdigest()
                                           for name in installed.namelist() if name != "resource-index.json"})
            backups = list(work.glob("*/*.zip"))
            self.assertEqual([path.read_bytes() for path in backups], [before])
            after = archive.read_bytes()
            install_song_decorations(source, bundles, work)
            self.assertEqual(list(work.glob("*/*.zip")), backups)
            self.assertEqual(archive.read_bytes(), after)

    def test_standalone_song_zip(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "song"
            metadata = {"id": "solo", "cover": "cover.png", "audio": ["audio.ogg"],
                        "preview": "audio.ogg", "charts": [{"file": "map.json"}],
                        "bga": {"file":"bga/loop.webm"}}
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

    def test_video_only_bga_in_directories_and_zip_packages(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            videos = root / "video"
            write_json(videos / "manifest.json", {"charts": {"a": {"file": "_map_a.mp4"}, "b": {"file": "_map_a.mp4"}}})
            (videos / "_map_a.mp4").write_bytes(b"intro and loop")
            metadata = {"id": "_song_example", "charts": [{"id": "a"}, {"id": "b"}]}
            assets = bga_assets(videos, metadata)
            self.assertEqual(metadata["bga"], {"file": "bga/_bga_example.mp4"})

            song = root / "package/songs/example"
            write_json(song / "bga/runtime/animation.json", {})
            backup = root / "backup"
            write_bga_directory(song, assets, backup, metadata)
            self.assertEqual({p.name for p in (song / "bga").iterdir()},
                             {"_bga_example.mp4"})
            self.assertTrue((backup / "package/example/bga/runtime/animation.json").is_file())
            self.assertEqual(json.loads((song / "song.json").read_bytes()), metadata)

            write_json(videos / "manifest.json", {"charts": {"a": {"file": "_map_a.mp4"}, "b": {"file": "_map_b.mp4"}}})
            (videos / "_map_b.mp4").write_bytes(b"unique")
            assets = bga_assets(videos, metadata)
            self.assertEqual(metadata["bga"], [{"file": "bga/_bga_a.mp4"}, {"file": "bga/_bga_b.mp4"}])
            prefix = "songs/example/"
            path = root / "package.zip"
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr(prefix + "bga/runtime/animation.json", "{}")
                archive.writestr(prefix + "bga/video/_map_a.mp4", b"old")
                archive.writestr(prefix + "chart.json", "{}")
            rewrite_archives({path: {prefix + name: source for name, source in assets.items()}},
                             {path: [prefix + "bga/"]}, backup)
            with zipfile.ZipFile(path) as archive:
                self.assertEqual(set(archive.namelist()),
                                 {prefix + "chart.json", *(prefix + name for name in assets)})
                self.assertEqual(archive.read(prefix + "bga/_bga_a.mp4"), b"intro and loop")
                self.assertEqual(archive.getinfo(prefix + "bga/_bga_b.mp4").compress_type, zipfile.ZIP_STORED)

    def test_shared_bga_has_independent_loop_points(self):
        with tempfile.TemporaryDirectory() as temporary:
            videos = Path(temporary)
            loop = {"start": 0, "end": 1.125}
            write_json(videos / "manifest.json", {"charts": {
                "a": {"file": "shared.mp4", "loop": loop},
                "b": {"file": "shared.mp4"}, "c": None}})
            (videos / "shared.mp4").write_bytes(b"video")
            song = {"id": "_song_example", "charts": [{"id": key} for key in "abc"]}
            assets = bga_assets(videos, song)
            self.assertEqual(len(assets), 1)
            path = next(iter(assets))
            self.assertEqual(song["bga"], [{"file": path, "loop": loop}, {"file": path}, None])

    def test_staged_bga_can_reuse_verified_published_video(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            videos = root / "work/asset-staging/video"
            archive_path = root / "bundles/example.zip"
            archive_path.parent.mkdir()
            entry = "songs/example/bga/_bga_example.mp4"
            payload = b"published BGA"
            reference = {"path": "bundles/example.zip", "entry": entry,
                         "sha256": hashlib.sha256(payload).hexdigest()}
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr(entry, payload)
            write_json(videos / "manifest.json", {"charts": {"a": {"file": "_map_a.mp4"}},
                                                  "published": {"_map_a.mp4": reference}})
            metadata = {"id": "_song_example", "charts": [{"id": "a"}]}

            with patch("song_metadata.REPOSITORY", root), ExitStack() as stack:
                asset = bga_assets(videos, metadata, stack)["bga/_bga_example.mp4"]
                self.assertEqual(asset.read_bytes(), payload)
                self.assertTrue(published_video_valid(reference))
                with zipfile.ZipFile(archive_path, "w") as archive:
                    archive.writestr(entry, b"other video")
                self.assertFalse(published_video_valid(reference))
                with self.assertRaisesRegex(ValueError, "render it again"):
                    bga_assets(videos, metadata, stack)
            self.assertFalse(asset.exists())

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
                            "preview": "music.ogg", "charts": [{"file": "map.json"}], "bga": {"file": "package:" + video, "loop": {"start": 0.25, "end": 3}}})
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
                self.assertEqual(json.loads(archive.read("song.json"))["bga"], {"file": video, "loop": {"start": 0.25, "end": 3}})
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
                    "id": name, "schemaVersion": 1, "name": name, "stages": stages,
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

    def test_tutorial_audio_dependency(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source, output = root / "source", root / "output"
            write_json(source / "tutorial.json", {"mapId": "test"})
            (source / "bgm").mkdir()
            (source / "bgm/tutorial.ogg").write_bytes(b"music")
            manifest = root / "roots.json"
            write_json(manifest, {"resources": ["res://tutorial/tutorial.json"]})
            definition = root / "definition.json"
            write_json(definition, {"audio": "demo.ogg"})
            with patch("prepare.TUTORIAL", definition):
                prepare_resources(source, output, manifest, "tutorial/")
            write_json(output / "packages/index.json", {"version": 3, "packages": []})
            archive = root / "tutorial.rpak"
            build(output, manifest, archive, [])
            with zipfile.ZipFile(archive) as packed:
                data = json.loads(packed.read("tutorial/tutorial.json"))
                self.assertEqual(data["audio"], "demo.ogg")
                self.assertEqual(packed.read("tutorial/demo.ogg"), b"music")
            write_json(definition, {"audio": "../outside.ogg"})
            with patch("prepare.TUTORIAL", definition), self.assertRaises(ValueError):
                prepare_resources(source, output, manifest, "tutorial/")

    def test_prepare_copies_and_uses_id_directories(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "assets"
            payloads = {
                "images/sprites/name.png": b"logo", "bgm/result.ogg": b"result",
                "bgm/unused.ogg": b"unused", "audio/hit.ogg": b"hit",
                "bgm/tutorial.ogg": b"tutorial music", "tutorial.json": b'{"mapId":"_map_tutorial"}',
                "library.json": b'{"songs":[{"dir":"Test","name":"Test","defaultOrder":1}]}',
                "songs/Test/song.json": b'{"id":"test","package":null}',
            }
            for name, data in payloads.items():
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            manifest = Path(temporary) / "roots.json"
            write_json(manifest, {"resources": ["res://themes/default/theme.json", "res://tutorial/tutorial.json"]})
            authored = Path(temporary) / "authored"
            patcher = patch("prepare.AUTHORED", authored)
            patcher.start()
            self.addCleanup(patcher.stop)
            write_json(authored / "themes/default/theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {}},
                "icons": {"rank": "symbols/cup.svg"}, "startup": {"logo": "title.png"},
                "audio": {"music": {"result": "after.ogg"}, "effects": {"hit": "tap.ogg"}}})
            icon = authored / "images/symbols/cup.svg"
            icon.parent.mkdir(parents=True)
            icon.write_bytes(b"icon")
            output = source / "v1"
            bundles = Path(temporary) / "bundles"
            prepare(source, output, manifest, bundles)
            self.assertEqual({name: (source / name).read_bytes() for name in payloads}, payloads)
            theme = output / "themes/default"
            self.assertEqual((theme / "title.png").read_bytes(), b"logo")
            self.assertEqual((theme / "symbols/cup.svg").read_bytes(), b"icon")
            self.assertEqual((theme / "after.ogg").read_bytes(), b"result")
            self.assertEqual((theme / "tap.ogg").read_bytes(), b"hit")
            self.assertFalse((output / "audio").exists() or (output / "images").exists())
            self.assertFalse((theme / "unused.ogg").exists())
            self.assertEqual((output / "tutorial/tutorial.ogg").read_bytes(), b"tutorial music")
            tutorial = json.loads((output / "tutorial/tutorial.json").read_bytes())
            self.assertEqual(tutorial["mapId"], "_map_tutorial")
            authored = json.loads(Path(__file__).with_name("tutorial.json").read_bytes())
            self.assertEqual(tutorial, {"mapId": "_map_tutorial", **authored})
            self.assertEqual(tutorial["hints"][0]["bar"], 0)
            for item in [tutorial["song"], *(hint["text"] for hint in tutorial["hints"])]:
                self.assertEqual(set(item), {"en", "zh-Hans", "zh-Hant", "ja"})
            descriptor = json.loads((bundles / "unclassified/package.json").read_bytes())
            self.assertEqual(set(descriptor), {"id", "name", "author", "version", "songs"})
            self.assertEqual(descriptor["songs"], ["test"])
            self.assertEqual(descriptor["author"], "Dynamix")
            self.assertEqual(json.loads((bundles / "unclassified/songs/test/song.json").read_bytes())["id"], "test")
            # Rebuilding songs must preserve authored rank declarations.
            descriptor["ranks"] = ["existing-rank"]
            write_json(bundles / "unclassified/package.json", descriptor)
            prepare(source, output, manifest, bundles)
            self.assertEqual(json.loads((bundles / "unclassified/package.json").read_bytes())["ranks"], ["existing-rank"])

    def test_prepare_shares_one_wave_video_across_the_group(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "staging"
            songs = ["_song_anamnesis", "_song_EvilsWasComing", "_song_Ornament"]
            entries = [{"dir": id, "defaultOrder": i, "charts": [{"id": id}]}
                       for i, id in enumerate(songs)]
            write_json(source / "library.json", {"songs": entries})
            for id in songs:
                write_json(source / "songs" / id / "song.json", {"id": id, "package": None})
            videos = source / "songs/_song_Ornament/bga/video"
            loop = {"start": 10, "end": 14}
            name = "_bga_WaveTest_01.mp4"
            write_json(videos / "manifest.json", {"charts": {
                "_song_Ornament": {"file": name, "loop": loop}}})
            (videos / name).write_bytes(b"wave")
            write_json(root / "roots.json", {"resources": []})
            with patch("prepare.new_backup", return_value=root / "backup"):
                prepare(source, root / "runtime", root / "roots.json", root / "bundles")
            package = root / "bundles/dynamix.wave-test"
            self.assertEqual((package / "bga" / name).read_bytes(), b"wave")
            for id in songs:
                song = package / "songs" / id
                self.assertFalse((song / "bga").exists())
                metadata = json.loads((song / "song.json").read_bytes())
                self.assertEqual(metadata["bga"], {"file": f"package:bga/{name}", "loop": loop})

            # Updating any member of an archived group replaces its shared video once.
            bundles = root / "archived"
            archive = bundles / "dynamix.wave-test.zip"
            write_archive(archive, {p.relative_to(package).as_posix(): p
                                    for p in package.rglob("*") if p.is_file()}, {})
            (videos / name).write_bytes(b"new video")
            with patch("install_bga.new_backup", return_value=root / "backup"):
                install_bga(source / "songs", bundles, [songs[0]])
            with zipfile.ZipFile(archive) as updated:
                self.assertEqual(updated.read("bga/" + name), b"new video")
                self.assertEqual(sum(path.endswith(".mp4") for path in updated.namelist()), 1)
                for record in json.loads(updated.read("resource-index.json"))["resources"]:
                    content = updated.read(record["id"].removeprefix("res://"))
                    self.assertEqual(hashlib.sha256(content).hexdigest(), record["sha256"])
                for id in songs:
                    data = json.loads(updated.read(f"songs/{id}/song.json"))
                    self.assertEqual(data["bga"], {"file": f"package:bga/{name}", "loop": loop})

    def test_prepare_installs_a_rank_only_package(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "staging"
            package = source / "rank-packages/dynamix.wave-test"
            write_json(source / "library.json", {"songs": []})
            write_json(package / "ranks.json", {"ranks": ["rank"]})
            write_json(package / "ranks/rank/rank.json", {"id": "rank"})
            (package / "preview").mkdir()
            (package / "preview/shared.ogg").write_bytes(b"preview")
            manifest = Path(temporary) / "roots.json"
            write_json(manifest, {"resources": []})
            output = Path(temporary) / "runtime"
            prepare(source, output, manifest, Path(temporary) / "bundles")
            installed = Path(temporary) / "bundles/dynamix.wave-test"
            self.assertEqual(json.loads((installed / "package.json").read_bytes())["ranks"], ["rank"])
            self.assertEqual((installed / "preview/shared.ogg").read_bytes(), b"preview")
            self.assertEqual(json.loads((output / "packages/index.json").read_bytes())["packages"],
                             [])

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
                self.assertEqual(set(json.loads(archive.read("package.json"))), {"id", "name", "author", "version", "songs"})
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


if __name__ == "__main__":
    unittest.main()
