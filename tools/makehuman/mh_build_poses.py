# Clothes on the big builds in every pose (docs/design/body-builds.md). mh_build_keys.lift_off_skin clears the cloth standing as
# modelled; a big shoulder raised overhead or a heavy thigh pulled up still came through at the armholes, hems and seats,
# where the skin has to stay drawn. One rule for every garment: each spot of drawn skin under a garment is followed through
# every test pose on every extreme body, and where the cloth over it sinks in, the garment's own build keys are lifted by
# what is missing, taken back to the rest pose. Only keys that the new builds brought are touched, so clothes on the older
# bodies stay exactly as they were.
import json
import math
import os

import numpy as np

import mh_work

HERE = os.path.dirname(os.path.abspath(__file__))
# The sliders at their ends: what the game's sliders set the morphs to (ColonySim/BodyBuild.h).
BODIES = {
    "average": {},
    "petite": {"Petite": 1.0, "Thin": 0.6},
    "heavy": {"Heavy": 1.0},
    "obese": {"Obese": 1.0},
    "obese belly": {"Obese": 1.0, "FatBelly": 1.0, "FatHips": -0.6, "FatUpper": -0.3},
    "obese hips": {"Obese": 1.0, "FatHips": 1.0, "FatBelly": -0.6, "FatUpper": -0.3},
    "obese upper": {"Obese": 1.0, "FatUpper": 1.0, "FatHips": -0.6},
    "muscular": {"Muscular": 1.0},
    "massive": {"Massive": 1.0, "BigBoned": 0.5},
    "massive arms": {"Massive": 1.0, "MuscleArms": 1.0, "MuscleTorso": 1.0, "MuscleLegs": -0.5},
    "massive and obese": {"Massive": 0.85, "Obese": 0.75},
}
OVER = 0.006                 # metres a coat or a shirt keeps off the trousers under it
LEAST, MOST = 0.004, 0.008   # metres the cloth keeps off the skin: as much as at rest, between these
COAT_LIFT = 0.07             # ... of a coat, which has the trousers' lift to clear as well
LIFT = 0.035                 # metres: no point is lifted further than this
SWEEPS = 4                   # following the spots under the cloth, cheap
EXACT = 2                    # then looking for skin that still comes through, as build_check.py does
WIDE = 12                    # ... easing those lifts far into the cloth around: narrow ones leave a shoulder crumpled
SETTLE = 1                   # rounds of evening out at the end


class Fit:
    """A body, its garments, their keys and the poses (mh_build_keys.fit_arrays), moved the way the game moves them."""

    def __init__(self, arrays, builds):
        self.d = arrays
        self.meta = json.loads(self.d["meta"].tobytes().decode())
        self.builds = builds

    def matrices(self, morphs, pose):
        """The pose's bone matrices with the build's joints moved out."""
        m = self.d["pose/" + pose].copy()
        arm = sum(self.builds[n][0] * w for n, w in morphs.items() if n in self.builds)
        leg = sum(self.builds[n][1] * w for n, w in morphs.items() if n in self.builds)
        bones, parents = self.meta["bones"], self.meta["parents"]
        for first, move in (("upperarm_", arm), ("thigh_", leg)):
            for side in "lr":
                top = first + side
                i = bones.index(top)
                sign = 1.0 if self.d["heads"][i][0] > 0 else -1.0
                carry = m[bones.index(parents[top])][:3, :3] @ np.array([sign * move, 0.0, 0.0])
                for j, b in enumerate(bones):
                    q = b
                    while q and q != top:
                        q = parents[q]
                    if q:
                        m[j][:3, 3] += carry
        return m

    def blended(self, tag, matrices):
        """Each point's own blend of its bones' matrices (3 x 4)."""
        ids, w = self.d[tag + "/bones"], self.d[tag + "/weights"]
        return sum(matrices[ids[:, i]][:, :3, :] * w[:, i, None, None] for i in range(ids.shape[1]))

    def shaped(self, tag, morphs, pose):
        """The points with these morphs on, before the bones."""
        p = self.d[tag + "/base"].astype(np.float64)
        weights = dict(morphs)
        if tag != "body":
            more = 0.8 * min(1.0, max(morphs.get("Obese", 0), morphs.get("Massive", 0)))   # clothBend in BodyBuild.h
            weights.update({k: v * (1.0 + more) for k, v in self.meta["poses"][pose].items()})
        for name, w in weights.items():
            k = self.d.get(tag + "/key/" + name)
            if k is not None and w:
                p = p + k * w
        return p

    def posed(self, tag, morphs, pose):
        """The mesh's points with these morph weights in this pose, as the game draws them (the joints moved too)."""
        a = self.blended(tag, self.matrices(morphs, pose))
        return np.einsum("nij,nj->ni", a[:, :, :3], self.shaped(tag, morphs, pose)) + a[:, :, 3]


def tri_normals(p, t):
    n = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    a = np.linalg.norm(n, axis=1)
    return n / np.maximum(a, 1e-12)[:, None], a * 0.5


def crotch_hidden(garment, bits):
    """Trousers also cut away the skin between the legs (MakeHumanCrotchCoverBit)."""
    return (bits >> 31) & 1 if any(w in garment for w in ("Pants", "Jeans", "Trousers", "Leggings", "Shorts", "Skirt")) else bits * 0


def cover_bits(cover_png, uv):
    """The cover texture's bits at each body triangle's middle (what the game's skin material reads)."""
    import bpy
    im = bpy.data.images.load(cover_png)
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    w, h = im.size
    px = np.empty(w * h * 4, dtype=np.float32)
    im.pixels.foreach_get(px)
    bpy.data.images.remove(im)
    px = np.round(px.reshape(h, w, 4) * 255).astype(np.uint32)
    c = uv.mean(axis=1)
    p = px[np.clip((c[:, 1] * h).astype(int), 0, h - 1), np.clip((c[:, 0] * w).astype(int), 0, w - 1)]
    return p[:, 0] | (p[:, 1] << 8) | (p[:, 2] << 16) | (p[:, 3] << 24)


def seen(spot, normal, trees):
    """Can anyone see this spot from outside? Some way out of it meets neither cloth nor body for half a metre: flesh and cloth
    pressed together deep in an armpit or a groin are nobody's business."""
    from mathutils import Vector
    spot, normal = Vector(spot), Vector(normal)
    side = normal.orthogonal().normalized()
    other = normal.cross(side)
    start = spot + normal * 0.0015
    for out, turns in ((1.0, 1), (0.8, 6), (0.45, 8)):
        for k in range(turns):
            a = 2 * 3.14159265 * k / turns
            flat = (1 - out * out) ** 0.5
            way = normal * out + (side * math.cos(a) + other * math.sin(a)) * flat
            if all(t.ray_cast(start, Vector(way), 0.5)[0] is None for t in trees):
                return True
    return False


def point_normals(p, tris):
    n = np.zeros_like(p)
    face = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    for i in range(3):
        np.add.at(n, tris[:, i], face)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def under(fit, garment, skin, dirs, wanted):
    """The spots of skin (by index) the garment lies over at rest: which, cloth triangle, place on it, distance."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    cloth = fit.d["g/" + garment + "/base"].astype(np.float64)
    tris = fit.d["g/" + garment + "/tris"].astype(np.int64)
    tree = BVHTree.FromPolygons(cloth.tolist(), tris.tolist(), all_triangles=True)
    lo, hi = cloth.min(0) - 0.05, cloth.max(0) + 0.05
    rows = []
    for i in np.where(wanted & ((skin > lo) & (skin < hi)).all(axis=1))[0]:
        hit = tree.ray_cast(Vector(skin[i] - dirs[i] * 0.004), Vector(dirs[i]), 0.06)
        if hit[0] is not None and float(np.dot(np.array(hit[1]), dirs[i])) > 0.5:
            rows.append((i, hit[2], *hit[0][:], hit[3] - 0.004))
    if not rows:
        return None
    r = np.array(rows)
    at, face, spot = r[:, 0].astype(int), r[:, 1].astype(int), r[:, 2:5]
    return at, tris[face], barycentric(cloth[tris[face]], spot), np.clip(r[:, 5], LEAST, MOST)


def barycentric(c, spot):
    v0, v1, v2 = c[:, 1] - c[:, 0], c[:, 2] - c[:, 0], spot - c[:, 0]
    d00, d01, d11, d20, d21 = ((a * b).sum(1) for a, b in ((v0, v0), (v0, v1), (v1, v1), (v2, v0), (v2, v1)))
    den = np.maximum(d00 * d11 - d01 * d01, 1e-18)
    b1, b2 = (d11 * d20 - d01 * d21) / den, (d00 * d21 - d01 * d20) / den
    return np.clip(np.stack([1 - b1 - b2, b1, b2], axis=1), 0, 1)


class Near:
    """Each cloth point's neighbours in space, not along the weave: a buckle, a pocket or a button is its own little piece and
    has to move with the cloth it sits on."""

    def __init__(self, points, reach=0.03, count=20):
        from mathutils.kdtree import KDTree
        tree = KDTree(len(points))
        for i, p in enumerate(points):
            tree.insert(p, i)
        tree.balance()
        self.who = np.zeros((len(points), count), dtype=np.int64)
        self.share = np.zeros((len(points), count))
        for i, p in enumerate(points):
            for j, (_, k, far) in enumerate(tree.find_n(p, count)):
                self.who[i, j], self.share[i, j] = k, math.exp(-0.5 * (far / (0.5 * reach)) ** 2)
        self.share /= self.share.sum(1, keepdims=True)

    def eased(self, moves, rounds=1):
        for _ in range(rounds):
            moves = (moves[self.who] * self.share[:, :, None]).sum(1)
        return moves

    def spread(self, push, rounds=3):
        """The push of each cloth point eased into its neighbours: they come along, and none is pushed less than asked."""
        out = push
        for _ in range(rounds):
            soft = self.eased(out)
            grow = np.linalg.norm(soft, axis=1) > np.linalg.norm(out, axis=1)
            out = np.where(grow[:, None], soft, out)
        return out


def pushed(count, tri, place, way, short):
    """The move of each cloth point that carries the triangles over the skin outward by what is missing there."""
    push, share = np.zeros((count, 3)), np.zeros(count)
    for i in range(3):
        np.add.at(push, tri[:, i], way * (short * place[:, i] * short)[:, None])
        np.add.at(share, tri[:, i], place[:, i] * short)
    return push / np.maximum(share, 1e-9)[:, None]


def legwear(fit, garment):
    """Trousers and the like: cloth that hangs on the legs and ends at the waist (FSimWornPiece::bLegwear)."""
    high = fit.d["g/" + garment + "/base"][:, 2]
    heads, bones = fit.d["heads"], fit.meta["bones"]
    return high.min() < heads[bones.index("thigh_l")][2] - 0.2 and high.max() < heads[bones.index("spine_03")][2]


def over_legwear(fit, garment, keys, worn):
    """What a coat's build keys start from: the most any trousers were lifted at each place (it may be worn over them)."""
    from mathutils.kdtree import KDTree
    points = fit.d["g/" + garment + "/base"].astype(np.float64)
    start = {k: np.zeros_like(points) for k in keys}
    for legs, lifted in worn.items():
        if max(np.abs(lifted[k]).max(initial=0.0) for k in keys) < 0.001:
            continue
        cloth = fit.d["g/" + legs + "/base"]
        tree = KDTree(len(cloth))
        for i, c in enumerate(cloth):
            tree.insert(c, i)
        tree.balance()
        for v, p in enumerate(points):
            near = tree.find_n(p, 4)
            close = min(1.0, max(0.0, (0.08 - near[0][2]) / 0.04))
            if close <= 0.0:
                continue
            for k in keys:
                move = max((lifted[k][i] for _, i, _ in near), key=lambda m: float(m @ m)) * close
                if move @ move > start[k][v] @ start[k][v]:
                    start[k][v] = move
    return start


def split(morphs, keys):
    """How a missing lift is shared among the body's build keys: the shares times their weights add up to one."""
    on = {k: w for k, w in morphs.items() if k in keys and w > 0}
    total = sum(w * w for w in on.values())
    return {k: w / total for k, w in on.items()}


def uses(fit, tag, names):
    """All that lift() and mh_cover_gaps.shown() read of one mesh in `fit`, for mh_work.key."""
    d = fit.d
    return [d[tag + "/base"], d[tag + "/tris"], d[tag + "/bones"], d[tag + "/weights"],
            [[n, d[tag + "/key/" + n]] for n in names if tag + "/key/" + n in d]]


def uses_all(fit):
    """... and of the body, its bones and its poses, and the names of the shapes that count."""
    names = list(dict.fromkeys([n for m in BODIES.values() for n in m] + [n for on in fit.meta["poses"].values() for n in on]))
    poses = [[p, fit.d["pose/" + p], on] for p, on in fit.meta["poses"].items()]
    return names, [uses(fit, "body", names), fit.d["heads"], fit.meta["bones"], fit.meta["parents"], poses, fit.builds]


SUM_FILES = ("mh_build_poses.py",)      # the Python a lift is worked out by


def lift(fit, bits, keys, log=print, only=None, sweeps=SWEEPS):
    """Lifts the garments' build keys in `fit` (in place) until the cloth clears the drawn skin in every pose. `only`: these of the
    BODIES; `sweeps` 0: only what still comes through (the finer level, whose garments were lifted already)."""
    faces = fit.d["body/tris"].astype(np.int64)
    corner = np.concatenate([faces, np.stack([faces[:, 0], faces[:, 1], faces[:, 1]], axis=1)])   # middles, and edges
    base = fit.d["body/base"].astype(np.float64)

    def spots(p):
        d = point_normals(p, faces)[corner].mean(axis=1)
        return p[corner].mean(axis=1), d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-12)
    skin, dirs = spots(base)

    def in_sight(p, q, n):
        """Which spots can be seen past the body itself (deep in an armpit or a groin no cloth can fit, nor need it)."""
        from mathutils.bvhtree import BVHTree
        tree = BVHTree.FromPolygons(p.tolist(), faces.tolist(), all_triangles=True)
        out = np.zeros(len(q), dtype=bool)
        for i in np.where(wanted)[0]:
            out[i] = seen(q[i], n[i], (tree,))
        return out

    def through(p, tris, q, n, look):
        """Skin spots that stand out of the cloth and are seen: which, the cloth's triangle under each, place on it, how far."""
        from mathutils import Vector
        from mathutils.bvhtree import BVHTree
        tree = BVHTree.FromPolygons(p.tolist(), tris.tolist(), all_triangles=True)
        rows = []
        for i in np.where(look)[0]:
            spot, way = Vector(q[i]), Vector(n[i])
            hit = tree.ray_cast(spot - way * 0.0005, -way, 0.03)
            if hit[0] is None or hit[1].dot(way) < 0.4 or tree.ray_cast(spot + way * 0.0003, way, 0.02)[0] is not None:
                continue
            if seen(q[i], n[i], (tree,)):
                rows.append((i, hit[2], *hit[0][:], hit[3]))
        if not rows:
            return None
        r = np.array(rows)
        face = tris[r[:, 1].astype(int)]
        return r[:, 0].astype(int), face, barycentric(p[face], r[:, 2:5]), r[:, 5] + LEAST
    bodies = {b: m for b, m in BODIES.items() if split(m, keys) and (only is None or b in only)}
    # What was worked out before from exactly the same body, garment and trousers under it (mh_work.py).
    names, shared = uses_all(fit)
    names = list(dict.fromkeys(names + list(keys)))
    rest = [list(keys), list(only) if only is not None else None, sweeps]
    no_body, shared = [shared[1:], rest], [shared, rest]
    own = {g: [uses(fit, "g/" + g, names),
               (((bits >> fit.meta["cover"][g]) & 1) | crotch_hidden(g, bits) if g in fit.meta["cover"] else crotch_hidden(g, bits)).astype(bool)]
           for g in fit.meta["garments"] if g in fit.meta["cover"] or g in fit.meta.get("bare", ())}
    legs_first = [own[g] for g in own if legwear(fit, g)]
    legs_key = mh_work.key(SUM_FILES, shared, legs_first)
    shared_key = mh_work.key(SUM_FILES, shared)
    sums = {g: mh_work.key(SUM_FILES, shared_key if legwear(fit, g) else legs_key, legwear(fit, g), v) for g, v in own.items()}
    kind = "lifts" if sweeps else "lifts_fine"
    kept = {}
    for g in own:
        with mh_work.Box(kind, g) as box:
            kept[g] = box.find(sums[g])
    del own, legs_first
    # Only spots some garment lies over with the skin still drawn.
    lying = {}
    for g in fit.meta["garments"]:
        if kept.get(g) is not None:
            if "worst" in kept[g]:
                lying[g] = ()
            continue
        if g in fit.meta["cover"]:       # (hair and the like: nothing is meant to be hidden under it)
            hidden = ((bits >> fit.meta["cover"][g]) & 1) | crotch_hidden(g, bits)
            lying[g] = under(fit, g, skin, dirs, np.tile(hidden == 0, 2))
        elif g in fit.meta.get("bare", ()):     # cloth that hides no skin ("cover": false) has all of it to clear
            lying[g] = under(fit, g, skin, dirs, np.tile(crotch_hidden(g, bits) == 0, 2))
    for g in [g for g, v in lying.items() if v is None]:
        with mh_work.Box(kind, g) as box:       # (lies over no drawn skin: nothing to lift)
            box.put(sums[g], {"none": np.zeros(1)})
    lying = {g: v for g, v in lying.items() if v is not None}
    wanted = np.zeros(len(skin), dtype=bool)
    for v in lying.values():
        if v:
            wanted[v[0]] = True
    moved = {}
    for b, m in bodies.items() if wanted.any() else ():
        for pose in fit.meta["poses"]:
            p = fit.posed("body", m, pose)
            q, n = spots(p)
            moved[b, pose] = q, n, in_sight(p, q, n)
    joints = {(b, pose): fit.matrices(m, pose) for b, m in bodies.items() for pose in fit.meta["poses"]}
    hips = float(np.mean([fit.d["heads"][fit.meta["bones"].index("thigh_" + s)][2] for s in "lr"]))
    done, trousers, poses_of = {}, {}, {}

    def trouser_pose(legs, b, pose):
        """Legwear as it ends up (it is done first) in this pose: its points and their directions outward."""
        if (legs, b, pose) not in poses_of:
            p = fit.posed("g/" + legs, bodies[b], pose)
            poses_of[legs, b, pose] = p, point_normals(p, fit.d["g/" + legs + "/tris"].astype(np.int64))
        return poses_of[legs, b, pose]

    def as_before(g, was):
        """A kept answer, put where working it out would have."""
        tag, lifted = "g/" + g, {k: was[k] for k in keys}
        for k in keys:
            start = fit.d.get(tag + "/key/" + k)
            fit.d[tag + "/key/" + k] = ((0 if start is None else start) + lifted[k]).astype(np.float32)
        done[g] = lifted
        if legwear(fit, g):
            trousers[g] = lifted
        log("garment", g, "lifted for the poses of the big builds as the last time, at most %.1f mm, still short %.1f mm" % (
            max(float(np.linalg.norm(v, axis=1).max()) for v in lifted.values()) * 1000, float(was["worst"][0]) * 1000))

    for g in sorted(lying, key=lambda x: not legwear(fit, x)):      # legwear first: coats are worn over it
        tag = "g/" + g
        if not lying[g]:
            as_before(g, kept[g])
            continue
        at, tri, bary, want = lying[g]
        # The body changed somewhere. Did it under this garment? All the rest of this reads of it is how these spots move.
        under_it = [[uses(fit, "g/" + legs, names), [moves[k] for k in keys]] for legs, moves in trousers.items()] if not legwear(fit, g) else []
        seen_key = mh_work.key(SUM_FILES, no_body, uses(fit, tag, names), under_it, at.shape, tri, bary, want, [[b, pose, *(v[at] for v in moved[b, pose])] for b, pose in moved])
        with mh_work.Box(kind + "_near", g) as box:
            was = box.find(seen_key)
        if was is not None:
            with mh_work.Box(kind, g) as box:
                box.put(sums[g], was, made=False)
            as_before(g, was)
            continue
        cloth_tris = fit.d[tag + "/tris"].astype(np.int64)
        frames = {}
        for key in joints:
            a = fit.blended(tag, joints[key])
            turn = a[:, :, :3]
            back = turn.transpose(0, 2, 1).copy()
            good = np.linalg.det(turn) > 0.25
            back[good] = np.linalg.inv(turn[good])
            frames[key] = a, back
        lifted = {k: np.zeros_like(fit.d[tag + "/base"], dtype=np.float64) for k in keys}
        below, most = [], LIFT          # the trousers under a coat or a shirt, followed the same way
        if sweeps and fit.d[tag + "/base"][:, 2].min() < hips + 0.10 and not legwear(fit, g):
            most = COAT_LIFT
            for legs in trousers:
                cloth, legs_tris = fit.d["g/" + legs + "/base"].astype(np.float64), fit.d["g/" + legs + "/tris"].astype(np.int64)
                found = under(fit, g, cloth, point_normals(cloth, legs_tris), np.ones(len(cloth), dtype=bool))
                if found is not None:
                    below.append((legs, legs_tris, *found[:3]))
        start = {k: fit.d.get(tag + "/key/" + k) for k in keys}
        if not legwear(fit, g):
            lifted = over_legwear(fit, g, keys, trousers)
            for k in keys:
                fit.d[tag + "/key/" + k] = ((0 if start[k] is None else start[k]) + lifted[k]).astype(np.float32)
        near = Near(fit.d[tag + "/base"].astype(np.float64))
        for sweep in range(sweeps + EXACT):
            if sweep in (sweeps - 1, sweeps) and sweeps:       # cloth lies in long curves: what one spot asked for is shared out
                for k in keys:
                    lifted[k] = near.eased(lifted[k], 10 if below else 6)
                    fit.d[tag + "/key/" + k] = ((0 if start[k] is None else start[k]) + lifted[k]).astype(np.float32)
            worst = 0.0
            for b, morphs in bodies.items():
                shares = split(morphs, keys)
                for pose in reversed(list(fit.meta["poses"])):      # standing last: it is seen the most
                    a, back = frames[b, pose]
                    p = np.einsum("nij,nj->ni", a[:, :, :3], fit.shaped(tag, morphs, pose)) + a[:, :, 3]
                    q, n, look = (v[at] for v in moved[b, pose])
                    if sweep < sweeps:
                        away = np.einsum("ij,ijk->ik", bary, p[tri]) - q
                        high = (away * n).sum(1)
                        aside = np.linalg.norm(away - n * high[:, None], axis=1)
                        short = np.where(look & (aside < 0.03) & (high > -0.03), np.clip(want - high, 0.0, 0.03), 0.0)
                        if short.max(initial=0.0) < 5e-4 and not below:
                            continue
                        push = pushed(len(p), tri, bary, n, short)
                    else:
                        found = through(p, cloth_tris, q, n, look)
                        if found is None:
                            continue
                        which, face, place, short = found
                        push = pushed(len(p), face, place, n[which], short)
                    worst = max(worst, float(short.max(initial=0.0)))
                    if below and sweep < sweeps:
                        for legs, legs_tris, spot, over, place in below:
                            under_p = trouser_pose(legs, b, pose)
                            way = under_p[1][spot]
                            away = np.einsum("ij,ijk->ik", place, p[over]) - under_p[0][spot]
                            high = (away * way).sum(1)
                            aside = np.linalg.norm(away - way * high[:, None], axis=1)
                            lack = np.where((aside < 0.05) & (high > -0.05), np.clip(OVER - high, 0.0, 0.04), 0.0)
                            if lack.max(initial=0.0) > 5e-4:
                                more = pushed(len(p), over, place, way, lack)
                                bigger = np.linalg.norm(more, axis=1) > np.linalg.norm(push, axis=1)
                                push[bigger] = more[bigger]
                    if not push.any():
                        continue
                    push = near.spread(np.einsum("nij,nj->ni", back, push), 3 if sweep < sweeps else WIDE)
                    for k, w in shares.items():
                        new = lifted[k] + push * w
                        size = np.linalg.norm(new, axis=1)
                        lifted[k] = new * np.minimum(1.0, most / np.maximum(size, 1e-12))[:, None]
                        fit.d[tag + "/key/" + k] = ((0 if start[k] is None else start[k]) + lifted[k]).astype(np.float32)
        for k in keys:          # the last spots leave small dents and peaks
            lifted[k] = near.eased(lifted[k], SETTLE)
            fit.d[tag + "/key/" + k] = ((0 if start[k] is None else start[k]) + lifted[k]).astype(np.float32)
        done[g] = lifted
        if legwear(fit, g):
            trousers[g] = lifted
        with mh_work.Box(kind, g) as box:
            box.put(sums[g], {**lifted, "worst": np.array([worst])})
        with mh_work.Box(kind + "_near", g) as box:
            box.put(seen_key, {**lifted, "worst": np.array([worst])}, made=False)
        size = max(float(np.linalg.norm(v, axis=1).max()) for v in lifted.values())
        log("garment", g, "lifted for the poses of the big builds, at most %.1f mm, still short %.1f mm" % (size * 1000, worst * 1000))
    return done
