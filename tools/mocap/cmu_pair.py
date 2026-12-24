"""Two people recorded together by the CMU motion capture lab, put onto the game's clip skeleton (docs/design/mocap-clips.md).

    blender -b --python tools/mocap/cmu_pair.py -- <lead.glb> <partner.glb> <a cleaned clip's .fbx> <out folder> <Name> [from] [to]

The recordings are free for any use (mocap.cs.cmu.edu); as GLB, with the bare 31-joint skeleton, they are at
huggingface.co/datasets/codepawl/cmu-mocap-glb, skeleton/<take>. Subject 22's and 23's takes of one number are the two halves of one
recording and share its floor, so they fit together as they are. Writes <out>/<Name>/<Name>.fbx and <Name>Partner beside it, both in
the lead's frame like clip_clean.py's pairs; the take runs forward and then back, which makes a loop without a seam.
tools/mocap/game_prep.py then puts each about its own spot.
"""
import json
import os
import struct
import sys

import bpy
import numpy as np
from mathutils import Matrix

FPS = 30
CALM = 3.0  # frames: a slow, gentle motion loses nothing by it
TURN = np.array([[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]])  # theirs (y up, facing +z) to ours (z up, facing -y)
WHOLE = {"Hips": "root", "Spine": "lowerback", "Spine1": "upperback", "Spine2": "thorax", "Neck": "lowerneck", "Head": "head",
         "LeftShoulder": "lclavicle", "RightShoulder": "rclavicle", "LeftFoot": "lfoot", "RightFoot": "rfoot",
         "LeftToeBase": "ltoes", "RightToeBase": "rtoes"}


def unit(v):
    return v / np.linalg.norm(v)


def frame(along, beside):
    """The turn whose first axis runs along a bone, the third across the plane it bends in."""
    x = unit(along)
    z = unit(np.cross(x, beside))
    return np.stack([x, np.cross(z, x), z], axis=1)


def quat_matrices(q):
    x, y, z, w = (q / np.linalg.norm(q, axis=1, keepdims=True)).T
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z),
                     2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], axis=1).reshape(-1, 3, 3)


def calm(v, frames):
    """Turns (or places) with the recording's tremble taken out."""
    reach = int(3 * frames)
    weight = np.exp(-0.5 * (np.arange(-reach, reach + 1) / frames) ** 2)
    padded = np.concatenate([v[reach:0:-1], v, v[-2:-reach - 2:-1]])
    out = np.tensordot(np.lib.stride_tricks.sliding_window_view(padded, 2 * reach + 1, axis=0), weight / weight.sum(), axes=(-1, 0))
    if v.ndim == 2:
        return out
    u, _, w = np.linalg.svd(out)
    return u @ w


def read(path):
    """Every joint's turn and place (ours, metres) on every frame at 30 a second. At rest no joint is turned: arms out, palms down."""
    raw = open(path, "rb").read()
    size = struct.unpack("<I", raw[12:16])[0]
    doc, body = json.loads(raw[20:20 + size]), raw[28 + size:]

    def numbers(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        wide = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[a["type"]]
        assert a["componentType"] == 5126
        return np.frombuffer(body, "<f4", a["count"] * wide, view.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, wide).astype(float)

    nodes = doc["nodes"]
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    clip = doc["animations"][0]
    keys = {}
    for c in clip["channels"]:
        s = clip["samplers"][c["sampler"]]
        keys[c["target"]["node"], c["target"]["path"]] = (numbers(s["input"])[:, 0], numbers(s["output"]))
    times = np.arange(0.0, max(k[0][-1] for k in keys.values()) + 1e-6, 1.0 / FPS)
    turns, places = {}, {}

    def track(i, path, rest):
        if (i, path) not in keys:
            return np.repeat(np.array(nodes[i].get(path, rest), float)[None], len(times), 0)
        t, v = keys[i, path]
        return v[np.clip(np.searchsorted(t, times - 1e-4), 0, len(t) - 1)]

    def solve(i):
        if i in turns:
            return
        own, at = quat_matrices(track(i, "rotation", [0, 0, 0, 1])), track(i, "translation", [0, 0, 0])
        if i in parent:
            p = parent[i]
            solve(p)
            turns[i], places[i] = turns[p] @ own, places[p] + np.einsum("fij,fj->fi", turns[p], at)
        else:
            turns[i], places[i] = own, at

    for i in range(len(nodes)):
        solve(i)
    names = {n.get("name"): i for i, n in enumerate(nodes)}
    return {n: calm(TURN @ turns[i] @ TURN.T, CALM) for n, i in names.items()}, {n: calm(places[i] @ TURN.T, CALM) for n, i in names.items()}


def write(take, scale, template, path, back=True):
    turns, places = take
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=template, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    arm.animation_data_clear()
    bones = {b.name.split(":")[-1]: b for b in arm.pose.bones}
    world = np.array(arm.matrix_world.to_3x3().normalized())
    head = {n: np.array(arm.matrix_world @ b.bone.head_local) for n, b in bones.items()}
    rest = {n: world @ np.array(b.bone.matrix_local.to_3x3().normalized()) for n, b in bones.items()}
    aim = {n: turns[s] for n, s in WHOLE.items()}  # how far each is turned from how it is at rest
    forward = np.array([0.0, -1.0, 0.0])
    for side, s, out in (("Left", "l", 1.0), ("Right", "r", -1.0)):
        across = np.array([out, 0.0, 0.0])
        arm_plane = head[side + "Hand"] - head[side + "ForeArm"]
        arm_rest = {"Arm": head[side + "ForeArm"] - head[side + "Arm"], "ForeArm": arm_plane}
        aim[side + "Arm"] = turns[s + "humerus"] @ frame(across, forward) @ frame(arm_rest["Arm"], arm_plane).T
        aim[side + "ForeArm"] = turns[s + "radius"] @ frame(across, forward) @ frame(arm_plane, -arm_rest["Arm"]).T
        hand = head[side + "HandMiddle1"] - head[side + "Hand"]
        aim[side + "Hand"] = turns[s + "wrist"] @ frame(across, forward) @ frame(hand, head[side + "HandThumb1"] - head[side + "Hand"]).T
        # Their legs stand out to the side at rest, ours nearly straight down; both knees bend backwards.
        thigh, shin = head[side + "Leg"] - head[side + "UpLeg"], head[side + "Foot"] - head[side + "Leg"]
        for ours, theirs, bone in (("UpLeg", s + "femur", thigh), ("Leg", s + "tibia", shin)):
            end = {"femur": s + "tibia", "tibia": s + "foot"}[theirs[1:]]
            along = turns[theirs][0].T @ (places[end][0] - places[theirs][0])
            aim[side + ours] = turns[theirs] @ frame(along, -forward) @ frame(bone, -forward).T
    middle = 0.5 * (places["lfemur"] + places["rfemur"]) * scale
    offset = 0.5 * (head["LeftUpLeg"] + head["RightUpLeg"]) - head["Hips"]
    hips = middle - np.einsum("fij,j->fi", aim["Hips"], offset)
    count = len(hips)
    order = list(range(count)) + (list(range(count - 2, -1, -1)) if back else [])
    action = bpy.data.actions.new(os.path.basename(path)[:-4])
    arm.animation_data_create().action = action
    size = Matrix.Diagonal((*arm.matrix_world.to_scale(), 1.0))
    inverse = arm.matrix_world.inverted()
    listed = []
    todo = [next(b for b in arm.pose.bones if b.parent is None)]
    while todo:
        b = todo.pop(0)
        listed.append(b)
        todo += list(b.children)
    last = {}
    for b in listed:
        b.rotation_mode = "QUATERNION"
    for key, f in enumerate(order):
        done = {}
        for b in listed:
            n = b.name.split(":")[-1]
            up = b.parent.name.split(":")[-1] if b.parent else None
            # A bone the recording doesn't have (fingers) keeps its rest against its parent.
            done[n] = aim[n][f] if n in aim else (done[up] if up else np.eye(3))
            if up is None:
                m = Matrix(tuple(map(tuple, done[n] @ rest[n]))).to_4x4()
                m = b.bone.matrix_local.inverted() @ inverse @ Matrix.Translation(hips[f].tolist()) @ m @ size
                b.location = m.to_translation()
                b.keyframe_insert("location", frame=1 + key)
                q = m.to_quaternion()
            else:
                local = rest[n].T @ done[up].T @ done[n] @ rest[n]
                q = Matrix(tuple(map(tuple, local))).to_quaternion()
            if n in last and last[n].dot(q) < 0:
                q = -q
            last[n] = q
            b.rotation_quaternion = q
            b.keyframe_insert("rotation_quaternion", frame=1 + key)
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, len(order)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=True,
                             bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0.0, mesh_smooth_type="FACE")
    print("wrote", path, round((len(order) - 1) / FPS, 2), "s", flush=True)


def main():
    lead, partner, template, out, name, *cut = sys.argv[sys.argv.index("--") + 1:]
    takes = [read(lead), read(partner)]
    if cut:
        a, b = int(float(cut[0]) * FPS), int(float(cut[1]) * FPS) + 1
        takes = [tuple({n: v[a:b] for n, v in part.items()} for part in take) for take in takes]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=template, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    at = lambda n: arm.matrix_world @ next(b for b in arm.data.bones if b.name.split(":")[-1] == n).head_local
    # One size for both, so they keep fitting: our legs against the lead's own (thigh and shin).
    ours = (at("LeftUpLeg") - at("LeftLeg")).length + (at("LeftLeg") - at("LeftFoot")).length
    p = takes[0][1]
    theirs = np.linalg.norm(p["lfemur"][0] - p["ltibia"][0]) + np.linalg.norm(p["ltibia"][0] - p["lfoot"][0])
    for take, tail in zip(takes, ("", "Partner")):
        write(take, ours / theirs, template, f"{out}/{name}{tail}/{name}{tail}.fbx")


if __name__ == "__main__":
    main()
