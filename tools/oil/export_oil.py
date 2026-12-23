"""Oil works: writes the game's source files (docs/design/oil.md "Models").

    python3 -I tools/oil/export_oil.py <textures> <Rim3D_Codex folder> [part/of [Piece ...]]

As tools/robotics/export.py: <out>/<Piece>/<Piece>.glb (moving parts named <Piece>_<Part>, their origin on the joint; panes
<Piece>_Glass), materials only names, their maps once in <out>/OI_Textures, facts for tools/oil/wire.py in <out>/OI_facts_<part>.json.
"""
import json
import math
import os
import shutil
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402
import pipes  # noqa: E402,F401
import machines  # noqa: E402,F401
import refinery  # noqa: E402,F401
import look  # noqa: E402
import export as robotics  # noqa: E402  (tools/robotics, put on the path by kit)

rflib = kit.rflib


def textures(tex, out, used):
    d = os.path.join(out, "OI_Textures")
    os.makedirs(d, exist_ok=True)
    for f in sorted(os.listdir(tex)):
        if f.startswith("T_") and f.endswith(".png") and f[2:].rsplit("_", 1)[0] in used:
            shutil.copyfile(os.path.join(tex, f), os.path.join(d, f))
    for name, (c, _) in rflib.GLOW.items():
        if name in used:
            for m in ("BaseColor", "Emissive"):
                robotics.png(f"{d}/T_{name}_{m}.png", [robotics.srgb(v) for v in c])
            robotics.png(f"{d}/T_{name}_ORM.png", (255, 128, 0))
    for name, (c, r) in {**rflib.FLAT, "RF_Glass": ((.8, .9, .88), .05)}.items():
        if name in used:
            robotics.png(f"{d}/T_{name}_BaseColor.png", [robotics.srgb(v) for v in c])
            robotics.png(f"{d}/T_{name}_ORM.png", (255, round(r * 255), 0))
    have = {f[2:].rsplit("_", 1)[0] for f in os.listdir(d)}
    print("MISSING MAPS", sorted(used - have), flush=True)


def pump(obs, p, seconds=10, fps=30, keys=60):
    """The jack's one clip, a whole stroke: the four bars worked out at every key, so the head, rod and cables stay together."""
    bpy.context.scene.render.fps = fps
    bpy.context.view_layer.update()  # the parts were only just placed
    for part in ("Beam", "Crank", "Pitman", "Rod", "Cable"):
        ob = obs[part]
        rest = ob.matrix_world.copy()
        ob.rotation_mode = "QUATERNION"
        ob.animation_data_create()
        act = ob.animation_data.action = bpy.data.actions.new(f"PumpJack.Pump.{part}")
        last = None
        for i in range(keys + 1):
            loc, rot, scl = (rest @ look.jack_pose(2 * math.pi * i / keys)[0][part]).decompose()
            if last is not None and last.dot(rot) < 0:
                rot.negate()
            last = rot.copy()
            ob.location, ob.rotation_quaternion, ob.scale = loc, rot, scl
            for channel in ("location", "rotation_quaternion", "scale"):
                ob.keyframe_insert(channel, frame=i * seconds * fps / keys)
        for layer in act.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    for fc in bag.fcurves:
                        for k in fc.keyframe_points:
                            k.interpolation = "LINEAR"
        track = ob.animation_data.nla_tracks.new()
        track.name = "Pump"
        track.strips.new("Pump", 0, act)
        ob.animation_data.action = None
        ob.location, ob.rotation_quaternion, ob.scale = (look.rest_pose(rest, part)).decompose()


def main():
    tex, out = sys.argv[1:3]
    k, n = (int(v) for v in sys.argv[3].split("/")) if len(sys.argv) > 3 else (0, 1)
    names = sys.argv[4:] or sorted(kit.PIECES)[k::n]
    rflib.TEX = None
    facts = {}
    for name in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        p = kit.PIECES[name][0]()
        obs = p.build()
        if name == "PumpJack":
            pump(obs, p)
        tris = {q: sum(len(f.vertices) - 2 for f in o.data.polygons) for q, o in obs.items()}
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{d}/{name}.glb", export_format="GLB", export_yup=True, export_image_format="NONE",
                                  export_animation_mode="NLA_TRACKS", export_force_sampling=True, export_optimize_animation_size=False,
                                  export_tangents=False)
        facts[name] = {"size": list(kit.PIECES[name][1]), "tris": tris, "parts": [q for q in obs if q],
                       "pivots": {q: [round(v, 4) for v in p.objs[q].pivot] for q in obs if q and q != "Glass"},
                       "materials": sorted({m.name for o in obs.values() for m in o.data.materials}),
                       "hulls": [[[round(c, 3) for c in q] for q in h] for h in p.solids]}
        print("PIECE", name, tris, len(p.solids), facts[name]["pivots"], flush=True)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, f"OI_facts_{k}.json"), "w") as f:
        json.dump(facts, f)
    textures(tex, out, {m for q in facts.values() for m in q["materials"]})


if __name__ == "__main__":
    main()
