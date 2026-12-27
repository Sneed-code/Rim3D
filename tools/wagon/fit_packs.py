"""Puts goods and harness on the animals of the wagons, each on its own body (docs/design/convoys.md "Models").

    blender -b --factory-startup -P tools/wagon/fit_packs.py -- <model> <WG_Textures folder> [--body FILE] [--out DIR] [--blend FILE]

For each of the model's `packs` in assets/animal_art.json: worn.py builds it on that animal's measured body, it gets the
animal's bones, and assets/raw/packs/<Model>_<Piece>.glb is written for the game's import (AnimalArt). What lies on the skin
has the skin's own weights, so it bends with the belly and the shoulders; what stands off it rides stiffly on the back.
Then every clip is played and whatever ends up inside the animal is counted; stiff things that touch are hung further out and
tried again. Runs on the PC as the art step `convoy-packs`, because that is where all the animals are.
"""
import json
import math
import os
import sys
import types

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import worn  # noqa: E402
import boatkit  # noqa: E402  (tools/boats, put on the path by wagon)

NEAR, FAR = .020, .046                              # metres off the skin: up to here it moves with the skin, from there on it is stiff
BAND = (.040, .110)                                 # the same for what is ahead of the girth: a breast band bridges hollows
CLIPS = ("Idle", "Walk", "Trot", "Gallop", "Buffalo_Idle", "Buffalo_Walk")
NOT_BODY = ["Eye", "Tongue", "Teeth", "Hair"]
FINE = ("WG_Canvas", "WG_Sack", "WG_Leather")       # these fill the screen; the rest get smaller pictures


def tack_module():
    """tools/animals/tack.py without its last line, which does its work as soon as it is read."""
    path = os.path.join(ROOT, "tools", "animals", "tack.py")
    with open(path, encoding="utf-8") as f:
        text = f.read().rstrip()
    if not text.endswith("\nmain()"):
        raise SystemExit("tools/animals/tack.py no longer ends by calling main()")
    m = types.ModuleType("tack")
    m.__file__ = path
    exec(compile(text[:-len("main()")], path, "exec"), m.__dict__)
    return m


def look(name, folder):
    """A material the glTF writer understands, from the wagons' shared pictures."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    side = 1024 if name in FINE else 512

    def picture(kind, plain):
        path = os.path.join(folder, f"T_{name}_{kind}.png")
        if not os.path.exists(path):
            return None
        img = bpy.data.images.load(path)
        if max(img.size) > side:
            img.scale(side, side)
        img.name = f"T_{name}_{kind}"
        img.colorspace_settings.name = "Non-Color" if plain else "sRGB"
        img.pack()
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = img
        return t
    colour, orm, normal = picture("BaseColor", False), picture("ORM", True), picture("Normal", True)
    if colour is None:
        raise SystemExit(f"{folder} has no pictures of {name}")
    nt.links.new(colour.outputs["Color"], bsdf.inputs["Base Color"])
    if orm:
        split = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(orm.outputs["Color"], split.inputs["Color"])
        nt.links.new(split.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(split.outputs["Blue"], bsdf.inputs["Metallic"])
    if normal:
        n = nt.nodes.new("ShaderNodeNormalMap")
        nt.links.new(normal.outputs["Color"], n.inputs["Color"])
        nt.links.new(n.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def build(name):
    """The piece as one object facing -Y, as the animals do."""
    old = set(bpy.data.objects)
    boatkit.PIECES[name][0]().build()
    obs = [o for o in bpy.data.objects if o not in old]
    if len(obs) != 1:
        raise SystemExit(f"{name} is not one object")
    obs[0].data.transform(Matrix.Rotation(math.radians(-90), 4, "Z") @ obs[0].matrix_world)
    obs[0].matrix_world = Matrix()
    return obs[0]


def weigh(body, ob, back):
    """Bones for every corner: the skin's own near the skin, the back's further off, evened out along each strap."""
    beast = body.beast
    front = body.saddle + .12 * body.span                             # ahead of this the shoulders move what they carry
    names = [b.name for b in beast.arm.data.bones]
    slot = {n: i for i, n in enumerate(names)}
    n = len(ob.data.vertices)
    w = np.zeros((n, len(names)), np.float32)
    for v in ob.data.vertices:
        d = beast.nearest(v.co)[3]
        near, far = BAND if ob.name.startswith("Harness") and -v.co.y > front else (NEAR, FAR)
        t = max(0.0, min(1.0, (d - near) / (far - near)))
        t = t * t * (3 - 2 * t)
        if t < 1:
            for g, x in beast.weights(v.co).items():
                w[v.index, slot[g]] += x * (1 - t)
        w[v.index, slot[back]] += t
    e = np.empty(len(ob.data.edges) * 2, np.int64)
    ob.data.edges.foreach_get("vertices", e)
    a, b = e.reshape(-1, 2).T
    count = np.bincount(np.r_[a, b], minlength=n)[:, None] + 1e-9
    for _ in range(4):
        s = np.zeros_like(w)
        np.add.at(s, a, w[b])
        np.add.at(s, b, w[a])
        w = .5 * w + .5 * s / count
    keep = np.argsort(-w, 1)[:, :4]                                   # four bones a corner, as the game draws them
    top = np.take_along_axis(w, keep, 1)
    top /= np.maximum(1e-9, top.sum(1, keepdims=True))
    w[:] = 0
    np.put_along_axis(w, keep, top, 1)
    return w, names


def inside(tree, q):
    """Is that place in the body: by the nearest skin, and by counting skins on the way out."""
    near, n, _, _ = tree.find_nearest(q)
    if (q - near).dot(n) >= 0:
        return False
    odd = 0
    for way in ((.31, .2, 1), (1, .13, .27), (-.9, .3, .4)):
        way, at, k = Vector(way).normalized(), q, 0
        while k < 40:
            h = tree.ray_cast(at, way)[0]
            if h is None:
                break
            k, at = k + 1, h + way * 1e-5
        odd += k % 2
    return odd >= 2


def steps(beast, top):
    """Moments of a walk for an animal that brings no clips (a dump from Unreal): its legs swung at the hip, two and two."""
    bones = beast.arm.data.bones
    foot = {b.name for b in bones if b.head_local.z < .30 * top and b.name not in beast.trunk}

    def legs(b):
        return b.name in foot or any(legs(c) for c in b.children)
    hips = [b for b in bones if b.name not in beast.trunk and b.parent and b.parent.name in beast.trunk and legs(b) and abs(b.head_local.x) > .08]
    v = np.ones((len(beast.verts), 4), np.float32)
    v[:, :3] = [tuple(q) for q in beast.verts]
    out = []
    for turn in (-20, -10, 10, 20) if hips else ():
        move = {b.name: Matrix() for b in bones}
        for h in hips:
            cross = (h.head_local.x > 0) == (h.head_local.y < sum(q.head_local.y for q in hips) / len(hips))
            m = Matrix.Translation(h.head_local) @ Matrix.Rotation(math.radians(turn if cross else -turn), 4, "X") @ Matrix.Translation(-h.head_local)
            for b in [h] + list(h.children_recursive):
                move[b.name] = m
        lift = {n: np.array(m, np.float32) for n, m in move.items()}
        now = [(sum(lift[g] * x for g, x in w.items()) @ q)[:3] if w else q[:3] for q, w in zip(v, beast.groups)]
        out.append((BVHTree.FromPolygons([Vector(q) for q in now], beast.faces), move))
    print(f"PACKS steps with {[h.name for h in hips]}")
    return out


def test(stances, ob, w, names):
    """Deepest place inside the animal of what lies on the skin and of what is stiff, and how far the straps stand off it, over all clips."""
    v = np.ones((len(ob.data.vertices), 4), np.float32)
    v[:, :3] = [tuple(q.co) for q in ob.data.vertices]
    step = max(1, len(v) // 4000)
    v, w = v[::step], w[::step]
    used = [i for i in range(len(names)) if w[:, i].max() > 0]
    home = stances[0][0]
    rest = np.array([home.find_nearest(Vector(q[:3]))[3] for q in v])
    soft, close = rest < NEAR, rest < .022
    deep, off = [0.0, 0.0], []
    where = [None, None]
    for tree, move in stances:
        p = sum(w[:, i:i + 1] * (v @ np.array(move[names[i]], np.float32).T) for i in used)[:, :3]
        gaps = []
        for i, q in enumerate(p):
            q = Vector(q)
            d = tree.find_nearest(q)[3]
            if close[i]:
                gaps.append(d)
            if .004 < d < .30 and d > deep[not soft[i]] and inside(tree, q):
                deep[not soft[i]] = d
                where[not soft[i]] = tuple(round(float(c), 2) for c in v[i, :3])
        off.append(np.percentile(gaps, 98) if gaps else 0.0)
    return deep, where, max(off)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    model, pictures = args[0], args[1]
    opt = {a: args[i + 1] for i, a in enumerate(args[:-1]) if a.startswith("--")}
    tack = tack_module()
    with open(os.path.join(ROOT, "assets", "animal_art.json"), encoding="utf-8") as f:
        entry = next(e for e in json.load(f)["imports"] if e["model"] == model)
    t = entry.get("tack", {})
    path = opt.get("--body") or os.path.join(ROOT, t.get("body") or entry["file"])
    beast = tack.Beast(path, t.get("skip") or NOT_BODY, None)
    body = worn.BODY = worn.Body(tack, beast, bool(t.get("overHair")))
    on = beast.weights(Vector((0, -body.mid, body.middle + body.reach(body.mid, 0))))
    back = max({g: x for g, x in on.items() if g in beast.trunk} or on, key=on.get)
    print(f"PACKS {model}: forelegs {body.fore:.2f}, hind legs {body.hind:.2f}, back {body.middle + body.reach(body.mid, 0):.2f} up, half {worn.hug(body.mid, 90, 0)[1]:.2f} wide, load size {body.size:.2f}, on bone {back}")
    stances = beast.stances(CLIPS, 8) if beast.arm.animation_data else steps(beast, body.middle + body.reach(body.mid, 0))
    rest = {b.name: Matrix() for b in beast.arm.data.bones}
    stances.insert(0, (beast.tree, rest))
    folder = opt.get("--out") or os.path.join(ROOT, "assets", "raw", "packs")
    os.makedirs(folder, exist_ok=True)
    made = []
    for name in entry["packs"]:
        body.out = 0.0
        for turn in range(4):
            ob = build(name)
            ob.name = ob.data.name = name
            w, names = weigh(body, ob, back)
            deep, where, off = test(stances, ob, w, names)
            print(f"PACKS {model} {name}, {len(stances)} stances: inside the animal {deep[0] * 1000:.0f} mm on the skin {where[0]}, {deep[1] * 1000:.0f} mm stiff {where[1]}; straps stand off at most {off * 1000:.0f} mm", flush=True)
            if deep[1] < .010 or turn == 3 or name == "Harness":
                break
            body.out += deep[1] + .008
            bpy.data.objects.remove(ob)
        if max(deep) > .015:
            print(f"PACKS WARNING: {model} {name} still cuts {max(deep) * 1000:.0f} mm into the animal")
        for n in names:
            ob.vertex_groups.new(name=n)
        for i, j in zip(*np.nonzero(w > 1e-4)):
            ob.vertex_groups[names[j]].add([int(i)], float(w[i, j]), "REPLACE")
        made.append(ob)
    for ob in made:                                                   # the kit's own materials are for its renders
        for s in ob.material_slots:
            plain = s.material.name.split(".")[0]
            new = bpy.data.materials.get("PK_" + plain)
            if not new:
                new = look(plain, pictures)
                new.name = "PK_" + plain
            s.material = new
        ob.parent = beast.arm
        ob.modifiers.new("Armature", "ARMATURE").object = beast.arm
    if "--blend" in opt:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(opt["--blend"]))
    for o in beast.meshes:
        bpy.data.objects.remove(o)
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    for b in beast.arm.pose.bones:
        b.matrix_basis = Matrix()
    for ob in made:
        for o in bpy.data.objects:
            o.select_set(o is ob or o is beast.arm)
        out = os.path.join(folder, f"{model}_{ob.name}.glb")
        bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_animations=False, export_yup=True,
                                  export_tangents=False, export_materials="EXPORT", export_image_format="JPEG", export_image_quality=90)
        print("PACKS wrote", out, os.path.getsize(out), "bytes", sum(len(q.vertices) - 2 for q in ob.data.polygons), "triangles", flush=True)


main()
