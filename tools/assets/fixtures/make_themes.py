"""Small gameplay themes for exercising the real VFS and SDL renderer."""
import base64
import json
from pathlib import Path
import sys
import zipfile

root = Path(sys.argv[1])
root.mkdir(exist_ok=True, parents=True)
pixel = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="
)
tap = {f"art/{name}.png": pixel for name in ("west", "middle", "east")}


# Deliberately reverse the fields to catch positional decoding.
notes = {"tap": {"normal": {"right": "art/east.png", "body": "art/middle.png", "left": "art/west.png"}}}


def manifest(key, version=1, **sections):
    return json.dumps({"id": key, "name": key, "author": "Test",
                       "version": "1.0", "formatVersion": version, **sections}).encode()


def folder(key, files):
    for name, data in {"theme.json": manifest(key, notes=notes), **files}.items():
        path = root / key / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)


folder("default", tap)  # Must never shadow the built-in theme.
sprite = {"images": ["art/west.png", "art/east.png"], "duration": 1, "loop": True,
          "tracks": {"frame": {"interpolation": "step", "keys": [[0, 0], [0.25, 1]]}}}
folder("folder", {**tap, "sprite.json": json.dumps({"actions": {"idle": sprite}}).encode()})
folder("partial", {"art/middle.png": pixel})
folder("corrupt", {**tap, "art/east.png": b"invalid", "broken.bin": b"123",
                   "theme.json": manifest("corrupt", notes=notes, animations={
                       "ending": {"fc": "fc.json", "failed": "failed.json"}}),
                   "fc.json": b'{"vertices":"broken.bin","textures":{"a":"art/west.png"},"meshes":{"m":{}}}',
                   "failed.json": json.dumps({"duration": .1, "textures": {"title": "art/east.png"},
                       "tracks": {"shade": 0, "opacity": 1}, "layers": {"label": {
                           "type": "sprite", "texture": "title", "size": [32, 32], "tracks": {}}}}).encode()})
folder("unlisted", {"theme.json": manifest("unlisted", background={"video": "unlisted.mp4"}),
                    **{f"notes/tap/note-tap-{part}.png": pixel for part in ("left", "body", "right")}})
folder("invalid", {"theme.json": manifest("invalid",
    layout={"slider": "../folder/art/west.png"}, fonts={"text": "bad.json"},
    notes={"tap": {"normal": list(tap)}},
    animations={"sideCue": "bad.json", "hit": {"perfect": "bad.json"},
                "flash": {"normal": "bad.json"}, "ending": {"ap": "cycle.json"},
                "grade": {"A": "missing.json"}}),
    "cycle.json": b'{"_base":"cycle.json"}', "missing.json": b'{"_base":"absent.json"}',
    "bad.json": b'{"keys":[]}'})
folder("visual", {"theme.json": manifest("visual",
    background={"video": "motion/light.json"}, grade={"O": "custom/badge.png"},
    effects={"perfect": "custom/badge.png"}, ending={"texture": {"splash": "custom/splash.png"}},
    animations={"background": "motion/pulse.json", "layout": "motion/light.json",
                "sideCue": "motion/light.json", "flash": {"normal": "motion/light.json"},
                "ending": {"fc": "motion/fc.json", "failed": "motion/failed.json"}}),
    "motion/base/splash.png": pixel,
    "motion/base/title.json": json.dumps({"textures": {"splash": "splash.png"}, "duration": 1, "tracks": {"opacity": 1, "shade": .5},
        "layers": {"title": {"type": "sprite", "texture": "splash", "size": [100, 100],
                             "tracks": {"x": 30, "scaleY": 1}}}}).encode(),
    "motion/base/shared.json": b'{"_base":"title.json","tracks":{"shade":0.25}}',
    "motion/fc.json": b'{"_base":"base/shared.json","layers":{"title":{"size":[75,50],"tracks":{"x":null}}}}',
    "motion/failed.json": b'{"_base":"base/shared.json","duration":0.5}',
    "motion/outside.json": b'{"_base":"../theme.json"}',
    "motion/pulse.json": json.dumps({"colors": [[1, 0, 0]] * 3, "opacity": [1, .5, 0],
                                    "duration": 1, "tracks": {"pulse": 0}, "midpoint": .45}).encode(),
    "motion/light.json": json.dumps({"duration": .05, "tracks": {"opacity": .5, "scaleX": .75},
                                    "textures": {key: "light.png" for key in ("perfect", "good", "miss")}}).encode(),
    "motion/light.png": pixel,
    "custom/badge.png": pixel, "custom/splash.png": pixel})
folder("wrong", {"theme.json": manifest("other")})
folder("future", {"theme.json": manifest("future", 2)})
folder("malformed", {"theme.json": b"{"})
for key in ("folder", "archive"):
    with zipfile.ZipFile(root / (key + ".zip"), "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("theme.json", manifest(key, notes=notes, animations={"flash": {"normal": "fx/flash.json"}}))
        if key == "archive":
            archive.writestr("fx/flash.json", b'{"_base":"_common.json","tracks":{"scaleX":0.75}}')
            archive.writestr("fx/_common.json", json.dumps({"duration": .2, "tracks": {"scaleX": 1, "opacity": .5},
                "textures": {key: "light.png" for key in ("perfect", "good", "miss")}}))
            archive.writestr("fx/light.png", pixel)
            for path, data in tap.items():
                archive.writestr(path, data)
