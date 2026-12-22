"""Crowd stand-ins: the game's own bodies and clothes, posed from the project's mocap clips, one object per figure.

    python3 people.py --bodies .../Saved/MakeHuman --poses DIR --out DIR --part 0/3

--poses holds the clip frames as JSON (world matrices of the clip skeleton, see extract_poses in README.md).
In the game these places are taken by live pawns; this only fills preview pictures.
"""
import argparse
import json
import math
import os
import random

import bpy
import mathutils
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

MAP = {"pelvis": "Hips", "spine_01": "Spine", "spine_02": "Spine1", "spine_03": "Spine2", "neck_01": "Neck", "head": "Head"}
for s, S in (("l", "Left"), ("r", "Right")):
    MAP.update({"clavicle_" + s: S + "Shoulder", "upperarm_" + s: S + "Arm", "lowerarm_" + s: S + "ForeArm", "hand_" + s: S + "Hand",
                "thigh_" + s: S + "UpLeg", "calf_" + s: S + "Leg", "foot_" + s: S + "Foot", "ball_" + s: S + "ToeBase"})
    for f in ("index", "middle", "ring", "pinky", "thumb"):
        for i in (1, 2, 3):
            MAP["%s_0%d_%s" % (f, i, s)] = "%sHand%s%d" % (S, f.capitalize(), i)

HAIR = {"F": ["afro01", "bob02", "braid01", "long01", "ponytail01", "short02"], "M": ["short04", "short_messy"]}
TOPS = {"F": ["Tank", "Tank", "TeeTucked", "Blouse"], "M": ["Tank", "TeeCrude", "ShirtUntucked", "ShirtUntucked", "TeeCrude", "VikingTunic"]}
HATS = {"F": ["FishingHat"], "M": ["FishingHat", "FlatCap"]}

# action, clip, which of the eight sampled frames
POSES = [("walk", None, i) for i in range(4)] * 7 + [
    ("chat", "PairChitchat", 1), ("chat", "PairChitchat", 5), ("chat", "PairChitchatPartner", 2), ("chat", "PairArgument", 4), ("chat", "PairChitchatPartner", 6),
    ("stand", "PairChitchat", 3), ("stand", "InspectWork", 2), ("stand", "PairChitchatPartner", 4),
    ("browse", "InspectWork", 1), ("browse", "InspectWork", 5), ("browse", "ButcherTable", 1), ("browse", "CommsConsole", 3),
    ("vendor", "ButcherTable", 3), ("vendor", "CommsConsole", 5), ("vendor", "HoldUpCloth", 4), ("vendor", "ButcherTable", 6),
    ("cook", "CookStove", 2), ("cook", "CookStove", 5), ("cook", "CookStove", 6),
    ("sit", "EatAtTable", 2), ("sit", "EatAtTable", 5), ("sit", "SitToEat", 6), ("sit", "EatAtTable", 7), ("sit", "SitToEat", 4),
    ("lean", "CommsConsole", 1), ("lean", "CommsConsole", 6), ("lean", "ButcherTable", 4), ("lean", "PairChitchat", 7)]


def rx(deg):
    return Matrix.Rotation(math.radians(deg), 4, "X")


def ry(deg):
    return Matrix.Rotation(math.radians(deg), 4, "Y")


def walk_deltas(phase, r):
    """World-space turns from the rest pose for one of four walking moments (facing -Y, forward swing is negative X)."""
    flip = phase >= 2
    lead, trail = ("l", "r") if not flip else ("r", "l")
    d = {}
    stride = r.uniform(.85, 1.1)
    if phase % 2 == 0:  # heel down, other foot pushing off
        legs = {lead: (-26 * stride, 4, 12), trail: (19 * stride, 14, -22)}
        swing = 24
    else:  # passing
        legs = {lead: (3, 6, 0), trail: (-14, 52, 8)}
        swing = 6
    lean = rx(4)
    d["pelvis"] = lean
    for s, (thigh, knee, foot) in legs.items():
        close = ry(4.5 if s == "l" else -4.5)  # the resting body stands with its legs apart
        d["thigh_" + s] = rx(thigh) @ close
        d["calf_" + s] = rx(thigh + knee) @ close
        d["foot_" + s] = rx((thigh + knee) * .35 - foot * .6)
        d["ball_" + s] = d["foot_" + s]
    for s, sg in (("l", 1), ("r", -1)):
        a = (swing if s == lead else -swing) * r.uniform(.7, 1.1)
        hang = ry(sg * r.uniform(38, 43))
        d["clavicle_" + s] = lean
        d["upperarm_" + s] = rx(a) @ hang
        d["lowerarm_" + s] = rx(a * .6 - r.uniform(5, 16)) @ hang
        d["hand_" + s] = d["lowerarm_" + s]
    for b in ("spine_01", "spine_02", "spine_03"):
        d[b] = lean
    d["neck_01"] = rx(2)
    d["head"] = Matrix.Rotation(math.radians(r.uniform(-22, 22)), 4, "Z") @ rx(r.uniform(-2, 10))
    return d


def clip_deltas(clip, index, folder):
    d = json.load(open(os.path.join(folder, clip + ".json")))
    frame = list(d["frames"].values())[index]
    mat = lambda v: Matrix([v[i * 4:i * 4 + 4] for i in range(4)])
    out = {}
    for bone, src in MAP.items():
        a, b = mat(frame[src]).to_quaternion(), mat(d["rest"][src]).to_quaternion()
        out[bone] = (a @ b.inverted()).to_matrix().to_4x4()
    return out


def apply_pose(rig, deltas):
    """Turns world deltas into bone channels; bones without one just follow their parent."""
    w = rig.matrix_world.to_quaternion().to_matrix().to_4x4()
    wi = w.inverted()
    posed = {}
    for b in rig.data.bones:  # parents first
        rest = b.matrix_local
        carried = posed[b.parent.name] @ b.parent.matrix_local.inverted() @ rest if b.parent else rest.copy()
        if b.name in deltas:
            want = (wi @ deltas[b.name] @ w @ rest.to_quaternion().to_matrix().to_4x4())
            want.translation = carried.translation
        else:
            want = carried
        posed[b.name] = want
        rig.pose.bones[b.name].matrix_basis = carried.inverted() @ want


def sarong(body, rig, r, bottom):
    """A wrapped cloth from hip to shin, cut around the resting body and hung from pelvis and thighs."""
    me = body.data
    pts = [body.matrix_world @ v.co for v in me.vertices]
    top = .93
    n, rows = 56, 26
    verts, faces = [], []
    for j in range(rows + 1):
        z = top + (bottom - top) * j / rows
        near = [p for p in pts if abs(p.z - max(z, .5)) < .025 and abs(p.x) < .26]
        cy = sum(p.y for p in near) / len(near)
        for i in range(n):
            a = 2 * math.pi * i / n
            u = Vector((math.cos(a), math.sin(a)))
            reach = max(p.x * u.x + (p.y - cy) * u.y for p in near)
            t = j / rows
            reach += .02 + .035 * t + (.008 + .022 * t) * math.sin(a * 9 + t * 2) + .008 * t * math.sin(a * 23)
            verts.append((u.x * reach, cy + u.y * reach * 1.0, z + .012 * math.sin(a * 3)))
    for j in range(rows):
        for i in range(n):
            k = (i + 1) % n
            faces.append((j * n + i, j * n + k, (j + 1) * n + k, (j + 1) * n + i))
    m = bpy.data.meshes.new("sarong")
    m.from_pydata([rig.matrix_world.inverted() @ Vector(v) for v in verts], [], faces)
    m.polygons.foreach_set("use_smooth", [True] * len(faces))
    uv = m.uv_layers.new(name="UVMap")
    for li, l in enumerate(m.loops):
        uv.data[li].uv = ((l.vertex_index % n) / n, l.vertex_index // n / rows)
    ob = bpy.data.objects.new("sarong", m)
    bpy.context.scene.collection.objects.link(ob)
    ob.parent = rig
    groups = {g: ob.vertex_groups.new(name=g) for g in ("pelvis", "thigh_l", "thigh_r", "calf_l", "calf_r")}
    for i, v in enumerate(verts):
        t = (i // n) / rows
        side = 1 / (1 + math.exp(-v[0] * 26))
        legs = min(1, t * 2.4) * .92
        calf = legs * max(0, (.62 - v[2]) / .5) * .55
        groups["pelvis"].add([i], 1 - legs, "REPLACE")
        for s, k in (("l", side), ("r", 1 - side)):
            groups["thigh_" + s].add([i], (legs - calf) * k, "REPLACE")
            groups["calf_" + s].add([i], calf * k, "REPLACE")
    mod = ob.modifiers.new("a", "ARMATURE")
    mod.object = rig
    return ob


def cut_below(ob, height):
    """Trousers into shorts: everything under this height goes."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    w = ob.matrix_world
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=w.inverted() @ Vector((0, 0, height)),
                           plane_no=(w.to_3x3().transposed() @ Vector((0, 0, 1))).normalized(), clear_inner=True)
    bm.to_mesh(ob.data)
    bm.free()


def sandals(body, rig):
    """Soles cut to the resting feet, with a strap over the toes and one round the instep."""
    hull2 = mathutils.geometry.convex_hull_2d
    pts = [body.matrix_world @ v.co for v in body.data.vertices]
    verts, faces, bones = [], [], []
    for s, side in (("l", 1), ("r", -1)):
        foot = [p for p in pts if p.z < .13 and p.x * side > 0]
        floor = min(p.z for p in foot)
        flat = [(p.x, p.y) for p in foot if p.z < floor + .035]
        ring = [flat[k] for k in hull2(flat)]
        mid = Vector((sum(p[0] for p in ring) / len(ring), sum(p[1] for p in ring) / len(ring)))
        ring = [mid + (Vector(p) - mid) * 1.05 for p in ring]
        toe, heel = min(p.y for p in ring), max(p.y for p in ring)
        ball = toe + (heel - toe) * .33
        base, n = len(verts), len(ring)
        for z in (floor - .022, floor + .003):
            verts += [(p.x, p.y, z) for p in ring]
        bones += [("ball_" if p.y < ball else "foot_") + s for p in ring] * 2
        faces += [[base + n + k for k in range(n)], [base + k for k in reversed(range(n))]]
        faces += [[base + k, base + (k + 1) % n, base + n + (k + 1) % n, base + n + k] for k in range(n)]
        for share, bone in ((.27, "ball_"), (.5, "foot_"), (.62, "foot_")):
            y = toe + (heel - toe) * share
            near = [(p.x, p.z) for p in foot if abs(p.y - y) < .012]
            if len(near) < 6:
                continue
            band = [Vector(near[k]) for k in hull2(near)]
            c = sum(band, Vector((0, 0))) / len(band)
            band = [c + (p - c) * 1.0 + (p - c).normalized() * .005 for p in band]
            base, n = len(verts), len(band)
            for dy in (-.013, .013):
                verts += [(p.x, y + dy, p.y) for p in band]
            bones += [bone + s] * (2 * n)
            faces += [[base + k, base + (k + 1) % n, base + n + (k + 1) % n, base + n + k] for k in range(n)]
    m = bpy.data.meshes.new("sandals")
    m.from_pydata([rig.matrix_world.inverted() @ Vector(v) for v in verts], [], faces)
    m.uv_layers.new(name="UVMap")
    ob = bpy.data.objects.new("sandals", m)
    bpy.context.scene.collection.objects.link(ob)
    ob.parent = rig
    m.materials.append(bpy.data.materials.get("P_SANDAL") or bpy.data.materials.new("P_SANDAL"))
    for i, name in enumerate(bones):
        (ob.vertex_groups.get(name) or ob.vertex_groups.new(name=name)).add([i], 1.0, "REPLACE")
    ob.modifiers.new("a", "ARMATURE").object = rig
    return ob


def tidy(ob, material):
    if ob.data.shape_keys:
        ob.shape_key_clear()
    ob.data.materials.clear()
    ob.data.materials.append(bpy.data.materials.get(material) or bpy.data.materials.new(material))
    ob.data.polygons.foreach_set("material_index", [0] * len(ob.data.polygons))
    for u in ob.data.uv_layers[:1]:
        u.name = "UVMap"


def hide_under(body, covers, waist):
    """Drops skin that clothes cover, so nothing pokes through once posed."""
    bvhs = []
    for c in covers:
        me = c.data
        bvhs.append(BVHTree.FromPolygons([c.matrix_world @ v.co for v in me.vertices], [tuple(p.vertices) for p in me.polygons]))
    w = body.matrix_world
    rot = w.to_quaternion()
    hidden = []
    for v in body.data.vertices:
        o, nrm = w @ v.co, rot @ v.normal
        hidden.append(any(b.ray_cast(o - nrm * .004, nrm, .07)[0] is not None for b in bvhs))
    for v in body.data.vertices:  # under trousers or a wrap nothing shows at all
        c = w @ v.co
        if abs(c.x) < .27 and waist[0] < c.z < waist[1]:
            hidden[v.index] = True
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(hidden[v.index] for v in f.verts)], context="FACES")
    bm.to_mesh(body.data)
    bm.free()


def load_gender(root, g):
    folder = os.path.join(root, "Creator" + {"F": "Female", "M": "Male"}[g])
    bpy.ops.import_scene.fbx(filepath=os.path.join(folder, os.path.basename(folder) + ".fbx"))
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    parts = {}
    for o in list(bpy.data.objects):
        if o.type != "MESH":
            continue
        n = o.name
        if "anatomy_body" in n or n.endswith("_body"):
            parts["body"] = o
        elif n.startswith("Human."):
            parts[n[6:]] = o
        elif g == "F" and n in ("Jewel_EarringL", "Jewel_EarringR"):
            parts[n] = o
        else:
            bpy.data.objects.remove(o)
    for garment in sorted(os.listdir(os.path.join(folder, "Garments"))):
        path = os.path.join(folder, "Garments", garment, garment + ".fbx")
        if not os.path.exists(path):
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=path)
        for o in set(bpy.data.objects) - before:
            if o.type == "MESH":
                parts["G_" + garment] = o
                keep = o.matrix_world.copy()
                for m in o.modifiers:
                    if m.type == "ARMATURE":
                        m.object = rig
                o.parent = rig
                o.matrix_world = keep
        for o in set(bpy.data.objects) - before:
            if o.type == "ARMATURE":
                bpy.data.objects.remove(o)
    return rig, parts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bodies", required=True)
    ap.add_argument("--poses", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--part", default="0/1")
    a = ap.parse_args()
    part, parts_n = (int(v) for v in a.part.split("/"))
    todo = [(i, "FM"[(i + i // 4) % 2]) for i in range(len(POSES)) if i % parts_n == part]
    for g in "FM":
        mine = [i for i, q in todo if q == g]
        if not mine:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        rig, parts = load_gender(a.bodies, g)
        for o in parts.values():
            if o.data.shape_keys:
                o.shape_key_clear()
        for i in mine:
            action, clip, frame = POSES[i]
            r = random.Random(i * 31 + 7)
            hair = [k for k in parts if any(k.startswith(h) for h in HAIR[g])]
            hat = r.random() < .16
            wrap = g == "F" and r.random() < .7
            shorts = not wrap and r.random() < .6
            knee = r.uniform(.44, .54)
            wear = ["G_" + r.choice([t for t in TOPS[g] if not (wrap and t == "VikingTunic")])]
            hem = r.choice((.3, .38, .5))
            if not wrap:
                wear.append("G_" + r.choice(["PantsCargo", "PantsWool"]))
            use = ["body", r.choice(hair)] + [k for k in parts if k.startswith(("eyebrow", "eyelashes", "high-poly", "teeth", "Jewel"))] + wear
            if hat:
                use.append("G_" + r.choice(HATS[g]))
            figure = []
            for k in use:
                o = parts[k].copy()
                o.data = parts[k].data.copy()
                bpy.context.scene.collection.objects.link(o)
                mat = ("P_SKIN_" + g if k == "body" else "P_EYE" if k == "high-poly" else "P_TEETH" if k.startswith("teeth") else "P_GOLD" if k.startswith("Jewel")
                       else "P_%s_%s" % (g, k) if k.startswith("G_") else "P_LASH" if k.startswith("eye") else "P_HAIR_" + k)
                tidy(o, mat)
                figure.append(o)
            bpy.context.view_layer.update()
            if shorts:
                cut_below(next(o for o, k in zip(figure, use) if k.startswith("G_Pants")), knee)
            clothes = [o for o, k in zip(figure, use) if k.startswith("G_") and "Hat" not in k and "Cap" not in k]
            if wrap:
                s = sarong(figure[0], rig, r, hem)
                s.data.materials.append(bpy.data.materials.get("P_WRAP") or bpy.data.materials.new("P_WRAP"))
                figure.append(s)
                bpy.context.view_layer.update()
                clothes.append(s)
            hide_under(figure[0], clothes, (hem + .1, .9) if wrap else (knee + .04 if shorts else .16, .93))
            if r.random() < .9:
                figure.append(sandals(parts["body"], rig))
                bpy.context.view_layer.update()
            deltas = walk_deltas(frame, r) if clip is None else clip_deltas(clip, frame, a.poses)
            apply_pose(rig, deltas)
            bpy.context.view_layer.update()
            dg = bpy.context.evaluated_depsgraph_get()
            fwd = deltas["pelvis" if action != "chat" else "spine_03"].to_quaternion() @ Vector((0, -1, 0))
            turn = Matrix.Rotation(-math.atan2(fwd.x, -fwd.y), 4, "Z")
            hip = rig.matrix_world @ rig.pose.bones["pelvis"].head
            baked = []
            for o in figure:
                ev = o.evaluated_get(dg)
                me = bpy.data.meshes.new_from_object(ev)
                me.transform(turn @ Matrix.Translation((-hip.x, -hip.y, 0)) @ o.matrix_world)
                b = bpy.data.objects.new("b", me)
                bpy.context.scene.collection.objects.link(b)
                baked.append(b)
            low = min(v.co.z for b in baked for v in b.data.vertices)
            for b in baked:
                b.data.transform(Matrix.Translation((0, 0, -low)))
            for o in figure:
                bpy.data.objects.remove(o)
            with bpy.context.temp_override(active_object=baked[0], object=baked[0], selected_editable_objects=baked, selected_objects=baked):
                bpy.ops.object.join()
            o = baked[0]
            o.name = "P_%s_%s%02d" % (action, g, i)
            bpy.data.libraries.write(os.path.join(a.out, o.name + ".blend"), {o}, fake_user=True)
            print("FIGURE", o.name, len(o.data.polygons), use, "wrap" if wrap else "", flush=True)
            bpy.data.objects.remove(o)


if __name__ == "__main__":
    main()
