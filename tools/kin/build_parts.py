"""Makes what a kin wears on the pawn's own body (docs/design/kin.md): ears, teeth, claws, whiskers, tail and locks of fur, one mesh
per kin and body, on the body's own skeleton. Run in Blender after the bodies are built:

    blender -b --python tools/kin/build_parts.py -- <CreatorX.fbx> <raw folder> <out folder> [kin ...]

Reads <raw folder>/kin_<kin>_<body>.npz (tools/kin/shapes.py and parts.py) and writes KinParts_<kin>_<body>.fbx with _LOD1..3 and
KinStrands.png, KinHairs.png and KinScales.png (the lizard-kin's tail). Nothing is fitted by hand: every point knows the bit of skin it grows from, and takes that skin's weights and its
move under every slider and face unit, so a changed body changes the parts with it.

UV0 the strands on a lock, or repeats of the coat's hairs on a solid part; UV1 the root's place on the skin sheet (the coat's own spots there); UV2 what it is (KIND) and how far
along; vertex colour the coat's masks as in T_Kin<Kin>Coat (teeth and tongue: their colour)."""
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "makehuman"))
import mh_kin_faces  # noqa: E402

KIND = {"coat": 0.0, "ear": 1.0, "claw": 2.0, "mouth": 3.0, "whisker": 4.0, "lock": 5.0, "wisp": 6.0, "tongue": 7.0, "horn": 8.0, "web": 9.0}
# Added to the kind: where on the pawn a piece is, for what is worn over it (a closed helmet, gloves, boots, a bulky suit).
PLACE = {"body": 0.0, "head": 10.0, "tail": 20.0, "hands": 30.0, "feet": 40.0}
# Locks kept at each level of detail; the fewer, the wider.
LODS = (1.0, 0.42, 0.16, 0.05)
LOCKS = 1.0             # of the locks the shaping made
WIDTH = 0.0052          # of a lock, metres, at the first level
EAR_FOOT_LOCKS = 850    # short locks over the foot of each ear
STILL = 0.0006          # metres: a slider that moves nothing further than this is left out
STILL_FACE = 0.0002
EAR_SIZE = 0.30         # KinEarSize at 1: that much larger
EAR_SPREAD = 15.0       # KinEarSpread at 1: degrees its tip leans out


def triangles(faces):
    return np.array([(f[0], f[i], f[i + 1]) for f in faces for i in range(1, len(f) - 1)], dtype=int)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Body:
    """The finished body: points, skin weights, sliders. Metres."""

    def __init__(self, path):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=path, use_anim=False)
        self.rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        mesh = max((o for o in meshes if "anatomy_body" in o.name or o.name.endswith(".body")), key=lambda o: len(o.data.vertices))
        self.matrix = np.array(mesh.matrix_world)
        n = len(mesh.data.vertices)
        blocks = mesh.data.shape_keys.key_blocks

        def points(data):
            a = np.empty(n * 3, dtype=np.float32)
            data.foreach_get("co", a)
            return a.reshape(-1, 3) @ self.matrix[:3, :3].T + self.matrix[:3, 3]

        self.co = points(blocks[0].data)
        # The bodies are exported in centimetres; the kin files are in metres.
        self.scale = 0.01 if np.ptp(self.co[:, 2]) > 10 else 1.0
        self.co = self.co * self.scale
        self.keys = {b.name: (points(b.data) * self.scale - self.co).astype(np.float32) for b in blocks[1:]}
        self.groups = [g.name for g in mesh.vertex_groups]
        self.weights = np.zeros((n, len(self.groups)), dtype=np.float32)
        for v in mesh.data.vertices:
            for g in v.groups:
                self.weights[v.index, g.group] = g.weight
        self.polygons = [tuple(f.vertices) for f in mesh.data.polygons]
        corner = np.empty(len(mesh.data.loops), dtype=np.int32)
        mesh.data.loops.foreach_get("vertex_index", corner)
        at = np.empty(len(corner) * 2, dtype=np.float32)
        mesh.data.uv_layers[0].data.foreach_get("uv", at)
        self.uv = np.zeros((n, 2), dtype=np.float32)
        self.uv[corner] = at.reshape(-1, 2)
        for o in meshes:
            bpy.data.objects.remove(o)


def match(points, among, cell=0.02):
    """The nearest of `among` for each point, and how far."""
    where, far = np.zeros(len(points), dtype=int), np.zeros(len(points))
    for i in range(0, len(points), 512):
        d = ((points[i:i + 512, None] - among[None]) ** 2).sum(2)
        where[i:i + 512] = d.argmin(1)
        far[i:i + 512] = np.sqrt(d.min(1))
    return where, far


class Pieces:
    """What is drawn so far, each point with its skin: three body points and their shares, or bones of its own."""

    def __init__(self):
        self.p, self.faces, self.n = [], [], 0
        self.tri, self.bary, self.bones, self.uv, self.colour, self.normal, self.extra = [], [], [], [], [], [], []

    def add(self, p, faces, slot, tri, bary, uv0, uv1, kind, along, colour, normal=None, bones=None, extra=None, place="body", cell=0.0):
        n = len(p)
        pick = np.arange(n)
        if cell > 0:    # far off: the points in one little box become one
            _, pick, to = np.unique(np.floor(np.asarray(p) / cell).astype(int), axis=0, return_index=True, return_inverse=True)
            to = to.reshape(-1)
            faces = [tuple(dict.fromkeys(int(to[i]) for i in f)) for f in faces]
            faces = [f for f in {frozenset(f): f for f in faces}.values() if len(f) > 2]
        full = lambda a, k: np.broadcast_to(np.asarray(a, dtype=np.float64).reshape((-1, k) if np.ndim(a) else (1, 1)), (n, k))[pick]
        self.p.append(np.asarray(p, dtype=np.float64)[pick])
        self.faces += [(slot, tuple(int(i) + self.n for i in f)) for f in faces]
        self.tri.append(np.broadcast_to(np.asarray(tri, dtype=int).reshape(-1, 3), (n, 3))[pick])
        self.bary.append(full(bary, 3))
        self.uv.append(np.c_[full(uv0, 2), full(uv1, 2), full(KIND[kind] + (PLACE[place] if isinstance(place, str) else np.asarray(place)), 1), full(along, 1)])
        self.colour.append(full(colour, 4))
        self.normal.append(full(normal, 3) if normal is not None else np.zeros((len(pick), 3)))
        self.bones.append([bones[i] for i in pick] if bones is not None else [None] * len(pick))
        self.extra.append({k: np.asarray(v)[pick] for k, v in (extra or {}).items()})      # morph name: this piece's own move
        self.n += len(pick)

    def joined(self):
        return {k: np.concatenate(getattr(self, k)) for k in ("p", "tri", "bary", "uv", "colour", "normal")}


def cards(lines, normal, width, keep):
    """A lock as a flat strip of four cross-sections, narrowing to its tip: points, faces, across-and-along, along."""
    n = len(lines)
    at = np.linspace(0, lines.shape[1] - 1, 4)
    low = np.minimum(at.astype(int), lines.shape[1] - 2)
    mid = lines[:, low] * (1 - (at - low))[None, :, None] + lines[:, low + 1] * (at - low)[None, :, None]
    along = unit(np.gradient(mid, axis=1))
    side = unit(np.cross(along, normal[:, None]))
    half = 0.5 * width[:, None] * np.array([0.9, 1.0, 0.85, 0.5])[None]
    p = np.stack([mid - side * half[..., None], mid + side * half[..., None]], 2).reshape(-1, 3)
    faces = [(8 * k + 2 * i, 8 * k + 2 * i + 1, 8 * k + 2 * i + 3, 8 * k + 2 * i + 2) for k in range(n) for i in range(3)]
    kind = np.arange(n) * 7 % 4
    u = np.stack([kind / 4 + 0.01, kind / 4 + 0.24], 1)
    uv = np.stack([np.tile(u[:, None], (1, 4, 1)), np.tile((np.arange(4) / 3)[None, :, None], (n, 1, 2))], 3).reshape(-1, 2)
    # Lit as the coat it stands on, a little of its own turn: strips lit as strips look like paper.
    up = unit(unit(np.cross(side, along)) * np.sign((np.cross(side, along) * normal[:, None]).sum(2, keepdims=True) + 1e-9) * 0.35 + normal[:, None])
    return p, faces, uv, np.tile(np.arange(4)[None, :, None] / 3, (n, 1, 2)).reshape(-1), np.repeat(up, 2, 1).reshape(-1, 3)


def strands(path, size=1024, seed=5):
    """Four locks side by side: R where there is hair, G each hair's own tone, B how deep in the lock. V 0 the root."""
    rng = np.random.default_rng(seed)
    im = np.zeros((size, size, 4), dtype=np.float32)
    im[..., 3] = 1
    im[..., 1] = 0.5
    y = np.arange(size) / size
    for k in range(4):
        for _ in range(26):
            x0 = rng.uniform(0.10, 0.90)
            tip = 0.5 + (x0 - 0.5) * rng.uniform(0.3, 1.05) + rng.normal(0, 0.09)
            end = np.clip(1 - rng.exponential(0.22), 0.35, 1)
            x = x0 + (tip - x0) * y ** 1.4 + 0.02 * np.sin(y * rng.uniform(2, 6) + rng.uniform(0, 6))
            wide = size / 512 * rng.uniform(0.9, 1.9) * np.sqrt(np.clip(1 - y / end, 0, 1))
            tone, deep = rng.uniform(0.2, 1.0), rng.uniform(0, 1)
            for i in np.nonzero(wide > 0.05)[0]:
                c = (k + x[i]) * size / 4
                a, b = int(np.floor(c - wide[i])), int(np.ceil(c + wide[i]))
                q = np.arange(max(a, k * size // 4 + 1), min(b + 1, (k + 1) * size // 4 - 1))
                cover = np.clip(wide[i] + 0.5 - np.abs(q + 0.5 - c), 0, 1)
                over = cover > im[i, q, 0] * 0.6
                im[i, q[over]] = np.c_[np.maximum(im[i, q[over], 0], cover[over]), np.full(over.sum(), tone), np.full(over.sum(), deep), np.ones(over.sum())]
    save(im, path)


def hairs(path, size=1024, seed=9, count=9000):
    """The coat close up, the same on every side: a tile of short hairs lying along V. R a number of each hair's own (its tone, and
    whether it is one of the dark guard hairs), G how high it lies; B how high the tuft it is in."""
    rng = np.random.default_rng(seed)
    tone, high = np.full((size, size), 0.5, dtype=np.float32), np.zeros((size, size), dtype=np.float32)
    for k in range(count):
        long = int(rng.uniform(0.22, 0.42) * size)
        y = np.arange(long)
        t = y / long
        x = rng.uniform(0, size) + rng.normal(0, 0.05) * y + rng.uniform(2, 8) * np.sin(t * rng.uniform(1, 4) + rng.uniform(0, 6))
        wide = rng.uniform(2.2, 4.2) * np.sqrt(1 - t) * np.minimum(1, 0.4 + t * 4)
        level = (0.25 + 0.75 * k / count) * (0.75 + 0.25 * np.sin(np.pi * np.minimum(t * 1.6, 1)))
        own, row = rng.uniform(0, 1), (int(rng.uniform(0, size)) + y) % size
        for o in range(-5, 6):
            column = np.floor(x).astype(int) + o
            round_ = 1 - ((column + 0.5 - x) / np.maximum(wide, 0.3)) ** 2
            over = np.nonzero(round_ > 0)[0]
            r, c = row[over], column[over] % size
            tone[r, c] = own
            high[r, c] = level[over] * (0.45 + 0.55 * np.sqrt(round_[over]))
    im = np.ones((size, size, 4), dtype=np.float32)
    # Tufts: slow streaks along the hairs, so the coat is not one even sheet.
    y, x = np.meshgrid(np.arange(size) / size, np.arange(size) / size, indexing="ij")
    tuft = np.zeros((size, size), dtype=np.float32)
    for _ in range(60):
        across, along = int(rng.integers(3, 22)), int(rng.integers(0, 3))
        tuft += np.cos(2 * np.pi * (across * x + along * y + 0.25 * np.sin(2 * np.pi * (y + rng.uniform())) + rng.uniform())) / np.sqrt(across)
    im[..., 0], im[..., 1], im[..., 2] = tone, high, np.clip(0.5 + 0.22 * tuft / tuft.std(), 0, 1)
    save(im[::-1], path)


def scales(path, size=1024, seed=7, across=12, along=14):
    """A tile of overlapping keeled scales, their free edges towards +V, in the lizard-kin's own terms (lizard.py): R a number of each
    scale's own, G how high it lies (2 mm), B its light."""
    rng = np.random.default_rng(seed)
    y, x = np.meshgrid((np.arange(size) + 0.5) / size * along, (np.arange(size) + 0.5) / size * across, indexing="ij")
    best = np.full((size, size), -9.0)
    own, side, rim, shadow = (np.zeros((size, size)) for _ in range(4))
    number = rng.uniform(0, 1, (along, across))
    shift = rng.normal(0, 0.05, (along, across, 2))
    place = {}
    for back in range(3):       # the rows whose scales reach this far
        row = np.floor(y).astype(int) - back
        column = np.floor(x - 0.5 * (row % 2)).astype(int)
        r, c = row % along, column % across
        a = (y - row - shift[r, c, 0]) / 1.75       # 0 its root, 1 its tip
        s = (x - 0.5 * (row % 2) - column - 0.5 - shift[r, c, 1]) * 2
        width = 1.06 * np.sqrt(np.clip(1 - np.clip((a - 0.45) / 0.55, 0, 1) ** 2.2, 0, 1))
        place[back] = (a, s, np.minimum(width - np.abs(s), (1 - a) * 1.6), number[r, c])
    for back in (2, 1, 0):      # the older row lies over the younger at its tip
        a, s, edge, n = place[back]
        over = (edge > 0) & (a >= 0) & (best < 0)
        best = np.where(over, a, best)
        own, side, rim = np.where(over, n, own), np.where(over, s, side), np.where(over, edge, rim)
        shadow = np.maximum(shadow, np.where((best < 0) | over, 0, 0))
    a = np.clip(best, 0, 1)
    for back in (2, 1):
        q, s, edge, _ = place[back]
        shadow = np.maximum(shadow, np.where((edge <= 0) & (q > a), np.exp(edge / 0.16), 0))
    ridge = np.exp(-(side / 0.14) ** 2) * ease(0.1, 0.5, a)
    grain = rng.uniform(-1, 1, (size, size))
    grain = (grain + np.roll(grain, 1, 0) + np.roll(grain, 2, 0) + np.roll(grain, 3, 0)) / 4
    high = (0.10 + 0.40 * a + 0.22 * ridge) * (0.75 + 0.25 * ease(0, 0.2, rim)) + 0.02 * grain
    light = (1 - 0.62 * shadow) * (0.74 + 0.30 * a) * (1 + 0.20 * ridge) * (0.85 + 0.15 * ease(0, 0.12, rim)) * (1 + 0.05 * grain)
    light = np.where(best < 0, 0.35, light)
    im = np.ones((size, size, 4), dtype=np.float32)
    im[..., 0], im[..., 1], im[..., 2] = own, np.clip(high, 0, 1), np.clip(light * 0.62, 0, 1)
    save(im, path)


def save(im, path):
    """`im` with its first row at the bottom, as Blender has it."""
    image = bpy.data.images.new(os.path.basename(path)[:-4], im.shape[1], im.shape[0], alpha=False, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(np.ascontiguousarray(im, dtype=np.float32).ravel())
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()


def picture(path):
    image = bpy.data.images.load(path)
    image.colorspace_settings.name = "Non-Color"
    image.alpha_mode = "CHANNEL_PACKED"
    w, h = image.size
    a = np.empty(w * h * 4, dtype=np.float32)
    image.pixels.foreach_get(a)
    return a.reshape(h, w, 4)


def look_up(image, uv):
    h, w = image.shape[:2]
    return image[np.clip((uv[:, 1] * h).astype(int), 0, h - 1), np.clip((uv[:, 0] * w).astype(int), 0, w - 1)]


def both_ears(kin):
    """The files hold the left ear and its fur; the right one is its mirror."""
    flip = np.array([-1.0, 1.0, 1.0])
    n = len(kin["ear"])
    kin["ear_f"] = np.r_[kin["ear_f"], kin["ear_f"][:, ::-1] + n]
    kin["ear"] = np.r_[kin["ear"], kin["ear"] * flip]
    for k in ("ear_out", "ear_v", "ear_a", "ear_canal", "ear_lock_wisp"):
        kin[k] = np.r_[kin[k], kin[k]]
    kin["ear_lock"] = np.r_[kin["ear_lock"], kin["ear_lock"] * flip]
    return kin


NOWHERE = np.zeros((1, 2))      # UV1 of what has no place of its own on the skin sheet
HAIR_TILE = 0.045       # metres of coat in one repeat of KinHairs.png on the solid parts
# How ears.py lays out one ear's points: rows of the cup, across it, the row where it meets the skull, points along the front lip.
EAR_ROWS, EAR_ACROSS, EAR_LOW, EAR_LIP = 46, 40, 16, 22


def ease(a, b, x):
    t = np.clip((np.asarray(x, dtype=np.float64) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Skull:
    """The kin's own head as the game draws it, its openings under the ears closed over."""

    def __init__(self, body, kin, skin):
        from mathutils.bvhtree import BVHTree
        filled = skin.copy()
        hole = kin["hole"].astype(int)
        spot = {int(v): k for k, v in enumerate(hole)}
        near = [set() for _ in hole]
        for f in body.polygons:
            for a, b in zip(f, f[1:] + f[:1]):
                if a in spot:
                    near[spot[a]].add(b)
                if b in spot:
                    near[spot[b]].add(a)
        rim = [i for q in near for i in q if i not in spot]
        filled[hole] = skin[rim].mean(0)
        for _ in range(400):
            filled[hole] = [filled[list(q)].mean(0) for q in near]
        self.trees = [BVHTree.FromPolygons(q.tolist(), body.polygons) for q in (filled, skin)]
        self.spot = spot

    def nearest(self, p, tree=0):
        """The surface under each point, its way out, and the point's height over it."""
        from mathutils import Vector
        foot, out, high = np.zeros_like(p), np.zeros_like(p), np.zeros(len(p))
        for i, q in enumerate(p):
            a, n, _, _ = self.trees[tree].find_nearest(Vector(q))
            foot[i], out[i], high[i] = a, n, (Vector(q) - a).dot(n)
        return foot, out, high


    def above(self, p, out, reach=0.014):
        """How far each point is over the first skin met from outside, whichever of the two it is; 1 where there is none."""
        from mathutils import Vector
        high = np.ones(len(p))
        for i, (q, n) in enumerate(zip(p, out)):
            for tree in self.trees:
                a, _, _, d = tree.ray_cast(Vector(q + n * reach), Vector(-n), reach * 2)
                if a is not None:
                    high[i] = min(high[i], d - reach)
        return high


def collar(skull, ear):
    """The fleshy foot of one ear: from the cup's back and the front lip down on to the skull all round, so no edge of either shows.
    Rows from the ear outwards by columns round it (the last column is the first again); each row's share of the skull's own skin."""
    cup = ear[:EAR_ROWS * EAR_ACROSS].reshape(EAR_ROWS, EAR_ACROSS, 3)
    first = 2 * EAR_ROWS * EAR_ACROSS + EAR_LOW * EAR_LIP
    lip = ear[first:first + EAR_LIP]
    loop = np.r_[cup[EAR_LOW], lip]
    back = np.r_[np.ones(EAR_ACROSS), np.zeros(EAR_LIP)]
    turn = lambda q: (np.roll(q, 1, 0) + 2 * q + np.roll(q, -1, 0)) / 4  # noqa: E731
    for _ in range(3):
        back = turn(back)
    up = unit(skull.nearest(loop)[1].mean(0))
    middle = loop.mean(0)
    away = unit((loop - middle) - ((loop - middle) @ up)[:, None] * up)
    for _ in range(4):
        away = unit(turn(away))
    high = np.maximum(skull.nearest(loop)[2], 0.0015)
    high[EAR_ACROSS:] = np.minimum(high[EAR_ACROSS:], 0.0025)
    for _ in range(3):
        high = turn(high)
    # Tucked behind the cup's back wall, or down inside the canal's front wall; then over the edge.
    # Where cup and lip meet it goes neither up nor down much, or it would stand across the opening.
    j = np.arange(EAR_ACROSS)
    clear = ease(0, 7, np.minimum(j, EAR_ACROSS - 1 - j))
    climb = lambda k: cup[EAR_LOW + np.round(k).astype(int), j]  # noqa: E731
    j_lip = np.arange(EAR_LIP)
    tucked = np.r_[climb(1 + 6 * clear), lip - up * (0.0012 + 0.0028 * ease(0, 5, np.minimum(j_lip, EAR_LIP - 1 - j_lip)))[:, None]]
    tucked[:EAR_ACROSS] -= away[:EAR_ACROSS] * 0.0008
    foot, out, _ = skull.nearest(loop)
    edge = foot + out * (high + 0.0010)[:, None]
    edge[:EAR_ACROSS] = climb(1 + 3 * clear) + away[:EAR_ACROSS] * 0.0006
    rows, normals_ = [tucked, edge], [out, out]
    wobble = 1 + 0.12 * np.sin(np.arange(len(loop)) * 2.39) + 0.08 * np.sin(np.arange(len(loop)) * 5.1)
    for x, rise in ((0.0022, 0.62), (0.0055, 0.24), (0.0100, 0.07), (0.0150, 0.02), (0.0200, 0.0)):
        foot, out, _ = skull.nearest(loop + away * x * (wobble if x > 0.006 else np.ones(len(loop)))[:, None])
        rows.append(foot + out * (high * rise * (0.5 + 0.5 * back) + (0.0007 if rise else -0.0012))[:, None])
        normals_.append(out)
    rows = np.array(rows)
    for _ in range(3):
        rows[1:] = (np.roll(rows[1:], 1, 1) + 2 * rows[1:] + np.roll(rows[1:], -1, 1)) / 4
        rows[2:-1] = 0.5 * rows[2:-1] + 0.25 * (rows[1:-2] + rows[3:])
    for k in range(1, len(rows) - 1):       # never under the skull as it is drawn, dents and all
        out = skull.nearest(rows[k])[1]
        if k == 1:
            out, lift = out[EAR_ACROSS:], 0.0005    # the front lip; the back stands on the cup
        else:
            lift = 0.0009
        some = slice(EAR_ACROSS, None) if k == 1 else slice(None)
        need = np.maximum(lift - skull.above(rows[k][some], out), 0)
        if k > 1:
            need = np.maximum(need, turn(need))
        rows[k][some] += out * np.minimum(need, 0.008)[:, None]
    grid = np.concatenate([rows, rows[:, :1]], 1)
    shape = unit(np.cross(np.gradient(grid, axis=1), np.gradient(grid, axis=0)))
    shape[:, [0, -1]] = unit(shape[:, :1] + shape[:, -1:])
    flat = np.concatenate([np.array(normals_), np.array(normals_)[:, :1]], 1)
    shape *= np.sign((shape * flat).sum(2).mean()) or 1
    own = np.array([0, 0, 0.35, 0.8, 1, 1, 1])
    shape = unit(shape * (1 - own[:, None, None]) + flat * own[:, None, None])
    return grid, shape, own


# Metres: how coarse the solid parts are at each level (0 as made).
COARSE = (0.0, 0.0, 0.006, 0.012)


def mouth(out, kin, point, head_only, c, share, name):
    # Teeth: the lower ones swing with the jaw.
    if share > LODS[2]:
        def jaw_too(what):
            return {f"Face_AK_{u}": kin[f"{what}_{u}"].astype(np.float64) for u in ("jawForward", "jawLeft", "jawRight") if f"{what}_{u}" in kin}

        seat, one = point(kin["corner"] / 100 + c if np.abs(kin["corner"]).max() > 1 else kin["corner"] + c)

        def jaw_too(what):
            """How they go with the jaw forward and sideways, where the raw file says so."""
            units = [u for u in ("jawForward", "jawLeft", "jawRight") if f"{what}_{u}" in kin]
            return {f"Face_AK_{u}": kin[f"{what}_{u}"].astype(np.float64) for u in units}

        face, looks = mh_kin_faces.Face(name, kin), mh_kin_faces.names(name)

        def own_face(p):
            """What stands inside the mouth goes with the sliders of the face where it stands itself, not with one bit of lip."""
            return {looks[s]: face.move(s, p) for s in looks}

        teeth = kin["teeth"].astype(np.float64)
        out.add(teeth, kin["teeth_t"], 0, seat[:1], one[:1], (0.5, 0.5), NOWHERE, "mouth", 0.0, np.c_[kin["teeth_c"], np.ones(len(teeth))], bones=head_only(len(teeth)), place="head",
                extra={"Face_AK_jawOpen": kin["teeth_open"].astype(np.float64), **jaw_too("teeth"), **own_face(teeth)})
        # The tongue: at rest on the floor of the mouth, and its poses as shapes of its own (tools/kin/tongue.py).
        tongue = kin["tongue"].astype(np.float64)
        quads = [tuple(f) for f in kin["tongue_f"]] + [tuple(f) for f in kin["tongue_ends"]]
        moves = {"KinTongue" + k: kin["tongue_" + k].astype(np.float64) for k in ("Reach", "Hang", "Up", "Side")}
        out.add(tongue, quads, 0, seat[:1], one[:1], np.c_[kin["tongue_x"], kin["tongue_t"]], NOWHERE, "tongue", kin["tongue_t"], np.c_[kin["tongue_c"], np.ones(len(tongue))],
                bones=head_only(len(tongue)), place="head", extra={"Face_AK_jawOpen": kin["tongue_open"].astype(np.float64), **jaw_too("tongue"), **moves, **own_face(tongue)})


def claws(out, kin, skin, share, coarse):
    claw = kin["claw"].astype(np.float64)
    each = len(claw) // len(kin["claw_bone"])
    for k, bone in enumerate(kin["claw_bone"] if share > LODS[-1] else ()):
        q = claw[k * each:(k + 1) * each]
        quads = [np.asarray(f) - k * each for f in kin["claw_f"] if k * each <= f[0] < (k + 1) * each]
        i, near = match(q, skin)
        t = np.linspace(0, 1, each)
        out.add(q, quads, 0, np.repeat(int(i[near.argmin()]), 3), 1 / 3, np.c_[t, t], NOWHERE, "claw", t, (0.5, 0.5, 0.5, 1.0), bones=[[(str(bone), 1.0)]] * each,
                place="feet" if str(bone).startswith("ball") else "hands", cell=coarse * 0.6)


def horn(out, kin, tail_weights, share):
    """The lizard-kin's spines: those on the head and nape go with the skin they stand on, those on the tail with its bones."""
    if share <= LODS[-1]:
        return
    p, faces, t, on_tail = kin["horn"].astype(np.float64), kin["horn_f"], kin["horn_t"], kin["horn_tail"]
    # Under a hat the head's spines lie down, as the other kin's ears do: each sinks along its own line to just over the skin.
    low = np.zeros_like(p)
    for skin in np.unique(kin["horn_skin"][on_tail < 0]):
        one = (kin["horn_skin"] == skin) & (on_tail < 0)
        root = p[one & (t < 0.01)].mean(0)
        low[one] = (root - p[one & (t > 0.99)].mean(0)) * 0.95 * t[one][:, None]
    for tail in (False, True):
        mine = np.nonzero((on_tail >= 0) == tail)[0]
        back = np.full(len(p), -1)
        back[mine] = np.arange(len(mine))
        out.add(p[mine], [q for q in (back[f] for f in faces) if q.min() >= 0], 0, np.repeat(kin["horn_skin"][mine][:, None], 3, 1), 1 / 3, np.c_[t[mine], t[mine]], NOWHERE, "horn", t[mine], kin["horn_c"][mine],
                bones=tail_weights(on_tail[mine]) if tail else None, place="tail" if tail else "head", extra={} if tail else {"KinEarsFlat": low[mine]})


def frill(out, kin, share):
    """A lizard-kin woman's frill (tools/kin/frill.py): folded flat as made, its other poses shapes. It goes with the skin it stands on
    where a slider or a face moves that, and else with the head."""
    if "web_flat" not in kin:
        return
    pose = {"KinFrillHalf": "half", "KinFrillOpen": "open", "KinEarsFlat": "hat"}
    columns, rows = (int(n) for n in kin["web_shape"])
    over, up = ((1, 1), (2, 2), (3, 4), (6, 6))[LODS.index(share)]
    grid = np.arange(columns * rows).reshape(columns, rows)[::over, ::up]
    pick = grid.reshape(-1)
    n = grid.shape[1]
    quads = [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(grid.shape[0] - 1) for j in range(n - 1)]
    flat = kin["web_flat"].astype(np.float64)
    out.add(flat[pick], quads, 0, np.repeat(kin["web_skin"][pick][:, None], 3, 1), 1 / 3, kin["web_uv"][pick], NOWHERE, "web", kin["web_t"][pick], kin["web_c"][pick],
            bones=[[("head", 1.0)]] * len(pick), place="head", extra={k: (kin["web_" + v] - flat)[pick] for k, v in pose.items()})
    if share > LODS[-1]:
        flat = kin["rib_flat"].astype(np.float64)
        t = kin["rib_t"]
        ring = 8
        steps = int(kin["rib_each"]) // ring
        keep = np.unique(np.r_[np.arange(0, steps, up), steps - 1])       # fewer rings and fewer sides further off
        sides = np.arange(0, ring, 1 if share == 1 else 2)
        count = len(flat) // int(kin["rib_each"])
        pick = (np.arange(count)[:, None, None] * steps * ring + keep[None, :, None] * ring + sides[None, None]).reshape(-1)
        k, s = len(keep), len(sides)
        quads = [(c * k * s + i * s + j, c * k * s + i * s + (j + 1) % s, c * k * s + (i + 1) * s + (j + 1) % s, c * k * s + (i + 1) * s + j) for c in range(count) for i in range(k - 1) for j in range(s)]
        out.add(flat[pick], quads, 0, np.repeat(kin["rib_skin"][pick][:, None], 3, 1), 1 / 3, np.c_[t[pick], t[pick]], NOWHERE, "horn", t[pick] * 0.8, kin["rib_c"][pick],
                bones=[[("head", 1.0)]] * len(pick), place="head", extra={k_: (kin["rib_" + v] - flat)[pick] for k_, v in pose.items()})


def assemble(body, kin, coat, name, share):
    """One level of detail."""
    where, far = match(kin["body"][::97].astype(np.float64), body.co)
    if far.max() > 4e-4:
        raise SystemExit(f"kin: the body has changed since the kin were shaped ({far.max() * 1000:.1f} mm): run tools/kin/shapes.py again")
    # The kin's body points in this body's order: the exporters keep it, checked above.
    plain = body.co
    if not np.array_equal(where, np.arange(len(kin["body"]))[::97]):
        raise SystemExit("kin: the body's points are in another order")
    skin = plain.copy()
    for part in ("KinHead", "KinBody", "KinHands", "KinFeet"):
        skin[kin[part + "_i"]] += kin[part + "_d"]
    c = kin["c"]
    out = Pieces()
    coarse = COARSE[LODS.index(share)]
    rng = np.random.default_rng(3)

    def point(at):
        """The one skin point nearest, as three equal corners."""
        i, _ = match(np.asarray(at, dtype=np.float64).reshape(-1, 3), skin)
        return np.repeat(i[:, None], 3, 1), np.full((len(i), 3), 1 / 3)

    def head_only(n):
        return [[("head", 1.0)]] * n

    furred = name not in ("lizard", "snake", "skink")
    if furred:
        # The locks on the body.
        lines, roots, share_of = kin["lock"].astype(np.float64), kin["lock_tri"], kin["lock_bary"].astype(np.float64)
        order = rng.permutation(len(lines))[:max(1, int(len(lines) * LOCKS * share))]
        corner = skin[roots[order]]
        face_up = unit(np.cross(corner[:, 1] - corner[:, 0], corner[:, 2] - corner[:, 0]))
        away = lines[order][:, -1] - lines[order][:, 0]
        face_up *= np.where((face_up * away).sum(1) < -0.3 * np.linalg.norm(away, axis=1), -1, 1)[:, None]
        wide = WIDTH * rng.uniform(0.75, 1.3, len(order)) * min(share ** -0.6, 4.5) * np.clip(kin["lock_len"][order] / 0.025, 0.6, 1.5)
        p, faces, uv, along, up = cards(lines[order], face_up, wide, share)
        out.add(p, faces, 1, np.repeat(roots[order], 8, 0), np.repeat(share_of[order], 8, 0), uv, np.repeat(kin["lock_uv"][order], 8, 0), "lock", along,
                np.repeat(look_up(coat, kin["lock_uv"][order]), 8, 0), up, place=np.repeat(np.where(lines[order][:, 0, 2] > c[2] - 0.11, PLACE["head"], 0.0), 8))
    # The tail, on the pawn's own tail bones, spread along it (even_tail); its root goes with the skin there.
    joints = kin["tail_bones"].astype(np.float64)
    ends = np.r_[0, np.cumsum(np.linalg.norm(np.diff(joints, axis=0), axis=1))]
    bones = len(joints) - 1

    def tail_weights(t):
        at = np.clip(np.interp(np.asarray(t) * float(kin["tail_len"]), ends, np.arange(bones + 1)) - 0.5, 0, bones - 1)
        low = np.minimum(at.astype(int), bones - 2)
        f = at - low
        return [[(f"tail_{a + 1:02d}", 1 - b), (f"tail_{a + 2:02d}", b)] for a, b in zip(low, f)]

    def tail_colour(t):
        # Rings and a dark tip on a panther, dark hairs and tip on a wolf, a darker band and then the tip's own colour on a fox
        # (all four masks full: KinMaterials.h's tip()).
        t = np.asarray(t)
        if name == "fox":
            end = (t > 0.80).astype(float)
            dark = 0.10 + 0.25 * np.exp(-((t - 0.72) / 0.07) ** 2) + 0.12 * np.exp(-((t - 0.12) / 0.05) ** 2)
            return np.c_[np.maximum(dark, end), end, end, end]
        ring = np.clip((np.sin(t * 2 * np.pi * 9.5) - 0.1) * 5, 0, 1) * np.clip((t - 0.12) * 8, 0, 1)
        tip = np.clip((t - 0.93) * 25, 0, 1)
        return np.c_[np.full(len(t), 0.25), np.zeros(len(t)), np.zeros(len(t)), tip] if brush else np.c_[np.maximum(ring, tip), np.zeros(len(t)), np.zeros(len(t)), np.zeros(len(t))]

    brush = name != "panther"    # long hair, not a cat's short fur
    seat, one = point(joints[:1])
    t = kin["tail_t"].astype(np.float64)
    if furred:
        strand, tone = np.c_[np.arange(len(t)) % 14 / 7, t * float(kin["tail_len"]) / HAIR_TILE], tail_colour(t)
    else:
        strand, tone = kin["tail_uv"], kin["tail_c"]
    out.add(kin["tail"], kin["tail_f"], 0, seat, one, strand, NOWHERE, "coat", t, tone, bones=tail_weights(t), place="tail", cell=coarse * 1.5)
    if not furred:
        horn(out, kin, tail_weights, share)
        frill(out, kin, share)
        mouth(out, kin, point, head_only, c, share, name)
        claws(out, kin, skin, share, coarse)
        return out
    lines = kin["tail_lock"].astype(np.float64)
    order = rng.permutation(len(lines))[:max(1, int(len(lines) * (0.5 if not brush else 0.62) * share))]
    corners = kin["tail_lock_tri"][order]
    middle = np.stack([np.interp(np.minimum(t[corners].mean(1) * float(kin["tail_len"]), ends[-1]), ends, joints[:, a]) for a in range(3)], 1)
    face_up = unit(lines[order][:, 0] - middle)
    tl = t[corners].mean(1)
    p, faces, uv, along, up = cards(lines[order], face_up, WIDTH * (1.6 if brush else 0.95) * rng.uniform(0.8, 1.3, len(order)) * min(share ** -0.6, 4.0), share)
    out.add(p, faces, 1, seat, one, uv, NOWHERE, "lock", along, np.repeat(tail_colour(tl + (rng.normal(0, 0.03, len(tl)) if name == "fox" else 0)), 8, 0), up,
            bones=[w for w in tail_weights(tl) for _ in range(8)], place="tail")
    # Ears: each goes as one with the skin under it.
    ear = kin["ear"].astype(np.float64)
    skull = Skull(body, kin, skin)
    solid_skin = np.setdiff1d(np.nonzero((skin[:, 2] > c[2] - 0.05))[0], kin["hole"])      # the head's skin round the openings

    def coat_near(q):
        i, _ = match(q, skin[solid_skin])
        i = solid_skin[i]
        return i, smooth_coat[i]

    # The coat round each skin point, not the one hair there: a leopard's spot would spread over all that is nearest to it.
    ring = [(x * a, y * a) for a in (0.0025, 0.005, 0.0075) for x, y in ((1, 0), (-1, 0), (0, 1), (0, -1), (0.7, 0.7), (-0.7, 0.7), (0.7, -0.7), (-0.7, -0.7))]
    smooth_coat = np.mean([look_up(coat, body.uv + np.array(o)) for o in [(0, 0)] + ring], 0)

    for side in (1, -1):
        mine = np.nonzero(ear[:, 0] * side > 0)[0]
        back = np.full(len(ear), -1)
        back[mine] = np.arange(len(mine))
        # The rows with which ears.py lays the front lip on the skull are left out: the foot below takes their place.
        rolled = 2 * EAR_ROWS * EAR_ACROSS + (EAR_LOW + 1) * EAR_LIP
        quads = [q for q in (back[f] for f in kin["ear_f"] if back[f].min() >= 0) if q.max() < rolled]
        # The skin round its foot, not the points that went down behind the canal (they move with the head's shape as no ear does).
        foot = ear[mine][(kin["ear_out"][mine] > 0.5) & (kin["ear_v"][mine] < 0.25)]
        root = np.setdiff1d(np.unique(point(foot)[0]), kin["hole"])
        rng_root = rng.choice(root, 3) if len(root) >= 3 else np.repeat(root[:1], 3)
        inside = (1 - kin["ear_out"][mine]) * (1 + kin["ear_canal"][mine])     # past 1: how deep in the canal
        base = foot.mean(0)

        def flat(q, turn=np.radians(-62)):
            """Under a hat the ears lie back against the skull."""
            v = (q - base) * 0.85
            return base + np.c_[v[:, 0], v[:, 1] * np.cos(turn) - v[:, 2] * np.sin(turn), v[:, 1] * np.sin(turn) + v[:, 2] * np.cos(turn)] - q

        def leant(q, own=1.0):
            """Laid back as an animal does it by itself: turned back and a little out to its side, not shrunk. It bends over its lower
            half; the foot stays in the skull's coat, or its front edge would lift like a lid."""
            own = own * ease(0.12, 0.62, kin["ear_v"][mine][match(q, ear[mine])[0]])[:, None]
            a, b = np.radians(-50), np.radians(26) * side
            v = q - base
            v = np.c_[v[:, 0], v[:, 1] * np.cos(a) - v[:, 2] * np.sin(a), v[:, 1] * np.sin(a) + v[:, 2] * np.cos(a)]
            v = np.c_[v[:, 0] * np.cos(b) + v[:, 2] * np.sin(b), v[:, 1], v[:, 2] * np.cos(b) - v[:, 0] * np.sin(b)]
            return (base + v - q) * own

        def larger(q, own=1.0):
            return (q - base) * (EAR_SIZE * own * ease(0.02, 0.45, kin["ear_v"][mine][match(q, ear[mine])[0]])[:, None])

        def spread(q, own=1.0):
            """Leaning out to its side over its lower half; the foot stays in the skull's coat."""
            own = own * ease(0.10, 0.60, kin["ear_v"][mine][match(q, ear[mine])[0]])[:, None]
            b = np.radians(EAR_SPREAD) * side
            v = q - base
            return (np.c_[v[:, 0] * np.cos(b) + v[:, 2] * np.sin(b), v[:, 1], v[:, 2] * np.cos(b) - v[:, 0] * np.sin(b)] - v) * own

        def moods(q, own=1.0):
            return {"KinEarSize": larger(q, own), "KinEarSpread": spread(q, own), "KinEarsFlat": flat(q) * own, "KinEarBackL" if side > 0 else "KinEarBackR": leant(q, own)}

        v = kin["ear_v"][mine]
        # The fur goes round the cup's edge and a little way in.
        edge = np.maximum(ease(0.78, 0.94, np.abs(kin["ear_a"][mine])), ease(0.9, 0.97, v)) * (1 - ease(0.1, 0.4, kin["ear_canal"][mine]))
        inside = inside * (1 - edge)
        furred = np.maximum(kin["ear_out"][mine], edge)
        # A fox's are black behind.
        dark = 0.5 + (0.5 * ease(0.35, 0.75, v) if name == "fox" else 0)
        pale = 0.0
        if name == "panther":       # black behind with a pale spot, as a leopard's
            pale = kin["ear_out"][mine] * 0.7 * np.exp(-((v - 0.62) / 0.13) ** 2 - ((kin["ear_a"][mine] + 0.05) / 0.34) ** 2)
            dark = 0.2 + 0.8 * ease(0.30, 0.62, v + 0.05 * np.sin(kin["ear_a"][mine] * 9)) * (1 - 0.8 * ease(0.1, 0.7, pale))
        colour = np.c_[dark * np.ones(len(mine)), np.zeros(len(mine)), pale * np.ones(len(mine)), furred * np.clip(0.8 * v, 0, 1)]
        # Low down an ear has the colours of the coat it stands in.
        colour += (coat_near(ear[mine])[1] - colour) * (furred * (1 - ease(0.30, 0.55, v)))[:, None]
        out.add(ear[mine], quads, 0, rng_root, 1 / 3, np.c_[kin["ear_a"][mine] * 1.8, v * float(np.ptp(ear[mine][:, 2])) / HAIR_TILE], NOWHERE, "ear", inside, colour, bones=head_only(len(mine)), place="head", extra=moods(ear[mine]), cell=coarse)
        # Its foot on the skull, in the coat's own colours, and the skull's fur running up on to it.
        grid, shape, own = collar(skull, ear[mine])
        rows, columns = grid.shape[:2]
        q, qn, w = grid.reshape(-1, 3), shape.reshape(-1, 3), np.repeat(own, columns)
        i, tone = coat_near(q)
        seat3 = np.c_[i, np.repeat(rng_root[None, :2], len(q), 0)]
        shares = np.c_[w, (1 - w) / 2, (1 - w) / 2]
        faces = [(k * columns + j, k * columns + j + 1, (k + 1) * columns + j + 1, (k + 1) * columns + j) for k in range(rows - 1) for j in range(columns - 1)]
        k0, j0 = 2, columns // 3
        a, b, d = grid[k0, j0], grid[k0, j0 + 1], grid[k0 + 1, j0]
        if np.cross(b - a, d - a) @ shape[k0, j0] < 0:
            faces = [f[::-1] for f in faces]
        round_ = np.r_[0, np.cumsum(np.linalg.norm(np.diff(grid[3], axis=0), axis=1))]
        out_ = np.cumsum(np.r_[0, np.linalg.norm(np.diff(grid, axis=0), axis=2).mean(1)])
        out.add(q, faces, 0, seat3, shares, np.c_[np.tile(round_, rows), -np.repeat(out_, columns)] / HAIR_TILE, NOWHERE, "coat", 0.0, tone, qn, bones=head_only(len(q)), place="head",
                extra=moods(q, (1 - w)[:, None]), cell=coarse)
        count = max(1, int(EAR_FOOT_LOCKS * share))
        r_, c_ = rng.uniform(1.6, rows - 1.02, count), rng.uniform(0, columns - 1.001, count)
        kr, kc = r_.astype(int), c_.astype(int)
        fr, fc = (r_ - kr)[:, None], (c_ - kc)[:, None]
        at = lambda g: (g[kr, kc] * (1 - fc) + g[kr, kc + 1] * fc) * (1 - fr) + (g[kr + 1, kc] * (1 - fc) + g[kr + 1, kc + 1] * fc) * fr  # noqa: E731
        start, n_, w_ = at(grid), unit(at(shape)), np.interp(r_, np.arange(rows), own)
        climb = unit(grid[1][kc] - grid[-1][kc])
        lay = unit(climb * 0.8 + np.array([0, 0.55, -0.1]) + rng.normal(0, 0.16, (count, 3)))
        lay = unit(lay - (lay * n_).sum(1)[:, None] * n_)
        long = rng.uniform(0.009, 0.015, count) * np.interp(r_, [1.6, 3], [0.7, 1])
        s_ = np.linspace(0, 1, 5)[None, :, None]
        lines = start[:, None] + lay[:, None] * s_ * long[:, None, None] + n_[:, None] * (0.0004 + 0.0022 * np.sin(s_ * np.pi * 0.62))
        i, tone = coat_near(start)
        p, faces, uv, along, up = cards(lines, n_, WIDTH * 0.55 * rng.uniform(0.8, 1.2, count) * min(share ** -0.6, 4.0), share)
        w8 = np.repeat(w_, 8)
        out.add(p, faces, 1, np.repeat(np.c_[i, np.repeat(rng_root[None, :2], count, 0)], 8, 0), np.c_[w8, (1 - w8) / 2, (1 - w8) / 2], uv, np.repeat(body.uv[i], 8, 0), "lock", 0.75 + 0.25 * along, np.repeat(tone, 8, 0), up,
                bones=head_only(len(p)), place="head", extra=moods(p, (1 - w8)[:, None]))
        lines = kin["ear_lock"].astype(np.float64)
        pick = np.nonzero(lines[:, 0, 0] * side > 0)[0]
        pick = rng.permutation(pick)[:max(1, int(len(pick) * share * 0.8))]
        middle = ear[mine].mean(0)
        p, faces, uv, along, up = cards(lines[pick], unit(lines[pick][:, 0] - middle + np.array([0, -0.01, 0])), WIDTH * 0.6 * rng.uniform(0.8, 1.2, len(pick)) * min(share ** -0.6, 4.0), share)
        wisp = np.repeat(kin["ear_lock_wisp"][pick], 8)
        n0 = len(out.uv)
        # Short ones on the back have the colour of the ear they stand on.
        tone = np.repeat(colour[match(lines[pick][:, 0], ear[mine])[0]], 8, 0)
        tone = np.where(wisp[:, None] > 0.5, np.array([0.4, 0, 1, 0]), tone)
        out.add(p, faces, 1, rng_root, 1 / 3, uv, NOWHERE, "lock", along, tone, up, bones=head_only(len(p)), place="head", extra=moods(p))
        out.uv[n0][:, 4] = np.where(wisp > 0.5, KIND["wisp"], KIND["lock"]) + PLACE["head"]
    mouth(out, kin, point, head_only, c, share, name)
    claws(out, kin, skin, share, coarse)
    if share > LODS[2]:
        lines = kin["whiskers"].astype(np.float64)
        tri, one = point(lines[:, 0])
        n, m = lines.shape[:2]
        along = unit(np.gradient(lines, axis=1))
        side = unit(np.cross(along, np.array([0, -0.5, 1.0])))
        half = 0.00035 * np.linspace(1, 0.25, m)[None, :, None]
        p = np.stack([lines - side * half, lines + side * half], 2).reshape(-1, 3)
        faces = [(2 * m * k + 2 * i, 2 * m * k + 2 * i + 1, 2 * m * k + 2 * i + 3, 2 * m * k + 2 * i + 2) for k in range(n) for i in range(m - 1)]
        out.add(p, faces, 0, np.repeat(tri, 2 * m, 0), 1 / 3, (0.5, 0.5), NOWHERE, "whisker", 0.5, (1, 1, 1, 1), np.repeat(unit(lines[:, 0] - c), 2 * m, 0), place="head")
    return out


def write(body, kin, pieces, name, path, looks=(), slots=("KinSolid", "KinFur")):
    """The mesh on the body's skeleton with the body's own morphs, as FBX in centimetres. `looks` are the kin's own among them that
    everything goes along with (the sliders of its face)."""
    d = pieces.joined()
    n = pieces.n
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata((d["p"] * 100).tolist(), [], [f for _, f in pieces.faces])
    for slot in slots:
        mesh.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))
    mesh.polygons.foreach_set("material_index", np.array([s for s, _ in pieces.faces], dtype=np.int32))
    mesh.polygons.foreach_set("use_smooth", np.ones(len(mesh.polygons), dtype=bool))
    corner = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get("vertex_index", corner)
    for k, layer in enumerate(("Strands", "Skin", "What")):
        mesh.uv_layers.new(name=layer).data.foreach_set("uv", d["uv"][corner, 2 * k:2 * k + 2].astype(np.float32).ravel())
    colour = mesh.color_attributes.new(name="Coat", type="BYTE_COLOR", domain="CORNER")
    colour.data.foreach_set("color", np.clip(d["colour"][corner], 0, 1).astype(np.float32).ravel())
    # Solid parts are lit by their own shape, locks by the coat under them.
    own = np.empty(n * 3, dtype=np.float32)
    mesh.vertices.foreach_get("normal", own)
    given = np.linalg.norm(d["normal"], axis=1) > 0.5
    normal = np.where(given[:, None], d["normal"], own.reshape(-1, 3))
    mesh.normals_split_custom_set_from_vertices(normal.tolist())
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    # Skin weights: the root skin's, or the piece's own bones.
    given_bones = [b for part in pieces.bones for b in part]
    follow = np.array([b is None for b in given_bones])
    weights = (body.weights[d["tri"]] * d["bary"][..., None]).sum(1)
    weights[~follow] = 0
    groups = list(body.groups)
    for i, own_bones in enumerate(given_bones):
        for bone, w in own_bones or ():
            if bone not in groups:
                groups.append(bone)
                weights = np.c_[weights, np.zeros(n)]
            weights[i, groups.index(bone)] += w
    weights[weights < 0.02] = 0
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-6)
    for k, bone in enumerate(groups):
        some = np.nonzero(weights[:, k] > 0)[0]
        if len(some):
            group = obj.vertex_groups.new(name=bone)
            for i in some:
                group.add([int(i)], float(weights[i, k]), "REPLACE")
    # Every slider and face unit moves a piece as it moves the skin it grows from; a face unit as it moves it on this head.
    obj.shape_key_add(name="Basis", from_mix=False)
    faces = set(kin["faces"].astype(str))
    made = 0
    extras = {k for e in pieces.extra for k in e}
    # A softer head than the animal's own (KinArt.h Muzzle): the parts go back with the skin they stand on.
    softer = np.zeros_like(body.co)
    softer[kin["KinHead_i"]] = -kin["KinHead_d"]
    body.keys["KinSofter"] = softer
    extras.add("KinSofter")
    inside = np.isin(np.round(d["uv"][:, 4] % 10), (KIND["mouth"], KIND["tongue"]))
    for key in list(body.keys) + sorted(extras - set(body.keys)):
        if key.startswith(("Kin", "Pubic", "Genital", "Labia")) and key not in extras and key not in looks:
            continue
        move = np.zeros_like(body.co) if key not in body.keys else body.keys[key].astype(np.float64)
        if key.startswith("Face_AK_") and key[8:] in faces:
            move = move.copy()
            move[kin["Face_" + key[8:] + "_i"]] += kin["Face_" + key[8:] + "_d"]
        full = (move[d["tri"]] * d["bary"][..., None]).sum(1)
        if key in extras:
            start = 0
            for part, own_move in zip(pieces.p, pieces.extra):
                if key in own_move:
                    full[start:start + len(part)] = own_move[key]
                start += len(part)
        if key.startswith("Face_") and key not in extras:
            full[inside] = 0    # a smile pulls the lips, not the teeth
        if np.abs(full).max() < (STILL_FACE if key.startswith("Face_") else STILL):
            continue
        block = obj.shape_key_add(name=key, from_mix=False)
        block.data.foreach_set("co", ((d["p"] + full) * 100).astype(np.float32).ravel())
        made += 1
    return obj, made


def even_tail(rig, kin):
    """Puts the seven tail bones evenly along this kin's own tail. The body's end at 0.8 m, and what is longer hung on the last one: up to
    60 cm of a snake's tail in one stiff piece. The game takes the joints from this mesh (FMakeHumanTailNode::Bind)."""
    t = kin["tail_t"].astype(np.float64)
    at = np.unique(t)
    line = np.array([kin["tail"][t == x].astype(np.float64).mean(0) for x in at])
    bones = len(kin["tail_bones"]) - 1
    joints = np.stack([np.interp(np.linspace(0, 1, bones + 1), at, line[:, a]) for a in range(3)], 1)
    joints[0] = kin["tail_bones"][0]
    kin["tail_bones"] = joints
    kin["tail_len"] = np.linalg.norm(np.diff(joints, axis=0), axis=1).sum()
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    edit = rig.data.edit_bones
    names = [f"tail_{i + 1:02d}" for i in range(bones)]
    for name in names:
        edit[name].use_connect = False
    for i, name in enumerate(names):
        edit[name].head, edit[name].tail = (joints[i] * 100).tolist(), (joints[i + 1] * 100).tolist()
    bpy.ops.object.mode_set(mode="OBJECT")


def export(rig, obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    for o in (rig, obj):
        o.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, bake_anim=False,
                             mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP", embed_textures=False, axis_forward="-Y", axis_up="Z", colors_type="LINEAR")


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    # Blender on Windows reads and writes pictures only by their whole path (PC, 2026-12-29).
    source, raw, folder = (os.path.abspath(p) for p in args[:3])
    base = os.path.splitext(os.path.basename(source))[0]
    kins = args[3:] or [k for k in ("panther", "wolf", "fox", "lizard", "snake", "skink") if os.path.exists(os.path.join(raw, f"kin_{k}_{base}.npz"))]
    if not kins:
        raise SystemExit(f"kin: no kin_*_{base}.npz in {raw} (docs/design/kin.md)")
    os.makedirs(folder, exist_ok=True)
    body = Body(source)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    strands(os.path.join(folder, "KinStrands.png"))
    hairs(os.path.join(folder, "KinHairs.png"))
    scales(os.path.join(folder, "KinScales.png"))
    # The skeleton in centimetres at the identity, as the body's own export has it.
    rig = body.rig
    rig.data.transform(rig.matrix_world)
    rig.matrix_basis.identity()
    if body.scale == 1.0:
        rig.data.transform(np.diag([100.0, 100, 100, 1]).tolist())
    for name in kins:
        with np.load(os.path.join(raw, f"kin_{name}_{base}.npz")) as data:
            kin = {k: data[k] for k in data.files}
        if "ear" in kin:
            kin = both_ears(kin)
        even_tail(rig, kin)
        coat = picture(os.path.join(raw, f"T_Kin{name.capitalize()}Coat.png"))
        for level, share in enumerate(LODS):
            title = f"KinParts_{name}_{base}" + (f"_LOD{level}" if level else "")
            pieces = assemble(body, kin, coat, name, share)
            obj, morphs = write(body, kin, pieces, title, folder, tuple(mh_kin_faces.names(name).values()))
            obj.parent = rig
            obj.modifiers.new("Armature", "ARMATURE").object = rig
            export(rig, obj, os.path.join(folder, title + ".fbx"))
            print(f"kin: {title}: {pieces.n} points, {sum(len(f) - 2 for _, f in pieces.faces)} triangles, {morphs} morphs", flush=True)
            if "KIN_KEEP" not in os.environ:
                bpy.data.objects.remove(obj)
    if "KIN_KEEP" in os.environ:
        bpy.ops.wm.save_as_mainfile(filepath=os.environ["KIN_KEEP"])


if __name__ == "__main__":
    main()
