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


def manifest(key, version=1, resources=None):
    return json.dumps({"id": key, "name": key, "author": "Test",
                       "version": "1.0", "formatVersion": version,
                       "resources": resources if resources is not None else {"notes.tap": list(tap)}}).encode()


def folder(key, files):
    for name, data in {"theme.json": manifest(key), **files}.items():
        path = root / key / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)


folder("default", tap)  # Must never shadow the built-in theme.
folder("folder", tap)
folder("partial", {"art/middle.png": pixel})
folder("corrupt", {**tap, "art/east.png": b"invalid"})
folder("unlisted", {"theme.json": manifest("unlisted", resources={}),
                    **{f"notes/tap/note-tap-{part}.png": pixel for part in ("left", "body", "right")}})
folder("invalid", {"theme.json": manifest("invalid", resources={
    "field.slider": "../folder/art/west.png", "animation.sideCue": "bad.json",
    "particles.perfect": "bad.json", "fonts.text": "bad.json", "animation.flash": "bad.json"}),
    "bad.json": b'{"keys":[]}'})
folder("visual", {"theme.json": manifest("visual", resources={
    "animation.background": "motion/pulse.json", "animation.layout": "motion/light.json",
    "animation.sideCue": "motion/light.json", "grade.O": "custom/badge.png",
    "ending.ap.image": "custom/splash.png", "animation.flash": "motion/light.json"}),
    "motion/pulse.json": json.dumps({"colors": [[1, 0, 0]] * 3, "opacity": [1, .5, 0],
                                    "pulseMinimum": .5, "midpoint": .45}).encode(),
    "motion/light.json": b'{"duration":0.33,"mixerDuration":0.42,"endWidth":0.75}',
    "custom/badge.png": pixel, "custom/splash.png": pixel})
folder("wrong", {"theme.json": manifest("other")})
folder("future", {"theme.json": manifest("future", 2)})
folder("malformed", {"theme.json": b"{"})
for key in ("folder", "archive"):
    with zipfile.ZipFile(root / (key + ".zip"), "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("theme.json", manifest(key))
        if key == "archive":
            for path, data in tap.items():
                archive.writestr(path, data)
