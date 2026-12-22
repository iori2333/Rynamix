import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.assets.generate.prepare import prepare_resources
from theme import theme_files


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
        from tools.assets.generate.hud_strips import write_hud_strips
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
        from tools.assets.generate.slider import CYAN, WHITE, slider_parts

        parts = slider_parts()
        body, frame = parts["body"], parts["frame"]
        self.assertEqual(body.size, (87, 242))
        self.assertEqual(frame.size, (87, 242))
        self.assertEqual(frame.getchannel("A").getbbox(), (17, 17, 70, 225))
        self.assertEqual(body.getchannel("A").getbbox(), (20, 20, 67, 222))
        for x in range(17, 70):
            for y in (17, 224):
                self.assertEqual(frame.getpixel((x, y)), WHITE)
        for y in range(17, 225):
            for x in (17, 69):
                self.assertEqual(frame.getpixel((x, y)), WHITE)
        self.assertEqual(body.getpixel((43, 20)), CYAN)
        self.assertEqual(body.getpixel((43, 25)), WHITE)
        self.assertEqual(body.getpixel((43, 40)), CYAN)
        self.assertEqual(body.getpixel((43, 216)), WHITE)
        self.assertEqual(body.getpixel((43, 221)), CYAN)
        for y in (83, 95, 107, 119, 131, 143, 155):
            self.assertEqual(body.getpixel((43, y)), WHITE)
            self.assertEqual(body.getpixel((43, y + 3)), WHITE)
        for y in range(17):
            self.assertEqual(body.getpixel((43, y))[3], 0)
        combined = Image.alpha_composite(frame, body)
        self.assertEqual(combined.getpixel((17, 17)), WHITE)
        self.assertEqual(combined.getpixel((43, 60)), CYAN)
        self.assertEqual(combined.getpixel((43, 143)), WHITE)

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
            write_json(root / "default/theme.json", manifest)
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", root / "default"):
                prepare_resources(root / "assets", root / "roots.json", "themes/default/")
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
        from tools.assets.generate.notes import END_GAP, FRAME, note_parts

        notes = note_parts()
        hold = notes["hold"]
        white = (0xF4, 0xFD, 0xFE, 255)
        cyan = (0x24, 0xC4, 0xD8, 255)
        coral = (0xF4, 0x4B, 0x69, 255)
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

        def body_runs(image):
            runs = []
            for y in range(image.height):
                color = image.getpixel((0, y))
                if runs and runs[-1][0] == color:
                    runs[-1][1] += 1
                else:
                    runs.append([color, 1])
            return [(color, length) for color, length in runs]

        for strip, frame, fill in (
                (notes["tap"]["normal"], white, cyan),
                (notes["tap"]["chord"], cyan, white),
                (notes["chain"]["normal"], white, coral),
                (hold["head"], white, cyan),
                (hold["headChord"], cyan, white),
                (hold["tail"], white, cyan)):
            h = strip["body"].height
            self.assertEqual(body_runs(strip["body"]),
                             [(frame, FRAME), (fill, h - 2 * FRAME), (frame, FRAME)])
        for strip in (*notes["tap"].values(), notes["chain"]["normal"],
                      hold["head"], hold["headChord"], hold["tail"]):
            left, right = strip["left"], strip["right"]
            self.assertEqual(left.crop((0, 0, END_GAP, left.height)).getchannel("A").getextrema(), (0, 0))
            self.assertEqual(
                right.crop((right.width - END_GAP, 0, right.width, right.height)).getchannel("A").getextrema(),
                (0, 0),
            )
            self.assertEqual(left.getpixel((END_GAP, 0))[3], 255)
            self.assertEqual(right.getpixel((right.width - END_GAP - 1, 0))[3], 255)
        for key in ("left", "body", "right"):
            self.assertEqual(notes["tap"]["normal"][key].tobytes(), hold["head"][key].tobytes())
            self.assertEqual(notes["tap"]["chord"][key].tobytes(), hold["headChord"][key].tobytes())
        rail = hold["rails"]["left"]
        self.assertEqual(rail.crop((0, 0, END_GAP, rail.height)).getchannel("A").getextrema(), (0, 0))
        self.assertGreater(rail.width / 2, END_GAP)
        self.assertEqual([rail.getpixel((x, 0)) for x in range(END_GAP, END_GAP + FRAME)], [white] * FRAME)
        self.assertEqual([rail.getpixel((x, 0)) for x in range(END_GAP + FRAME, rail.width)],
                         [cyan] * (rail.width - END_GAP - FRAME))
        chord_rail = hold["railsChord"]["left"]
        self.assertEqual(chord_rail.width, rail.width)
        self.assertGreater(chord_rail.height, 1)
        self.assertEqual(chord_rail.crop((0, 0, END_GAP, chord_rail.height)).getchannel("A").getextrema(), (0, 0))
        self.assertEqual(chord_rail.crop((0, 0, chord_rail.width, 1)).tobytes(), rail.tobytes())
        bottom = chord_rail.height - 1
        self.assertEqual([chord_rail.getpixel((x, bottom)) for x in range(END_GAP, END_GAP + FRAME)], [cyan] * FRAME)
        self.assertEqual([chord_rail.getpixel((x, bottom)) for x in range(END_GAP + FRAME, chord_rail.width)],
                         [white] * (chord_rail.width - END_GAP - FRAME))
        chord_fill = hold["chordFill"]
        self.assertGreater(chord_fill.height, 1)
        self.assertEqual(chord_fill.getpixel((0, 0))[3], 0)
        self.assertGreater(chord_fill.getpixel((0, chord_fill.height - 1))[3], 120)
        for tile in hold["pattern"].values():
            self.assertEqual(tile.getchannel("A").getextrema(), (200, 200))

    def test_default_flashes_use_authored_geometry_and_generated_textures(self):
        from PIL import Image

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            assets, default = root / "assets", root / "default"
            theme = Path("themes/default")
            paths = {"normal": "fx/normal.json", "mixer": "fx/slider.json"}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(default / "theme.json", {"formatVersion": 1, "layout": {"slider": {}},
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
                write_json(default / f"animations/flash/{name}.json", definition)
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", default):
                prepare_resources(assets, root / "roots.json")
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
            assets, default = root / "assets", root / "default"
            theme = Path("themes/default")
            paths = {"perfect": "fx/perfect.json", "good": "fx/good.json",
                     "hold": "fx/hold.json", "mixer": "fx/mixer.json"}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(default / "theme.json", {"formatVersion": 1, "layout": {"slider": {}},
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
                write_json(default / f"animations/hit/{kind}.json", definition)
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", default):
                prepare_resources(assets, root / "roots.json")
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
            assets, default = root / "assets", root / "default"
            theme = Path("themes/default")
            paths = {
                "ap": "animations/ending/ap.json",
                "fc": "animations/ending/fc.json",
                "failed": "animations/ending/failed.json",
            }
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(default / "theme.json", {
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
            write_json(default / "animations/ending/success.json", success)
            write_json(default / "animations/ending/failed.json", failed)
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", default):
                prepare_resources(assets, root / "roots.json")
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
            files = set(theme_files(json.loads((default / "theme.json").read_text()),
                                    assets / theme))
            for relative in clips["ap"]["textures"].values():
                self.assertIn(f"animations/ending/{relative}", files)

    def test_default_grades_are_generated_with_tiered_particles(self):
        from PIL import Image
        import numpy as np
        from tools.assets.generate.grades import GRADE_COLORS

        symbols = "OYXSABCDEF"
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            assets, default = root / "assets", root / "default"
            theme = Path("themes/default")
            paths = {symbol: f"animations/grade/{symbol}.json" for symbol in symbols}
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(default / "theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": paths, "ending": {}}})
            badge = Image.new("RGBA", (512, 512), (0, 0, 0, 255))
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", default), patch(
                    "tools.assets.generate.grades.badge_texture", return_value=badge) as badge_texture:
                prepare_resources(assets, root / "roots.json")
            self.assertEqual([item.args[0] for item in badge_texture.call_args_list],
                             list(symbols))

            grade_dir = assets / theme / "animations/grade"
            common = json.loads((grade_dir / "_common.json").read_bytes())
            self.assertEqual(common["duration"], 1)
            self.assertEqual(common["textures"], {
                "particle": "textures/halo.png",
                "mote": "textures/mote.png",
            })
            self.assertAlmostEqual(common["emission"], 4 / 6.0)
            self.assertEqual(common["glowOffset"], [0, 0])
            self.assertEqual(common["glowScale"], .8)
            self.assertNotIn("badge", common["textures"])
            self.assertIn("motes", common["emitters"])
            common_motes = common["emitters"]["motes"]
            self.assertEqual(common_motes["texture"], "mote")
            emissions = []
            spins = []
            mote_emissions = []
            for symbol in reversed(symbols):  # F -> O ascending order
                clip = json.loads((grade_dir / f"{symbol}.json").read_bytes())
                self.assertEqual(clip["_base"], "_common.json")
                self.assertEqual(clip["textures"]["badge"], f"textures/{symbol}.png")
                self.assertNotIn("particle", clip["textures"])
                if symbol == "O":
                    self.assertEqual(clip["startColor"], [1.0, 1.0, 1.0, 1.0])
                    self.assertEqual(clip["startColorMinimum"], [1.0, 1.0, 1.0, 1.0])
                    self.assertIn("color.r", clip["tracks"])
                    self.assertIn("color.g", clip["tracks"])
                    self.assertIn("color.b", clip["tracks"])
                    mote_tracks = clip["emitters"]["motes"]["tracks"]
                    self.assertIn("color.r", mote_tracks)
                    self.assertIn("color.g", mote_tracks)
                    self.assertIn("color.b", mote_tracks)
                else:
                    source = GRADE_COLORS[symbol]
                    self.assertEqual(clip["startColor"], [*source["max"], 1.0])
                    self.assertEqual(clip["startColorMinimum"], [*source["min"], 1.0])
                emissions.append(clip.get("emission", common["emission"]))
                spin = clip.get("tracks", {}).get("spin", common["tracks"]["spin"])
                spins.append(spin["max"])
                motes_patch = clip.get("emitters", {}).get("motes", common_motes)
                if symbol == "F":
                    self.assertIsNone(motes_patch)
                    mote_emissions.append(0.0)
                else:
                    mote_emissions.append(motes_patch.get("emission", common_motes["emission"]))
                    if symbol in ("X", "Y", "O"):
                        self.assertGreater(motes_patch["tracks"]["speed"]["max"], 0)
            self.assertEqual(emissions, sorted(emissions))
            self.assertLess(emissions[0], emissions[-1])
            self.assertEqual(spins, sorted(spins))
            self.assertLess(spins[0], spins[-1])
            self.assertEqual(mote_emissions, sorted(mote_emissions))
            self.assertEqual(mote_emissions[0], 0.0)
            self.assertLess(mote_emissions[1], mote_emissions[-1])

            with Image.open(grade_dir / "textures/halo.png") as image:
                self.assertEqual(image.size, (768, 768))
                self.assertEqual(image.mode, "RGBA")
                self.assertEqual(np.asarray(image)[:, :, 3].max(), 255)
            with Image.open(grade_dir / "textures/mote.png") as image:
                self.assertEqual(image.size, (64, 64))
                self.assertEqual(image.mode, "RGBA")
                alpha = np.asarray(image)[:, :, 3]
                self.assertEqual(alpha.max(), 255)
                self.assertEqual(alpha[0, :].max(), 0)
            files = set(theme_files(json.loads((default / "theme.json").read_text()),
                                    assets / theme))
            for name in [*(f"textures/{symbol}.png" for symbol in symbols),
                         "textures/halo.png", "textures/mote.png"]:
                self.assertIn(f"animations/grade/{name}", files)

    def test_default_fonts_are_generated_with_licenses(self):
        from fontTools.ttLib import TTFont
        from PIL import ImageFont

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            assets, default = root / "assets", root / "default"
            theme = Path("themes/default")
            write_json(root / "roots.json", {"resources": ["res://themes/default/theme.json"]})
            write_json(default / "theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "fonts": {"text": "fonts/Body.otf", "title": "fonts/Title.ttf"},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {}}})
            with patch("tools.assets.generate.prepare.DEFAULT_THEME", default):
                prepare_resources(assets, root / "roots.json")
            fonts = assets / theme / "fonts"
            self.assertGreater((fonts / "Title.ttf").stat().st_size, 1000)
            from tools.assets.generate.font_sources import font_source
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

    def test_default_theme_generation(self):
        from PIL import Image
        import numpy as np
        import soundfile as sf

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = root / "roots.json"
            write_json(manifest, {"resources": ["res://themes/default/theme.json"]})
            default = root / "default"
            patcher = patch("tools.assets.generate.prepare.DEFAULT_THEME", default)
            patcher.start()
            self.addCleanup(patcher.stop)
            write_json(default / "theme.json", {
                "formatVersion": 1, "layout": {"slider": {}},
                "animations": {"flash": {}, "hit": {}, "grade": {}, "ending": {},
                               "startup": "animations/startup/scene.json"},
                "icons": {"play": "icons/play.svg"},
                "startup": {"logo": "title.png", "background": "#0A121CFF"},
                "audio": {"music": {"result": "after.ogg"}, "effects": {"hit": "tap.ogg"}}})
            output = root / "v1"
            prepare_resources(output, manifest)
            theme = output / "themes/default"
            with Image.open(theme / "title.png") as logo:
                self.assertEqual(logo.mode, "RGBA")
                self.assertGreater(logo.width, logo.height)
                rgba = np.asarray(logo)
                alpha = rgba[:, :, 3]
                self.assertEqual(alpha.min(), 0)
                self.assertGreater(alpha.max(), 200)
                # Shadow must extend past the lowest and rightmost ink pixels without clipping.
                ink_mask = alpha > 200
                shadow_mask = (alpha > 40) & (alpha < 200)
                ink_ys, ink_xs = np.nonzero(ink_mask)
                sh_ys, sh_xs = np.nonzero(shadow_mask)
                self.assertGreater(int(sh_ys.max()), int(ink_ys.max()) + 3)
                self.assertGreater(int(sh_xs.max()), int(ink_xs.max()) + 3)
            scene_path = theme / "animations/startup/scene.json"
            scene = json.loads(scene_path.read_bytes())
            self.assertTrue(scene["loop"])
            self.assertNotIn("bg", scene["layers"])
            self.assertTrue(any(name.startswith("particle-solid-") for name in scene["layers"]))
            self.assertTrue(any(name.startswith("particle-hollow-") for name in scene["layers"]))
            for relative in scene["textures"].values():
                self.assertTrue((scene_path.parent / relative).is_file())
            files = set(theme_files(json.loads((default / "theme.json").read_text()), theme))
            self.assertIn("animations/startup/scene.json", files)
            self.assertNotIn("#0A121CFF", files)
            for relative in scene["textures"].values():
                self.assertIn(f"animations/startup/{relative}", files)
            self.assertEqual(list(theme_files({"formatVersion": 1,
                                               "startup": {"background": "#FFFFFFFF"},
                                               "animations": {"startup": None}})), [])
            with self.assertRaises(ValueError):
                list(theme_files({"formatVersion": 1, "startup": {"background": "#FFF"}}))
            from tools.assets.generate.icons import ICONS, STROKE_WIDTH, render_icon
            self.assertEqual((theme / "icons/play.svg").read_text(encoding="utf-8"), render_icon("play"))
            for icon_name in ICONS:
                svg_text = render_icon(icon_name)
                self.assertIn(f'stroke-width="{STROKE_WIDTH}"', svg_text)
                self.assertIn('stroke-linecap="butt"', svg_text)
                self.assertIn('stroke-linejoin="miter"', svg_text)
            track = theme / "after.ogg"
            silence, rate = sf.read(track)
            self.assertEqual(rate, 48000)
            self.assertEqual(silence.shape, (30 * 48000, 2))
            self.assertTrue(np.all(silence == 0))
            hit_samples, hit_rate = sf.read(theme / "tap.ogg")
            self.assertEqual(hit_rate, 48000)
            self.assertGreater(len(hit_samples), 0)
            self.assertGreater(float(np.max(np.abs(hit_samples))), 0.1)
            track.write_bytes(b"manual music")
            prepare_resources(output, manifest)
            self.assertEqual(track.read_bytes(), b"manual music")
            self.assertFalse((output / "audio").exists() or (output / "images").exists())

    def test_prepare_music_copies_authored_tracks_and_falls_back(self):
        from tools.assets.generate.music import prepare_music

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            sources = root / "sources"
            sources.mkdir()
            (sources / "startup.ogg").write_bytes(b"authored startup ogg")
            out_startup = root / "out/audio/music/startup.ogg"
            out_missing = root / "out/audio/music/custom.ogg"
            out_startup.parent.mkdir(parents=True, exist_ok=True)
            out_startup.write_bytes(b"stale track")

            written = prepare_music({"startup": out_startup, "custom": out_missing}, sources=sources)
            self.assertEqual(written, [out_startup, out_missing])
            self.assertEqual(out_startup.read_bytes(), b"authored startup ogg")
            self.assertTrue(out_missing.is_file())
            self.assertGreater(out_missing.stat().st_size, 0)

            out_missing.write_bytes(b"manual custom")
            written_again = prepare_music({"startup": out_startup, "custom": out_missing}, sources=sources)
            self.assertEqual(written_again, [out_startup])
            self.assertEqual(out_missing.read_bytes(), b"manual custom")

    def test_prepare_tutorials_installs_charts_and_audio(self):
        from tools.assets.generate.tutorial import prepare_tutorials

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            charts_src = root / "charts"
            audio_src = root / "audio"
            charts_src.mkdir()
            audio_src.mkdir()
            write_json(charts_src / "tutorial.json", {"audio": "tutorial.ogg", "level": 0})
            write_json(charts_src / "advanced.json", {"audio": "tutorial.ogg", "level": 12})
            (audio_src / "tutorial.ogg").write_bytes(b"tutorial audio bytes")

            out = root / "v1"
            written = prepare_tutorials(out, sources=charts_src, audio_sources=audio_src)
            self.assertEqual(
                {p.relative_to(out).as_posix() for p in written},
                {"tutorial/tutorial.json", "tutorial/advanced.json", "tutorial/tutorial.ogg"},
            )
            self.assertEqual((out / "tutorial/tutorial.ogg").read_bytes(), b"tutorial audio bytes")
            self.assertEqual(json.loads((out / "tutorial/advanced.json").read_text(encoding="utf-8"))["level"], 12)

            manifest = root / "resources.json"
            write_json(manifest, {
                "formatVersion": 1,
                "resources": [],
                "optional": ["res://tutorial/tutorial.json", "res://tutorial/advanced.json"],
            })
            out2 = root / "v1_manifest"
            with patch("tools.assets.generate.tutorial.TUTORIAL_SOURCES", charts_src), \
                    patch("tools.assets.generate.tutorial.AUDIO_SOURCES", audio_src):
                prepare_resources(out2, manifest, ("themes/default/", "tutorial/"))
            self.assertEqual((out2 / "tutorial/tutorial.ogg").read_bytes(), b"tutorial audio bytes")
            self.assertTrue((out2 / "tutorial/tutorial.json").is_file())
            self.assertTrue((out2 / "tutorial/advanced.json").is_file())

if __name__ == "__main__":
    unittest.main()
