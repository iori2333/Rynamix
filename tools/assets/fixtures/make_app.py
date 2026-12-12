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
    write(archive, "catalog.json", {"version": 3, "packages": ["res://sample/package.json"]})
    write(archive, "sample/package.json", {"id": "sample", "name": "Fixture", "author": "Test",
                                           "version": "1", "songs": ids})
    chart = {"mapId": "map", "difficulty": "NORMAL", "level": 1, "barPerMin": 60,
             "timeOffset": 0, "leftRegion": 1, "rightRegion": 2,
             "notes": [note(0, 2), note(1, 3, 2, 2), note(2, 4, 3)],
             "notesLeft": [note(3, 5, 1)], "notesRight": [note(4, 6)]}
    song = tone(8, 220, 8000)
    for index, key in enumerate(ids):
        root = f"sample/songs/{key}/"
        write(archive, root + "song.json", {
            "id": key, "name": key, "author": "Test", "genre": "Test", "bpm": 240,
            "duration": 8, "defaultOrder": index, "cover": "", "preview": "song.wav",
            "audio": "song.wav", "charts": [{"file": "map.json", "id": "map",
                                             "difficulty": "NORMAL", "level": 1}]})
        write(archive, root + "map.json", {**chart, "songId": key, "song": key})
        write(archive, root + "song.wav", song)

    def translations(label):
        return {tag: f"{label} {tag}" for tag in ("en", "zh-Hans", "zh-Hant", "ja")}

    write(archive, "tutorial/tutorial.json", {
        **chart, "songId": "lesson", "song": translations("Title"), "audio": "lesson.wav",
        "hints": [{"bar": bar, "text": translations(f"Hint {bar}")} for bar in (0, 3)]})
    write(archive, "tutorial/lesson.wav", song)


def system_assets(archive):
    # The mixer detects the stream format. System cues keep their virtual IDs.
    cue = tone(3, rate=16000)
    for key in ("intro_loop", "result", "no_event", "rank_pass", "rank_fail", "dead"):
        write(archive, f"audio/{key}.ogg", cue)
    for key, hz in (("hit", 440), ("hit_chain", 880)):
        sample = tone(.05, hz)
        write(archive, f"audio/{key}.ogg", sample)
        write(archive, f"test/{key}.wav", sample)
    write(archive, "test/cue.wav", cue)
    for rate in (44100, 48000):
        write(archive, f"test/{rate}.wav", tone(1, rate=rate))
    icons = ("settings close back forward retry replay play pause sort narrow mirror "
             "character bleed accel auto background chevron-up chevron-down")
    for icon in icons.split():
        write(archive, f"images/icons/{icon}.svg",
              b'<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">'
              b'<rect width="16" height="16" fill="white"/></svg>')
    write(archive, "images/startup/dynamix.png", solid(16, 8, (50, 100, 150)))
    write(archive, "data/hud/layout.json", {
        "pianoWidth": 1500, "pianoLine": [960, 940, 1920, 41], "sideLine": [1810, 470, 39, 940],
        "beatGlow": [960, 815, 2000, 248], "bottomShade": [960, 1030, 1920, 180],
        "sideShade": [1920, 470, 220, 940], "shadeOpacity": .72, "mixerSliderSize": [87, 242],
        "digits": {"size": [94, 96], "spacing": 61}, "pianoTravel": [-10, 1090], "sideExit": 1940})
    write(archive, "data/hud/background.json", {
        "duration": 1, "loop": True, "tracks": {"pulse": 1}, "colors": [[0, 1, 1]] * 3,
        "opacity": [0, .15, .3], "midpoint": .5})
    write(archive, "data/hud/side_cue.json", {
        "duration": 1, "tracks": {
            key: {"interpolation": "step", "keys": [[0, n], [.1, 1-n], [.2, n]]}
            for key, n in (("line", 1), ("black", 0))}})


def default_theme(archive, themes, font):
    def asset(name, data):
        write(archive, "themes/default/" + name, data)
        return name

    # Reuse the synthetic effect definitions, not the production theme.
    effects = themes / "effects"
    theme = json.loads((effects / "theme.json").read_text())
    theme.update(id="default", name="Default")
    for path in sorted(effects.rglob("*")):
        if path.is_file() and path.name != "theme.json":
            asset(path.relative_to(effects).as_posix(), path.read_bytes())
    theme["notes"] = json.loads((themes / "folder/theme.json").read_text())["notes"]
    for option in ("tailPivot", "patternLength", "patternOpacity", "chordLength"):
        theme["notes"]["hold"].pop(option)
    white = (255, 255, 255)
    fill = asset("fill.png", solid(8, 36, white))
    theme["notes"]["tap"]["normal"] = dict.fromkeys(("left", "body", "right"), fill)
    theme["fonts"] = dict.fromkeys(("text", "title"), asset("fixture.ttf", font.read_bytes()))
    theme["hud"] = {"colors": {"score": "#FFFFFFFF", "combo": "#FFFFFFFF",
                                "title": "#EFF7FBFF", "subtitle": "#A3BCC9FF", "icon": "#EFF7FBFF",
                                "topGradient": "#00000090", "healthGradient": "#D2182660",
                                "pauseOverlay": "#00000091"}}
    for name, height in (("piano", 7), ("side", 5), ("progress", 8)):
        for layer, size in (("core", height), ("glow", 32)):
            strip = theme["layout"][name][layer]
            image = asset(f"{name}-{layer}.png", solid(8, size, white))
            theme["layout"][name][layer] = dict.fromkeys(strip, image)

    animations = theme["animations"]
    visible = asset("visible.json", {"duration": 1, "tracks": {"opacity": 1}})

    def fade(seconds):
        return {"duration": seconds, "tracks": {"opacity": {"keys": [[0, 1], [seconds, 0]]}}}

    side = asset("side.json", {"duration": 1, "tracks": {"opacity": {
        "interpolation": "sqrt", "keys": [[0, .2], [1, 1]]}}})
    chain = asset("chain.json", {"_base": side, "tracks": {"opacity": {"keys": [[0, 0], [1, 1]]}}})
    animations["notes"] = {
        "approach": {"piano": visible, "sideTap": side, "sideHold": side, "sideChain": chain},
        "holding": visible, "exit": asset("exit.json", fade(1)),
        "holdMiss": asset("miss.json", fade(.5))}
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
        system_assets(archive)
        library(archive)
        default_theme(archive, themes, font)
