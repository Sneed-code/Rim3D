"""Real scanned fish -> game items (docs/design/fishing.md "Models"). Runs inside Blender's Python.

    python3 -I tools/boats/fish_prep.py <folder with the downloaded scans> <Rim3D_Codex folder> [Name ...]

The scans (CC-BY 4.0, credits in assets/manifest.json) are 0.3 to 2.8 million triangles in several chunks. Each becomes one
lying fish of its real length: <out>/Fish_<Name>/Fish_<Name>.glb, about 7,000 triangles, with the scan's own colours and the
scales, fins and folds of the full scan baked into its bump map. Nothing about the animal is made up or repainted.
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

# Name -> length in metres of a middling catch, and the turn that puts it right side up where the scan's own up is wrong.
FISH = {
    "BlueCrab": (.24, 0), "Carp": (.46, 0), "Catfish": (.52, 0), "Flathead": (.48, 0), "GoldlineBream": (.32, 0), "Grouper": (.50, 0),
    "MottledEel": (.68, 0), "Mullet": (.42, 0), "Octopus": (.55, 0), "ParadiseFish": (.09, 0), "Parrotfish": (.42, 0),
    "Perch": (.26, 0), "Piranha": (.24, 0), "RiverPrawn": (.17, 0), "Sardine": (.17, 0), "Snapper": (.44, 0),
    "SpanishMackerel": (.72, 0), "SpinyLobster": (.38, 0), "Stingray": (.62, 0), "TigerPrawn": (.21, 0), "Trevally": (.48, 0),
    "YellowfinTuna": (.86, 0),
}
STANDS = {"BlueCrab", "Octopus", "RiverPrawn", "SpinyLobster", "Stingray", "TigerPrawn", "Flathead"}  # lie on their bellies, not a side
TRIS = 7000
SIZE = 1024


def points(ob):
    a = np.empty(len(ob.data.vertices) * 3, np.float32)
    ob.data.vertices.foreach_get("co", a)
    return a.reshape(-1, 3)


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    obs = [o for o in bpy.data.objects if o.type == "MESH"]
    for o in obs:
        o.data.transform(o.matrix_world)
        o.parent = None
        o.matrix_world = Matrix.Identity(4)
    for o in list(obs):
        if len(o.data.polygons) <= 12:              # the site's own display cube
            obs.remove(o)
            bpy.data.objects.remove(o)
    for o in bpy.data.objects:
        o.select_set(o in obs)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    for o in list(bpy.data.objects):
        if o is not ob:
            bpy.data.objects.remove(o)
    return ob


def lay(ob, name, length, turn):
    """Long axis along X; the flat side down (a fish on its side) or the scan's own up kept (crabs, rays, prawns)."""
    P = points(ob)
    P = P - np.median(P, 0)
    if name in STANDS:
        w, V = np.linalg.eigh(np.cov(P[:, :2].T))
        a = V[:, 1]
        X, Z = np.array((a[0], a[1], 0)), np.array((0, 0, 1.0))
        if turn:
            Z = -Z
    else:
        w, V = np.linalg.eigh(np.cov(P.T))
        X, Z = V[:, 2], V[:, 0]
        if turn:
            Z = -Z
    Y = np.cross(Z, X)
    M = np.stack((X, Y, Z))
    Q = P @ M.T
    lo, hi = np.percentile(Q, .05, 0), np.percentile(Q, 99.95, 0)
    s = length / (hi[0] - lo[0])
    off = np.array((-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]))
    Q = ((Q + off) * s).astype(np.float32)
    ob.data.vertices.foreach_set("co", Q.ravel())
    ob.data.update()
    return (hi - lo) * s


def crumbs(ob):
    """Takes off the specks that float round a scan: they are its noise, not the fish."""
    me = ob.data
    E = np.empty(len(me.edges) * 2, np.int64)
    me.edges.foreach_get("vertices", E)
    E = E.reshape(-1, 2)
    lab = np.arange(len(me.vertices))
    while True:                                     # every vertex takes its neighbours' lowest number, then jumps to that one's
        low = lab.copy()
        np.minimum.at(low, E[:, 0], lab[E[:, 1]])
        np.minimum.at(low, E[:, 1], lab[E[:, 0]])
        low = low[low]
        if (low == lab).all():
            break
        lab = low
    n = np.bincount(lab, minlength=len(lab))[lab]
    gone = n < max(60, len(lab) // 400)
    if gone.any():
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="DESELECT")
        bpy.ops.object.mode_set(mode="OBJECT")
        me.vertices.foreach_set("select", gone)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.delete(type="VERT")
        bpy.ops.object.mode_set(mode="OBJECT")


def heal(col, nrm):
    """Where no ray met the scan the bake is black: those points take their neighbours' colour and a level surface."""
    a, b = (np.empty(SIZE * SIZE * 4, np.float32) for _ in range(2))
    col.pixels.foreach_get(a)
    nrm.pixels.foreach_get(b)
    a, b = a.reshape(SIZE, SIZE, 4), b.reshape(SIZE, SIZE, 4)
    bad = a[..., :3].max(2) < .012
    b[bad] = (.5, .5, 1, 1)
    part = float(bad.mean())
    while bad.any() and not bad.all():
        s, w = np.zeros_like(a[..., :3]), np.zeros((SIZE, SIZE, 1), np.float32)
        good = (~bad)[..., None].astype(np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            s += np.roll(a[..., :3] * good, (dy, dx), (0, 1))
            w += np.roll(good, (dy, dx), (0, 1))
        now = bad & (w[..., 0] > 0)
        a[now, :3] = s[now] / w[now]
        bad &= ~now
    a[..., 3] = 1
    col.pixels.foreach_set(a.ravel())
    nrm.pixels.foreach_set(b.ravel())
    return part


def main():
    src, out = sys.argv[1:3]
    for name in sys.argv[3:] or list(FISH):
        length, turn = FISH[name]
        hi = load(os.path.join(src, f"{name}.glb"))
        size = lay(hi, name, length, turn)
        for m in hi.data.materials:                 # the scans' colours alone, also of a scan saved as "unlit" (it would stand black); the fish gets a new, lit material below
            nt = m.node_tree
            pic = next((n for n in nt.nodes if n.type == "TEX_IMAGE"), None)
            end = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
            plain = nt.nodes.new("ShaderNodeBsdfDiffuse")
            if pic:
                nt.links.new(pic.outputs[0], plain.inputs[0])
            nt.links.new(plain.outputs[0], end.inputs[0])
        lo = hi.copy()
        lo.data = hi.data.copy()
        bpy.context.scene.collection.objects.link(lo)
        for o in bpy.data.objects:
            o.select_set(o is lo)
        bpy.context.view_layer.objects.active = lo
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.remove_doubles(threshold=length * 2e-4)
        bpy.ops.object.mode_set(mode="OBJECT")
        for most in (90000, TRIS):                  # a first cut, the specks off, then the real one
            d = lo.modifiers.new("d", "DECIMATE")
            d.ratio = min(1, most / max(1, sum(len(f.vertices) - 2 for f in lo.data.polygons)))
            bpy.ops.object.modifier_apply(modifier="d")
            if most != TRIS:
                crumbs(lo)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.delete_loose()
        bpy.ops.object.mode_set(mode="OBJECT")
        while lo.data.uv_layers:
            lo.data.uv_layers.remove(lo.data.uv_layers[0])
        lo.data.uv_layers.new(name="UVMap")
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(62), island_margin=.004)
        bpy.ops.object.mode_set(mode="OBJECT")
        lo.data.polygons.foreach_set("use_smooth", [True] * len(lo.data.polygons))
        lo.data.materials.clear()
        mat = bpy.data.materials.new(f"Fish_{name}")
        mat.use_nodes = True
        nt = mat.node_tree
        lo.data.materials.append(mat)
        lo.data.polygons.foreach_set("material_index", [0] * len(lo.data.polygons))
        lo.name = lo.data.name = f"Fish_{name}"
        col = bpy.data.images.new(f"Fish_{name}_BaseColor", SIZE, SIZE)
        nrm = bpy.data.images.new(f"Fish_{name}_Normal", SIZE, SIZE)
        nrm.colorspace_settings.name = "Non-Color"
        t = nt.nodes.new("ShaderNodeTexImage")
        n = nt.nodes.new("ShaderNodeTexImage")
        t.image, n.image = col, nrm
        sc = bpy.context.scene
        sc.render.engine = "CYCLES"
        sc.cycles.device, sc.cycles.samples = "CPU", 1
        b = sc.render.bake
        b.use_selected_to_active, b.margin = True, 8
        b.cage_extrusion, b.max_ray_distance = length * .03, length * .08
        b.use_pass_direct = b.use_pass_indirect = False
        hi.select_set(True)
        for img, kind in ((t, "DIFFUSE"), (n, "NORMAL")):
            nt.nodes.active = img
            bpy.ops.object.bake(type=kind)
        p = nt.nodes["Principled BSDF"]
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nt.links.new(t.outputs[0], p.inputs["Base Color"])
        nt.links.new(n.outputs[0], nm.inputs["Color"])
        nt.links.new(nm.outputs[0], p.inputs["Normal"])
        p.inputs["Roughness"].default_value = .34           # wet
        p.inputs["Metallic"].default_value = 0
        bpy.data.objects.remove(hi)
        folder = os.path.join(out, f"Fish_{name}")
        os.makedirs(folder, exist_ok=True)
        part = heal(col, nrm)
        for img in (col, nrm):
            img.pack()
        lo.select_set(True)
        bpy.ops.export_scene.gltf(filepath=f"{folder}/Fish_{name}.glb", export_format="GLB", export_yup=True)
        print("FISH", name, "size", [round(float(v), 3) for v in size], "tris", len(lo.data.polygons), "filled", round(part, 3), flush=True)


if __name__ == "__main__":
    main()
