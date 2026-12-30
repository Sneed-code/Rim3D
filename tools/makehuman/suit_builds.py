# Suits of armour on every build (docs/design/body-builds.md, sneed 2026-12-23: "clothes and armour must fit dynamically with no
# bespoke work"): gives each finished suit piece (assets/raw/suits, tools/imperial/rig.py) the body's build morphs by one rule,
# so the game sets them with the body's own, by name, as it does for any garment.
#
# The rule: a suit made for a bigger person is the same suit reshaped, so every layer of it takes one smooth move, the skin's
# own averaged over a hand's breadth round each spot. Plates, straps and the cloth between them move together: nothing comes
# apart, and edges, seams and rivets stay crisp because the move hardly changes across them. Small fittings (a buckle, a
# pouch, a lamp) keep their shape: they only turn, shift and grow. An arm's plates follow the arm and not the flank beside
# it, by the bones that carry them. What still sinks into the skin is brought out, with everything round it.
#
#   blender -b --python tools/makehuman/suit_builds.py -- <builds.npz of CreatorMale> <suits folder> [suit name ...]
# Rewrites each piece's .fbx and its LODs in place; a piece that has the morphs from the same body is left alone.
import hashlib
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SMOOTH = 0.055        # metres: the skin's move is averaged over this much round each spot
SMOOTH_HAND = 0.012   # the same on the hands, whose fingers are thin
FAR = 0.9             # what stands far off the skin (a shoulder plate) is averaged wider: this much of its distance
SPREAD = 0.035        # how far a push out of the skin spreads
FITTING = 0.16        # a welded part smaller than this (metres) keeps its shape
STRETCH = (0.94, 1.30)   # a fitting grows no less and no more than this
PARTS = (("upperarm_l", "lowerarm_l", "hand_l"), ("upperarm_r", "lowerarm_r", "hand_r"), ("thigh_l", "calf_l", "foot_l", "ball_l"),
         ("thigh_r", "calf_r", "foot_r", "ball_r"))   # and the trunk with the head
FINGERS = ("thumb", "index", "middle", "ring", "pinky")
CLEAR = 0.003
MARK = "rim3d_builds"
SKIP = ("Heavy", "Thin", "Muscular", "Soft")   # the old ends: small enough for a suit's room, and drawn so until now


def skin_to(points, bones, weights, shift):
    """Points carried by how far each bone's rest place moved (the suits rest with longer arms than the body)."""
    return points + np.einsum("nk,nkj->nj", weights, shift[bones])


def pieces(n, edges, points):
    """Welded parts of a mesh: points joined by an edge or lying on the same spot belong together."""
    parent = np.arange(n)

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    _, same = np.unique(np.round(points * 20000).astype(np.int64), axis=0, return_inverse=True)
    order = np.argsort(same.ravel(), kind="stable")
    s = same.ravel()[order]
    twins = np.stack([order[:-1], order[1:]], 1)[s[:-1] == s[1:]]
    for a, b in np.concatenate([edges, twins]):
        a, b = find(a), find(b)
        if a != b:
            parent[a] = b
    root = np.array([find(i) for i in range(n)])
    return np.unique(root, return_inverse=True)[1].ravel()


def one_move(p, d, w):
    """The turn, growth and shift that take points p nearest to p + d (weights w); returned as each point's move."""
    w = w / w.sum()
    q = p + d
    a, b = (p * w[:, None]).sum(0), (q * w[:, None]).sum(0)
    x, y = p - a, q - b
    spread = (w[:, None] * x * x).sum()
    if len(p) < 4 or spread < 1e-8:
        return np.repeat((b - a)[None], len(p), 0)
    u, s, vt = np.linalg.svd((y * w[:, None]).T @ x)
    fix = np.diag([1.0, 1.0, np.sign(np.linalg.det(u @ vt))])
    r = u @ fix @ vt
    # No plate turns over: a build moves skin by centimetres.
    grow = float(np.clip((s * np.diag(fix)).sum() / spread, *STRETCH))
    return x @ (r * grow).T + b - p


class Skin:
    def __init__(self, path):
        d = np.load(path)
        self.meta = json.loads(d["meta"].tobytes().decode())
        self.points, self.tris = d["body/base"].astype(np.float64), d["body/tris"].astype(np.int64)
        self.keys = {k: d["body/key/" + k].astype(np.float64) for k in self.meta["body_keys"]}
        self.bones, self.weights, self.heads = d["body/bones"].astype(np.int64), d["body/weights"].astype(np.float64), d["heads"]
        self.stamp = hashlib.sha256(open(path, "rb").read() + open(os.path.abspath(__file__), "rb").read()).hexdigest()[:16]

    def at_rest_of(self, rig_heads):
        """The skin standing as the suit's own skeleton does (a dict of bone heads, metres)."""
        shift = np.array([rig_heads[b] - self.heads[i] if b in rig_heads else np.zeros(3) for i, b in enumerate(self.meta["bones"])])
        return skin_to(self.points, self.bones, self.weights, shift)


def part_of(bone):
    """0 .. 3: an arm or a leg; 4: the trunk; and whether the bone is a hand's."""
    side = bone[-1:]
    if bone.startswith(FINGERS):
        return (0 if side == "l" else 1), True
    for i, names in enumerate(PARTS):
        if any(bone.startswith(n[:-2]) and side == n[-1] for n in names):
            return i, bone.startswith("hand")
    return 4, False


def part_weights(names, bones, weights):
    """How much each point belongs to each part (n x 5), and to a hand (n)."""
    of = [part_of(b) for b in names]
    part, hand = np.array([o[0] for o in of]), np.array([o[1] for o in of], dtype=np.float64)
    out = np.zeros((len(bones), 5))
    for k in range(bones.shape[1]):
        np.add.at(out, (np.arange(len(bones)), part[bones[:, k]]), weights[:, k])
    total = np.maximum(weights.sum(1), 1e-9)
    return out / total[:, None], (hand[bones] * weights).sum(1) / total


def cells(points, size):
    """Points gathered in cubes of `size` (one, or one a point): (index of each point's cube, points in it)."""
    size = np.broadcast_to(np.asarray(size, dtype=np.float64), (len(points),))
    at = np.c_[np.floor(points / size[:, None]), np.round(size * 1e4)].astype(np.int64)
    _, back, count = np.unique(at, axis=0, return_inverse=True, return_counts=True)
    return back.ravel(), count


def gather(values, back, count):
    out = np.zeros((len(count),) + values.shape[1:])
    np.add.at(out, back, values)
    return out / count.reshape((-1,) + (1,) * (values.ndim - 1))


class Nearness:
    """An average of values at `points` round each spot of `at`, by distance and by belonging to the same limb."""

    def __init__(self, at, at_part, points, part, width, wider=0.0, k=160):
        from mathutils import Vector
        from mathutils.kdtree import KDTree
        tree = KDTree(len(points))
        for i, p in enumerate(points):
            tree.insert(Vector(p), i)
        tree.balance()
        k = min(k, len(points))
        self.idx, d2 = np.empty((len(at), k), np.int32), np.empty((len(at), k), np.float32)
        for i, p in enumerate(at):
            found = tree.find_n(Vector(p), k)
            self.idx[i] = [f[1] for f in found]
            d2[i] = [f[2] for f in found]
        d2 *= d2
        same = np.einsum("nj,nkj->nk", at_part.astype(np.float32), part.astype(np.float32)[self.idx])
        d2 -= np.log(np.maximum(same, 1e-4)) * 0.004    # another limb counts as further off
        d2 -= d2.min(1, keepdims=True)
        gap = np.linalg.norm(at - points[self.idx[:, 0]], axis=1)
        width = np.minimum(np.maximum(width, gap * wider), 0.11) if wider else width
        self.w = np.exp(d2 / (-2 * width[:, None].astype(np.float32) ** 2))
        self.w /= self.w.sum(1, keepdims=True)

    def __matmul__(self, values):
        return np.einsum("nk,nk...->n...", self.w, values[self.idx])


def suit_keys(points, edges, belongs, hand, skin, skin_points):
    """{build: move of every point} for one suit piece. belongs, hand: part_weights of its points."""
    part = pieces(len(points), edges, points)
    order = np.argsort(part, kind="stable")
    cuts = np.where(np.diff(part[order]))[0] + 1
    small = [g for g in np.split(order, cuts) if np.ptp(points[g], axis=0).max() < FITTING]
    tri = skin.tris

    def normals(p):
        n = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
        out = np.zeros_like(p)
        for i in range(3):
            np.add.at(out, tri[:, i], n)
        return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)

    names = [k for k in skin.keys if k not in SKIP]
    skin_part, _ = part_weights(skin.meta["bones"], skin.bones, skin.weights)
    lone = np.ones(len(skin_points), bool)      # points no triangle uses are helpers
    lone[tri.ravel()] = False
    use = np.where(~lone)[0]
    skin_hand = part_weights(skin.meta["bones"], skin.bones, skin.weights)[1]
    sb, sn = cells(skin_points[use], np.where(skin_hand[use] > 0.5, 0.006, 0.018))
    sc, sp = gather(skin_points[use], sb, sn), gather(skin_part[use], sb, sn)
    back, count = cells(points, np.where(hand > 0.5, 0.006, 0.018))
    spots, spot_part, spot_hand = gather(points, back, count), gather(belongs, back, count), np.clip(gather(hand, back, count), 0, 1)
    follow = Nearness(spots, spot_part, sc, sp, SMOOTH + (SMOOTH_HAND - SMOOTH) * spot_hand, FAR)
    spread_w = SPREAD + (SMOOTH_HAND - SPREAD) * spot_hand
    spread, outward = Nearness(spots, spot_part, spots, spot_part, spread_w), Nearness(spots, spot_part, sc, sp, spread_w)
    fine = Fine(points, spots)
    print("  points", len(points), "spots", len(spots), "fittings", len(small), flush=True)
    # The nearest skin of its own limb, for what sinks in.
    from mathutils import Vector
    from mathutils.kdtree import KDTree
    trees, own = {}, spot_part.argmax(1)
    for limb in range(5):
        at = use[skin_part[use, limb] > 0.3]
        tree = KDTree(len(at))
        for i in at:
            tree.insert(Vector(skin_points[i]), int(i))
        tree.balance()
        trees[limb] = tree
    n0 = normals(skin_points)
    near = np.array([trees[l].find(Vector(p))[1] for p, l in zip(spots, own)])
    off = ((spots - skin_points[near]) * n0[near]).sum(1)
    clear = (off > 0) & (off < 0.12)
    out = {}
    for name in names:
        d = follow @ gather(skin.keys[name][use], sb, sn)
        moved = skin_points + skin.keys[name]
        n1 = normals(moved)
        way = outward @ gather(n1[use], sb, sn)
        way /= np.maximum(np.linalg.norm(way, axis=1, keepdims=True), 1e-9)
        for _ in range(4):
            now = ((spots + d - moved[near]) * n1[near]).sum(1)
            short = np.where(clear, np.clip(np.minimum(off, CLEAR) - now, 0, 0.05), 0)
            if short.max() < 1e-3:
                break
            d = d + way * (spread @ short ** 4)[:, None] ** 0.25
        d = fine(d)
        for g in small:
            d[g] = one_move(points[g], d[g], np.ones(len(g)))
        out[name] = d
    return out


class Fine:
    """A move given at spots, at every point: that of the spots round it, without a step anywhere."""

    def __init__(self, points, spots, k=8):
        from mathutils import Vector
        from mathutils.kdtree import KDTree
        tree = KDTree(len(spots))
        for i, p in enumerate(spots):
            tree.insert(Vector(p), i)
        tree.balance()
        uniq, back = np.unique(np.round(points * 1000).astype(np.int64), axis=0, return_inverse=True)
        k = min(k, len(spots))
        found = [tree.find_n(Vector(p), k) for p in uniq / 1000]
        self.idx = np.array([[f[1] for f in row] for row in found])
        far = np.array([[f[2] for f in row] for row in found])
        w = (1 - far / np.maximum(far[:, -1:], 1e-9)) ** 2 + 1e-9
        self.w, self.back = w / w.sum(1, keepdims=True), back.ravel()

    def __call__(self, d):
        return np.einsum("nk,nkj->nj", self.w, d[self.idx])[self.back]


def dress_file(path, skin, keep=None):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path, use_custom_props=True)
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    one = next(o for o in bpy.data.objects if o.type == "MESH")
    unit = 0.01 if max(abs((rig.matrix_world @ b.head_local).z) for b in rig.data.bones) > 10 else 1.0
    heads = {b.name: np.array((rig.matrix_world @ b.head_local)[:]) * unit for b in rig.data.bones}
    m = np.array(one.matrix_world)
    blocks = one.data.shape_keys.key_blocks if one.data.shape_keys else None
    if blocks:
        for k in list(blocks)[1:]:
            if k.name in skin.keys:
                one.shape_key_remove(k)
    n = len(one.data.vertices)
    co = np.empty(n * 3, dtype=np.float32)
    one.data.vertices.foreach_get("co", co)
    base = co.reshape(-1, 3).astype(np.float64)
    points = (base @ m[:3, :3].T + m[:3, 3]) * unit
    edges = np.empty(len(one.data.edges) * 2, dtype=np.int64)
    one.data.edges.foreach_get("vertices", edges)
    names = [g.name for g in one.vertex_groups]
    bones, weights = np.zeros((n, 4), np.int64), np.zeros((n, 4))
    for i, v in enumerate(one.data.vertices):
        for k, g in enumerate(sorted(v.groups, key=lambda g: -g.weight)[:4]):
            bones[i, k], weights[i, k] = g.group, g.weight
    keys = suit_keys(points, edges.reshape(-1, 2), *part_weights(names, bones, weights), skin, skin.at_rest_of(heads))
    if not one.data.shape_keys:
        one.shape_key_add(name="Basis", from_mix=False)
    inv = np.linalg.inv(m[:3, :3]).T / unit
    made = 0
    for name, d in keys.items():
        if np.linalg.norm(d, axis=1).max() < 2e-4:
            continue
        k = one.shape_key_add(name=name, from_mix=False)
        k.data.foreach_set("co", (base + d @ inv).astype(np.float32).ravel())
        made += 1
    if keep:
        keep(rig, one, points, keys)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    one.select_set(True)
    bpy.context.view_layer.objects.active = rig
    part = path + ".part.fbx"
    # As tools/imperial/rig.py writes them.
    bpy.ops.export_scene.fbx(filepath=part, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE",
                             add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP",
                             embed_textures=False, axis_forward="-Y", axis_up="Z")
    os.replace(part, path)
    return made


def main():
    npz, folder, *only = sys.argv[sys.argv.index("--") + 1:]
    skin = Skin(npz)
    for name in sorted(os.listdir(folder)):
        here = os.path.join(folder, name)
        if (only and name not in only) or not os.path.exists(os.path.join(here, name + ".fbx")):
            continue
        mark = os.path.join(here, MARK + ".txt")
        files = sorted(f for f in os.listdir(here) if f.endswith(".fbx"))
        state = skin.stamp + " " + " ".join("%s:%d" % (f, os.path.getsize(os.path.join(here, f))) for f in files)
        if os.path.exists(mark) and open(mark, encoding="utf-8").read() == state:
            print("SUITBUILDS", name, "kept", flush=True)
            continue
        made = [dress_file(os.path.join(here, f), skin) for f in files]
        with open(mark, "w", encoding="utf-8") as f:
            f.write(skin.stamp + " " + " ".join("%s:%d" % (x, os.path.getsize(os.path.join(here, x))) for x in files))
        print("SUITBUILDS", name, "builds on", len(files), "files:", made, flush=True)


if __name__ == "__main__":
    main()
