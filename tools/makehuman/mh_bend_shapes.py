# Bend shapes: each garment gets corrective morphs ("Bend_*") that keep its cloth on the outside of the skin when a joint
# bends far (sneed 2026-12-12: clothes clip through the body at the elbows, armpits, hips, crotch and knees).
#
# Why: the garment takes the skin's own bone weights (mh_common.follow_skin_weights), so it bends exactly as the skin
# does, but linear skinning shrinks anything that stands off the skin at a bent joint: the blended bone matrices scale
# the few millimetres between cloth and skin down, so at the outside of a bent elbow or knee, an arm raised over the
# shoulder or a thigh pulled up to the chest, the cloth sinks into the skin. Where the skin under the cloth is hidden
# (the cover bits) that is unseen, but near a hem, a cuff or an armhole the skin stays drawn (it must, or the body shows
# holes when the cloth slides), and there it pokes out through the cloth.
#
# What: for a set of example poses (EXAMPLES, the same in the game's GarmentBends.h), each garment point within reach
# of the skin is carried to where it should be in that pose: the same spot on the posed skin triangle under it, at its
# rest distance off the skin (never less than CLEARANCE), and pushed out of any other skin it ends up inside. The
# difference from where plain skinning puts it is taken back through the point's own blended bone matrix into rest
# space, so it is a morph like any other (the game adds it before skinning). In the game the pawn measures its joints
# each frame and sets each garment's Bend_* weights (GarmentBends.h, same features and examples as here).
#
# The features are built from joint positions only, so Blender and Unreal (different axes, mirrored handedness) agree:
#   arm_<s>: the upper arm's direction in the chest's frame (spine_03's rotation from its rest pose applied to the rest
#            frame), as (out to the side, forward, up); the right side's sideways part is mirrored, so both share examples.
#   leg_<s>: the thigh's direction the same way in the pelvis's frame.
#   elbow_<s>, knee_<s>: the bend angle between the two bones (degrees).
# Rest frame: up = neck_01 - pelvis, side = thigh_l - thigh_r (made square to up), forward = the cross of the two, with
# its sign set so the toes (foot_l -> ball_l) point forward.
import math

import numpy as np

import mh_work

# Examples: (morph name, feature, value). A direction feature's value is (side, forward, up) in its frame; a hinge's is
# the bend angle in degrees. Each side has its own morph (Bend_<name>_l / _r).
ARM_EXAMPLES = (
    ("ArmDown", (0.12, 0.05, -1.0)),      # hanging at the side (the rest pose is an A pose, 45 degrees out)
    ("ArmSide", (1.0, 0.0, 0.0)),         # raised out to the side, level
    ("ArmUp", (0.3, 0.0, 1.0)),           # straight up over the head
    ("ArmFront", (0.1, 1.0, 0.0)),        # forward, level (aiming, reaching)
    ("ArmAcross", (-0.5, 0.85, -0.1)),    # across the chest
    ("ArmBack", (0.25, -0.6, -0.75)),     # swung back (running)
)
LEG_EXAMPLES = (
    ("LegFront45", (0.08, 0.7, -0.7)),    # walking, running stride
    ("LegFront90", (0.1, 1.0, 0.05)),     # sitting
    ("LegFront120", (0.12, 0.85, 0.5)),   # crouched, knee to the chest
    ("LegSide", (0.7, 0.0, -0.7)),        # out to the side
    ("LegBack", (0.05, -0.5, -0.86)),     # back (running, kicking)
)
ELBOW_BEND = 140.0  # degrees, morph Bend_Elbow_<s>
KNEE_BEND = 130.0   # degrees, morph Bend_Knee_<s>
SHEPARD_POWER = 2.0
CLEARANCE = 0.002   # metres: the least cloth stands off the skin in a bent pose
PUSH_LIMIT = 0.025  # metres: the most a point is pushed out of other skin it ended up inside
NEAR, FAR = 0.03, 0.07   # follow weight (mh_common.garment_follow_weight): a skirt's hem keeps plain skinning
MIN_DELTA = 0.0003  # metres: smaller moves are dropped (keeps the morphs sparse)
MAX_DELTA = 0.03    # metres: no point moves further (a stray from a badly blended bone matrix)

BONES = ("pelvis", "spine_03", "neck_01", "thigh_l", "thigh_r", "calf_l", "calf_r", "foot_l", "foot_r", "ball_l",
         "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r")


def _unit(v):
    v = np.asarray(v, dtype=np.float64)
    n = np.linalg.norm(v)
    return v / n if n > 1e-12 else v


def rest_frame(ref):
    """(side, forward, up) unit vectors from the rest pose's joint positions (dict bone -> xyz)."""
    up = _unit(ref["neck_01"] - ref["pelvis"])
    side = ref["thigh_l"] - ref["thigh_r"]
    side = _unit(side - up * np.dot(side, up))
    fwd = np.cross(side, up)
    if np.dot(ref["ball_l"] - ref["foot_l"], fwd) < 0.0:
        fwd = -fwd  # mirrored axes (Unreal's): the toes say which way is forward
    return side, _unit(fwd), up


def features(pos, ref, rot_chest=None, rot_pelvis=None):
    """The pose's features (see the top of this file). pos/ref: dict bone -> joint position (same space); rot_chest,
    rot_pelvis: 3x3 rotations of spine_03 and pelvis from their rest (identity if None)."""
    side, fwd, up = rest_frame(ref)
    out = {}
    for name, rot, a, b in (("arm", rot_chest, "upperarm", "lowerarm"), ("leg", rot_pelvis, "thigh", "calf")):
        r = np.eye(3) if rot is None else np.asarray(rot, dtype=np.float64)
        fs, ff, fu = r @ side, r @ fwd, r @ up
        for s, sign in (("l", 1.0), ("r", -1.0)):
            d = _unit(pos[b + "_" + s] - pos[a + "_" + s])
            out[name + "_" + s] = np.array([sign * np.dot(d, fs), np.dot(d, ff), np.dot(d, fu)])
    for name, a, b, c in (("elbow", "upperarm", "lowerarm", "hand"), ("knee", "thigh", "calf", "foot")):
        for s in "lr":
            u = _unit(pos[b + "_" + s] - pos[a + "_" + s])
            v = _unit(pos[c + "_" + s] - pos[b + "_" + s])
            out[name + "_" + s] = math.degrees(math.acos(float(np.clip(np.dot(u, v), -1.0, 1.0))))
    return out


def _angle(a, b):
    return math.acos(float(np.clip(np.dot(_unit(a), _unit(b)), -1.0, 1.0)))


def shepard(current, rest, examples, power=SHEPARD_POWER):
    """Weights of each example direction (and of the rest direction, which has no morph) for a current direction:
    inverse-distance on the angle, summing to 1 with the rest's share left out. Exactly 1 at an example."""
    pts = [rest] + [e for e in examples]
    d = [_angle(current, p) for p in pts]
    for i, x in enumerate(d):
        if x < 1e-6:
            return [1.0 if j == i - 1 else 0.0 for j in range(len(examples))]
    inv = [1.0 / x ** power for x in d]
    total = sum(inv)
    return [w / total for w in inv[1:]]


def hinge(angle, rest, target):
    return float(np.clip((angle - rest) / max(target - rest, 1e-6), 0.0, 1.0))


def bend_weights(feat, rest_feat):
    """{morph name: weight} for a pose's features (features()) against the rest pose's."""
    out = {}
    for s in "lr":
        for name, exs, key in (("arm", ARM_EXAMPLES, "arm_"), ("leg", LEG_EXAMPLES, "leg_")):
            ws = shepard(feat[key + s], rest_feat[key + s], [_unit(e[1]) for e in exs])
            for (morph, _), w in zip(exs, ws):
                out["Bend_%s_%s" % (morph, s)] = w
        out["Bend_Elbow_" + s] = hinge(feat["elbow_" + s], rest_feat["elbow_" + s], ELBOW_BEND)
        out["Bend_Knee_" + s] = hinge(feat["knee_" + s], rest_feat["knee_" + s], KNEE_BEND)
    return out


def morph_names():
    out = []
    for s in "lr":
        out += ["Bend_%s_%s" % (m, s) for m, _ in ARM_EXAMPLES] + ["Bend_Elbow_" + s]
        out += ["Bend_%s_%s" % (m, s) for m, _ in LEG_EXAMPLES] + ["Bend_Knee_" + s]
    return out


# ---------------------------------------------------------------------------------------------------------------------
# Blender side

def joint_positions(rig):
    """World positions of the joints (pose bone heads) and the chest's and pelvis's rotations from rest (world)."""
    mw = rig.matrix_world
    pos = {n: np.array((mw @ rig.pose.bones[n].head)[:]) for n in BONES if n in rig.pose.bones}
    w3 = np.array(mw.to_3x3().normalized())

    def rot(n):
        pb = rig.pose.bones[n]
        local = np.array((pb.matrix.to_3x3() @ pb.bone.matrix_local.to_3x3().inverted()).normalized())
        return w3 @ local @ w3.T
    return pos, rot("spine_03"), rot("pelvis")


def reset_pose(rig):
    import bpy
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
        pb.location = (0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()


def _rotate_bone(rig, bone, axis_world, radians):
    """Turns a pose bone (and its children) about a world axis through its head."""
    import bpy
    from mathutils import Matrix, Vector
    pb = rig.pose.bones[bone]
    to_arm = rig.matrix_world.to_3x3().inverted()
    axis = (to_arm @ Vector(axis_world)).normalized()
    head = pb.matrix.translation.copy()
    pb.matrix = Matrix.Translation(head) @ Matrix.Rotation(radians, 4, axis) @ Matrix.Translation(-head) @ pb.matrix
    bpy.context.view_layer.update()


def pose_example(rig, kind, side, value, reset=True):
    """Poses the rig (from rest; `reset` False: on top of the pose it is in) into one example: kind "arm"/"leg" with a
    (side, forward, up) direction, or "elbow"/"knee" with a bend angle."""
    if reset:
        reset_pose(rig)
    pos, _, _ = joint_positions(rig)
    fs, ff, fu = rest_frame(pos)
    sign = 1.0 if side == "l" else -1.0
    if kind in ("arm", "leg"):
        a, b = ("upperarm", "lowerarm") if kind == "arm" else ("thigh", "calf")
        cur = _unit(pos[b + "_" + side] - pos[a + "_" + side])
        v = _unit(value)
        want = _unit(sign * v[0] * fs + v[1] * ff + v[2] * fu)
        axis = np.cross(cur, want)
        if np.linalg.norm(axis) > 1e-9:
            _rotate_bone(rig, a + "_" + side, axis, _angle(cur, want))
    else:
        a, b, c = ("upperarm", "lowerarm", "hand") if kind == "elbow" else ("thigh", "calf", "foot")
        u = _unit(pos[b + "_" + side] - pos[a + "_" + side])
        v = _unit(pos[c + "_" + side] - pos[b + "_" + side])
        rest = math.degrees(_angle(u, v))
        if kind == "elbow":
            axis = np.cross(u, v)  # further along the bend the rest pose already has
            if np.linalg.norm(axis) < 1e-3:
                axis = np.cross(u, ff)
        else:
            axis = -fs  # the shin swings back
            if np.dot(np.cross(axis, v), -ff) < 0:
                axis = -axis
        _rotate_bone(rig, b + "_" + side, axis, math.radians(value - rest))


def examples():
    """Every example as (morph, kind, side, value)."""
    out = []
    for s in "lr":
        out += [("Bend_%s_%s" % (m, s), "arm", s, v) for m, v in ARM_EXAMPLES]
        out.append(("Bend_Elbow_" + s, "elbow", s, ELBOW_BEND))
        out += [("Bend_%s_%s" % (m, s), "leg", s, v) for m, v in LEG_EXAMPLES]
        out.append(("Bend_Knee_" + s, "knee", s, KNEE_BEND))
    return out


def _world_mesh(obj, evaluated):
    """World vertex positions, vertex normals and triangles (evaluated: through modifiers, i.e. posed)."""
    import bpy
    deps = bpy.context.evaluated_depsgraph_get()
    src = obj.evaluated_get(deps) if evaluated else obj
    me = src.to_mesh() if evaluated else obj.data
    mw = obj.matrix_world
    n = len(me.vertices)
    co = np.empty(n * 3)
    me.vertices.foreach_get("co", co)
    nor = np.empty(n * 3)
    me.vertices.foreach_get("normal", nor)
    me.calc_loop_triangles()
    tris = np.empty(len(me.loop_triangles) * 3, dtype=np.int64)
    me.loop_triangles.foreach_get("vertices", tris)
    if evaluated:
        src.to_mesh_clear()
    m = np.array(mw)
    p = co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]
    nm = np.linalg.inv(m[:3, :3]).T
    nn = nor.reshape(-1, 3) @ nm.T
    nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-12)
    return p, nn, tris.reshape(-1, 3)


def _tri_normals(p, tris):
    n = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def _attach(body_p, body_tris, pts):
    """Nearest spot on the body for each point: triangle, barycentric weights, offset along the triangle's normal and
    the distance."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    bvh = BVHTree.FromPolygons([Vector(x) for x in body_p], body_tris.tolist(), all_triangles=True)
    n = len(pts)
    face = np.zeros(n, dtype=np.int64)
    spot = np.zeros((n, 3))
    for i, q in enumerate(pts):
        loc, _, idx, _ = bvh.find_nearest(Vector(q), 1.0)
        if loc is not None:
            face[i], spot[i] = idx, loc[:]
    c = body_p[body_tris[face]]
    v0, v1, v2 = c[:, 1] - c[:, 0], c[:, 2] - c[:, 0], spot - c[:, 0]
    d00, d01, d11 = (v0 * v0).sum(1), (v0 * v1).sum(1), (v1 * v1).sum(1)
    d20, d21 = (v2 * v0).sum(1), (v2 * v1).sum(1)
    den = np.maximum(d00 * d11 - d01 * d01, 1e-18)
    b1 = (d11 * d20 - d01 * d21) / den
    b2 = (d00 * d21 - d01 * d20) / den
    bary = np.stack([1 - b1 - b2, b1, b2], axis=1)
    tn = _tri_normals(body_p, body_tris)[face]
    along = ((pts - spot) * tn).sum(1)
    return face, bary, along, np.linalg.norm(pts - spot, axis=1)


def outward_fix(rest_attach, posed, body_posed, body_tris, clearance=CLEARANCE, limit=PUSH_LIMIT):
    """How far each posed garment point must move to sit outside the skin again (zero where it already does):
    1. off its own skin: at least its rest distance along the posed triangle's normal (at least `clearance` where it was
       outside the skin at rest; cloth that sat under the skin at rest stays as it is);
    2. out of any other skin it now lies inside (the chest under a sleeve when the arm comes down), along that skin's
       normal to `clearance`, at most `limit`; not in a crease, where the other skin faces its own (both cannot be met).
    Only ever outwards: cloth that stands further off than at rest keeps plain skinning's place."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    face, bary, along, _ = rest_attach
    c = body_posed[body_tris[face]]
    spot = np.einsum("ij,ijk->ik", bary, c)
    tn_all = _tri_normals(body_posed, body_tris)
    tn = tn_all[face]
    now = ((posed - spot) * tn).sum(1)
    need = np.where(along > 0.0, np.maximum(along, clearance) - now, 0.0)
    need = np.clip(need, 0.0, limit)
    out = posed + tn * need[:, None]
    bvh = BVHTree.FromPolygons([Vector(x) for x in body_posed], body_tris.tolist(), all_triangles=True)
    for i, q in enumerate(out):
        if along[i] <= 0.0:
            continue
        loc, nrm, idx, _ = bvh.find_nearest(Vector(q), limit)
        if loc is None or idx == face[i]:
            continue
        nrm = np.array(nrm[:])
        if float(np.dot(nrm, tn[i])) < -0.3:
            continue  # a crease: the other skin faces this point's own
        depth = float(np.dot(q - np.array(loc[:]), nrm))
        if -limit < depth < clearance:
            out[i] = q + nrm * (clearance - depth)
    return out - posed


def _smooth(delta, edges, keep, rounds=2):
    """A couple of rounds of neighbour averaging over the garment's edges (points with no move keep none)."""
    if len(edges) == 0:
        return delta
    for _ in range(rounds):
        acc = np.zeros_like(delta)
        cnt = np.zeros(len(delta))
        np.add.at(acc, edges[:, 0], delta[edges[:, 1]])
        np.add.at(acc, edges[:, 1], delta[edges[:, 0]])
        np.add.at(cnt, edges[:, 0], 1)
        np.add.at(cnt, edges[:, 1], 1)
        avg = acc / np.maximum(cnt, 1)[:, None]
        delta = np.where(keep[:, None], 0.5 * delta + 0.5 * avg, delta)
    return delta


def _deform_matrices(rig):
    """Per deform bone: the 3x3 world-space part of its skinning matrix (pose from rest)."""
    mw = np.array(rig.matrix_world)
    inv = np.linalg.inv(mw)
    out = {}
    for pb in rig.pose.bones:
        if not pb.bone.use_deform:
            continue
        m = np.array(pb.matrix) @ np.linalg.inv(np.array(pb.bone.matrix_local))
        out[pb.name] = (mw @ m @ inv)[:3, :3]
    return out


def _vertex_weights(g):
    """(names, n x k weights) of the garment's vertex groups."""
    names = [vg.name for vg in g.vertex_groups]
    w = np.zeros((len(g.data.vertices), len(names)))
    for v in g.data.vertices:
        for e in v.groups:
            w[v.index, e.group] = e.weight
    return names, w


def add_bend_shapes(rig, body, garments, log=print, only=None):
    """Adds the Bend_* morphs (top of this file) to each garment. Call with the rig in its rest pose, after the
    garments' weights are final (follow_skin_weights) and before prepare_for_unreal. `only`: example morph names to
    make (tests)."""
    import bpy
    if body is None or not garments:
        return
    garments = [g for g in garments if any(m.type == "ARMATURE" and m.object == rig for m in g.modifiers)]
    if not garments:
        log("bend shapes: no garment is skinned to the rig")
        return
    for o in [body] + list(garments):
        if o.data.shape_keys:
            for k in o.data.shape_keys.key_blocks:
                k.value = 0.0
    reset_pose(rig)
    body_rest, _, body_tris = _world_mesh(body, evaluated=True)
    rest = {}
    for g in garments:
        gp, _, _ = _world_mesh(g, evaluated=True)
        att = _attach(body_rest, body_tris, gp)
        names, w = _vertex_weights(g)
        follow = np.clip((FAR - att[3]) / (FAR - NEAR), 0.0, 1.0)
        follow = follow * follow * (3.0 - 2.0 * follow)
        edges = np.array([e.vertices[:] for e in g.data.edges], dtype=np.int64).reshape(-1, 2)
        if not g.data.shape_keys:
            g.shape_key_add(name="Basis", from_mix=False)
        rest[g.name] = (gp, att, names, w, follow, edges)
    to_local = {g.name: np.linalg.inv(np.array(g.matrix_world)[:3, :3]) for g in garments}
    # What the rest pose itself would move (clearance, pushes out of the skin): left out of every example's morph, or
    # several morphs at once would add it up several times.
    base_fix = {}
    # What a garment had to move over exactly this body in exactly this pose is taken from the last time (mh_work.py).
    boxes = {g.name: mh_work.Box("bends", g.get("rim3d_garment") or g.name).__enter__() for g in garments}

    def fix(g, posed, body_p):
        body_key = mh_work.key(("mh_bend_shapes.py",), body_p, body_tris) if body_p is not fix.body else fix.key
        fix.body, fix.key = body_p, body_key
        att = rest[g.name][1]
        return boxes[g.name].get(mh_work.key(("mh_bend_shapes.py",), body_key, posed, att),
                                 lambda: {"move": outward_fix(att, posed, body_p, body_tris)})["move"]
    fix.body = None
    for g in garments:
        gp, att, names, w, follow, edges = rest[g.name]
        base_fix[g.name] = fix(g, gp, body_rest) * follow[:, None]
    made = 0
    for morph, kind, side, value in examples():
        if only and morph not in only:
            continue
        pose_example(rig, kind, side, value)
        most = 0.0
        body_p, body_n, _ = _world_mesh(body, evaluated=True)
        mats = _deform_matrices(rig)
        for g in garments:
            gp, att, names, w, follow, edges = rest[g.name]
            posed, _, _ = _world_mesh(g, evaluated=True)
            move = fix(g, posed, body_p) * follow[:, None]
            # Back to rest space through each point's own blended bone matrix (what the game's skinning applies).
            a = np.zeros((len(gp), 3, 3))
            for j, n in enumerate(names):
                if n in mats:
                    a += w[:, j, None, None] * mats[n][None]
            tot = w[:, [j for j, n in enumerate(names) if n in mats]].sum(1) if names else np.zeros(len(gp))
            ok = (tot > 1e-6) & (np.abs(np.linalg.det(a)) > 1e-3)
            a[~ok] = np.eye(3)
            delta = np.einsum("nij,nj->ni", np.linalg.inv(a), move) - base_fix[g.name]
            delta[~ok] = 0.0
            delta = _smooth(delta, edges, follow > 0.0)
            size = np.linalg.norm(delta, axis=1)
            delta *= np.minimum(1.0, MAX_DELTA / np.maximum(size, 1e-12))[:, None]
            delta[size < MIN_DELTA] = 0.0
            local = delta @ to_local[g.name].T
            key = g.data.shape_keys.key_blocks.get(morph) or g.shape_key_add(name=morph, from_mix=False)
            basis = np.empty(len(gp) * 3)
            g.data.shape_keys.key_blocks[0].data.foreach_get("co", basis)
            key.data.foreach_set("co", (basis + local.ravel()).astype(np.float32))
            key.value = 0.0
            made += 1
            most = max(most, float(np.linalg.norm(delta, axis=1).max()) if len(delta) else 0.0)
        log("bend shape", morph, "on", len(garments), "garments, largest move %.1f mm" % (1000.0 * most))
    for box in boxes.values():
        box.__exit__(None, None, None)
    reset_pose(rig)
    bpy.context.view_layer.update()
    log("bend shapes:", made, "made")
