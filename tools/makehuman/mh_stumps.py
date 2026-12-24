# Rounded stumps for the body's cuts (sneed 2026-12-09: "realistic dismember stumps"; docs/design/body-health.md "Gore").
#
# When a limb or the head comes off, the game folds the lost bone flat across the joint and everything under it into the
# middle of the cut (MakeHumanAnimInstance.cpp FMakeHumanSeverNode, GoreCut.h FlattenCut). The body's own skin then rounds
# off over the joint into a small flat face there: the stump's shape is already right, but its end was a flat disc of
# procedural meat (GoreStump.cpp) that never fitted a round joint. fit_stumps makes, once per body, a stump end for each
# place the game cuts, as garments (G_Stump_<Cut>_<L|R>, rim3d_garment Stump_<Cut>_<L|R>; the neck's Stump_Neck) that
# mh_export.py writes like the artificial limbs, morphs and all (a variant build fits them too, for their morphs):
#   - the wound (material slot StumpWound): a low, lumpy dome of cut muscle over the flat face, fat and dermis at its edge,
#     and the joint's own end standing out of it (glossy cartilage ringed by bone: the shoulder blade's socket, the end
#     of the humerus at the elbow, the hip's socket, the femur's condyles at the knee); at the neck the vertebra cut
#     through, the cord behind it and the windpipe in front. Drawn by M_GoreStump (BloodArt, GoreCutShader.h): UV1 the
#     tissue (x the part, y how far out across the face), UV2 the cut's plane in centimetres;
#   - a collar of skin (slot StumpSkin) from the wound's edge a little way back over the rounded skin, a hair off it, with
#     the body's own UVs: the game draws it in the body's own skin material, so it is the skin round it, rolled into the cut.
# It is built on the folded body (the cut bone flattened as the game does it, in the rest pose) and takes that skin's
# weights, the cut bone's and those under it given to its parent (the game holds the cut bone still on its parent), so
# it moves with the body in every pose. Plain numpy and Blender's BVH tree; no add-ons.
import math

import bpy

# (stump name, the cut bone, kind of joint end). The game's cuts (SeveredPieceActor.cpp SeveredBones): the whole arm at
# the shoulder, the forearm at the elbow, the whole leg at the hip, the lower leg at the knee, the head at the neck's root.
CUTS = (
    ("Shoulder", "upperarm", "socket_oval"),
    ("Elbow", "lowerarm", "condyle"),
    ("Hip", "thigh", "socket_round"),
    ("Knee", "calf", "condyle"),
    ("Neck", "neck_01", "neck"),
)

NT = 48   # columns round the cut
NW = 9    # rings of the wound face, middle to edge
NS = 6    # rows of the skin collar, wound edge back over the skin
NF = 24   # columns round a joint end, the cord, the windpipe

EDGE_OUT = 0.002    # the wound's edge this far out past the flat face (m), onto the skin's roll
LIFT = 0.002        # the collar's height off the skin
OWN = 0.35          # skin at least this much on the lost limb lifts the wound over it; the rest is the body's and stays in view
SLOPE = 0.3         # how fast the lift over a point of skin falls off sideways
LEAN = 1.0          # the steepest the whole wound leans to follow the skin round it (1 = 45 degrees)
COVER = 0.0015      # the wound this far over any skin under it

# The parts M_GoreCut / M_GoreStump know (UV1.x): 0 the cut face, 1 bone, 2 marrow, 3 cartilage or cord, 5 a hole.
PART_FACE, PART_BONE, PART_MARROW, PART_CARTILAGE, PART_HOLE = 0.0, 1.0, 2.0, 3.0, 5.0


def _side_name(bone, side):
    return f"{bone}_{side}" if side else bone


def _np_points(obj):
    import numpy as np
    co = np.empty(len(obj.data.vertices) * 3, dtype=np.float64)
    obj.data.vertices.foreach_get("co", co)
    m = np.array(obj.matrix_world)
    return co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]


def _np_weights(body):
    """Per vertex, per vertex group: the weights, normalised."""
    import numpy as np
    names = [g.name for g in body.vertex_groups]
    w = np.zeros((len(body.data.vertices), len(names)), dtype=np.float64)
    for v in body.data.vertices:
        for e in v.groups:
            if e.group < len(names):
                w[v.index, e.group] = e.weight
    w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
    return names, w


def _descendants(rig, name):
    bone = rig.data.bones.get(name)
    if bone is None:
        return []
    return [name] + [b.name for b in bone.children_recursive]


def _smooth_ring(values, width=1, passes=2):
    """Circular smoothing of one value per column."""
    import numpy as np
    v = np.asarray(values, dtype=np.float64)
    for _ in range(passes):
        acc = np.zeros_like(v)
        for k in range(-width, width + 1):
            acc += np.roll(v, k, axis=0)
        v = acc / (2 * width + 1)
    return v


def _bins(theta, count):
    import numpy as np
    return (np.floor((np.asarray(theta) % (2.0 * math.pi)) / (2.0 * math.pi) * count + 0.5).astype(np.int64)) % count


def _near_bin(bins, j, width):
    import numpy as np
    return np.abs(((bins - j + NT // 2) % NT) - NT // 2) <= width


class _Cut:
    """One cut's frame (x the body's front, square to the axis; z the axis, the way the lost part went) and the body
    folded as the game folds it there (metres, the rest pose)."""

    def __init__(self, rig, pts, names, weights, bone):
        import numpy as np
        b = rig.data.bones[bone]
        m = np.array(rig.matrix_world)
        head = m[:3, :3] @ np.array(b.head_local) + m[:3, 3]
        tail = m[:3, :3] @ np.array(b.tail_local) + m[:3, 3]
        n = tail - head
        n /= max(np.linalg.norm(n), 1e-9)
        front = np.array([0.0, -1.0, 0.0])  # the character faces -Y
        x = front - n * float(front @ n)
        if np.linalg.norm(x) < 0.2:
            x = np.array([0.0, 0.0, 1.0]) - n * float(n[2])
        x /= np.linalg.norm(x)
        self.head, self.n, self.x, self.y = head, n, x, np.cross(n, x)
        self.bone = bone
        self.parent = b.parent.name if b.parent else bone
        self.gone = set(_descendants(rig, bone))
        idx_gone = [i for i, g in enumerate(names) if g in self.gone]
        w_cut = weights[:, idx_gone].sum(1) if idx_gone else np.zeros(len(pts))
        w_b = weights[:, names.index(bone)] if bone in names else np.zeros(len(pts))
        # The cut bone squashed flat across the joint, the bones under it folded to the joint's middle.
        proj = pts - ((pts - head) @ n)[:, None] * n
        self.folded = pts * (1.0 - w_cut)[:, None] + w_b[:, None] * proj + (w_cut - w_b)[:, None] * head
        self.w_cut = w_cut

    def local(self, p):
        import numpy as np
        rel = np.asarray(p) - self.head
        return np.stack([rel @ self.x, rel @ self.y, rel @ self.n], axis=-1)

    def world(self, loc):
        import numpy as np
        loc = np.asarray(loc)
        return self.head + loc[..., 0:1] * self.x + loc[..., 1:2] * self.y + loc[..., 2:3] * self.n


def _joint_end(kind, ra, rb):
    """The joint's end on the wound face, as (centre x, centre y, radius x, radius y, part inside, part of the ring, ring
    width as a share): in the cut's frame (x front, y across); `ra`, `rb` the wound's half sizes front-back and across."""
    if kind == "socket_oval":   # the shoulder blade's socket: pear-shaped, taller than wide
        return [(0.0, 0.0, 0.42 * ra, 0.34 * rb, PART_CARTILAGE, PART_BONE, 0.18)]
    if kind == "socket_round":  # the hip's socket
        return [(0.0, 0.0, 0.40 * ra, 0.40 * rb, PART_CARTILAGE, PART_BONE, 0.2)]
    if kind == "condyle":       # the end of the bone above: wide across the joint
        return [(0.0, 0.0, 0.34 * ra, 0.55 * rb, PART_CARTILAGE, PART_BONE, 0.12)]
    # The neck: the vertebra cut through (marrow ringed by bone) a little behind the middle, the cord behind it, the
    # windpipe at the front (a ring of cartilage round a dark hole).
    return [(-0.12 * ra, 0.0, 0.24 * ra, 0.26 * rb, PART_MARROW, PART_BONE, 0.24),
            (-0.47 * ra, 0.0, 0.10 * ra, 0.11 * rb, PART_CARTILAGE, PART_BONE, 0.0),
            (0.50 * ra, 0.0, 0.15 * ra, 0.17 * rb, PART_HOLE, PART_CARTILAGE, 0.38)]


def _stump(cut, kind, folded_tree, seed):
    """The stump end in the cut's frame: vertices, faces, per-face material slot (0 wound, 1 skin), per-vertex tissue
    (part, F) and the cut-plane mapping (cm). Fixed topology whatever the body."""
    import numpy as np
    from mathutils import Vector
    rng = np.random.default_rng(seed)
    theta = np.arange(NT) * 2.0 * math.pi / NT
    cos_t, sin_t = np.cos(theta), np.sin(theta)
    f = cut.local(cut.folded)
    f_rho = np.hypot(f[:, 0], f[:, 1])
    f_bin = _bins(np.arctan2(f[:, 1], f[:, 0]), NT)

    # The flat face the folding leaves: its outline round the joint.
    flat = (cut.w_cut > 0.9) & (np.abs(f[:, 2]) < 0.003) & (f_rho < 0.25)
    edge = np.full(NT, np.nan)
    for j in range(NT):
        pick = flat & _near_bin(f_bin, j, 1)
        if pick.any():
            edge[j] = float(f_rho[pick].max())
    good = ~np.isnan(edge)
    if good.sum() < 3:
        edge[:] = 0.04
    else:
        idx = np.arange(NT)
        edge = np.interp(idx, np.concatenate([idx[good] - NT, idx[good], idx[good] + NT]), np.tile(edge[good], 3))
    edge = _smooth_ring(edge, 1, 2)
    re = float(edge.mean())
    edge = np.maximum(edge, 0.5 * re) + EDGE_OUT
    ra = 0.5 * (edge[0] + edge[NT // 2])
    rb = 0.5 * (edge[NT // 4] + edge[3 * NT // 4])

    # The wound: a low dome (an eighth of its width high), lumpy, over any skin standing past the plane inside it.
    t = np.arange(NW + 1) / NW
    lump_a = rng.uniform(0.0, 2.0 * math.pi, 4)
    lump_k = (2.0, 3.0, 5.0, 7.0)
    dome = np.zeros((NW + 1, NT, 3))
    for k in range(NW + 1):
        bump = sum(np.sin(lump_k[i] * theta + lump_a[i] + 2.5 * t[k] * (i + 1)) for i in range(4)) * 0.25
        z = 0.13 * re * (1.0 - t[k] ** 2) ** 0.6 + 0.035 * re * bump * math.sin(math.pi * t[k]) + 0.0006
        dome[k] = np.stack([cos_t * edge * t[k], sin_t * edge * t[k], z], axis=1)
    # Skin standing past the plane inside the wound pushes it up smoothly: the face leans to it, each point still past that
    # lifts the face round it in a gentle cone (no posts or notches), then the heights are smoothed.
    # (skin the folding moved, and anything else inside the face; skin of the body above that bulges past the plane at
    # the face's edge, like the hamstrings over the back of the knee, is real skin and stays in view, the wound's edge
    # tucked under it)
    # (skin that mostly stays with the body is the body's: on a big build the belly, breast or other thigh lies against the
    # joint and stands far past the plane, and lifting the face over it made the stump a log up to 14 cm long)
    past = (f[:, 2] > 0.0) & (f_rho < 1.05 * edge[f_bin] + 0.003) & ((cut.w_cut > OWN) | (f_rho < 0.5 * edge[f_bin]))
    if past.any():
        px, py, pz = f[past, 0], f[past, 1], f[past, 2] + COVER
        flat_d = dome[:, :, :2].reshape(-1, 2)

        def lifted(height, slope):
            need = np.full(len(flat_d), -1.0)
            for start in range(0, len(px), 512):
                dx = flat_d[:, 0:1] - px[None, start:start + 512]
                dy = flat_d[:, 1:2] - py[None, start:start + 512]
                need = np.maximum(need, (height[None, start:start + 512] - slope * np.hypot(dx, dy)).max(1))
            return need

        # The whole face leans first, as a flat cut does, towards the side where the skin stands higher; only what still
        # stands past the leaning face is a cone on it.
        size = np.repeat(t, NT)  # (each ring's share of the face)
        ones = np.stack([flat_d[:, 0], flat_d[:, 1], np.ones(len(flat_d))], axis=1) * np.sqrt(size)[:, None]
        lean = np.linalg.lstsq(ones, np.maximum(lifted(pz, LEAN), 0.0) * np.sqrt(size), rcond=None)[0]
        steep = math.hypot(lean[0], lean[1])
        if steep > LEAN:
            lean[:2] *= LEAN / steep
        lean[2] = max(lean[2], math.hypot(lean[0], lean[1]) * re)  # (never in under the joint)
        face = flat_d @ lean[:2] + lean[2]
        dome[:, :, 2] += face.reshape(NW + 1, NT)
        need = (np.maximum(lifted(pz - (px * lean[0] + py * lean[1] + lean[2]), SLOPE), -1.0) + face).reshape(NW + 1, NT)
        dome[:, :, 2] = np.maximum(dome[:, :, 2], need)
        for _ in range(2):
            zz = dome[:, :, 2].copy()
            sm = zz.copy()
            sm[1:-1] = 0.25 * zz[:-2] + 0.5 * zz[1:-1] + 0.25 * zz[2:]
            sm = np.stack([_smooth_ring(sm[k], 1, 1) for k in range(NW + 1)])
            dome[:, :, 2] = np.maximum(sm, need)
    dome[0, :, 2] = dome[0, :, 2].max()

    # The collar: from the wound's edge back over the rounded skin, walked along the folded skin (each step back along
    # the axis, then onto the skin's nearest spot, a hair off it), so it hugs the skin round the cut.
    depth = 0.5 * re
    collar = np.zeros((NS + 1, NT, 3))
    collar[0] = dome[NW]
    step = depth / NS
    for j in range(NT):
        p = cut.world(collar[0, j])
        for m in range(1, NS + 1):
            q = p - cut.n * step
            for _ in range(2):
                loc_hit, nor, _, _ = folded_tree.find_nearest(Vector(q), 0.1)
                if loc_hit is None:
                    break
                q = np.array(loc_hit) + np.array(nor) * LIFT
            # (never back towards the cut: a step that slid forward is held at the row's depth)
            ql = cut.local(q)
            ql[2] = min(ql[2], cut.local(p)[2] - 0.25 * step)
            collar[m, j] = ql
            p = cut.world(ql)
    for m in range(1, NS + 1):
        for c in range(3):
            collar[m, :, c] = _smooth_ring(collar[m, :, c], 1, 1)

    def dome_height(px, py):
        # The wound's own height there (between its four nearest points: the nearest one alone lay lower on a giant's wide cut,
        # and the face came up through the joint).
        v = (math.atan2(py, px) / (2.0 * math.pi) * NT) % NT
        j, b = int(v) % NT, v - int(v)
        out = max((1 - b) * edge[j] + b * edge[(j + 1) % NT], 1e-6)
        u = min(NW - 1e-6, math.hypot(px, py) / out * NW)
        k, a = int(u), u - int(u)
        z = dome[:, :, 2]
        return float((1 - a) * ((1 - b) * z[k, j] + b * z[k, (j + 1) % NT])
                     + a * ((1 - b) * z[k + 1, j] + b * z[k + 1, (j + 1) % NT]))

    verts, tissue, faces, slots = [], [], [], []

    def add(p, part, fv):
        verts.append(np.asarray(p, dtype=np.float64))
        tissue.append((part, fv))
        return len(verts) - 1

    def ring_faces(a_row, b_row, slot):
        n = len(a_row)
        for j in range(n):
            faces.append((a_row[j], a_row[(j + 1) % n], b_row[(j + 1) % n], b_row[j]))
            slots.append(slot)

    # The wound: middle, then rings out (F the share of the way out, eased so the fat and dermis are a thin rim).
    mid = add(np.array([0.0, 0.0, dome[0, 0, 2]]), PART_FACE, 0.0)
    rings = [[add(dome[k, j], PART_FACE, t[k] ** 1.8) for j in range(NT)] for k in range(1, NW + 1)]
    for j in range(NT):
        faces.append((mid, rings[0][j], rings[0][(j + 1) % NT]))
        slots.append(0)
    for k in range(NW - 1):
        ring_faces(rings[k], rings[k + 1], 0)
    # The skin collar (own vertices at the edge: another material).
    rows = [[add(collar[m, j], PART_FACE, 1.0) for j in range(NT)] for m in range(NS + 1)]
    for m in range(NS):
        ring_faces(rows[m], rows[m + 1], 1)

    # The joint's end and, at the neck, the cord and windpipe: islands a little proud of the face.
    for cx, cy, ax, ay, inner, outer, ring_w in _joint_end(kind, ra, rb):
        rise_mid = 0.0006 if inner == PART_HOLE else 0.003
        centre = add((cx, cy, dome_height(cx, cy) + rise_mid + 0.001), inner, 0.0)
        prev = None
        steps = 3
        for k in range(1, steps + 1):
            s = k / steps
            row = []
            for j in range(NF):
                a = 2.0 * math.pi * j / NF
                px, py = cx + ax * s * math.cos(a), cy + ay * s * math.sin(a)
                row.append(add((px, py, dome_height(px, py) + rise_mid * (1.0 - s * s) + 0.001), inner, 0.0))
            if prev is None:
                for j in range(NF):
                    faces.append((centre, row[j], row[(j + 1) % NF]))
                    slots.append(0)
            else:
                ring_faces(prev, row, 0)
            prev = row
        if ring_w > 0.0:
            r_in = [add(verts[i].copy(), outer, 0.0) for i in prev]
            r_out = []
            for j in range(NF):
                a = 2.0 * math.pi * j / NF
                px, py = cx + ax * (1.0 + ring_w) * math.cos(a), cy + ay * (1.0 + ring_w) * math.sin(a)
                r_out.append(add((px, py, dome_height(px, py) + 0.0003), outer, 0.0))
            ring_faces(r_in, r_out, 0)
    verts = np.array(verts)
    plane = verts[:, :2] * 100.0
    return verts, faces, slots, np.array(tissue), plane, edge


def _surface_lookup(cut, folded_tree, tris, uv_tris, weights, pts_world):
    """For each point: the folded skin's nearest face, and there the body's UV and its weights (by barycentric
    weights of the face's corners)."""
    import numpy as np
    from mathutils import Vector
    from mathutils.geometry import barycentric_transform
    folded = cut.folded
    uvs = np.zeros((len(pts_world), 2))
    out_w = np.zeros((len(pts_world), weights.shape[1]))
    for i, p in enumerate(pts_world):
        loc, _, idx, _ = folded_tree.find_nearest(Vector(p), 1.0)
        if loc is None:
            continue
        a, b, c = (Vector(folded[v]) for v in tris[idx])
        bary = barycentric_transform(loc, a, b, c, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
        bw = np.array(bary[:]) if bary is not None else np.full(3, np.nan)
        if not np.all(np.isfinite(bw)):
            # (a face the cut folded flat or to a point has no barycentric weights: the nearest corner's)
            bw = np.zeros(3)
            bw[int(np.argmin([(a - loc).length, (b - loc).length, (c - loc).length]))] = 1.0
        bw = np.clip(bw, 0.0, 1.0)
        bw /= max(bw.sum(), 1e-9)
        uvs[i] = bw @ uv_tris[idx]
        out_w[i] = bw @ weights[tris[idx]]
    return uvs, out_w


def skin_uvs(points, tree, tris, uv_tris, world):
    """For each point the body's own UV at the nearest skin of the whole, uncut limb: past the cut the folded skin has nothing left,
    and every point there took the UV of its last edge (long stripes down the collar)."""
    import numpy as np
    from mathutils import Vector
    out = np.zeros((len(world), 2))
    for i, p in enumerate(world):
        loc, _, idx, _ = tree.find_nearest(Vector(p), 1.0)
        if idx is None:
            continue
        a, b, c = points[tris[idx]]
        share = np.linalg.lstsq(np.stack([b - a, c - a], 1), np.array(loc) - a, rcond=None)[0]
        bw = np.clip([1.0 - share.sum(), share[0], share[1]], 0.0, 1.0)
        out[i] = bw @ uv_tris[idx] / max(bw.sum(), 1e-9)
    return out


def seam_uvs(points, tree, tris, uv_tris, world, faces, body_uv, wide=0.03):
    """The body's own UV for the corners of the faces that lie across one of its texture's seams: {face: a UV a corner}. Their
    corners looked up on their own land on far apart pieces of the texture, and the whole sheet between was drawn as a
    striped band; here every corner follows on from the one skin face under the middle."""
    import numpy as np
    from mathutils import Vector
    out = {}
    for f, corners in enumerate(faces):
        uv = body_uv[list(corners)]
        if np.ptp(uv, axis=0).max() < wide:
            continue
        at = world[list(corners)]
        _, _, idx, _ = tree.find_nearest(Vector(at.mean(0)), 1.0)
        if idx is None:
            continue
        a, b, c = points[tris[idx]]
        step = np.stack([b - a, c - a], 1)
        share = np.linalg.lstsq(step, (at - a).T, rcond=None)[0].T
        ua, ub, uc = uv_tris[idx]
        made = ua + share[:, :1] * (ub - ua) + share[:, 1:] * (uc - ua)
        if np.ptp(made, axis=0).max() >= wide or not np.isfinite(made).all():
            made = np.repeat(uv_tris[idx].mean(0)[None], len(corners), 0)  # (a sliver of a face: one colour)
        out[f] = made
    return out


def fit_stumps(rig, body, weights=True, log=print, check=True):
    """Makes the body's stump ends (CUTS, left and right) on this rig. `weights`: skin them and give them the body's UVs
    (the base build; a variant build only needs the points for its morphs). Returns the new objects, named
    G_Stump_<Cut>_<L|R> (the neck's G_Stump_Neck)."""
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree

    pts = _np_points(body)
    names, wts = _np_weights(body)
    mesh_b = body.data
    mesh_b.calc_loop_triangles()
    tris = np.array([lt.vertices[:] for lt in mesh_b.loop_triangles], dtype=np.int64)
    uv_layer = mesh_b.uv_layers.active
    uv_tris = np.zeros((len(tris), 3, 2))
    if uv_layer is not None and weights:
        for i, lt in enumerate(mesh_b.loop_triangles):
            uv_tris[i] = [uv_layer.data[li].uv[:] for li in lt.loops]
    whole_tree = BVHTree.FromPolygons([Vector(p) for p in pts], [tuple(int(v) for v in t) for t in tris], all_triangles=True) if weights else None
    deform = {b.name for b in rig.data.bones if b.use_deform}
    out = []
    for c_index, (cut_name, bone_base, kind) in enumerate(CUTS):
        for side in (("l", "r") if kind != "neck" else ("",)):
            bone = _side_name(bone_base, side)
            if rig.data.bones.get(bone) is None:
                log("stumps: no bone", bone)
                continue
            cut = _Cut(rig, pts, names, wts, bone)
            folded_tree = BVHTree.FromPolygons([Vector(p) for p in cut.folded], [list(t) for t in tris], all_triangles=True)
            seed = 9100 + c_index * 7 + (1 if side == "r" else 0)
            loc, faces, slots, tissue, plane, edge = _stump(cut, kind, folded_tree, seed)
            world = cut.world(loc)
            label = f"Stump_{cut_name}" + (f"_{side.upper()}" if side else "")
            mesh = bpy.data.meshes.new("G_" + label)
            mesh.from_pydata([tuple(p) for p in world], [], [tuple(fc) for fc in faces])
            mesh.update()
            # Faces out: the wound's middle looks along the axis, else every face is turned (one rule for the mesh).
            centre_normal = mesh.polygons[0].normal
            if centre_normal.dot(Vector(cut.n)) < 0.0:
                for poly in mesh.polygons:
                    poly.flip()
            for poly, slot in zip(mesh.polygons, slots):
                poly.material_index = slot
                poly.use_smooth = True
            for slot_name in ("StumpWound", "StumpSkin"):
                # (its own materials: write_materials renames each exported mesh's materials in place, so shared ones
                # gathered an MHnn_ prefix per stump until the neck's names lost "StumpSkin" past 63 characters)
                mesh.materials.append(bpy.data.materials.new(slot_name))
            if weights:
                _, skin_w = _surface_lookup(cut, folded_tree, tris, uv_tris, wts, world)
                body_uv = skin_uvs(pts, whole_tree, tris, uv_tris, world)
            else:
                body_uv, skin_w = np.zeros((len(world), 2)), None
            # UV0 the body's own (the collar is drawn in the skin's material); UV1 the tissue; UV2 the cut's plane (cm). (Named
            # so their order is the same sorted by name.)
            for layer_name, values in (("UVMap", body_uv), ("UVMap_1Tissue", tissue), ("UVMap_2Cut", plane)):
                layer = mesh.uv_layers.new(name=layer_name)
                for poly in mesh.polygons:
                    for li in poly.loop_indices:
                        layer.data[li].uv = tuple(values[mesh.loops[li].vertex_index])
                if weights and values is body_uv:
                    corner_faces = [tuple(poly.vertices) for poly in mesh.polygons]
                    for f, made in seam_uvs(pts, whole_tree, tris, uv_tris, world, corner_faces, body_uv).items():
                        for li, uv in zip(mesh.polygons[f].loop_indices, made):
                            layer.data[li].uv = tuple(uv)
            mesh.uv_layers.active_index = 0
            obj = bpy.data.objects.new("G_" + label, mesh)
            bpy.context.scene.collection.objects.link(obj)
            obj["rim3d_garment"] = label
            obj["rim3d_stump"] = cut_name
            obj.parent = rig
            obj.matrix_parent_inverse = rig.matrix_world.inverted()
            if weights:
                _weigh(obj, loc, edge, slots, faces, skin_w, names, cut, deform)
                mod = obj.modifiers.new("Armature", "ARMATURE")
                mod.object = rig
            if check:
                _check_cover(cut, loc, faces, edge, log)
            out.append(obj)
            log(f"stump {label}: {len(mesh.vertices)} vertices, wound {2 * float(edge.mean()) * 100:.1f} cm across")
    return out


def _weigh(obj, loc, edge, slots, faces, skin_w, names, cut, deform):
    """The folded skin's weights at each point, the cut bone's and those under it given to its parent; the wound's middle
    held on the parent alone, blending to the skin's at its edge."""
    import numpy as np
    on_wound = np.zeros(len(loc), dtype=bool)
    for fc, slot in zip(faces, slots):
        if slot == 0:
            on_wound[list(fc)] = True
    rho = np.hypot(loc[:, 0], loc[:, 1])
    j = _bins(np.arctan2(loc[:, 1], loc[:, 0]), NT)
    for v in range(len(loc)):
        acc = {}
        for g in np.nonzero(skin_w[v] > 1e-4)[0]:
            name = names[g]
            name = cut.parent if name in cut.gone else name
            if name in deform:
                acc[name] = acc.get(name, 0.0) + float(skin_w[v, g])
        if on_wound[v]:
            blend = min(1.0, rho[v] / max(edge[j[v]], 1e-6)) ** 3
            acc = {k: w * blend for k, w in acc.items()}
            acc[cut.parent] = acc.get(cut.parent, 0.0) + (1.0 - blend)
        top = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        s = sum(w for _, w in top)
        if s <= 0.0:
            top, s = [(cut.parent, 1.0)], 1.0
        for name, w in top:
            grp = obj.vertex_groups.get(name) or obj.vertex_groups.new(name=name)
            grp.add([v], w / s, "REPLACE")


def _check_cover(cut, loc, faces, edge, log):
    """How many points of the folded skin at the cut (on or past the plane, inside the wound's reach) end up outside the
    stump (they would show through it): a ray from inside the joint out through each, against the stump's own faces."""
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    tris = []
    for fc in faces:
        for i in range(1, len(fc) - 1):
            tris.append((fc[0], fc[i], fc[i + 1]))
    tree = BVHTree.FromPolygons([Vector(p) for p in loc], tris, all_triangles=True)
    f = cut.local(cut.folded)
    rho = np.hypot(f[:, 0], f[:, 1])
    test = f[(f[:, 2] > -0.001) & (rho < edge[_bins(np.arctan2(f[:, 1], f[:, 0]), NT)] - EDGE_OUT) & (cut.w_cut > 0.05)]
    origin = np.array([0.0, 0.0, -0.3 * float(edge.mean())])
    outside, worst = 0, 0.0
    for p in test:
        d = p - origin
        dist = float(np.linalg.norm(d))
        hit = tree.ray_cast(Vector(origin), Vector(d / max(dist, 1e-9)), 1.0)
        if hit[0] is None or hit[3] < dist - 0.0003:
            outside += 1
            worst = max(worst, dist - (hit[3] if hit[0] is not None else 0.0))
    log(f"stumps: {cut.bone}: {outside} of {len(test)} skin points at the cut outside the stump (worst {worst * 1000:.1f} mm)")
    return outside, worst
