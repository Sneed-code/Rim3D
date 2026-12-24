"""Robotics facility kit: writes the game's source files (one GLB a piece, the shared textures, pieces.json).

    python3 -I tools/robotics/export.py <textures> <Rim3D_Codex folder> [part/of [Piece ...]]

For every piece: <out>/<Piece>/<Piece>.glb with the body, each moving part (named <Piece>_<Part>, origin on its joint), the
panes (<Piece>_Glass), the bare frame of its build stage (<Piece>__Frame) and its clips. The materials are only names; their
maps go once to <out>/RF_Textures (tools/codex_prep.py copies them). "part/of" (0/3) does one share, to run shares side by side.
Facts for make_preset.py (parts, joints, triangles, collision hulls) go to <out>/RF_facts_<part>.json.
"""
import json
import math
import os
import shutil
import struct
import sys
import zlib

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rflib  # noqa: E402
import props  # noqa: E402
import shell  # noqa: E402

FPS = 30


def axis_of(part):
    return props.AXES.get(part.split("_")[-1], (0, 0, 1)) if not part.startswith("Fan") else (0, 1, 0)


def png(path, rgb):
    """An 8 x 8 picture of one colour (0..255)."""
    row = b"\0" + bytes(rgb) * 8
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(row * 8)) + chunk(b"IEND", b""))


def srgb(v):
    v = min(max(v, 0), 1)
    return round(255 * (12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055))


def textures(tex, out):
    d = os.path.join(out, "RF_Textures")
    os.makedirs(d, exist_ok=True)
    for f in sorted(os.listdir(tex)):
        if f.startswith("T_RF_") and f.endswith(".png"):
            shutil.copyfile(os.path.join(tex, f), os.path.join(d, f))
    shutil.copyfile(os.path.join(tex, "T_RF_Screens_BaseColor.png"), os.path.join(d, "T_RF_Screens_Emissive.png"))
    for name, rough in (("RF_Screens", 0.12), ("RF_Labels", 0.5)):
        png(f"{d}/T_{name}_ORM.png", (255, round(rough * 255), 0))
    for name, (c, _) in rflib.GLOW.items():
        png(f"{d}/T_{name}_BaseColor.png", [srgb(v) for v in c])
        png(f"{d}/T_{name}_Emissive.png", [srgb(v) for v in c])
        png(f"{d}/T_{name}_ORM.png", (255, 128, 0))
    for name, (c, r) in {**rflib.FLAT, "RF_Glass": ((.8, .9, .88), .05)}.items():
        png(f"{d}/T_{name}_BaseColor.png", [srgb(v) for v in c])
        png(f"{d}/T_{name}_ORM.png", (255, round(r * 255), 0))


def animate(p, obs):
    """The piece's clips as NLA tracks: "Part" keys are degrees about the part's own axis, "Part:x" keys metres along x."""
    for clip, tracks in p.anims.items():
        for part in sorted({k.split(":")[0] for k in tracks}):
            ob = obs[part]
            ob.rotation_mode = "XYZ"
            rest = ob.location.copy()
            ob.animation_data_create()
            act = bpy.data.actions.new(f"{p.name}.{clip}.{part}")
            ob.animation_data.action = act
            for key, keys in tracks.items():
                name, _, along = key.partition(":")
                if name != part:
                    continue
                for t, v in keys:
                    if along:
                        i = "xyz".index(along)
                        ob.location[i] = rest[i] + v
                        ob.keyframe_insert("location", index=i, frame=t * FPS)
                    else:
                        i = max(range(3), key=lambda a: abs(axis_of(part)[a]))
                        ob.rotation_euler[i] = math.radians(v)
                        ob.keyframe_insert("rotation_euler", index=i, frame=t * FPS)
            spin = any(abs(b[1] - a[1]) > 359 for k in tracks.values() for a, b in zip(k, k[1:]))
            for layer in act.layers:
                for strip in layer.strips:
                    for bag in strip.channelbags:
                        for fc in bag.fcurves:
                            for k in fc.keyframe_points:
                                k.interpolation = "LINEAR" if spin else "BEZIER"
                                k.handle_left_type = k.handle_right_type = "AUTO_CLAMPED"
            tr = ob.animation_data.nla_tracks.new()
            tr.name = clip
            tr.strips.new(clip, 0, act)
            ob.animation_data.action = None
            ob.location, ob.rotation_euler = rest, (0, 0, 0)


def main():
    tex, out = sys.argv[1:3]
    k, n = (int(v) for v in sys.argv[3].split("/")) if len(sys.argv) > 3 else (0, 1)
    names = sys.argv[4:] or sorted(shell.PIECES)[k::n]
    rflib.TEX = None
    if k == 0:
        textures(tex, out)
    facts = {}
    for name in names:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = FPS
        make, kind, size = shell.PIECES[name]
        p = make()
        obs = p.build()
        fr = p.build(frame_only=True).get("") if any(p.objs[""].frame) else None
        animate(p, obs)
        tris = {k2: sum(len(f.vertices) - 2 for f in o.data.polygons) for k2, o in obs.items()}
        lo = [min((o.matrix_world @ v.co)[a] for o in obs.values() for v in o.data.vertices) for a in range(3)]
        hi = [max((o.matrix_world @ v.co)[a] for o in obs.values() for v in o.data.vertices) for a in range(3)]
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=f"{d}/{name}.glb", export_format="GLB", export_yup=True, export_image_format="NONE",
                                  export_animation_mode="NLA_TRACKS", export_force_sampling=True, export_optimize_animation_size=False,
                                  export_tangents=False)
        facts[name] = {"kind": kind, "size": list(size), "tris": tris, "parts": [q for q in obs if q], "frame": fr is not None,
                       "clips": {c: max(t for ks in tr.values() for t, _ in ks) for c, tr in p.anims.items()},
                       "pivots": {q: [round(v, 4) for v in p.objs[q].pivot] for q in obs if q and q != "Glass"},
                       "box": [[round(v, 3) for v in lo], [round(v, 3) for v in hi]],
                       "materials": sorted({m.name for o in obs.values() for m in o.data.materials}),
                       "hulls": [[[round(c, 3) for c in q] for q in h] for h in p.solids]}
        print("PIECE", name, tris, flush=True)
    with open(os.path.join(out, f"RF_facts_{k}.json"), "w") as f:
        json.dump(facts, f)


if __name__ == "__main__":
    main()
