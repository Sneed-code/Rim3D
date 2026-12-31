# Blender half of the scanned skin bake (docs/design/scanned-skin.md; tools/makehuman/scan_skin.py runs it).
#   blender -b --factory-startup -P tools/makehuman/scan_skin_blend.py -- render <base> <work folder>
#   blender -b --factory-startup -P tools/makehuman/scan_skin_blend.py -- bake <base> <work folder>
#
# Both modes first line the MetaHuman body and face (game/Saved/ScanSkin/mesh_*.json, from the ScanSkin commandlet) up
# with the MakeHuman base (game/Saved/MakeHuman/<base>/<base>.fbx): turned, placed and scaled by the two skeletons, then
# each MetaHuman bone moved onto the matching MakeHuman joint and the skin carried by its weights. "render" then draws
# both faces from the front for the landmark finder (scan_skin.py, OpenCV); "bake" moves the MetaHuman face onto the
# found landmarks, settles every MetaHuman point onto the MakeHuman skin, and bakes the scanned colour, normal,
# roughness and cavity maps onto the base's texture layout with Cycles (skin_scan*.png beside its FBX).
import json
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.environ.get("RIM3D_ROOT") or os.path.abspath(os.path.join(HERE, "..", ".."))
SCAN = os.environ.get("SCAN_SKIN_DIR") or os.path.join(REPO, "game", "Saved", "ScanSkin")
BASES = os.environ.get("SCAN_SKIN_BASES") or os.path.join(REPO, "game", "Saved", "MakeHuman")
CONFIG = json.load(open(os.environ.get("SCAN_SKIN_CONFIG") or os.path.join(REPO, "assets", "scan_skin.json"), encoding="utf-8"))
STARTED = time.time()
# The "MetaHuman mesh" pass (docs/design/scanned-skin.md, "MetaHuman mesh"): a MetaHuman DNA file (Ada's, Taro's) given
# after the work folder. The base is baked with its MetaHumanHead morph on (mh_headmesh.py: that MetaHuman's head shape on
# ours) and the face's source is that same MetaHuman head, lined up on the base's eyes and teeth, so the two surfaces
# lie on each other and no face landmarks are needed. Out: skin_scan_mh*.png.
MH_DNA = None

# The 33 inner landmarks of the 68-point layout (nose, eyes, outer lips): the jaw line and the brows are left out (the
# jaw is the outline seen from the front and MakeHuman's brows are separate meshes, not in the skin), and so are the
# inner lips (a ray there goes through the mouth's slit).
INNER_LANDMARKS = list(range(27, 60))

# Torso chains: a MetaHuman joint in one of them is placed at the same share of the chain's length on the MakeHuman
# skeleton (MetaHuman has five spine bones and two neck bones; MakeHuman's game rig three and one).
CHAINS = [["pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01"],
          ["neck_01", "neck_02", "head"]]
FINGERS = ["thumb", "index", "middle", "ring", "pinky"]

# The scan's own detail fades out near the seams of the MetaHuman's textures: none within SEAM_NEAR_CM, all past
# SEAM_FAR_CM (a seam's padding baked as a thin reddish line round the waist and thighs, sneed 2026-11-30).
SEAM_NEAR_CM = 0.0
SEAM_FAR_CM = 0.8


def log(*a):
    print(f"[scan_skin {time.time() - STARTED:6.1f}s]", *a, flush=True)


def norm(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else v


# ---- The MakeHuman base ------------------------------------------------------------------------------------------

def reset_scene():
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.materials, bpy.data.images, bpy.data.armatures, bpy.data.cameras, bpy.data.lights):
        for block in list(coll):
            coll.remove(block)


def base_paths(base):
    folder = os.path.join(BASES, base)
    return folder, os.path.join(folder, base + ".fbx")


def load_target(base):
    """Imports the base's FBX and returns (rig, skin objects, eye objects, brow objects, joints by name in world space)."""
    folder, fbx = base_paths(base)
    bpy.ops.import_scene.fbx(filepath=fbx, use_anim=False, ignore_leaf_bones=False)
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    rig.data.pose_position = "REST"
    # The FBX brings the creator's morphs (masculine, breasts, ages, expressions...) with values set: only the base shape.
    for o in bpy.data.objects:
        if o.type == "MESH" and o.data.shape_keys:
            for kb in o.data.shape_keys.key_blocks:
                kb.value = 1.0 if (MH_DNA and kb.name == "MetaHumanHead") else 0.0
    manifest = {}
    mpath = os.path.join(folder, "materials.json")
    if os.path.exists(mpath):
        manifest = json.load(open(mpath, encoding="utf-8"))
    skin_names = {k for k, v in manifest.items() if v.get("skin")}
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]

    def label(o):
        names = [o.name.lower()]
        for slot in o.material_slots:
            if slot.material:
                names += [slot.material.name.lower(), manifest.get(slot.material.name, {}).get("blender", "").lower()]
        return " ".join(names)

    # The tail shares the skin material but has its own texture layout laid over the body's: baking onto it would write
    # tail texels over the torso, so it is left out.
    skins = [o for o in meshes if any(s.material and s.material.name in skin_names for s in o.material_slots)
             and "tail" not in o.name.lower()]
    if not skins:
        skins = [max(meshes, key=lambda o: len(o.data.vertices))]
        log("no skin in materials.json; using the biggest mesh", skins[0].name)
    # MakeHuman's eyes are the "high-poly" (or "low-poly") eye proxy.
    eyes = [o for o in meshes if o not in skins and "eyebrow" not in label(o) and "lash" not in label(o)
            and ("eye" in label(o) or "high-poly" in label(o) or "high_poly" in label(o) or "low-poly" in label(o))]
    brows = [o for o in meshes if o not in skins and "eyebrow" in label(o)]
    joints = {b.name: np.array(rig.matrix_world @ b.head_local) for b in rig.data.bones}
    tails = {b.name: np.array(rig.matrix_world @ b.tail_local) for b in rig.data.bones}
    log("target", base, "rig", rig.name, len(joints), "bones; skin", [o.name for o in skins], "eyes", [o.name for o in eyes],
        "brows", [o.name for o in brows])
    if not eyes:
        log("meshes:", [(o.name, [s.material.name for s in o.material_slots if s.material]) for o in meshes])
    return rig, skins, eyes, brows, joints, tails, skin_names


def make_target_object(skins, skin_names):
    """One mesh of the base's skin (only the skin material's faces), in world space, without shape keys or modifiers:
    the bake's target."""
    copies = []
    for obj in skins:
        mesh = obj.data.copy()
        if mesh.shape_keys:
            # Drop the morphs: only the base shape is baked.
            tmp = bpy.data.objects.new("tmp", mesh)
            bpy.context.scene.collection.objects.link(tmp)
            bpy.context.view_layer.objects.active = tmp
            tmp.shape_key_clear()
            bpy.data.objects.remove(tmp, do_unlink=True)
        mesh.transform(obj.matrix_world)
        copy = bpy.data.objects.new(obj.name + "_target", mesh)
        bpy.context.scene.collection.objects.link(copy)
        copies.append(copy)
        # Only the skin's faces.
        if skin_names:
            skin_slots = {i for i, s in enumerate(obj.material_slots) if s.material and s.material.name in skin_names}
            import bmesh
            bm = bmesh.new()
            bm.from_mesh(mesh)
            gone = [f for f in bm.faces if f.material_index not in skin_slots]
            bmesh.ops.delete(bm, geom=gone, context="FACES")
            bm.to_mesh(mesh)
            bm.free()
    if len(copies) > 1:
        bpy.ops.object.select_all(action="DESELECT")
        for c in copies:
            c.select_set(True)
        bpy.context.view_layer.objects.active = copies[0]
        bpy.ops.object.join()
    target = copies[0]
    target.name = "Target"
    mesh = target.data
    if mesh.uv_layers:
        mesh.uv_layers.active_index = 0
        mesh.uv_layers[0].active_render = True
    if mesh.uv_layers:
        # Faces whose texture area is far bigger than their size on the body (the female anatomy's inner faces are
        # laid as long slivers across the torso's texels) would bake over the skin there: they are left out.
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(mesh)
        uvl = bm.loops.layers.uv.active
        ratios = []
        lengths = []
        for f in bm.faces:
            uv = [l[uvl].uv for l in f.loops]
            a_uv = 0.5 * abs(sum(uv[i].x * uv[i - 1].y - uv[i - 1].x * uv[i].y for i in range(len(uv))))
            ratios.append(a_uv / max(f.calc_area(), 1e-12))
            # ... and thin ones: a sliver has little texture area but runs a long way across it (a line round the
            # waist and two down to the hips that baked the crotch's colour, sneed 2026-12-16).
            lengths.append(max((uv[i] - uv[i - 1]).length / max((f.loops[i].vert.co - f.loops[i - 1].vert.co).length, 1e-9)
                               for i in range(len(uv))))
        ratios = np.array(ratios)
        lengths = np.array(lengths)
        typical = np.median(ratios[ratios > 0])
        typical_len = np.median(lengths[lengths > 0])
        gone = [f for f, r, k in zip(bm.faces, ratios, lengths) if r > 12 * typical or k > 12 * typical_len]
        if gone:
            bmesh.ops.delete(bm, geom=gone, context="FACES")
            bm.to_mesh(mesh)
            log(f"left out {len(gone)} target faces stretched over the texture (over 12x the usual texels per area "
                "or per length)")
        bm.free()
    log("target mesh", len(mesh.vertices), "points", len(mesh.polygons), "faces, UV", mesh.uv_layers[0].name if mesh.uv_layers else None)
    return target


def mesh_world_points(obj):
    mw = obj.matrix_world
    return np.array([mw @ v.co for v in obj.data.vertices]) if obj.data.vertices else np.zeros((0, 3))


# ---- The MetaHuman parts -----------------------------------------------------------------------------------------

class Part:
    """One MetaHuman mesh from the commandlet's JSON, in Blender's axes and metres (points, triangles, UVs, slots,
    skin weights, skeleton). Only the triangles of the slots kept stay."""

    def __init__(self, name, keep=None):
        data = json.load(open(os.path.join(SCAN, f"mesh_{name}.json"), encoding="utf-8"))
        self.name = name
        self.slots = data["slots"]
        p = np.array(data["positions"], dtype=np.float64).reshape(-1, 3)
        self.points = np.stack([p[:, 0], -p[:, 1], p[:, 2]], axis=1) * 0.01      # Unreal (cm, left-handed) -> Blender
        tris = np.array(data["triangles"], dtype=np.int64).reshape(-1, 3)
        uvs = np.array(data["uvs"], dtype=np.float64).reshape(-1, 3, 2)
        tslots = np.array(data["triangleSlots"], dtype=np.int64)
        # Mirroring Y flips the winding: swap two corners so the faces still point out.
        tris = tris[:, [0, 2, 1]]
        uvs = uvs[:, [0, 2, 1]]
        self.bones = data["bones"]
        self.parents = data["parents"]
        bp = np.array(data["bonePositions"], dtype=np.float64).reshape(-1, 3)
        self.joints = {n: np.array([q[0], -q[1], q[2]]) * 0.01 for n, q in zip(self.bones, bp)}
        offsets = data["skinOffsets"]
        sb, sw = data["skinBones"], data["skinWeights"]
        self.skin = [list(zip(sb[offsets[i]:offsets[i + 1]], sw[offsets[i]:offsets[i + 1]])) for i in range(len(offsets) - 1)]
        self.all_tris, self.all_uvs, self.all_slots = tris, uvs, tslots
        if keep is not None:
            wanted = [i for i, s in enumerate(self.slots) if any(k.lower() in s.lower() for k in keep)]
            mask = np.isin(tslots, wanted)
            tris, uvs, tslots = tris[mask], uvs[mask], tslots[mask]
        self.tris, self.uvs, self.tslots = tris, uvs, tslots
        log(f"part {name}: {len(self.points)} points, {len(tris)} of {len(self.all_tris)} triangles kept, slots {self.slots}, {len(self.bones)} bones")

    def slot_points(self, keyword):
        """The points of the triangles in slots whose name holds the keyword (an eye's points)."""
        wanted = [i for i, s in enumerate(self.slots) if keyword.lower() in s.lower()]
        idx = np.unique(self.all_tris[np.isin(self.all_slots, wanted)])
        return self.points[idx]


def skeleton_frame(joints):
    """Origin (pelvis), scale (pelvis to head) and axes (left, forward, up) of a skeleton, from its joints alone."""
    up = norm(joints["head"] - joints["pelvis"])
    left = joints["thigh_l"] - joints["thigh_r"]
    left = norm(left - up * np.dot(left, up))
    forward = np.cross(left, up)
    return joints["pelvis"], np.linalg.norm(joints["head"] - joints["pelvis"]), np.stack([left, forward, up], axis=1)


def toes_forward(joints):
    d = (joints["ball_l"] - joints["foot_l"]) + (joints["ball_r"] - joints["foot_r"])
    return norm(d)


def place_sources(parts, target_joints):
    """Turns, moves and scales the MetaHuman parts (one rigid move for all, from the body's skeleton) onto the base. A
    skeleton whose left is on its right after the change of axes is mirrored first (checked by the toes)."""
    body = parts["body"]
    o_s, s_s, f_s = skeleton_frame(body.joints)
    if np.dot(toes_forward(body.joints), f_s[:, 1]) < 0:
        log("MetaHuman skeleton came out mirrored; flipping X")
        for part in parts.values():
            part.points[:, 0] *= -1
            part.tris = part.tris[:, [0, 2, 1]]
            part.uvs = part.uvs[:, [0, 2, 1]]
            part.all_tris = part.all_tris[:, [0, 2, 1]]
            part.all_uvs = part.all_uvs[:, [0, 2, 1]]
            for n in part.joints:
                part.joints[n] = part.joints[n] * np.array([-1, 1, 1])
        o_s, s_s, f_s = skeleton_frame(body.joints)
    o_t, s_t, f_t = skeleton_frame(target_joints)
    if np.dot(toes_forward(target_joints), f_t[:, 1]) < 0:
        log("WARNING: the base's toes point backwards from its skeleton frame")
    rot = f_t @ f_s.T
    scale = s_t / s_s

    def move(p):
        return o_t + scale * (p - o_s) @ rot.T

    for part in parts.values():
        part.points = move(part.points)
        part.joints = {n: move(v) for n, v in part.joints.items()}
    # The faces must point out of the body (the settle compares facing, the normal bake needs it): if the body's points
    # mostly face inwards after the change of axes, every part's winding is turned round.
    nrm = vertex_normals(body.points, body.tris)
    used = np.unique(body.tris)
    centre = body.points[used].mean(0)
    up = f_t[:, 2]
    radial = body.points[used] - centre
    radial -= np.outer(radial @ up, up)          # out from the body's long axis
    outward = float(np.mean(np.sign(np.sum(nrm[used] * radial, axis=1))))
    if outward < 0:
        log(f"MetaHuman faces pointed inwards ({outward:.2f}); winding turned round")
        for part in parts.values():
            part.tris = part.tris[:, [0, 2, 1]]
            part.uvs = part.uvs[:, [0, 2, 1]]
            part.all_tris = part.all_tris[:, [0, 2, 1]]
            part.all_uvs = part.all_uvs[:, [0, 2, 1]]
    else:
        log(f"MetaHuman faces point outwards ({outward:.2f})")
    log(f"placed MetaHuman on the base: scale {scale:.4f}, turn {math.degrees(math.acos(np.clip((np.trace(rot) - 1) / 2, -1, 1))):.1f} deg")
    return scale


# ---- Bones onto bones --------------------------------------------------------------------------------------------

def chain_targets(source, target):
    """Where each MetaHuman torso and neck joint goes: the same share of its chain's length on the base."""
    out = {}
    for chain in CHAINS:
        s_chain = [j for j in chain if j in source]
        t_chain = [j for j in chain if j in target]
        if len(s_chain) < 2 or len(t_chain) < 2 or s_chain[0] != t_chain[0] or s_chain[-1] != t_chain[-1]:
            continue
        s_len = np.cumsum([0] + [np.linalg.norm(source[b] - source[a]) for a, b in zip(s_chain, s_chain[1:])])
        t_pts = [target[j] for j in t_chain]
        t_len = np.cumsum([0] + [np.linalg.norm(b - a) for a, b in zip(t_pts, t_pts[1:])])
        for j, s in zip(s_chain, s_len):
            share = s / s_len[-1] * t_len[-1]
            k = min(np.searchsorted(t_len, share, side="right") - 1, len(t_pts) - 2)
            seg = (share - t_len[k]) / max(t_len[k + 1] - t_len[k], 1e-9)
            out[j] = t_pts[k] + (t_pts[k + 1] - t_pts[k]) * np.clip(seg, 0, 1)
    return out


def main_child(name):
    """The joint a joint's bone points to, for the joints we move."""
    side = name[-2:] if name.endswith(("_l", "_r")) else ""
    stem = name[:-2] if side else name
    nxt = {"thigh": "calf", "calf": "foot", "foot": "ball", "clavicle": "upperarm", "upperarm": "lowerarm", "lowerarm": "hand",
           "hand": "middle_01"}
    if stem in nxt:
        return nxt[stem] + side
    for f in FINGERS:
        for a, b in (("01", "02"), ("02", "03")):
            if stem == f"{f}_{a}":
                return f"{f}_{b}" + side
    for chain in CHAINS:
        if name in chain[:-1]:
            return chain[chain.index(name) + 1]
    return None


def secondary(name, joints):
    """A second direction that fixes a bone's roll: across the hips for the pelvis, across the shoulders up the spine
    and neck, across the knuckles for the forearm and hand."""
    side = name[-2:] if name.endswith(("_l", "_r")) else ""
    stem = name[:-2] if side else name
    if stem in ("lowerarm", "hand") and f"index_01{side}" in joints and f"pinky_01{side}" in joints:
        return joints[f"index_01{side}"] - joints[f"pinky_01{side}"]
    if name == "pelvis" and "thigh_l" in joints and "thigh_r" in joints:
        return joints["thigh_l"] - joints["thigh_r"]
    if name.startswith(("spine", "neck", "head")) and "clavicle_l" in joints and "clavicle_r" in joints:
        return joints["clavicle_l"] - joints["clavicle_r"]
    return None


def turn_between(a, b, a2=None, b2=None):
    """The rotation taking direction a to b (and, given, a2 towards b2 about it)."""
    a, b = norm(a), norm(b)
    if a2 is not None and b2 is not None:
        def frame(z, x):
            x = norm(x - z * np.dot(x, z))
            return np.stack([x, np.cross(z, x), z], axis=1)
        fa, fb = frame(a, a2), frame(b, b2)
        if np.isfinite(fa).all() and np.isfinite(fb).all():
            return fb @ fa.T
    v = np.cross(a, b)
    c = np.dot(a, b)
    if np.linalg.norm(v) < 1e-9:
        return np.eye(3) if c > 0 else -np.eye(3)
    vx = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + vx + vx @ vx * (1 / (1 + c))


def bone_moves(part, target_joints):
    """For each MetaHuman bone, the move (3x3 matrix and its fixed point) that puts it on the base's skeleton: a bone
    with a matching joint goes there, turned to point at its child's match and stretched to its length; any other bone
    (twist, metacarpal, face, corrective) moves with its nearest moved parent."""
    source = part.joints
    goal = chain_targets(source, target_joints)
    for name in source:
        if name in target_joints and name not in goal:
            goal[name] = target_joints[name]
    moves = {}
    order = list(range(len(part.bones)))  # parents come first in an Unreal skeleton
    for i in order:
        name = part.bones[i]
        parent = part.parents[i]
        if name in goal:
            child = main_child(name)
            if child and child in goal and child in source:
                d_s = source[child] - source[name]
                d_t = goal[child] - goal[name]
                s2, t2 = secondary(name, source), secondary(name, goal)
                rot = turn_between(d_s, d_t, s2, t2)
                k = np.linalg.norm(d_t) / max(np.linalg.norm(d_s), 1e-9)
                d = norm(d_s)
                stretch = np.eye(3) + (k - 1) * np.outer(d, d)
                mat = rot @ stretch
            elif parent >= 0 and part.bones[parent] in moves:
                mat = moves[part.bones[parent]][0]
                # keep the parent's turn but not its stretch
                u, _, vt = np.linalg.svd(mat)
                mat = u @ vt
            else:
                mat = np.eye(3)
            moves[name] = (mat, source[name], goal[name])
        elif parent >= 0 and part.bones[parent] in moves:
            mat, src, dst = moves[part.bones[parent]]
            moves[name] = (mat, src, dst)
        else:
            moves[name] = (np.eye(3), np.zeros(3), np.zeros(3))
    return moves


def skin_part(part, target_joints):
    """Carries every point of a MetaHuman part by its skin weights through the bone moves."""
    moves = bone_moves(part, target_joints)
    mats = np.array([moves[b][0] for b in part.bones])
    src = np.array([moves[b][1] for b in part.bones])
    dst = np.array([moves[b][2] for b in part.bones])
    out = np.zeros_like(part.points)
    for i, p in enumerate(part.points):
        total = 0.0
        acc = np.zeros(3)
        for b, w in part.skin[i]:
            if 0 <= b < len(mats):
                acc += w * (dst[b] + mats[b] @ (p - src[b]))
                total += w
        out[i] = acc / total if total > 0 else p
    moved = np.linalg.norm(out - part.points, axis=1)
    part.points = out
    part.joints = {n: moves[n][2] + moves[n][0] @ (v - moves[n][1]) for n, v in part.joints.items()}
    log(f"skinned {part.name}: points moved {np.median(moved) * 100:.1f} cm median, {moved.max() * 100:.1f} cm most")


def make_object(part, name, materials=None):
    """A Blender mesh of a part's kept triangles (unused points dropped), with its UVs (Unreal's V down -> Blender's
    V up) and, given materials, slot per triangle."""
    used, inverse = np.unique(part.tris.reshape(-1), return_inverse=True)
    pts = part.points[used]
    tris = inverse.reshape(-1, 3)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(pts.tolist(), [], tris.tolist())
    uv = mesh.uv_layers.new(name="UVMap")
    flat = part.uvs.reshape(-1, 2).copy()
    flat[:, 1] = 1.0 - flat[:, 1]
    uv.data.foreach_set("uv", flat.reshape(-1))
    for m in materials or []:
        mesh.materials.append(m)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj, used


def dna_face(dna_path, eyes, teeth):
    """The MetaHuman head of a DNA file (format 2.1, mh_dna.py) as a face Part, lined up (scale, turn, move) on the base's
    eyeballs and teeth: the base wears that head's shape (its MetaHumanHead morph, on), so the two lie on each other."""
    sys.path.insert(0, HERE)
    import mh_dna
    dna = mh_dna.Dna(dna_path, meshes=["head_lod0", "teeth_lod0", "eyeLeft_lod0", "eyeRight_lod0"])
    m = dna.meshes

    def conv(p):  # MetaHuman's Y up, centimetres -> Blender's Z up, metres (a turn, no mirror)
        return np.stack([p[:, 0], -p[:, 2], p[:, 1]], axis=1) * 0.01

    eye_pts = np.concatenate([mesh_world_points(o) for o in eyes])
    mid = eye_pts.mean(0)
    left = eye_pts[eye_pts[:, 0] > mid[0]].mean(0)   # the character's left is +X, as MetaHuman's left eye
    right = eye_pts[eye_pts[:, 0] <= mid[0]].mean(0)
    teeth_pts = np.concatenate([mesh_world_points(o) for o in teeth]).mean(0)
    src = np.array([conv(m["eyeLeft_lod0_mesh"]["pos"]).mean(0), conv(m["eyeRight_lod0_mesh"]["pos"]).mean(0),
                    conv(m["teeth_lod0_mesh"]["pos"]).mean(0)])
    dst = np.array([left, right, teeth_pts])
    scale, rot, trans = umeyama(src, dst)
    head = m["head_lod0_mesh"]
    part = Part.__new__(Part)
    part.name = "face"
    part.slots = ["head"]
    part.points = scale * conv(head["pos"]) @ rot.T + trans
    part.tris = head["tris"].astype(np.int64)
    uv = head["uv"][head["tris_uv"]].astype(np.float64)
    uv[..., 1] = 1.0 - uv[..., 1]   # make_object turns Unreal's V down round; MetaHuman's V is already up
    part.uvs = uv
    part.tslots = np.zeros(len(part.tris), dtype=np.int64)
    part.all_tris, part.all_uvs, part.all_slots = part.tris, part.uvs, part.tslots
    part.bones, part.parents, part.joints = [], [], {}
    part.skin = [[] for _ in range(len(part.points))]
    nrm = vertex_normals(part.points, part.tris)
    used = np.unique(part.tris)
    if np.mean(np.sign(np.sum(nrm[used] * (part.points[used] - part.points[used].mean(0)), axis=1))) < 0:
        part.tris, part.uvs = part.tris[:, [0, 2, 1]], part.uvs[:, [0, 2, 1]]
        part.all_tris, part.all_uvs = part.tris, part.uvs
        log("MetaHuman head pointed inwards; winding turned round")
    miss = np.linalg.norm(scale * src @ rot.T + trans - dst, axis=1)
    log(f"MetaHuman head {os.path.basename(dna_path)}: {len(part.points)} points, lined up on the eyes and teeth (scale "
        f"{scale:.4f}, misses {np.round(miss * 1000, 2).tolist()} mm)")
    return part


def prepare(base):
    reset_scene()
    rig, skins, eyes, brows, tjoints, ttails, skin_names = load_target(base)
    head_keep = [CONFIG.get("headSlot", "head")]
    parts = {"body": Part("body"), "face": Part("face", keep=head_keep)}
    unit = place_sources(parts, tjoints)
    for part in parts.values():
        skin_part(part, tjoints)
    if MH_DNA:
        teeth = [o for o in bpy.data.objects if o.type == "MESH" and "teeth" in o.name.lower()]
        if not eyes or not teeth:
            raise SystemExit(f"MetaHuman mesh pass: the base has no eyes or teeth to line the head up on ({[o.name for o in bpy.data.objects]})")
        parts["face"] = dna_face(MH_DNA, eyes, teeth)
    return {"rig": rig, "skins": skins, "eyes": eyes, "brows": brows, "joints": tjoints, "skin_names": skin_names,
            "parts": parts, "height": float(np.linalg.norm(tjoints["head"] - tjoints["pelvis"])) / 0.62}


# ---- Rendering the faces ------------------------------------------------------------------------------------------

def flat_material(name, image_path=None, colour=(0.6, 0.45, 0.4)):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Roughness"].default_value = 0.6
    if image_path and os.path.exists(image_path):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(image_path, check_existing=True)
        tex.image.alpha_mode = "CHANNEL_PACKED"
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    else:
        bsdf.inputs["Base Color"].default_value = (*colour, 1)
    return mat


def texture_path(entry):
    """A texture named in the config: an exported one (by asset name) or a synthesized face (synth:<Preset>:albedo).
    A name ending in @R, @G, @B or @A is one channel of a packed texture (Kellan's specular map holds roughness in
    green), written out once as a grey PNG in textures/channels."""
    if not entry:
        return None
    channel = None
    if "@" in entry:
        entry, channel = entry.rsplit("@", 1)
    if entry.startswith("synth:"):
        _, preset, kind = entry.split(":")
        path = os.path.join(SCAN, f"face_{preset}_{kind}.png")
    else:
        path = os.path.join(SCAN, "textures", entry + ".png")
    if channel is None or not os.path.exists(path):
        return path
    out = os.path.join(SCAN, "textures", "channels", f"{os.path.splitext(os.path.basename(path))[0]}_{channel.upper()}.png")
    if not os.path.exists(out) or os.path.getmtime(out) < os.path.getmtime(path):
        os.makedirs(os.path.dirname(out), exist_ok=True)
        img = bpy.data.images.load(path, check_existing=False)
        img.colorspace_settings.name = "Non-Color"
        img.alpha_mode = "CHANNEL_PACKED"
        w, h = img.size
        px = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(px)
        ch = px.reshape(-1, 4)[:, "RGBA".index(channel.upper())]
        grey = bpy.data.images.new(os.path.basename(out), w, h, alpha=False, float_buffer=False)
        grey.colorspace_settings.name = "Non-Color"
        grey.pixels.foreach_set(np.stack([ch, ch, ch, np.ones_like(ch)], axis=1).reshape(-1))
        grey.filepath_raw = out
        grey.file_format = "PNG"
        grey.save()
        bpy.data.images.remove(img)
        bpy.data.images.remove(grey)
        log("wrote channel", channel, "of", os.path.basename(path), "->", out)
    return out


def face_frame(info):
    """Centre, axes and size of the base's face for the cameras: between the eyes, facing the skeleton's forward."""
    j = info["joints"]
    _, _, f = skeleton_frame(j)
    eyes = info["eyes"]
    unit = info["height"] / 1.75
    if eyes:
        centre = np.mean(np.concatenate([mesh_world_points(o) for o in eyes]), axis=0)
    else:
        centre = j["head"] + f[:, 2] * 0.09 * unit + f[:, 1] * 0.08 * unit
    # Halfway down to the mouth, so the chin is in the picture.
    return centre - f[:, 2] * 0.045 * unit, f, 0.30 * unit


def render_face(objects, centre, frame, size, path, res=800):
    scene = bpy.context.scene
    for o in objects:
        o.data.polygons.foreach_set("use_smooth", np.ones(len(o.data.polygons), dtype=bool))
        o.data.update()
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.hide_render = o not in objects
    cam_data = bpy.data.cameras.get("FaceCam") or bpy.data.cameras.new("FaceCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = size
    cam_data.clip_start = 0.01 * size
    cam_data.clip_end = 20 * size
    cam = bpy.data.objects.get("FaceCam") or bpy.data.objects.new("FaceCam", cam_data)
    if cam.name not in scene.collection.objects:
        scene.collection.objects.link(cam)
    left, forward, up = frame[:, 0], frame[:, 1], frame[:, 2]
    # Camera looks down its -Z with +Y up: put it in front of the face looking back.
    z = forward
    y = up
    x = np.cross(y, z)
    m = Matrix(((x[0], y[0], z[0], 0), (x[1], y[1], z[1], 0), (x[2], y[2], z[2], 0), (0, 0, 0, 1)))
    m.translation = Vector(centre + forward * size * 3)
    cam.matrix_world = m
    scene.camera = cam
    sun_data = bpy.data.lights.get("FaceSun") or bpy.data.lights.new("FaceSun", "SUN")
    sun_data.energy = 2.5
    sun = bpy.data.objects.get("FaceSun") or bpy.data.objects.new("FaceSun", sun_data)
    if sun.name not in scene.collection.objects:
        scene.collection.objects.link(sun)
    sun.matrix_world = m @ Matrix.Rotation(math.radians(-20), 4, "X")
    scene.world = scene.world or bpy.data.worlds.new("World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.35, 0.35, 0.35, 1)
    bg.inputs["Strength"].default_value = 1.0
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = False
    scene.cycles.device = "CPU"
    scene.render.resolution_x = scene.render.resolution_y = res
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "Standard"
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    return {"matrix": [list(r) for r in cam.matrix_world], "ortho": size, "res": res}


def render_mode(base, work):
    info = prepare(base)
    folder, _ = base_paths(base)
    cfg = CONFIG["bases"][base]
    centre, frame, size = face_frame(info)
    target_mat = flat_material("TargetSkin", os.path.join(folder, "skin.png"))
    eye_mat = flat_material("EyeDark", colour=(0.05, 0.04, 0.04))
    brow_mat = flat_material("Brow", colour=(0.08, 0.06, 0.05))
    skin_copies = []
    for o in info["skins"]:
        o.data.materials.clear()
        o.data.materials.append(target_mat)
        skin_copies.append(o)
    for o in info["eyes"]:
        o.data.materials.clear()
        o.data.materials.append(eye_mat)
    for o in info["brows"]:
        o.data.materials.clear()
        o.data.materials.append(brow_mat)
    cams = {"target": render_face(skin_copies + info["eyes"] + info["brows"], centre, frame, size, os.path.join(work, f"{base}_target_face.png"))}
    face = info["parts"]["face"]
    face_mat = flat_material("SourceFace", texture_path(cfg["head"]["color"]))
    src_obj, _ = make_object(face, "SourceFace", [face_mat])
    eye_objs = []
    for k in CONFIG.get("eyeSlots", ["eyeLeft", "eyeRight"]):
        pts = face.slot_points(k)
        if len(pts):
            wanted = [i for i, s in enumerate(face.slots) if k.lower() in s.lower()]
            sub = Part.__new__(Part)
            sub.name, sub.points, sub.slots = k, face.points, face.slots
            mask = np.isin(face.all_slots, wanted)
            sub.tris, sub.uvs, sub.tslots = face.all_tris[mask], face.all_uvs[mask], face.all_slots[mask]
            eo, _ = make_object(sub, "SourceEye_" + k, [eye_mat])
            eye_objs.append(eo)
    # The MetaHuman face is drawn with its own framing: centred on its own eyes and sized by its own eye spacing, so it
    # fills the picture as the base's face does (the landmark finder wants the face at a known place and size; the
    # skeleton fit alone leaves the MetaHuman head bigger and higher).
    s_centre, s_size = centre, size
    src_eyes = [face.slot_points(k) for k in CONFIG.get("eyeSlots", ["eyeLeft", "eyeRight"])]
    if info["eyes"] and all(len(e) for e in src_eyes):
        left = frame[:, 0]
        t_pts = np.concatenate([mesh_world_points(o) for o in info["eyes"]])
        t_mid = t_pts.mean(0)
        side = (t_pts - t_mid) @ left
        t_spacing = np.linalg.norm(t_pts[side > 0].mean(0) - t_pts[side <= 0].mean(0))
        s_l, s_r = src_eyes[0].mean(0), src_eyes[1].mean(0)
        s_spacing = np.linalg.norm(s_l - s_r)
        k = s_spacing / max(t_spacing, 1e-6)
        s_centre = (s_l + s_r) / 2 + (centre - t_mid) * k
        s_size = size * k
        log(f"source face framed by its eyes: spacing {s_spacing * 100:.2f} cm vs {t_spacing * 100:.2f} cm, "
            f"centre off by {np.linalg.norm(s_centre - centre) * 100:.1f} cm")
    cams["source"] = render_face([src_obj] + eye_objs, s_centre, frame, s_size, os.path.join(work, f"{base}_source_face.png"))
    json.dump(cams, open(os.path.join(work, f"{base}_cameras.json"), "w"), indent=1)
    log("rendered both faces for", base)


# ---- Landmarks onto the meshes -------------------------------------------------------------------------------------

def bvh_of(obj):
    pts = mesh_world_points(obj)
    return BVHTree.FromPolygons([Vector(p) for p in pts], [tuple(p.vertices) for p in obj.data.polygons])


def landmarks_3d(cam, pts2d, bvh):
    m = np.array(cam["matrix"])
    x, y, z, o = m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3]
    out = []
    for px, py in pts2d:
        u = (px + 0.5) / cam["res"] - 0.5
        v = 0.5 - (py + 0.5) / cam["res"]
        origin = o + x * u * cam["ortho"] + y * v * cam["ortho"]
        hit, normal, _, _ = bvh.ray_cast(Vector(origin), Vector(-z))
        out.append(np.array(hit) if hit is not None else None)
    return out


def umeyama(src, dst):
    """Similarity (scale, rotation, translation) taking the source points onto the target ones in least squares."""
    mu_s, mu_d = src.mean(0), dst.mean(0)
    a, b = src - mu_s, dst - mu_d
    cov = b.T @ a / len(src)
    u, d, vt = np.linalg.svd(cov)
    s = np.eye(3)
    if np.linalg.det(u) * np.linalg.det(vt) < 0:
        s[2, 2] = -1
    rot = u @ s @ vt
    scale = np.trace(np.diag(d) @ s) / max((a ** 2).sum() / len(src), 1e-12)
    return scale, rot, mu_d - scale * rot @ mu_s


def tps_fit(src, dst, smooth):
    """A 3D thin-plate spline (kernel r) through the landmark moves, with some smoothing."""
    n = len(src)
    k = np.linalg.norm(src[:, None] - src[None], axis=2)
    p = np.hstack([np.ones((n, 1)), src])
    a = np.zeros((n + 4, n + 4))
    a[:n, :n] = k + smooth * np.eye(n)
    a[:n, n:] = p
    a[n:, :n] = p.T
    rhs = np.zeros((n + 4, 3))
    rhs[:n] = dst - src
    sol = np.linalg.solve(a, rhs)
    return src, sol


def tps_eval(model, pts):
    src, sol = model
    n = len(src)
    out = np.zeros_like(pts)
    for start in range(0, len(pts), 20000):
        q = pts[start:start + 20000]
        k = np.linalg.norm(q[:, None] - src[None], axis=2)
        out[start:start + 20000] = k @ sol[:n] + np.hstack([np.ones((len(q), 1)), q]) @ sol[n:]
    return out


def fit_face(info, work, base):
    """Moves the MetaHuman points by the face landmarks: a similarity, then a smooth spline through the remaining
    misses, both fading out below the chin so the neck and body keep their skeleton fit."""
    path = os.path.join(work, f"{base}_landmarks.json")
    cams = json.load(open(os.path.join(work, f"{base}_cameras.json"), encoding="utf-8"))
    if not os.path.exists(path):
        log("no landmarks; the face keeps its skeleton fit")
        return
    found = json.load(open(path, encoding="utf-8"))
    if not found.get("target") or not found.get("source"):
        log("landmarks missing on one face; the face keeps its skeleton fit")
        return
    target_obj = info["target_obj"]
    face = info["parts"]["face"]
    tmp_obj, _ = make_object(face, "FaceTmp")
    t3 = landmarks_3d(cams["target"], [found["target"][i] for i in INNER_LANDMARKS], bvh_of(target_obj))
    s3 = landmarks_3d(cams["source"], [found["source"][i] for i in INNER_LANDMARKS], bvh_of(tmp_obj))
    bpy.data.objects.remove(tmp_obj, do_unlink=True)
    pairs = [(s, t) for s, t in zip(s3, t3) if s is not None and t is not None]
    if len(pairs) < 20:
        log(f"only {len(pairs)} landmarks hit both faces; the face keeps its skeleton fit")
        return
    src = np.array([p[0] for p in pairs])
    dst = np.array([p[1] for p in pairs])
    unit = info["height"] / 1.75
    # A similarity fitted again without the pairs it misses by far (a landmark the finder put on the wrong spot, or a ray
    # that slipped past an edge), three rounds.
    keep = np.ones(len(src), dtype=bool)
    for _ in range(3):
        scale, rot, trans = umeyama(src[keep], dst[keep])
        miss = np.linalg.norm(scale * src @ rot.T + trans - dst, axis=1)
        keep = miss <= max(3 * np.median(miss[keep]), 0.006 * unit)
    # The skeleton fit scales by the body's length, so the MetaHuman head can come out a quarter bigger than the base's
    # (eye spacing 7.4 cm against 5.7 cm on CreatorFemale): the scale may be well off 1; landmarks that disagree show as
    # a big miss left after the similarity.
    left_miss = np.linalg.norm(scale * src[keep] @ rot.T + trans - dst[keep], axis=1).mean()
    if not 0.6 < scale < 1.6 or keep.sum() < 15 or left_miss > 0.01 * unit:
        log(f"face landmarks don't agree (scale {scale:.3f}, {keep.sum()} kept, {left_miss * 100:.2f} cm left); "
            "the face keeps its skeleton fit")
        return
    before = np.linalg.norm(src - dst, axis=1)[keep].mean()
    src, dst = src[keep], dst[keep]
    moved = scale * src @ rot.T + trans
    log(f"face landmarks: {len(pairs)} pairs, {len(src)} kept, before {before * 100:.2f} cm, after similarity "
        f"{np.linalg.norm(moved - dst, axis=1).mean() * 100:.2f} cm (scale {scale:.3f})")
    model = tps_fit(moved, dst, smooth=0.0005 * unit)
    _, _, f = skeleton_frame(info["joints"])
    up = f[:, 2]
    chin = min(np.dot(p, up) for p in dst) - 0.03 * info["height"] / 1.75
    fade = 0.08 * info["height"] / 1.75
    for part in info["parts"].values():
        h = part.points @ up
        w = np.clip((h - (chin - fade)) / fade, 0, 1)
        w = w * w * (3 - 2 * w)
        sim = scale * part.points @ rot.T + trans
        warped = sim + tps_eval(model, sim)
        part.points = part.points + (warped - part.points) * w[:, None]
    check = tps_eval(model, moved) + moved
    log(f"face landmarks after the spline: {np.linalg.norm(check - dst, axis=1).mean() * 100:.2f} cm")
    json.dump({"pairs": len(pairs), "source": src.tolist(), "target": dst.tolist()}, open(os.path.join(work, f"{base}_landmarks3d.json"), "w"))


def neighbours(tris, n):
    e = np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
    e = np.concatenate([e, e[:, ::-1]])
    return e[:, 0], e[:, 1], np.bincount(e[:, 0], minlength=n)


def settle(info):
    """Settles every MetaHuman point onto the base's skin: the nearest skin point (facing the same way, within reach),
    the moves smoothed over the MetaHuman surface so fingers and folds don't tear."""
    bvh = bvh_of(info["target_obj"])
    reach = 0.07 * info["height"] / 1.75
    for part in info["parts"].values():
        pts = part.points
        n = len(pts)
        normals = vertex_normals(pts, part.tris)
        move = np.zeros_like(pts)
        good = np.zeros(n)
        far = facing = 0
        for i in np.unique(part.tris):
            loc, nrm, _, dist = bvh.find_nearest(Vector(pts[i]), reach)
            if loc is None:
                far += 1
                continue
            if np.dot(np.array(nrm), normals[i]) < 0.2:
                facing += 1
                continue
            move[i] = np.array(loc) - pts[i]
            good[i] = 1
        a, b, count = neighbours(part.tris, n)
        count = np.maximum(count, 1)
        smoothed = move.copy()
        weight = good.copy()
        for _ in range(30):
            acc = np.zeros_like(smoothed)
            np.add.at(acc, a, smoothed[b] * weight[b][:, None])
            wacc = np.zeros(n)
            np.add.at(wacc, a, weight[b])
            avg = np.where(wacc[:, None] > 0, acc / np.maximum(wacc, 1e-9)[:, None], 0)
            smoothed = np.where(good[:, None] > 0, 0.6 * move + 0.4 * avg, avg)
            weight = np.maximum(good, (wacc > 0).astype(float) * 0.5)
        part.points = pts + smoothed
        used = np.unique(part.tris)
        # Long triangles after the line-up are torn skin (points that went somewhere else): reported with their bones.
        tri_pts = part.points[part.tris]
        edge = np.max(np.linalg.norm(tri_pts - np.roll(tri_pts, 1, axis=1), axis=2), axis=1)
        src_edge = np.max(np.linalg.norm(pts[part.tris] - np.roll(pts[part.tris], 1, axis=1), axis=2), axis=1)
        torn = edge > 0.06
        if torn.any():
            bones = {}
            for t in np.where(torn)[0][:200]:
                for v in part.tris[t]:
                    if part.skin[v]:
                        b = part.bones[max(part.skin[v], key=lambda bw: bw[1])[0]]
                        bones[b] = bones.get(b, 0) + 1
            log(f"{part.name}: {int(torn.sum())} triangles longer than 6 cm (longest {edge.max() * 100:.1f} cm, "
                f"{src_edge.max() * 100:.1f} cm before the settle); their bones {sorted(bones.items(), key=lambda kv: -kv[1])[:8]}")
        log(f"settled {part.name}: {int(good[used].sum())} of {len(used)} points found the skin, "
            f"median move {np.median(np.linalg.norm(smoothed[used], axis=1)) * 100:.2f} cm ({far} out of reach, {facing} facing away)")


def vertex_normals(pts, tris):
    fn = np.cross(pts[tris[:, 1]] - pts[tris[:, 0]], pts[tris[:, 2]] - pts[tris[:, 0]])
    vn = np.zeros_like(pts)
    for k in range(3):
        np.add.at(vn, tris[:, k], fn)
    return vn / np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)


# ---- Baking ------------------------------------------------------------------------------------------------------

def bake_material(name, image_path, kind):
    """A source material that shows one map: emission of the image (colour, roughness, cavity, white for coverage), or
    for the normal pass a surface with the image as a tangent-space normal map (Unreal's green flipped to Blender's)."""
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    for node in list(nt.nodes):
        nt.nodes.remove(node)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    uv = nt.nodes.new("ShaderNodeUVMap")
    uv.uv_map = "UVMap"
    if kind == "fade":
        # The face's share (the source's "Fade" point colour, see bake_mode).
        attr = nt.nodes.new("ShaderNodeVertexColor")
        attr.layer_name = "Fade"
        em = nt.nodes.new("ShaderNodeEmission")
        nt.links.new(attr.outputs["Color"], em.inputs["Color"])
        nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
        return mat
    if kind == "flatnormal":
        # The source surface without its normal map: what the bake sees of the shape alone (taken off the mapped bake).
        bsdf = nt.nodes.new("ShaderNodeBsdfDiffuse")
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        return mat
    if kind in ("coverage", "black") or not image_path:
        em = nt.nodes.new("ShaderNodeEmission")
        em.inputs["Color"].default_value = (1, 1, 1, 1) if kind == "coverage" else (0, 0, 0, 1) if kind == "black" else (0.5, 0.5, 0.5, 1)
        nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
        return mat
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(image_path, check_existing=True)
    tex.image.colorspace_settings.name = "sRGB" if kind == "color" else "Non-Color"
    tex.image.alpha_mode = "CHANNEL_PACKED"   # some exports have alpha 0 (Kellan's maps); the colour is still good
    nt.links.new(uv.outputs["UV"], tex.inputs["Vector"])
    if kind == "normal":
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        inv = nt.nodes.new("ShaderNodeMath")
        inv.operation = "SUBTRACT"
        inv.inputs[0].default_value = 1.0
        comb = nt.nodes.new("ShaderNodeCombineColor")
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.space = "TANGENT"
        nmap.uv_map = "UVMap"
        bsdf = nt.nodes.new("ShaderNodeBsdfDiffuse")
        nt.links.new(tex.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Red"], comb.inputs["Red"])
        nt.links.new(sep.outputs["Green"], inv.inputs[1])
        nt.links.new(inv.outputs["Value"], comb.inputs["Green"])
        nt.links.new(sep.outputs["Blue"], comb.inputs["Blue"])
        nt.links.new(comb.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    else:
        em = nt.nodes.new("ShaderNodeEmission")
        nt.links.new(tex.outputs["Color"], em.inputs["Color"])
        nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
    return mat


def bake_pass(target, source, mats, kind, size, info, colour_space):
    """Bakes one map from the MetaHuman source (its body and head materials set to show it) onto the target's UVs."""
    for i, m in enumerate(mats):
        source.data.materials[i] = m
    img = bpy.data.images.new(f"bake_{kind}", size, size, alpha=False, float_buffer=(kind != "color"))
    img.colorspace_settings.name = colour_space
    img.generated_color = (0, 0, 0, 1)
    for slot in target.material_slots:
        mat = slot.material
        if mat is None:
            mat = bpy.data.materials.new("TargetBake")
            slot.material = mat
        mat.use_nodes = True
        node = mat.node_tree.nodes.get("BakeImage") or mat.node_tree.nodes.new("ShaderNodeTexImage")
        node.name = "BakeImage"
        node.image = img
        mat.node_tree.nodes.active = node
    if not target.material_slots:
        mat = bpy.data.materials.new("TargetBake")
        mat.use_nodes = True
        node = mat.node_tree.nodes.new("ShaderNodeTexImage")
        node.name = "BakeImage"
        node.image = img
        mat.node_tree.nodes.active = node
        target.data.materials.append(mat)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 1
    scene.render.bake.use_selected_to_active = True
    scene.render.bake.use_cage = False
    unit = info["height"] / 1.75
    scene.render.bake.cage_extrusion = CONFIG.get("rayCm", 2.5) * 0.01 * unit
    scene.render.bake.max_ray_distance = 2 * CONFIG.get("rayCm", 2.5) * 0.01 * unit
    scene.render.bake.margin = 16
    scene.render.bake.margin_type = "EXTEND"
    scene.render.bake.target = "IMAGE_TEXTURES"
    bpy.ops.object.select_all(action="DESELECT")
    source.select_set(True)
    target.select_set(True)
    bpy.context.view_layer.objects.active = target
    started = time.time()
    if kind in ("normal", "flatnormal"):
        scene.render.bake.normal_space = "TANGENT"
        bpy.ops.object.bake(type="NORMAL")
    else:
        bpy.ops.object.bake(type="EMIT")
    px = np.empty(size * size * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    log(f"baked {kind} in {time.time() - started:.0f} s")
    return px.reshape(size, size, 4)[..., :3].copy()


def load_png(path, size, colour=True):
    if not path or not os.path.exists(path):
        return None
    img = bpy.data.images.load(path, check_existing=False)
    img.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    if img.size[0] != size:
        img.scale(size, size)
    px = np.empty(size * size * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    return px.reshape(size, size, 4)[..., :3].copy()


def save_png(pixels, path, colour=True):
    size = pixels.shape[0]
    img = bpy.data.images.new(os.path.basename(path), size, size, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    rgba = np.concatenate([np.clip(pixels, 0, 1), np.ones((size, size, 1), dtype=np.float32)], axis=2)
    img.pixels.foreach_set(rgba.reshape(-1).astype(np.float32))
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    log("wrote", path)


def blur(img, radius):
    """A cheap box blur (three passes ~ Gaussian), wrapping at the edges."""
    out = img.copy()
    r = max(1, int(radius))
    for _ in range(3):
        for axis in (0, 1):
            c = np.cumsum(out, axis=axis)
            c = np.concatenate([np.zeros_like(np.take(c, [0], axis=axis)), c], axis=axis)
            n = out.shape[axis]
            idx_hi = np.clip(np.arange(n) + r + 1, 0, n)
            idx_lo = np.clip(np.arange(n) - r, 0, n)
            out = (np.take(c, idx_hi, axis=axis) - np.take(c, idx_lo, axis=axis)) / (idx_hi - idx_lo).reshape([-1 if a == axis else 1 for a in range(out.ndim)])
    return out


def toned_body(grey, tones, head_mean, head_spread, neck):
    """A MetaHuman's body as MetaHuman colours it (docs/design/scanned-skin.md "The body's own colour"). Its body map is a tone-neutral
    grey (`grey`, linear); the person's colour is a gain and a bias per channel, which darker and redder places take differently: that
    is what our own painted body lacks. `tones`: [(name, gain, bias)] as the Creator keeps them for this person, tried in linear and in
    sRGB, either way round; the one whose neck comes nearest the face's neck (`head_mean`, linear, over the same band) is taken. None near
    it: the gain and bias that give the face's own mean and spread there. Returns (linear colours, what was used, how far off the neck was)."""
    at = grey[neck]
    tried = []
    for name, gain, bias in tones:
        gain, bias = np.asarray(gain, np.float32), np.asarray(bias, np.float32)
        for space in ("linear", "sRGB"):
            for order in ("times then plus", "plus then times"):
                def look(c, space=space, order=order, gain=gain, bias=bias):
                    v = c if space == "linear" else linear_to_srgb(c)
                    v = np.clip(v * gain + bias if order == "times then plus" else (v + bias) * gain, 0, 1)
                    return v if space == "linear" else srgb_to_linear(v)
                got = look(at).mean(0)
                off = float(np.abs(np.log(np.maximum(got, 1e-4) / np.maximum(head_mean, 1e-4))).max())
                tried.append((off, f"{name}, {space}, {order}", look))
    tried.sort(key=lambda t: t[0])
    if tried and tried[0][0] < 0.45:
        off, used, look = tried[0]
        return look(grey), used, off
    gain = np.clip(head_spread / np.maximum(at.std(0), 1e-5), 0.5 * head_mean / np.maximum(at.mean(0), 1e-4), 1.6 * head_mean / np.maximum(at.mean(0), 1e-4))
    return np.clip(head_mean + (grey - at.mean(0)) * gain, 0.0005, 1), "the face's own neck", tried[0][0] if tried else float("inf")


def uv_seam_points(tris, uvs, points=None):
    """Which points lie on a seam of the source's texture: one point used with two different texture coordinates, or on
    the open edge of the mesh. Along such a seam the MetaHuman's maps carry their padding (a strip of flat colour round
    each texture island) and a bake ray landing a hair either side samples it: on the creator bodies that drew a thin
    reddish line round the waist and the thighs, where the MetaHuman body's legs meet its torso on its texture."""
    tris = np.asarray(tris, dtype=np.int64)
    n = int(tris.max()) + 1 if points is None else len(points)
    flat_v = tris.reshape(-1)
    flat_uv = np.round(np.asarray(uvs, dtype=np.float64).reshape(-1, 2), 5)
    seam = np.zeros(n, dtype=bool)
    order = np.argsort(flat_v, kind="stable")
    v_sorted, uv_sorted = flat_v[order], flat_uv[order]
    first = np.r_[True, v_sorted[1:] != v_sorted[:-1]]
    group_start = np.maximum.accumulate(np.where(first, np.arange(len(v_sorted)), 0))
    differs = np.any(uv_sorted != uv_sorted[group_start], axis=1)
    seam[v_sorted[differs]] = True
    # The mesh's open edges (an edge used by one triangle only).
    edges = np.sort(np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]), axis=1)
    uniq, counts = np.unique(edges, axis=0, return_counts=True)
    seam[uniq[counts == 1].reshape(-1)] = True
    return seam


def seam_weight(points, seam, near, far, chunk=4096):
    """How much of the scan's own detail each point keeps: none within `near` of a seam point, all past `far` (a smooth
    step between, by straight distance; seams lie on the skin, so nearby is near on the surface too)."""
    pts = np.asarray(points, dtype=np.float64)
    seam_pts = pts[np.asarray(seam, dtype=bool)]
    if len(seam_pts) == 0:
        return np.ones(len(pts))
    dist = np.empty(len(pts))
    for i in range(0, len(pts), chunk):
        d = ((pts[i:i + chunk, None, :] - seam_pts[None, :, :]) ** 2).sum(-1)
        dist[i:i + chunk] = np.sqrt(d.min(1))
    w = np.clip((dist - near) / max(far - near, 1e-9), 0, 1)
    return w * w * (3 - 2 * w)


def seam_fill(detail, keep, valid, size, neutral):
    """The scan's detail across the seams of the MetaHuman's textures. Its padding there is a strip of flat colour,
    which the bake sees as a plain band (and a thin line) round the waist and thighs; fading the detail out there left
    the band plain, which still showed (sneed 2026-12-16). Instead each texel near a seam (`keep` below 1) borrows the
    detail of the nearest texel a few texels away that is clear of every seam, so the band carries real pores and
    blotches like the skin either side. `neutral` is the detail's no-change value, used where nothing is clear."""
    # The seam weight is baked through the source's coarse points, so the padding line itself only reaches about 0.3 and its edges 0.7:
    # anything below 0.75 is taken over whole, above 0.98 kept whole.
    keep = np.clip((np.clip(keep, 0, 1) - 0.75) / 0.23, 0, 1)
    keep = keep * keep * (3 - 2 * keep)
    need = (keep < 0.999) & valid
    out = np.where(need[..., None] if detail.ndim == 3 else need, 0, detail).astype(np.float32)
    got = np.zeros(keep.shape, dtype=bool)
    clear = (keep > 0.999) & valid
    step = max(1, int(round(4 * size / 4096)))
    for k in range(1, 13):
        r = k * step
        for dy, dx in ((0, r), (0, -r), (r, 0), (-r, 0), (r, r), (r, -r), (-r, r), (-r, -r)):
            if not (need & ~got).any():
                break
            src_ok = np.roll(clear, (dy, dx), axis=(0, 1))
            take = need & ~got & src_ok
            if take.any():
                moved = np.roll(detail, (dy, dx), axis=(0, 1))
                out[take] = moved[take]
                got |= take
    out[need & ~got] = neutral
    w = keep[..., None] if detail.ndim == 3 else keep
    return np.where((need[..., None] if detail.ndim == 3 else need), detail * w + out * (1 - w), detail)


def fill_missed(img, valid, size):
    """Texels the bake's rays missed are black: filled from the nearby hit ones (a coverage-weighted blur), so blending
    with the base's own maps at the edge of the scan doesn't draw a dark ring."""
    w = valid[..., None].astype(np.float32)
    out = img.copy()
    for r in (4, 16, 64):
        rr = r * size / 4096
        filled = blur(img * w, rr) / np.maximum(blur(w, rr), 1e-4)
        have = blur(w, rr) > 1e-3
        take = (~valid) & have[..., 0] if img.ndim == 3 else (~valid) & have
        out = np.where(take[..., None] if img.ndim == 3 else take, filled, out)
        valid = valid | take
        w = valid[..., None].astype(np.float32)
        img = out
    return out


def even_groin(own, groin, skin, size):
    """The base's own colours near the crotch brought to its body skin's tone (a little darker, as real skin is there):
    the broad tone only (over about 6 mm at 4K), so folds and small marks stay. MakeHuman painted the genitals much
    lighter and pinker than the skin, which on deep skin read as a pale patch."""
    if not skin.any() or groin.max() < 0.5:
        return own
    ref = own[skin].mean(0) * 0.92
    g = groin[..., None]
    w = (groin > 0.01)[..., None].astype(np.float32)
    r = 24 * size / 4096
    local = blur(own * w, r) / np.maximum(blur(w, r), 1e-4)
    ratio = np.clip(ref / np.maximum(local, 1e-4), 0.5, 1.5)
    log(f"groin evened to the body's tone: {float((groin > 0.5).mean()) * 100:.2f}% of the texture, "
        f"median x{np.median(ratio[groin > 0.5], axis=0).round(3).tolist()}")
    return own * (1 + (ratio - 1) * g)


def match_uncovered(own, scan, covered, below, size):
    """Where the scan doesn't reach, the base's own map stays; its skin there (genitals, the hidden parts of the neck
    and feet) is brought to the tone of the scanned skin nearest it on the texture, not just to the average, since
    MakeHuman painted some of it lighter (CreatorMale's genitals a quarter lighter than his thighs). Only the
    texels below the neck change: the inner mouth and eyes' sockets keep their own colours."""
    near = fill_missed(np.where(covered[..., None], scan, 0.0), covered.copy(), size)
    w = ((~covered) & below)[..., None].astype(np.float32)     # the base's own skin there, not the background
    r = 48 * size / 4096
    own_local = blur(own * w, r) / np.maximum(blur(w, r), 1e-4)
    # The scan's tone over the same footprint as the base's own: a bare texel against a wide average drew a dark
    # reddish line where the base's skin brightens just past the scan's edge (the waist, sneed 2026-12-16).
    near_local = blur(near * w, r) / np.maximum(blur(w, r), 1e-4)
    ratio = np.clip(near_local / np.maximum(own_local, 1e-4), 0.7, 1.4)
    skin = blur(((~covered) & below)[..., None].astype(np.float32), 2) * w
    moved = (~covered) & (skin[..., 0] > 0.5)
    if moved.any():
        log(f"uncovered skin matched to the scanned skin near it: {moved.mean() * 100:.1f}% of the texture, "
            f"median change x{np.median(ratio[moved], axis=0).round(3).tolist()}")
    return own * (1 - skin) + own * ratio * skin


def srgb_to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def bake_mode(base, work):
    info = prepare(base)
    folder, _ = base_paths(base)
    cfg = CONFIG["bases"][base]
    size = int(os.environ.get("SCAN_SKIN_SIZE") or CONFIG.get("size", 4096))
    target = make_target_object(info["skins"], info["skin_names"])
    info["target_obj"] = target
    # Everything else of the base out of the way (eyes, hair, clothes, the rig).
    for o in list(bpy.data.objects):
        if o.type == "MESH" and o is not target:
            bpy.data.objects.remove(o, do_unlink=True)
    if not MH_DNA:
        fit_face(info, work, base)
    settle(info)
    out = "skin_scan_mh" if MH_DNA else "skin_scan"

    # One source object: the body's triangles on material 0, the face's on material 1.
    body, face = info["parts"]["body"], info["parts"]["face"]
    merged = Part.__new__(Part)
    merged.name = "Source"
    offset = len(body.points)
    merged.points = np.concatenate([body.points, face.points])
    merged.tris = np.concatenate([body.tris, face.tris + offset])
    merged.uvs = np.concatenate([body.uvs, face.uvs])
    merged.tslots = np.concatenate([np.zeros(len(body.tris), dtype=np.int64), np.ones(len(face.tris), dtype=np.int64)])
    placeholder = [bpy.data.materials.new("SrcBody"), bpy.data.materials.new("SrcHead")]
    source, _ = make_object(merged, "Source", placeholder)
    source.data.polygons.foreach_set("material_index", merged.tslots.astype(np.int32))
    # How much of the face's own colour each face point gives: all of it down to the chin, none by the base of the neck,
    # so its colour fades into the body's down the neck in 3D (the neck and the chest are separate islands of the
    # base's texture, so a fade in texture space can't cross that seam).
    _, _, fr = skeleton_frame(info["joints"])
    up = fr[:, 2]
    unit = info["height"] / 1.75
    lm = os.path.join(work, f"{base}_landmarks3d.json")
    if os.path.exists(lm):
        lips_low = min(np.array(p) @ up for p in json.load(open(lm, encoding="utf-8"))["target"])
    else:
        lips_low = float(info["joints"]["head"] @ up) - 0.02 * unit
    top, bottom = lips_low - 0.04 * unit, lips_low - 0.10 * unit
    used, _ = np.unique(merged.tris.reshape(-1), return_inverse=True)
    h = merged.points[used] @ up
    fade = np.clip((h - bottom) / (top - bottom), 0, 1)
    fade = fade * fade * (3 - 2 * fade)
    fade[used < offset] = 0.0
    attr = source.data.color_attributes.new("Fade", "FLOAT_COLOR", "POINT")
    attr.data.foreach_set("color", np.repeat(fade[:, None], 4, axis=1).astype(np.float32).reshape(-1))
    source.data.update()
    # How far each source point is from a seam of the MetaHuman's own texture (see uv_seam_points): its detail is
    # faded out there, so the padding along the seam never shows as a line.
    seam_pts = uv_seam_points(merged.tris, merged.uvs, merged.points)
    seam_w = seam_weight(merged.points[used], seam_pts[used], SEAM_NEAR_CM * 0.01 * unit, SEAM_FAR_CM * 0.01 * unit)
    log(f"source texture seams: {int(seam_pts[used].sum())} points; detail faded within {SEAM_FAR_CM} cm of them")

    maps = {}
    maps["coverage"] = bake_pass(target, source, [bake_material("CovB", None, "coverage"), bake_material("CovH", None, "coverage")],
                                 "coverage", size, info, "Non-Color")[..., 0]
    log(f"coverage: {maps['coverage'].mean() * 100:.1f}% of the texture")
    # Which MetaHuman part each texel came from (white: the face), to match the face's tone to the body's at the neck.
    maps["part"] = bake_pass(target, source, [bake_material("PartB", None, "black"), bake_material("PartH", None, "coverage")],
                             "part", size, info, "Non-Color")[..., 0]
    maps["fade"] = bake_pass(target, source, [bake_material("FadeB", None, "black"), bake_material("FadeH", None, "fade")],
                             "fade", size, info, "Non-Color")[..., 0]
    # The seam weight goes through the same point colour (the fade's own bake is done).
    attr.data.foreach_set("color", np.repeat(seam_w[:, None], 4, axis=1).astype(np.float32).reshape(-1))
    source.data.update()
    maps["seam"] = bake_pass(target, source, [bake_material("SeamB", None, "fade"), bake_material("SeamH", None, "fade")],
                             "seam", size, info, "Non-Color")[..., 0]
    # Texels the rays missed bake 0: only a texel some ray hit counts as near a seam.
    maps["seam"] = np.where(maps["coverage"] > 0.5, maps["seam"], 1.0)
    # Which of the base's own texels are below the neck (baked from a copy of the base carrying it as a point colour):
    # only there is the skin the scan missed brought to its neighbours' tone (not the inner mouth or eyes' sockets).
    twin = target.copy()
    twin.data = target.data.copy()
    twin.name = "BelowNeck"
    bpy.context.scene.collection.objects.link(twin)
    twin.data.materials.clear()
    twin.data.materials.append(bpy.data.materials.new("BelowNeckSrc"))
    neck = float(info["joints"]["neck_01"] @ up) if "neck_01" in info["joints"] else lips_low - 0.12 * unit
    below = (np.array([v.co for v in twin.data.vertices]) @ up < neck).astype(np.float32)
    battr = twin.data.color_attributes.new("Fade", "FLOAT_COLOR", "POINT")
    battr.data.foreach_set("color", np.repeat(below[:, None], 4, axis=1).reshape(-1))
    maps["below"] = bake_pass(target, twin, [bake_material("BelowNeckMat", None, "fade")], "below", size, info, "Non-Color")[..., 0]
    # ... and how near each is to the crotch (full within 16 cm, none past 28 cm): MakeHuman painted the genitals much
    # lighter and pinker than the skin round them, which shows on deep skin (the material only moves the average).
    j = info["joints"]
    crotch = (j["thigh_l"] + j["thigh_r"]) / 2 - up * 0.10 * unit + fr[:, 1] * 0.06 * unit
    dist = np.linalg.norm(np.array([v.co for v in twin.data.vertices]) - crotch, axis=1)
    groin = np.clip((0.28 * unit - dist) / (0.12 * unit), 0, 1).astype(np.float32)
    groin = groin * groin * (3 - 2 * groin)
    battr.data.foreach_set("color", np.repeat(groin[:, None], 4, axis=1).reshape(-1))
    twin.data.update()
    maps["groin"] = bake_pass(target, twin, [bake_material("GroinMat", None, "fade")], "groin", size, info, "Non-Color")[..., 0]
    save_png(np.stack([maps["groin"], maps["below"], maps["fade"]], axis=-1), os.path.join(work, f"{base}_regions.png"), False)
    bpy.data.objects.remove(twin, do_unlink=True)
    for kind, space in (("color", "sRGB"), ("normal", "Non-Color"), ("rough", "Non-Color"), ("cavity", "Non-Color")):
        b, h = texture_path(cfg["body"].get(kind)), texture_path(cfg["head"].get(kind))
        missing = [p for p in (b, h) if p and not os.path.exists(p)]
        if missing:
            raise SystemExit(f"missing textures for {kind}: {missing} (see game/Saved/ScanSkin/textures.json)")
        if not b and not h:
            continue
        maps[kind] = bake_pass(target, source, [bake_material(f"{kind}B", b, kind), bake_material(f"{kind}H", h, kind)], kind, size, info, space)
        if kind == "normal":
            maps["flatnormal"] = bake_pass(target, source, [bake_material("flatB", None, "flatnormal"), bake_material("flatH", None, "flatnormal")],
                                           "flatnormal", size, info, "Non-Color")

    # Put together with the base's own 4K maps where the scan didn't reach (coverage feathered over a few texels).
    # The texels along the edge of each of the base's texture islands bake dark (half their footprint is outside the
    # island): the coverage is shrunk by a few texels first, so the edges keep the base's own maps.
    edge = max(2, int(round(3 * size / 4096)))
    shrunk = 1.0 - np.clip(blur(1.0 - maps["coverage"][..., None], edge)[..., 0] * 4.0, 0, 1)
    cover = np.clip(blur(shrunk[..., None], 2)[..., 0] * 1.2 - 0.1, 0, 1)[..., None]
    own_colour = load_png(os.path.join(folder, "skin_4k.png"), size, True)
    own_normal = load_png(os.path.join(folder, "skin_normal_4k.png"), size, False)
    own_rough = load_png(os.path.join(folder, "skin_rough_4k.png"), size, False)
    covered = cover[..., 0] > 0.9
    hit = maps["coverage"] > 0.99
    seam_w_tex = np.clip(maps["seam"], 0, 1)[..., None]
    def compose_colour(baked, path, person=None):
        """The scan's colours (sRGB, baked onto the base's layout) brought to the base's tone and written."""
        scan = srgb_to_linear(baked)
        # The face's colour map and the body's are two textures: the face is brought to the body's tone where they meet
        # (a band either side of the neck seam), so no ring shows; its own variation stays.
        part = maps["part"]
        soft = blur(part[..., None], 6 * size / 4096)[..., 0]
        band = covered & (soft > 0.05) & (soft < 0.95)
        head_band, body_band = band & (part > 0.5), band & (part < 0.5)
        if head_band.sum() > 50 and body_band.sum() > 50 and CONFIG.get("bodyColour") not in ("detail", "toned"):
            ratio = scan[body_band].mean(0) / np.maximum(scan[head_band].mean(0), 1e-4)
            ratio = np.clip(ratio, 0.6, 1.6)
            scan = np.where((part > 0.5)[..., None], scan * ratio, scan)
            log(f"face tone matched to the body at the neck: x{ratio.round(3).tolist()} ({head_band.sum()} and {body_band.sum()} texels)")
        toned = None
        if person and CONFIG.get("bodyColour") == "toned" and head_band.sum() > 50 and body_band.sum() > 50:
            tones_file = os.path.join(SCAN, "body_tones.json")
            tones = json.load(open(tones_file, encoding="utf-8")).get(person, []) if os.path.exists(tones_file) else []
            whole, used, off = toned_body(scan, [(t["name"], t["gain"], t["bias"]) for t in tones], scan[head_band].mean(0), scan[head_band].std(0), body_band)
            toned = whole * np.clip(scan[head_band].mean(0) / np.maximum(whole[body_band].mean(0), 1e-4), 0.6, 1.6)
            log(f"{person}: body in the MetaHuman's own colour, by {used}; its neck was {off:.2f} off the face's (logarithm)")
        if own_colour is not None:
            own = srgb_to_linear(own_colour)
            head = covered & (maps["fade"] > 0.9)
            own = even_groin(own, maps["groin"], covered & (part <= 0.5) & (maps["groin"] < 0.01) & (maps["below"] > 0.5), size)
            body_cov = covered & (part <= 0.5)
            # The local average over covered texels only (the uncovered ones are black and would ring the islands).
            # Each MetaHuman part on its own: the face and body maps differ in tone, and an average across where they meet
            # would draw a light and a dark band either side.
            local = np.zeros_like(scan)
            # (the padding along the MetaHuman's own seams is left out too: it is darker and would lift the skin
            # either side of it into a light band)
            clean = seam_w_tex[..., 0] > 0.98
            for side in (part > 0.5, part <= 0.5):
                cov_w = (covered & side & clean)[..., None].astype(np.float32)
                avg = blur(scan * cov_w, 24 * size / 4096) / np.maximum(blur(cov_w, 24 * size / 4096), 1e-4)
                local = np.where(side[..., None], avg, local)
            detail = np.where(covered[..., None], scan / np.maximum(local, 1e-4), 1.0)
            # Pores, freckles and blotches are within about a fifth of the local tone; anything further is a seam of the
            # scan's own texture (its padding shows where both bodies have a seam, as at the base of the neck).
            detail = np.clip(detail, 0.8, 1.25)
            # ... and the detail fades out over the last few texels of each of the base's islands, so the two sides of
            # a seam of the base show the same tone.
            r_in = 24 * size / 4096
            inner = 1.0 - np.clip(blur(1.0 - covered[..., None].astype(np.float32), r_in) * 3.0, 0, 1)
            detail = 1.0 + (detail - 1.0) * inner
            # ... and along the seams of the MetaHuman's own texture (its padding; a line round the waist and thighs)
            # the detail is borrowed from clear skin nearby.
            detail = seam_fill(detail, seam_w_tex[..., 0], covered, size, 1.0)
            if CONFIG.get("bodyColour", CONFIG.get("colour")) in ("detail", "toned") and body_cov.sum() > 50:
                # The Creator's body colour maps are tone-neutral greys (its material tints them): the body keeps the
                # base's own colours (its nipples, lips, nails where MakeHuman painted them) and takes only the scan's
                # fine detail (pores, veins, blotches).
                # (every body texel, also those at the scan's edge: the raw grey must not show where it blends out)
                body_look = own * detail
                if toned is not None:
                    # The MetaHuman's colours all over, brought to the base's own tone by the same factor as the face; what is
                    # painted on the base itself (nipples, nails, lips, folds) stays: where it differs from the skin round it.
                    k = own[body_cov].mean(0) / np.maximum(toned[body_cov].mean(0), 1e-4)
                    cov_w = body_cov[..., None].astype(np.float32)
                    round_it = blur(own * cov_w, 90 * size / 4096) / np.maximum(blur(cov_w, 90 * size / 4096), 1e-4)
                    mark = np.abs(np.log(np.maximum(own, 1e-4) / np.maximum(round_it, 1e-4))).max(-1, keepdims=True)
                    mark = np.clip((blur(mark, 5 * size / 4096) - 0.10) / 0.15, 0, 1)
                    fold = np.clip(own / np.maximum(round_it, 1e-4), 0.7, 1.15) ** 0.5
                    body_look = body_look * mark + toned * np.clip(k, 0.1, 12.0) * fold * (1 - mark)
                    body_look = np.where((covered & clean)[..., None], body_look, own * detail)
                scan = np.where((part <= 0.5)[..., None], body_look, scan)
                if head.sum() > 50:
                    # The face's colour map is a real skin tone: brought to the base's own tone over the face.
                    k = own[head].mean(0) / np.maximum(scan[head].mean(0), 1e-4)
                    scan = np.where((part > 0.5)[..., None], scan * np.clip(k, 0.1, 12.0), scan)
                    log(f"face colour brought to the base's tone: x{k.round(3).tolist()}")
                # Down the neck the face fades into the body's colours (the fade share baked from the source, in 3D),
                # so no ring shows at the base of the neck and the face keeps its own tone.
                w = np.clip(maps["fade"], 0, 1)[..., None]
                body_look = np.where((part <= 0.5)[..., None], body_look, own * detail)
                scan = np.where((part > 0.5)[..., None], scan * w + body_look * (1 - w), scan)
            else:
                ratio = scan[covered].mean(0) / np.maximum(own[covered].mean(0), 1e-4)
                own = own * ratio
                if CONFIG.get("colour") == "detail":
                    scan = own * detail
            scan = fill_missed(scan, hit, size)
            own = match_uncovered(own, scan, covered, maps["below"] > 0.5, size)
            scan = scan * cover + own * (1 - cover)
        save_png(linear_to_srgb(scan), path, True)

    if "color" in maps:
        compose_colour(maps["color"], os.path.join(folder, out + ".png"))
        # Other people's skins (docs/design/photoreal-people.md "Real skins"): another face, on the other body map by turns, lined
        # up and joined the same way. Only their colours: the fine relief is sharper in the shared maps. Not beside the FBX, so
        # the body itself isn't made again for them. A face this MetaHuman version doesn't have is left out.
        for number, person in enumerate([] if MH_DNA else CONFIG.get("skins", {}).get(base, [])):
            b = texture_path(CONFIG["bodyMaps"][(number + 1) % len(CONFIG["bodyMaps"])])
            if not os.path.exists(b):
                b = texture_path(cfg["body"]["color"])
            h = texture_path(f"synth:{person}:albedo")
            if not os.path.exists(h):
                log(f"skin {person}: no such face, left out")
                continue
            folder_out = os.path.join(SCAN, "skins", base)
            os.makedirs(folder_out, exist_ok=True)
            baked = bake_pass(target, source, [bake_material(person + "B", b, "color"), bake_material(person + "H", h, "color")], "color", size, info, "sRGB")
            compose_colour(baked, os.path.join(folder_out, person + ".png"), person)
            log("skin", person, "baked")
    if "normal" in maps:
        # Only the scan's surface detail: the tilt the MetaHuman's shape alone gives (where it doesn't lie exactly on
        # the base, e.g. the neck seam where the face was scaled to the base's) is taken off, texel by texel.
        mapped = maps["normal"] * 2 - 1
        flat = maps.get("flatnormal", np.full_like(maps["normal"], 0.5)) * 2 - 1
        detail = seam_fill(mapped - flat, seam_w_tex[..., 0], covered, size, 0.0)
        detail[..., 2] += 1.0
        detail /= np.maximum(np.linalg.norm(detail, axis=2, keepdims=True), 1e-6)
        n = detail * 0.5 + 0.5
        log(f"normal: shape tilt taken off, median {np.degrees(np.arccos(np.clip(np.median(flat[covered][:, 2]), -1, 1))):.1f} deg")
        n[..., 1] = 1.0 - n[..., 1]          # Blender's green up -> Unreal's green down
        if own_normal is not None:
            n = fill_missed(n, hit, size)
            n = n * cover + own_normal * (1 - cover)
        save_png(n, os.path.join(folder, out + "_normal.png"), False)
    if "rough" in maps or "cavity" in maps:
        rough = np.full((size, size), 0.5, dtype=np.float32)
        if "rough" in maps:
            r = maps["rough"][..., 0]
            r = seam_fill(r, seam_w_tex[..., 0], covered, size, np.median(r[covered]))
            rough = 0.5 + (r - np.median(r[covered])) * 1.0
        if "cavity" in maps:
            cav = maps["cavity"][..., 0]
            cav_mid = np.median(cav[covered])
            cav = seam_fill(cav, seam_w_tex[..., 0], covered, size, cav_mid)
            rough = rough + (np.median(cav[covered]) - cav) * 0.3   # pores and creases a little rougher
            save_png(np.repeat(cav[..., None], 3, axis=2), os.path.join(folder, out + "_cavity.png"), False)
        rough = rough[..., None].repeat(3, axis=2)
        if own_rough is not None:
            rough = fill_missed(rough, hit, size)
            rough = rough * cover + own_rough * (1 - cover)
        save_png(rough, os.path.join(folder, out + "_rough.png"), False)
    save_png(np.repeat(cover, 3, axis=2), os.path.join(work, f"{base}_coverage.png"), False)
    log("done", base, "(MetaHuman mesh)" if MH_DNA else "")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(argv) < 3 or argv[0] not in ("render", "bake"):
        raise SystemExit("usage: scan_skin_blend.py -- render|bake <base> <work folder>")
    mode, base_name, work_dir = argv[:3]
    if len(argv) > 3:
        MH_DNA = argv[3]
    os.makedirs(work_dir, exist_ok=True)
    (render_mode if mode == "render" else bake_mode)(base_name, work_dir)
