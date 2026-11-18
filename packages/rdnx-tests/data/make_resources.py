"""Generate small directory/archive fixtures for the native VFS test."""
from pathlib import Path
import sys
import zipfile
import json
import struct
import zlib

root = Path(sys.argv[1])
loose = root / "loose"
loose.mkdir(parents=True, exist_ok=True)
payloads = {"unicode/素材.bin": bytes(range(256)), "empty.bin": b"", "shared.txt": b"loose"}
def chunk(name, data):
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))

payloads["bga/white.png"] = (b"\x89PNG\r\n\x1a\n" +
    chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0)) +
    chunk(b"IDAT", zlib.compress(b"\x00\xff\xff\xff\xff")) + chunk(b"IEND", b""))
payloads["bga/animation.json"] = json.dumps({"version": 1, "clock": "bars", "nodes": [
    {"name": "parent", "parent": -1, "position": [0, 0, 0], "scale": [1, 1, 1],
     "quaternion": [0, 0, 0, 1], "visible": True,
     "tracks": {"x": [[0, 0], [1, 300]], "visible": [[0, 1, "step"], [2, 0]]}},
    {"name": "up2", "parent": 0, "position": [0, -1111, 0], "scale": [1, 1, 1],
     "quaternion": [0, 0, 0, 1], "visible": True, "tracks": {"y": [[0, 0], [50.5, 0]]}}
], "layers": [
    {"image": "white.png", "size": [120, 120], "pivot": [.5, .5],
     "position": [0, 0, 0], "scale": [1, 1], "rotation": 0,
     "color": [1, 0, 0, 1], "visible": True, "order": 0,
     "node": 1, "tracks": {}}
]}, indent=2).encode()
music = json.loads(payloads["bga/animation.json"])
music["nodes"][0]["clock"] = "audioBars"
music["nodes"][0]["loop"] = 1.5
payloads["bga/music.json"] = json.dumps(music, indent=2).encode()
independent = json.loads(payloads["bga/animation.json"])
independent["nodes"] = [{"name": "mixed clocks", "parent": -1,
    "position": [0, -300, 0], "scale": [1, 1, 1],
    "quaternion": [0, 0, 0, 1], "visible": True, "tracks": {
        "x": {"keys": [[0, 0], [1, 300]], "clock": "seconds", "speed": .5, "loop": 1},
        "y": {"keys": [[0, 0], [1, 150]], "clock": "bars", "loop": 1, "start": 2}}}]
independent["layers"][0]["node"] = 0
independent["layers"][0]["tracks"] = {
    "alpha": {"keys": [[0, .25], [1, 1], [2, .25]], "clock": "audioBars", "loop": 2}}
payloads["bga/independent.json"] = json.dumps(independent).encode()
stars = json.loads(payloads["bga/animation.json"])
stars["nodes"] = []
stars["layers"][0].pop("node")
stars["layers"][0]["blend"] = "add"
stars["layers"][0]["color"] = [.8, .7, 1, .6]
stars["layers"][0]["stars"] = {
    "rate": 20, "lifetime": 9, "speed": 120, "radius": .01,
    "coneAngle": 90, "length": 5, "prewarm": 1,
    "size": [30, 70], "spin": [-100, 100], "seed": 16383,
    "sizeMin": [[0, 0, .02, .02], [1, .4, .99, .99]],
    "sizeMax": [[0, .02, .3, .3], [1, 1, 1.86, 1.86]]}
payloads["bga/stars.json"] = json.dumps(stars).encode()
def particle_curve(value=0):
    return {"minMaxState": 0, "scalar": value, "minScalar": value,
            "minCurve": {"m_Curve": []}, "maxCurve": {"m_Curve": []}}

def particle_color():
    return {"minMaxState": 0, "minColor": {"r": 1, "g": 0, "b": 0, "a": 1},
            "maxColor": {"r": 1, "g": 0, "b": 0, "a": 1},
            "minGradient": {"m_NumColorKeys": 0, "m_NumAlphaKeys": 0},
            "maxGradient": {"m_NumColorKeys": 0, "m_NumAlphaKeys": 0}}

module = {"enabled": False, "curve": particle_curve(), "gradient": particle_color(),
          "inWorldSpace": False, "separateAxis": False, "dampen": 0,
          "magnitude": particle_curve(1), **{axis: particle_curve() for axis in "xyz"}}
profile = {name: {**module} for name in ("VelocityModule", "ForceModule", "ClampVelocityModule",
           "ColorModule", "SizeModule", "RotationModule", "RotationBySpeedModule")}
profile["InitialModule"] = {"startLifetime": particle_curve(2), "startSpeed": particle_curve(),
    "startSize": particle_curve(30), "startRotation": particle_curve(),
    "gravityModifier": particle_curve(), "startColor": particle_color(), "maxNumParticles": 2}
profile["ShapeModule"] = {"enabled": True, "type": 5, "m_Scale": dict.fromkeys("xyz", 0),
    "m_Position": dict.fromkeys("xyz", 0), "m_Rotation": dict.fromkeys("xyz", 0),
    "angle": 0, "radius": {"value": 0}, "length": 0, "radiusThickness": 1}
profile["VelocityModule"] = {**module, "enabled": True, "x": particle_curve(60)}
profile.update(moveWithTransform=0, scalingMode=2, simulationSpeed=1, lengthInSec=5,
               maxLife=2, barRate=1, seed=123, tracks={}, births=[[0, 5], [1, 5], [4, 5]])
particle_scene = json.loads(payloads["bga/animation.json"])
particle_scene["clock"] = "seconds"
particle_scene["nodes"] = [{"name": "moving emitter", "parent": -1,
    "position": [0, 0, 0], "scale": [1, 1, 1], "quaternion": [0, 0, 0, 1], "visible": True,
    "tracks": {"x": [[0, 0], [10, 1000]]}}]
particle_scene["layers"][0].update(node=0, tracks={}, particles=profile)
payloads["bga/particles-world.json"] = json.dumps(particle_scene).encode()
profile["moveWithTransform"] = 1
payloads["bga/particles-local.json"] = json.dumps(particle_scene).encode()
particle_scene["nodes"][0]["scale"] = [3, 3, 3]
payloads["bga/particles-shape-scale.json"] = json.dumps(particle_scene).encode()
particle_scene["nodes"][0]["scale"] = [1, 1, 1]
profile["moveWithTransform"] = 0
profile["InitialModule"]["startColor"]["minColor"]["a"] = .5
profile["InitialModule"]["startColor"]["maxColor"]["a"] = .5
particle_scene["layers"][0]["blend"] = "multiply"
payloads["bga/particles-multiply.json"] = json.dumps(particle_scene).encode()
particle_scene["layers"][0]["blend"] = "alpha"
profile["InitialModule"]["startColor"]["maxColor"]["a"] = 1
profile["ShapeModule"].update(type=4, radius={"value":5}, length=1000, angle=45,
                              m_Scale=dict.fromkeys("xyz",1))
profile["VelocityModule"]["enabled"] = False
payloads["bga/particles-cone.json"] = json.dumps(particle_scene).encode()
reaction_scene = json.loads(payloads["bga/animation.json"])
reaction_scene["nodes"] = [{"name": "reactive", "parent": -1, "position": [0,0,0],
    "scale": [1,1,1], "quaternion": [0,0,0,1], "visible": True, "tracks": {}}]
reaction_scene["layers"][0].update(node=0, tracks={})
reaction_scene["reactions"] = [
    {"duration": 10, "channels": [{"node": 0, "property": "x", "keys": [[0,0],[10,300]]}]},
    {"duration": 1, "exit": .75, "transition": .25, "channels": [
        {"node": 0, "property": "visible", "keys": [[0,0],[1,0]]}]},
    {"duration": 1, "exit": .75, "transition": .25, "channels": [
        {"node": 0, "property": "y", "keys": [[0,0],[1,-300]]}]}]
payloads["bga/reactions.json"] = json.dumps(reaction_scene).encode()
payloads["bga/mesh.json"] = json.dumps({
    "version": 1, "clock": "seconds", "layers": [], "white": "white.png",
    "frequency": 0, "fadeIn": 0,
    "camera": {"start": [0, 0, 0], "end": [2, 0, 0], "quaternion": [0, 0, 0, 1],
               "cycle": 4, "fov": 90, "near": .1, "far": 10},
    "meshes": [{"image": "white.png", "surface": "flat",
                "vertices": [[-1, -1, 2], [1, -1, 2], [0, 1, 2]],
                "normals": [[0, 0, -1]] * 3, "uv": [[0, 0]] * 3,
                "triangles": [0, 1, 2], "color": [0, 1, 0], "fogColor": [0, 0, 0],
                "rim": [0, 0, 0], "fog": [0, 10], "glowBoost": 1}]
}, indent=2).encode()

# Deliberately draw the far solid after the near solid and put a glow behind
# both: the GPU backend must resolve visibility with depth, not submission order.
mesh_depth = json.loads(payloads["bga/mesh.json"])
mesh_depth["camera"]["end"] = [0, 0, .5]
prototype = mesh_depth["meshes"][0]

def mesh_at(depth, color, surface="flat"):
    mesh = {**prototype, "vertices": [[-depth, -depth, depth],
                                     [depth, -depth, depth], [0, depth, depth]],
            "color": color, "surface": surface, "fog": [100, 200]}
    return mesh

mesh_depth["meshes"] = [mesh_at(2, [0, 1, 0]), mesh_at(4, [1, 0, 0]),
                        mesh_at(.05, [1, 0, 0]), mesh_at(20, [1, 0, 0]),
                        mesh_at(3, [1, 0, 0], "glow"),
                        mesh_at(1.5, [0, 0, 1], "glow")]
payloads["bga/mesh-depth.json"] = json.dumps(mesh_depth).encode()

mesh_clip = json.loads(json.dumps(mesh_depth))
clipped = mesh_at(2, [0, 1, 0])
clipped["vertices"][2][2] = .05
back = mesh_at(1, [0, 0, 1])
back["normals"] = [[0, 0, 1]] * 3
mesh_clip["meshes"] = [clipped, back]
payloads["bga/mesh-clip.json"] = json.dumps(mesh_clip).encode()

payloads["bga/checker.png"] = (b"\x89PNG\r\n\x1a\n" +
    chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 1, 8, 6, 0, 0, 0)) +
    chunk(b"IDAT", zlib.compress(b"\x00\x40\x60\x80\xff\x80\x40\x20\xff")) +
    chunk(b"IEND", b""))
mesh_screen = json.loads(payloads["bga/mesh.json"])
mesh_screen["camera"]["end"] = mesh_screen["camera"]["start"]
wall = {**prototype, "image": "checker.png", "color": [1, 1, 1],
        "vertices": [[-4, -4, 4], [4, -4, 4], [4, 4, 4], [-4, 4, 4]],
        "normals": [[0, 0, -1]] * 4,
        "uv": [[0, 1], [1, 1], [1, 0], [0, 0]], "triangles": [0, 1, 2, 0, 2, 3]}
ring = {**wall, "image": "white.png", "color": [0, .5, .5],
        "vertices": [[x * .75, y * .75, 3] for x, y, _ in wall["vertices"]],
        "distanceScale": {"origin": [0, 0, 3], "range": 100, "offset": 10,
                          "probability": 1, "seed": 17, "curve": [[0, 1, 0, 0], [1, 1, 0, 0]]}}
# Static Screen materials still retain their authored blending.
ring["blend"] = "screen"
distance_scale = ring.pop("distanceScale")
mesh_screen["meshes"] = [ring, wall]
payloads["bga/mesh-screen.json"] = json.dumps(mesh_screen).encode()

# Older version-1 scenes omitted the Screen blend metadata.
ring["distanceScale"] = distance_scale
ring.pop("blend")
payloads["bga/mesh-screen-legacy.json"] = json.dumps(mesh_screen).encode()
for name, data in payloads.items():
    path = loose / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
with zipfile.ZipFile(root / "resources.rpak", "w", compression=zipfile.ZIP_DEFLATED) as archive:
    for name, data in payloads.items():
        archive.writestr(name, b"packed" if name == "shared.txt" else data)
