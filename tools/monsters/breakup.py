"""How a monster comes apart, by the game's own code (breakup.cpp: BodyShards.h and the rule for loose things), in plain clay, to judge the breaking:
  breakup.py <breakup, built> <who> <folder> <stuff> <out.jpg> <yaw> <far> <frame,frame,...> [mid z] [clip]        frames of 60 a second
What goes down whole in the game first falls limp there; here its Death clip brings it down. `play()` is for a film."""
import math
import os
import subprocess
import sys

import numpy as np

from rig import Rig

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../data")


def play(tool, who, folder, stuff, seconds=6.0, clip="Death", dice=5, tmp=None):
    """The body as posed until it goes, which of its triangles are still on it in each frame, and its lumps."""
    rig, moves = Rig(folder, who), np.load(folder + "/Moves.npz")
    tmp = tmp or f"/tmp/breakup_{who}"
    G, J = moves[clip + "_G"].astype(float), moves[clip + "_J"].astype(float)
    pose = np.stack([rig.skin(G[f], J[f]) for f in range(len(G))]).astype("f4")
    of = rig.d["I"][np.arange(len(rig.P)), rig.d["W"].argmax(1)].astype("i4")
    F = rig.F.astype("u4")
    head = [n for n, i in ((n, rig.at.get(n)) for n in ("Head", "Crown", "Chest")) if i is not None][0]
    high = J[:, rig.at[head], 2]
    down = np.nonzero(high < min(0.5 * high[0], high.min() + 0.1 * (high[0] - high.min())) if high.min() < 0.5 * high[0] else high < high.min() + 0.1 * (high[0] - high.min()))[0]  # where it strikes the ground
    hold = (down[0] if len(down) else len(G) - 1) / 60
    with open(tmp + ".in", "wb") as o:
        np.array([len(rig.P), len(F), len(G), len(rig.d["parents"])], "i4").tofile(o)
        rig.d["parents"].astype("i4").tofile(o), of.tofile(o), rig.d["UV"].astype("f4").tofile(o), F.tofile(o), rig.d["slot"].astype("i4").tofile(o)
        for f in range(len(G)):
            pose[f].tofile(o), J[f].astype("f4").tofile(o)
    print(subprocess.run([tool, DATA, tmp + ".in", tmp + ".out", stuff, str(seconds), str(hold), str(dice)], check=True, capture_output=True, text=True).stdout.strip(), f"goes at {hold:.2f} s")
    raw = open(tmp + ".out", "rb").read()
    at = 0

    def take(kind, n):
        nonlocal at
        a = np.frombuffer(raw, kind, n, at)
        at += a.nbytes
        return a
    count, total = take("i4", 2)
    goes, lumps = take("i4", len(rig.d["parents"])), []
    for _ in range(count):
        p, t, outer, start = take("i4", 4)
        lumps.append(dict(P=take("f4", p * 3).reshape(-1, 3), UV=take("f4", p * 2).reshape(-1, 2), F=take("u4", t * 3).reshape(-1, 3).astype(int), slot=take("i4", t), outer=outer, start=start,
                          track=take("f4", (total - start) * 7).reshape(-1, 7)))
    when = goes[of[F[:, 0]]]
    return rig, pose, np.where(when < 0, 10 ** 9, when), lumps


def turn(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def at_frame(f, pose, when, F, lumps):
    """Everything there is of it in a frame, as one mesh: places, corners, whether a triangle is a broken face, its paint's number and place in it."""
    P, T, raw = [pose[min(f, len(pose) - 1)]], [F[when > f]], [np.zeros((when > f).sum(), bool)]
    n = len(P[0])
    for k in lumps:
        if k["start"] <= f:
            g = k["track"][f - k["start"]]
            P.append(k["P"] @ turn(g[3:]).T + g[:3]), T.append(k["F"] + n), raw.append(np.arange(len(k["F"])) >= k["outer"])
            n += len(k["P"])
    return np.concatenate(P), np.concatenate(T), np.concatenate(raw)


if __name__ == "__main__":
    import bpy
    from mathutils import Vector
    from PIL import Image
    tool, who, folder, stuff, out, yaw, far, frames = sys.argv[1:9]
    mid, clip = float(sys.argv[9]) if len(sys.argv) > 9 else 1.2, sys.argv[10] if len(sys.argv) > 10 else "Death"
    yaw, far, frames = math.radians(float(yaw)), float(far), [int(k) for k in frames.split(",")]
    rig, pose, when, lumps = play(tool, who, folder, stuff, max(frames) / 60 + 0.1, clip)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    S = bpy.context.scene

    def paint(name, col):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (*col, 1), 0.6
        return m
    skin, inside = paint("skin", (.52, .47, .43)), paint("inside", (.40, .20, .14))

    def mesh(name, p, f, mats, which=None):
        me = bpy.data.meshes.new(name)
        me.from_pydata(p.tolist(), [], f.tolist())
        for m in mats:
            me.materials.append(m)
        if which is not None:
            me.polygons.foreach_set("material_index", which.astype(np.int32))
        o = bpy.data.objects.new(name, me)
        S.collection.objects.link(o)
        return o
    mesh("floor", np.array([(-9, -9, 0), (9, -9, 0), (9, 9, 0), (-9, 9, 0)], float), np.array([(0, 1, 2, 3)]), [paint("floor", (.22, .23, .22))])
    W = bpy.data.worlds.new("w")
    S.world, W.use_nodes = W, True
    bg = next(n for n in W.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value, bg.inputs[1].default_value = (.55, .62, .7, 1), 0.6
    sun = bpy.data.lights.new("s", "SUN")
    sun.energy = 3.2
    so = bpy.data.objects.new("s", sun)
    so.rotation_euler = (0.8, 0.3, -0.5)
    S.collection.objects.link(so)
    cam = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cam)
    S.collection.objects.link(co)
    S.camera, cam.lens = co, 45
    S.render.engine, S.cycles.samples, S.cycles.use_denoising, S.cycles.max_bounces = "CYCLES", 6, True, 2
    S.render.resolution_x, S.render.resolution_y, S.render.image_settings.file_format = 330, 330, "JPEG"
    to = Vector((0, -0.3, mid))
    co.location = to + Vector((math.sin(yaw) * far, -math.cos(yaw) * far, far * 0.18))
    co.rotation_euler = (to - co.location).to_track_quat("-Z", "Y").to_euler()
    row = Image.new("RGB", (330 * len(frames), 330))
    for i, f in enumerate(frames):
        P, T, raw = at_frame(f, pose, when, rig.F, lumps)
        o = mesh("now", P, T, [skin, inside], raw)
        S.render.filepath = f"/tmp/breakup_{who}.jpg"
        bpy.ops.render.render(write_still=True)
        row.paste(Image.open(S.render.filepath), (330 * i, 0))
        bpy.data.objects.remove(o)
    row.save(out, quality=88)
