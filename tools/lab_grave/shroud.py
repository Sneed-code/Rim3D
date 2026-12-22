"""The wrapped dead: MakeHuman's own base body (CC0, the one the game's people are made from) laid out, wrapped in a sheet by a
cloth simulation, tied with rope. Never a new person: all that shows is the cloth.

  blender -b --factory-startup -P shroud.py -- <base.obj> <default_weights.mhw> <out folder>

Writes Shroud_<A-D>.npz (cloth vertices and faces, rope lines), which graves.py turns into models. Frame: x along the body, head
at +x, y left, z up, lying on z 0."""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

OBJ, WGT, OUT = sys.argv[sys.argv.index("--") + 1:][:3]
os.makedirs(OUT, exist_ok=True)
V, F, keep = [], [], False
for ln in open(OBJ):
    if ln.startswith("v "):
        V.append([float(a) for a in ln.split()[1:4]])
    elif ln.startswith("g "):
        keep = ln.split()[1] == "body"
    elif ln.startswith("f ") and keep:
        F.append([int(a.split("/")[0]) - 1 for a in ln.split()[1:]])
V = np.array(V) * 0.1  # decimetres; y up, facing +z
W = json.load(open(WGT))["weights"]
used = np.unique(np.concatenate([np.array(f) for f in F]))


def weight(test):
    w = np.zeros(len(V))
    for b, vs in W.items():
        if test(b):
            for i, x in vs:
                if i < len(w):
                    w[i] += x
    return np.clip(w, 0, 1)


def turn(P, w, at, axis, deg):
    R = np.array(Matrix.Rotation(math.radians(deg), 3, axis))
    return P + w[:, None] * ((P - at) @ R.T + at - P)


ARM = ("upperarm", "lowerarm", "wrist", "finger", "metacarpal")
VARIANTS = {"A": dict(h=1.0, w=1.0, el=62, head=8, slack=1.10, seed=1), "B": dict(h=.94, w=.90, el=40, head=-14, slack=1.13, seed=2),
            "C": dict(h=1.03, w=1.10, el=74, head=3, slack=1.08, seed=3), "D": dict(h=.90, w=.97, el=20, head=18, slack=1.15, seed=4)}
ONLY = sys.argv[sys.argv.index("--") + 4:]
for name, q in VARIANTS.items():
    if ONLY and name not in ONLY:
        continue
    P = V.copy()
    for s, side in ((1, "L"), (-1, "R")):
        arm = weight(lambda b: b.endswith("." + side) and b.startswith(ARM))
        fore = weight(lambda b: b.endswith("." + side) and b.startswith(ARM[1:]))
        leg = weight(lambda b: b.endswith("." + side) and b.startswith(("upperleg", "lowerleg", "foot", "toe")))
        full = np.flatnonzero(arm > .98)
        sx = np.abs(P[full, 0]).min()
        near = full[np.abs(P[full, 0]) < sx + .03]
        sh = P[near].mean(0)
        tip = P[np.flatnonzero(fore > .98)]
        d = tip.mean(0) - sh
        down = math.degrees(math.atan2(d[1], abs(d[0])))  # how far below level the arm hangs now
        P = turn(P, arm, sh, "Z", -s * (80 + down))
        fi = np.flatnonzero(fore > .98)
        elb = P[fi[P[fi, 1] > P[fi, 1].max() - .03]].mean(0)
        P = turn(P, fore, elb, "X", 44 - q["el"] * .12)  # the base body holds its hands out in front: lay them down along the thighs
        P = turn(P, fore, elb, "Z", -s * q["el"] * .22)
        hip = P[np.flatnonzero(leg > .98)]
        P = turn(P, leg, np.array([hip[:, 0].mean(), hip[:, 1].max(), 0]), "Z", -s * 5.5)
    hw = weight(lambda b: b.startswith(("head", "neck")))
    top = P[used, 1].max()
    P = turn(P, hw, np.array([0, top - .24, 0]), "Y", q["head"])
    if os.environ.get("LG_BODY"):
        np.save(os.environ["LG_BODY"], P[used])
    B = np.stack([P[:, 1] * q["h"], P[:, 0] * q["w"], P[:, 2] * q["w"]], 1)  # lying on its back
    B -= [(B[used, 0].min() + B[used, 0].max()) / 2, 0, B[used, 2].min()]
    b = B[used]
    print("BODY", name, b.min(0).round(2), b.max(0).round(2), flush=True)

    # the sheet: hulls of the body slice by slice, with slack
    x0, x1 = b[:, 0].min() - .07, b[:, 0].max() + .06
    NX, NA = 130, 72
    rings = []
    ang = np.linspace(0, 2 * np.pi, NA, endpoint=False)
    dirs = np.stack([np.cos(ang), np.sin(ang)], 1)
    for x in np.linspace(x0, x1, NX):
        m = np.abs(b[:, 0] - np.clip(x, b[:, 0].min() + .03, b[:, 0].max() - .03)) < .05
        rings.append((b[m][:, 1:] @ dirs.T).max(0))  # support, the hull's reach each way
    S = np.array(rings)
    k = np.exp(-np.linspace(-2, 2, 9) ** 2)
    k /= k.sum()
    S = np.apply_along_axis(lambda v: np.convolve(np.pad(v, 4, "edge"), k, "valid"), 0, S)
    dS = (np.roll(S, -1, 1) - np.roll(S, 1, 1)) / (2 * (ang[1] - ang[0]))
    Y = S * np.cos(ang) - dS * np.sin(ang)
    Z = S * np.sin(ang) + dS * np.cos(ang)
    cy, cz = Y.mean(1, keepdims=True), Z.mean(1, keepdims=True)
    g = np.random.default_rng(q["seed"])
    ends = np.minimum(1, np.minimum(np.arange(NX), NX - 1 - np.arange(NX)) / 7.0)[:, None] ** .6
    grow = q["slack"] * (.22 + .78 * ends)
    xs = np.linspace(x0, x1, NX)[:, None]
    wob = .006 * np.sin(ang * 3 + xs * 9 + q["seed"]) + .004 * np.sin(ang * 7 - xs * 23)
    C = np.stack([np.repeat(xs, NA, 1), cy + (Y - cy) * grow + np.cos(ang) * (.014 + wob), np.maximum(cz + (Z - cz) * grow + np.sin(ang) * (.014 + wob), .003)], -1).reshape(-1, 3)
    faces = [(i * NA + j, i * NA + (j + 1) % NA, (i + 1) * NA + (j + 1) % NA, (i + 1) * NA + j) for i in range(NX - 1) for j in range(NA)]

    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene

    def ob(n, v, f):
        me = bpy.data.meshes.new(n)
        me.from_pydata([tuple(a) for a in v], [], f)
        o = bpy.data.objects.new(n, me)
        sc.collection.objects.link(o)
        return o
    ix = -np.ones(len(V), int)
    ix[used] = np.arange(len(used))
    body = ob("body", b + [0, 0, .004], [tuple(ix[f]) for f in F])
    floor = ob("floor", [(-2, -2, 0), (2, -2, 0), (2, 2, 0), (-2, 2, 0)], [(0, 1, 2, 3)])
    for o, t in ((body, .003), (floor, .002)):
        o.modifiers.new("c", "COLLISION")
        o.collision.thickness_outer = t
        o.collision.cloth_friction = 12
    cl = ob("cloth", C, faces)
    # five ropes: rings drawn in tight and held
    L = b[:, 0].max() - b[:, 0].min()
    ties = [b[:, 0].min() + L * t for t in (.075, .30, .53, .70, .845)]
    pin = cl.vertex_groups.new(name="pin")
    lines = []
    co = C.reshape(NX, NA, 3)
    for t in ties:
        i = int(np.argmin(np.abs(xs[:, 0] - t)))
        m = np.abs(b[:, 0] - t) < .025
        s2 = (b[m][:, 1:] @ dirs.T).max(0) + .006
        s2 = np.convolve(np.r_[s2[-3:], s2, s2[:3]], np.ones(7) / 7, "valid")
        d2 = (np.roll(s2, -1) - np.roll(s2, 1)) / (2 * (ang[1] - ang[0]))
        ring = np.stack([np.full(NA, xs[i, 0]), s2 * np.cos(ang) - d2 * np.sin(ang), np.maximum(s2 * np.sin(ang) + d2 * np.cos(ang), .004)], 1)
        co[i] = ring
        for e in (1, 2, 3):
            for ii in (i - e, i + e):
                co[ii, :, 1:] = co[ii, :, 1:] * (e / 4) + ring[:, 1:] * (1 - e / 4)
        pin.add([int(i * NA + j) for j in range(NA)], 1.0, "REPLACE")
        lines.append(ring)
    pin.add([int(j) for j in range(NA)] + [int((NX - 1) * NA + j) for j in range(NA)], .0, "REPLACE")
    cl.data.vertices.foreach_set("co", co.reshape(-1))
    md = cl.modifiers.new("cloth", "CLOTH")
    s = md.settings
    s.quality, s.mass, s.air_damping = 5, .28, 1.5
    s.tension_stiffness = s.compression_stiffness = 18
    s.shear_stiffness, s.bending_stiffness = 6, .35
    s.tension_damping = s.compression_damping = 12
    s.vertex_group_mass = "pin"
    s.shrink_min = -.045  # a little more cloth than the way round: that is what folds
    c = md.collision_settings
    c.collision_quality, c.distance_min, c.use_self_collision, c.self_distance_min = 3, .004, True, .003
    c.self_friction = 8
    END = 24
    sc.frame_end = END
    md.point_cache.frame_end = END
    for f in range(1, END + 1):
        sc.frame_set(f)
    ev = cl.evaluated_get(bpy.context.evaluated_depsgraph_get())
    out = np.empty(len(ev.data.vertices) * 3)
    ev.data.vertices.foreach_get("co", out)
    out = out.reshape(-1, 3)
    print("CLOTH", name, np.isfinite(out).all(), out.min(0).round(3), out.max(0).round(3), flush=True)
    np.savez_compressed(os.path.join(OUT, f"Shroud_{name}.npz"), v=out.astype(np.float32), nx=NX, na=NA, ties=np.array(lines, np.float32))
