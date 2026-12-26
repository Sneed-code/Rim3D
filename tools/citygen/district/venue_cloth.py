"""How hung cloth really lies: three sheets drawn by Blender's cloth simulation, kept as small height fields that every banner and drape shares.
    python3 venue_cloth.py --make          (writes data/city/cloth_folds.json, about a minute)
Kinds: "laced" between two rails, "loose" from one rail with a free hem, "sill" thrown over an edge. fold(kind, u, v) gives the push out of the
flat sheet at u, v (0 to 1, v up) in metres: (sideways, out, up). The slots stay VN_CRIMSON, VN_FLAG and VN_SAIL, which the shared wind rule moves."""
import json
import os
import sys

FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../data/city/cloth_folds.json")
NU, NV = 32, 64
SAG = .28  # how much of the slack is in the length
_sheets = {}


def fold(kind, u, v, flip=False):
    if not _sheets:
        _sheets.update(json.load(open(FILE)))
    g = _sheets[kind]
    a, b = min(1.0, max(0.0, 1 - u if flip else u)) * NU, min(1.0, max(0.0, v)) * NV
    i, j = min(NU - 1, int(a)), min(NV - 1, int(b))
    a, b = a - i, b - j
    w = NU + 1
    out = []
    for k in range(3):
        at = lambda x, y: g[(y * w + x) * 3 + k]
        out.append(((at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b) / 1000)
    return (-out[0] if flip else out[0], out[1], out[2])


def soil(m, first, cols, rows, kind, seed=0, flip=False):
    """Years on the dye of a grid just laid: bleached on the ridges, dirt in the hollows, damp climbing from the lower hem, runs from the top."""
    import math
    ph = seed * 1.7
    for j in range(rows):
        for i in range(cols):
            u, v = (i + .5) / cols, (j + .5) / rows
            here = fold(kind, u, v, flip)[1]
            hollow = max(-1.0, min(1.0, (here - .5 * (fold(kind, u - .07, v, flip)[1] + fold(kind, u + .07, v, flip)[1])) * 90))
            runs = max(0, math.sin(u * 31 + ph) * math.sin(u * 13 + 2 * ph)) * max(0, v - .55)
            damp = max(0, 1 - v / (.12 + .07 * math.sin(u * 9 + ph) + .04 * math.sin(u * 27)))
            k = 1.02 + .16 * v * v - .06 * hollow - .5 * runs - .42 * min(1, damp)
            c = m.c[first + j * cols + i]
            grey = .2 + .25 * min(1, damp)
            m.c[first + j * cols + i] = tuple(max(.05, k * (q * (1 - grey) + grey * w)) for q, w in zip(c, (.8, .68, .5)))


def make():
    import bpy
    from mathutils import noise
    done = {}
    for kind, W, H, slack in (("laced", 1.4, 3.2, .14), ("loose", 1.4, 3.2, .22), ("sill", 2.2, 2.6, .18)):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        w = NU + 1
        # The sheet is a little wider than the space it is laced into: that slack is what folds.
        rest = [((i / NU - .5) * W * (1 + slack), 0, j / NV * H * (1 + SAG * slack)) for j in range(NV + 1) for i in range(w)]
        me = bpy.data.meshes.new("c")
        me.from_pydata(rest, [], [(j * w + i, j * w + i + 1, j * w + w + i + 1, j * w + w + i) for j in range(NV) for i in range(NU)])
        ob = bpy.data.objects.new("c", me)
        bpy.context.scene.collection.objects.link(ob)
        pins = [i for i in range(w) if i % 4 == 0]
        held = [NV * w + i for i in pins] + (pins if kind == "laced" else [])
        ob.vertex_groups.new(name="pin").add(held, 1.0, "REPLACE")
        ob.shape_key_add(name="rest")
        key = ob.shape_key_add(name="in")
        for k in held:
            x, y, z = rest[k]
            key.data[k].co = (x / (1 + slack), .012 * (-1) ** (k % w // 4), z / (1 + SAG * slack))
        for f, val in ((1, 0), (30, 1)):
            key.value = val
            key.keyframe_insert("value", frame=f)
        for k, p in enumerate(rest):
            if k not in held:
                y = .03 * noise.noise((p[0] * 3, p[2] * 2, 7.3))
                ob.data.shape_keys.key_blocks["rest"].data[k].co = (p[0], y, p[2])
                key.data[k].co = (p[0], y, p[2])
        mod = ob.modifiers.new("cloth", "CLOTH")
        s = mod.settings
        s.quality, s.mass, s.air_damping = 8, .35, 2.0
        s.tension_stiffness = s.compression_stiffness = 25
        s.shear_stiffness, s.bending_stiffness = 8, .12
        s.vertex_group_mass, s.pin_stiffness = "pin", 1.0
        mod.collision_settings.use_collision = False
        mod.collision_settings.use_self_collision = kind != "laced"
        bpy.ops.object.effector_add(type="WIND", location=(0, 2, 1), rotation=(1.4, 0, .35))
        bpy.context.object.field.strength, bpy.context.object.field.noise = (14 if kind == "laced" else 10), 3
        sc = bpy.context.scene
        sc.frame_end = mod.point_cache.frame_end = 90
        for f in range(1, 91):
            sc.frame_set(f)
        got = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
        row = []
        for k, v in enumerate(got):
            i, j = k % w, k // w
            row += [round((v.co[0] - (i / NU - .5) * W) * 1000), round(v.co[1] * 1000), round((v.co[2] - j / NV * H) * 1000)]
        ys = row[1::3]
        print("SHEET", kind, "out", min(ys), max(ys), "side", min(row[::3]), max(row[::3]), "up", min(row[2::3]), max(row[2::3]), flush=True)
        done[kind] = row
    with open(FILE, "w") as f:
        json.dump(done, f, separators=(",", ":"))
        f.write("\n")


if __name__ == "__main__" and "--make" in sys.argv:
    make()
