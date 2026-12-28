"""A film of the void rift (docs/design/void-rift.md) on plain ground, with the game's own miasma, climbing-out and feet.

  rift.py pose <work>                          who comes out when: <work>/rift/moves.npz, and gas.txt for tools/spellfx/live.cpp
  <work>/live <work>/rift/gas.txt <work>/rift/gas <seconds> <reach> 24
  rift.py plates <work> <w> <h> <samples> <first> <last>     Blender's pictures with depth
  rift.py lay <work> <out folder> [first last]               the miasma over them
<work> holds live and look (tools/spellfx, built as their headers say), ph/ (scans from Poly Haven) and packs/<Name>/<Name>.glb."""
import os
import subprocess
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE + "/../monsters", HERE + "/../insects"]
import climb  # noqa: E402

WHAT, WK = sys.argv[1:3]
OUT = WK + "/rift/"
os.makedirs(OUT, exist_ok=True)
FPS, SECONDS, HOLE, OPENS, REACH = 24, 9.5, 2.0, 2.2, 7.5
# Who, when it starts, which way out (degrees), how long that takes, its size, how fast it goes on (m/s) and by when.
CAST = [("PartyCradle", 2.5, -168, 2.0, 1.0, 5.5), ("Undertow", 4.0, -20, 2.3, 1.0, 4.0), ("Onlooker", 5.0, -100, 3.2, 1.0, 0.9)]
CAM = ((-6.6, -6.9, 1.75), (0.35, 0.35, 0.45), 26)
SUN, SUNLIGHT, SKYLIGHT = (-.467, -.481, .742), (1.25, 1.16, 1.04), (.30, .38, .50)


def pose():
    n = int(SECONDS * FPS)
    out, lines = {}, ["miasma 0 0 %g %g 999" % (HOLE, OPENS), "sun %g %g %g" % SUN, "seed 5", "wind 0.2 0.1"]
    for name, start, way, takes, scale, pace in CAST:
        c = climb.Climber(f"{WK}/packs/{name}/{name}.glb", HOLE, scale)
        a = np.radians(way)
        on = np.array((np.cos(a), np.sin(a), 0))
        idle = c.clip("Idle")
        spots, all_ = [], []
        at, speed = on * c.away, 0.0
        for i in range(n):
            t = i / FPS
            if t < start:
                all_.append(np.zeros_like(idle))
                spots.append(None)
                continue
            u = (t - start) / takes
            if u < 1:
                M = c.pose(u, tuple(on * c.away), a, idle)
            else:
                for _ in range(2):
                    speed += (pace - speed) * (1 - np.exp(-3.2 / FPS / 2))
                    at = at + on * speed / FPS / 2
                    M = c.walk(1 / FPS / 2, tuple(at), a, c.clip("Idle", (t * 0.4) % 1.0))
            all_.append(M)
            lo, hi = c.m.P.min(0), c.m.P.max(0)
            spots.append((t, (M[0] @ (*((lo + hi) / 2), 1))[:3]))
        out[name] = np.array(all_)
        lines.append("climber")
        fat = 0.33 * min(np.ptp(c.m.P[:, 0]), np.ptp(c.m.P[:, 2])) * scale
        lines += ["track %.3f %.3f %.3f %.3f %.3f" % (s[0], *s[1], min(fat, 0.6)) for s in spots if s]
    np.savez(OUT + "moves.npz", **out)
    open(OUT + "gas.txt", "w").write("\n".join(lines) + "\n")


def plates():
    from mathutils import Matrix, Vector
    w, h, spp, first, last = map(int, sys.argv[3:8])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    r = s.render
    r.engine = "CYCLES"
    s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces, s.cycles.diffuse_bounces = spp, True, 3, 2
    r.use_persistent_data, r.resolution_x, r.resolution_y = True, w, h
    if "THREADS" in os.environ:
        r.threads_mode, r.threads = "FIXED", int(os.environ["THREADS"])
    world = s.world = bpy.data.worlds.new("w")
    world.use_nodes = True
    N, L = world.node_tree.nodes, world.node_tree.links.new
    e = N.new("ShaderNodeTexEnvironment")
    e.image = bpy.data.images.load(WK + "/ph/sky.hdr")
    tc, mp = N.new("ShaderNodeTexCoord"), N.new("ShaderNodeMapping")
    mp.inputs["Rotation"].default_value = (0, 0, np.radians(100))
    bg = next(x for x in N if x.type == "BACKGROUND")
    L(tc.outputs["Generated"], mp.inputs[0]), L(mp.outputs[0], e.inputs[0]), L(e.outputs[0], bg.inputs[0])
    bpy.ops.mesh.primitive_plane_add(size=300)
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    N, L = m.node_tree.nodes, m.node_tree.links.new
    b = next(x for x in N if x.type == "BSDF_PRINCIPLED")
    g, q = N.new("ShaderNodeNewGeometry"), N.new("ShaderNodeMapping")
    q.inputs["Scale"].default_value = (.4,) * 3
    L(g.outputs["Position"], q.inputs[0])

    def scan(kind, space):
        x = N.new("ShaderNodeTexImage")
        x.image = bpy.data.images.load(f"{WK}/ph/brown_mud_leaves_01_{kind}.jpg")
        x.image.colorspace_settings.name = space
        L(q.outputs[0], x.inputs[0])
        return x.outputs[0]
    L(scan("diff", "sRGB"), b.inputs["Base Color"]), L(scan("rough", "Non-Color"), b.inputs["Roughness"])
    bump = N.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = .6, .02
    L(scan("disp", "Non-Color"), bump.inputs["Height"]), L(bump.outputs[0], b.inputs["Normal"])
    bpy.context.object.data.materials.append(m)
    moves = np.load(OUT + "moves.npz")
    who = []
    for name, *_ in CAST:
        had = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f"{WK}/packs/{name}/{name}.glb")
        new = [o for o in bpy.data.objects if o not in had]
        arm = next(o for o in new if o.type == "ARMATURE")
        for o in new:
            if o.type == "MESH" and not any(k.type == "ARMATURE" for k in o.modifiers):
                o.hide_render = True                      # the importer's own bone shapes
        arm.animation_data_clear()
        model = climb.limp.Model(f"{WK}/packs/{name}/{name}.glb")
        rest = [np.array(arm.data.bones[b].matrix_local) for b in model.names]
        turns = [climb.solid(np.array(Matrix.Rotation(np.pi / 2 * k, 3, "Z")), (0, 0, 0)) for k in range(4)]
        Q = min(turns, key=lambda t: sum(np.linalg.norm((t @ x)[:3, 3] - a) for x, a in zip(rest, model.at)))
        off = max(np.linalg.norm((Q @ x)[:3, 3] - a) for x, a in zip(rest, model.at))
        assert off < 0.01, (name, off)
        while arm.parent:
            arm.parent = None
        arm.matrix_world = Matrix(Q)
        who.append((arm, [o for o in new if o.type == "MESH" and not o.hide_render], model, rest, Q, moves[name]))
    c = s.camera = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    s.collection.objects.link(c)
    c.location, c.data.lens = CAM[0], CAM[2]
    c.rotation_euler = (Vector(CAM[1]) - Vector(CAM[0])).to_track_quat("-Z", "Y").to_euler()
    c.data.clip_end = 600
    bpy.context.view_layer.use_pass_z = True
    r.image_settings.media_type, r.image_settings.file_format = "MULTI_LAYER_IMAGE", "OPEN_EXR_MULTILAYER"
    os.makedirs(OUT + "plates", exist_ok=True)
    for i in range(first, last):
        for arm, meshes, model, rest, Q, M in who:
            there = bool(M[i].any())
            for o in meshes:
                o.hide_render = not there
            if there:
                put = [np.linalg.inv(Q) @ x @ Q @ y for x, y in zip(M[i], rest)]
                for k, bone in enumerate(model.names):
                    p = model.parents[k]
                    base = put[p] @ np.linalg.inv(rest[p]) @ rest[k] if p >= 0 else rest[k]
                    arm.pose.bones[bone].matrix_basis = Matrix(np.linalg.inv(base) @ put[k])
        r.filepath = f"{OUT}plates/{i:04d}.exr"
        bpy.ops.render.render(write_still=True)
        print("FRAME", i, flush=True)


def lay():
    from concurrent.futures import ThreadPoolExecutor
    import OpenEXR
    from PIL import Image
    folder = sys.argv[3]
    os.makedirs(folder, exist_ok=True)
    first, last = map(int, sys.argv[4:6]) if len(sys.argv) > 5 else (0, int(SECONDS * FPS))

    def one(i):
        ch = {n: x.pixels for p in OpenEXR.File(f"{OUT}plates/{i:04d}.exr").parts for n, x in p.channels.items()}
        c = next(v for n, v in ch.items() if n.endswith("Combined"))[..., :3].astype("f4")
        z = next(v for n, v in ch.items() if n.endswith("Z"))
        z = np.minimum(z if z.ndim == 2 else z[..., 0], 900).astype("f4")
        h, w = z.shape
        k = 18 / CAM[2]
        x, y = ((np.arange(w) + .5) / w * 2 - 1) * k, (1 - (np.arange(h) + .5) / h * 2) * k * h / w
        z = z * np.sqrt(1 + x[None] ** 2 + y[:, None] ** 2)
        t = f"{folder}/t{i}"
        z.astype("f4").tofile(t + ".z")
        open(t + ".v", "w").write(" ".join(map(str, (w, h, *CAM[0], *CAM[1], CAM[2], 0, 1, *SUN, *SUNLIGHT, *SKYLIGHT, REACH, .2, .1))))
        subprocess.run([WK + "/look", t + ".v", f"{OUT}gas/{1000 + i}.liv", t + ".o", t + ".z"], check=True, env=dict(os.environ, OMP_NUM_THREADS="1"))
        a = np.fromfile(t + ".o", "f4").reshape(h, w, 4)
        c = c * (1 - a[..., 3:]) + a[..., :3]
        for e in (".z", ".v", ".o"):
            os.remove(t + e)
        c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14)
        Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype("u1")).save(f"{folder}/{i:04d}.jpg", quality=94)
    with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as t:
        list(t.map(one, range(first, last)))


{"pose": pose, "plates": plates, "lay": lay}[WHAT]()
