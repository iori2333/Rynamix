import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from prepare import prepare_resources
from theme import theme_files
from tools.extract.pack import build


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


class ThemeTests(unittest.TestCase):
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
        from generate_default.hud_strips import write_hud_strips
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
        from generate_default.slider import slider_parts

        parts = slider_parts()
        body, frame = parts["body"], parts["frame"]
        self.assertEqual(body.size, (87, 242))
        self.assertEqual(frame.size, (87, 242))
        self.assertEqual(frame.getchannel("A").getbbox(), (17, 17, 70, 225))
        self.assertEqual(body.getchannel("A").getbbox(), (21, 21, 66, 221))
        white = (244, 253, 254, 255)
        for x in range(17, 70):
            for y in (17, 224):
                self.assertEqual(frame.getpixel((x, y)), white)
        for y in range(17, 225):
            for x in (17, 69):
                self.assertEqual(frame.getpixel((x, y)), white)
        self.assertEqual(body.getpixel((43, 21)), (149, 237, 239, 255))
        self.assertEqual(body.getpixel((43, 29)), (101, 222, 231, 255))
        self.assertEqual(body.getpixel((43, 40)), (32, 156, 170, 255))
        self.assertEqual(body.getpixel((43, 60)), (32, 156, 170, 255))
        for y in (83, 95, 107, 119, 131, 143, 155):
            self.assertEqual(body.getpixel((43, y)), white)
            self.assertEqual(body.getpixel((43, y + 3)), white)
        for y in range(17):
            self.assertEqual(body.getpixel((43, y))[3], 0)
        combined = Image.alpha_composite(frame, body)
        self.assertEqual(combined.getpixel((17, 17)), white)
        self.assertEqual(combined.getpixel((43, 60)), (32, 156, 170, 255))
        self.assertEqual(combined.getpixel((43, 143)), white)

    def test_particle_canvas_axes(self):
        from generate_dynamix.animations import negate, transform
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
                self.assertGreater(normal.getpixel((0, 0))[2], normal.getpixel((0, 0))[0])
                self.assertGreater(held.getpixel((0, 0))[1], held.getpixel((0, 0))[0])
                for tile in (normal, held):
                    last = tile.height - 1
                    self.assertEqual(tile.crop((0, 0, tile.width, 1)).tobytes(),
                                     tile.crop((0, last, tile.width, last + 1)).tobytes())

    def test_default_note_joins(self):
        from generate_default.notes import note_parts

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
        colors = [body.getpixel((0, y)) for y in range(body.height)]
        ink = colors[0]
        runs = []
        for color in colors:
            if runs and runs[-1][0] == color:
                runs[-1][1] += 1
            else:
                runs.append([color, 1])
        self.assertEqual([color for color, _ in runs],
                         [ink, (0xFA, 0x51, 0x6E, 255), (0xFF, 0xDC, 0xE1, 255),
                          (0xFA, 0x51, 0x6E, 255), ink])
        self.assertEqual([length for _, length in runs[1:4]], [5, 5, 5])
        def face_bands(image):
            x = image.width - 3
            bands = []
            for y in range(image.height):
                color = image.getpixel((x, y))
                if color[:3] == ink[:3]:
                    continue
                if bands and bands[-1][0] == color:
                    bands[-1][1] += 1
                else:
                    bands.append([color, 1])
            return [(tuple(color[:3]), length) for color, length in bands]

        normal = [((0x95, 0xED, 0xEF), 7), ((0x65, 0xDE, 0xE7), 7),
                  ((0x45, 0xCA, 0xD7), 7), ((0x20, 0x9C, 0xAA), 7)]
        chord = [((0xF4, 0xFD, 0xFE), 7), ((0xD4, 0xF8, 0xF9), 7),
                 ((0xB5, 0xF2, 0xF4), 7), ((0x95, 0xED, 0xEF), 7)]
        self.assertEqual(face_bands(notes["tap"]["normal"]["left"]), normal)
        self.assertEqual(face_bands(notes["hold"]["head"]["left"]), normal)
        self.assertEqual(face_bands(notes["tap"]["chord"]["left"]), chord)
        self.assertEqual(face_bands(notes["hold"]["headChord"]["left"]), chord)
        for tap_image, hold_image in (
                (notes["tap"]["normal"]["left"], notes["hold"]["head"]["left"]),
                (notes["tap"]["chord"]["left"], notes["hold"]["headChord"]["left"])):
            self.assertEqual([tap_image.getpixel((x, 10)) for x in range(11)],
                             [hold_image.getpixel((x, 10)) for x in range(11)])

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
                        self.assertGreater(alpha.getpixel(
                            (image.width // 2, image.height * 3 // 4)), 0)
                        # Above the impact, the light spans the note without separate rays.
                        x, y = image.width // 4, image.height // 2
                        band = image.crop((x, y, image.width - x, y + 1))
                        self.assertTrue(all(lo == hi for lo, hi in band.getextrema()))
                        self.assertGreater(band.getpixel((0, 0))[3], 0)

    def test_default_hits_use_authored_profiles_and_generated_textures(self):
        from PIL import Image

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging, assets, authored = root / "staging", root / "assets", root / "authored"
            theme = Path("themes/default")
            paths = {"perfect": "fx/perfect.json", "good": "fx/good.json",
                     "hold": "fx/hold.json", "mixer": "fx/mixer.json"}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(authored / theme / "theme.json", {"formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": paths, "grade": {}, "ending": {}}})
            definitions = {}
            for kind in paths:
                definition = {
                    "textures": {"particle": "textures/square.png"}, "duration": 1, "tracks": {},
                    "transform": {"position": [0, 0, 0], "rotation": [0, 0, 0, 1]},
                    "shape": [1, 1, 1], "startColor": [1, 1, 1, 1],
                    "velocityEnabled": False, "worldVelocity": False,
                    "limitEnabled": False, "separateLimit": False, "dampen": 0,
                    "marker": kind,
                }
                definition["emission" if kind == "hold" else "burst"] = 1
                definitions[kind] = definition
                write_json(authored / theme / f"animations/hit/{kind}.json", definition)
            with patch("prepare.AUTHORED", authored):
                prepare_resources(staging, assets, root / "roots.json")
            for kind, path in paths.items():
                clip = assets / theme / path
                self.assertEqual(json.loads(clip.read_bytes()), definitions[kind])
                with Image.open(clip.parent / definitions[kind]["textures"]["particle"]) as image:
                    self.assertEqual(image.size, (64, 64))
                    alpha = image.getchannel("A")
                    self.assertGreater(alpha.getpixel((32, 32)), 240)
                    self.assertLess(alpha.getpixel((0, 0)), 16)
                    self.assertGreater(alpha.getpixel((32, 32)), alpha.getpixel((32, 8)))
                    self.assertEqual(alpha.tobytes(),
                                     alpha.transpose(Image.Transpose.FLIP_LEFT_RIGHT).tobytes())
                    self.assertEqual(alpha.tobytes(),
                                     alpha.transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes())

    def test_default_endings_are_generated_from_authored_timings(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging, assets, authored = root / "staging", root / "assets", root / "authored"
            theme = Path("themes/default")
            paths = {
                "ap": "animations/ending/ap.json",
                "fc": "animations/ending/fc.json",
                "failed": "animations/ending/failed.json",
            }
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(authored / theme / "theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": paths}})
            success = {
                "duration": 3.2,
                "tracks": {
                    "shade": {"interpolation": "smoothStep", "keys": [[0, 0], [0.32, 0.89]]},
                    "opacity": {"interpolation": "smoothStep", "keys": [[2.75, 1], [3.2, 0]]},
                    "frame": {"keys": [[0, 0], [3.2, 1]]},
                },
            }
            failed = {
                "duration": 2.4,
                "tracks": {
                    "shade": {"interpolation": "smoothStep", "keys": [[0, 0], [0.32, 0.76]]},
                    "opacity": {"interpolation": "smoothStep", "keys": [[1.85, 1], [2.4, 0]]},
                },
            }
            write_json(authored / theme / "animations/ending/success.json", success)
            write_json(authored / theme / "animations/ending/failed.json", failed)
            with patch("prepare.AUTHORED", authored):
                prepare_resources(staging, assets, root / "roots.json")
            clips = {}
            for kind in ("ap", "fc", "failed"):
                path = assets / theme / paths[kind]
                data = json.loads(path.read_bytes())
                timing = failed if kind == "failed" else success
                self.assertEqual(data["duration"], timing["duration"])
                self.assertEqual(data["tracks"]["shade"], timing["tracks"]["shade"])
                self.assertEqual(data["tracks"]["opacity"], timing["tracks"]["opacity"])
                self.assertNotIn("shade", data)
                self.assertNotIn("opacity", data)
                self.assertNotIn("frame", data["tracks"])
                self.assertTrue(all(layer["type"] == "sprite"
                                    and layer["texture"] in data["textures"]
                                    for layer in data["layers"].values()))
                for relative in data["textures"].values():
                    self.assertTrue((path.parent / relative).is_file())
                clips[kind] = data
            for kind in ("ap", "fc"):
                clip = clips[kind]
                self.assertTrue({"grid", "ticks-top", "ticks-bottom", "glint-top",
                                 "glint-bottom", "sweep"} <= set(clip["layers"]))
                self.assertTrue({"solid", "hollow", "grid", "ticks", "glint", "sweep",
                                 "titleglow", "word1", "word2"} <= set(clip["textures"]))
                self.assertTrue(any(name.startswith("float-solid-") for name in clip["layers"]))
                self.assertTrue(any(name.startswith("rule-spark-") for name in clip["layers"]))
            failed_clip = clips["failed"]
            self.assertEqual(set(failed_clip["textures"]),
                             {"solid", "hollow", "titleglow", "word1"})
            for name in ("band", "rule-top-accent", "rule-top-core", "rule-bottom-accent",
                         "rule-bottom-core", "title-glow", "word-1"):
                self.assertEqual(set(failed_clip["layers"][name]["tracks"]),
                                 {"x", "y", "opacity"})
            files = set(theme_files(json.loads((authored / theme / "theme.json").read_text()),
                                    assets / theme))
            for relative in clips["ap"]["textures"].values():
                self.assertIn(f"animations/ending/{relative}", files)

    def test_default_grades_are_generated_with_tiered_particles(self):
        from PIL import Image
        import numpy as np

        symbols = "OYXSABCDEF"
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging, assets, authored = root / "staging", root / "assets", root / "authored"
            theme = Path("themes/default")
            paths = {symbol: f"animations/grade/{symbol}.json" for symbol in symbols}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(authored / theme / "theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": paths, "ending": {}}})
            colors = {
                symbol: {"max": [index / 10, .2, .3], "min": [.1, index / 10, .4]}
                for index, symbol in enumerate("YXSABCDEF", start=1)
            }
            write_json(staging / "hud/grade/common.json", {"colors": colors})
            badge = Image.new("RGBA", (512, 512), (0, 0, 0, 255))
            with patch("prepare.AUTHORED", authored), patch(
                    "generate_default.grades.badge_texture", return_value=badge) as badge_texture:
                prepare_resources(staging, assets, root / "roots.json")
            self.assertEqual([item.args[0] for item in badge_texture.call_args_list],
                             list(symbols))

            grade_dir = assets / theme / "animations/grade"
            common = json.loads((grade_dir / "_common.json").read_bytes())
            self.assertEqual(common["duration"], 1)
            self.assertEqual(common["textures"], {"particle": "textures/halo.png"})
            self.assertEqual(common["emission"], 1.25)
            self.assertEqual(common["glowOffset"], [0, 0])
            self.assertEqual(common["glowScale"], .8)
            self.assertNotIn("badge", common["textures"])
            tier_values = {
                "S": (1.25, {"min": 840.0, "max": 1000.0}, .48, .40),
                "X": (1.5, {"min": 850.0, "max": 1010.0}, .50, .41),
                "Y": (1.75, {"min": 860.0, "max": 1020.0}, .52, .42),
                "O": (2.0, {"min": 870.0, "max": 1030.0}, .54, .44),
            }
            for symbol in symbols:
                clip = json.loads((grade_dir / f"{symbol}.json").read_bytes())
                self.assertEqual(clip["_base"], "_common.json")
                self.assertEqual(clip["textures"]["badge"], f"textures/{symbol}.png")
                if symbol == "O":
                    self.assertEqual(clip["startColor"], [1.0, 1.0, 1.0, 1.0])
                    self.assertEqual(clip["startColorMinimum"], [1.0, 1.0, 1.0, 1.0])
                else:
                    source = colors[symbol]
                    self.assertEqual(clip["startColor"], [*source["max"], 1.0])
                    self.assertEqual(clip["startColorMinimum"], [*source["min"], 1.0])
                if symbol in tier_values:
                    emission, size, peak, mid = tier_values[symbol]
                    self.assertEqual(clip["emission"], emission)
                    self.assertEqual(clip["tracks"]["size"], size)
                    self.assertEqual(
                        clip["textures"]["particle"],
                        f"textures/halo-{symbol.lower()}.png")
                    if symbol != "S":
                        self.assertEqual(clip["tracks"]["color.a"]["keys"],
                                         [[0, 0], [.18, peak], [.55, mid], [1, 0]])
                else:
                    self.assertNotIn("particle", clip["textures"])

            coverage = {}
            for name in ("halo", "halo-s", "halo-x", "halo-y", "halo-o"):
                with Image.open(grade_dir / "textures" / f"{name}.png") as image:
                    self.assertEqual(image.size, (768, 768))
                    self.assertEqual(image.mode, "RGBA")
                    alpha = np.asarray(image)[:, :, 3]
                    self.assertEqual(alpha.max(), 255)
                    coverage[name] = int((alpha > 25).sum())
            ordered = [coverage[name] for name in
                       ("halo", "halo-s", "halo-x", "halo-y", "halo-o")]
            self.assertEqual(ordered, sorted(set(ordered)))
            files = set(theme_files(json.loads((authored / theme / "theme.json").read_text()),
                                    assets / theme))
            for name in [*(f"textures/{symbol}.png" for symbol in symbols),
                         *(f"textures/halo{suffix}.png"
                           for suffix in ("", "-s", "-x", "-y", "-o"))]:
                self.assertIn(f"animations/grade/{name}", files)

    def test_default_fonts_are_generated_with_licenses(self):
        from fontTools.ttLib import TTFont
        from PIL import ImageFont

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            staging, assets, authored = root / "staging", root / "assets", root / "authored"
            theme = Path("themes/default")
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(authored / theme / "theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "fonts": {"text": "fonts/Body.otf", "title": "fonts/Title.ttf"},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {}}})
            with patch("prepare.AUTHORED", authored):
                prepare_resources(staging, assets, root / "roots.json")
            fonts = assets / theme / "fonts"
            self.assertGreater((fonts / "Title.ttf").stat().st_size, 1000)
            from generate_default.font_sources import font_source
            self.assertEqual((fonts / "Body.otf").read_bytes(),
                             font_source("NotoSansSC-Medium.otf").read_bytes())
            for license in ("OFL-Orbitron.txt", "OFL-NotoSansSC.txt"):
                self.assertIn("SIL Open Font License", (fonts / license).read_text(encoding="utf-8"))
            font = TTFont(fonts / "Title.ttf")
            try:
                cmap = font.getBestCmap()
                self.assertTrue(all(code in cmap for code in range(0x20, 0x7F)))
                self.assertEqual(font["name"].getDebugName(1), "Orbitron SemiBold")
            finally:
                font.close()
            ImageFont.truetype(str(fonts / "Title.ttf"), 24)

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


    def test_default_theme_generation(self):
        from PIL import Image
        import numpy as np
        import soundfile as sf

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "staging"
            payloads = {"audio/hit.ogg": b"hit"}
            for name, data in payloads.items():
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            manifest = root / "roots.json"
            write_json(manifest, {"resources": ["res://themes/default/theme.json"]})
            authored = root / "authored"
            patcher = patch("prepare.AUTHORED", authored)
            patcher.start()
            self.addCleanup(patcher.stop)
            write_json(authored / "themes/default/theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {}},
                "icons": {"play": "icons/play.svg"}, "startup": {"logo": "title.png"},
                "audio": {"music": {"result": "after.ogg"}, "effects": {"hit": "tap.ogg"}}})
            output = root / "v1"
            prepare_resources(source, output, manifest)
            theme = output / "themes/default"
            with Image.open(theme / "title.png") as logo:
                self.assertEqual(logo.mode, "RGBA")
                self.assertGreater(logo.width, logo.height)
                alpha = np.asarray(logo)[:, :, 3]
                self.assertEqual(alpha.min(), 0)
                self.assertGreater(alpha.max(), 200)
            generated_icon = Path(__file__).parent / "generate_default/icons/play.svg"
            self.assertEqual((theme / "icons/play.svg").read_bytes(), generated_icon.read_bytes())
            track = theme / "after.ogg"
            silence, rate = sf.read(track)
            self.assertEqual(rate, 48000)
            self.assertEqual(silence.shape, (30 * 48000, 2))
            self.assertTrue(np.all(silence == 0))
            self.assertEqual((theme / "tap.ogg").read_bytes(), b"hit")
            track.write_bytes(b"manual music")
            prepare_resources(source, output, manifest)
            self.assertEqual(track.read_bytes(), b"manual music")
            self.assertFalse((output / "audio").exists() or (output / "images").exists())

if __name__ == "__main__":
    unittest.main()
