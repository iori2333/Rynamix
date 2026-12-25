"""Small themes for exercising the real VFS and SDL renderer."""
import base64
import json
from pathlib import Path
import sys
import zipfile

from fixture_media import solid, tone

root = Path(sys.argv[1])
root.mkdir(exist_ok=True, parents=True)
pixel = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="
)


def art(density):
    return {f"art/{name}.png": solid(w * density, h * density, rgb) for name, w, h, rgb in (
        ("west", 18, 36, (255, 0, 0)), ("middle", 1, 36, (0, 255, 0)),
        ("east", 30, 36, (0, 0, 255)), ("clear", 30, 36, (0, 0, 0, 0)),
        ("emblem", 60, 54, (255, 255, 255)))}


tap = art(1)
# Deliberately reverse the fields to catch positional decoding.
strip = {"right": "art/east.png", "body": "art/middle.png", "left": "art/west.png"}
rails = {"left": strip["left"], "right": strip["right"]}
notes = {"tap": {"normal": strip, "chord": {**strip, "right": "art/clear.png"}},
         "chain": {"normal": strip, "emblem": "art/emblem.png"},
         "hold": {"head": strip, "headChord": strip, "tail": strip, "rails": rails,
                  "railsChord": rails, "chordFill": strip["body"],
                  "pattern": {"normal": strip["body"], "holding": strip["right"]},
                  "tailPivot": .75, "patternLength": 120, "patternOpacity": .75,
                  "chordLength": 65}}


def manifest(key, version=1, **sections):
    return json.dumps({"id": key, "name": key, "author": "Test",
                       "version": "1.0", "formatVersion": version, **sections}).encode()


def folder(key, files):
    for name, data in {"theme.json": manifest(key, notes=notes), **files}.items():
        path = root / key / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)


folder("default", tap)  # Must never shadow the built-in theme.
sprite = {"frames": ["art/west.png", "art/east.png"], "duration": 1, "loop": True,
          "frame": {"ease": "step", "keys": [[0, 0], [0.25, 1]]}}
folder("folder", {**tap, "sprite.json": json.dumps({"actions": {"idle": sprite}}).encode()})
folder("oversized", art(10))

# Stationary, additive particles make emission counts observable as brightness.
particle_layer = {
    "type": "particles", "texture": "particle", "blend": "add",
    "emit": {"burst": 1}, "life": 1, "size": 18,
    "tint": [.06, .06, .06, 1],
}
particle = {
    "textures": {"particle": "art/emblem.png"},
    "layers": {"main": particle_layer},
}
hits = {
    "perfect": {
        "_base": "particle.json",
        "space": {"referenceWidth": 150},
        "layers": {"main": {"pos": [10, 0], "emit": {"burst": 3, "scaleWithWidth": True}}},
        "variants": {"pad": {"layers": {"main": {"pos": [0, 0], "emit": {"burst": 2}}}}},
    },
    "good": {
        "_base": "perfect.json",
        "layers": {"main": {"emit": {"burst": 0}}},
        "variants": {"pad": {"layers": {"main": {"emit": {"burst": 0}}}}},
    },
    "mixer": {"_base": "particle.json"},
    "hold": {
        "_base": "particle.json",
        "layers": {
            "main": {
                "pos": [30, 0], "offset": [20, 0], "velocity": [80, 0],
                "emit": {"burst": 0, "rate": 4, "release": .25, "scaleWithWidth": True},
            }
        },
        "variants": {
            "pad": {
                "layers": {
                    "main": {"pos": [0, 0], "offset": [0, 0],
                             "emit": {"rate": 2, "scaleWithWidth": False}}
                }
            }
        },
    },
}
flashes = {
    "normal": {
        "duration": 1,
        "space": {"referenceWidth": 300},
        "textures": {"perfect": strip["left"], "good": strip["body"], "miss": strip["right"]},
        "layers": {
            "beam": {
                "type": "sprite", "texture": "perfect", "size": [40, 20],
                "pivot": [.5, 1], "scaleWithWidth": True, "pos": [0, -40],
            }
        },
        "variants": {
            "good": {"layers": {"beam": {"texture": "good", "pos": [0, -80]}}},
            "miss": {"layers": {"beam": {"texture": "miss", "pos": [0, -120]}}},
        },
    },
    "mixer": {
        "duration": 1,
        "textures": {"mixer": "art/emblem.png"},
        "layers": {
            "beam": {"type": "sprite", "texture": "mixer", "size": [60, 40], "pivot": [.25, .5]}
        },
    },
}
grades = {
    "A": {
        "space": {"referenceSize": 120},
        "meta": {"textWhiteMix": 0},
        "textures": {"particle": "art/emblem.png", "badge": "art/clear.png"},
        "layers": {
            "glow": {
                "type": "particles", "order": 0, "texture": "particle", "blend": "add",
                "pos": [20, -60], "scale": 2,
                "emit": {"rate": 4, "prewarm": True},
                "life": 1, "size": 18, "tint": [.06, .06, .06, 1],
            },
            "badge": {
                "type": "sprite", "order": 10, "texture": "badge", "size": [120, 120],
            },
        },
    },
    "B": {
        "_base": "A.json",
        "meta": {"textWhiteMix": 1},
        "layers": {"glow": {"emit": {"prewarm": False}}},
    },
    "C": {
        "_base": "A.json",
        "layers": {"glow": {"blend": "alpha"}},
    },
    "S": {
        "_base": "A.json",
        "textures": {"spark": "art/emblem.png"},
        "layers": {
            "sparks": {
                "type": "particles", "order": 1, "texture": "spark", "blend": "add",
                "pos": [-40, -60], "scale": 1,
                "emit": {"rate": 4, "prewarm": False},
                "life": 1, "size": 18, "tint": [.06, .06, .06, 1],
            }
        },
    },
}
folder("effects", {**tap,
    "theme.json": manifest("effects", hud={"colors": {"apGlow": "#FF600080"}}, layout={
        "progress": {"core": {"body": "bar.png", "head": "tip.png"},
                     "glow": {"body": "trail.png", "head": "flare.png"}},
        "piano": {"core": {"left": "start.png", "body": "floor.png", "right": "end.png"},
                  "glow": dict.fromkeys(strip, "halo.png")},
        "side": {"core": dict.fromkeys(("bottom", "body", "top"), "wall.png"),
                 "glow": dict.fromkeys(("bottom", "body", "top"), "light.png")},
        "slider": {"body": "core.png", "frame": "rim.png"}},
        animations={"hit": {name: name + ".json" for name in hits},
                    "flash": {name: "flash-" + name + ".json" for name in flashes},
                    "grade": {name: name + ".json" for name in grades}}),
    **{"flash-" + key + ".json": json.dumps(value).encode() for key, value in flashes.items()},
    **{key + ".json": json.dumps(value).encode() for key, value in grades.items()},
    "bar.png": solid(1, 18, (255, 0, 0)),
    "tip.png": solid(60, 18, (0, 255, 0)),
    "trail.png": solid(1, 48, (0, 0, 255)),
    "flare.png": solid(150, 48, (255, 255, 0)),
    "start.png": solid(24, 24, (255, 0, 255)),
    "floor.png": solid(8, 24, (255, 0, 0, 128)),
    "end.png": solid(48, 24, (0, 255, 255)),
    "halo.png": solid(8, 60, (0, 255, 0, 128)),
    "wall.png": solid(8, 16, (0, 0, 255)),
    "light.png": solid(8, 48, (255, 255, 0)),
    "rim.png": solid(20, 20, (255, 0, 0), (0, 0, 255)),
    "core.png": solid(20, 20, (0, 255, 0)),
    "particle.json": json.dumps(particle).encode(),
    **{name + ".json": json.dumps(clip).encode() for name, clip in hits.items()}})

folder("partial", {"theme.json": manifest("partial", notes={"tap": notes["tap"]}), "art/middle.png": pixel})
folder("corrupt", {**tap, "art/east.png": b"invalid", "broken.bin": b"123",
                   "theme.json": manifest("corrupt", notes=notes,
                       layout={"slider": {"body": strip["left"], "frame": strip["body"]}}, animations={
                       "ending": {"fc": "fc.json", "failed": "failed.json"}}),
                   "fc.json": b'{"vertices":"broken.bin","textures":{"a":"art/west.png"},"meshes":{"m":{}},"layers":{"x":{"type":"mesh","texture":"a","mesh":"m"}}}',
                   "failed.json": json.dumps({"duration": .1, "textures": {"title": "art/east.png"},
                       "layers": {"label": {"type": "sprite", "texture": "title", "size": [32, 32]}}}).encode()})
folder("unlisted", {"theme.json": manifest("unlisted", background={"video": "unlisted.mp4"}),
                    **{f"notes/tap/note-tap-{part}.png": pixel for part in ("left", "body", "right")}})
folder("invalid", {**tap, "theme.json": manifest("invalid",
    hud={"colors": {"title": "#1234567z", "icon": 15, "score": "#abcdef00",
                    "fcGlow": "bad", "missGlow": "#00000000"}},
    layout={"slider": {"body": "../folder/art/west.png", "frame": "art/west.png"},
            "progress": {"core": {"body": "art/west.png", "head": "art/east.png"},
                         "glow": {"body": "art/middle.png", "head": "art/emblem.png"}},
            "piano": {"core": strip, "glow": {**strip, "body": "art/emblem.png"}}},
    fonts={"text": "bad.json"},
    startup={"logo": "bad.json", "background": "#1234567z"}, icons={"rank": "bad.json", "back": "../back.svg"},
    audio={"effects": {"hit": "bad.json", "failed": "absent.ogg"}, "music": {"result": "bad.json"}},
    notes={"tap": {"normal": {**strip, "body": "art/emblem.png"}, "chord": list(tap)},
           "hold": {"tailPivot": 2, "patternLength": 0}},
    animations={"sideCue": "bad.json", "hit": {"perfect": "bad.json"},
                "flash": {"normal": "bad.json"}, "ending": {"ap": "cycle.json"},
                "grade": {"A": "missing.json"}, "startup": "bad.json"}),
    "cycle.json": b'{"_base":"cycle.json"}', "missing.json": b'{"_base":"absent.json"}',
    "bad.json": b'{"keys":[]}'})
folder("visual", {"theme.json": manifest("visual",
    background={"video": "motion/light.json"}, grade={"O": "custom/badge.png"},
    effects={"perfect": "custom/badge.png"}, ending={"texture": {"splash": "custom/splash.png"}},
    animations={"background": "motion/pulse.json", "layout": "motion/light.json",
                "sideCue": "motion/light.json", "flash": {"normal": "motion/light.json"},
                "ending": {"fc": "motion/fc.json", "failed": "motion/failed.json"}}),
    "motion/base/splash.png": pixel,
    "motion/base/title.json": json.dumps({
        "textures": {"splash": "splash.png"}, "duration": 1, "opacity": 1,
        "layers": {
            "shade": {"type": "fill", "order": -1, "color": "#000000", "opacity": .5},
            "title": {"type": "sprite", "texture": "splash", "size": [100, 100],
                      "pos": [30, 0], "scale": [1, 1]},
        },
    }).encode(),
    "motion/base/shared.json": b'{"_base":"title.json","layers":{"shade":{"opacity":0.25}}}',
    "motion/fc.json": b'{"_base":"base/shared.json","layers":{"title":{"size":[75,50],"pos":null}}}',
    "motion/failed.json": b'{"_base":"base/shared.json","duration":0.5}',
    "motion/outside.json": b'{"_base":"../theme.json"}',
    "motion/pulse.json": json.dumps({"colors": [[1, 0, 0]] * 3, "opacity": [1, .5, 0],
                                    "duration": 1, "tracks": {"pulse": 0}, "midpoint": .45}).encode(),
    "motion/light.json": json.dumps({
        "duration": .05, "space": {"referenceWidth": 300},
        "textures": {key: "light.png" for key in ("perfect", "good", "miss")},
        "layers": {"beam": {"type": "sprite", "texture": "perfect", "size": [40, 20],
                            "pivot": [.5, 1], "scaleWithWidth": True,
                            "scale": [.75, 1], "opacity": .5}},
        "variants": {
            "good": {"layers": {"beam": {"texture": "good"}}},
            "miss": {"layers": {"beam": {"texture": "miss"}}},
        },
    }).encode(),
    "motion/light.png": pixel,
    "custom/badge.png": pixel, "custom/splash.png": pixel})
folder("wrong", {"theme.json": manifest("other")})
folder("future", {"theme.json": manifest("future", 2)})
folder("malformed", {"theme.json": b"{"})
for key in ("folder", "archive"):
    with zipfile.ZipFile(root / (key + ".zip"), "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("theme.json", manifest(key, notes=notes, animations={"flash": {"normal": "fx/flash.json"}},
            audio={"effects": {"failed": "fx/sample.wav"}, "music": {"result": "fx/sample.wav"}},
            icons={"rank": "fx/cup.svg"}, startup={"logo": "art/emblem.png", "background": "#102030FF"},
            hud={"colors": {"score": "#111213FF", "combo": "#212223FF", "title": "#313233FF",
                            "subtitle": "#414243FF", "icon": "#51525380", "topGradient": "#616263A0",
                            "healthGradient": "#717273CC", "pauseOverlay": "#81828380",
                            "difficulty": "#FFFFFFFF"}, "digits": {"centerY": 500}, "pauseFade": 99}))
        if key == "archive":
            archive.writestr("fx/sample.wav", tone(.5, rate=16000))
            archive.writestr("fx/cup.svg", b'<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">'
                             b'<rect width="16" height="16" fill="red"/></svg>')
            archive.writestr("fx/flash.json",
                             b'{"_base":"_common.json","layers":{"beam":{"scale":[0.75,1]}}}')
            archive.writestr("fx/_common.json", json.dumps({
                "duration": .2, "space": {"referenceWidth": 300},
                "textures": {key: "light.png" for key in ("perfect", "good", "miss")},
                "layers": {"beam": {"type": "sprite", "texture": "perfect", "size": [40, 20],
                                    "pivot": [.5, 1], "scaleWithWidth": True,
                                    "scale": [1, 1], "opacity": .5}},
                "variants": {
                    "good": {"layers": {"beam": {"texture": "good"}}},
                    "miss": {"layers": {"beam": {"texture": "miss"}}},
                },
            }))
            archive.writestr("fx/light.png", pixel)
            for path, data in tap.items():
                archive.writestr(path, data)
