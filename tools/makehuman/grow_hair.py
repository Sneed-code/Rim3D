# Grows strand hair (grooms) on a MakeHuman body, combed with gravity, and writes each style as an Alembic file that
# Unreal imports as a groom (the HairGrooms commandlet). docs/design/hair-physics.md, "Growing our own grooms".
#
#   blender.exe -b -noaudio --python tools/makehuman/grow_hair.py -- <body.fbx> <out folder> [--styles A,B] [--preview]
#                                                                   [--count-scale 0.25] [--seed 7]
#
# <body.fbx> is a character exported by mh_export.py or mh_creator.py (game/Saved/MakeHuman/<Name>/<Name>.fbx): the
# hair is grown on its body mesh in the rest pose, so it fits that head exactly. (A plain .obj also works with
# --joints <json> giving "head" and "neck" points; the cloud tests use MakeHuman's base mesh that way.)
#
# Out: <out>/<Style>.abc (centimetres, relative to the head bone, the body's axes) and <out>/grooms.json (the head and
# neck the hair was grown on, so the game can fit it to other heads). --preview also renders <out>/<Style>_preview.png
# (front, side, back) with Cycles.
#
# How a strand is grown: roots are scattered over the scalp (inside a hairline that is high at the forehead, lower at
# the temples, above and behind the ears, low at the nape). Each strand starts out of the skin, combed along the style's
# flow (away from the parting, or towards a ponytail's band), and with every step its direction turns further towards
# the ground; every point is pushed out of the body mesh to its own small distance (so the hair has volume and lies on
# the head, shoulders and back instead of passing through). Then strands are pulled into clumps towards their tips,
# waved, given a little frizz, cut to length (a soft U at the back), and checked against the body once more.
import argparse
import copy
import json
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_hair_import  # noqa: E402  (MetaHuman grooms moved onto the creator's heads)
DOWN = np.array([0.0, 0.0, -1.0])
BACK = np.array([0.0, 1.0, 0.0])  # MakeHuman bodies face -Y in Blender


def log(*a):
    print("[grow_hair]", *a, flush=True)


# ---- the body ---------------------------------------------------------------------------------------------------------

# The arm bones whose joints are read from the rig (their heads: shoulder, elbow, wrist on each side).
ARM_BONES = ("upperarm_l", "lowerarm_l", "hand_l", "upperarm_r", "lowerarm_r", "hand_r")
# At most this many collision shapes: Unreal's hair simulation reads fewer than 100 shapes from a physics asset
# (PHYSICS_ASSET_MAX_PRIMITIVES, UE 5.8), and the game adds a couple for the bust (StrandHair.cpp).
MAX_COLLISION_SHAPES = 94
# Of them, the head's: spheres following the scalp. The collision is a barrier just OUTSIDE the skin (sneed 2026-11-25:
# "why is it so hard to have a system that avoids hair clipping"): shapes 4 mm inside the skin, with gaps between them,
# let hair sink 4 mm into the scalp and 7 mm into the back (median; 7 mm and 1 cm for 1 in 10 points) whenever anything
# pressed it there, a start, a stop or the shoulder blades moving. Now the head's spheres stand up to HEAD_MARGIN out of
# the scalp (hair lies at least MIN_CLEARANCE off it, so never inside them) and the body's up to BODY_MARGIN out of the
# skin, the hair over the body is grown outside them (SHAPE_CLEAR, clear_of_shapes), and the gaps are smaller: hair can
# sink 0.9 mm into the scalp (2.4 mm for 1 in 10 points) and none into the back (3.5 mm for 1 in 10), measured on
# CreatorFemale. Negative margins are outside the skin.
HEAD_COLLISION_SHAPES = 30
HEAD_MARGIN = -0.001
BODY_MARGIN = -0.006
SHAPE_CLEAR = 0.001
# One guide (a strand the physics moves; the drawn strands follow their nearest one) for this many strands. The guides
# are chosen from the innermost strands of each patch of hair (choose_guides), so every drawn strand lies on or over its
# guide: when the guide is pressed onto the barrier, no drawn strand is pushed under it into the skin (with Unreal's own
# guides, any strand, hair lying under a guide sank by the layer's thickness, up to 8 mm).
GUIDE_SHARE = 0.05
# Strands on the head lie in a layer this thick at most (m) over MIN_CLEARANCE, most of them near the scalp, the way
# real hair lies: the old layer (a style's lift + volume, up to 2.6 cm, most strands near its outside) made short
# styles a helmet standing off the head with the scalp showing through its sparse inside (sneed 2026-11-25).
MAX_LAYER = 0.008
MIN_CLEARANCE = 0.0012
# Every style but the shortest and the afro also gets an undercoat, <Style>Under: short strands (UNDER_LENGTH) lying
# flat on the scalp under the hair, combed the same way, a share UNDER_SHARE of the style's count. The game wears it
# with the style, still (no physics), so wherever the hair parts or swings the scalp under it reads as hair, not skin.
UNDER_LENGTH = 0.035
UNDER_SHARE = 0.5
UNDER_CLEARANCE = 0.0007
# The eyes of the last body loaded (load_body): (centre, top height) in metres, or None.
LAST_EYES = None


def undercoat_style(style):
    """The undercoat of a style, or None for styles that need none (too short to part, or the afro, which hides it)."""
    if style.get("part") == "radial" or style.get("no_under") or style.get("_hat") or ("to" not in style and style.get("length", 0.0) < 0.03):
        return None
    under = {k: v for k, v in style.items() if k not in ("to", "_hat")}
    if "gather" in under:
        under["gather"] = {k: v for k, v in style["gather"].items() if k != "braid"}   # combed to the band, never plaited
    under.update(count=max(200, int(style["count"] * UNDER_SHARE)), length=min(UNDER_LENGTH, style.get("length", UNDER_LENGTH)),
                 segments=8, lift=0.0, volume=0.0012, _clearance=UNDER_CLEARANCE, stiffness=max(style["stiffness"], 0.85),
                 gravity=0.1, clump=0.0, wave=0.0, frizz=0.0003, u_cut=0.0, length_spread=0.1, shorter_sides=0.0, coil=0.0,
                 width_root=0.00012, width_tip=0.00008)   # a little thicker than the hair over it: it covers, never shows
    return under
# The collision shapes are picked until hair can sink at most about this far (m) into the skin anywhere below the head.
COLLISION_TARGET = 0.006


def load_body(path, joints_path):
    """The body mesh as (vertices in metres, triangles) and its head and neck joints, from an FBX (bones head, neck_01)
    or an OBJ with a joints json."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if path.lower().endswith(".fbx"):
        bpy.ops.import_scene.fbx(filepath=path)
    else:
        bpy.ops.wm.obj_import(filepath=path, forward_axis="Y", up_axis="Z")
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    # The body: the tallest mesh that is not hair, eyes, teeth or another add-on (the creator FBXs carry the pubic hair,
    # wigs, brows, lashes, eyes, teeth and tongue as their own meshes; the pubic hair has more vertices than the body).
    skip = ("hair", "brow", "lash", "eye", "teeth", "tooth", "tongue", "pubic", "wig", "ponytail", "braid", "bob0", "long0",
            "short0", "afro", "tusk", "horn", "cat")

    def mesh_height(o):
        zs = [(o.matrix_world @ v.co).z for v in o.data.vertices]
        return max(zs) - min(zs) if zs else 0.0

    candidates = [o for o in meshes if not any(k in o.name.lower() for k in skip)] or meshes
    body = max(candidates, key=lambda o: (round(mesh_height(o), 2), len(o.data.vertices)))
    log("meshes", sorted((o.name, len(o.data.vertices)) for o in meshes))
    # The eyes (their own mesh in the creator FBXs): the imported styles' fringes end above them (mh_hair_import.trim_fringe).
    global LAST_EYES
    LAST_EYES = None
    # MakeHuman names its eye proxies after their detail ("Human.high-poly", "Human.low-poly"): without them the fringe rule
    # never ran (sneed 2026-12-10: bangs still over the eyes; every hair-grow log said "no eyes on this body").
    eye_meshes = [o for o in meshes if ("eye" in o.name.lower() or o.name.lower().rsplit(".", 1)[-1] in ("high-poly", "low-poly"))
                  and not any(k in o.name.lower() for k in ("brow", "lash"))]
    if eye_meshes:
        pts = np.array([tuple(o.matrix_world @ v.co) for o in eye_meshes for v in o.data.vertices])
        if len(pts):
            LAST_EYES = (pts.mean(0), float(pts[:, 2].max()))
    mesh = body.data
    world = body.matrix_world
    verts = np.array([tuple(world @ v.co) for v in mesh.vertices])
    # The creator's sliders are shape keys (morph targets in Unreal): kept to measure how each changes the head.
    keys = []
    if mesh.shape_keys:
        for kb in mesh.shape_keys.key_blocks[1:]:
            keys.append((kb.name, np.array([tuple(world @ d.co) for d in kb.data])))
    tris = []
    for p in mesh.polygons:
        vs = list(p.vertices)
        for i in range(1, len(vs) - 1):
            tris.append((vs[0], vs[i], vs[i + 1]))
    tris = np.array(tris, dtype=np.int64)
    # Each vertex's main bone (its largest skin weight), so the collision shapes go on the bone that carries that skin.
    group_names = {g.index: g.name for g in body.vertex_groups}
    bone_of = [max(v.groups, key=lambda e: e.weight) if len(v.groups) else None for v in mesh.vertices]
    bone_of = [group_names.get(e.group, "") if e is not None else "" for e in bone_of]
    if not any(bone_of):
        bone_of = None
    head = neck = None
    arms = {}
    rig = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    if rig:
        bones = rig.data.bones
        if "head" in bones and "neck_01" in bones:
            head = np.array(tuple(rig.matrix_world @ bones["head"].head_local))
            neck = np.array(tuple(rig.matrix_world @ bones["neck_01"].head_local))
        # The arms' joints (shoulder, elbow, wrist), so the hair collides with the arms too, on the arm bones.
        for name in ARM_BONES:
            if name in bones:
                arms[name] = np.array(tuple(rig.matrix_world @ bones[name].head_local))
    if head is None and joints_path:
        joints = json.load(open(joints_path))
        head = np.array(joints["head"])
        neck = np.array(joints["neck"])
    if head is None:
        raise SystemExit("no head and neck_01 bones (or --joints) for " + path)
    # Metres: the creator FBX is in centimetres.
    height = verts[:, 2].max() - verts[:, 2].min()
    scale = 0.01 if height > 10.0 else 1.0
    log("body", body.name, len(verts), "vertices,", len(tris), "triangles, height", round(height * scale, 3), "m,", len(keys), "shape keys")
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    if LAST_EYES is not None:
        LAST_EYES = (LAST_EYES[0] * scale, LAST_EYES[1] * scale)
        log("eyes: centre", np.round(LAST_EYES[0], 3), "top", round(LAST_EYES[1], 3))
    return (verts * scale, tris, head * scale, neck * scale, [(n, k * scale) for n, k in keys], {n: j * scale for n, j in arms.items()},
            bone_of)


def fit_sphere(points):
    A = np.c_[2 * points, np.ones(len(points))]
    b = (points ** 2).sum(1)
    sol = np.linalg.lstsq(A, b, rcond=None)[0]
    return sol[:3], math.sqrt(sol[3] + (sol[:3] ** 2).sum())


def head_morphs(body, keys):
    """How each shape key (a creator slider at full weight) changes the head the hair sits on: the skull sphere's
    growth as a share and its centre's move, in Unreal's axes and centimetres (Blender x, -y, z), for the game to fit
    the groom to each person's sliders. Only keys that change the skull by more than a hair's breadth are kept."""
    out = {}
    for name, kv in keys:
        c, r = fit_sphere(kv[body.crown_ids])
        grow = r / body.skull_r - 1.0 if body.skull_r > 1e-6 else 0.0
        move = (c - body.skull) * 100.0
        if abs(grow) > 0.002 or np.abs(move).max() > 0.05:
            out[name] = [round(float(grow), 5), round(float(move[0]), 3), round(float(-move[1]), 3), round(float(move[2]), 3)]
    return out


def scalp_ids(body, below=3.0):
    """The skin vertices hair grows from (inside the hairline, `below` degrees lower to take in its edge), not the ears."""
    v = body.verts
    az, el, r = scalp_frame(body, v)
    lateral = np.abs(v[:, 0] - body.skull[0])
    inside = (el > hairline_elevation(az) - below) & (r < body.skull_r * 1.35) & (v[:, 2] > body.head[2] - 0.01)
    inside &= ~((lateral > body.skull_r * 0.93) & (el < 22))
    return np.nonzero(inside)[0]


def vertex_normals(verts, tris):
    n = np.zeros_like(verts)
    face = np.cross(verts[tris[:, 1]] - verts[tris[:, 0]], verts[tris[:, 2]] - verts[tris[:, 0]])
    for k in range(3):
        np.add.at(n, tris[:, k], face)
    return n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)


def head_axes(body, keys):
    """How each shape key moves the scalp, for the game to move the hair with it exactly (sneed 2026-11-25: raising the
    brows and widening the head put skin through the hair). The skull sphere's growth (head_morphs) fits a slider that
    scales the head evenly, but the head width slider widens it 16% and leaves its height alone, so the sides came out
    through the hair by 7 mm, and the brow slider moves the forehead under the hairline 7 mm up. So per slider: the
    best scale along each axis about the skull centre and the move (least squares over the scalp's vertices), and what
    that still leaves: how far each scalp vertex then stands out past where the hair goes (mm, along its normal). The
    game adds the sliders up by each person's weights (the leftovers add up the same way, vertex by vertex) and lifts
    the hair by the largest leftover, so no skin is ever left outside it.
    Returns ({name: [sx, sy, sz, tx, ty, tz]} in Unreal's axes, t in cm; scalp points (cm from the skull centre, Unreal
    axes) and normals; {name: [mm per point]}), keeping only sliders that move the scalp by more than 0.05 mm."""
    ids = scalp_ids(body)
    normals = vertex_normals(body.verts, body.tris)[ids]
    P = body.verts[ids]
    c = body.skull
    flip = np.array([1.0, -1.0, 1.0])
    axes, left = {}, {}
    for name, kv in keys:
        if name.startswith("Face_"):
            continue   # face expressions move every frame; the game's hair fit never follows them (StrandHairIsFaceMorph)
        D = kv[ids] - P
        if np.abs(D).max() < 5e-5:
            continue
        s = np.zeros(3)
        t = np.zeros(3)
        for a in range(3):
            A = np.c_[P[:, a] - c[a], np.ones(len(P))]
            s[a], t[a] = np.linalg.lstsq(A, D[:, a], rcond=None)[0]
        res = np.einsum("ij,ij->i", D - ((P - c) * s + t), normals) * 1000.0
        axes[name] = [round(float(x), 5) for x in s] + [round(float(x), 4) for x in t * 100.0 * flip]
        left[name] = [round(float(x), 2) for x in res]
        log("slider %s moves the scalp up to %.1f mm; scale %s, leaves %.1f mm out, %.1f mm in" % (
            name, np.linalg.norm(D, axis=1).max() * 1000, np.round(s, 3), res.max(), -res.min()))
    points = [[round(float(x), 3) for x in p] for p in (P - c) * 100.0 * flip]
    norms = [[round(float(x), 3) for x in n] for n in normals * flip]
    return axes, points, norms, left


class TooLow(Exception):
    """A style asked for skin further down than the part of the body it was growing on."""


class UpperSkin:
    """The skin of a part of the body (Body.above), which only answers what the whole body would answer the same."""

    def __init__(self, tree, floor):
        self.tree, self.floor = tree, floor

    def find_nearest(self, p, reach=None):
        found = self.tree.find_nearest(p) if reach is None else self.tree.find_nearest(p, reach)
        if p[2] - (found[3] if found[0] is not None else float("inf") if reach is None else reach) < self.floor:
            raise TooLow()
        return found

    def ray_cast(self, start, way, far):
        found = self.tree.ray_cast(start, way, far)
        end = found[0] if found[0] is not None else Vector(start) + Vector(way).normalized() * far
        if min(start[2], end[2]) < self.floor:
            raise TooLow()
        return found


# The parts of the body a style is grown on, the smallest first: only the skin from there up, so that a change further down
# grows nothing again (hair_keys.py). A style that reaches lower takes the next one.
PARTS = ("head", "waist", "hips", "whole")


class Body:
    def __init__(self, verts, tris, head, neck, arms=None, bone_of=None):
        self.verts, self.tris, self.head, self.neck = verts, tris, head, neck
        self.arms = arms or {}
        self.bone_of = bone_of if bone_of and len(bone_of) == len(verts) else None
        self.bvh = BVHTree.FromPolygons([tuple(v) for v in verts], [tuple(t) for t in tris])
        self.top = verts[:, 2].max()
        self.bottom = verts[:, 2].min()
        self.height = self.top - self.bottom
        # The skull: a sphere fitted to the crown (the head above the ears).
        cut = head[2] + 0.55 * (self.top - head[2])
        self.crown_ids = np.nonzero((verts[:, 2] > cut) & (np.abs(verts[:, 0] - head[0]) < 0.12))[0]
        self.skull, self.skull_r = fit_sphere(verts[self.crown_ids])
        # Heights the long styles reach, as shares of the body's height above the soles (an adult's proportions).
        h = self.height
        self.heights = {
            "waist": self.bottom + 0.60 * h,
            "mid_back": self.bottom + 0.70 * h,
            "shoulder": self.bottom + 0.815 * h,
            "chin": self.bottom + 0.855 * h,
            "ear": self.bottom + 0.90 * h,
        }
        self.shoulder_hair = 0.11 * self.height / 1.67  # long hair keeps within this of the middle below the neck
        log("skull centre", np.round(self.skull, 3), "radius", round(self.skull_r, 3), "head bone", np.round(head, 3))

    floor = -math.inf      # nothing below this is here (above())

    def part(self, name):
        """This body from the shoulders ("head"), the waist or the hips up, everything measured on it kept as it is."""
        low = {"head": self.neck[2] - 0.20, "waist": self.heights["waist"] - 0.12, "hips": self.bottom + 0.5 * self.height - 0.12,
               "whole": -math.inf}[name]
        out = copy.copy(self)
        out.__dict__.pop("_kd", None)
        if name != "whole":
            tris = self.tris[(self.verts[self.tris][:, :, 2] >= low).any(axis=1)]
            ids, where = np.unique(tris, return_inverse=True)
            out.verts, out.tris, out.floor = self.verts[ids], where.reshape(-1, 3), low
            out.bone_of = [self.bone_of[i] for i in ids] if self.bone_of else None
            out.crown_ids = None      # (measured already)
            out.bvh = UpperSkin(BVHTree.FromPolygons([tuple(v) for v in out.verts], [tuple(t) for t in out.tris]), low)
        out.nearest_skin(self.skull[None] + np.array([[0.0, 0.0, self.skull_r]]))      # (makes its search tree now, for every style alike)
        return out

    def need(self, z):
        """A style is about to look at all the skin from this height up."""
        if z < self.floor:
            raise TooLow()

    def nearest_skin(self, points):
        """The closest skin point and the skin's normal there for each of points (m, 3): the nearest vertex and its
        normal, then the closest point on the surface round it (fast enough for a groom's millions of points)."""
        if not hasattr(self, "_kd"):
            self._normals = vertex_normals(self.verts, self.tris)
            self._kd = KDTree(len(self.verts))
            for i, v in enumerate(self.verts):
                self._kd.insert(Vector(v), i)
            self._kd.balance()
        pts = np.asarray(points, dtype=np.float64)
        idx = np.empty(len(pts), dtype=np.int64)
        find = self._kd.find
        for i, p in enumerate(pts):
            idx[i] = find(p)[1]
        nrm = self._normals[idx]
        if self.floor > -math.inf and len(pts) and (pts[:, 2] - np.linalg.norm(pts - self.verts[idx], axis=1)).min() < self.floor:
            raise TooLow()
        # On the plane through that vertex: close enough on a body meshed about a centimetre apart.
        d = np.einsum("ij,ij->i", pts - self.verts[idx], nrm)
        return pts - nrm * d[:, None], nrm

    def push_out(self, p, clearance, reach):
        """p pushed out of the body to at least `clearance` from its surface (looked for within `reach`)."""
        loc, nrm, _, dist = self.bvh.find_nearest(Vector(p), reach)
        if loc is None:
            return p
        loc = np.array(loc)
        nrm = np.array(nrm)
        d = np.dot(p - loc, nrm)
        if d < clearance:
            return loc + nrm * clearance
        return p

    def press(self, p, low, high, reach):
        """p kept between `low` and `high` off the body's surface: hair pressed flat under a hat."""
        loc, nrm, _, dist = self.bvh.find_nearest(Vector(p), reach)
        if loc is None:
            return p
        loc = np.array(loc)
        nrm = np.array(nrm)
        d = np.dot(p - loc, nrm)
        if d < low or d > high:
            return loc + nrm * min(max(d, low), high)
        return p

    def keep(self, p, clearance, reach, hat_z, gap):
        """Out of the body to the strand's clearance; under a hat (above hat_z) pressed within `gap` of the scalp."""
        if hat_z is not None and p[2] > hat_z:
            return self.press(p, 0.0012, gap, max(reach, gap + 0.03))
        return self.push_out(p, clearance, reach)


def collision_part(bone):
    """The collision part for skin carried by `bone` (its largest skin weight), or None for skin the hair never reaches
    below the head (hands, legs) or the head itself (the scalp keeps its own spheres)."""
    for side in ("_l", "_r"):
        if bone.endswith(side):
            if bone.startswith(("upperarm", "arm_soft")):
                return "upperarm" + side
            if bone.startswith("lowerarm"):
                return "lowerarm" + side
            if bone.startswith("clavicle"):
                return "clavicle" + side
            if bone.startswith("breast"):
                return "torso"
            return None
    if bone.startswith("neck"):
        return "neck"
    if bone.startswith(("spine", "pelvis", "belly")):
        return "torso"
    return None


def head_collision(body, inside, budget, margin, rng, target=0.002):
    """Spheres in the skull following the scalp: candidates 1.2 to 8 cm under the scalp (along its normal), each as big
    as reaches `margin` short of the skin (negative: that far out of it); the one that most cuts how deep hair could
    sink into the scalp (measured at
    the scalp's vertices, anywhere hair grows or could swing onto) is taken, with its mirror image, until `budget`.
    Returns [("sphere", "head", c, c, r, 0)]."""
    v = body.verts
    t = body.tris
    normals = np.zeros_like(v)
    face = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    for k in range(3):
        np.add.at(normals, t[:, k], face)
    normals /= np.linalg.norm(normals, axis=1, keepdims=True) + 1e-12
    az, el, r = scalp_frame(body, v)
    lateral = np.abs(v[:, 0] - body.skull[0])
    scalp = (el > hairline_elevation(az) - 12.0) & (r < body.skull_r * 1.35) & (v[:, 2] > body.head[2] - 0.02)
    # ... and the forehead down to the brows (sneed 2026-11-30: "we need the forehead to have collision too"): front hair
    # swinging forward lands on it instead of passing into it.
    scalp |= (np.abs(az) < 60.0) & (el > 0.0) & (r < body.skull_r * 1.35)
    scalp &= ~((lateral > body.skull_r * 0.93) & (el < 22))   # not the ears
    ids = np.nonzero(scalp)[0]
    if len(ids) == 0:
        return []
    mid_x = body.skull[0]
    sample = ids[:: max(1, len(ids) // 1500)]
    P = v[sample]
    seeds = [i for i in ids[:: max(1, len(ids) // 500)] if v[i, 0] <= mid_x + 0.005]
    cands = []
    for depth in (0.012, 0.02, 0.03, 0.045, 0.06, 0.08):
        for i in seeds:
            c = v[i] - normals[i] * depth
            rad = inside(c) - margin
            if rad > 0.01:
                cands.append((c, rad))
    if not cands:
        return []

    def pair(c, rad):
        twin = np.array([2.0 * mid_x - c[0], c[1], c[2]])
        return [(c, rad)] if abs(c[0] - mid_x) < 0.004 else [(c, rad), (twin, rad)]

    cap = 0.05
    D = np.full((len(cands), len(sample)), cap, dtype=np.float32)
    for k, (c, rad) in enumerate(cands):
        for cc, rr in pair(c, rad):
            D[k] = np.minimum(D[k], np.linalg.norm(P - cc, axis=1) - rr)
    count = np.array([len(pair(c, rad)) for c, rad in cands])
    current = np.full(len(sample), cap, dtype=np.float32)

    def cost(d):
        return np.clip(d - target, 0.0, None).sum(axis=-1)

    base = cost(current)
    picked = []
    while True:
        totals = cost(np.minimum(D, current))
        gain = (base - totals) / count
        gain[count > budget - len(picked)] = -1.0
        best = int(np.argmax(gain))
        if gain[best] <= 0.0:
            break
        current = np.minimum(current, D[best])
        base = totals[best]
        picked.extend(pair(*cands[best]))
    log("head collision: %d spheres reaching %.1f mm out of the scalp; hair can sink into the scalp (mm) median %.1f, 90%% %.1f, worst %.1f"
        % (len(picked), -margin * 1000, np.median(current) * 1000, np.percentile(current, 90) * 1000, current.max() * 1000))
    return [("sphere", "head", c, c, float(rad), np.zeros(3)) for c, rad in picked]


def collision_shapes(body, budget=MAX_COLLISION_SHAPES, target=COLLISION_TARGET, seed=3):
    """Shapes for the groom's physics to collide with, reaching a little out of the skin (HEAD_MARGIN, BODY_MARGIN): hair
    is grown clear of them (clear_of_shapes), so it only meets them when it swings or the body moves into it, and then
    stops on the skin instead of sinking into it. The body's own physics asset wraps each bone
    in a capsule standing centimetres proud of the scalp and back, so the hair started inside it and was thrown out into
    a puffball (PC, 2026-11-21).

    The head keeps 12 spheres filling the cranium. Below it (neck, shoulders, chest, back, both arms, down to the waist)
    the shapes are picked to leave no gaps (sneed 2026-11-22: hair still through the body): the old spheres in a few
    columns let a strand sink 2 cm (up to 5 cm) into the back before anything stopped it. Candidates are spheres and
    capsules a little under the skin (1.5 to 5 cm in, along the skin's normal), each as big as reaches `margin` short of the
    surface (negative: that far out of it); then the one that most cuts how deep hair could sink into the skin (measured at the skin's vertices, the
    back and shoulder tops counting double) is taken, again and again, up to `budget` shapes in all. Each shape belongs
    to one bone's skin (its vertices' largest skin weight: torso, neck, a clavicle, an upper arm or a forearm), so it
    moves with that bone, and only counts for that skin.
    Returns [(kind, part, a, b, radius, out)] in metres: kind "sphere" (a == b) or "capsule" (a to b); out is the outward
    normal of the skin it was placed under (zero for the head's), which the game uses to grow it out to worn clothes."""
    margin = BODY_MARGIN
    rng = np.random.default_rng(seed)
    bvh = body.bvh
    shapes = []

    def inside(p):
        """Distance from p to the skin if p is inside the body, else -1."""
        loc, nrm, _, dist = bvh.find_nearest(Vector(p))
        if loc is None or np.dot(np.asarray(p) - np.array(loc), np.array(nrm)) >= 0.0:
            return -1.0
        return dist

    # The head: spheres picked to follow the scalp closely (sneed 2026-11-25: "the collision point is still too low"; the
    # old 12 spheres at set places, 4 mm inside the skin, left dips of up to a centimetre between them, and the hair
    # sank into them as the head moved). The same greedy pick as the body's below, on the scalp only, nearer the skin.
    shapes.extend(head_collision(body, inside, HEAD_COLLISION_SHAPES, HEAD_MARGIN, rng))

    # The skin below the head that hair can reach, each vertex with its part and normal.
    v = body.verts
    normals = np.zeros_like(v)
    t = body.tris
    face = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    for k in range(3):
        np.add.at(normals, t[:, k], face)
    normals /= np.linalg.norm(normals, axis=1, keepdims=True) + 1e-12
    if body.bone_of is not None:
        parts = [collision_part(b) for b in body.bone_of]
    else:
        # No skin weights (the cloud's OBJ): by the nearest joint line.
        lines = [("neck", body.neck, body.head)]
        for side in ("_l", "_r"):
            j = [body.arms.get(n + side) for n in ("upperarm", "lowerarm", "hand")]
            if all(x is not None for x in j):
                lines += [("upperarm" + side, j[0], j[1]), ("lowerarm" + side, j[1], j[2])]

        def nearest_line(p):
            best, part = 0.12, "torso"
            for name, a, b in lines:
                ab = b - a
                tt = np.clip(np.dot(p - a, ab) / max(np.dot(ab, ab), 1e-12), 0.0, 1.0)
                dist = np.linalg.norm(p - (a + tt * ab))
                if dist < best:
                    best, part = dist, name
            return part
        parts = [nearest_line(p) for p in v]
    low = body.heights["waist"] - 0.03
    high = body.skull[2] - 0.5 * body.skull_r  # the neck up to under the skull
    skin = [i for i, part in enumerate(parts) if part and low <= v[i, 2] <= high]
    if not skin:
        return shapes
    names = sorted({parts[i] for i in skin})
    skin = np.array(skin)
    skin_part = np.array([names.index(parts[i]) for i in skin])
    weight = np.where((normals[skin, 1] > 0.3) | (normals[skin, 2] > 0.4), 2.0, 1.0)  # the back and shoulder tops

    def reach(owner):
        """How far short of the skin a shape on this part stops (negative: out of it). The neck's only HEAD_MARGIN: the
        hair at the nape grows out of it and lies as close as on the scalp."""
        return HEAD_MARGIN if names[owner] == "neck" else margin

    # Candidates: points 1.5 to 5 cm under the skin, as spheres and as capsules joining two of them 3 to 16 cm apart.
    # Left and right match: candidates are made on the left half (and the middle) and each is taken with its mirror image.
    mid_x = body.head[0]
    stride = max(1, len(skin) // 900)
    seeds = [i for i in skin[::max(1, stride // 2)] if v[i, 0] <= mid_x + 0.01]
    cands = []  # (part index, a, b, r, the skin's outward normal where it was seeded)
    for depth in (0.015, 0.025, 0.035, 0.05):
        pts, owner, outs = [], [], []
        for i in seeds:
            q = v[i] - normals[i] * depth
            if inside(q) >= 0.6 * depth:
                pts.append(q)
                owner.append(names.index(parts[i]))
                outs.append(normals[i])
        if not pts:
            continue
        tree = KDTree(len(pts))
        for k, q in enumerate(pts):
            tree.insert(Vector(q), k)
        tree.balance()
        for k, q in enumerate(pts):
            cands.append((owner[k], q, q, inside(q) - reach(owner[k]), outs[k]))
            near = [j for (_, j, dist) in tree.find_range(Vector(q), 0.16) if j > k and dist >= 0.03 and owner[j] == owner[k]]
            for j in (rng.choice(near, size=min(6, len(near)), replace=False) if near else []):
                a, b = q, pts[j]
                r = min(inside(a + s * (b - a)) for s in np.linspace(0.0, 1.0, 7))
                if r > 0.0:
                    out = outs[k] + outs[j]
                    cands.append((owner[k], a, b, r - reach(owner[k]), out / max(np.linalg.norm(out), 1e-9)))
    cands = [c for c in cands if c[3] > 0.008]

    # How deep (m) hair could sink into each skin vertex before meeting each candidate: its distance to the shape, less
    # the shape's radius, less how far the shape is under that skin. Only the candidate's own part counts.
    sample = skin[:: max(1, len(skin) // 2500)]
    sample_part = np.array([names.index(parts[i]) for i in sample])
    sample_w = np.where((normals[sample, 1] > 0.3) | (normals[sample, 2] > 0.4), 2.0, 1.0)
    P = v[sample]
    cap = 0.05
    D = np.full((len(cands), len(sample)), cap, dtype=np.float32)
    def mirror(p):
        return np.array([2.0 * mid_x - p[0], p[1], p[2]])

    def mirror_part(name):
        return name[:-2] + ("_r" if name.endswith("_l") else "_l") if name.endswith(("_l", "_r")) else name

    def pair(cand):
        """The candidate and its mirror image (one shape if it is its own mirror)."""
        owner, a, b, r, out = cand
        twin = (names.index(mirror_part(names[owner])) if mirror_part(names[owner]) in names else owner, mirror(a), mirror(b), r,
                np.array([-out[0], out[1], out[2]]))
        same = np.allclose(twin[1], a, atol=0.004) and np.allclose(twin[2], b, atol=0.004) or (
            np.allclose(twin[1], b, atol=0.004) and np.allclose(twin[2], a, atol=0.004))
        return [cand] if same else [cand, twin]

    for k, cand in enumerate(cands):
        for owner, a, b, r, _ in pair(cand):
            mine = sample_part == owner
            ab = b - a
            tt = np.clip(((P[mine] - a) @ ab) / max(float(ab @ ab), 1e-12), 0.0, 1.0)
            D[k, mine] = np.minimum(D[k, mine], np.linalg.norm(P[mine] - (a + tt[:, None] * ab), axis=1) - r)
    current = np.full(len(sample), cap, dtype=np.float32)

    # The core. The shell alone is hollow, and a strand that got past it (a sudden turn, the simulation restarting in a
    # bent pose) stayed inside the body (PC, 2026-11-22: long hair sunk into a bare back mid-walk). Capsules down the
    # middle of the torso's depth in three columns, and along the neck, fill it, so whatever is inside is pushed out.
    def ray(origin, direction):
        loc, _, _, _ = bvh.ray_cast(Vector(origin), Vector(direction), 2.0)
        return None if loc is None else np.array(loc)

    def middle(x, z):
        front, back = ray((x, -1.0, z), (0, 1, 0)), ray((x, 1.0, z), (0, -1, 0))
        return None if front is None or back is None or back[1] <= front[1] else np.array([x, (front[1] + back[1]) / 2, z])

    core = []
    torso = names.index("torso") if "torso" in names else -1
    if torso >= 0:
        for f in (0.0, -0.5, 0.5):
            knots = []
            for z in np.linspace(low + 0.02, body.heights["shoulder"] - 0.01, 5):
                m = middle(mid_x, z)
                left = ray(m, (-1, 0, 0)) if m is not None else None
                right = ray(m, (1, 0, 0)) if m is not None else None
                knots.append(None if left is None or right is None else middle((left[0] + right[0]) / 2 + f * (right[0] - left[0]) / 2, z))
            for a, b in zip(knots[:-1], knots[1:]):
                if a is not None and b is not None:
                    r = min(inside(a + s_ * (b - a)) for s_ in np.linspace(0.0, 1.0, 7))
                    if r - margin > 0.02:
                        core.append((torso, a, b, r - margin, np.zeros(3)))
    if "neck" in names:
        a, b = body.neck + 0.15 * (body.head - body.neck), body.head - 0.1 * (body.head - body.neck)
        r = min(inside(a + s_ * (b - a)) for s_ in np.linspace(0.0, 1.0, 7))
        if r - HEAD_MARGIN > 0.01:
            core.append((names.index("neck"), a, b, r - HEAD_MARGIN, np.zeros(3)))
    for owner, a, b, r, out in core:
        mine = sample_part == owner
        ab = b - a
        tt = np.clip(((P[mine] - a) @ ab) / max(float(ab @ ab), 1e-12), 0.0, 1.0)
        current[mine] = np.minimum(current[mine], np.linalg.norm(P[mine] - (a + tt[:, None] * ab), axis=1) - r)
        shapes.append(("capsule", names[owner], np.array(a), np.array(b), float(r), out))

    def cost(d):
        return (np.clip(d - target, 0.0, None) * sample_w).sum(axis=-1)

    base = cost(current)
    count = np.array([len(pair(c)) for c in cands])
    while len(cands):
        totals = cost(np.minimum(D, current))
        gain = (base - totals) / count  # per shape spent
        gain[count > budget - len(shapes)] = -1.0
        best = int(np.argmax(gain))
        if gain[best] < 5e-5:
            break
        current = np.minimum(current, D[best])
        base = totals[best]
        for owner, a, b, r, out in pair(cands[best]):
            shapes.append(("sphere" if np.allclose(a, b) else "capsule", names[owner], np.array(a), np.array(b), float(r), np.array(out)))
    deep = current - 0.0
    # How much of the body's inside (neck to waist, arms out) no shape holds: a strand there would not be pushed out.
    lo, hi = np.array([v[skin, 0].min(), v[skin, 1].min(), low]), np.array([v[skin, 0].max(), v[skin, 1].max(), high])
    grid = lo + rng.random((4000, 3)) * (hi - lo)
    grid = np.array([g for g in grid if inside(g) > 0.006 and abs(g[0] - mid_x) < 0.17])
    held = np.zeros(len(grid), bool)
    for _, _, a, b, r, _ in shapes:
        ab = b - a
        tt = np.clip(((grid - a) @ ab) / max(float(ab @ ab), 1e-12), 0.0, 1.0)
        held |= np.linalg.norm(grid - (a + tt[:, None] * ab), axis=1) < r
    log("collision: %d shapes (%d filling the core); hair can sink into the skin (cm) median %.2f, 90%% %.2f, worst %.2f; "
        "inside the torso %.0f%% held by a shape" % (len(shapes), len(core), np.median(deep) * 100, np.percentile(deep, 90) * 100,
                                                      deep.max() * 100, held.mean() * 100 if len(grid) else 0.0))
    return shapes


def collision_morphs(body, shapes, keys, reach=0.012, share=85.0):
    """How each slider moves and grows the body's collision shapes (sneed 2026-11-28: long hair still through the
    shoulders). The sliders are morphs, which move no bones, so the shapes stayed where the base's skin is while broad
    shoulders, a heavy or masculine build or the ethnic base shapes moved the skin they guard 1.5 to 7 cm out past
    them, and resting hair sank that far into the shoulders and back. Per shape, the skin it guards (within `reach` of
    its surface, neck down to the waist): the slider's average move of that skin moves the shape, and the shape grows by
    how much further out the skin then lies (the `share` percentile, so a few outliers don't puff it up). The game adds
    them up by each person's morph weights (StrandHair.cpp). Returns {slider: [[shape index, grow cm, move x, y, z cm]]}
    in Unreal's axes, keeping only changes over a fifth of a millimetre; the head's shapes follow head_axes instead."""
    v = body.verts
    low = body.heights["waist"] - 0.03
    high = body.skull[2] - 0.5 * body.skull_r
    region = np.nonzero((v[:, 2] > low) & (v[:, 2] < high))[0]
    P = v[region]

    def seg_dist(X, a, b):
        ab = b - a
        t = np.clip(((X - a) @ ab) / max(float(ab @ ab), 1e-12), 0.0, 1.0)
        return np.linalg.norm(X - (a + t[:, None] * ab), axis=1)

    guarded = []
    for kind, part, a, b, r, out in shapes:
        guarded.append(np.nonzero(seg_dist(P, a, b) - r < reach)[0] if part != "head" else np.zeros(0, dtype=np.int64))
    flip = np.array([1.0, -1.0, 1.0])
    moves = {}
    for name, kv in keys:
        if name.startswith("Face_"):
            continue
        D = (kv - v)[region]
        if np.abs(D).max() < 2e-4:
            continue
        entries = []
        for i, ((kind, part, a, b, r, out), idx) in enumerate(zip(shapes, guarded)):
            if len(idx) < 3:
                continue
            m = D[idx].mean(0)
            grow = float(np.percentile(seg_dist(P[idx] + D[idx], a + m, b + m) - seg_dist(P[idx], a, b), share))
            if abs(grow) > 2e-4 or np.abs(m).max() > 2e-4:
                entries.append([i, round(grow * 100.0, 3)] + [round(float(x), 3) for x in m * 100.0 * flip])
        if entries:
            moves[name] = entries
    log("collision follows %d sliders (%s)" % (len(moves), ", ".join(sorted(moves)[:12])))
    return moves


def collision_entry(shape, head):
    """grooms.json's form of a collision shape: centimetres from the head bone in Unreal's axes (Blender x, -y, z)."""
    kind, part, a, b, r, out = shape
    cm = lambda p: [round(float(x), 2) for x in ((p - head) * 100.0 * np.array([1, -1, 1]))]
    entry = {"part": part, "centre_cm": cm((a + b) / 2), "radius_cm": round(r * 100.0, 2)}
    if np.linalg.norm(out) > 0.5:
        entry["out"] = [round(float(x), 3) for x in out * np.array([1, -1, 1])]
    if kind == "capsule":
        entry["a_cm"], entry["b_cm"] = cm(a), cm(b)
    return entry


# ---- the scalp ----------------------------------------------------------------------------------------------------------

# Hairline: (degrees round the head from the front, lowest elevation above the skull centre's height that grows hair).
HAIRLINE = [(0, 22), (30, 20), (55, 15), (75, 4), (90, 6), (105, -4), (125, -22), (150, -36), (180, -42)]


def hairline_elevation(az_deg):
    a = np.abs(az_deg)
    xs, ys = zip(*HAIRLINE)
    return np.interp(a, xs, ys)


def scalp_frame(body, p):
    d = p - body.skull
    r = np.linalg.norm(d, axis=-1, keepdims=True)
    d = d / np.maximum(r, 1e-9)
    az = np.degrees(np.arctan2(d[..., 0], -d[..., 1]))
    el = np.degrees(np.arcsin(np.clip(d[..., 2], -1, 1)))
    return az, el, r[..., 0]


def scatter_roots(body, count, rng):
    """Roots spread evenly over the scalp: points on the triangles inside the hairline, with their normals."""
    body.need(min(body.skull[2] - 1.35 * body.skull_r, body.head[2] - 0.01))
    v = body.verts
    t = body.tris
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    centre = (a + b + c) / 3.0
    az, el, r = scalp_frame(body, centre)
    lateral = np.abs(centre[:, 0] - body.skull[0])
    inside = (el > hairline_elevation(az)) & (r < body.skull_r * 1.35) & (centre[:, 2] > body.head[2] - 0.01)
    # Not the ears: anything standing out sideways from the skull low down.
    inside &= ~((lateral > body.skull_r * 0.93) & (el < 22))
    cross = np.cross(b - a, c - a)
    area = np.linalg.norm(cross, axis=1) * 0.5
    area[~inside] = 0.0
    log("scalp", int(inside.sum()), "triangles,", round(area.sum() * 1e4, 1), "cm2")
    pick = rng.choice(len(t), size=count, p=area / area.sum())
    u = rng.random(count)
    w = rng.random(count)
    flip = u + w > 1
    u[flip], w[flip] = 1 - u[flip], 1 - w[flip]
    roots = a[pick] + (b[pick] - a[pick]) * u[:, None] + (c[pick] - a[pick]) * w[:, None]
    normals = cross[pick] / np.linalg.norm(cross[pick], axis=1, keepdims=True)
    outward = np.einsum("ij,ij->i", normals, roots - body.skull) < 0
    normals[outward] *= -1
    return roots, normals


# ---- growing --------------------------------------------------------------------------------------------------------------

def unit(x):
    return x / np.maximum(np.linalg.norm(x, axis=-1, keepdims=True), 1e-9)


def tangent(dirs, normals):
    t = dirs - normals * np.einsum("ij,ij->i", dirs, normals)[:, None]
    return unit(t)


def flow_directions(body, style, roots, rng):
    """Where each strand is combed at its root: away from the parting (and a little back), or straight back."""
    part = style["part"]
    x = roots[:, 0] - body.skull[0]
    if part == "side":
        x = x - body.skull_r * 0.38
    side = np.sign(x)
    side[side == 0] = 1
    if part in ("middle", "side"):
        # A soft parting (sneed, 2026-11-22: "a central hair part that doesn't look good, more hair in the middle line"):
        # strands rooted within `parting_width` of the line are combed less to the side the nearer they are to it, and
        # some cross over onto the other side, so the line is covered and reads as a natural parting, not a bald stripe.
        width = style.get("parting_width", 0.014)
        side = np.clip(x / width + rng.normal(0, style.get("parting_cross", 0.6), len(x)), -1.0, 1.0)
    az, el, _ = scalp_frame(body, roots)
    front = np.clip(1.0 - np.abs(az) / 90.0, 0.0, 1.0)  # 1 at the forehead, 0 from the ears back
    top = np.clip((el - 10.0) / 50.0, 0.0, 1.0)          # 1 on the crown, 0 low on the head
    if part in ("middle", "side"):
        # Away from the parting over the top of the head (strands at the front swing back round the temples); lower
        # down the back and sides of the head, just down.
        lateral = (0.25 + 0.95 * front) * top * np.clip(1.4 - np.abs(az) / 130.0, 0.0, 1.0)
        f = side[:, None] * np.array([1.0, 0.0, 0.0]) * lateral[:, None] + BACK * (0.25 + 0.9 * front[:, None]) \
            + DOWN * (0.45 + 0.5 * (1 - top[:, None]))
    elif part == "fringe":
        # A fringe (grow_style): forward over the crown's front and down the forehead; the side locks straight down.
        f = -BACK * (0.9 * front[:, None] + 0.15) + DOWN * (0.35 + 0.5 * (1 - front[:, None]))
    elif part == "radial":
        # Straight out from a little below the skull centre (an afro): up on the crown, out at the sides and back.
        f = roots - radial_origin(body)
    else:
        f = np.tile(BACK, (len(roots), 1)) + DOWN * 0.6
    f += rng.normal(0, 0.06, f.shape)
    messy = style.get("messy", 0.0)
    if messy:
        # Tousled: each patch of hair a few centimetres across combed its own way (a smooth random field over the head,
        # so neighbouring strands agree and the hair goes in locks, not fuzz).
        f = unit(f) + messy * tousle_field(roots, rng, style.get("messy_size", 0.04))
    return unit(f)


def radial_origin(body):
    return body.skull - np.array([0.0, 0.0, 0.1 * body.skull_r])


def tousle_field(p, rng, size, waves=8):
    """A smooth random direction field: a sum of a few plane waves about `size` across, for each axis."""
    out = np.zeros_like(p)
    for axis in range(3):
        for _ in range(waves):
            k = unit(rng.normal(0, 1, 3)) * (2 * math.pi / size) * (0.7 + 0.6 * rng.random())
            out[:, axis] += np.sin(p @ k + rng.random() * 2 * math.pi)
    return out / math.sqrt(waves / 2)


def braid_offsets(t, bundle, braid, length, w_scale):
    """Where a strand sits across a three-strand plait at depth t (metres below the band): (sideways, back) offsets of its
    bundle's centre and the bundle's radius. The bundles weave as x = sin(a), y = sin(2a) / 2, a third of a turn apart,
    so each crosses over the middle in turn; they start together at the band, narrow towards the tie, and below the
    tie the ends come loose in a small tuft."""
    tie = max(length - braid["tuft"], 0.05)
    w = braid["width"] + (braid["width_tip"] - braid["width"]) * np.clip(t / tie, 0, 1)
    w = w * np.clip((t + 0.012) / 0.05, 0, 1) * w_scale                 # out of the band
    into_tie = np.clip((tie - t) / 0.025, 0, 1)                         # bunched at the tie
    a = 2 * math.pi * t / braid["period"] + 2 * math.pi * bundle / 3.0
    side = w * np.sin(a) * into_tie
    back = 0.55 * w * np.sin(2 * a) * into_tie
    radius = np.where(t < tie, np.maximum(0.5 * w, braid["tie_radius"] * (1 - into_tie) + 0.5 * w * into_tie),
                      braid["tie_radius"] + (braid["tuft_radius"] - braid["tie_radius"]) * np.clip((t - tie) / braid["tuft"], 0, 1))
    return side, back, radius


def braid_band(body, gather):
    """A braid's band at the nape: `up` from the skull centre's height, just off the back of the head as it is there."""
    z = body.skull[2] + gather["up"]
    loc, _, _, _ = body.bvh.ray_cast(Vector((body.skull[0], body.skull[1] + 0.5, z)), Vector((0.0, -1.0, 0.0)), 1.0)
    y = loc[1] if loc is not None else body.skull[1] + body.skull_r
    return np.array([body.skull[0], y + gather["band"] + gather["back"], z])


def braid_line(body, start, z_end, clearance, step=0.004):
    """The braid's middle from the band down to z_end: straight down, kept `clearance` off the back (it lies on the
    shoulder blades and hangs free where the back curves in). Returns points every `step` of height."""
    pts = [start]
    p = start.copy()
    while p[2] > z_end - 0.1:
        p = body.push_out(p + DOWN * step, clearance, clearance + 0.05)
        p[2] = pts[-1][2] - step  # height goes down evenly, so depth indexes it
        pts.append(p.copy())
    return np.array(pts), step


def brow_height(body):
    """Where a fringe ends (m): just above the brows, 1.4 cm over the top of the eyeballs; from the skull without eyes."""
    if getattr(body, "eyes", None) is not None:
        return float(body.eyes[1]) + 0.014
    return float(body.skull[2] - 0.15 * body.skull_r)


def fringe_roots(style, az, el):
    """Which roots grow the style's fringe (its "fringe_part"): the front of the hairline, `band` degrees up from it,
    across `width` degrees either side of the middle, and the side locks in front of the ears."""
    fr = style.get("fringe_part")
    if not fr:
        return np.zeros(len(az), dtype=bool), np.zeros(len(az), dtype=bool)
    above = el - hairline_elevation(az)
    bangs = (np.abs(az) < fr["width"]) & (above < fr["band"])
    locks = (np.abs(az) >= fr.get("locks_from", fr["width"])) & (np.abs(az) < fr.get("locks_to", 0.0)) & (above < fr.get("locks_band", 0.0))
    return bangs, locks


def grow(body, style, rng, count_scale):
    count = max(200, int(style["count"] * count_scale))
    roots, normals = scatter_roots(body, count, rng)
    az, el, _ = scalp_frame(body, roots)
    # A style with a fringe grows in two passes (grow_style): the fringe's roots, or all the others.
    if style.get("fringe_part") and style.get("_pass"):
        bangs, locks = fringe_roots(style, az, el)
        keep = {"bangs": bangs, "locks": locks, "rest": ~(bangs | locks)}[style["_pass"]]
        roots, normals, az, el = roots[keep], normals[keep], az[keep], el[keep]
    n = len(roots)
    segs = int(style["segments"])
    side_dist = np.abs(roots[:, 0] - body.skull[0]) / 0.18
    hat = style.get("_hat")
    hat_z = body.skull[2] + hat["brim"] if hat else None
    hat_gap = hat["gap"] if hat else 0.0
    radial = style["part"] == "radial"

    # Length: down to a height on the body (a soft U: longer in the middle of the back), or a set length, or (an afro) out
    # to a rounded shell round the head.
    if radial:
        shape = style["shape"]
        shell_c = body.skull + np.array([0.0, shape.get("back", 0.0), shape.get("up", 0.0)])
        shell_r = (body.skull_r + style["puff"]) * np.array(shape.get("scale", [1.0, 1.0, 1.0]))
        shell_cut = 1.0 + rng.normal(0, shape.get("rough", 0.03), n)
        z_end = np.full(n, -1e9)
        max_len = style["puff"] * 1.7 + 0.02 + (body.skull_r * 1.8 if hat else 0.0)  # under a hat: down the scalp first
        lengths = np.full(n, max_len)
        segs = int(math.ceil(max_len / style["seg_len"]))
    elif style.get("_z_end") is not None:
        # A fringe (grow_style): cut bluntly at one height, a few millimetres of spread.
        z_end = style["_z_end"] + rng.normal(0, style.get("_z_spread", 0.0015), n)
        max_len = style["length"]
        lengths = np.full(n, max_len)
    elif "to" in style:
        z_end = body.heights[style["to"]] + style.get("u_cut", 0.0) * np.clip(side_dist, 0, 1.5) ** 2
        z_end += rng.normal(0, 0.006, n)
        max_len = (body.top - z_end.min()) * 1.55 + 0.12
        lengths = np.full(n, max_len)
    else:
        z_end = np.full(n, -1e9)
        lengths = np.full(n, style["length"])
        short_sides = style.get("shorter_sides", 0.0)
        lengths *= 1.0 - short_sides * np.clip((40 - el) / 60.0, 0, 1)  # sides and nape cut shorter
        lengths *= 1.0 + rng.normal(0, style.get("length_spread", 0.06), n)
        max_len = lengths.max()
    seg_len = max_len / segs

    # Each strand stands off the body by its own small distance: the layers that give the hair its volume.
    # Most strands lie near the scalp and fewer further out, within a layer no thicker than MAX_LAYER (the same rule for
    # every style, so any new style sits on the head as real hair does: no hairline or scalp showing, no helmet).
    layer = min(style["lift"] * 0.75 + style["volume"], MAX_LAYER)
    clearance = style.get("_clearance", MIN_CLEARANCE) + layer * rng.random(n) ** 1.6

    flow = flow_directions(body, style, roots, rng)
    gather = style.get("gather")
    braid = gather.get("braid") if gather else None
    twin_tails = gather.get("twin") if gather else None
    if gather:
        if braid:
            # A braid gathers low at the nape; each strand goes to the part of the band on its own side of the head
            # (crown hair to the top, the left side to the left), so the three bundles take neighbouring hair.
            g_centre = braid_band(body, gather)
            rel = roots - g_centre
            ang = np.arctan2(rel[:, 2], rel[:, 0])
            rad = np.sqrt(rng.random(n))
            disc = np.c_[np.cos(ang) * rad, np.sin(ang) * rad]
            bundle = np.floor(((ang + math.pi / 2) % (2 * math.pi)) / (2 * math.pi / 3)).astype(int)  # 0 top, then round
            local = rng.normal(0, 1, (n, 2))
            local = local / np.linalg.norm(local, axis=1, keepdims=True) * np.sqrt(rng.random(n))[:, None]
            braid_len = g_centre[2] - float(np.median(z_end))
            line, line_step = braid_line(body, g_centre, float(z_end.min()), braid["width"] * 1.1 + 0.006)
            w_scale = 1.0 + rng.normal(0, 0.02)
        else:
            g_centre = body.skull + np.array([0.0, body.skull_r + gather["back"], gather["up"]])
            twin = gather.get("twin")
            if twin:
                # Twin tails (pigtails, sneed 2026-12-08): a parting down the middle, each strand combed to the band on its
                # own side of the head, above and a little behind the ear, and the two tails hanging from there.
                side = np.where(roots[:, 0] >= body.skull[0], 1.0, -1.0)
                twin_side = side
                twin_back = back_profile(body)
                if "el" in twin:
                    # Tied high (sneed 2026-12-10, his reference: high twin tails): the tie sits `out` off the scalp at
                    # elevation `el` and azimuth `az` (90 straight out to the side, more is behind).
                    a, e = np.radians(twin["az"]), np.radians(twin["el"])
                    d = np.array([math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)])
                    loc, _, _, _ = body.bvh.ray_cast(Vector(tuple(body.skull + d * body.skull_r * 1.6)), Vector(tuple(-d)), 1.0)
                    reach = (body.skull_r * 1.6 - (loc - Vector(tuple(body.skull + d * body.skull_r * 1.6))).length) if loc is not None else body.skull_r
                    tie = d * (reach + twin.get("out", 0.012))
                    g_centre = body.skull[None, :] + np.c_[side * abs(tie[0]), np.full(n, tie[1]), np.full(n, tie[2])]
                else:
                    g_centre = body.skull[None, :] + np.c_[side * body.skull_r * twin["side"],
                                                             np.full(n, body.skull_r * twin["behind"] + gather["back"]),
                                                             np.full(n, gather["up"])]
            disc = rng.normal(0, 1, (n, 2))
            disc = disc / np.linalg.norm(disc, axis=1, keepdims=True) * np.sqrt(rng.random(n))[:, None]
        band_target = g_centre + np.c_[disc[:, 0] * gather["band"], np.zeros(n), disc[:, 1] * gather["band"]]
        tail_offset = np.c_[disc[:, 0], disc[:, 1] * 0.6, np.zeros(n)] * gather["tail_spread"]
        in_tail = np.zeros(n, dtype=bool)
        tail_depth = np.zeros(n)

    # Which side of the shoulders a long strand falls: in front only from the front of the sides of the head.
    in_front = (np.abs(az) > 35) & (np.abs(az) < 80) & (el < 25) & (rng.random(n) < style.get("front_share", 0.6))
    pts = np.zeros((n, segs + 1, 3))
    pts[:, 0] = roots + normals * 0.0005
    d = unit(normals * style.get("rise", 0.25) + tangent(flow, normals))
    if gather:
        d = unit(normals * 0.3 + tangent(unit(band_target - roots), normals))
    arc = np.zeros(n)
    end_idx = np.full(n, segs)
    alive = np.ones(n, dtype=bool)
    stiff = style["stiffness"] ** (seg_len / 0.01)  # the style's stiffness is per centimetre of strand
    grav = style["gravity"]
    back = style.get("back", 0.0)
    hug_w = style.get("hug", 1.0)  # how flat the hair lies along the scalp (1 flat; less stands up, a messy cut)
    reach = float(clearance.max() + seg_len * 2.5)
    # Under a hat: everything above the brim lies pressed within a few millimetres of the scalp, then hangs below it.
    t0 = time.time()
    for k in range(1, segs + 1):
        p = pts[:, k - 1]
        az_p, el_p, r_p = scalp_frame(body, p)
        n_here = unit(p - body.skull)
        on_head = r_p < body.skull_r * 1.6
        w_flow = np.exp(-arc / 0.11)
        hug = (r_p < body.skull_r * 1.3) & (p[:, 2] > body.neck[2])
        if gather:
            to_band = band_target - p
            reached = np.linalg.norm(to_band, axis=1) < seg_len * 1.2
            if braid:
                # Into the plait at the band even if not at its own spot there, and anything still wandering after
                # 40 cm (a strand caught round an ear) joins it too, so no loose strand hangs beside the braid.
                reached |= (np.linalg.norm(g_centre - p, axis=1) < gather["band"] + seg_len * 1.5) | (arc > 0.4)
            elif twin_tails:
                # Twin tails the same way (a strand that missed its own spot on the band went on steering sideways off the
                # head, the wings in the first preview): near its band, or still wandering after 25 cm, it joins the tail.
                reached |= (np.linalg.norm(g_centre - p, axis=1) < gather["band"] + seg_len * 1.5) | (arc > 0.25)
            newly = reached & ~in_tail
            in_tail |= reached
            desired = np.where(in_tail[:, None], 0, tangent(unit(to_band), n_here))
            # In the tail: down from the band, spreading out a little, then narrowing towards the ends.
            tail_depth = np.where(in_tail, tail_depth + np.where(newly, 0, seg_len), 0)
            spread = np.minimum(1.0, (tail_depth + seg_len) / 0.06) * (1.0 - 0.35 * np.minimum(1.0, tail_depth / 0.5))
            target = g_centre + DOWN[None, :] * (tail_depth + seg_len)[:, None] + tail_offset * spread[:, None] + BACK * 0.01
            if twin_tails:
                target = twin_tail_path(body, g_centre, tail_depth + seg_len, twin_side, twin_back,
                                        **{k: twin[k] for k in ("sweep", "sweep_len", "gap", "inner", "fall") if k in twin}) + tail_offset * spread[:, None]
            if braid:
                t = tail_depth + seg_len
                side, bk, radius = braid_offsets(t, bundle, braid, braid_len, w_scale)
                mid = line[np.minimum((t / line_step).astype(int), len(line) - 1)]
                # Round bundles: each strand's spot across its bundle is taken square to the bundle's own direction.
                ahead = unit(np.c_[(braid_offsets(t + 0.002, bundle, braid, braid_len, w_scale)[0] - side) / 0.002,
                                   (braid_offsets(t + 0.002, bundle, braid, braid_len, w_scale)[1] - bk) / 0.002, -np.ones(n)])
                e1 = unit(np.cross(ahead, BACK))
                e2 = np.cross(ahead, e1)
                target = mid + np.c_[side, bk, np.zeros(n)] + (e1 * local[:, :1] + e2 * local[:, 1:]) * radius[:, None]
            desired = np.where(in_tail[:, None], unit(target - p), desired)
            step_stiff = np.where(in_tail, 0.35, stiff)
        elif radial:
            # Out from the head, sagging a little; under a hat first combed down along the scalp to the brim.
            out = unit(p - radial_origin(body))
            desired = unit(out + DOWN * style.get("droop", 0.1))
            if hat_z is not None:
                under = p[:, 2] > hat_z
                desired = np.where(under[:, None], tangent(np.broadcast_to(DOWN + BACK * 0.2, n_here.shape), n_here), desired)
                hug = under
            else:
                hug = np.zeros(n, dtype=bool)
            step_stiff = np.full(n, stiff)
        else:
            flow_t = np.where(on_head[:, None], tangent(flow, n_here), flow)
            # Below the head: the ground, a little back (behind the shoulders), and hair behind the body leans onto it.
            behind = (p[:, 1] > body.neck[1] + 0.02) & (p[:, 2] < body.neck[2])
            g = DOWN + BACK * back * (1 - w_flow[:, None]) - BACK * (style.get("cling", 0.35) * behind)[:, None]
            desired = unit(flow_t * (w_flow[:, None] * 1.6) + unit(g) * (1 - w_flow[:, None]) * (0.4 + grav * 3))
            # Past the shoulders: each strand was given a side at its root (most go behind the shoulders, some from in
            # front of the ears fall in front); below the ears it is drawn that way and in towards the middle, so it
            # clears the shoulder instead of landing on it and running down the arm.
            low = np.clip((body.skull[2] - body.skull_r * 0.3 - p[:, 2]) / 0.06, 0, 1)
            lat = p[:, 0] - body.neck[0]
            wide = np.clip((np.abs(lat) - body.shoulder_hair * 0.55) / 0.06, 0, 1)
            clear = np.where(in_front, p[:, 1] > body.neck[1] - 0.09, p[:, 1] < body.neck[1] + 0.07)
            side_pull = np.where(in_front, -1.0, 1.0)[:, None] * BACK * (1.4 * clear)[:, None]
            inward = -np.sign(lat)[:, None] * np.array([1.0, 0.0, 0.0]) * np.clip((np.abs(lat) - body.shoulder_hair) / 0.05, 0, 1)[:, None]
            desired = unit(desired + (side_pull * wide[:, None] + inward) * low[:, None])
            step_stiff = np.full(n, stiff)
        # On the head the strand lies along the scalp (its distance off the skin gives the volume); below it, it bends
        # towards where it is pulled only as stiff as the style says.
        if hug_w >= 1.0 or radial:
            d = np.where(hug[:, None], tangent(d, n_here), d)
        else:
            d = np.where(hug[:, None], unit(d * (1 - hug_w) + tangent(d, n_here) * hug_w), d)
        step_stiff = np.where(hug, np.minimum(step_stiff, 0.55), step_stiff)
        d = unit(step_stiff[:, None] * d + (1 - step_stiff[:, None]) * desired)
        q = p + d * seg_len
        # Keep it out of the face: anything in front of the face is moved out to the side.
        rel = q - body.skull
        face_top = style["_face_top"] if style.get("_face_top") is not None else body.skull[2] + body.skull_r * 0.25
        face = (rel[:, 1] < -body.skull_r * 0.55) & (np.abs(rel[:, 0]) < body.skull_r * 0.8) & \
               (q[:, 2] > body.heights["chin"] - 0.03) & (q[:, 2] < face_top) & (gather is None)
        if face.any():
            sgn = np.sign(rel[face, 0])
            sgn[sgn == 0] = 1
            q[face, 0] = body.skull[0] + sgn * body.skull_r * 0.8
        # Out of the body, to the strand's own distance off the skin.
        for i in np.nonzero(alive)[0]:
            q[i] = body.keep(q[i], clearance[i], reach, hat_z, hat_gap)
        d = unit(q - p)
        q = p + d * seg_len
        # Below the neck hair does not spread outwards over the shoulders (the push out of a sloping shoulder would
        # otherwise walk it down the arm): it may only widen slowly; it finds its way round in front or behind.
        lat_p = p[:, 0] - body.neck[0]
        lat_q = q[:, 0] - body.neck[0]
        cap = np.abs(lat_p) + 0.12 * seg_len
        spread = (p[:, 2] < body.neck[2]) & (np.abs(lat_q) > cap)
        q[spread, 0] = body.neck[0] + np.sign(lat_q[spread]) * cap[spread]
        for i in np.nonzero(alive)[0]:
            q[i] = body.keep(q[i], clearance[i], reach, hat_z, hat_gap)
        lat_q = q[:, 0] - body.neck[0]
        spread = (p[:, 2] < body.neck[2]) & (np.abs(lat_q) > cap)
        q[spread, 0] = body.neck[0] + np.sign(lat_q[spread]) * cap[spread]
        if braid:
            # In the plait every strand is placed exactly (its middle line is already kept off the back).
            q = np.where(in_tail[:, None], target, q)
        pts[:, k] = np.where(alive[:, None], q, p)
        arc += seg_len
        done = alive & ((q[:, 2] <= z_end) | (arc >= lengths - 1e-6))
        if radial:
            done |= alive & (np.sqrt((((q - shell_c) / shell_r) ** 2).sum(1)) >= shell_cut)
            if hat_z is not None:
                # Under a hat only the hair behind the ears puffs out below the brim; in front of them it ends there
                # (it would otherwise come down the temples and puff over the cheeks).
                done |= alive & (np.abs(az) < 100) & (q[:, 2] < hat_z - 0.004)
        end_idx[done] = k
        alive &= ~done
        if not alive.any():
            break
    log("grown", n, "strands,", segs, "segments of", round(seg_len * 100, 2), "cm in", round(time.time() - t0, 1), "s")
    return pts, end_idx, roots, seg_len


def back_profile(body, reach=0.13):
    """How far back the body's back stands (its largest y, MakeHuman faces -y) at each height below the neck, for the
    hair that hangs behind it: (heights rising, back y at each)."""
    body.need(body.heights["waist"] - 0.07)
    v = body.verts
    near = np.abs(v[:, 0] - body.neck[0]) < reach
    zs = np.arange(body.heights["waist"] - 0.05, body.neck[2] + 0.02, 0.02)
    ys = np.full(len(zs), np.nan)
    for i, z in enumerate(zs):
        band = near & (np.abs(v[:, 2] - z) < 0.012)
        if band.any():
            ys[i] = v[band, 1].max()
    have = ~np.isnan(ys)
    if not have.any():
        return zs, np.full(len(zs), body.neck[1] + 0.06)
    return zs, np.interp(zs, zs[have], ys[have])


def twin_tail_path(body, tie, depth, side, back, sweep=0.1, sweep_len=0.07, gap=0.025, inner=0.055, fall=0.18):
    """Where each twin tail's middle is `depth` metres down from its tie (n, 3): swept back from the tie (up to `sweep`,
    most of it in the first `sweep_len`) and then hanging behind the shoulders, `gap` off the back and drawn in to
    `inner` (for a 1.67 m body) either side of the spine (sneed 2026-12-09: the pigtails lay on the chest; "it should
    be backwards and slightly off the back"). back: back_profile(body)."""
    zs, ys = back
    z = tie[:, 2] - depth * 0.94
    y = tie[:, 1] + sweep * (1.0 - np.exp(-depth / sweep_len))
    below = z < body.neck[2]
    y = np.where(below, np.maximum(y, np.interp(z, zs, ys) + gap), y)
    to = body.neck[0] + side * inner * body.height / 1.67
    x = tie[:, 0] + (to - tie[:, 0]) * np.clip(depth / fall, 0.0, 1.0)
    return np.c_[x, y, z]


def grow_style(body, style, rng, count_scale):
    """grow + comb, and for a style with a "fringe_part" (pigtails with bangs, sneed 2026-12-10) the fringe grown on its
    own: blunt bangs combed forward down the forehead and cut just above the brows (brow_height, never over the eyes),
    thin side locks in front of the ears down to the chin, then the rest of the style from the other roots. The passes
    are joined into one groom (each strand keeps its own points; shorter ones are padded with their last point)."""
    fr = style.get("fringe_part")
    if not fr or style.get("_mh_under"):
        pts, end_idx, roots, seg_len = grow(body, style, rng, count_scale)
        return comb(body, style, pts, end_idx, roots, rng, seg_len), end_idx, roots, seg_len
    passes = [dict(style, _pass="rest")]
    brow = brow_height(body)
    fringe = {k: v for k, v in style.items() if k not in ("to", "gather", "u_cut")}
    fringe.update(part="fringe", segments=fr.get("segments", 24), length=fr["length"], stiffness=fr.get("stiffness", 0.8),
                  gravity=fr.get("gravity", 0.5), clump=fr.get("clump", 0.3), clump_size=fr.get("clump_size", 0.006),
                  frizz=fr.get("frizz", 0.0004), length_spread=0.0, shorter_sides=0.0)
    passes.append(dict(fringe, _pass="bangs", _z_end=brow, _face_top=brow - 0.004, rise=0.1))
    if fr.get("locks_to"):
        passes.append(dict(fringe, _pass="locks", _z_end=body.heights["chin"] + fr.get("locks_above_chin", 0.0), length=fr["locks_length"],
                           segments=fr.get("locks_segments", 40), _z_spread=0.01, front_share=1.0))
    got = []
    for p in passes:
        pts, end_idx, roots, seg_len = grow(body, p, rng, count_scale)
        if len(roots):
            got.append((comb(body, p, pts, end_idx, roots, rng, seg_len), end_idx, roots, seg_len, p["_pass"]))
    k1 = max(g[0].shape[1] for g in got)
    out_pts, out_end, out_roots = [], [], []
    for pts, end_idx, roots, seg_len, name in got:
        if pts.shape[1] < k1:
            pts = np.concatenate([pts, np.repeat(pts[:, -1:], k1 - pts.shape[1], axis=1)], axis=1)
        out_pts.append(pts)
        out_end.append(end_idx)
        out_roots.append(roots)
        log(style.get("_name", "fringe style"), name, len(roots), "strands")
    return np.concatenate(out_pts), np.concatenate(out_end), np.concatenate(out_roots), got[0][3]


def comb(body, style, pts, end_idx, roots, rng, seg_len):
    """Clumps, waves and frizz, then once more out of the body."""
    n, k1, _ = pts.shape
    idx = np.arange(k1)[None, :]
    frac = np.clip(idx / np.maximum(end_idx[:, None], 1), 0, 1)
    # Clumps: a strand every clump_size or so is a clump's centre; the others are drawn towards it towards their tips.
    size = style["clump_size"]
    area = 4 * math.pi * body.skull_r ** 2 * 0.45
    centres_n = max(1, min(n, int(area / (size * size))))
    centre_ids = rng.choice(n, size=centres_n, replace=False)
    tree = KDTree(centres_n)
    for j, cid in enumerate(centre_ids):
        tree.insert(Vector(roots[cid]), j)
    tree.balance()
    clump_of = np.array([tree.find(Vector(r))[1] for r in roots])
    centre = centre_ids[clump_of]
    amount = style["clump"] * (0.7 + 0.6 * rng.random(n))
    pull = (amount[:, None] * frac ** 1.3)[..., None]
    cidx = np.minimum(np.broadcast_to(idx, (n, k1)), end_idx[centre][:, None])
    centre_pts = pts[centre[:, None], cidx]
    out = pts + pull * (centre_pts - pts)
    # Waves: the same for a whole clump, growing in from the first 12 cm.
    if style.get("wave", 0.0) > 0:
        period = style.get("wave_period", 0.09)
        phase = rng.random(centres_n)[clump_of] * 2 * math.pi
        s = idx * seg_len
        amp = style["wave"] * np.clip((s - 0.12) / 0.15, 0, 1)
        tang = np.gradient(out, axis=1)
        side = unit(np.cross(tang, np.array([0.0, 0.0, 1.0])) + 1e-6)
        wave = np.sin(phase[:, None] + 2 * math.pi * s / period) * amp
        out = out + side * wave[..., None] + np.cross(unit(tang), side) * (0.4 * np.cos(phase[:, None] + 2 * math.pi * s / period) * amp)[..., None]
    # Coils (an afro): each strand winds in a tight spiral of its own about its path, from just out of the skin.
    if style.get("coil", 0.0) > 0:
        period = style["coil_period"] * (0.75 + 0.5 * rng.random(n))
        phase = rng.random(n) * 2 * math.pi
        s = idx * seg_len
        amp = style["coil"] * (0.7 + 0.6 * rng.random(n))[:, None] * np.clip(s / 0.006, 0, 1)
        if style.get("_hat"):
            amp = amp * (out[..., 2] < body.skull[2] + style["_hat"]["brim"])  # no coils pressed under the hat
        tang = unit(np.gradient(out, axis=1))
        ref = np.where((np.abs(tang[..., 2]) > 0.9)[..., None], np.array([1.0, 0.0, 0.0]), np.array([0.0, 0.0, 1.0]))
        side = unit(np.cross(tang, ref))
        bi = np.cross(tang, side)
        ang = phase[:, None] + 2 * math.pi * s / period[:, None]
        out = out + side * (np.cos(ang) * amp)[..., None] + bi * (np.sin(ang) * amp)[..., None]
    # Frizz: a little random wander, more towards the tips.
    out = out + rng.normal(0, 1, out.shape) * (style["frizz"] * frac ** 1.5)[..., None]
    out[:, 0] = pts[:, 0]
    # Out of the body again (clumping and waves can pull a strand in).
    reach = 0.03
    hat = style.get("_hat")
    hat_z = body.skull[2] + hat["brim"] if hat else None
    hat_gap = hat["gap"] if hat else 0.0
    for i in range(n):
        for k in range(1, end_idx[i] + 1):
            out[i, k] = body.keep(out[i, k], MIN_CLEARANCE, reach, hat_z, hat_gap)
    return out


def clear_of_shapes(pts, end_idx, shapes, clear=SHAPE_CLEAR):
    """Every point of the hair (not its root) moved out of the body's collision shapes to `clear` past their surface, so
    the hair at rest never starts inside the barrier the physics keeps it out of (which would throw it out, or let it
    fight the shapes). The head's spheres are left out: the scalp hair lies at least MIN_CLEARANCE off the skin, past them.
    Returns the points and how many moved."""
    pts = pts.copy()
    n, k1, _ = pts.shape
    valid = np.arange(k1)[None, :] <= end_idx[:, None]
    valid[:, 0] = False
    moved = np.zeros((n, k1), bool)
    body_shapes = [sh for sh in shapes if sh[1] != "head"]
    for _ in range(2):  # where two shapes overlap, out of one can be into the other
        for _, _, a, b, r, out in body_shapes:
            reach = r + clear
            lo = np.minimum(a, b) - reach
            hi = np.maximum(a, b) + reach
            near = valid & np.all((pts > lo) & (pts < hi), axis=2)
            if not near.any():
                continue
            ii, kk = np.nonzero(near)
            q = pts[ii, kk]
            ab = b - a
            tt = np.clip(((q - a) @ ab) / max(float(ab @ ab), 1e-12), 0.0, 1.0)
            on = a + tt[:, None] * ab
            d = q - on
            dist = np.linalg.norm(d, axis=1)
            hit = dist < reach
            if not hit.any():
                continue
            fallback = out if np.linalg.norm(out) > 0.5 else np.array([0.0, 1.0, 0.0])
            dirs = np.where((dist > 1e-6)[:, None], d / np.maximum(dist, 1e-9)[:, None], fallback)
            q[hit] = on[hit] + dirs[hit] * reach
            pts[ii, kk] = q
            moved[ii[hit], kk[hit]] = True
    return pts, int(moved.sum())


def choose_guides(body, pts, end_idx, roots, rng, share=GUIDE_SHARE):
    """The strands the physics will move (Unreal "guides"; the drawn strands each follow their nearest one): the hair is
    split into patches round random strands, and each patch's guide is its innermost strand (the least distance to the
    skin along its length), so every drawn strand lies on or over its guide. Returns their indices."""
    n = len(pts)
    count = max(32, int(n * share))
    seeds = rng.choice(n, size=min(n, count), replace=False)
    tree = KDTree(len(seeds))
    for j, i in enumerate(seeds):
        tree.insert(Vector(roots[i]), j)
    tree.balance()
    patch = np.array([tree.find(Vector(r))[1] for r in roots])
    # How far each strand lies off the skin: the mean over 8 points from just past the root to its tip.
    depth = np.empty(n)
    for i in range(n):
        ks = np.unique(np.linspace(1, max(1, end_idx[i]), 8).astype(int))
        total = 0.0
        for k in ks:
            loc, _, _, dist = body.bvh.find_nearest(Vector(pts[i, k]), 0.2)
            total += dist if loc is not None else 0.2
        depth[i] = total / len(ks)
    best = {}
    for i in range(n):
        p = patch[i]
        if p not in best or depth[i] < depth[best[p]]:
            best[p] = i
    guides = np.array(sorted(best.values()))
    log("guides: %d (one per %.0f strands), innermost of their patch: %.1f mm off the skin on average (all strands %.1f mm)"
        % (len(guides), n / max(1, len(guides)), depth[guides].mean() * 1000, depth.mean() * 1000))
    return guides


# ---- writing --------------------------------------------------------------------------------------------------------------

def make_curves(name, pts, end_idx, origin, style, guides=None):
    """The strands as Blender hair curves (relative to `origin`). `guides` (indices): copies of those strands are added at
    the end with the curve attribute groom_guide 1 (the drawn strands have 0), which Unreal's groom import reads as the
    guides its physics moves (the HairGroomsCommandlet then uses them instead of picking its own)."""
    if guides is not None and len(guides):
        pts = np.concatenate([pts, pts[guides]])
        end_idx = np.concatenate([end_idx, end_idx[guides]])
    curves = bpy.data.hair_curves.new(name)
    sizes = (end_idx + 1).tolist()
    curves.add_curves(sizes)
    # Straight segments between the points (Blender's hair curves are Catmull-Rom by default, which the Alembic file
    # carries as cubic curves with knots; Unreal's reader tripped over their knot counts, PC 2026-11-21).
    curves.set_types(type="POLY")
    flat = np.concatenate([pts[i, : end_idx[i] + 1] - origin for i in range(len(pts))])
    curves.position_data.foreach_set("vector", flat.astype(np.float32).ravel())
    radius = np.concatenate([np.linspace(style["width_root"], style["width_tip"], s) * 0.5 for s in sizes]).astype(np.float32)
    attr = curves.attributes.get("radius") or curves.attributes.new("radius", "FLOAT", "POINT")
    attr.data.foreach_set("value", radius)
    if guides is not None and len(guides):
        flag = np.zeros(len(sizes), dtype=np.int32)
        flag[len(sizes) - len(guides):] = 1
        curves.attributes.new("groom_guide", "INT", "CURVE").data.foreach_set("value", flag)
    obj = bpy.data.objects.new(name, curves)
    bpy.context.scene.collection.objects.link(obj)
    return obj, len(flat)


def export_abc(obj, path):
    """Writes the curves in centimetres. The points and the widths are scaled here: Blender's own global_scale only puts a
    scale on the transform, which Unreal applies to the points but not to the widths, so the hair came in 100 times too
    thin (PC, 2026-11-21: "almost bald, a thin fuzz")."""
    curves = obj.data
    n = len(curves.position_data)
    pos = np.empty(n * 3, dtype=np.float32)
    curves.position_data.foreach_get("vector", pos)
    rad = np.empty(n, dtype=np.float32)
    curves.attributes["radius"].data.foreach_get("value", rad)
    curves.position_data.foreach_set("vector", pos * 100.0)
    curves.attributes["radius"].data.foreach_set("value", rad * 100.0)
    for o in bpy.context.scene.objects:
        o.select_set(o == obj)
    bpy.context.view_layer.objects.active = obj
    # Blender's own axes become Alembic's Y up; Unreal's default groom import turns them back.
    bpy.ops.wm.alembic_export(filepath=path, selected=True, start=1, end=1, global_scale=1.0, evaluation_mode="RENDER")
    curves.position_data.foreach_set("vector", pos)  # back to metres for the preview
    curves.attributes["radius"].data.foreach_set("value", rad)


def preview(body_obj_verts, tris, hair_obj, origin, path, head, colour=(0.09, 0.055, 0.03), cap=None):
    scene = bpy.context.scene
    extra = []
    if cap:
        # A plain cap on the head for the under-a-hat versions: a sphere just over the pressed hair, cut at the brim.
        centre, radius, brim = cap
        bpy.ops.mesh.primitive_uv_sphere_add(radius=radius, location=tuple(centre), segments=48, ring_count=24)
        hat = bpy.context.active_object
        for v in hat.data.vertices:
            if v.co.z < brim:
                v.co.z = brim
        felt = bpy.data.materials.new("Felt")
        felt.use_nodes = True
        felt.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.12, 0.16, 0.10, 1)
        hat.data.materials.append(felt)
        extra.append(hat)
    mesh = bpy.data.meshes.new("PreviewBody")
    mesh.from_pydata([tuple(v - origin) for v in body_obj_verts], [], [tuple(t) for t in tris])
    mesh.shade_smooth() if hasattr(mesh, "shade_smooth") else None
    body = bpy.data.objects.new("PreviewBody", mesh)
    scene.collection.objects.link(body)
    skin = bpy.data.materials.new("Skin")
    skin.use_nodes = True
    skin.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.8, 0.6, 0.5, 1)
    body.data.materials.append(skin)
    hair_mat = bpy.data.materials.new("Hair")
    hair_mat.use_nodes = True
    nodes = hair_mat.node_tree.nodes
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfHairPrincipled")
    bsdf.parametrization = "MELANIN"
    bsdf.inputs["Melanin"].default_value = 0.65
    bsdf.inputs["Melanin Redness"].default_value = 0.45
    hair_mat.node_tree.links.new(bsdf.outputs[0], out.inputs["Surface"])
    hair_obj.data.materials.append(hair_mat)
    world = bpy.data.worlds.new("W")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.6, 0.65, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.6
    scene.world = world
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(30))
    scene.collection.objects.link(sun)
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 420
    scene.render.resolution_y = 640
    scene.render.film_transparent = False
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    cam.data.lens = 50
    scene.collection.objects.link(cam)
    scene.camera = cam
    shots = []
    # The head bone is the origin: close-ups of the head from the front, side and back, then the whole length behind.
    views = (("front", 25.0, 0.07, 0.75), ("side", 90.0, 0.03, 0.85), ("back", 160.0, 0.03, 0.85), ("full", 200.0, -0.30, 2.3))
    for name, ang, height, dist in views:
        a = math.radians(ang)
        target = Vector((0.0, 0.0, height))
        cam.location = target + Vector((math.sin(a) * dist, -math.cos(a) * dist, 0.08))
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        f = path.replace(".png", "_%s.png" % name)
        scene.render.filepath = f
        bpy.ops.render.render(write_still=True)
        shots.append(f)
    bpy.data.objects.remove(body)
    for o in extra:
        bpy.data.objects.remove(o)
    bpy.data.objects.remove(sun)
    bpy.data.objects.remove(cam)
    return shots


def metahuman_fit(body, mh_dir):
    """The MetaHuman head (the one its grooms were made on) lined up with this body's head (mh_hair_import.fit_head)."""
    body.need(body.skull[2] - 0.16)
    mh_points, _, mh_head = mh_hair_import.load_head(os.path.join(mh_dir, "mesh_head.json"))
    fit = mh_hair_import.fit_head(mh_points, mh_head, body.verts, body.head,
                                  lambda p: body.nearest_skin(p)[0], log=log)
    log("MetaHuman head on this head:", fit.describe())
    return fit


def press_under_hat(body, pts, hat):
    """The under-a-hat version of an imported style: above the brim every point pressed to within the hat's gap of the
    scalp (as grow() presses grown hair), below it hanging as it was."""
    hat_z = body.skull[2] + hat["brim"]
    flat = pts.reshape(-1, 3).copy()
    above = flat[:, 2] > hat_z
    if above.any():
        loc, nrm = body.nearest_skin(flat[above])
        d = np.einsum("ij,ij->i", flat[above] - loc, nrm)
        flat[above] = loc + nrm * np.clip(d, MIN_CLEARANCE, hat["gap"])[:, None]
    return flat.reshape(pts.shape)


def clear_scene():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)


def first_part(style):
    """Where to begin in PARTS: what the style itself says of its length."""
    return PARTS.index("waist") if "to" in style and style["to"] in ("waist", "mid_back", "shoulder") else 0


def grow_all(body, name, style, hat, still, shapes, head, seed, count_scale, mh_dir, out, look):
    """One style with its version under a hat and its undercoat, grown on `body` and written to `out`: their grooms.json entries.
    Everything they are made from comes in here (hair_keys.style_key). look: the whole skin, for a picture of each."""
    jobs = [(name, style)]
    if hat and not style.get("no_hat"):
        jobs.append((name + "Hat", dict(style, _hat=hat)))  # the same style worn under a hat
    if style.get("metahuman"):
        # An imported style's undercoat is made from its own strands (mh_hair_import.undercoat); the short cuts that
        # keep still show their scalp on purpose (fades, buzz cuts).
        under = None if name in still or style.get("no_under") else dict(style, _mh_under=True)
    else:
        under = undercoat_style(style)
    if under:
        jobs.append((name + "Under", under))
    mh_fit = metahuman_fit(body, mh_dir) if style.get("metahuman") else None
    imported, entries = None, {}
    for name, style in jobs:
        rng = np.random.default_rng([seed, sum(map(ord, name.removesuffix("Hat").removesuffix("Under"))), 1 if name.endswith("Under") else 0])
        if style.get("_mh_under"):
            src_pts, src_end, _, seg_len, _ = imported
            pts, end_idx, roots = mh_hair_import.undercoat(src_pts, src_end.copy(), seg_len, body, body.nearest_skin, rng,
                                                           share=UNDER_SHARE, length=UNDER_LENGTH, low=UNDER_CLEARANCE)
            style = dict(style, width_root=0.00012, width_tip=0.00008)   # a little thicker than the hair over it
        elif style.get("metahuman"):
            pts, end_idx, roots, seg_len, width_scale = mh_hair_import.import_style(
                body, style, mh_dir, mh_fit, rng, body.nearest_skin, body.nearest_skin, log=log)
            if not style.get("_hat"):
                imported = (pts.copy(), end_idx.copy(), roots, seg_len, width_scale)
            style = dict(style, width_root=style["width_root"] * width_scale, width_tip=style["width_tip"] * width_scale)
            if style.get("_hat"):
                pts = press_under_hat(body, pts, style["_hat"])
        else:
            pts, end_idx, roots, seg_len = grow_style(body, style, rng, count_scale)
        base = name.removesuffix("Hat").removesuffix("Under")
        simulated = not name.endswith("Under") and base not in still
        if simulated:  # a still groom never moves, so it never meets the shapes: it stays where it was grown
            pts, moved = clear_of_shapes(pts, end_idx, shapes)
            log(name, "points moved clear of the body's collision shapes:", moved)
        guides = choose_guides(body, pts, end_idx, roots, rng) if simulated else None
        obj, npts = make_curves(name, pts, end_idx, head, style, guides)
        export_abc(obj, os.path.join(out, name + ".abc"))
        lengths = (end_idx * seg_len)
        entries[name] = {"file": name + ".abc", "strands": int(len(pts)), "points": int(npts),
                         "guides": int(len(guides)) if guides is not None else 0,
                         "longest_cm": round(float(lengths.max()) * 100, 1),
                         "lowest_tip_cm_below_head": round(float((head[2] - pts[np.arange(len(pts)), end_idx][:, 2]).max()) * 100, 1)}
        log(name, entries[name])
        if look:
            cap = None
            if style.get("_hat"):
                cap = (body.skull - head, body.skull_r + style["_hat"]["gap"] + 0.006, style["_hat"]["brim"])
            preview(*look, obj, head, os.path.join(out, name + "_preview.png"), head, cap=cap)
        bpy.data.objects.remove(obj)
    return entries


class Unwatched:
    """In place of shape_store.Watch: nobody asks which functions ran."""

    def __call__(self, part):
        return self

    def __enter__(self):
        pass

    def __exit__(self, *_):
        pass


def main(watch=None):
    """Returns the part of the body each style was grown on (PARTS). watch: notes which functions each style used (shape_store.Watch)."""
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("body")
    ap.add_argument("out")
    ap.add_argument("--styles", default="")
    ap.add_argument("--skip", default="", help="styles whose files are up to date (grow_hair_cached.py): not grown, their "
                    "grooms.json entries kept; with every style skipped only grooms.json is written again")
    ap.add_argument("--joints", default="")
    ap.add_argument("--preview", action="store_true")
    ap.add_argument("--no-hats", action="store_true", help="skip the under-a-hat version of each style")
    ap.add_argument("--count-scale", type=float, default=1.0)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--config", default=os.path.join(HERE, "hair_styles.json"))
    ap.add_argument("--metahuman", default=os.path.join(HERE, "..", "..", "assets", "metahuman_hair.json"))
    ap.add_argument("--metahuman-dir", default=os.path.join(HERE, "..", "..", "game", "Saved", "MetaHumanHair"))
    a = ap.parse_args(args)
    # Absolute paths: Blender reads relative ones against the drive root when no .blend is open (the previews went to
    # C:\game\Saved\... on the PC).
    a.body = os.path.abspath(a.body)
    a.out = os.path.abspath(a.out)
    a.joints = os.path.abspath(a.joints) if a.joints else ""
    styles = json.load(open(a.config))["styles"]
    # The MetaHuman Creator's grooms moved onto this head (mh_hair_import.py, assets/metahuman_hair.json), for each one
    # the ScanSkin commandlet wrote out (art step metahuman-hair-export).
    mh_config = json.load(open(a.metahuman)) if a.metahuman and os.path.exists(a.metahuman) else {}
    mh_dir = os.path.abspath(a.metahuman_dir)
    for name, entry in mh_config.get("styles", {}).items():
        if isinstance(entry, dict) and os.path.exists(os.path.join(mh_dir, entry["groom"] + ".strands")):
            styles[name] = dict(mh_config.get("defaults", {}), **entry, metahuman=entry["groom"])
    skip = {s for s in a.skip.split(",") if s}
    wanted = [s for s in ([s for s in a.styles.split(",") if s] or list(styles)) if s not in skip]
    verts, tris, head, neck, keys, arms, bone_of = load_body(a.body, a.joints)
    body = Body(verts, tris, head, neck, arms, bone_of)
    body.eyes = LAST_EYES
    morphs = head_morphs(body, keys)
    log("head-changing sliders:", len(morphs), "of", len(keys))
    axes, scalp_points, scalp_normals, scalp_left = head_axes(body, keys)
    shapes = collision_shapes(body)
    # Styles too short to move keep no physics (assets/hair_grooms.json "still"): they need no guides.
    try:
        still = set(json.load(open(os.path.join(HERE, "..", "..", "assets", "hair_grooms.json"))).get("still", []))
    except (OSError, ValueError):
        still = set()
    os.makedirs(a.out, exist_ok=True)
    manifest = {"body": os.path.basename(a.body), "head": head.tolist(), "neck": neck.tolist(),
                "neck_to_head_cm": float(np.linalg.norm(head - neck) * 100),
                # For the game's fit (StrandHair.cpp): the skull centre from the head bone and each slider's change to it,
                # in Unreal's axes (Blender x, -y, z) and centimetres.
                "skull_from_head_cm": [round(float(v), 3) for v in ((body.skull - head) * 100.0 * np.array([1, -1, 1]))],
                "skull_radius_cm": round(body.skull_r * 100.0, 3),
                "head_morphs": morphs,
                # The same per axis, with what each slider leaves standing out of the hair at each scalp point (head_axes):
                # the game moves the hair by the axes and lifts it by the largest leftover. Points are cm from the skull centre.
                "head_axes": axes,
                "scalp_points_cm": scalp_points,
                "scalp_normals": scalp_normals,
                "scalp_left_mm": scalp_left,
                # What the groom's physics collides with (StrandHair.cpp builds a physics asset from them): spheres and
                # capsules inside the skin, ends from the head bone in Unreal's axes and cm; part head, neck, torso or a
                # bone (clavicle_l, upperarm_l, lowerarm_r...) picks the bone. A sphere has only "centre_cm".
                # They reach a little out of the skin (HEAD_MARGIN, BODY_MARGIN): the barrier hair stops at.
                "collision": [collision_entry(shape, head) for shape in shapes],
                # How the body sliders move and grow those shapes (collision_morphs): {slider: [[index, grow cm, move cm x3]]}.
                "collision_morphs": collision_morphs(body, shapes, keys),
                "styles": {}}
    log("collision shapes:", len(manifest["collision"]), [(c["part"], c["radius_cm"]) for c in manifest["collision"]])
    hat = json.load(open(a.config)).get("hat")
    watch = watch or Unwatched()
    with watch("parts"):
        parts = {part: body.part(part) for part in PARTS} if wanted else {}
    grown_on = {}
    for name in wanted:
        style = styles[name]
        with watch(name):
            for part in PARTS[first_part(style):]:
                try:
                    made = grow_all(parts[part], name, style, None if a.no_hats else hat, still, shapes, head, a.seed, a.count_scale, mh_dir, a.out,
                                    (verts, tris) if a.preview else None)
                    break
                except TooLow:
                    clear_scene()
        manifest["styles"].update(made)
        grown_on[name] = part
    # Only some styles grown (--styles): the other styles already in the folder keep their entries.
    old_manifest = os.path.join(a.out, "grooms.json")
    if (a.styles or skip) and os.path.exists(old_manifest):
        try:
            kept = json.load(open(old_manifest)).get("styles", {})
            manifest["styles"] = {**{k: v for k, v in kept.items() if k not in manifest["styles"]}, **manifest["styles"]}
        except (OSError, ValueError):
            pass
    with open(os.path.join(a.out, "grooms.json"), "w") as f:
        json.dump(manifest, f, indent=1)
    log("done", a.out)
    return grown_on


if __name__ == "__main__":
    main()
