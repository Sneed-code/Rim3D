# The part of a body build the skeleton does (docs/design/body-builds.md): a big build's shoulders and hips are further
# apart. mh_builds.py's shapes hold the whole body as it stands; the game moves the arm and leg joints outward by the
# numbers in creator.json's "builds" (BodyBuild.h), which carries the skin on those bones along, so that much is taken
# out of the shape key here. Standing as modelled the two add up to the shape; with the arm raised the shoulder still
# turns about its own joint instead of swinging a shifted arm round the old one.
CHAIN = {"arm": "upperarm_", "leg": "thigh_"}


def chain_weights(rig, o, first):
    """Each vertex's weight on a bone and everything under it."""
    import numpy as np
    top = rig.data.bones.get(first)
    out = np.zeros(len(o.data.vertices))
    if top is None:
        return out
    names = {first} | {b.name for b in top.children_recursive}
    wanted = {g.index for g in o.vertex_groups if g.name in names}
    deform = {g.index for g in o.vertex_groups if rig.data.bones.get(g.name)}
    if not wanted:
        return out
    for v in o.data.vertices:
        whole = part = 0.0
        for g in v.groups:
            if g.group in deform:
                whole += g.weight
                if g.group in wanted:
                    part += g.weight
        if whole > 1e-6:
            out[v.index] = part / whole
    return out


def joints_carry(rig, meshes, builds, left_sign=1.0, log=print):
    """Takes the outward move of the arm and leg joints out of the build keys (metres, {"Massive": [arm, leg]})."""
    import numpy as np
    for o in meshes:
        keys = o.data.shape_keys
        if not keys:
            continue
        turn = np.array(o.matrix_world.to_3x3().inverted())
        weights = None
        for name, move in builds.items():
            key = keys.key_blocks.get(name)
            if key is None:
                continue
            if weights is None:
                weights = {(kind, side): chain_weights(rig, o, first + side)
                           for kind, first in CHAIN.items() for side in ("l", "r")}
                if max(w.max(initial=0.0) for w in weights.values()) < 1e-4:
                    break
            x = sum(weights[kind, side] * metres * (left_sign if side == "l" else -left_sign)
                    for kind, metres in zip(("arm", "leg"), move) for side in ("l", "r"))
            co = np.empty(len(o.data.vertices) * 3, dtype=np.float32)
            key.data.foreach_get("co", co)
            co = co.reshape(-1, 3) - np.outer(x, turn[:, 0])
            key.data.foreach_set("co", co.astype(np.float32).reshape(-1))
    log("builds: joints carry", ", ".join(builds))


FINGERS = ("index", "middle", "ring", "pinky")


def reach_moves(joints, x, reach):
    """How far the game's skeleton (FMakeHumanSuitNode) moves a point that hangs on each bone, for a race's `reach` (mh_races.py),
    one side: {bone: (points, 3)} for the points `x`, and which shape holds it. `joints` are the resting joints without their
    side; a bone not named moves with the nearest one above it that is."""
    import numpy as np
    long, hand, finger = reach["armLength"] - 1, reach["hand"], reach["finger"] - 1
    s, e, w = joints["upperarm"], joints["lowerarm"], joints["hand"]
    out = np.array([np.sign(s[0]) * reach["arm"], 0.0, 0.0])

    def along(a, b):
        d = (b - a) / np.linalg.norm(b - a)
        return np.outer((x - a) @ d, d) * long
    body = {"upperarm": out + along(s, e), "lowerarm": out + (e - s) * long + along(e, w), "hand": out + (w - s) * long + 0 * x}
    hands = {"hand": (x - w) * (hand - 1)}
    for f in FINGERS:
        one, two, three = (joints[f"{f}_0{i}"] for i in (1, 2, 3))
        hands[f + "_02"] = hands["hand"] + (two - one) * hand * finger
        hands[f + "_03"] = hands[f + "_02"] + (three - two) * hand * finger
    return {"Body": body, "Hands": hands, "Feet": {"foot": (x - joints["foot"]) * (reach["foot"] - 1)}}


def races_carry(rig, meshes, races, log=print):
    """Takes out of the races' shapes what the skeleton does of them: longer arms and fingers, bigger hands and feet."""
    import numpy as np
    world = np.array(rig.matrix_world)
    for o in meshes:
        keys = o.data.shape_keys
        if not keys or not any(k.name.startswith("Race") for k in keys.key_blocks):
            continue
        n = len(o.data.vertices)
        m = np.array(o.matrix_world)
        co = np.empty(n * 3, dtype=np.float32)
        keys.key_blocks[0].data.foreach_get("co", co)
        x = co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]
        back = np.linalg.inv(m[:3, :3])
        chains = {}
        for race, reach in races.items():
            for part in ("Body", "Hands", "Feet"):
                key = keys.key_blocks.get(race + part)
                if key is None:
                    continue
                move = np.zeros((n, 3))
                for side in "lr":
                    joints = {b.name[:-2]: world[:3, :3] @ np.array(b.head_local) + world[:3, 3] for b in rig.data.bones if b.name.endswith("_" + side)}
                    if not all(j in joints for j in ("upperarm", "lowerarm", "hand", "foot", "pinky_03")):
                        continue
                    moves = reach_moves(joints, x, reach)[part]
                    # Each bone's own share: its chain's less the chains further down that move differently.
                    for bone in moves:
                        if bone + side not in chains:
                            chains[bone + side] = chain_weights(rig, o, bone + "_" + side)
                    above = {"lowerarm": "upperarm", **({"hand": "lowerarm"} if part == "Body" else {})}
                    for bone, d in moves.items():
                        up = above.get(bone) or (bone[:-1] + "2" if bone.endswith("_03") else "hand" if bone.endswith("_02") else None)
                        move += chains[bone + side][:, None] * (d - (moves[up] if up else 0.0))
                key.data.foreach_get("co", co)
                key.data.foreach_set("co", (co.reshape(-1, 3) - move @ back.T).astype(np.float32).reshape(-1))
    log("races: the skeleton carries the arms, hands and feet of", ", ".join(races))


# ---------------------------------------------------------------- cloth over the big builds
# A garment point keeps its spot on the skin and its distance off it (mh_common.follow_skin_morphs), but a garment's faces are
# larger than the skin's: over a shape that bulges more than the body they were made on, the middle of a face sinks in. So
# each spot of skin that lies under a garment at rest is followed too, and where it comes through, the face over it is
# lifted until it stands clear. `with` morphs are on at the same time: "more on the belly" is only seen on a fat body.
WORN_WITH = {"Heavy": {}, "Obese": {}, "Muscular": {}, "Massive": {}, "BigBoned": {}, "FatBelly": {"Obese": 1.0},
             "FatHips": {"Obese": 1.0}, "FatUpper": {"Obese": 1.0}, "MuscleTorso": {"Massive": 1.0},
             "MuscleArms": {"Massive": 1.0}, "MuscleLegs": {"Massive": 1.0}}
NEW = ("Obese", "Massive", "BigBoned", "FatBelly", "FatHips", "FatUpper", "MuscleTorso", "MuscleArms", "MuscleLegs")
MUSCLE = ("Massive", "MuscleTorso", "MuscleArms", "MuscleLegs", "BigBoned")
# The largest breasts (mh_breasts.py): a pass of its own, only for garments that lie over them, so every other garment and key
# stays what it was and takes no longer.
CHEST = {"BreastsFull": {"BreastsLarge": 1.0}}
CHEST_LIFTS = {"BreastsLarge": {}, **CHEST}     # in the poses, MakeHuman's largest too: skin came through snug tops
CHEST_MOVES = 0.01   # metres its key moves some point of a garment that lies over them
FINER_BODIES = ("obese", "massive", "massive and obese")     # that the finer level is looked at on once more
CLEAR = 0.007        # metres cloth keeps off the skin on a big build, where it did at rest (less where it lay closer)
REACH = 0.06         # metres off the skin a garment still counts as lying over it


def _keys(o):
    import numpy as np
    m = np.array(o.matrix_world)
    n = len(o.data.vertices)

    def read(k):
        co = np.empty(n * 3, dtype=np.float32)
        k.data.foreach_get("co", co)
        return co.reshape(-1, 3).astype(np.float64) @ m[:3, :3].T + m[:3, 3]
    blocks = o.data.shape_keys.key_blocks
    base = read(blocks[0])
    races = race_keys()
    return base, {k.name: read(k) - base for k in blocks[1:] if k.name in WORN_WITH or k.name in races or k.name in CHEST_LIFTS}, m


def _tris(o):
    import numpy as np
    o.data.calc_loop_triangles()
    t = np.empty(len(o.data.loop_triangles) * 3, dtype=np.int64)
    o.data.loop_triangles.foreach_get("vertices", t)
    return t.reshape(-1, 3)


def crotch(rig, points, size=1.0):
    """0 .. 1: how much each point (metres; or `size` of them to a metre, as the rig stands) lies over the anatomy between the legs, which no trousers may follow on
    a muscular build: a pawn's skin is cut away there under them (MakeHumanCrotchCoverBit)."""
    import numpy as np
    top = np.mean([(rig.matrix_world @ rig.data.bones["thigh_" + s].head_local)[:] for s in "lr"], axis=0)
    points, top = points / size, top / size
    side = 1 - np.clip((np.abs(points[:, 0] - top[0]) - 0.045) / 0.03, 0, 1)
    high = 1 - np.clip((points[:, 2] - top[2] - 0.00) / 0.04, 0, 1)
    low = 1 - np.clip((top[2] - 0.17 - points[:, 2]) / 0.04, 0, 1)
    return side * high * low


def smooth_over_crotch(rig, cloth, moves):
    """The cloth there takes the move of the cloth round it instead (in place)."""
    import numpy as np
    mask = crotch(rig, cloth)
    inside, ring = np.where(mask > 0)[0], np.where(mask <= 0.02)[0]
    if not len(inside) or not len(ring):
        return
    near = ring[(np.abs(cloth[ring] - cloth[inside].mean(0)) < np.ptp(cloth[inside], axis=0) / 2 + 0.06).all(axis=1)]
    if len(near) < 20:
        return
    for i in inside:
        d2 = ((cloth[near] - cloth[i]) ** 2).sum(1)
        w = np.exp(-(d2 - d2.min()) / (2 * 0.03 ** 2))
        w /= w.sum()
        for name in moves:
            moves[name][i] += ((w[:, None] * moves[name][near]).sum(0) - moves[name][i]) * mask[i]


RACE_LIFT = 0.03     # metres: cloth is lifted no further than this off a race's body (in a fold between two bulges it would run away)
SMOOTH = 24          # rounds of evening out what cloth does over a race's bulges: it spans the fold under a big chest


def race_wear(female):
    """[(shape, what is on with it)] for the races whose build is far from a human's: cloth lies smooth on them as they usually are and
    clears them fat and giant too. The usual one comes first."""
    import mh_races
    return [("Race" + race.capitalize() + "Body", dict(on, **{"Race" + race.capitalize() + "Head": 1.0}))
            for race, spec in mh_races.RACES.items() for on in spec.get("wear", {}).get("f" if female else "m", ())]


def seams(points):
    """Which place each point lies on: the two sides of a seam share one."""
    import numpy as np
    return np.unique(np.round(points * 1e4).astype(np.int64), axis=0, return_inverse=True)[1].ravel()


def together(move, place):
    """The two sides of a seam go together."""
    import numpy as np
    out = np.zeros((place.max() + 1, 3))
    np.add.at(out, place, move)
    return (out / np.bincount(place)[:, None])[place]


def evened(move, tris, place, rounds=SMOOTH):
    """A move of cloth, evened out from point to point over the cloth."""
    import numpy as np
    count = np.bincount(place)[:, None]
    move, whole = np.zeros((len(count), 3)), move
    np.add.at(move, place, whole)
    move, tris = move / count, place[tris]
    e = np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
    e = np.concatenate([e, e[:, ::-1]])
    count = np.maximum(np.bincount(e[:, 0], minlength=len(move)), 1)[:, None]
    for _ in range(rounds):
        near = np.zeros_like(move)
        np.add.at(near, e[:, 0], move[e[:, 1]])
        move = 0.5 * move + 0.5 * near / count
    return move[place]


def lift_clear(skin_at, dirs, cloth, tris, face, bary, want, most=1.0, rounds=12):
    """How far each cloth point moves so that the cloth stands `want` metres off the spots of skin under it (skin_at, dirs outward;
    face and bary: the place on the cloth over each)."""
    import numpy as np
    lift = np.zeros_like(cloth)
    for _ in range(rounds):
        over = np.einsum("ij,ijk->ik", bary, (cloth + lift)[tris[face]])
        short = np.clip(want - ((over - skin_at) * dirs).sum(1), 0.0, 0.03) * most
        if short.max(initial=0.0) < 2e-4:
            break
        push, share = np.zeros_like(cloth), np.zeros(len(cloth))
        for i in range(3):
            v = tris[face, i]
            np.add.at(push, v, dirs * (short * bary[:, i] * short)[:, None])
            np.add.at(share, v, bary[:, i] * short)
        lift += push / np.maximum(share, 1e-9)[:, None]
    return lift


def over_chest(move):
    import numpy as np
    return float(np.linalg.norm(move, axis=1).max(initial=0.0)) > CHEST_MOVES


def lift_off_skin(body, garments, rounds=12, log=print, female=False):
    """Lifts each garment's build keys until no skin that it covers at rest comes through it."""
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    if body is None or not body.data.shape_keys:
        return
    skin, moves, _ = _keys(body)
    faces = _tris(body)

    def normals(p):
        n = np.cross(p[faces[:, 1]] - p[faces[:, 0]], p[faces[:, 2]] - p[faces[:, 0]])
        out = np.zeros_like(p)
        for i in range(3):
            np.add.at(out, faces[:, i], n)
        return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)

    n0 = normals(skin)
    # Every skin point and the middle of every skin face.
    corner = np.concatenate([np.repeat(np.arange(len(skin))[:, None], 3, axis=1), faces])
    p0, m0 = skin[corner].mean(axis=1), n0[corner].mean(axis=1)
    rig = body.find_armature()
    anatomy = crotch(rig, p0) >= 0.5
    for g in garments:
        if not g.data.shape_keys:
            continue
        cloth, own, m = _keys(g)
        smooth_over_crotch(rig, cloth, {k: v for k, v in own.items() if k in MUSCLE or k.startswith("Race")})
        tris = _tris(g)
        tree = BVHTree.FromPolygons(cloth.tolist(), tris.tolist(), all_triangles=True)
        lo, hi = cloth.min(0) - REACH, cloth.max(0) + REACH
        at, face, spot, off = [], [], [], []
        for i in np.where(((p0 > lo) & (p0 < hi)).all(axis=1))[0]:
            start = p0[i] - m0[i] * 0.004
            hit = tree.ray_cast(Vector(start), Vector(m0[i]), REACH)
            if hit[0] is not None and float(np.dot(np.array(hit[1]), m0[i])) > 0.2:
                at.append(i)
                face.append(hit[2])
                spot.append(hit[0][:])
                off.append(hit[3] - 0.004)
        if not at:
            continue
        at, face, spot, off = np.array(at), np.array(face), np.array(spot), np.array(off)
        c = cloth[tris[face]]
        v0, v1, v2 = c[:, 1] - c[:, 0], c[:, 2] - c[:, 0], spot - c[:, 0]
        d00, d01, d11, d20, d21 = ((a * b).sum(1) for a, b in ((v0, v0), (v0, v1), (v1, v1), (v2, v0), (v2, v1)))
        den = np.maximum(d00 * d11 - d01 * d01, 1e-18)
        b1, b2 = (d11 * d20 - d01 * d21) / den, (d00 * d21 - d01 * d20) / den
        bary = np.clip(np.stack([1 - b1 - b2, b1, b2], axis=1), 0, 1)
        want, over_skin = np.clip(off, 0.0, CLEAR), ~anatomy[at]
        most = 0.0
        seen = set()
        for name, extra in [(k, WORN_WITH[k]) for k in NEW] + race_wear(female) + list(CHEST_LIFTS.items()):
            if name not in moves or name not in own or (name in CHEST_LIFTS and not over_chest(own[name])):
                continue
            body_now = skin + moves[name] + sum(moves[k] * w for k, w in extra.items() if k in moves)
            cloth_now = cloth + own[name] + sum(own[k] * w for k, w in extra.items() if k in own)
            race, chest = name.startswith("Race"), name in CHEST_LIFTS
            if (race or chest) and name not in seen:
                seen.add(name)
                now = own[name] if chest else cloth_now - cloth
                even = evened(now, tris, seams(cloth), SMOOTH if name != "BreastsLarge" else 8) - now
                own[name], cloth_now = own[name] + even, cloth_now + even
            n = normals(body_now)
            q, dirs = body_now[corner[at]].mean(axis=1), n[corner[at]].mean(axis=1)
            most_of = over_skin if race or name in MUSCLE else 1.0
            lift = lift_clear(q, dirs, cloth_now, tris, face, bary, want, most_of, rounds)
            if chest:     # cloth is stretched over the whole bulge: wide first, then less and less, or each small spot under it shows
                lift = np.zeros_like(lift)
                for wide in (24, 16, 10, 6, 4):
                    lift += evened(1.5 * lift_clear(q, dirs, cloth_now + lift, tris, face, bary, want, most_of, rounds), tris, seams(cloth), wide)
                lift *= np.minimum(1.0, RACE_LIFT / np.maximum(np.linalg.norm(lift, axis=1), 1e-9))[:, None]
            if race:      # (evened out, or it leaves dents; then what is still too low)
                lift = evened(lift, tris, seams(cloth), 6)
                lift += evened(lift_clear(q, dirs, cloth_now + lift, tris, face, bary, want, most_of, rounds), tris, seams(cloth), 4)
                lift *= np.minimum(1.0, RACE_LIFT / np.maximum(np.linalg.norm(lift, axis=1), 1e-9))[:, None]
                lift = together(lift, seams(cloth))
            own[name] = own[name] + lift
            most = max(most, float(np.linalg.norm(lift, axis=1).max()))
            inv = np.linalg.inv(m[:3, :3])
            co = ((cloth + own[name] - m[:3, 3]) @ inv.T).astype(np.float32)
            g.data.shape_keys.key_blocks[name].data.foreach_set("co", co.reshape(-1))
        log("garment", g.name, "lifted off the big builds' skin, at most %.1f mm" % (most * 1000))


# ---------------------------------------------------------------- what build_check.py measures
# Whole poses made of the bend examples (mh_bend_shapes.py), so the cloth's own bend morphs are known to be on in full.
POSES = {
    "rest": [],
    "stand": [("arm", "l", "ArmDown"), ("arm", "r", "ArmDown")],
    "stand_wide": [("arm", "l", (0.42, 0.05, -1.0)), ("arm", "r", (0.42, 0.05, -1.0))],
    "aim": [("arm", "l", "ArmFront"), ("arm", "r", "ArmFront")],
    "arms_up": [("arm", "l", "ArmUp"), ("arm", "r", "ArmUp")],
    "sit": [("leg", "l", "LegFront90"), ("leg", "r", "LegFront90"), ("knee", "l", 90.0), ("knee", "r", 90.0)],
    "run": [("leg", "l", "LegFront45"), ("leg", "r", "LegBack"), ("knee", "r", 80.0), ("arm", "l", "ArmBack"),
            ("arm", "r", "ArmFront"), ("elbow", "l", 90.0), ("elbow", "r", 90.0)],
    "crouch": [("leg", "l", "LegFront120"), ("leg", "r", "LegFront120"), ("knee", "l", 130.0), ("knee", "r", 130.0)],
}


def _dump_mesh(o, tag, bones, out, only=None):
    """One mesh in metres (world): points, keys, triangles, and the four strongest bones of each point."""
    import numpy as np
    m = np.array(o.matrix_world)
    n = len(o.data.vertices)
    keys = o.data.shape_keys.key_blocks if o.data.shape_keys else []
    base = np.empty(n * 3, dtype=np.float32)
    (keys[0].data if keys else o.data.vertices).foreach_get("co", base)
    base = base.reshape(-1, 3)
    out[tag + "/base"] = (base @ m[:3, :3].T + m[:3, 3]).astype(np.float32)
    names = []
    for k in list(keys)[1:]:
        if only and k.name not in only:
            continue
        co = np.empty(n * 3, dtype=np.float32)
        k.data.foreach_get("co", co)
        d = ((co.reshape(-1, 3) - base) @ m[:3, :3].T).astype(np.float32)
        if np.abs(d).max(initial=0.0) > 2e-5:
            out[tag + "/key/" + k.name] = d
            names.append(k.name)
    o.data.calc_loop_triangles()
    tri = np.empty(len(o.data.loop_triangles) * 3, dtype=np.int32)
    o.data.loop_triangles.foreach_get("vertices", tri)
    out[tag + "/tris"] = tri.reshape(-1, 3)
    # The four strongest bones of each point, as the game skins it.
    ids, w = np.zeros((n, 4), dtype=np.int16), np.zeros((n, 4), dtype=np.float32)
    index = {g.index: bones.index(g.name) for g in o.vertex_groups if g.name in bones}
    for v in o.data.vertices:
        best = sorted(((g.weight, index[g.group]) for g in v.groups if g.group in index), reverse=True)[:4]
        for i, (x, b) in enumerate(best):
            ids[v.index, i], w[v.index, i] = b, x
    out[tag + "/bones"], out[tag + "/weights"] = ids, w / np.maximum(w.sum(1, keepdims=True), 1e-6)
    return names


BODY_FILE = "builds.npz"
BUILD_KEYS = tuple(WORN_WITH) + ("Thin", "Soft", "Petite")


def race_keys():
    """The body and head shapes of the races whose build is far from a human's (mh_races.py "fitted"): a suit bends to them as to a build.
    Not their hands and feet, which go back to a human's under gloves and boots."""
    import mh_races
    return tuple("Race" + race.capitalize() + part for race, spec in mh_races.RACES.items() if "fitted" in spec for part in ("Body", "Head"))


def dump_body(rig, body, path, log=print):
    """The body with its build keys, beside its FBX: what suit_builds.py bends the suits of armour by."""
    import json
    import numpy as np
    bones = [b.name for b in rig.data.bones]
    out = {"heads": np.array([(rig.matrix_world @ b.head_local)[:] for b in rig.data.bones])}
    keys = _dump_mesh(body, "body", bones, out, BUILD_KEYS + race_keys())
    out["meta"] = np.frombuffer(json.dumps({"bones": bones, "body_keys": keys}).encode(), dtype=np.uint8)
    np.savez_compressed(path, **out)
    log("builds of the body in", path)


def _dump_paint(o, tag, out):
    """Each triangle's place in the texture and its material; returns the picture files of the materials (build_show.py)."""
    import bpy
    import numpy as np
    uv = np.empty(len(o.data.loops) * 2)
    o.data.uv_layers.active.data.foreach_get("uv", uv)
    count = len(o.data.loop_triangles)
    loops, mat = np.empty(count * 3, dtype=np.int64), np.empty(count, dtype=np.int32)
    o.data.loop_triangles.foreach_get("loops", loops)
    o.data.loop_triangles.foreach_get("material_index", mat)
    out[tag + "/tri_uv"] = uv.reshape(-1, 2)[loops].reshape(-1, 3, 2).astype(np.float32)
    out[tag + "/tri_mat"] = mat
    files = []
    for m in o.data.materials:
        nodes = m.node_tree.nodes if m and m.node_tree else []
        images = [bpy.path.abspath(n.image.filepath) for n in nodes if n.type == "TEX_IMAGE" and n.image]
        files.append({"name": m.name if m else "", "images": images})
    return files


def fit_arrays(rig, body, garments, cover_png, painted=False):
    """Body, garments, their keys, weights and each pose's bone matrices, in metres (mh_build_poses.Fit)."""
    import json
    import os
    import bpy
    import numpy as np
    import mh_bend_shapes as bends
    out, meta = {}, {"garments": [], "poses": {}, "bones": [], "parents": {}}
    bones = [b.name for b in rig.data.bones]
    meta["bones"] = bones
    meta["parents"] = {b.name: b.parent.name if b.parent else "" for b in rig.data.bones}
    mw = np.array(rig.matrix_world)
    out["heads"] = np.array([(rig.matrix_world @ b.head_local)[:] for b in rig.data.bones])

    meta["body_keys"] = _dump_mesh(body, "body", bones, out)
    paint = {"body": _dump_paint(body, "body", out)}      # (its texture places are what the cover is read by)
    cover = os.path.splitext(cover_png)[0] + ".json"
    meta["cover"] = json.load(open(cover, encoding="utf-8")) if os.path.exists(cover) else {}
    for g in garments:
        name = g.get("rim3d_garment") or g.name
        meta["garments"].append(name)
        if g.get("rim3d_no_cover"):
            meta.setdefault("bare", []).append(name)
        _dump_mesh(g, "g/" + name, bones, out)
        if painted:
            paint["g/" + name] = _dump_paint(g, "g/" + name, out)
    examples = {**dict(bends.ARM_EXAMPLES), **dict(bends.LEG_EXAMPLES)}
    for pose, parts in POSES.items():
        bends.reset_pose(rig)
        on = {}
        for kind, side, what in parts:
            value = examples[what] if isinstance(what, str) else what
            bends.pose_example(rig, kind, side, value, reset=False)
            if isinstance(what, str):
                on["Bend_%s_%s" % (what, side)] = 1.0
            elif kind in ("elbow", "knee"):
                full = bends.ELBOW_BEND if kind == "elbow" else bends.KNEE_BEND
                on["Bend_%s_%s" % (kind.capitalize(), side)] = min(1.0, what / full)
        inv = np.linalg.inv(mw)
        out["pose/" + pose] = np.stack([mw @ np.array(rig.pose.bones[b].matrix)
                                        @ np.linalg.inv(np.array(rig.data.bones[b].matrix_local)) @ inv for b in bones])
        meta["poses"][pose] = on
    bends.reset_pose(rig)
    bpy.context.view_layer.update()
    meta["paint"] = paint
    out["meta"] = np.frombuffer(json.dumps(meta).encode(), dtype=np.uint8)
    return out


def dump_fit(rig, body, garments, cover_png, path, log=print):
    """The same as one .npz for build_check.py and build_show.py."""
    import numpy as np
    np.savez_compressed(path, **fit_arrays(rig, body, garments, cover_png, painted=True))
    log("fit written for the build check:", path)


def lift_in_poses(rig, body, garments, builds, cover_png, log=print, finer=False):
    """Lifts each garment's build keys off the drawn skin in every pose (mh_build_poses.py). After the bend shapes and the
    cover are made; only the keys the builds brought change, and only on garments that have them. `finer`: these are the finer level's body and
    clothes (mh_smooth.py): only what still comes through there, on the biggest bodies."""
    import os
    import numpy as np
    import mh_build_poses as poses
    if body is None or not body.data.shape_keys or not garments or not os.path.exists(cover_png):
        return
    fit = poses.Fit(fit_arrays(rig, body, garments, cover_png), builds)
    lifted = poses.lift(fit, poses.cover_bits(cover_png, fit.d["body/tri_uv"]), NEW, log=log,
                        **(dict(only=FINER_BODIES, sweeps=0) if finer else {}))
    # Then the breasts: first as large as MakeHuman has them, then the rest of the way.
    for name, extra in CHEST_LIFTS.items():
        chest = [g for g in fit.meta["garments"] if over_chest(fit.d.get("g/" + g + "/key/" + name, np.zeros((1, 3))))]
        if chest:
            on = {b + name: dict(m, **{name: 1.0}, **extra) for b, m in poses.CHEST_BODIES.items()}
            for g, moves in poses.lift(fit, poses.cover_bits(cover_png, fit.d["body/tri_uv"]), (name,), log=log, bodies=on,
                                       garments=chest, sweeps=0 if finer else 2).items():
                lifted.setdefault(g, {}).update(moves)
    for g in garments:
        moves = lifted.get(g.get("rim3d_garment") or g.name, {})
        back = np.linalg.inv(np.array(g.matrix_world)[:3, :3])
        for name, move in moves.items():
            key = g.data.shape_keys.key_blocks.get(name) if g.data.shape_keys else None
            if not np.abs(move).max(initial=0.0) > 1e-5:
                continue
            if key is None:
                key = g.shape_key_add(name=name, from_mix=False)
            co = np.empty(len(g.data.vertices) * 3, dtype=np.float32)
            key.data.foreach_get("co", co)
            key.data.foreach_set("co", (co.reshape(-1, 3) + move @ back.T).astype(np.float32).reshape(-1))
    if finer:
        return
    from mh_cover_gaps import give_back
    give_back(fit, cover_png, log=log)      # and where the cloth hangs open, the skin under it is drawn
