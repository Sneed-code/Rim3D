"""A monster's own finished body, drawn fast by a processor alone (quick.cpp), to look every frame over and for films without a graphics card.

  quick.py turn <who> <folder> <out.jpg> [clip:second,...]      the body from four sides, close up, and in those moments of its movements
  quick.py film <who> <folder> <out folder> [picture,picture,...]   runs up, strikes, cries, dies and comes apart: pictures and Sounds.json
                                                                (film_hard.py sound puts films together)
  quick.py crowd <who> <folder,folder,...> <out.jpg> [clip:second] [how many]     that many of them side by side, each as its own number makes it (vary, marks)
QUICK, BREAKUP (environment): quick.cpp and breakup.cpp, built. SCANS: see show.py. MAN: a person for size, made once by quick_man.py."""
import json
import math
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../party_line"]

Image.MAX_IMAGE_PIXELS = None
QUICK, BREAKUP = os.environ.get("QUICK", "/root/work/simlib/quick"), os.environ.get("BREAKUP", "/root/work/simlib/breakup")
SCANS, MAN = os.environ.get("SCANS", "/root/work/scans"), os.environ.get("MAN", "/root/work/man")
FPS = 24
TALL = {"Tor": 3.1, "Firebox": 3.0, "Hogshead": 2.9, "Slip": 2.5, "Gutterfiend": 2.6, "OldGrowth": 6.1, "Slagheart": 2.8, "Calving": 3.1, "Fulgurite": 3.0,
        "Huntsman": 4.4, "Widow": 4.2, "Pale": 5.0, "MimicChest": 2.6, "MimicCrate": 2.6, "SlimeCube": 3.0, "SlimeOoze": 3.0, "SlimeTar": 3.0, "Mindleech": 2.2, "MindElder": 2.3, "MindHusk": 2.2}      # (what is wider than high: by its width)
STUFF = {"Tor": "stone", "Firebox": "iron", "Hogshead": "cask", "Slip": "clay", "Gutterfiend": "statue", "Slagheart": "slag", "Calving": "ice", "Fulgurite": "glass"}
RAW = {"Firebox": "rusty_metal_02", "Hogshead": "weathered_planks", "Slip": "clay_floor_001", "Slagheart": "dark_rock"}     # what it shows where it broke
SUN = (-0.55, -0.62, 0.62)


ONE = {}


def normals(P, F, same=None):                                  # glb.normals, but which corners are one is worked out once for a body
    if same is None or same not in ONE:
        one = np.unique(P.round(5), axis=0, return_inverse=True)[1].reshape(-1)
        if same is not None:
            ONE[same] = one
    else:
        one = ONE[same]
    q = P[F]
    n, k = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), one[F].ravel()
    out = np.stack([np.bincount(k, np.repeat(n[:, i], 3), one.max() + 1) for i in range(3)], 1)[one]
    return out / np.maximum(np.linalg.norm(out, axis=1), 1e-12)[:, None]


def rgb(path, side=0):
    im = Image.open(path).convert("RGB")
    return np.asarray(im.resize((side, side), Image.LANCZOS) if side and im.size[0] != side else im)


def scan(name, tint=(1, 1, 1), side=1024, grey=0.0):
    b = rgb(f"{SCANS}/t/{name}_Diffuse.jpg", side).astype(np.float32)
    b = (b * (1 - grey) + b.mean(2, keepdims=True) * grey) * tint
    return np.clip(b, 0, 255).astype(np.uint8), rgb(f"{SCANS}/t/{name}_arm.jpg", side), rgb(f"{SCANS}/t/{name}_nor_gl.jpg", side), None


def paints(who, folder):
    """Its two sheets, as the game's materials read them."""
    out = []
    for tag in ("Skin", "Hard"):
        def get(what, side=0):
            f = f"{folder}/T_{who}_{tag}_{what}.png"
            return rgb(f, side) if os.path.exists(f) else None
        b = get("BaseColor")
        if b is None:
            out.append(out[0])
            continue
        r = get("Rough")
        orm = np.zeros_like(r)
        for i, (what, plain) in enumerate((("AO", 255), ("Rough", 200), ("Metal", 0))):
            p = get(what, r.shape[0]) if what != "Rough" else r
            orm[..., i] = p[..., 0] if p is not None else plain
        g = get("Glow")
        out.append((b, orm, get("Normal"), g if g is not None and g.max() > 8 else None))
    return out


def part(P, F, UV, slot, N=None):
    P = np.asarray(P, np.float32)
    N = normals(P.astype(float), F) if N is None else N
    m = np.broadcast_to(np.asarray(slot, np.int32), (len(F),))
    return b"".join((np.array([len(P), len(F)], "i4").tobytes(), P.tobytes(), np.asarray(N, "f4").tobytes(), np.asarray(UV, "f4").tobytes(), np.asarray(F, "u4").tobytes(), np.ascontiguousarray(m).tobytes()))


def boxed(P, F, size=1.0):
    """Every corner its own, laid flat from the side it looks to: for scans."""
    q = P[F]
    n = np.abs(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])).argmax(1)
    a, b = np.array([1, 0, 0])[n], np.array([2, 2, 1])[n]
    k = np.arange(len(F))[:, None]
    return q.reshape(-1, 3), np.arange(len(F) * 3).reshape(-1, 3), np.stack([q[k, np.arange(3), a[:, None]], q[k, np.arange(3), b[:, None]]], -1).reshape(-1, 2) / size


class Stage:
    def __init__(self, who, folder, size=(960, 540), finer=2, deep=False, stand=(0, 0), more=()):
        self.size, self.deep, sheets = size, deep, paints(who, folder)
        sheets.append(scan("brown_mud_leaves_01", (1.45, 1.42, 1.34), 2048, 0.55))
        sheets.append(scan(RAW.get(who, "rock_surface")))
        self.GROUND, self.RAW, self.man = 2, 3, b""
        for f in sorted(os.listdir(MAN)) if os.path.isdir(MAN) else []:
            if f.endswith(".npz"):
                d = np.load(f"{MAN}/{f}")
                sheets.append((d["picture"], None, None, None))
                self.man += part(d["P"] + (*stand, 0), d["F"], d["UV"], len(sheets) - 1)
        self.people = len(sheets) - 4
        self.first = len(sheets)
        sheets += more
        self.file = f"/tmp/quick_{who}_{os.getpid()}.bin"
        with open(self.file, "wb") as o:
            np.array([*size, finer, len(sheets)], "i4").tofile(o)
            for s in sheets:
                for im in s:
                    if im is None:
                        np.zeros(2, "i4").tofile(o)
                    else:
                        np.array(im.shape[1::-1], "i4").tofile(o), o.write(np.ascontiguousarray(im).tobytes())
        u = np.linspace(-60, 60, 41)
        x, y = np.meshgrid(u, u)
        q = np.arange(41 * 41).reshape(41, 41)
        a, b, c, d = q[:-1, :-1].ravel(), q[:-1, 1:].ravel(), q[1:, 1:].ravel(), q[1:, :-1].ravel()
        P = np.stack([x, y, x * 0], -1).reshape(-1, 3)
        self.ground = part(P, np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)]), P[:, :2] / 2.4, self.GROUND, np.tile((0, 0, 1.0), (len(P), 1)))
        self.p = subprocess.Popen([QUICK, self.file] + ["deep"] * deep, stdin=subprocess.PIPE, stdout=subprocess.PIPE)

    def shot(self, eye, to, lens, parts, dots=None, man=True, sun=2.9, sky=0.85, reach=9.0, expose=0.9):
        dots = np.zeros((0, 7), "f4") if dots is None else np.asarray(dots, "f4")
        self.p.stdin.write(np.array([*eye, *to, lens, *SUN, sun, sky, to[0], to[1], reach, expose], "f4").tobytes())
        self.p.stdin.write(np.array([1 + len(parts) + (self.people if man else 0), len(dots)], "i4").tobytes() + self.ground + b"".join(parts) + (self.man if man else b"") + dots.tobytes())
        self.p.stdin.flush()
        w, h = self.size
        pic = np.frombuffer(self.p.stdout.read(w * h * 3), np.uint8).reshape(h, w, 3)
        if self.deep:
            self.light = np.frombuffer(self.p.stdout.read(w * h * 12), "f4").reshape(h, w, 3)
            self.ray = np.frombuffer(self.p.stdout.read(w * h * 4), "f4").reshape(h, w)
        return pic

    def close(self):
        self.p.stdin.close(), self.p.wait(), os.remove(self.file)


class Body:
    def __init__(self, who, folder):
        from rig import Rig
        self.rig = Rig(folder, who)
        self.d = self.rig.d
        normals(self.rig.P, self.rig.F, "body")
        self.moves = np.load(folder + "/Moves.npz") if os.path.exists(folder + "/Moves.npz") else None

    def posed(self, G, J, yaw=0.0, at=(0, 0, 0)):
        p = self.rig.skin(np.asarray(G, float), np.asarray(J, float))
        return placed(p, yaw, at)

    def part(self, p, keep=slice(None)):
        F = self.rig.F
        return part(p, F[keep], self.d["UV"], self.d["slot"][keep], normals(p, F, "body"))

    def clip(self, name, t):
        i = min(int(round(t * 60)), len(self.moves[name + "_G"]) - 1)
        return self.posed(self.moves[name + "_G"][i], self.moves[name + "_J"][i], math.radians(-90))


def placed(p, yaw, at=(0, 0, 0)):
    c, s = math.cos(yaw), math.sin(yaw)
    return p @ np.array(((c, s, 0), (-s, c, 0), (0, 0, 1))) + at


def look_round(who, folder, out, moments):
    b, T = Body(who, folder), TALL[who]
    s = Stage(who, folder, (560, 700))
    full, row = b.part(b.rig.P), []

    def eye(a, far, z, mid):
        a = math.radians(a)
        return (mid[0] + math.sin(a) * far, mid[1] - math.cos(a) * far, z)
    for a in (28, 118, 208):
        row.append(s.shot(eye(a, T * 1.75, T * 0.42, (0, 0)), (0.0, 0, T * 0.49), 45, [full]))
    head = b.d["head_at"]
    row.append(s.shot(eye(25, T * 0.5, head[2] + 0.1, head), tuple(head), 45, [full], man=False))
    row.append(s.shot(eye(-20, T * 0.55, T * 0.45, (0, 0)), (0, 0, T * 0.42), 45, [full], man=False))
    for m in moments:
        name, t = m.split(":")
        row.append(s.shot(eye(35, T * 2.1, T * 0.42, (0, 0)), (0, 0, T * 0.42), 45, [b.part(b.clip(name, float(t)))], man=False))
    s.close()
    n = 5 if len(row) % 5 == 0 or len(row) > 5 else len(row)
    rows = [np.concatenate(row[i:i + n] + [np.zeros_like(row[0])] * (n - len(row[i:i + n])), 1) for i in range(0, len(row), n)]
    Image.fromarray(np.concatenate(rows)).save(out, quality=90)


def marked(skin, file, look, much, tint):
    """A skin's pictures with its own colour and its own share of the marks, as M_BodyMarks lays them on."""
    colour, orm, normal, glow = skin
    n = colour.shape[0]
    here = np.asarray(Image.open(file).resize((n, n), Image.BILINEAR), np.float32) / 255 * np.asarray(much, np.float32)
    kinds = np.asarray(look["colours"], np.float32)
    w = here * here + 1e-5
    w /= w.sum(2, keepdims=True)
    cover = (here * kinds[:, 3]).max(2)[..., None]
    own = (np.asarray(colour, np.float32) / 255) ** 2.2 * np.asarray(tint, np.float32)
    own = own * (1 - cover) + (w @ kinds[:, :3]) * cover
    rough = np.asarray(orm, np.float32) / 255
    rough[..., 1:2] = rough[..., 1:2] * (1 - cover) + (w @ np.asarray(look["rough"], np.float32))[..., None] * cover
    rough[..., 2:3] *= 1 - cover
    if normal is not None:
        deep = here @ np.asarray(look["deep"], np.float32)
        slope = np.stack([np.roll(deep, -1, 1) - np.roll(deep, 1, 1), np.roll(deep, 1, 0) - np.roll(deep, -1, 0)], -1) * 1.6
        q = np.asarray(normal, np.float32) / 127.5 - 1
        q[..., :2] += slope
        normal = np.clip((q / np.linalg.norm(q, axis=2, keepdims=True) + 1) * 127.5, 0, 255).astype(np.uint8)
    return np.clip(np.clip(own, 0, 1) ** (1 / 2.2) * 255, 0, 255).astype(np.uint8), (rough * 255).astype(np.uint8), normal, glow


def tinted(skin, tint):
    own = (np.asarray(skin[0], np.float32) / 255) ** 2.2 * np.asarray(tint, np.float32)
    return (np.clip(np.clip(own, 0, 1) ** (1 / 2.2) * 255, 0, 255).astype(np.uint8), *skin[1:])


def built(rig, G, J, build):
    """The pose with some of its parts bigger or smaller and all that hangs on them with them, as ASimAnimalActor::ApplyBuild does it."""
    at, big = np.array(J, float), np.ones(len(rig.names))
    for i, p in enumerate(rig.parent):
        if p >= 0:
            at[i], big[i] = at[p] + (J[i] - J[p]) * big[p], big[p]
        big[i] *= build.get(i, 1.0)
    out = np.zeros_like(rig.P)
    for k in range(rig.I.shape[1]):
        b = rig.I[:, k]
        out += rig.W[:, k, None] * (np.einsum("nij,nj->ni", G[b], (rig.P - rig.head[b]) * big[b, None]) + at[b])
    return out


def crowd(who, folders, out, moment="Idle:0.5", many="5"):
    """No two alike: `vary` and `marks` of assets/animal_art.json, drawn from a number for each as the game does from its id."""
    from rig import Rig
    art = json.load(open(HERE + "/../../assets/animal_art.json"))
    folders, T, many = folders.split(","), TALL[who], int(many)
    entry = next(d for d in art["defs"] if d["def"] in (who, "Spider" + who))
    row = next(d for d in art["imports"] if d["model"] == entry["model"])
    vary, look, on = entry["vary"], row.get("marks"), int(who.startswith(("Mimic", "Mind")))
    small = 2.6 / T                                              # (in this light a far row lies in haze: all are drawn as big as a man)
    sheets, parts, wide = [], [], 2.6 * 0.94
    name, second = moment.split(":")
    for k in range(many):
        R, folder = np.random.default_rng(int(T * 100) + k), folders[k % len(folders)]
        rig, moves = Rig(folder, who), np.load(folder + "/Moves.npz")
        build = {}
        for key, span in vary.get("build", {}).items():
            one = R.uniform(*span)
            for i, n in enumerate(rig.names):
                if n.startswith(key.rstrip("*")) and not (rig.parent[i] >= 0 and rig.names[rig.parent[i]].startswith(key.rstrip("*"))):
                    build[i] = R.uniform(*span) if key.endswith("*") else one
        f = min(int((float(second) + 0.9 * k) * 60), len(moves[name + "_G"]) - 1)
        p = built(rig, moves[name + "_G"][f].astype(float), moves[name + "_J"][f].astype(float), build) * R.uniform(*vary["size"]) * small
        a, b, mix = (*(np.array(vary["tint"][R.integers(len(vary["tint"]))]) for _ in range(2)), R.random())
        tint = a + (b - a) * mix
        half = [tuple(None if im is None else np.asarray(Image.fromarray(im).resize((2048, 2048), Image.BOX)) for im in s) for s in paints(who, folder)[:2]]
        much = [R.uniform(*q) for q in vary["marks"]] if look else []
        sheets += [marked(half[q], f"{folder}/T_{who}_Marks.png", look, much, tint) if look and q == on else tinted(half[q], tint) for q in (0, 1)]
        if "glow" in vary:
            hot = R.uniform(*vary["glow"])
            sheets[-2:] = [(*s[:3], None if s[3] is None else np.clip(s[3] * hot, 0, 255).astype(np.uint8)) for s in sheets[-2:]]
        parts.append((placed(p, math.radians(-90), ((k - (many - 1) / 2) * wide, 0, 0)), rig.F, rig.d["UV"], rig.d["slot"]))
    s = Stage(who, folders[0], (320 * many + 120, 640), more=sheets)
    s.people = 0
    far = wide * many * 0.98
    drawn = [part(p, F, UV, s.first + 2 * k + slot) for k, (p, F, UV, slot) in enumerate(parts)]
    pic = s.shot((far * 0.12, -far * 1.22, 1.3), (0, 0, 1.15), 40, drawn, man=False, reach=wide * many * 0.7)
    s.close()
    Image.fromarray(pic).save(out, quality=91)


def limply(b):
    """What goes down whole falls limp, by the game's rule for loose things: from limp.py's work folder (LIMP), 60 a second, facing +x."""
    file = f"{os.environ.get('LIMP', '/root/work/limp')}/{b.rig.who}.out"
    part_of, rows, on = json.load(open(file + ".parts")), {}, False
    for line in open(file):
        w = line.split()
        if w[0] == "take":
            on = w[1].endswith(".still")
        elif on:
            rows.setdefault(int(w[1]), {})[int(w[0].split(".")[1]) if "." in w[0] else 0] = [float(q) for q in w[2:9]]
    import breakup
    out = []
    for f in sorted(rows)[:round(6 * 24)]:
        G = np.array([breakup.turn(rows[f][p][3:]) for p in part_of])
        J = np.array([G[i] @ b.rig.head[i] + rows[f][p][:3] for i, p in enumerate(part_of)])
        out.append(b.posed(G, J).astype("f4"))
    t = np.arange(round((len(out) - 1) * 2.5)) / 2.5
    return [out[int(q)] * (1 - q % 1) + out[int(q) + 1] * (q % 1) for q in t]


def flown(b, G, J, S):
    """The gargoyle's: a statue, then up, round, and down feet first on the spot where the rest of it happens."""
    from rig import blend, rot
    m, out = b.moves, []
    way = np.array(((1.3, 3.4, 0), (1.2, 3.2, 0.5), (0.6, 2.9, 1.2), (-1.4, 2.7, 1.5), (-3.6, 4.0, 1.6), (-3.2, 6.6, 1.7), (-0.4, 6.4, 1.6), (0.9, 3.2, 1.1), (0, 0, 0)), float)
    when = np.array((1.02, 1.35, 1.85, 2.35, 2.85, 3.4, 3.9, 4.4, 4.95))
    from scipy.interpolate import PchipInterpolator
    from scipy.ndimage import gaussian_filter1d
    t = np.arange(0, 5.85 + 1e-6, 1 / 60)
    at = gaussian_filter1d(PchipInterpolator(when, way)(np.clip(t, when[0], when[-1])), 5, axis=0, mode="nearest")
    at[t >= 4.95] = way[-1]
    v = np.gradient(at, axis=0) * 60
    yaw = np.where(np.linalg.norm(v[:, :2], axis=1) > 0.6, np.arctan2(v[:, 1], v[:, 0]), np.nan)
    ok = np.isfinite(yaw)
    first = math.radians(-140)
    yaw = np.interp(np.arange(len(t)), np.nonzero(ok)[0], np.unwrap(yaw[ok]))
    yaw += round((first - yaw[0]) / (2 * math.pi)) * 2 * math.pi
    k = np.clip((t - 1.0) / 0.3, 0, 1)
    yaw = first * (1 - k) + yaw * k
    yaw[t > 4.7] = yaw[round(4.7 * 60)]
    end = math.radians(-98) + round((yaw[-1] - math.radians(-98)) / (2 * math.pi)) * 2 * math.pi
    k = np.clip((t - 4.35) / 0.55, 0, 1)
    yaw = gaussian_filter1d(yaw * (1 - k) + end * k, 5, mode="nearest")
    bank = np.clip(np.gradient(yaw) * 60 * np.linalg.norm(v[:, :2], axis=1) / 9.8 * 0.5, -0.7, 0.7) * np.clip(at[:, 2] / 1.0, 0, 1)
    plays = ((0.0, "Idle", lambda q: 0.0), (0.62, "TakeOff", lambda q: min(0.95, q)), (1.57, "Fly", lambda q: q % 4.1), (4.45, "Land", lambda q: q))

    def pose(i, q):
        name = plays[i][1]
        f = min(round(plays[i][2](q - plays[i][0]) * 60), len(m[name + "_G"]) - 1)
        return m[name + "_G"][f].astype(float), m[name + "_J"][f].astype(float)
    for f, q in enumerate(t):
        i = sum(p[0] <= q for p in plays) - 1
        g, j = pose(i, q)
        k = min(1.0, (q - plays[i][0]) / (0.05 if plays[i][1] == "TakeOff" else 0.3))
        if i and k < 1:
            g0, j0 = pose(i - 1, q)
            k = k * k * (3 - 2 * k)
            g, j = np.array([blend(a, c, k) for a, c in zip(g0, g)]), j0 * (1 - k) + j * k
        c, s_ = math.cos(yaw[f]), math.sin(yaw[f])
        turn = np.array(((c, -s_, 0), (s_, c, 0), (0, 0, 1)))
        roll = rot("X", math.degrees(-bank[f]))
        mid = np.array((0, 0, 1.2))
        out.append((turn @ roll @ g, ((j - mid) @ roll.T + mid) @ turn.T + at[f]))
    A, B = np.array([o[0] for o in out]), np.array([o[1] for o in out])
    G, J = G.astype(float).copy(), J.astype(float).copy()
    for f in range(12):                                        # it settles out of the landing
        k = (f + 1) / 13
        k = k * k * (3 - 2 * k)
        G[f], J[f] = np.array([blend(a, c, k) for a, c in zip(A[-1], G[f])]), B[-1] * (1 - k) + J[f] * k
    return np.concatenate([A, G]), np.concatenate([B, J]), np.concatenate([np.zeros((len(A), S.shape[1]), bool), S]), len(A) / 60


def script(who, rules, clips):
    """Up to somebody at a run, its strikes, its cry, and its end."""
    import film
    run, far = rules["run"], rules["run"] * 1.0
    at, does = 2.4 if TALL[who] > 5 else 2.05, [(0.0, None)]
    for name in ("Attack", "AttackBite", "Roar"):
        does.append((at, name))
        at += clips[name][1] * (0.86 if name != "Roar" else 0.8)
    if who == "Gutterfiend":
        does = [(0.0, "Idle"), (0.25, "Attack"), (1.10, "AttackL"), (2.0, "Roar")]
        film.STOPS[who] = (12, 10, 0.5, 26)
        film.SHOTS[who] = {"quick": film.Shot(3.65, (0, 0, -98), [(0, (0, 0), 0, -98)], does, (), (), 0)}
        return 3.65, does
    film.STOPS[who] = (run * 1.5, 10, 0.5, 26)
    start = (-0.45 * far, 0.89 * far)
    film.SHOTS[who] = {"quick": film.Shot(at, (*start, math.degrees(math.atan2(-start[1], -start[0]))), [(0, (0, 0), run, None), (1.2, (0, 0), run, -98)], does, (), (), 0)}
    return at, does


def film_of(who, folder, out, only=None):
    import acts
    import breakup
    import film
    b, T = Body(who, folder), TALL[who]
    art = next(e for v in json.load(open(HERE + "/../../assets/animal_art.json")).values() if isinstance(v, list) for e in v if isinstance(e, dict) and e.get("model") == who and "clips" in e)
    dies, does = script(who, b.rig.rules, acts.clips(b.rig))
    print("clean" if film.plan(who, folder) else "NOT CLEAN", f"dies at {dies:.2f}")
    F = np.load(folder + "/Film.npz")
    G, J, S = F["quick_G"], F["quick_J"], F["quick_S"]
    sounds = []
    if who == "Gutterfiend":
        G, J, S, before = flown(b, G, J, S)
        dies, does = dies + before, [(t + before * (t > 0), k) for t, k in does]
    n = len(G) - 1
    yaw, at = math.radians(-98), J[n].mean(0) * (1, 1, 0)
    root = placed(b.moves["Death_J"][0].astype(float), yaw).mean(0) * (1, 1, 0)
    at = at - root
    after = 3.4 if who in STUFF else 5.6
    if who in STUFF:
        _, fall, when, lumps = breakup.play(BREAKUP, who, folder, STUFF[who], after)
    else:
        fall, when, lumps = limply(b), np.full(len(b.rig.F), 10 ** 9), []
    goes = min([k["start"] for k in lumps], default=0)
    os.makedirs(out, exist_ok=True)
    if who == "Gutterfiend":
        T = 3.3
    eye, to = np.array((-0.42 * T, -2.15 * T, 1.55 if T < 5 else 1.9)), np.array((0.12 * T, 0, T * 0.42))

    def heard(t, cue, p):
        sounds.append((round(float(t), 3), cue, float(np.linalg.norm(np.asarray(p) - eye)), float(np.clip((p[0] - eye[0]) / 6, -0.8, 0.8))))
    for t, name in does[1:]:
        for q in art["sounds"]:
            if q["role"] == name:
                heard(t + q["t"], q["cue"], J[min(n, round((t + q["t"]) * 60))].mean(0))
        if name.startswith("Attack"):
            heard(t + 0.02, who + "_Effort", J[round(t * 60)].mean(0))
    if who == "Gutterfiend":
        for t in np.arange(1.0, 3.6, 0.7):
            heard(t, who + "_Flap", J[round(t * 60)].mean(0))
        heard(0.8, who + "_Idle", J[48].mean(0)), heard(before - 0.05, who + "_Slam", J[round(before * 60)].mean(0))
    for f in range(1, round(1.6 * 60) if who != "Gutterfiend" else 0):
        for leg in range(S.shape[1]):
            if S[f, leg] and not S[f - 1, leg]:
                heard(f / 60, who + "_Step", J[f].mean(0))
    heard(dies + 0.03, who + "_Death", at)
    if lumps:
        heard(dies + goes / 60, who + "_Break", at)
    json.dump({"bed": "Amb_WindOpen", "gain": {}, "sounds": sorted(sounds)}, open(out + "/Sounds.json", "w"))
    burns = who in BURNS or who == "Fulgurite"
    s = Stage(who, folder, stand=(0.62 * T - 0.6, 1.6), deep=burns)
    laid = out + "/laid"
    if burns:
        os.makedirs(laid, exist_ok=True)
    last = b.posed(G[n], J[n])
    for k in range(round((dies + after) * FPS)):
        file, f = f"{out}/{k:04d}.jpg", round(k * 60 / FPS)
        if only is not None and k not in only or os.path.exists(file):
            continue
        if f <= n:
            parts = [b.part(b.posed(G[f], J[f]))]
        else:
            f -= n
            p, w = placed(fall[min(f, len(fall) - 1)].astype(float), yaw, at), min(1.0, f / 8)
            keep = when > f
            parts = [b.part(last * (1 - w) + p * w, keep)] if keep.any() else []
            for q in lumps:
                if q["start"] > f:
                    continue
                q.setdefault("N", normals(q["P"].astype(float), q["F"][:q["outer"]]))
                g = q["track"][min(f - q["start"], len(q["track"]) - 1)]
                L = placed(q["P"].astype(float) @ breakup.turn(g[3:]).T + g[:3], yaw, at)
                parts.append(part(L, q["F"][:q["outer"]], q["UV"], q["slot"][:q["outer"]], q["N"] @ (np.array(((math.cos(yaw), -math.sin(yaw), 0), (math.sin(yaw), math.cos(yaw), 0), (0, 0, 1))) @ breakup.turn(g[3:])).T))
                if len(q["F"]) > q["outer"]:
                    # As in the game: painted with what the skin has at the edge of the break.
                    c, F = q["P"].astype(float) @ breakup.turn(g[3:]).T + g[:3], q["F"][q["outer"]:]
                    parts.append(part(placed(c, yaw, at)[F].reshape(-1, 3), np.arange(F.size).reshape(-1, 3), q["UV"][F].reshape(-1, 2), q["slot"][q["outer"]:]))
        pic = s.shot(eye, to, 30, parts, reach=max(9.0, T * 2.2), **({"sun": 0.5, "sky": 0.28} if burns else {}))
        if burns:
            s.ray.tofile(f"{laid}/{k}.z"), s.light.astype("f2").tofile(f"{laid}/{k}.light")
        else:
            Image.fromarray(pic).save(file, quality=95)
    s.close()
    if burns:
        (flames if who in BURNS else lightning)(b, laid, out, eye, to, s.size, G, J, n, yaw, at, goes, round((dies + after) * FPS))


LIVE = next(q["live"] for q in json.load(open(HERE + "/../../assets/animal_art.json"))["imports"] if q.get("model") == "Fulgurite")
BURNS = {"Slagheart": (("Body", 0.17), ("Belly", 0.20), ("Chest", 0.24), ("Head", 0.11), ("ArmL_Upper", 0.08), ("ArmL_Fore", 0.09), ("ArmR_Upper", 0.08), ("ArmR_Fore", 0.09))}


def lightning(b, laid, out, eye, to, size, G, J, n, yaw, at, goes, count):
    """The game's own small arcs over it (tools/spellfx/strips.py), chosen as AnimalActorLive.cpp chooses them."""
    from concurrent.futures import ThreadPoolExecutor
    from scipy.ndimage import gaussian_filter
    rig, ways, (w, h) = b.rig, 4, size

    def chance(*seed):
        return float(np.random.default_rng([int(q) for q in seed]).random())

    def one(k):
        t, f = k / FPS, round(k * 60 / FPS)
        j = J[f] if f <= n else placed(b.moves["Death_J"][min(f - n, len(b.moves["Death_J"]) - 1)].astype(float), yaw, at)
        rows = []
        for way in range(ways if f - n < goes else 0):
            q = t * 1.6 * LIVE["arcsASecond"] / ways + 0.29 * way
            turn, age = int(q), (q % 1) / 0.55
            if age >= 1:
                continue
            arcs = LIVE["arcs"]
            i = int(chance(turn, way, 1) * len(arcs))
            a, c = j[rig.at[arcs[i]]], j[rig.at[arcs[(i + 1 + int(chance(turn, way, 2) * (len(arcs) - 1))) % len(arcs)]]]
            if chance(turn, way, 3) < 0.22:
                x = chance(turn, way, 4) * 2 * math.pi
                c = np.array((a[0] + 0.7 * math.cos(x), a[1] + 0.7 * math.sin(x), 0.0))
            bright = (1 - age) * (0.3 if chance(turn, way, 10, int(age * 5)) < 0.25 else 1.0)
            rows.append(f"A {(turn * 41 + way * 7 + int(age * 3)) % 9973} {bright:.3f} 0.013 0.26 " + " ".join(f"{q:.4f}" for q in (*a, *c)))
        c = np.fromfile(f"{laid}/{k}.light", "f2").reshape(h, w, 3).astype("f4")
        if rows:
            spot = " ".join(f"{q:.4f}" for q in (*eye, *to))
            open(f"{laid}/{k}.txt", "w").write("\n".join([f"{w} {h} {spot} 30 1.0", *rows]) + "\n")
            subprocess.run([os.environ.get("STRIPS", "/root/work/strips"), f"{laid}/{k}.txt", f"{laid}/{k}.o", f"{laid}/{k}.z"], check=True, stdout=subprocess.DEVNULL)
            o = np.minimum(np.fromfile(f"{laid}/{k}.o", "f4").reshape(h, w, 3), 30)
            c = c + o + sum(m * np.stack([gaussian_filter(o[..., i], r) for i in range(3)], -1) for m, r in ((0.10, 4), (0.05, 16), (0.03, 46)))
        c = c * (2.2 * c + 0.03) / (c * (2.2 * c + 0.62) + 0.18)
        Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype("u1")).save(f"{out}/{k:04d}.jpg", quality=95)
    with ThreadPoolExecutor(3) as pool:
        list(pool.map(one, [k for k in range(count) if os.path.exists(f"{laid}/{k}.light")]))


def flames(b, laid, out, eye, to, size, G, J, n, yaw, at, goes, count):
    """The game's own fire over it (tools/wildfire/preview.cpp), a capsule along each burning bone."""
    who, rig = b.rig.who, b.rig
    which, track = [rig.at[k] for k, _ in BURNS[who]], []
    turn = np.array(((math.cos(yaw), -math.sin(yaw), 0), (math.sin(yaw), math.cos(yaw), 0), (0, 0, 1)))
    for f in range(round(count * 60 / FPS) + 2):
        if f <= n:
            g, j = G[f], J[f]
        else:
            q = min(f - n, len(b.moves["Death_G"]) - 1)
            g, j = turn @ b.moves["Death_G"][q], placed(b.moves["Death_J"][q].astype(float), yaw, at)
        low = 0.0 if f - n < goes else -min(4.0, (f - n - goes) * 0.10)               # once it has gone to pieces it burns no more
        for i in which:
            track += [*(j[i] + (0, 0, low)), *(j[i] + g[i] @ (rig.tail[i] - rig.head[i]) + (0, 0, low))]
    np.array(track, "f4").tofile(laid + "/track")
    spot = " ".join(f"{q:.4f}" for q in (*eye, *to))
    rows = ["near 0 1.5", "wind 0.3 0.2", "warm 2.6", f"film {count / FPS - 0.01:.3f} {FPS}", "bright 2.2", "smooth 2", "day 0.2 0.18 0.16 0.05 0.06 0.08", f"track {laid}/track"]
    rows += [f"body {' '.join(f'{q:.4f}' for q in track[k * 6:k * 6 + 6])} {fat} 0 0 1 0" for k, (_, fat) in enumerate(BURNS[who])] + [f"eye {spot} 30 {size[0]} {size[1]} {laid}/%d.z"]
    open(laid + "/scene.txt", "w").write("\n".join(rows) + "\n")
    subprocess.run([os.environ.get("WILDFIRE", "/root/work/wildfire2"), laid + "/scene.txt", laid], check=True, stderr=open(laid + "/log", "w"))
    for k in range(count):
        if not os.path.exists(f"{laid}/{1000 + k}.f32"):
            continue
        f = np.fromfile(f"{laid}/{1000 + k}.f32", "f4").reshape(size[1], size[0], 4)
        c = (np.fromfile(f"{laid}/{k}.light", "f2").reshape(size[1], size[0], 3) * (1 - f[..., 3:]) + f[..., :3]) * 1.0
        c = c * (2.2 * c + 0.03) / (c * (2.2 * c + 0.62) + 0.18)
        Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype("u1")).save(f"{out}/{k:04d}.jpg", quality=95)


if __name__ == "__main__":
    if sys.argv[1] == "turn":
        look_round(*sys.argv[2:5], sys.argv[5].split(",") if len(sys.argv) > 5 else [])
    elif sys.argv[1] == "crowd":
        crowd(*sys.argv[2:])
    else:
        film_of(*sys.argv[2:5], {int(q) for q in sys.argv[5].split(",")} if len(sys.argv) > 5 else None)
