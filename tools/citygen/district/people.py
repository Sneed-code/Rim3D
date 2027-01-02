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
import mathutils.kdtree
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

# action, body, clip, which of the eight sampled frames. Walks are real walks; the rest are the city's own work and talk clips.
POSES = [("walk", "FM"[i % 2], ("CatwalkWalkForward", "ActionAdventureWalking")[i % 2], (i // 2) % 8) for i in range(16)] + [
    ("walk", "M", "ProMeleeAxeUnarmedWalkForward", 1), ("walk", "M", "ProMeleeAxeUnarmedWalkForward", 4), ("walk", "M", "PairHoldHandsWalkPartner", 2),
    ("walk", "F", "PairHoldHandsWalk", 0), ("walk", "F", "PairHoldHandsWalk", 3), ("walk", "F", "ActionAdventureWalking", 2), ("walk", "F", "ActionAdventureWalking", 6),
    ("walk", "M", "ActionAdventureWalking", 0), ("walk", "F", "FarmingHoldingWalk", 2), ("walk", "M", "FarmingHoldingWalk", 5)] + [
    ("chat", "F", "PairChitchat", 1), ("chat", "M", "PairChitchat", 5), ("chat", "F", "PairChitchatPartner", 2), ("chat", "M", "StandingArguing", 2),
    ("chat", "F", "PairChitchatPartner", 6), ("chat", "M", "Laughing", 3), ("chat", "F", "StandingArguing", 5), ("chat", "F", "Laughing", 5),
    ("stand", "M", "RelaxedIdle", 1), ("stand", "F", "RelaxedIdle", 5), ("stand", "M", "ActionAdventureIdle3", 3), ("stand", "F", "ActionAdventureIdle3", 6), ("stand", "M", "PairArgumentPartner", 3),
    ("stand", "F", "EatStanding", 3), ("stand", "M", "EatStanding", 5),
    ("browse", "F", "InspectWork", 1), ("browse", "M", "InspectWork", 5), ("browse", "F", "ButcherTable", 1), ("browse", "M", "CommsConsole", 3),
    ("vendor", "F", "ButcherTable", 3), ("vendor", "M", "CommsConsole", 5), ("vendor", "F", "HoldUpCloth", 4), ("vendor", "M", "ButcherTable", 6),
    ("cook", "F", "CookStove", 2), ("cook", "F", "CookStove", 5), ("cook", "M", "CookStove", 6),
    ("sit", "F", "EatAtTable", 2), ("sit", "M", "EatAtTable", 5), ("sit", "F", "SittingTalking", 1), ("sit", "M", "SittingTalking", 5), ("sit", "F", "SittingLaughing", 3),
    ("sit", "M", "SitToEat", 6), ("sit", "F", "SittingTalking", 6),
    ("lean", "F", "CommsConsole", 1), ("lean", "M", "CommsConsole", 6), ("lean", "F", "ButcherTable", 4)]


LIMBS = {}
for s in "lr":  # the bone whose direction counts, and where it ends
    LIMBS.update({"clavicle_" + s: "upperarm_" + s, "upperarm_" + s: "lowerarm_" + s, "lowerarm_" + s: "hand_" + s, "thigh_" + s: "calf_" + s, "calf_" + s: "foot_" + s})


def clip_deltas(clip, index, folder, rig):
    """World turns from the body's rest pose. Clips rest in a T, bodies with their arms lower: each limb is first turned to where
    the clip's own limb rests, or the arms would stick out."""
    d = json.load(open(os.path.join(folder, clip + ".json")))
    frame = list(d["frames"].values())[index]
    mat = lambda v: Matrix([v[i * 4:i * 4 + 4] for i in range(4)])
    out = {}
    for bone, src in MAP.items():
        a, b = mat(frame[src]).to_quaternion(), mat(d["rest"][src]).to_quaternion()
        turn = a @ b.inverted()
        limb = bone if bone in LIMBS else "lowerarm_" + bone[-1] if MAP[bone].find("Hand") > 0 else None
        if limb:
            head = lambda n: rig.matrix_world @ rig.data.bones[n].head_local
            here = head(LIMBS[limb]) - head(limb)
            there = mat(d["rest"][MAP[LIMBS[limb]]]).translation - mat(d["rest"][MAP[limb]]).translation
            turn = turn @ here.rotation_difference(there)
        out[bone] = turn.to_matrix().to_4x4()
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
            reach += .012 + .04 * t + (.008 + .022 * t) * math.sin(a * 9 + t * 2) + .008 * t * math.sin(a * 23)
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


class Fitter:
    """Things worn over the clothes, shaped round the resting body and moved by the bones of the skin nearest to them."""

    def __init__(self, body, rig, clothes):
        self.body, self.rig = body, rig
        self.skin = [body.matrix_world @ v.co for v in body.data.vertices]
        self.tree = mathutils.kdtree.KDTree(len(self.skin))
        for i, p in enumerate(self.skin):
            self.tree.insert(p, i)
        self.tree.balance()
        self.names = {g.index: g.name for g in body.vertex_groups}
        self.points = self.skin + [o.matrix_world @ v.co for o in clothes for v in o.data.vertices]

    def attach(self, name, verts, faces, material, bone=None, uv=None):
        m = bpy.data.meshes.new(name)
        m.from_pydata([self.rig.matrix_world.inverted() @ Vector(v) for v in verts], [], faces)
        m.polygons.foreach_set("use_smooth", [True] * len(faces))
        layer = m.uv_layers.new(name="UVMap")
        if uv:
            for li, l in enumerate(m.loops):
                layer.data[li].uv = uv[l.vertex_index]
        m.materials.append(bpy.data.materials.get(material) or bpy.data.materials.new(material))
        ob = bpy.data.objects.new(name, m)
        bpy.context.scene.collection.objects.link(ob)
        ob.parent = self.rig
        for i, v in enumerate(verts):
            if bone:
                w = {bone: 1.0}
            else:  # a few skin points together, so cloth bends softly
                w = {}
                for _, k, _ in self.tree.find_n(Vector(v), 6):
                    for g in self.body.data.vertices[k].groups:
                        if self.names[g.group] in self.rig.data.bones:
                            w[self.names[g.group]] = w.get(self.names[g.group], 0) + g.weight / 6
            for b, x in w.items():
                (ob.vertex_groups.get(b) or ob.vertex_groups.new(name=b)).add([i], x, "REPLACE")
        ob.modifiers.new("a", "ARMATURE").object = self.rig
        return ob

    def strap(self, side):
        """A bag's strap from one shoulder to the other hip, and the bag on it."""
        a, b = Vector((side * .075, 0, 1.44)), Vector((-side * .19, 0, .98))
        along = (b - a).normalized()
        nrm = Vector((along.z, 0, -along.x))
        near = [p for p in self.points if abs((p - a).dot(nrm)) < .02 and .9 < p.z < 1.62 and abs(p.x) < .24]
        flat = [((p - a).dot(along), p.y) for p in near]
        ring = [Vector(flat[k]) for k in mathutils.geometry.convex_hull_2d(flat)]
        mid = sum(ring, Vector((0, 0))) / len(ring)
        dense = []
        for p, q in zip(ring, ring[1:] + ring[:1]):
            n = max(1, int((q - p).length / .03))
            dense += [p.lerp(q, k / n) for k in range(n)]
        dense = [p + (p - mid).normalized() * .008 for p in dense]
        at = lambda p, w: a + along * p.x + nrm * w + Vector((0, p.y, 0))
        n = len(dense)
        verts = [at(p, w) for w in (-.014, .014) for p in dense]
        band = self.attach("strap", verts, [(k, (k + 1) % n, n + (k + 1) % n, n + k) for k in range(n)], "P_LEATHER")
        low = max(dense, key=lambda p: p.x)
        c = at(low, 0) + Vector((-side * .035, -.03, -.09))
        verts, faces = [], []
        rows, seg = 7, 16
        for j in range(rows):  # a soft satchel, wider at the bottom
            t = j / (rows - 1)
            for i in range(seg):
                g = 2 * math.pi * i / seg
                sq = (abs(math.cos(g)) ** 4 + abs(math.sin(g)) ** 4) ** -.25
                full = (.72 + .28 * math.sin(math.pi * min(1, .25 + t))) * (.35 if j in (0, rows - 1) else 1)
                verts.append(c + Vector((.038 * sq * math.cos(g) * full, .115 * sq * math.sin(g) * (.4 + .6 * full), .09 - .2 * t)))
        for j in range(rows - 1):
            for i in range(seg):
                k = (i + 1) % seg
                faces.append((j * seg + i, (j + 1) * seg + i, (j + 1) * seg + k, j * seg + k))
        faces += [tuple(range(seg)), tuple(reversed(range((rows - 1) * seg, rows * seg)))]
        return [band, self.attach("satchel", verts, faces, "P_LEATHER", "pelvis")]

    def apron(self, bottom):
        """A bib apron: lies on the chest, hangs from the belly."""
        cols, rows = 15, 24
        verts, uv = [], []
        out = [-.2] * cols
        for j in range(rows + 1):
            z = 1.32 + (bottom - 1.32) * j / rows
            half = .1 + .1 * min(1, max(0, (1.3 - z) / .2))
            line = []
            for i in range(cols):
                x = half * (2 * i / (cols - 1) - 1)
                near = [p.y for p in self.points if abs(p.z - max(z, .72)) < .02 and abs(p.x - x) < .022]
                line.append(min(near) - .014 if near else out[i])
            line = [sum(line[max(0, i - 2):i + 3]) / len(line[max(0, i - 2):i + 3]) for i in range(cols)]
            out = [min(q, p + .012) for q, p in zip(line, out)] if j else line  # cloth never dips back in below a bulge
            for i in range(cols):
                x = half * (2 * i / (cols - 1) - 1)
                fold = .009 * max(0, (1 - z) / .4) * math.sin(i * 1.9 + z * 3)
                verts.append((x, out[i] + fold, z))
                uv.append((i / cols, j / rows))
        faces = [(j * cols + i, (j + 1) * cols + i, (j + 1) * cols + i + 1, j * cols + i + 1) for j in range(rows) for i in range(cols - 1)]
        return [self.attach("apron", verts, faces, "P_APRON", uv=uv)]

    def blossom(self, side):
        """A frangipani tucked over one ear."""
        head = [p for p in self.skin if 1.55 < p.z < 1.72]
        x = max(p.x * side for p in head)
        c = Vector((side * (x + .012), sum(p.y for p in head) / len(head) - .015, sum(p.z for p in head) / len(head) + .05))
        verts, faces = [], []
        for k in range(5):
            g = 2 * math.pi * k / 5
            u, v = Vector((0, math.cos(g), math.sin(g))), Vector((0, -math.sin(g), math.cos(g)))
            o = Vector((side, 0, 0))
            b = len(verts)
            verts += [c, c + u * .022 + v * .013 + o * .008, c + u * .036 + o * .012, c + u * .022 - v * .01 + o * .003]
            faces.append((b, b + 1, b + 2, b + 3))
        return [self.attach("blossom", verts, faces, "P_BLOSSOM", "head")]


def in_hand(rig, side, what, yard):
    """A ladle, or a net bag that hangs straight down, held in a posed hand. World space, after the pose."""
    hand = rig.matrix_world @ rig.pose.bones["hand_" + side].head
    grip = rig.matrix_world @ rig.pose.bones["middle_01_" + side].head
    verts, faces = [], []

    def tube(pts, rad, n=6):
        for k, p in enumerate(pts):
            d = (Vector(pts[min(k + 1, len(pts) - 1)]) - Vector(pts[max(k - 1, 0)])).normalized()
            u = d.orthogonal().normalized()
            v = d.cross(u)
            b = len(verts)
            verts.extend([Vector(p) + (u * math.cos(6.2832 * i / n) + v * math.sin(6.2832 * i / n)) * rad for i in range(n)])
            if k:
                faces.extend([(b - n + i, b - n + (i + 1) % n, b + (i + 1) % n, b + i) for i in range(n)])
    if what == "ladle":
        fore = Vector((grip.x - hand.x, grip.y - hand.y, 0)).normalized()
        a = grip - fore * .06 + Vector((0, 0, .05))
        b = grip + fore * .26 + Vector((0, 0, -.13))
        tube([a, grip, b], .006)
        for j in range(4):
            t = j / 3
            base = len(verts)
            verts.extend([b + Vector((.04 * math.sin(t * 1.5 + .1) * math.cos(.6283 * i), .04 * math.sin(t * 1.5 + .1) * math.sin(.6283 * i), -.03 + .03 * t * t)) for i in range(10)])
            if j:
                faces.extend([(base - 10 + i, base - 10 + (i + 1) % 10, base + (i + 1) % 10, base + i) for i in range(10)])
        mat = "STEEL"
    else:
        c = grip + Vector((0, 0, -.33))
        ring = lambda t: .1 * math.sin(math.pi * (.08 + .84 * t)) ** .6
        for lean in (-1, 1):  # two families of strings cross into a net
            for k in range(12):
                g0 = 6.2832 * k / 12
                tube([c + Vector((ring(j / 8) * math.cos(g0 + lean * j * .16), ring(j / 8) * math.sin(g0 + lean * j * .16), -.13 + .27 * j / 8)) for j in range(9)], .0035, 4)
        for g in (0, 3.1416):
            tube([c + Vector((.045 * math.cos(g), .045 * math.sin(g), .13)), c + Vector((.03 * math.cos(g), .03 * math.sin(g), .24)), grip], .005, 5)
        for k in range(9):  # the shopping inside
            g, d, h = k * 2.4, .045 * (k % 3) / 2 + .015, -.07 + .02 * k
            base = len(verts)
            for j in range(5):
                q = math.pi * (j + .5) / 5
                verts.extend([c + Vector((d * math.cos(g) + .034 * math.sin(q) * math.cos(1.0472 * i), d * math.sin(g) + .034 * math.sin(q) * math.sin(1.0472 * i), h + .034 * math.cos(q))) for i in range(6)])
                if j:
                    faces.extend([(base + (j - 1) * 6 + i, base + (j - 1) * 6 + (i + 1) % 6, base + j * 6 + (i + 1) % 6, base + j * 6 + i) for i in range(6)])
        mat = "WICKER"
    m = bpy.data.meshes.new(what)
    m.from_pydata([yard @ v for v in verts], [], faces)
    m.uv_layers.new(name="UVMap")
    m.polygons.foreach_set("use_smooth", [True] * len(faces))
    m.materials.append(bpy.data.materials.get(mat) or bpy.data.materials.new(mat))
    ob = bpy.data.objects.new(what, m)
    bpy.context.scene.collection.objects.link(ob)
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


def fist(rig, side, tight=1.0):
    """Closes a posed hand: every finger curls round the line of the knuckles towards the palm. Returns the middle of the grip, the line and the palm's side."""
    at = lambda n, end="head": rig.matrix_world @ getattr(rig.pose.bones[n + "_" + side], end)
    line = (at("index_01") - at("pinky_01")).normalized()
    ahead = (at("middle_01", "tail") - at("hand")).normalized()
    palm = ahead.cross(line).normalized()
    if palm.dot(at("thumb_03", "tail") - at("index_01")) < 0:
        palm = -palm
    turn = 1 if (Matrix.Rotation(.2, 3, line) @ ahead).dot(palm) > 0 else -1
    for k, bend in ((1, 62), (2, 88), (3, 58)):
        for f in ("index", "middle", "ring", "pinky"):
            b = rig.pose.bones["%s_0%d_%s" % (f, k, side)]
            w = rig.matrix_world @ b.matrix
            spin = Matrix.Rotation(math.radians(bend * tight) * turn, 4, line)
            here = w.translation.copy()
            w = Matrix.Translation(here) @ spin @ Matrix.Translation(-here) @ w
            b.matrix = rig.matrix_world.inverted() @ w
        bpy.context.view_layer.update()
    grip = (at("index_02") + at("pinky_02")) / 2 + palm * .012 - ahead * .012
    return grip, line, palm


def weapon(grip, line, palm, what, yard, r):
    """What the pit fighters carry (data/defs/PawnKinds, Arena*Fighter): a studded club or a flanged mace, held at the grip and pointing out past the thumb."""
    side = line.orthogonal().normalized()
    other = line.cross(side)
    verts, faces, slots = [], [], []

    def turned(rows, slot, n=14, rough=0.0):
        """rows: (how far along, radius)."""
        for k, (t, rad) in enumerate(rows):
            b = len(verts)
            for i in range(n):
                q = 2 * math.pi * i / n
                w = rad * (1 + rough * math.sin(q * 3 + k * 1.7) + rough * r.uniform(-.6, .6))
                verts.append(grip + line * t + (side * math.cos(q) + other * math.sin(q)) * w)
            if k:
                for i in range(n):
                    faces.append((b - n + i, b - n + (i + 1) % n, b + (i + 1) % n, b + i))
                    slots.append(slot)
        verts.append(grip + line * rows[-1][0])
        tip = len(verts) - 1
        for i in range(n):
            faces.append((tip - n + i, tip - n + (i + 1) % n, tip))
            slots.append(slot)
    wound = [(-.13 + .009 * k, .0165 + .0022 * (k % 2)) for k in range(29)]  # cord round the handle
    if what == "club":
        turned([(-.16, .02), (-.155, .026), (-.135, .024), (-.13, .015), (.12, .017), (.22, .023), (.34, .031), (.46, .038), (.56, .041), (.61, .036), (.63, .02)], 0, 14, .05)
        turned(wound, 1)
        for z in (.36, .55):
            turned([(z, .0365 + (z - .36) * .03), (z + .002, .044), (z + .03, .046), (z + .032, .038)], 2)
        for k in range(16):  # square nails
            q, z = k * 2.4, .40 + .13 * (k % 4) / 3
            out = side * math.cos(q) + other * math.sin(q)
            a = grip + line * z + out * .034
            u, v = line, out.cross(line)
            b = len(verts)
            verts.extend([a + (u * i + v * j) * .006 for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))] + [a + out * .024])
            for i in range(4):
                faces.append((b + i, b + (i + 1) % 4, b + 4))
                slots.append(2)
    else:
        turned([(-.17, .012), (-.165, .022), (-.145, .022), (-.14, .012), (.42, .0125), (.43, .021), (.445, .021), (.45, .017), (.57, .017), (.58, .023), (.6, .012), (.625, .003)], 2)
        turned(wound, 1)
        for k in range(7):  # flanges, thick at the root and ground at the edge
            q = 2 * math.pi * k / 7
            out, wide = side * math.cos(q) + other * math.sin(q), (other * math.cos(q) - side * math.sin(q))
            shape = ((.452, .016), (.468, .04), (.505, .058), (.53, .05), (.568, .016))
            b = len(verts)
            for z, rad in shape:
                verts.extend([grip + line * z + out * rad + wide * s * (.0042 if rad < .02 else .0016) for s in (-1, 1)])
            n = len(shape)
            faces.extend([tuple(b + 2 * i for i in range(n)), tuple(b + 2 * i + 1 for i in reversed(range(n)))])
            slots.extend([2, 2])
            for i in range(n - 1):
                faces.append((b + 2 * i, b + 2 * i + 1, b + 2 * i + 3, b + 2 * i + 2))
                slots.append(2)
    m = bpy.data.meshes.new(what)
    m.from_pydata([yard @ v for v in verts], [], faces)
    m.uv_layers.new(name="UVMap")
    for n in ("P_HAFT", "P_LEATHER", "P_IRON"):
        m.materials.append(bpy.data.materials.get(n) or bpy.data.materials.new(n))
    m.polygons.foreach_set("material_index", slots)
    m.validate()
    ob = bpy.data.objects.new(what, m)
    bpy.context.scene.collection.objects.link(ob)
    return ob


GEAR = {}  # (action, sex, clip): the garments of a figure that has a job's own clothes (venue_crowd.py)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bodies", required=True)
    ap.add_argument("--poses", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--part", default="0/1")
    a = ap.parse_args()
    part, parts_n = (int(v) for v in a.part.split("/"))
    todo = [(i, POSES[i][1]) for i in range(len(POSES)) if i % parts_n == part]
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
            action, _, clip, frame = POSES[i]
            r = random.Random(i * 31 + 7)
            hair = [k for k in parts if any(k.startswith(h) for h in HAIR[g])]
            hat = r.random() < .16
            wrap = r.random() < (.8 if g == "F" else .16)  # skirts, dresses and sarongs
            dress = wrap and g == "F" and r.random() < .6
            shorts = not wrap and r.random() < .72
            knee = r.uniform(.44, .54)
            wear = ["G_" + ("Tank" if dress else r.choice([t for t in TOPS[g] if not (wrap and t == "VikingTunic")]))]
            hem = r.choice((.4, .48, .54)) if dress else r.choice((.24, .3, .44))
            if not wrap:
                wear.append("G_" + r.choice(["PantsCargo", "PantsWool"]))
            gear = GEAR.get((action, g, clip))
            if gear:  # dressed for the job: these pieces and no others
                wear, wrap, dress, shorts, hat = ["G_" + k for k in gear], False, False, False, False
            use = ["body", r.choice(hair)] + [k for k in parts if k.startswith(("eyebrow", "eyelashes", "high-poly", "teeth", "Jewel"))] + wear
            if hat:
                use.append("G_" + r.choice(HATS[g]))
            figure = []
            for k in use:
                o = parts[k].copy()
                o.data = parts[k].data.copy()
                bpy.context.scene.collection.objects.link(o)
                mat = ("P_SKIN_" + g if k == "body" else "P_EYE" if k == "high-poly" else "P_TEETH" if k.startswith("teeth") else "P_GOLD" if k.startswith("Jewel")
                       else "P_PAD" if k.startswith("G_") and not gear and action in ("fight", "second") else "P_%s_%s" % (g, k) if k.startswith("G_") else "P_LASH" if k.startswith("eye") else "P_HAIR_" + k)
                tidy(o, mat)
                figure.append(o)
            bpy.context.view_layer.update()
            if shorts:
                cut_below(next(o for o, k in zip(figure, use) if k.startswith("G_Pants")), knee)
            clothes = [o for o, k in zip(figure, use) if k.startswith("G_") and "Hat" not in k and "Cap" not in k]
            if wrap:
                s = sarong(figure[0], rig, r, hem)
                cloth = "P_PAD" if action in ("fight", "second") else "P_DRESS" if dress else "P_WRAP"
                s.data.materials.append(bpy.data.materials.get(cloth) or bpy.data.materials.new(cloth))
                figure.append(s)
                bpy.context.view_layer.update()
                clothes.append(s)
            hide_under(figure[0], clothes, (hem + .1, .9) if wrap else (knee + .04 if shorts else .16, .93))
            fit = Fitter(parts["body"], rig, clothes)
            if action in ("cook", "vendor") and r.random() < .8:
                figure += fit.apron(r.choice((.52, .6)))
            elif action in ("walk", "stand", "chat", "browse") and r.random() < .42:
                figure += fit.strap(r.choice((-1, 1)))
            if g == "F" and not hat and r.random() < .22:
                figure += fit.blossom(r.choice((-1, 1)))
            if r.random() < .9:
                figure.append(sandals(parts["body"], rig))
                bpy.context.view_layer.update()
            deltas = clip_deltas(clip, frame, a.poses, rig)
            apply_pose(rig, deltas)
            bpy.context.view_layer.update()
            held = [fist(rig, k) for k in "rl"] if gear and action == "fight" else None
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
            yard = turn @ Matrix.Translation((-hip.x, -hip.y, 0))
            if held:
                baked.append(weapon(*held[0], "mace" if "TacticalVest" in gear else "club", yard, r))
            if action == "cook":
                baked.append(in_hand(rig, "r", "ladle", yard))
            elif action == "walk" and clip != "FarmingHoldingWalk" and r.random() < .3:
                baked.append(in_hand(rig, r.choice("lr"), "net", yard))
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
