"""Puts the ornate emblem (emblem.py) on finished, painted pieces: armour, weapons, the shield and the city robot. No repainting.

python3 new_emblem.py <finished pieces folder> <emblem sheets folder> <out folder> <piece> [...]

The piece's own script is run again. relief.insignia() notes where every emblem stands and which points belong to the plain stand-in the
painter saw. In the finished .glb and its lighter copies the stand-in's triangles are taken out and the emblem is laid on the same surface;
its picture goes into the largest empty place of the piece's own paint sheets (also the damaged and burnt ones), so the piece keeps one
material. An emblem that was only painted on is painted over first with the plate beside it. Everything else in the files stays bit for bit.
"""
import glob
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "robots")]

TRIS = (2400, 700)     # the full piece and its first lighter copy, for an emblem 6 cm across or more; the two lightest get a plain outline
SHEET = {"free": "IS_Emblem", "medal": "IS_Medal", "cloth": "IS_EmblemCloth"}


def recipe(piece):
    """The script that makes a piece and what it is told (as in run_paint.sh)."""
    if piece.startswith("Cataphract_helmet") and piece != "Cataphract_helmet":
        return "legion", dict(IMP_SUIT="Cataphract", IMP_SET="helmet", IMP_HEAD=piece[17:])
    if re.match(r"(Guard|Cataphract|Breaker|Trooper|Assault|Gunner)_", piece):
        return "legion", dict(IMP_SUIT=piece.split("_")[0], IMP_SET=piece.split("_")[1])
    for mod, names in (("elite_arms", "CoilRifle PlasmaGun Pistol PowerSword TowerShield Hammer"), ("janissary_arms", "MachineGun Shotgun Cleaver"),
                       ("arsenal", "Carbine Saber SaberScabbard RotaryCannon"), ("warden", "warden")):
        if piece in names.split():
            return mod, dict(IMP_PIECE=piece)
    raise SystemExit(f"don't know how {piece} is made")


# ---- reading and writing .glb files without touching what is not ours ----
KIND = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


class Glb:
    def __init__(self, path):
        import numpy as np
        self.np = np
        raw = open(path, "rb").read()
        n = struct.unpack("<I", raw[12:16])[0]
        self.j = json.loads(raw[20:20 + n])
        blob = raw[28 + n:28 + n + struct.unpack("<I", raw[20 + n:24 + n])[0]]
        self.views = [blob[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]] for v in self.j["bufferViews"]]

    def get(self, i):
        a = self.j["accessors"][i]
        k = WIDE[a["type"]]
        assert "byteStride" not in self.j["bufferViews"][a["bufferView"]]
        return self.np.frombuffer(self.views[a["bufferView"]], KIND[a["componentType"]], a["count"] * k, a.get("byteOffset", 0)).reshape(-1, k)

    def put(self, i, x):
        """New contents for an accessor that has its view to itself."""
        np = self.np
        a = self.j["accessors"][i]
        assert sum(b.get("bufferView") == a["bufferView"] for b in self.j["accessors"]) == 1
        x = np.asarray(x)
        if a["type"] == "SCALAR":
            a["componentType"] = 5125 if x.max() > 65534 else 5123
        self.views[a["bufferView"]] = x.astype(KIND[a["componentType"]]).tobytes()
        a["count"] = len(x)
        a.pop("byteOffset", None)
        if "min" in a:
            f = x.astype(KIND[a["componentType"]]).reshape(len(x), -1)
            a["min"], a["max"] = [v.item() for v in f.min(0)], [v.item() for v in f.max(0)]

    def picture(self, tag):
        return next((im for im in self.j.get("images", []) if im.get("name", "").endswith("_" + tag)), None)

    def placed(self):
        """Every node with a mesh: (name, primitive, matrix from the mesh to the world, y up)."""
        np = self.np
        out = []

        def walk(i, m):
            n = self.j["nodes"][i]
            if "matrix" in n:
                k = np.array(n["matrix"], float).reshape(4, 4).T
            else:
                k = np.eye(4)
                x, y, z, w = n.get("rotation", (0, 0, 0, 1))
                k[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(n.get("scale", (1, 1, 1)))
                k[:3, 3] = n.get("translation", (0, 0, 0))
            k = m @ k
            if "mesh" in n:
                prims = self.j["meshes"][n["mesh"]]["primitives"]
                assert len(prims) == 1, n["name"]
                out.append((n.get("name", ""), prims[0], k))
            for c in n.get("children", []):
                walk(c, k)
        for i in self.j["scenes"][self.j.get("scene", 0)]["nodes"]:
            walk(i, np.eye(4))
        return out

    def save(self, path):
        at = 0
        for v, d in zip(self.j["bufferViews"], self.views):
            v["byteOffset"], v["byteLength"] = at, len(d)
            at += len(d) + (-len(d) % 4)
        self.j["buffers"][0]["byteLength"] = at
        head = json.dumps(self.j, separators=(",", ":")).encode()
        head += b" " * (-len(head) % 4)
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(head) + 8 + at))
            f.write(struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", at, b"BIN\0"))
            for d in self.views:
                f.write(d + b"\0" * (-len(d) % 4))


def islands(P, F):
    """A number for each triangle: which loose piece of the mesh it belongs to (points at one place count as one)."""
    import numpy as np
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    _, w = np.unique(np.round(P * 2e5).astype(np.int64), axis=0, return_inverse=True)
    f = w.ravel()[F]
    n = f.max() + 1
    e = np.concatenate([f[:, :2], f[:, 1:]])
    return connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)), directed=False)[1][f[:, 0]]


def spread(P, F, step=.0007):
    """Points all over a small mesh."""
    import numpy as np
    r = np.random.default_rng(1)
    a, b, c = P[F[:, 0]], P[F[:, 1]], P[F[:, 2]]
    s = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
    k = r.choice(len(F), int(min(60000, max(2000, s.sum() / step ** 2))), p=s / s.sum())
    u, v = r.random((2, len(k), 1))
    u, v = np.where(u + v > 1, 1 - u, u), np.where(u + v > 1, 1 - v, v)
    return np.concatenate([P, a[k] + (b - a)[k] * u + (c - a)[k] * v])


def places(piece):
    """Runs the piece's script. For every emblem: the parts it is on, the stand-in's points and triangles, and the emblem's shape at four levels
    of detail, all in the finished file's world (metres, y up)."""
    mod, env = recipe(piece)
    os.environ.update(env)
    os.environ.setdefault("IMP_BODY", "/mnt/project-files/v4wpke/guard-pose/Male.npz")
    import importlib
    import bpy  # noqa: F401  (first: bmesh comes with it)
    import numpy as np
    import kit
    import emblem
    import ornaments
    import relief
    from scipy.spatial import cKDTree
    out = []

    class Tray:
        def add(self, V, F, mat, tone, edge, smooth, uvs, nrm):
            self.got = (np.array(V), F, uvs, np.array(nrm))

    def shape(q):
        flip = np.diag([1, 1 if getattr(q["to"], "s", 1) > 0 else -1, 1, 1.0]) if hasattr(q["to"], "s") else np.eye(4)
        f, r = q["f"], q["r"]

        span = lambda dx, dy: np.linalg.norm(f(np.array(q["x"] + dx), np.array(q["y"] + dy)) - f(np.array(q["x"] - dx), np.array(q["y"] - dy))) / .004
        wide, tall_ = span(.002, 0), span(0, .002)                                      # some maps stretch one way: the emblem stays round

        def ground(x, y, f=f, q=q):
            x, y = np.array(x / wide + q["x"]), np.array(y / tall_ + q["y"])
            n = relief.normal(f, x, y)
            return relief.Vector(f(x, y) + n * q["lift"]), relief.Vector(n)
        shapes = []
        for t in TRIS + (0, 0):
            k = Tray()
            tall = max(q["h"] / r, .16) if q["kind"] != "cloth" else max(q["h"] / r, .05)
            if t:
                ornaments.orbit_star(k, r, min(tall, .24), q["kind"], int(t * min(1, max(.45, r / .03))), ground)
            else:
                X, F, U = emblem.plain(q["kind"], 24 if len(shapes) == 2 else 12)
                G = [ground(x * r, y * r) for x, y in X]
                k.add([p + n * r * tall * .5 for p, n in G], F, "", 0, 0, 0, [[U[i] for i in f] for f in F], [n for _, n in G])
            V, F, U, N = k.got
            V, N = V @ flip[:3, :3], N @ flip[:3, :3]
            c = [(face[::-1], uv[::-1]) if flip[1, 1] < 0 else (face, uv) for face, uv in zip(F, U)]
            uv = np.zeros((len(V), 2))
            T = []
            for face, w in c:
                for i, z in zip(face, w):
                    uv[i] = z
                T += [(face[0], face[i], face[i + 1]) for i in range(1, len(face) - 1)]
            shapes.append((V, np.array(T), uv, N))
        q.update(shapes=shapes, flip=flip)
        g = np.linspace(-2.3, 2.3, 421) * max(r, q["was"])
        X, Y = np.meshgrid(g / wide, g / tall_)
        f = q["under"]
        q["X"], q["Y"], q["ground"] = X.ravel() + q["x"], Y.ravel() + q["y"], (f(X + q["x"], Y + q["y"]) + relief.normal(f, X + q["x"], Y + q["y"]) * q["lift"]).reshape(-1, 3) @ flip[:3, :3]
    relief.ON_MARK[:] = [shape]
    M = importlib.import_module(mod).build()
    turn = np.array(kit.R("z", -90) @ kit.T(0, 0, M.lift))
    up = np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1.0]])
    for q in relief.MARKS:
        name = next((n for n, p in M.parts.items() if p is q["part"]), None)
        if name is None:                                                                # the script made it for another piece of the set
            continue
        assert np.allclose(np.array(relief.MIRROR), np.diag([1, -1, 1, 1]))
        bm = q["part"].bm
        bm.verts.ensure_lookup_table()
        bm.verts.index_update()
        a, b = q["old"]
        old = np.array([bm.verts[i].co for i in range(a, b)]).reshape(-1, 3)
        tri = []
        for v in range(a, b):
            for f in bm.verts[v].link_faces:
                i = [w.index for w in f.verts]
                if min(i) == v:
                    tri += [(i[0] - a, i[k] - a, i[k + 1] - a) for k in range(1, len(i) - 1)]
        shapes, r = q["shapes"], q["r"]
        on = [(name, np.eye(4))] + [(n, np.array(p.like[1])) for n, p in M.parts.items() if p.like and p.like[0] == name]
        for n, m in on:
            w = up @ turn @ m
            here = w @ np.array(q.get("moved", np.eye(4)))
            to = lambda X, h=here: X @ h[:3, :3].T + h[:3, 3]
            go = lambda X, w=w: X @ w[:3, :3].T + w[:3, 3]
            R = w[:3, :3]
            bad = np.linalg.det(R) < 0
            e = dict(part=n, kind=q["kind"], r=r, old=go(old), tri=np.array(tri, int).reshape(-1, 3), lods=[(to(V), F[:, ::-1] if bad else F, U, N @ R.T) for V, F, U, N in shapes])
            if len(old) and np.linalg.norm(go(old).mean(0) - e["lods"][0][0].mean(0)) > .5 * r:
                raise SystemExit(f"{piece} {n}: the stand-in was moved after it was drawn: {go(old).mean(0)}, {e['lods'][0][0].mean(0)}, r {r}")
            e["ground"] = go(q["ground"]) if "moved" not in q else to(q["ground"])
            if q["painted"]:
                from shapely import contains_xy
                from shapely.ops import unary_union
                e["ink"] = contains_xy(unary_union(q["paint"]).buffer(.0035), q["X"], q["Y"])
            else:                                                                       # the shade and dirt the painter put round the stand-in
                e["ink"] = cKDTree(spread(e["old"], e["tri"])).query(e["ground"])[0] < .004 + .13 * q["was"]
            out.append(e)
    return out


def used(g, N):
    """Which texels of the piece's sheets are in use."""
    import numpy as np
    from PIL import Image, ImageDraw
    im = Image.new("L", (N, N))
    d = ImageDraw.Draw(im)
    for _, p, _ in g.placed():
        uv, F = g.get(p["attributes"]["TEXCOORD_0"]), g.get(p["indices"]).reshape(-1, 3)
        for t in (uv[F] * N):
            d.polygon([tuple(x) for x in t], fill=255, outline=255)
    return np.asarray(im) > 0


def room(occ, ink, most):
    """The largest size (in texels) and place where the emblem's outline touches nothing in use: (size, x, y) of its square."""
    import numpy as np
    from PIL import Image
    from scipy import ndimage as nd
    from scipy.signal import fftconvolve
    N = occ.shape[0]
    best = None
    for s in np.unique(np.geomspace(most, 40, 26).astype(int))[::-1]:
        m = np.asarray(Image.fromarray(ink).resize((s, s), Image.BOX)) > 0
        m = nd.binary_dilation(np.pad(m, 2), iterations=2)
        hit = fftconvolve(occ.astype(np.float32), m[::-1, ::-1].astype(np.float32), mode="valid")
        y, x = np.unravel_index(np.argmin(hit), hit.shape)
        if hit[y, x] < .3:
            best = (int(s), int(x) + 2, int(y) + 2, m)
            break
    if not best:
        raise SystemExit("no room left in the paint sheet")
    s, x, y, m = best
    occ[y - 2:y - 2 + m.shape[0], x - 2:x - 2 + m.shape[1]] |= m
    return s, x, y, N


def lay(pic, kind, tag, at, sheets, worn, taken):
    """Pastes the emblem's own picture into a paint sheet of any size."""
    import numpy as np
    from PIL import Image
    from scipy import ndimage as nd
    s, x, y, N = at
    k = pic.size[0] / N
    a, b, z = round(x * k), round(y * k), max(8, round(s * k))
    if tag == "Emissive":
        im = Image.new("RGB", (z, z))
    else:
        im = Image.open(f"{sheets}/{SHEET[kind]}_{dict(BaseColor='col', ORM='orm', Normal='nor')[tag]}.jpg").convert("RGB").resize((z, z), Image.LANCZOS)
    v = np.asarray(im).astype(np.float32)
    if worn and tag == "BaseColor":
        n = np.asarray(Image.fromarray((np.random.default_rng(5).random((9, 9)) * 255).astype("uint8")).resize((z, z), Image.BICUBIC), np.float32)[..., None] / 255
        v = v * ((.45 + .5 * n) if worn == "Damaged" else (.10 + .16 * n))
    if worn and tag == "ORM":
        v[..., 1] = np.clip(v[..., 1] * .6 + 255 * (.30 if worn == "Damaged" else .38), 0, 255)
        v[..., 2] *= .85 if worn == "Damaged" else .35
    ink = np.asarray(Image.open(f"{sheets}/ink_{'medal' if kind == 'medal' else 'free'}.png").resize((z, z), Image.BOX)) > 0
    ink = nd.binary_dilation(ink, iterations=max(1, round(2 * k)))
    if tag == "Emissive":                                                               # a lamp's glow was spread over the empty places: none of it here
        t = np.asarray(Image.fromarray(taken).resize(pic.size, Image.BOX).convert("L"))[b:b + z, a:a + z] > 0
        ink = ~nd.binary_dilation(t, iterations=1)
    base = np.asarray(pic).copy()
    base[b:b + z, a:a + z][ink] = np.clip(v + .5, 0, 255).astype("uint8")[ink]
    return Image.fromarray(base)


def paint_over(g, marks, sheets):
    """What the stand-in left on the plate, its paint or its shade: those texels take what the same plate shows beside them (sheets: {name: picture})."""
    import numpy as np
    from scipy import ndimage as nd
    from scipy.spatial import cKDTree
    n = max(p.size[0] for p in sheets.values())
    arr = {k: np.asarray(p).copy() for k, p in sheets.items()}
    for e in marks:
        _, p, m = next(q for q in g.placed() if q[0] == e["part"])
        P = g.get(p["attributes"]["POSITION"]) @ m[:3, :3].T + m[:3, 3]
        uv, F = g.get(p["attributes"]["TEXCOORD_0"]) * n - .5, g.get(p["indices"]).reshape(-1, 3)
        tree = cKDTree(e["ground"])
        mid = P[F].mean(1)
        big = np.linalg.norm(P[F] - mid[:, None], axis=2).max(1)
        near = tree.query(mid)[0] < .0035 + big
        if len(e["old"]):
            near &= ~(cKDTree(e["old"]).query(P)[0] < 5e-5)[F].all(1)                    # not the stand-in itself
        X, Y, W = [], [], []
        for t, w in zip(uv[F[near]], P[F[near]]):
            a, b = np.floor(t.min(0)).astype(int), np.ceil(t.max(0)).astype(int) + 1
            x, y = np.meshgrid(np.arange(a[0], b[0]), np.arange(a[1], b[1]))
            d = np.linalg.det(np.stack([t[1] - t[0], t[2] - t[0]]))
            if abs(d) < 1e-9:
                continue
            u = ((x - t[0, 0]) * (t[2, 1] - t[0, 1]) - (y - t[0, 1]) * (t[2, 0] - t[0, 0])) / d
            v = ((y - t[0, 1]) * (t[1, 0] - t[0, 0]) - (x - t[0, 0]) * (t[1, 1] - t[0, 1])) / d
            k = (u > -.02) & (v > -.02) & (u + v < 1.02)
            X.append(x[k]); Y.append(y[k])
            W.append(w[0] + u[k][:, None] * (w[1] - w[0]) + v[k][:, None] * (w[2] - w[0]))
        if not X:
            print("   nothing to paint over on", e["part"], flush=True)
            continue
        X, Y, W = np.concatenate(X), np.concatenate(Y), np.concatenate(W)
        d, i = tree.query(W)
        top = d < .0035                                                                # on the plate's face, not its edge or back
        X, Y, W, ink = X[top], Y[top], W[top], e["ink"][i[top]]
        if not ink.any() or ink.all():
            print("   nothing to paint over on", e["part"], flush=True)
            continue
        src = cKDTree(W[~ink])
        mid = W[ink].mean(0)
        # the tone comes softly from the clean plate all round; the grain from the clean texel as far beyond the edge as this one is inside it
        clean, hole3 = W[~ink], W[ink]
        edge = clean[src.query(hole3)[1]]
        _, j = src.query(edge + (edge - hole3))
        base = next(a for k, a in arr.items() if k.endswith("BaseColor")).astype(np.float32)
        k = base.shape[0] / n
        col = base[(Y[~ink] * k).astype(int).clip(0, base.shape[0] - 1), (X[~ink] * k).astype(int).clip(0, base.shape[0] - 1)]
        same = np.flatnonzero(np.abs(col - np.median(col[src.query(hole3)[1]], 0)).max(1) < 50)      # not the trim or the rivets beside it
        pick = np.random.default_rng(2).permutation(same if len(same) > 500 else len(clean))[:20000]
        far, near_ = cKDTree(clean[pick]).query(hole3, k=48)
        w = 1 / (far + .002) ** 2
        w /= w.sum(1, keepdims=True)
        for name, a in arr.items():
            k = a.shape[0] / n
            q = lambda t, k=k: np.clip((t * k).astype(int), 0, a.shape[0] - 1)
            f32 = a.astype(np.float32)
            soft = np.stack([nd.gaussian_filter(f32[..., c], 5 * k) for c in range(3)], -1)
            here = (q(Y[~ink]), q(X[~ink]))
            tone = (f32[here][pick][near_] * w[..., None]).sum(1)
            grain = (f32 - soft)[here][j]
            grain[np.abs(grain).max(1) > 30] = 0                                        # a seam or a chip's edge is no grain
            a[q(Y[ink]), q(X[ink])] = np.clip(tone + grain + .5, 0, 255).astype("uint8")
        print("   painted over", e["part"], int(ink.sum()), "texels", np.round(mid, 3), flush=True)
    from PIL import Image
    return {k: Image.fromarray(a) for k, a in arr.items()}


def one(src, sheets, dst, piece):
    import numpy as np
    from PIL import Image
    from scipy.spatial import cKDTree
    f, out = os.path.join(src, piece), os.path.join(dst, piece)
    info = json.load(open(os.path.join(f, "parts.json")))
    if info.get("emblem"):
        print("ALREADY", piece)
        return
    E = places(piece)
    if not E:
        print("NONE", piece)
        return
    os.makedirs(out, exist_ok=True)
    name = [x for x in os.listdir(f) if x.endswith(".glb") and "_LOD" not in x][0][:-4]
    full = Glb(f"{f}/{name}.glb")
    pics = {}
    for tag in ("BaseColor", "ORM", "Normal", "Emissive"):
        if full.picture(tag):
            pics[tag] = Image.open(io.BytesIO(full.views[full.picture(tag)["bufferView"]])).convert("RGB")
    for p in glob.glob(f"{f}/T_*_*.png"):
        t = re.search(r"_(BaseColor|ORM|Normal|Emissive)(_Damaged|_Burnt)?\.png$", p)
        pics["file:" + os.path.basename(p)] = Image.open(p).convert("RGB")
        assert t, p
    N = pics["BaseColor"].size[0]
    if E:
        pics.update(paint_over(full, E, {k: v for k, v in pics.items() if "Emissive" not in k and "_Burnt" not in k}))
    occ = used(full, N)
    taken = occ.copy()
    at = {}
    for kind in sorted({e["kind"] for e in E}, key=lambda k: -max(e["r"] for e in E if e["kind"] == k)):
        ink = np.asarray(Image.open(f"{sheets}/ink_{'medal' if kind == 'medal' else 'free'}.png"))
        r = max(e["r"] for e in E if e["kind"] == kind)
        at[kind] = room(occ, ink, min(N * .45, r * 3.6 / .00025))
        # the sheet has the emblem's square; its texture places run 0..1 over it from the bottom left
    for key, im in pics.items():
        m = re.search(r"(BaseColor|ORM|Normal|Emissive)(?:_(Damaged|Burnt))?(?:\.png)?$", key)
        for kind, a in at.items():
            im = lay(im, kind, m.group(1), a, sheets, m.group(2) or "", taken)
        pics[key] = im
    said = []
    for level, ending in enumerate(("", "_LOD1", "_LOD2", "_LOD3")):
        path = f"{f}/{name}{ending}.glb"
        if not os.path.exists(path):
            continue
        g = Glb(path)
        gone = more = 0
        nodes = {n: (p, m) for n, p, m in g.placed()}
        for part in sorted({e["part"] for e in E}):
            p, m = nodes[part]
            here = [e for e in E if e["part"] == part]
            A = {k: g.get(i) for k, i in p["attributes"].items()}
            F = g.get(p["indices"]).reshape(-1, 3).astype(np.int64)
            P = A["POSITION"].astype(float) @ m[:3, :3].T + m[:3, 3]
            cut = np.zeros(len(F), bool)
            for e in here:
                if not len(e["old"]):
                    continue
                if level == 0:
                    near = cKDTree(e["old"]).query(P, distance_upper_bound=5e-5)[0] < 5e-5
                    k = near[F].all(1)
                    want = len(e["tri"])
                    if not .97 * want <= k.sum() <= 1.03 * want:
                        raise SystemExit(f"{piece} {part}: {k.sum()} triangles found, {want} expected")
                else:
                    c = islands(P, F)
                    far = (0, .0022, .0035, .006)[level]
                    near = cKDTree(spread(e["old"], e["tri"])).query(P, distance_upper_bound=far)[0] < far
                    ok = near[F].all(1)
                    k = np.bincount(c, ok) >= .999 * np.bincount(c)
                    k = k[c]
                cut |= k
            keep = np.unique(F[~cut])
            new = np.full(len(P), -1)
            new[keep] = np.arange(len(keep))
            V = {k: [a[keep]] for k, a in A.items()}
            T = [new[F[~cut]]]
            at0 = len(keep)
            back = np.linalg.inv(m)
            for e in here:
                X, tri, uv, nn = e["lods"][level]
                s, x, y, n = at[e["kind"]]
                V["POSITION"].append(X @ back[:3, :3].T + back[:3, 3])
                q = nn @ m[:3, :3]
                V["NORMAL"].append(q / np.linalg.norm(q, axis=1, keepdims=True))
                V["TEXCOORD_0"].append(np.c_[(x + uv[:, 0] * s) / n, (y + (1 - uv[:, 1]) * s) / n])
                assert set(V) <= {"POSITION", "NORMAL", "TEXCOORD_0"}, set(V)
                T.append(tri + at0)
                at0 += len(X)
                more += len(tri)
            gone += int(cut.sum())
            for k, i in p["attributes"].items():
                g.put(i, np.concatenate(V[k]))
            g.put(p["indices"], np.concatenate(T).reshape(-1, 1))
        for tag in ("BaseColor", "ORM", "Normal", "Emissive"):
            im = g.picture(tag)
            if im:
                b = io.BytesIO()
                pics[tag].save(b, "PNG", compress_level=6)
                g.views[im["bufferView"]] = b.getvalue()
        g.save(f"{out}/{name}{ending}.glb")
        said.append((gone, more))
    for key, im in pics.items():
        if key.startswith("file:"):
            im.save(f"{out}/{key[5:]}", compress_level=6)
    info["emblem"] = {k: [a[0], a[1], a[2], a[3]] for k, a in at.items()}
    json.dump(info, open(f"{out}/parts.json", "w"), indent=1)
    print("DONE", piece, "emblems", [(e["part"], e["kind"], e["r"]) for e in E], "sheet", {k: a[0] for k, a in at.items()}, "of", N, "triangles out/in", said, flush=True)


def inks(sheets):
    """The two outlines as small masks beside the sheets."""
    import emblem
    from PIL import Image
    for kind in ("free", "medal"):
        p = f"{sheets}/ink_{kind}.png"
        if not os.path.exists(p):
            h, _ = emblem.draw(1024, kind)
            Image.fromarray(((h > -.6) * 255).astype("uint8")).save(p)


def main():
    src, sheets, dst, *pieces = sys.argv[1:]
    if len(pieces) == 1:
        return one(src, sheets, dst, pieces[0])
    inks(sheets)
    bad = []
    jobs = []
    while pieces or jobs:                                                               # every piece in its own Python: the scripts read their orders once
        while pieces and len(jobs) < int(os.environ.get("JOBS", "3")):
            p = pieces.pop(0)
            jobs.append((p, subprocess.Popen([sys.executable, os.path.abspath(__file__), src, sheets, dst, p])))
        p, r = jobs.pop(0)
        if r.wait():
            bad.append(p)
            shutil.rmtree(os.path.join(dst, p), ignore_errors=True)
    print("ALL DONE, wrong:", bad or "none")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
