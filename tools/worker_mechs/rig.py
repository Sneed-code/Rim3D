"""Turn a painted machine into the moving model the game imports: blender -b --factory-startup -P rig.py -- <module> <out dir>

Reads <out>/<Name>.blend (paint.py), gives every part a bone at its pivot, joins the parts into one skinned mesh (each part all
on its own bone), bakes every clip of the module's motion() to keys and writes <Name>.glb and manifest.json. It measures as
it goes: how far planted feet slide, whether rams stay inside their travel, the biggest jump between two frames, whether
loops close, how low anything dips, and the machine's size and solid shapes.
"""
import importlib
import json
import math
import os
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Matrix
import motion

mod, OUT = sys.argv[sys.argv.index("--") + 1:][:2]
T0 = time.time()
module = importlib.import_module(mod)
M = module.build()
name = M.name
bpy.ops.wm.open_mainfile(filepath=f"{OUT}/{name}.blend")
sc = bpy.context.scene
sc.render.fps = motion.FPS
K = motion.Machine(M)
clips = module.motion(K)
TURN = np.array(Matrix.Rotation(math.radians(-90), 4, "Z"))  # kit frame to Blender's: nose to -Y
INV = np.linalg.inv(TURN)
names = K.order

# ---- geometry in the kit frame, for the measuring ----
geo = {}
for n in names:
    o = bpy.data.objects[n]
    if o.type != "MESH" or not len(o.data.vertices):
        continue
    v = np.empty(len(o.data.vertices) * 3, np.float32)
    o.data.vertices.foreach_get("co", v)
    m = INV @ np.array(o.matrix_world)
    geo[n] = v.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]

# ---- one armature, one mesh ----
arm = bpy.data.armatures.new("Armature")
rig = bpy.data.objects.new("Armature", arm)
sc.collection.objects.link(rig)
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")
root = arm.edit_bones.new("Root")
root.head, root.tail = (0, 0, 0), (0, .1, 0)
B0 = {"Root": np.eye(4)}
for n in names:
    b = arm.edit_bones.new(n)
    p = (TURN @ np.append(K.piv[n], 1))[:3]
    b.head, b.tail = p, p + np.array([0, .06, 0])
    b.roll = 0
    b.parent = arm.edit_bones[K.par[n] or "Root"]
    B0[n] = motion.tr(p)
bpy.ops.object.mode_set(mode="OBJECT")
obs = []
for n in geo:
    o = bpy.data.objects[n]
    w = o.matrix_world.copy()
    o.parent = None
    o.data = o.data.copy()
    o.data.transform(w)
    o.matrix_world = Matrix()
    o.vertex_groups.new(name=n).add(range(len(o.data.vertices)), 1.0, "REPLACE")
    obs.append(o)
for o in list(bpy.data.objects):
    if o.type != "MESH" and o is not rig:
        bpy.data.objects.remove(o)
    elif o.type == "MESH" and o not in obs:
        bpy.data.objects.remove(o)
for o in bpy.context.selected_objects:
    o.select_set(False)
for o in obs:
    o.select_set(True)
bpy.context.view_layer.objects.active = obs[0]
bpy.ops.object.join()
body = bpy.context.view_layer.objects.active
body.name = body.data.name = name
body.parent = rig
body.modifiers.new("Armature", "ARMATURE").object = rig
tris = sum(len(f.vertices) - 2 for f in body.data.polygons)

# ---- bake ----
rig.animation_data_create()
for pb in rig.pose.bones:
    pb.rotation_mode = "QUATERNION"
report, manifest = [], {}
for cn, (fn, secs, loop, info) in clips.items():
    if cn.startswith("Death"):  # lying on the ground, not in it: raised where any part would dip under
        n = int(round(secs * motion.FPS))
        lift = np.zeros(n + 1)
        base = fn
        for _ in range(4):
            fn = lambda t: motion.add(base(t), dict(hz=float(np.interp(t * motion.FPS, np.arange(n + 1), lift))))
            for i in range(0, n + 1, 2):
                f = K.solve(fn(i / motion.FPS))
                lo = min((geo[q] @ f[q][:3, :3].T + f[q][:3, 3])[:, 2].min() for q in geo)
                lift[i] += max(0.0, -lo - .004)
            lift[1:-1:2] = (lift[:-2:2] + lift[2::2]) / 2
        lift = np.maximum(lift, np.convolve(np.pad(lift, 2, "edge"), np.ones(5) / 5, "valid"))
    K.over = 0.0
    F = K.bake(fn, secs, loop)
    nf = len(F)
    act = bpy.data.actions.new(cn)
    act.use_fake_user = True
    rig.animation_data.action = act
    W = {n: np.stack([TURN @ f[n] @ INV @ B0[n] for f in F]) for n in names}
    W["Root"] = np.stack([np.eye(4)] * nf)
    fr = np.arange(nf, dtype=np.float32)
    jump = (0, "", 0)
    for n in names:
        par = K.par[n] or "Root"
        rest = np.linalg.inv(np.linalg.inv(B0[par]) @ B0[n])
        loc = rest @ np.linalg.inv(W[par]) @ W[n]
        q = np.array([Matrix(m).to_quaternion()[:] for m in loc])
        for i in range(1, nf):
            if np.dot(q[i], q[i - 1]) < 0:
                q[i] = -q[i]
        P = loc[:, :3, 3]
        step = np.degrees(2 * np.arccos(np.clip(np.abs(np.sum(q[1:] * q[:-1], 1)), 0, 1)))
        if n not in K.spins and len(step) and step.max() > jump[0]:
            jump = (step.max(), n, int(step.argmax()))
        for path, V, k in (("location", P, 3), ("rotation_quaternion", q, 4)):
            for i in range(k):
                still = np.ptp(V[:, i]) < 1e-6
                if still and cn != "Idle" and abs(V[0, i] - (1 if (k == 4 and i == 0) else 0)) < 1e-6 and np.ptp(V, axis=0).max() < 1e-6 and np.abs(V[0] - (np.array([1, 0, 0, 0]) if k == 4 else 0)).max() < 1e-6:
                    continue
                fc = act.fcurve_ensure_for_datablock(rig, f'pose.bones["{n}"].{path}', index=i, group_name=n)
                fc.keyframe_points.add(nf)
                fc.keyframe_points.foreach_set("co", np.stack([fr, V[:, i].astype(np.float32)], 1).ravel())
                fc.keyframe_points.foreach_set("interpolation", np.ones(nf, int))
    tk = rig.animation_data.nla_tracks.new()
    tk.name = cn
    tk.strips.new(cn, 0, act)
    rig.animation_data.action = None
    # measure
    low = min((geo[n][:, :] @ f[n][:3, :3].T + f[n][:3, 3])[:, 2].min() for f in F[:: max(1, nf // 12)] for n in geo)
    r = dict(clip=cn, frames=nf - 1, overreachMm=round(K.over * 1000, 1), jumpDeg=round(float(jump[0]), 1), jumpAt=f"{jump[1]}@{jump[2]}", lowestMm=round(float(low) * 1000, 1))
    if loop:
        r["loopGapMm"] = round(max(np.abs(F[0][n][:3, 3] + F[0][n][:3, :3] @ K.piv[n] - F[-1][n][:3, 3] - F[-1][n][:3, :3] @ K.piv[n]).max() for n in names if n not in K.spins) * 1000, 2)
    ram = [1e9, 0, ""]
    for n in names:
        if n.endswith("_Cyl"):
            a, b = [np.array(v) for v in K.info[n]["ram"]]
            L0 = np.linalg.norm(b - a)
            oth = n[:-4] + "_Rod"
            for f in F:
                L = np.linalg.norm(motion.ap(f[oth], b) - motion.ap(f[n], a)) / L0
                if L < ram[0]:
                    ram = [L, ram[1], n]
                if L > ram[1]:
                    ram[1] = L
    r["ram"] = [round(ram[0], 2), round(ram[1], 2)]
    if "speedCmS" in info:  # planted feet must go back at the ground's speed exactly
        v = info["speedCmS"] / 100
        worst = 0
        for ln, leg in K.legs.items():
            foot = leg["bones"][-1]
            z = np.array([motion.ap(f[foot], leg["toe"])[2] for f in F])
            x = np.array([motion.ap(f[foot], leg["toe"])[0] for f in F])
            for i in range(nf - 1):
                if z[i] < .001 + leg["toe"][2] and z[i + 1] < .001 + leg["toe"][2]:
                    worst = max(worst, abs((x[i + 1] - x[i]) + v / motion.FPS))
        r["slideMmPerFrame"] = round(worst * 1000, 2)
    report.append(r)
    print("CLIP", json.dumps(r), flush=True)
    manifest[cn] = dict(frames=nf - 1, seconds=round((nf - 1) / motion.FPS, 3), loop=loop, **info)

# ---- size and solid shapes from the standing pose ----
st = K.solve(clips["Idle"][0](0))
allv = np.concatenate([geo[n] @ st[n][:3, :3].T + st[n][:3, 3] for n in geo if n != "Antenna"])
size = dict(heightM=round(float(allv[:, 2].max()), 3), lengthM=round(float(np.ptp(allv[:, 0])), 3), widthM=round(float(np.ptp(allv[:, 1])), 3))
core = np.concatenate([geo[n] @ st[n][:3, :3].T + st[n][:3, 3] for n in geo if n in getattr(M, "footprint", ("Torso", "Hips", "Weights", "FootL", "FootR", "ThighL", "ThighR", "UpperArmL", "UpperArmR"))])
size["footprintRadiusM"] = round(float(np.percentile(np.hypot(core[:, 0], core[:, 1]), 97)), 3)
shapes = {}
for g, ps in getattr(M, "solid", {}).items():
    v = np.concatenate([geo[n] @ st[n][:3, :3].T + st[n][:3, 3] for n in ps if n in geo])
    lo, hi = np.percentile(v, 1.0, axis=0), np.percentile(v, 99.0, axis=0)
    shapes[g] = [round(float(x), 3) for x in (*lo, *hi)]
json.dump(dict(name=name, massKg=M.mass, tris=tris, bones=[["Root", ""]] + [[n, K.par[n] or "Root"] for n in names], size=size, shapes=shapes, clips=manifest,
               shed=sorted([dict(bone=n, health=K.info[n]["shed"]) for n in names if "shed" in K.info[n]], key=lambda s: -s["health"]),
               sockets=[n for n in names if n.startswith("Fx_") or n.startswith("Foot_")], checks=report), open(f"{OUT}/manifest.json", "w"), indent=1)
bpy.ops.wm.save_as_mainfile(filepath=f"{OUT}/{name}_rig.blend")
bpy.ops.export_scene.gltf(filepath=f"{OUT}/{name}.glb", export_format="GLB", export_image_format="AUTO", export_animations=True, export_animation_mode="NLA_TRACKS", export_force_sampling=False,
                          export_optimize_animation_size=False, export_def_bones=False, export_skins=True, export_yup=True)
print("RIGGED", name, tris, "tris", len(names) + 1, "bones", size, shapes, f"{os.path.getsize(f'{OUT}/{name}.glb') / 1e6:.1f} MB {time.time() - T0:.0f}s")
