"""Makes the harpies' nest (docs/design/harpies.md "Nests"): run in Blender, in the cloud.

    blender -b --python tools/harpy/nest.py -- <folder of scans> <out folder>

Writes <out>/Harpy_Nest/Harpy_Nest.glb: a bowl six metres across woven of branches laid along the rim, twigs pushed between
them, a bed of dead leaves, dry grass and shed feathers, and the bones of what they ate. The game scales it to a nest's own
radius. Everything is grown from one seed. Scans (Poly Haven, CC0): pine_bark, bark_willow, dry_decay_leaves.
"""
import math
import os
import sys

import bpy
import numpy as np

R = 3.0            # the rim's middle is a little inside this
RIM = 0.95         # the rim's height, metres
rng = np.random.default_rng(1223)


def wall(t):
    """The bowl's cross-section, t 0 outside at the ground, over the rim (0.5) to 1 inside at the bed: distance out, height."""
    a = np.pi * np.asarray(t, float)
    return R - 0.62 + 0.60 * np.cos(a), 0.10 + (RIM - 0.10) * np.sin(a) ** 0.75


def sway(n, step, size):
    """A slow random wander, for a branch's crooks."""
    w = np.cumsum(rng.normal(0, 1, (n, 3)), 0)
    w -= np.linspace(0, 1, n)[:, None] * w[-1]
    return w * size / math.sqrt(n) * step


class Mesh:
    def __init__(self):
        self.p, self.uv, self.q, self.n = [], [], [], 0

    def tube(self, path, radius, sides, rows=1.0, tip=0.0):
        """A round thing along a path; its texture in real metres, 1.2 m a sheet, starting anywhere."""
        k = len(path)
        d = np.gradient(path, axis=0)
        d /= np.linalg.norm(d, axis=1)[:, None] + 1e-9
        up = np.array([0.0, 0, 1]) if abs(d[0, 2]) < 0.9 else np.array([1.0, 0, 0])
        x = np.cross(d, up)
        x /= np.linalg.norm(x, axis=1)[:, None] + 1e-9
        y = np.cross(d, x)
        a = np.linspace(0, 2 * np.pi, sides + 1)
        r = np.asarray(radius)[:, None] * (1 + 0.10 * np.sin(a * 2 + rng.uniform(0, 6)) + 0.06 * np.sin(a * 3 + rng.uniform(0, 6)))
        r[:, -1] = r[:, 0]
        P = path[:, None] + x[:, None] * (r * np.cos(a))[..., None] + y[:, None] * (r * np.sin(a))[..., None]
        run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]) / 1.2
        u0, v0 = rng.random(2)
        U = np.stack(np.broadcast_arrays(u0 + a / (2 * np.pi) * max(1, round(np.max(radius) * 2 * np.pi / 0.3)) * 0.25 * rows, (v0 + run)[:, None]), -1)
        i = np.arange(k * (sides + 1)).reshape(k, -1)
        self.add(P.reshape(-1, 3), U.reshape(-1, 2), np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], -1).reshape(-1, 4))
        # The broken ends, closed.
        for e in (0, k - 1):
            if radius[e] > 0.004:
                ring = i[e, :-1]
                c = self.n
                self.add(np.concatenate([P[e, :-1], path[e:e + 1] + d[e] * (0.4 * radius[e]) * (1 if e else -1)]),
                         np.concatenate([U[e, :-1], U[e, :1]]),
                         np.array([[j, (j + 1) % sides, sides, sides] for j in range(sides)])[:, ::1 if e else -1])
                del ring, c

    def add(self, P, U, Q):
        self.p.append(P)
        self.uv.append(U)
        self.q.append(np.asarray(Q) + self.n)
        self.n += len(P)

    def object(self, name, material):
        P, U, Q = np.concatenate(self.p), np.concatenate(self.uv), np.concatenate(self.q)
        faces = [list(dict.fromkeys(f)) for f in Q.tolist()]
        me = bpy.data.meshes.new(name)
        me.from_pydata(P.tolist(), [], faces)
        uv = me.uv_layers.new(name="UVMap")
        at = np.empty(len(me.loops), "i4")
        me.loops.foreach_get("vertex_index", at)
        uv.data.foreach_set("uv", U[at].astype("f4").ravel())
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        me.materials.append(material)
        o = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(o)
        return o


def round_rim(count, length, thick, sides, steps, out, mesh):
    """Branches laid along the wall, in and out of one another, some sticking out of it."""
    for _ in range(count):
        L = rng.uniform(*length)
        t = rng.beta(0.85, 1.2)
        s = np.linspace(-0.5, 0.5, steps)
        a = rng.uniform(0, 2 * np.pi) + s * L / (R - 0.6) * rng.uniform(0.55, 1.0) * rng.choice([-1, 1])
        t = t + s * rng.normal(0, 0.28)
        r, z = wall(np.clip(t, 0, 1))
        away = rng.uniform(-0.02, 0.05) + out * np.abs(s * 2) ** 3 * rng.random()   # the ends leave the curve
        n = np.array([np.cos(np.pi * np.clip(t, 0, 1)), np.sin(np.pi * np.clip(t, 0, 1))])
        r, z = r + n[0] * away, z + n[1] * away
        path = np.stack([r * np.cos(a), r * np.sin(a), np.maximum(z, 0.02)], 1) + sway(steps, 1.0, 0.05 * L)
        w = rng.uniform(*thick) * (1 - 0.80 * (s + 0.5) ** 1.3) * (1 + 0.12 * rng.normal(0, 1, steps))
        mesh.tube(path, np.maximum(w, 0.0025), sides)
        if rng.random() < 0.55 and thick[1] > 0.02:   # a side twig
            k = rng.integers(2, steps - 1)
            d = path[k] - path[k - 1]
            d = d / np.linalg.norm(d) + rng.normal(0, 0.55, 3) + [0, 0, 0.2]
            m = np.linspace(0, 1, 5)[:, None]
            mesh.tube(path[k] + m * d * L * rng.uniform(0.12, 0.3) + sway(5, 1.0, 0.05), w[k] * np.linspace(0.6, 0.15, 5), max(4, sides - 2))


def bed(mesh):
    """The lining: a hollow of dead leaves climbing the wall."""
    n, m = 40, 96
    s = np.linspace(0, 1, n)[:, None]
    a = np.linspace(0, 2 * np.pi, m + 1)[None]
    r = (R - 0.72) * s
    z = 0.16 + 0.60 * s ** 3.2 + 0.035 * np.sin(r * 7 + 2 * np.cos(a * 3)) * np.cos(a * 5 + r * 2) + 0.02 * np.sin(a * 11 + r * 13)
    P = np.stack(np.broadcast_arrays(r * np.cos(a), r * np.sin(a), z), -1)
    U = P[..., :2] / 1.6 + 0.37
    i = np.arange(n * (m + 1)).reshape(n, -1)
    mesh.add(P.reshape(-1, 3), U.reshape(-1, 2), np.stack([i[:-1, :-1], i[1:, :-1], i[1:, 1:], i[:-1, 1:]], -1).reshape(-1, 4))


def heart(mesh):
    """The wall's packed inside, so no daylight comes through between the branches."""
    n, m = 18, 120
    t = np.linspace(-0.04, 0.97, n)[:, None]
    a = np.linspace(0, 2 * np.pi, m + 1)[None]
    r, z = wall(np.clip(t, 0, 1))
    k = np.pi * np.clip(t, 0, 1)
    dent = 0.11 + 0.035 * np.sin(a * 23 + t * 17) + 0.03 * np.sin(a * 41 - t * 9)
    r, z = r - np.cos(k) * dent, np.maximum(z - np.sin(k) * dent, -0.05) - 0.12 * (t < 0)
    P = np.stack(np.broadcast_arrays(r * np.cos(a), r * np.sin(a), z), -1)
    U = np.stack(np.broadcast_arrays(a * (R - 0.6) / 1.6, t * 2.4 / 1.6), -1)
    i = np.arange(n * (m + 1)).reshape(n, -1)
    mesh.add(P.reshape(-1, 3), U.reshape(-1, 2), np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], -1).reshape(-1, 4))


def height_in(r):
    return 0.16 + 0.60 * np.clip(r / (R - 0.72), 0, 1.1) ** 3.2


def blades(count, length, width, mesh, u, stiff):
    """Dry grass and feathers: thin bent strips lying in the bed and hanging from the rim."""
    for _ in range(count):
        L = rng.uniform(*length)
        r = (R - 0.55) * math.sqrt(rng.random())
        a, turn = rng.uniform(0, 2 * np.pi, 2)
        s = np.linspace(0, 1, 6)
        x = r * math.cos(a) + s * L * math.cos(turn)
        y = r * math.sin(a) + s * L * math.sin(turn)
        z = height_in(np.hypot(x, y)) + 0.015 + rng.uniform(0, 0.05) + 4 * s * (1 - s) * L * rng.uniform(0, stiff)
        side = np.array([-math.sin(turn), math.cos(turn), rng.normal(0, 0.4)])
        w = (rng.uniform(*width) * np.sin(np.pi * (0.12 + 0.86 * s)) ** 0.7)[:, None]
        c = np.stack([x, y, z], 1)
        P = np.stack([c - side * w, c + [0, 0, 0.18] * w, c + side * w], 1)
        uu = rng.uniform(*u)
        U = np.stack(np.broadcast_arrays(uu + np.array([-1, 0, 1])[None] * w * 0.8, (rng.random() + s * L)[:, None]), -1)
        i = np.arange(18).reshape(6, 3)
        Q = np.stack([i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]], -1).reshape(-1, 4)
        mesh.add(P.reshape(-1, 3), U.reshape(-1, 2), np.concatenate([Q, Q[:, ::-1]]))


def bones(count, mesh):
    for _ in range(count):
        L = rng.uniform(0.16, 0.42)
        r, a, turn = rng.uniform(0.4, 2.3), *rng.uniform(0, 2 * np.pi, 2)
        s = np.linspace(-0.5, 0.5, 15)
        x, y = r * math.cos(a) + s * L * math.cos(turn), r * math.sin(a) + s * L * math.sin(turn)
        w = L * (0.040 + 0.045 * np.abs(2 * s) ** 7 + 0.022 * np.abs(2 * s) ** 3)
        w[0] *= 0.55
        w[-1] *= 0.55
        path = np.stack([x, y, height_in(np.hypot(x, y)) + 0.035 + 0.02 * L * np.cos(s * 3)], 1)
        mesh.tube(path, w, 10)


def material(name, folder, tint=None, rough=0.9):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    N, links = m.node_tree.nodes, m.node_tree.links
    b = next(n for n in N if n.type == "BSDF_PRINCIPLED")
    b.inputs["Roughness"].default_value = rough
    c = N.new("ShaderNodeTexImage")
    c.image = bpy.data.images.load(os.path.join(folder, "Diffuse.jpg"))
    links.new(c.outputs[0], b.inputs["Base Color"])
    if tint is not None:   # the same scan in another colour, painted into its own copy
        w, h = c.image.size
        a = np.empty(w * h * 4, "f4")
        c.image.pixels.foreach_get(a)
        a = a.reshape(-1, 4)
        g = a[:, :3].mean(1, keepdims=True)
        a[:, :3] = np.clip((0.30 * a[:, :3] + 0.70 * g) / max(g.mean(), 1e-3) * tint, 0, 1)
        i = bpy.data.images.new(name + "_BaseColor", w, h)
        i.pixels.foreach_set(a.ravel())
        i.pack()
        c.image = i
    t = N.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(os.path.join(folder, "nor_gl.jpg"))
    t.image.colorspace_settings.name = "Non-Color"
    k = N.new("ShaderNodeNormalMap")
    links.new(t.outputs[0], k.inputs["Color"])
    links.new(k.outputs[0], b.inputs["Normal"])
    return m


def build(scans):
    """The nest's objects, in the open scene."""
    at = lambda n: os.path.join(scans, n)  # noqa: E731
    thick, thin, floor, straw, shed, bone = (Mesh() for _ in range(6))
    round_rim(400, (1.4, 3.2), (0.022, 0.058), 8, 11, 0.55, thick)
    round_rim(2100, (0.5, 1.5), (0.006, 0.017), 5, 7, 0.45, thin)
    bed(floor)
    heart(floor)
    blades(5200, (0.18, 0.55), (0.002, 0.005), straw, (0, 1), 0.35)
    blades(260, (0.18, 0.5), (0.018, 0.034), shed, (0, 1), 0.12)
    bones(26, bone)
    return [thick.object("Branches", material("Branch", at("pine_bark"), (0.31, 0.25, 0.175))),
            thin.object("Twigs", material("Twig", at("bark_willow"), (0.34, 0.26, 0.17))),
            floor.object("Bed", material("Bed", at("dry_decay_leaves"))),
            straw.object("Straw", material("Straw", at("bark_willow"), (0.55, 0.43, 0.24))),
            shed.object("Shed", material("Shed", at("bark_willow"), (0.36, 0.14, 0.15), 0.6)),
            bone.object("Bones", material("Bone", at("bark_willow"), (0.66, 0.60, 0.48), 0.6))]


def main():
    scans, out = sys.argv[sys.argv.index("--") + 1:][:2]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    build(scans)
    out = os.path.join(out, "Harpy_Nest")
    os.makedirs(out, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(out, "Harpy_Nest.glb"), export_image_format="JPEG", export_jpeg_quality=88)
    print("Harpy_Nest:", sum(len(o.data.polygons) for o in bpy.context.scene.objects if o.type == "MESH"), "faces")


if __name__ == "__main__":
    main()
