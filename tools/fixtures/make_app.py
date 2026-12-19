"""Build an isolated VFS root. No game data or user directories are read."""
import json
from pathlib import Path
import struct
import sys
from zipfile import ZIP_DEFLATED, ZipFile

from fixture_media import solid, tone


def write(archive, path, data):
    if not isinstance(data, bytes):
        data = json.dumps(data).encode()
    archive.writestr(path, data)


def note(index, bar, kind=0, tail=-1):
    return {"m_id": index, "m_type": kind, "m_time": bar, "m_position": 2,
            "m_width": 1, "m_subId": tail}


def library(archive):
    # Enough entries to exercise inertial scrolling without a shipped catalog.
    ids = [f"song-{i:02}" for i in range(24)]
    write(archive, "catalog.json", {"formatVersion": 1, "packages": ["res://sample/package.json"]})
    write(archive, "sample/package.json", {"formatVersion": 1, "id": "sample", "name": "Fixture",
                                           "author": "Test", "version": "1", "songs": ids})
    chart = {"mapId": "map", "difficulty": "NORMAL", "level": 1, "barPerMin": 60,
             "timeOffset": 0, "leftRegion": 1, "rightRegion": 2,
             "notes": [note(0, 2), note(1, 3, 2, 2), note(2, 4, 3)],
             "notesLeft": [note(3, 5, 1)], "notesRight": [note(4, 6)]}
    song = tone(8, 220, 8000)
    for index, key in enumerate(ids):
        root = f"sample/songs/{key}/"
        write(archive, root + "song.json", {
            "formatVersion": 1, "id": key, "name": key, "author": "Test", "genre": "Test", "bpm": 240,
            "duration": 8, "defaultOrder": index, "cover": "", "preview": "song.wav",
            "audio": "song.wav", "charts": [{"file": "map.json", "id": "map",
                                             "difficulty": "NORMAL", "level": 1}]})
        write(archive, root + "map.json", {**chart, "songId": key, "song": key})
        write(archive, root + "song.wav", song)

    def translations(label):
        return {tag: f"{label} {tag}" for tag in ("en", "zh-Hans", "zh-Hant", "ja")}

    tutorial = {
        **chart, "songId": "lesson", "song": translations("Title"), "audio": "lesson.wav",
        "hints": [{"bar": bar, "text": translations(f"Hint {bar}")} for bar in (0, 3)]}
    write(archive, "tutorial/tutorial.json", tutorial)
    write(archive, "tutorial/advanced.json", {**tutorial, "level": 12})
    write(archive, "tutorial/lesson.wav", song)


def test_audio(archive):
    write(archive, "test/cue.wav", tone(3, rate=16000))
    for key, hz in (("hit", 440), ("hit_chain", 880)):
        write(archive, f"test/{key}.wav", tone(.05, hz))
    for rate in (44100, 48000):
        write(archive, f"test/{rate}.wav", tone(1, rate=rate))


def default_theme(archive, themes, font):
    def asset(name, data):
        write(archive, "themes/default/" + name, data)
        return name

    # Reuse the synthetic effect definitions, not the production theme.
    effects = themes / "effects"
    theme = json.loads((effects / "theme.json").read_text())
    theme.update(id="default", name="Default")
    music = asset("sound/loop.wav", tone(3, rate=16000))
    theme["audio"] = {
        "music": dict.fromkeys(("startup", "empty", "result", "rankPass", "rankFail"), music),
        "effects": {"hit": asset("sample.wav", tone(.05)), "chain": asset("slide.wav", tone(.05, 880)),
                    "failed": asset("over.wav", tone(3, rate=16000))},
    }
    names = ("settings close back forward retry replay play pause sort narrow mirror "
             "character bleed accel auto background chevronUp chevronDown rank songs")
    icon = asset("glyph.svg", b'<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">'
                 b'<rect width="16" height="16" fill="white"/></svg>')
    theme["icons"] = dict.fromkeys(names.split(), icon)
    theme["startup"] = {"logo": asset("brand.png", solid(16, 8, (50, 100, 150)))}
    for path in sorted(effects.rglob("*")):
        if path.is_file() and path.name != "theme.json":
            asset(path.relative_to(effects).as_posix(), path.read_bytes())
    theme["notes"] = json.loads((themes / "folder/theme.json").read_text())["notes"]
    for option in ("tailPivot", "patternLength", "patternOpacity", "chordLength"):
        theme["notes"]["hold"].pop(option)
    white = (255, 255, 255)
    fill = asset("fill.png", solid(8, 36, white))
    theme["notes"]["hold"]["pattern"]["normal"] = fill
    theme["notes"]["tap"]["normal"] = dict.fromkeys(("left", "body", "right"), fill)
    theme["fonts"] = dict.fromkeys(("text", "title"), asset("fixture.ttf", font.read_bytes()))
    theme["hud"] = {"colors": {"score": "#FFFFFFFF", "combo": "#FFFFFFFF",
                                "title": "#EFF7FBFF", "subtitle": "#A3BCC9FF", "icon": "#EFF7FBFF",
                                "topGradient": "#00000090", "healthGradient": "#D2182660",
                                "apGlow": "#00FFFFFF", "fcGlow": "#00FF00FF", "missGlow": "#000000FF",
                                "pauseOverlay": "#00000091"}}
    for name, height in (("piano", 7), ("side", 5), ("progress", 8)):
        parts = theme["layout"][name]["core"]
        image = asset(f"{name}-core.png", solid(8, height, white))
        theme["layout"][name] = {"core": dict.fromkeys(parts, image)}

    animations = theme["animations"]
    grade = json.loads((effects / "A.json").read_text())
    grade["textures"] = {"particle": asset("textures/light.png", solid(4, 4, white))}
    asset("grade.json", grade)
    animations["grade"] = {}
    for symbol in "OYXSABCDEF":
        badge = asset(f"textures/{symbol}.png", solid(12, 12, (ord(symbol), 80, 100)))
        animations["grade"][symbol] = asset(f"grade-{symbol}.json", {
            "_base": "grade.json", "textures": {"badge": badge}})

    asset("mesh.bin", struct.pack("<12f", 0, 0, 64, 0, 0, 64, 0, 0, 192, 0, 0, 128))
    animations["ending"] = {}
    for key, texture in (("ap", "art/west.png"), ("fc", "art/east.png"), ("failed", fill)):
        scene = {"duration": 2, "textures": {"marker": texture}, "tracks": {"opacity": 1, "shade": 0}}
        layer = {"texture": "marker", "tracks": {"x": 800, "y": 480}}
        if key == "failed":
            layer.update(type="sprite", size=[90, 90])
            layer["tracks"]["x"] = {"keys": [[0, 500], [2, 1000]]}
        else:
            scene["tracks"]["frame"] = {"keys": [[0, 0], [2, 1]]}
            scene.update(vertices="mesh.bin", meshes={"triangle": {
                "uv": [[0, 0], [1, 0], [0, 1]], "indices": [0, 1, 2], "offset": 0, "frames": 2}})
            layer.update(type="mesh", geometry="triangle")
        scene["layers"] = {"marker": layer}
        animations["ending"][key] = asset(f"ending-{key}.json", scene)
    asset("theme.json", theme)


if __name__ == "__main__":
    output, themes, font = map(Path, sys.argv[1:])
    output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output, "w", ZIP_DEFLATED) as archive:
        test_audio(archive)
        for index in range(7):
            write(archive, f"test/decoration-{index}.json", {})
        library(archive)
        default_theme(archive, themes, font)
