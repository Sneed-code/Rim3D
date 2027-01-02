# Cleans up video-mocap clips for the game (docs/design/mocap-clips.md): cuts each clip into its pieces, centres it on
# the origin facing the rest pose's way (what tools/makehuman/clip_prep.py does), keeps looping pieces in place with a
# seamless loop, and writes one game-ready FBX (Mixamo skeleton with the retarget's body mesh) per piece and person. Pair clips (two people)
# are moved by the initiator's transform only, so the partner keeps its offset and facing.
#   blender -b --python tools/mocap/clip_clean.py -- <assets/mocap_clips.json> <mocap out folder> <output folder> [clip ...]
# <mocap out folder>/<video>/<video>[_p1|_p2]_mixamo_retargeted.fbx are the FlowHMR results (tools/mocap/README.md).
# Writes <output folder>/<Name>/<Name>.fbx (and, with MOCAP_CHECK_DIR set, a copy there for check renders) and <output folder>/clean_report.json (pair offsets, loop pops, foot slide).
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

FPS = 30


def mocapLoadArmature(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
    return arm


def mocapSample(arm, first, last):
    """Local (basis) location and rotation of every pose bone on every frame first..last (inclusive)."""
    scene = bpy.context.scene
    names = [pb.name for pb in arm.pose.bones]
    locs = {n: [] for n in names}
    rots = {n: [] for n in names}
    for f in range(first, last + 1):
        scene.frame_set(f)
        for pb in arm.pose.bones:
            locs[pb.name].append(pb.location.copy())
            rots[pb.name].append(pb.rotation_quaternion.copy())
    return names, locs, rots


def mocapRoot(arm):
    return next(pb for pb in arm.pose.bones if pb.parent is None)


def mocapRootWorld(arm, root, loc, rot):
    base = arm.matrix_world @ root.bone.matrix_local
    return base @ (Matrix.Translation(loc) @ rot.to_matrix().to_4x4())


def mocapRootLocal(arm, root, world):
    base = arm.matrix_world @ root.bone.matrix_local
    m = base.inverted() @ world
    return m.to_translation(), m.to_quaternion()


def mocapFacing(arm, first, last):
    """Mean heading (radians about Z) of the left-minus-right hip line, and the rest pose's."""
    scene = bpy.context.scene
    left = next(pb for pb in arm.pose.bones if pb.name.endswith("LeftUpLeg"))
    right = next(pb for pb in arm.pose.bones if pb.name.endswith("RightUpLeg"))
    acc = Vector()
    for f in range(first, last + 1):
        scene.frame_set(f)
        acc += (arm.matrix_world @ left.head) - (arm.matrix_world @ right.head)
    rest = (arm.matrix_world.to_3x3() @ (left.bone.head_local - right.bone.head_local))
    return math.atan2(acc.y, acc.x), math.atan2(rest.y, rest.x)


def mocapHipsXY(arm, first, last):
    scene = bpy.context.scene
    root = mocapRoot(arm)
    pts = []
    for f in range(first, last + 1):
        scene.frame_set(f)
        pts.append((arm.matrix_world @ root.head).copy())
    return pts


def mocapFeet(arm, first, last):
    scene = bpy.context.scene
    feet = [pb for pb in arm.pose.bones if pb.name.endswith(("LeftToeBase", "RightToeBase"))]
    out = {pb.name: [] for pb in feet}
    for f in range(first, last + 1):
        scene.frame_set(f)
        for pb in feet:
            out[pb.name].append((arm.matrix_world @ pb.head).copy())
    return out


def mocapFootSlide(feet):
    """Worst sideways slide (cm per frame) of a toe while it is on the floor (within 4 cm of its lowest)."""
    worst = 0.0
    for pts in feet.values():
        floor = min(p.z for p in pts)
        for a, b in zip(pts, pts[1:]):
            if a.z < floor + 0.04 and b.z < floor + 0.04:
                worst = max(worst, (Vector((b.x - a.x, b.y - a.y))).length * 100.0)
    return round(worst, 2)


def mocapWrite(arm, names, locs, rots, out_path):
    """Replace the action with the given samples (keyed from frame 1) and export the armature alone."""
    n = len(rots[names[0]])
    action = bpy.data.actions.new(os.path.splitext(os.path.basename(out_path))[0])
    arm.animation_data_clear()
    arm.animation_data_create().action = action
    for name in names:
        pb = arm.pose.bones[name]
        for i in range(n):
            pb.location = locs[name][i]
            pb.rotation_quaternion = rots[name][i]
            pb.keyframe_insert("location", frame=1 + i)
            pb.keyframe_insert("rotation_quaternion", frame=1 + i)
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.frame_start, scene.frame_end = 1, n
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    # With the retarget's body mesh: the MakeHumanArt -Clips import makes a skeletal mesh from the file (as the earlier
    # mocap entries, which carry their mesh).
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=out_path, use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False,
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_simplify_factor=0.0, mesh_smooth_type="FACE")
    if os.environ.get("MOCAP_CHECK_DIR"):
        import shutil
        shutil.copy2(out_path, os.path.join(os.environ["MOCAP_CHECK_DIR"], os.path.basename(out_path)))


def mocapLoopPoints(arm, first, last):
    """For a loop piece: the start and end frames, near the piece's own ends, where the pose (and its motion) at the end
    best matches the start, so the cut lands on the same point of the work cycle. Returns (a, b): play a..b-1."""
    import numpy as np
    names, _, rots = mocapSample(arm, first, last)
    q = np.array([[tuple(rots[n][i]) for n in names] for i in range(last - first + 1)])  # frames x bones x 4
    n = len(q)
    w = max(3, int(n * 0.35))
    vel = np.zeros_like(q)
    vel[1:] = q[1:] - q[:-1]
    best = (1e9, 0, n - 1)
    for a in range(0, w):
        dots = np.abs((q[n - w:] * q[a]).sum(-1))  # w x bones
        cost = (1.0 - dots).sum(-1) + 4.0 * np.abs(vel[n - w:] - vel[a]).sum((-1, -2))
        for j, c in enumerate(cost):
            b = n - w + j
            if b - a >= n * 0.5 and c < best[0]:
                best = (c, a, b)
    return first + best[1], first + best[2]


def mocapPlan(arm, first, last):
    """The initiator's transform: hips' mean ground position to the origin, mean facing to the rest pose's."""
    pts = mocapHipsXY(arm, first, last)
    mean = sum(pts, Vector()) / len(pts)
    heading, rest = mocapFacing(arm, first, last)
    yaw = math.atan2(math.sin(rest - heading), math.cos(rest - heading))
    turn = Matrix.Rotation(yaw, 4, "Z")
    return turn @ Matrix.Translation(Vector((-mean.x, -mean.y, 0.0))), yaw


def mocapHeightCurve(keys, i, heights):
    """Hips height at frame i from [second, metres] keys (metres null: the solved height there), eased between keys;
    None before the first key. The solver puts a body lying on a bed down on the floor, so a piece on a bed gives the
    height the hips really have ("hipsHeight" in assets/mocap_clips.json, seconds from the piece's start)."""
    t = i / FPS
    pts = [(k, heights[min(len(heights) - 1, int(round(k * FPS)))] if h is None else h) for k, h in keys]
    if t <= pts[0][0]:
        return None
    for (t0, h0), (t1, h1) in zip(pts, pts[1:]):
        if t <= t1:
            w = (t - t0) / (t1 - t0)
            return h0 + (h1 - h0) * w * w * (3.0 - 2.0 * w)
    return pts[-1][1]


def mocapEase(t, t0, t1):
    w = min(1.0, max(0.0, (t - t0) / max(1e-6, t1 - t0)))
    return w * w * (3.0 - 2.0 * w)


def mocapHold(arm, first, n, plan, hold):
    """How far to move the whole body on each frame so one foot stays where it stands on something high (a stirrup, a
    step). The solver keeps every body on the floor, so without this a rider never leaves it. "hold" in
    assets/mocap_clips.json, seconds from the piece's start:
      climbing up:  {"bone", "from"}: the foot stays where it is at "from", to the end.
      getting down: {"bone", "to", "height", "land"}: the foot stays "height" metres up until "to", then the body comes
                    down and is back on the solver's floor at "land".
      "shift": [t0, t1, x, y, z]: moved this much more, eased in between t0 and t1 (a higher saddle than the video's,
                    or landing further from the horse)."""
    scene = bpy.context.scene
    bone = next(pb for pb in arm.pose.bones if pb.name.endswith(hold["bone"]))
    foot = []
    for i in range(n):
        scene.frame_set(first + i)
        foot.append(plan @ (arm.matrix_world @ bone.head))
    moves = []
    if "from" in hold:
        k = min(n - 1, int(round(hold["from"] * FPS)))
        moves = [foot[k] - foot[i] if i >= k else Vector() for i in range(n)]
    else:
        k = min(n - 1, int(round(hold["to"] * FPS)))
        spot = Vector((foot[k].x, foot[k].y, hold["height"]))
        for i in range(n):
            move = spot - foot[min(i, k)]
            if i > k:
                # Falling: slow at first, fastest at the floor.
                w = min(1.0, (i - k) / FPS / max(1e-6, hold["land"] - hold["to"]))
                move = move * (1.0 - w * w)
            moves.append(move)
    if "shift" in hold:
        t0, t1, *by = hold["shift"]
        moves = [m + Vector(by) * mocapEase(i / FPS, t0, t1) for i, m in enumerate(moves)]
    return moves


# Half thickness (m) of the body round each joint, on the 1.5 m tracking figure: how high the joint lies when it rests on the floor.
FLOOR_REST = {"Head": 0.09, "HeadTop_End": 0.03, "Spine": 0.09, "Spine1": 0.10, "Spine2": 0.10, "Hips": 0.09, "LeftArm": 0.06, "RightArm": 0.06,
              "LeftForeArm": 0.04, "RightForeArm": 0.04, "LeftHand": 0.02, "RightHand": 0.02, "LeftUpLeg": 0.08, "RightUpLeg": 0.08,
              "LeftLeg": 0.05, "RightLeg": 0.05, "LeftFoot": 0.04, "RightFoot": 0.04}


def mocapFloorLift(arm, first, last, worlds, reverse):
    """How far to lift the body on each frame so no part lies under the floor ("floor": true in assets/mocap_clips.json).
    The solver keeps joints on the floor, not skin, so a body that falls or lies down would sink half into it."""
    scene = bpy.context.scene
    root = mocapRoot(arm)
    bones = [(pb, r) for pb in arm.pose.bones if (r := FLOOR_REST.get(pb.name.split(":")[-1]))]
    n = last - first + 1
    lift = []
    for i in range(n):
        scene.frame_set(last - i if reverse else first + i)
        to = worlds[i] @ mocapRootWorld(arm, root, root.location.copy(), root.rotation_quaternion.copy()).inverted() @ arm.matrix_world
        lift.append(max(0.0, max(r - (to @ pb.head).z for pb, r in bones)))
    # The highest need within a tenth of a second either way, then smoothed, so the lift never jumps.
    top = [max(lift[max(0, i - 3):i + 4]) for i in range(n)]
    return [sum(top[max(0, i - 3):i + 4]) / len(top[max(0, i - 3):i + 4]) for i in range(n)]


def mocapProcess(arm, first, last, plan, piece):
    names, locs, rots = mocapSample(arm, first, last)
    for t0, t1, *parts in piece.get("mend", []):
        # A short tracking mistake (a knee that buckles for a few frames), in the video's seconds: the named bones go
        # smoothly from their pose at t0 to their pose at t1. [3.8, 4.05, "LeftLeg", "LeftUpLeg"]
        a, b = (min(last - first, max(0, int(round(t * FPS)) + 1 - first)) for t in (t0, t1))
        for name in names:
            if name.split(":")[-1] in parts:
                for i in range(a + 1, b):
                    w = (i - a) / (b - a)
                    rots[name][i] = rots[name][a].slerp(rots[name][b], w * w * (3.0 - 2.0 * w))
    if piece.get("reverse"):  # played backwards: climbing down off a ledge becomes climbing up it
        for b in names:
            locs[b].reverse()
            rots[b].reverse()
    root = mocapRoot(arm)
    n = last - first + 1
    # Centre and turn: the root's world transform goes through the plan.
    worlds = [plan @ mocapRootWorld(arm, root, locs[root.name][i], rots[root.name][i]) for i in range(n)]
    keys = piece.get("hipsHeight")
    if keys:
        # The root bone's own height is the hips' height here (Mixamo's root is the hips).
        heights = [w.to_translation().z for w in worlds]
        for i in range(n):
            h = mocapHeightCurve(keys, i, heights)
            if h is not None:
                worlds[i] = Matrix.Translation(Vector((0.0, 0.0, h - heights[i]))) @ worlds[i]
    if "move" in piece:
        # The whole body moved over the floor: a body on a table is tracked as if it lay on the floor further off.
        worlds = [Matrix.Translation(Vector((*piece["move"], 0.0))) @ w for w in worlds]
    if "hold" in piece:
        moves = mocapHold(arm, first, n, plan, piece["hold"])
        if piece.get("reverse"):  # the hold's seconds are the video's own
            moves.reverse()
        for i, move in enumerate(moves):
            worlds[i] = Matrix.Translation(move) @ worlds[i]
    if piece.get("floor"):
        for i, up in enumerate(mocapFloorLift(arm, first, last, worlds, piece.get("reverse", False))):
            worlds[i] = Matrix.Translation(Vector((0.0, 0.0, up))) @ worlds[i]
    if piece.get("loop") and piece.get("inPlace", True) and n > 2:
        # In place: the hips end where they began (a straight-line drift taken out over the clip).
        drift = worlds[-1].to_translation() - worlds[0].to_translation()
        drift.z = 0.0
        for i in range(n):
            t = i / (n - 1)
            worlds[i] = Matrix.Translation(-drift * t) @ worlds[i]
    for i in range(n):
        locs[root.name][i], rots[root.name][i] = mocapRootLocal(arm, root, worlds[i])
    pop = 0.0
    if piece.get("loop") and n > 4:
        # Seamless loop: the last stretch eases every bone towards the first frame's pose (applied as a growing
        # correction on top of its own motion), so the frame after the last is the first without a pop.
        k = max(2, min(n // 3, int(round(piece.get("blend", 0.4) * FPS))))
        for name in names:
            q_end, q_first = rots[name][-1], rots[name][0]
            if q_end.dot(q_first) < 0.0:
                q_first = -q_first
            delta = q_first @ q_end.inverted()
            pop = max(pop, math.degrees(q_end.rotation_difference(q_first).angle))
            l_delta = locs[name][0] - locs[name][-1]
            for j in range(k):
                i = n - k + j
                w = (j + 1) / (k + 1)
                w = w * w * (3.0 - 2.0 * w)
                rots[name][i] = Quaternion().slerp(delta, w) @ rots[name][i]
                locs[name][i] = locs[name][i] + l_delta * w
        for name in names:
            for i in range(1, n):
                if rots[name][i].dot(rots[name][i - 1]) < 0.0:
                    rots[name][i] = -rots[name][i]
    return names, locs, rots, round(pop, 1)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    spec_path, src_dir, out_dir = argv[:3]
    only = set(argv[3:])
    spec = json.load(open(spec_path, encoding="utf-8"))
    report_path = os.path.join(out_dir, "clean_report.json")
    report = json.load(open(report_path, encoding="utf-8")) if os.path.exists(report_path) else {}
    for clip in spec["clips"]:
        if only and clip["video"] not in only and clip["name"] not in only:
            continue
        takes = clip.get("takes", [""])
        sources = [os.path.join(src_dir, clip["video"], f'{clip["video"]}{t}_mixamo_retargeted.fbx') for t in takes]
        if not all(os.path.exists(s) for s in sources):
            print("[clip_clean] skip", clip["video"], "(not mocapped yet)", flush=True)
            continue
        for piece in clip.get("pieces", [{"name": clip["name"]}]):
            first = 1 + int(round(piece.get("from", 0.0) * FPS))
            plan = None
            loop_range = None
            entry = {"video": clip["video"], "loop": bool(piece.get("loop")), "takes": {}}
            for t, src in zip(takes, sources):
                arm = mocapLoadArmature(src)
                end = int(arm.animation_data.action.frame_range[1])
                last = min(end, 1 + int(round(piece["to"] * FPS)) - 1) if "to" in piece else end
                if loop_range is None and piece.get("loop") and piece.get("autoLoop", True):
                    loop_range = mocapLoopPoints(arm, first, last)
                if loop_range is not None:
                    first, last = loop_range[0], loop_range[1] - 1
                    entry["cutSeconds"] = [round((first - 1) / FPS, 2), round(last / FPS, 2)]
                if plan is None:
                    plan, yaw = mocapPlan(arm, first, last)
                    entry["turnDeg"] = round(math.degrees(yaw), 1)
                # "partner" in a pair's piece: what differs for the second person (hipsHeight, move, hold).
                own = {**piece, **piece.get("partner", {})} if t == "_p2" else piece
                names, locs, rots, pop = mocapProcess(arm, first, last, plan, own)
                # One take only: a person cut out of a two-person video, used as a clip of its own.
                suffix = "" if len(takes) == 1 else dict(zip(takes, piece.get("suffixes", ["", "Partner"]))).get(t, t)
                name = piece["name"] + suffix
                out = os.path.join(out_dir, name, name + ".fbx")
                mocapWrite(arm, names, locs, rots, out)
                scene = bpy.context.scene
                hips = mocapHipsXY(arm, 1, last - first + 1)
                feet = mocapFeet(arm, 1, last - first + 1)
                entry["takes"][name] = {"frames": last - first + 1, "seconds": round((last - first + 1) / FPS, 2),
                                        "loopPopDeg": pop, "footSlideCmPerFrame": mocapFootSlide(feet),
                                        "start": [round(hips[0].x, 3), round(hips[0].y, 3)]}
                print("[clip_clean] wrote", out, entry["takes"][name], flush=True)
            names_ = list(entry["takes"])
            if len(names_) == 2:
                a, b = (entry["takes"][x]["start"] for x in names_)
                entry["partnerOffset"] = [round(b[0] - a[0], 3), round(b[1] - a[1], 3)]
            report[piece["name"]] = entry
    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=1)
    print("[clip_clean] report", report_path, flush=True)


main()
