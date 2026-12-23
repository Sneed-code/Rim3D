"""Makes what a kin wears on the pawn's own body (docs/design/kin.md): ears, teeth, claws, whiskers, tail and locks of fur, one mesh
per kin and body, on the body's own skeleton. Run in Blender after the bodies are built:

    blender -b --python tools/kin/build_parts.py -- <CreatorX.fbx> <raw folder> <out folder> [kin ...]

Reads <raw folder>/kin_<kin>_<body>.npz (tools/kin/shapes.py and parts.py) and writes KinParts_<kin>_<body>.fbx with _LOD1..3 and
KinStrands.png, KinHairs.png. Nothing is fitted by hand: every point knows the bit of skin it grows from, and takes that skin's weights and its
move under every slider and face unit, so a changed body changes the parts with it.

UV0 the strands on a lock; UV1 the root's place on the skin sheet (the coat's own spots there); UV2 what it is (KIND) and how far
along; vertex colour the coat's masks as in T_Kin<Kin>Coat (teeth and tongue: their colour)."""
import os
import sys

import bpy
import numpy as np

KIND = {"coat": 0.0, "ear": 1.0, "claw": 2.0, "mouth": 3.0, "whisker": 4.0, "lock": 5.0, "wisp": 6.0, "tongue": 7.0}
# Added to the kind: where on the pawn a piece is, for what is worn over it (a closed helmet, gloves, boots, a bulky suit).
PLACE = {"body": 0.0, "head": 10.0, "tail": 20.0, "hands": 30.0, "feet": 40.0}
# Locks kept at each level of detail; the fewer, the wider.
LODS = (1.0, 0.42, 0.16, 0.05)
LOCKS = 1.0             # of the locks the shaping made
WIDTH = 0.0052          # of a lock, metres, at the first level
STILL = 0.0006          # metres: a slider that moves nothing further than this is left out
STILL_FACE = 0.0002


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


# Metres: how coarse the solid parts are at each level (0 as made).
COARSE = (0.0, 0.0, 0.006, 0.012)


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
    # The tail, on the pawn's own tail bones; its root goes with the skin there.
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
    out.add(kin["tail"], kin["tail_f"], 0, seat, one, np.c_[t, t], kin["lock_uv"][:1] * 0, "coat", t, tail_colour(t), bones=tail_weights(t), place="tail", cell=coarse * 1.5)
    lines = kin["tail_lock"].astype(np.float64)
    order = rng.permutation(len(lines))[:max(1, int(len(lines) * (0.5 if not brush else 0.62) * share))]
    corners = kin["tail_lock_tri"][order]
    middle = np.stack([np.interp(np.minimum(t[corners].mean(1) * float(kin["tail_len"]), ends[-1]), ends, joints[:, a]) for a in range(3)], 1)
    face_up = unit(lines[order][:, 0] - middle)
    tl = t[corners].mean(1)
    p, faces, uv, along, up = cards(lines[order], face_up, WIDTH * (1.6 if brush else 0.95) * rng.uniform(0.8, 1.3, len(order)) * min(share ** -0.6, 4.0), share)
    out.add(p, faces, 1, seat, one, uv, kin["lock_uv"][:1] * 0, "lock", along, np.repeat(tail_colour(tl + (rng.normal(0, 0.03, len(tl)) if name == "fox" else 0)), 8, 0), up,
            bones=[w for w in tail_weights(tl) for _ in range(8)], place="tail")
    # Ears: each goes as one with the skin under it.
    ear = kin["ear"].astype(np.float64)
    for side in (1, -1):
        mine = np.nonzero(ear[:, 0] * side > 0)[0]
        back = np.full(len(ear), -1)
        back[mine] = np.arange(len(mine))
        quads = [back[f] for f in kin["ear_f"] if back[f].min() >= 0]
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

        colour = np.c_[0.5 * np.ones(len(mine)), np.zeros(len(mine)), np.zeros(len(mine)), kin["ear_out"][mine] * np.clip(0.8 * kin["ear_v"][mine], 0, 1)]
        out.add(ear[mine], quads, 0, rng_root, 1 / 3, np.c_[kin["ear_a"][mine] * 0.5 + 0.5, kin["ear_v"][mine]], kin["lock_uv"][:1] * 0, "ear", inside, colour, bones=head_only(len(mine)), place="head", extra={"KinEarsFlat": flat(ear[mine])}, cell=coarse)
        lines = kin["ear_lock"].astype(np.float64)
        pick = np.nonzero(lines[:, 0, 0] * side > 0)[0]
        pick = rng.permutation(pick)[:max(1, int(len(pick) * share * 0.8))]
        middle = ear[mine].mean(0)
        p, faces, uv, along, up = cards(lines[pick], unit(lines[pick][:, 0] - middle + np.array([0, -0.01, 0])), WIDTH * 0.6 * rng.uniform(0.8, 1.2, len(pick)) * min(share ** -0.6, 4.0), share)
        wisp = np.repeat(kin["ear_lock_wisp"][pick], 8)
        n0 = len(out.uv)
        out.add(p, faces, 1, rng_root, 1 / 3, uv, kin["lock_uv"][:1] * 0, "lock", along, np.c_[0.4 * np.ones(len(p)), np.zeros(len(p)), wisp, np.zeros(len(p))], up, bones=head_only(len(p)), place="head", extra={"KinEarsFlat": flat(p)})
        out.uv[n0][:, 4] = np.where(wisp > 0.5, KIND["wisp"], KIND["lock"]) + PLACE["head"]
    # Teeth: the lower ones swing with the jaw.
    if share > LODS[2]:
        seat, one = point(kin["corner"] / 100 + c if np.abs(kin["corner"]).max() > 1 else kin["corner"] + c)
        teeth = kin["teeth"].astype(np.float64)
        out.add(teeth, kin["teeth_t"], 0, seat[:1], one[:1], (0.5, 0.5), kin["lock_uv"][:1] * 0, "mouth", 0.0, np.c_[kin["teeth_c"], np.ones(len(teeth))], bones=head_only(len(teeth)), place="head",
                extra={"Face_AK_jawOpen": kin["teeth_open"].astype(np.float64)})
        # The tongue: at rest on the floor of the mouth, and its poses as shapes of its own (tools/kin/tongue.py).
        tongue = kin["tongue"].astype(np.float64)
        quads = [tuple(f) for f in kin["tongue_f"]] + [tuple(f) for f in kin["tongue_ends"]]
        moves = {"KinTongue" + k: kin["tongue_" + k].astype(np.float64) for k in ("Reach", "Hang", "Up", "Side")}
        out.add(tongue, quads, 0, seat[:1], one[:1], np.c_[kin["tongue_x"], kin["tongue_t"]], kin["lock_uv"][:1] * 0, "tongue", kin["tongue_t"], np.c_[kin["tongue_c"], np.ones(len(tongue))],
                bones=head_only(len(tongue)), place="head", extra={"Face_AK_jawOpen": kin["tongue_open"].astype(np.float64), **moves})
    claw = kin["claw"].astype(np.float64)
    each = len(claw) // len(kin["claw_bone"])
    for k, bone in enumerate(kin["claw_bone"] if share > LODS[-1] else ()):
        q = claw[k * each:(k + 1) * each]
        quads = [np.asarray(f) - k * each for f in kin["claw_f"] if k * each <= f[0] < (k + 1) * each]
        i, near = match(q, skin)
        t = np.linspace(0, 1, each)
        out.add(q, quads, 0, np.repeat(int(i[near.argmin()]), 3), 1 / 3, np.c_[t, t], kin["lock_uv"][:1] * 0, "claw", t, (0.5, 0.5, 0.5, 1.0), bones=[[(str(bone), 1.0)]] * each,
                place="feet" if str(bone).startswith("ball") else "hands", cell=coarse * 0.6)
    if share > LODS[2]:
        lines = kin["whiskers"].astype(np.float64)
        tri, one = point(lines[:, 0])
        n, m = lines.shape[:2]
        along = unit(np.gradient(lines, axis=1))
        side = unit(np.cross(along, np.array([0, -0.5, 1.0])))
        half = 0.00035 * np.linspace(1, 0.25, m)[None, :, None]
        p = np.stack([lines - side * half, lines + side * half], 2).reshape(-1, 3)
        faces = [(2 * m * k + 2 * i, 2 * m * k + 2 * i + 1, 2 * m * k + 2 * i + 3, 2 * m * k + 2 * i + 2) for k in range(n) for i in range(m - 1)]
        out.add(p, faces, 0, np.repeat(tri, 2 * m, 0), 1 / 3, (0.5, 0.5), kin["lock_uv"][:1] * 0, "whisker", 0.5, (1, 1, 1, 1), np.repeat(unit(lines[:, 0] - c), 2 * m, 0), place="head")
    return out


def write(body, kin, pieces, name, path):
    """The mesh on the body's skeleton with the body's own morphs, as FBX in centimetres."""
    d = pieces.joined()
    n = pieces.n
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata((d["p"] * 100).tolist(), [], [f for _, f in pieces.faces])
    for slot in ("KinSolid", "KinFur"):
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
        if key.startswith(("Kin", "Pubic", "Genital", "Labia")) and key not in extras:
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


def export(rig, obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    for o in (rig, obj):
        o.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_scale_options="FBX_SCALE_NONE", add_leaf_bones=False, bake_anim=False,
                             mesh_smooth_type="FACE", use_armature_deform_only=True, path_mode="STRIP", embed_textures=False, axis_forward="-Y", axis_up="Z", colors_type="LINEAR")


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    source, raw, folder = args[:3]
    base = os.path.splitext(os.path.basename(source))[0]
    kins = args[3:] or [k for k in ("panther", "wolf", "fox") if os.path.exists(os.path.join(raw, f"kin_{k}_{base}.npz"))]
    if not kins:
        raise SystemExit(f"kin: no kin_*_{base}.npz in {raw} (docs/design/kin.md)")
    os.makedirs(folder, exist_ok=True)
    body = Body(source)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    strands(os.path.join(folder, "KinStrands.png"))
    hairs(os.path.join(folder, "KinHairs.png"))
    # The skeleton in centimetres at the identity, as the body's own export has it.
    rig = body.rig
    rig.data.transform(rig.matrix_world)
    rig.matrix_basis.identity()
    if body.scale == 1.0:
        rig.data.transform(np.diag([100.0, 100, 100, 1]).tolist())
    for name in kins:
        with np.load(os.path.join(raw, f"kin_{name}_{base}.npz")) as data:
            kin = both_ears({k: data[k] for k in data.files})
        coat = picture(os.path.join(raw, f"T_Kin{name.capitalize()}Coat.png"))
        for level, share in enumerate(LODS):
            title = f"KinParts_{name}_{base}" + (f"_LOD{level}" if level else "")
            pieces = assemble(body, kin, coat, name, share)
            obj, morphs = write(body, kin, pieces, title, folder)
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
