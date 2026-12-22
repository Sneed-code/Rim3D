"""Puts painted armour on the game's own body, poses it with real bone weights, and lights it at eye level.

blender -b --factory-startup -P dress.py -- <shots.json>
shots.json: {"body": body fbx, "skin": folder, "out": painted folder, "tex": scans, "sky": hdr, "shots": [{"file", "size", "samples", "cam", "at", "lens", "figures": [{"at", "yaw", "pose", "hold"}], "machines": [...]}]}
Kit axes everywhere: x forward, y left, z up.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

J = json.load(open(sys.argv[sys.argv.index("--") + 1])) if __name__ == "__main__" else {}  # rig.py fills it in itself
TURN = Matrix.Rotation(math.radians(-90), 4, "Z")  # kit frame to Blender's


def rot(ax, deg):
    """A turn about a kit axis, in Blender's frame."""
    v = TURN.to_3x3() @ Vector({"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[ax])
    return Matrix.Rotation(math.radians(deg), 4, v)


def poses(name):
    """World turns from the rest pose per bone, like the city's people. +y bends forward / swings down-back, x tips sideways (left down: -)."""
    d = {b: Matrix() for b in ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head")}
    for s, g in (("l", 1), ("r", -1)):
        d["thigh_" + s] = rot("x", g * 4)
        d["calf_" + s] = rot("x", g * 3)
        d["foot_" + s] = d["ball_" + s] = rot("z", g * 12)
        d["clavicle_" + s] = Matrix()
        d["upperarm_" + s] = rot("x", -g * 36)
        d["lowerarm_" + s] = rot("y", -8) @ rot("x", -g * 40)
        d["hand_" + s] = d["lowerarm_" + s]
    if name == "guard":  # right hand on the grounded rifle, left on the sabre's hilt
        d["head"] = rot("z", 9) @ rot("y", 3)
        d["upperarm_r"] = rot("y", -30) @ rot("x", 22)
        d["lowerarm_r"] = rot("z", 24) @ rot("y", -74) @ rot("x", 30)
        d["hand_r"] = d["lowerarm_r"]
        d["upperarm_l"] = rot("y", 6) @ rot("x", -22)
        d["lowerarm_l"] = rot("z", -34) @ rot("y", -34) @ rot("x", -34)
        d["hand_l"] = d["lowerarm_l"]
    if name == "aim":
        d["spine_02"] = d["spine_03"] = rot("z", -28)
    return d


def fingers(rig, curl):
    """Extra bend per finger joint, in each bone's own frame, towards the palm."""
    out = {}
    for s in "lr":
        c = curl.get(s, 14)
        for f in ("index", "middle", "ring", "pinky"):
            for i in (1, 2, 3):
                out[f"{f}_0{i}_{s}"] = c
        for i in (1, 2, 3):
            out[f"thumb_0{i}_{s}"] = c * .35
    return out


LONG = [1.0]  # and its longer arms
HAND = [1.0]  # a bulky suit's gauntlets
OFF = {}  # bones a bulky suit moves outward, in Blender's frame, metres


def SC(rig):
    return 1 / rig.matrix_world.to_scale().x


def apply_pose(rig, deltas, curl):
    w = rig.matrix_world.to_quaternion().to_matrix().to_4x4()
    wi = w.inverted()
    posed = {}
    fb = fingers(rig, curl)
    RW = rig.matrix_world
    for b in rig.data.bones:
        rest = b.matrix_local
        carried = posed[b.parent.name] @ b.parent.matrix_local.inverted() @ rest if b.parent else rest.copy()
        want = carried
        if b.name in deltas:
            want = wi @ deltas[b.name] @ w @ rest.to_quaternion().to_matrix().to_4x4()
            want.translation = carried.translation + wi.to_3x3() @ OFF.get(b.name, Vector()) * SC(rig)
            if b.name[:5] == "hand_":
                want = want @ Matrix.Scale(HAND[0], 4)
        elif b.name in fb:
            s = b.name[-1]
            idx, pk = rig.data.bones["index_01_" + s], rig.data.bones["pinky_01_" + s]
            axis = (idx.head_local - pk.head_local).normalized()  # across the knuckles; fingers close towards axis x reach on the right hand
            local = Matrix.Rotation(math.radians(fb[b.name]) * (1 if s == "r" else -1), 4, axis)
            chain = posed[b.parent.name] @ b.parent.matrix_local.inverted()
            r_ = chain.to_quaternion().to_matrix().to_4x4() @ local @ rest.to_quaternion().to_matrix().to_4x4()
            r_.translation = carried.translation
            want = r_ @ Matrix.Scale(HAND[0], 4)
        posed[b.name] = want
        rig.pose.bones[b.name].matrix_basis = carried.inverted() @ want


def reach(rig, d, s, grip, D, A, pole, palm=.035):
    """Bends one arm so that the middle of the palm is at grip, knuckles towards D, index side towards A (kit axes)."""
    q3 = rig.matrix_world.to_quaternion().to_matrix()
    B = rig.data.bones
    W = lambda n: rig.matrix_world @ B[n].head_local
    t = TURN.to_3x3()
    D, A, grip, pole = (t @ Vector(v) for v in (D, A, grip, pole))
    D.normalize()
    A = (A - D * A.dot(D)).normalized()
    d0 = (W("middle_01_" + s) - W("hand_" + s)).normalized()
    a0 = W("index_01_" + s) - W("pinky_01_" + s)
    a0 = (a0 - d0 * a0.dot(d0)).normalized()
    fr = lambda x, y: Matrix((x, y, x.cross(y))).transposed()
    H = fr(D, A) @ fr(d0, a0).transposed()
    pn = A.cross(D) * (1 if s == "r" else -1)
    wrist = grip - D * ((W("middle_01_" + s) - W("hand_" + s)).length * .85 * HAND[0]) - pn * palm * HAND[0]
    sh, l1, l2 = W("upperarm_" + s) + OFF.get("upperarm_" + s, Vector()), (W("lowerarm_" + s) - W("upperarm_" + s)), (W("hand_" + s) - W("lowerarm_" + s))
    v = wrist - sh
    L = min(v.length, (l1.length + l2.length) * .995)
    if v.length > L:
        print("REACH too far by", round(v.length - L, 3), flush=True)
    v.normalize()
    x = (L * L + l1.length ** 2 - l2.length ** 2) / (2 * L)
    pole = (pole - v * pole.dot(v)).normalized()
    el = sh + v * x + pole * math.sqrt(max(0, l1.length ** 2 - x * x))
    U = l1.rotation_difference(el - sh)
    n = sh + v * L - el
    F0 = l2.rotation_difference(n)
    Hq = H.to_quaternion()
    F1 = (Hq @ l2).rotation_difference(n) @ Hq
    F = F0.slerp(F1, .5)
    d["upperarm_" + s] = U.to_matrix().to_4x4()
    d["lowerarm_" + s] = F.to_matrix().to_4x4()
    d["hand_" + s] = H.to_4x4()


def load_body():
    bpy.ops.import_scene.fbx(filepath=J["body"])
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    keep = {}
    for o in list(bpy.data.objects):
        if o.type != "MESH":
            continue
        n = o.name
        if "anatomy_body" in n:
            keep["body"] = o
        elif n.startswith("Human.") and any(k in n for k in ("eyebrow", "eyelashes", "high-poly")):
            keep[n[6:]] = o
        else:
            bpy.data.objects.remove(o)
            continue
        if o.data.shape_keys:
            o.shape_key_clear()
    if LONG[0] != 1:  # the suit's own skeleton: elbows and wrists further out along the same limbs
        bpy.context.view_layer.objects.active = rig
        bpy.ops.object.mode_set(mode="EDIT")
        E = rig.data.edit_bones
        for s in "lr":
            U, L, H = (E[n + s].head.copy() for n in ("upperarm_", "lowerarm_", "hand_"))
            d1, d2 = (L - U) * (LONG[0] - 1), (H - U) * (LONG[0] - 1)
            hand = {E["hand_" + s]} | set(E["hand_" + s].children_recursive)
            for b in {E["lowerarm_" + s]} | set(E["lowerarm_" + s].children_recursive):
                b.use_connect = False
            for b in {E["lowerarm_" + s]} | set(E["lowerarm_" + s].children_recursive):
                d = d2 if b in hand else d1
                h, t = b.head + d, b.tail + d
                b.head, b.tail = h, t
        bpy.ops.object.mode_set(mode="OBJECT")
    return rig, keep


def img(path, data=False):
    i = bpy.data.images.load(path, check_existing=True)
    if data:
        i.colorspace_settings.name = "Non-Color"
    return i


def skin_material():
    m = bpy.data.materials.new("skin4k")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    for f, sock, data in (("skin_scan.png", "Base Color", 0), ("skin_scan_rough.png", "Roughness", 1)):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = img(os.path.join(J["skin"], f), data)
        nt.links.new(t.outputs[0], b.inputs[sock])
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = img(os.path.join(J["skin"], "skin_scan_normal.png"), True)
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs[0].default_value = .8
    nt.links.new(t.outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], b.inputs["Normal"])
    b.inputs["Subsurface Weight"].default_value = .12
    b.inputs["Subsurface Radius"].default_value = (.010, .004, .002)
    return m


def face_material(o, f, tint):
    """Brows, lashes and eyes: the picture's own see-through part, tinted where the game tints it."""
    m = bpy.data.materials.new(f)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = img(os.path.join(J["face"], f + ".png"))
    if tint:
        b.inputs["Base Color"].default_value = (*tint, 1)
    else:
        nt.links.new(t.outputs[0], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = .6 if tint else .12
    nt.links.new(t.outputs[1], b.inputs["Alpha"])
    o.data.materials.clear()
    o.data.materials.append(m)


def weights_from_body(o, npz, mode, k):
    """Bone weights for the parts that bend."""
    from scipy.spatial import cKDTree
    B = npz
    v = np.empty(len(o.data.vertices) * 3, np.float32)
    o.data.vertices.foreach_get("co", v)
    v = v.reshape(-1, 3)
    M = np.array(o.matrix_world)
    v = v @ M[:3, :3].T + M[:3, 3]
    p = np.stack([-v[:, 1], v[:, 0], v[:, 2]], 1)
    names = [str(b) for b in B["bones"]]
    w = np.zeros((len(p), len(names)), np.float32)
    ix = names.index
    if mode in ("skin", "legs"):
        d, i = cKDTree(B["v"]).query(p, k=6 if mode == "skin" else 40)
        q = 1 / (d + (1e-4 if mode == "skin" else .03))
        q /= q.sum(1, keepdims=True)
        w = np.einsum("ij,ijk->ik", q, B["w"][i])
    else:
        hip, knee = B["heads"][ix("thigh_l")][2], B["heads"][ix("calf_l")][2]
        z = p[:, 2]
        t = np.clip((hip + .04 - z) / (hip - knee), 0, 1)
        side = 1 / (1 + np.exp(-p[:, 1] * 22))
        legs = {"tabard": .30, "stole": .30}.get(mode, .45) * t
        up = np.clip((z - hip - .03) / .32, 0, 1)
        w[:, ix("spine_03")] = up
        w[:, ix("pelvis")] = 1 - up
        for b in ("spine_03", "pelvis"):
            w[:, ix(b)] *= 1 - legs
        w[:, ix("thigh_l")] = legs * side
        w[:, ix("thigh_r")] = legs * (1 - side)
    w[w < .01] = 0
    w /= w.sum(1, keepdims=True) + 1e-9
    for b in np.flatnonzero(w.max(0) > 0):
        g = o.vertex_groups.new(name=names[b])
        for i in np.flatnonzero(w[:, b]):
            g.add([int(i)], float(w[i, b]), "REPLACE")


INFO = {}


def part_info():
    """Which bone each part rides on, from the model's own script (without building it)."""
    import re
    t = open(os.path.join(HERE, "janissary.py")).read()
    for m in re.finditer(r'M\.(?:part|like)\("(\w+)",(.*)\)\n', t):
        a = m.group(2)
        g = lambda key: (re.search(key + r'="(\w+)"', a) or [None, None])[1]
        sh = re.search(r"share=([\d.]+)", a)
        INFO[m.group(1)] = dict(bone=g("bone"), bone2=g("bone2"), cloth=g("cloth"), skin="skin=1" in a, share=float(sh[1]) if sh else 0)


def wear(rig, npz, fit=None, lod=""):
    out = []
    for q in J.get("sets") or ("armour", "helmet"):
        f = os.path.join(J["out"], q)
        g = [x for x in os.listdir(f) if (x.endswith(lod + ".glb") if lod else x.endswith(".glb") and "_LOD" not in x)][0]
        PI = json.load(open(os.path.join(f, "parts.json"))) if os.path.exists(os.path.join(f, "parts.json")) else None
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(f, g))
        for o in set(bpy.data.objects) - before:
            if o.type != "MESH":
                continue
            n = o.name.split(".")[0]
            i = dict(bone=None, bone2=None, cloth=None, skin=0, share=0)
            i.update(PI["parts"][n] if PI else INFO[n])
            wm = o.matrix_world.copy()
            o.parent = None
            o.data.transform(wm)
            o.matrix_world = Matrix()
            if fit and n in fit.PARTS:
                T3 = np.array(TURN.to_3x3())
                v = np.empty(len(o.data.vertices) * 3)
                o.data.vertices.foreach_get("co", v)
                o.data.vertices.foreach_set("co", (fit.womens(v.reshape(-1, 3) @ T3) @ T3.T).ravel())
                o.data.update()
            if i["cloth"] or i["skin"]:
                weights_from_body(o, npz, i["cloth"] or "skin", 1)
            else:
                al = range(len(o.data.vertices))
                o.vertex_groups.new(name=i["bone"]).add(al, 1 - i["share"], "REPLACE")
                if i["bone2"]:
                    o.vertex_groups.new(name=i["bone2"]).add(al, i["share"], "REPLACE")
            o.data.transform(rig.matrix_world.inverted())
            o.parent = rig
            o.modifiers.new("a", "ARMATURE").object = rig
            out.append(o)
    return out


def bake(objs, M):
    """The posed figure as plain meshes, moved into place."""
    dg = bpy.context.evaluated_depsgraph_get()
    out = []
    for o in objs:
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        me.transform(M @ o.matrix_world)
        n = bpy.data.objects.new("f_" + o.name, me)
        bpy.context.scene.collection.objects.link(n)
        out.append(n)
    return out


def item(name, M):
    f = os.path.join(J["out"], name)
    g = [x for x in os.listdir(f) if x.endswith(".glb") and "_LOD" not in x][0]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(f, g))
    for o in set(bpy.data.objects) - before:
        if o.type == "MESH":
            w = o.matrix_world.copy()
            o.parent = None
            o.matrix_world = M @ w
    return M


def frame_from(p, fwd, up):
    """A placement for an item: its x along fwd, its z towards up (kit axes in, Blender matrix out)."""
    f = Vector(fwd).normalized()
    u = Vector(up)
    u = (u - f * u.dot(f)).normalized()
    l = u.cross(f)
    K = Matrix(((f.x, l.x, u.x, p[0]), (f.y, l.y, u.y, p[1]), (f.z, l.z, u.z, p[2]), (0, 0, 0, 1)))
    return TURN @ K @ TURN.inverted()


def stretch_points(npz):
    """The body's own points moved with the longer arms, so that weights are read from the suit's skeleton."""
    if LONG[0] != 1:
        nm, H_ = [str(x) for x in npz["bones"]], npz["heads"]
        ch = lambda i, t: i == t or (int(npz["parents"][i]) not in (-1, i) and ch(int(npz["parents"][i]), t))
        npz["v"] = npz["v"].astype(np.float32).copy()
        for s in "lr":
            U, L, W = (nm.index(n + s) for n in ("upperarm_", "lowerarm_", "hand_"))
            for i in range(len(nm)):
                if ch(i, L):
                    npz["v"] += npz["w"][:, i:i + 1] * (H_[W if ch(i, W) else L] - H_[U]) * (LONG[0] - 1)


def figure(q):
    if q.get("suit"):
        J["sets"] = [f"{q['suit']}_{x}" for x in ("helmet" + q.get("head", ""), "torso", "limbs", "cloth") if os.path.isdir(os.path.join(J["out"], f"{q['suit']}_{x}"))]
        W_ = json.load(open(os.path.join(J["out"], J["sets"][1], "parts.json")))["worn"]
        for s, g in (("l", 1), ("r", -1)):
            OFF["upperarm_" + s] = TURN.to_3x3() @ Vector((0, g * W_["arm"], 0))
            OFF["thigh_" + s] = TURN.to_3x3() @ Vector((0, g * W_["leg"], 0))
        HAND[0] = W_["hand"]
        LONG[0] = W_["long"]
        q["_scale"], q["_sole"] = W_["scale"] * (__import__("womens_fit").HEIGHT if q.get("fit") else 1), W_["sole"]
    rig, parts = load_body()
    npz = dict(np.load(J["npz"]))
    stretch_points(npz)
    skin = skin_material()
    b = parts["body"]
    b.data.materials.clear()
    b.data.materials.append(skin)
    b.data.polygons.foreach_set("material_index", [0] * len(b.data.polygons))
    for k, tint in (("eyebrow002", (.012, .009, .007)), ("eyelashes01", (.006, .005, .004)), ("high-poly", None)):
        o = parts.get(k)
        if o:
            face_material(o, k if tint else "brown_eye", tint)
            o.data.polygons.foreach_set("material_index", [0] * len(o.data.polygons))
    # only the head shows
    import bmesh
    names = [str(x) for x in npz["bones"]]
    keep = {i for i, n in enumerate(names) if n in ("head", "neck_01")}
    main = npz["w"].argmax(1)
    bm = bmesh.new()
    bm.from_mesh(b.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not any(main[v.index] in keep for v in f.verts)], context="FACES")
    bm.to_mesh(b.data)
    bm.free()
    gear = wear(rig, npz, __import__("womens_fit") if q.get("fit") else None)
    d = poses(q.get("pose", "stand"))
    held = []
    if q.get("hold"):  # both hands on a gun: where the trigger hand is, which way it points, what the other hand takes
        h = q["hold"]
        f_, u_ = Vector(h["dir"]).normalized(), Vector(h.get("up", (0, 0, 1)))
        u_ = (u_ - f_ * u_.dot(f_)).normalized()
        l_ = u_.cross(f_)
        at = Vector(h["at"])
        k_ = h.get("size", 1)
        held.append((h["item"], frame_from(at, f_, u_) @ Matrix.Scale(k_, 4)))
        v3 = lambda v: f_ * v[0] + l_ * v[1] + u_ * v[2]
        for s, k in (("r", h["r"]), ("l", h["l"])):  # palm place, knuckles, index side, in the gun's own axes
            reach(rig, d, s, at + v3(k["at"]) * k_, v3(k["d"]), v3(k["a"]), k.get("pole", (-.5, -.8 if s == "r" else .8, -.5)), k.get("palm", .035))
    for h in q.get("hands", []):  # one thing in one hand: a sword, a shield, a pistol
        f_, u_ = Vector(h["dir"]).normalized(), Vector(h.get("up", (0, 0, 1)))
        u_ = (u_ - f_ * u_.dot(f_)).normalized()
        l_, k_, s = u_.cross(f_), h.get("size", 1), h["hand"]
        v3 = lambda v: f_ * v[0] + l_ * v[1] + u_ * v[2]
        grip = Vector(h["at"])  # where the palm is; "grip" says which spot of the thing it closes on
        held.append((h["item"], frame_from(grip - v3(h.get("grip", (0, 0, 0))) * k_, f_, u_) @ Matrix.Scale(k_, 4)))
        reach(rig, d, s, grip, v3(h["d"]), v3(h["a"]), h.get("pole", (-.5, -.8 if s == "r" else .8, -.5)), h.get("palm", .035))
    if q.get("rifle") == "ground":  # on its butt by the right foot, muzzle up, the hand round the fore-end
        foot = Vector((.17, -.43, 0))
        up = Vector((.02, -.05, 1)).normalized()
        reach(rig, d, "r", foot + up * q.get("height", 1.08), (.86, .42, -.10), up, (-.35, -.8, -.4))
        held.append(("LongRifle", frame_from(foot + up * .418, up, (-.55, -.85, 0))))
    if q.get("sabre") == "belt":  # hilt forward, the palm resting on the pommel
        p, f = Vector(q.get("hip", (.150, .235, .985))), Vector(q.get("hang", (-.70, .12, -.70))).normalized()
        m = frame_from(p, f, (.70, .10, -.70))
        D = Vector((.45, -.60, -.45))
        D = (D - f * D.dot(f)).normalized()
        if q.get("rest", 1):
            reach(rig, d, "l", p - f * .075, D, f.cross(D), (-.5, .85, -.1), .022)
        held += [(n, m) for n in q.get("side", ("Scabbard", "Kilij"))]
    apply_pose(rig, d, q.get("curl", {}))
    bpy.context.view_layer.update()
    P = Matrix.Translation(TURN @ Vector(q.get("at", (0, 0, 0)))) @ Matrix.Rotation(math.radians(q.get("yaw", 0)), 4, "Z")
    P = P @ Matrix.Translation((0, 0, q.get("_sole", .010) * q.get("_scale", 1))) @ Matrix.Scale(q.get("_scale", 1), 4)
    for n, m in held:
        item(n, P @ m)
    if q.get("suit"):
        parts = {"body": b}
        b.hide_render = True
    hide = [o for o in bpy.data.objects if o.parent == rig]
    bake(([b] if not q.get("suit") else []) + [o for k, o in parts.items() if k != "body"] + gear, P)
    for o in hide + [rig]:
        bpy.data.objects.remove(o)
    print("DRESSED", {n: tuple(round(c, 3) for c in bone_) for n, bone_ in ()}, flush=True)


def main():
    part_info()
    sys.argv = ["x", "--", J["_look"]] if "_look" in J else sys.argv
    for S in J["shots"]:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sc = bpy.context.scene
        for q in S.get("figures", []):
            figure(q)
        for q in S.get("machines", []):
            f = os.path.join(J["out"], q["name"])
            g = [x for x in os.listdir(f) if x.endswith(".glb") and "_LOD" not in x][0]
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=os.path.join(f, g))
            M = Matrix.Translation(TURN @ Vector(q["at"])) @ Matrix.Rotation(math.radians(q.get("yaw", 0)), 4, "Z") @ rot("x", q.get("roll", 0))
            new = [o for o in bpy.data.objects if o not in before]
            for o in new:
                n = o.name.split(".")[0]
                if n in q.get("hide", []) or (n[:5] == "Track" and n[-1] != "0"):
                    o.hide_render = True
                if n in q.get("turn", {}):
                    ax, deg = q["turn"][n]
                    o.matrix_basis = o.matrix_basis @ rot(ax, deg)
            e = bpy.data.objects.new("m", None)
            sc.collection.objects.link(e)
            for o in new:
                if o.parent is None:
                    o.parent = e
            e.matrix_world = M
        setting(S)
        sc.render.filepath = S["file"]
        bpy.ops.render.render(write_still=True)
        print("SHOT", S["file"], flush=True)


def plane(asset, tile, size, m):
    bpy.ops.mesh.primitive_plane_add(size=size)
    o = bpy.context.object
    o.matrix_world = m
    mt = bpy.data.materials.new(asset)
    mt.use_nodes = True
    nt = mt.node_tree
    b = nt.nodes["Principled BSDF"]
    tc, mp = nt.nodes.new("ShaderNodeTexCoord"), nt.nodes.new("ShaderNodeMapping")
    nt.links.new(tc.outputs["Object"], mp.inputs[0])
    mp.inputs["Scale"].default_value = (1 / tile,) * 3
    f = f"{J['tex']}/{asset}/{asset}_2K-JPG_"
    for kind, sock, data in (("Color", "Base Color", 0), ("Roughness", "Roughness", 1), ("NormalGL", None, 1)):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = img(f + kind + ".jpg", data)
        nt.links.new(mp.outputs[0], t.inputs[0])
        if sock == "Roughness":  # damp stone, like the square at night
            r = nt.nodes.new("ShaderNodeMapRange")
            r.inputs[3].default_value, r.inputs[4].default_value = .12, .75
            nt.links.new(t.outputs[0], r.inputs[0])
            nt.links.new(r.outputs[0], b.inputs[sock])
        elif sock:
            nt.links.new(t.outputs[0], b.inputs[sock])
        else:
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nt.links.new(t.outputs[0], nm.inputs["Color"])
            nt.links.new(nm.outputs[0], b.inputs["Normal"])
    o.data.materials.append(mt)


def studio(S):
    """The pictures' own pale room: a grey sweep, one big soft key, a cool rim."""
    sc = bpy.context.scene
    m = bpy.data.materials.new("sweep")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.56, .56, .55, 1)
    m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .75
    pr = [(6 , 0)] + [(-3 - 2.2 * math.sin(a), 2.2 - 2.2 * math.cos(a)) for a in np.linspace(0, math.pi / 2, 14)] + [(-5.2, 9)]
    v = [tuple(TURN @ Vector((x, y, z))) for x, z in pr for y in (-14, 14)]
    me = bpy.data.meshes.new("s")
    me.from_pydata(v, [], [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(len(pr) - 1)])
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.materials.append(m)
    sc.collection.objects.link(bpy.data.objects.new("s", me))
    S["floor"] = False


def setting(S):
    sc = bpy.context.scene
    if S.get("studio"):
        studio(S)
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(S.get("sky", J["sky"]))
    mp, tc = nt.nodes.new("ShaderNodeMapping"), nt.nodes.new("ShaderNodeTexCoord")
    nt.links.new(tc.outputs["Generated"], mp.inputs[0])
    mp.inputs["Rotation"].default_value[2] = math.radians(S.get("skyturn", 0))
    nt.links.new(mp.outputs[0], env.inputs[0])
    if S.get("studio"):
        bw = nt.nodes.new("ShaderNodeRGBToBW")  # neutral light: the room must not tint the paint
        nt.links.new(env.outputs[0], bw.inputs[0])
        nt.links.new(bw.outputs[0], nt.nodes["Background"].inputs[0])
    else:
        nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = S.get("skypower", 1.0)
    if S.get("floor", True):
        plane(S.get("ground", "PavingStones128"), S.get("paving", 2.0), 60, Matrix())
    for L in S.get("lamps", []):
        d = bpy.data.lights.new("l", "AREA")
        d.energy, d.size, d.color = L["power"], L.get("size", .5), L.get("color", (1, .85, .68))
        o = bpy.data.objects.new("l", d)
        o.location = TURN @ Vector(L["at"])
        o.rotation_euler = (o.location - TURN @ Vector(L.get("to", (0, 0, 1.2)))).to_track_quat("Z", "Y").to_euler()
        o.visible_camera = False
        sc.collection.objects.link(o)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = S.get("lens", 50)
    cam.location = TURN @ Vector(S["cam"])
    at = TURN @ Vector(S["at"])
    cam.rotation_euler = (cam.location - at).to_track_quat("Z", "Y").to_euler()
    if "fstop" in S:
        cam.data.dof.use_dof = True
        cam.data.dof.focus_distance = (cam.location - at).length
        cam.data.dof.aperture_fstop = S["fstop"]
    sc.render.engine = "CYCLES"
    sc.cycles.samples = S.get("samples", 48)
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 5
    sc.render.resolution_x, sc.render.resolution_y = S["size"]
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = S.get("exposure", 0)
    sc.render.image_settings.file_format = "JPEG"
    sc.render.image_settings.quality = 93


if __name__ == "__main__":
    main()
