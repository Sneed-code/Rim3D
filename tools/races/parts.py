"""What a race has that a human body has not (docs/design/races.md "The looks"): horns, tusks, claws, nails, a tail. Shapes made by
rule on the race's own skin (tools/makehuman/mh_races.py), so they sit right on any body the rules make:

    python tools/races/parts.py <MakeHuman data folder> [race ...]        writes assets/mh_races/parts_<race>_<f|m>.npz

Each piece: p (metres, on the race's body), faces, uv, col (a tone against the piece's own colour, rgb), root (the point of MakeHuman's
skin it grows from, one per point: it goes where that skin goes), kind (KINDS) and place (head, hands, feet, tail)."""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
import mh_builds
import mh_races

KINDS = ("horn", "tusk", "claw", "tail")
NAILS = np.load(os.path.join(HERE, "..", "makehuman", "skin_rules_mesh.npz"))
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)  # noqa: E731


def step(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def wobble(x, seed, cell=1.0):
    """Smooth noise along x, -1 to 1."""
    r = np.random.default_rng(seed).uniform(-1, 1, 512)
    x = np.asarray(x, float) / cell + 64
    i = np.floor(x).astype(int)
    f = x - i
    f = f * f * (3 - 2 * f)
    return r[i % 512] * (1 - f) + r[(i + 1) % 512] * f


def bezier(points, n):
    t = np.linspace(0, 1, n)[:, None]
    p = [np.asarray(q, float) for q in points]
    while len(p) > 1:
        p = [a * (1 - t) + b * t for a, b in zip(p[:-1], p[1:])]
    return p[0]


def tube(line, side, wide, deep, around, closed=True):
    """A skin round a line: points, faces, uv (round, along in metres). wide, deep: (rows, around) or (rows,)."""
    n = len(line)
    along = unit(np.gradient(line, axis=0))
    s = unit(side - (side * along).sum(1, keepdims=True) * along)
    u = np.cross(along, s)
    a = np.linspace(0, 2 * np.pi, around, endpoint=False)
    wide, deep = (np.broadcast_to(np.asarray(x, float).reshape(n, -1), (n, around)) for x in (wide, deep))
    p = line[:, None] + (wide * np.cos(a))[..., None] * s[:, None] + (deep * np.sin(a))[..., None] * u[:, None]
    far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
    faces, uv = [], []
    for i in range(n - 1):
        for j in range(around):
            k = (j + 1) % around
            faces.append((i * around + j, i * around + k, (i + 1) * around + k, (i + 1) * around + j))
            uv += [(j / around, far[i]), ((j + 1) / around, far[i]), ((j + 1) / around, far[i + 1]), (j / around, far[i + 1])]
    p = p.reshape(-1, 3)
    if closed:
        top = len(p)
        p = np.r_[p, line[-1:] + along[-1:] * np.asarray(wide)[-1].mean() * 0.6]
        for j in range(around):
            k = (j + 1) % around
            faces.append(((n - 1) * around + j, (n - 1) * around + k, top))
            uv += [(j / around, far[-1]), ((j + 1) / around, far[-1]), ((j + 0.5) / around, far[-1])]
    return p, faces, np.array(uv), a


class Skin:
    """The race's skin on MakeHuman's points."""

    def __init__(self, human, race, sex):
        self.plain = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
        self.p = self.plain + mh_races.usual(mh_races.shapes(human, race, sex))
        self.n = human.normals(mh_builds.units(self.p))
        self.n = np.stack([self.n[:, 0], self.n[:, 1], self.n[:, 2]], -1)
        c = self.p[:mh_builds.SKIN]
        f = human.faces
        n = np.cross(c[f[:, 2]] - c[f[:, 0]], c[f[:, 3]] - c[f[:, 1]])
        self.n = np.zeros_like(c)
        for i in range(4):
            np.add.at(self.n, f[:, i], n)
        self.n = unit(self.n)
        self.head = mh_races.Head(human, self.plain)
        self.joint = {b: self.p[v].mean(0) for b, v in human.joint_verts.items()}
        self.faces = f

    def spot(self, at):
        """The skin's own point nearest a place of the plain head (its centimetres): the same bit of skin on any race."""
        return int(np.linalg.norm(self.head.to(self.plain[:mh_builds.SKIN]) - np.array(at, float), axis=1).argmin())

    def nails(self, group):
        ids = NAILS[group].astype(int)
        mine = set(ids.tolist())
        parent = {i: i for i in mine}

        def find(x):
            while parent[x] != x:
                x = parent[x]
            return x
        for f in self.faces:
            g = [i for i in f if i in mine]
            for a, b in zip(g, g[1:]):
                parent[find(a)] = find(b)
        out = {}
        for i in mine:
            out.setdefault(find(i), []).append(i)
        return [np.array(v) for v in out.values() if len(v) > 5]


def piece(p, faces, uv, col, root, kind, place, **more):
    n = len(p)
    return dict(p=p, faces=faces, uv=uv, col=np.broadcast_to(col, (n, 3)).copy(), root=np.broadcast_to(root, (n,)).copy(), kind=kind, place=place, **more)


def horns(skin, at, line, radius, rings, seed=1, rows=84, around=22):
    """A pair. line: the horn's own path in the head's centimetres from its root (x out, y back, z up); rings: how many ridges the
    growth left, crowded towards the root and worn away towards the tip."""
    out = []
    unit_cm = skin.head.unit
    for side in (1.0, -1.0):
        flip = np.array([side, 1, 1])
        root = skin.spot(np.array(at) * flip)
        path = bezier([np.array(q, float) for q in line], rows) * flip * unit_cm + skin.p[root]
        t = np.linspace(0, 1, rows)
        phase = rings * t ** 0.82 + 0.25 * wobble(t * 9, seed + (side > 0))
        saw = phase % 1.0
        ridge = np.where(saw < 0.72, saw / 0.72, (1 - saw) / 0.28)
        worn = 1 - step(0.50, 0.86, t)
        size = radius * unit_cm * ((1 - t) ** 0.72 * 0.97 + 0.03) * (1 + 0.16 * (1 - step(0, 0.07, t)))
        a = np.linspace(0, 2 * np.pi, around, endpoint=False)
        keel = 1 + 0.10 * np.exp(-((a - np.pi * 1.5) / 0.45) ** 2) * worn[:, None]
        own = 1 + (0.105 * (ridge - 0.5) * worn)[:, None] * (0.75 + 0.25 * np.cos(a - 1.2)) + 0.018 * wobble(np.add.outer(t * 60, a * 3), seed + 7)
        p, faces, uv, _ = tube(path, np.tile(np.array([1.0, 0, 0]) * side, (rows, 1)), size[:, None] * keel * own * 0.86, size[:, None] * keel * own * 1.12, around)
        if side < 0:
            pass
        tone = (0.42 + 0.50 * ridge * worn + 0.35 * step(0.55, 1.0, t) + 0.10 * wobble(t * 25, seed + 3))[:, None] * np.array([1.0, 0.93, 0.84])
        tone += step(0.6, 1.0, t)[:, None] * np.array([0.55, 0.42, 0.28])
        tone *= (0.55 + 0.45 * step(0.0, 0.09, t))[:, None]
        col = np.r_[np.repeat(tone, around, 0), tone[-1:]]
        out.append(piece(p, faces if side > 0 else [f[::-1] for f in faces], uv if side > 0 else turned(uv, faces), col, root, "horn", "head"))
    return out


def turned(uv, faces):
    """The corners' places after every face was turned over."""
    out, i = np.empty_like(uv), 0
    for f in faces:
        out[i:i + len(f)] = uv[i:i + len(f)][::-1]
        i += len(f)
    return out


def orc_tusks(skin, rows=36, around=16):
    """The men's lower teeth, a big one and a small one each side, as measured off sneed's pictures (tools/races/orc_tusks.json, written by
    orc/tuskfit.py): lines in millimetres from the bit of lip each stands behind. Made as the four men's mean; `moves` are the shapes that
    turn them into a face's own (Face<n>, worn with the head of that number), let one side grow longer (TuskLeft, TuskRight: 1 is a
    quarter more, -1 a quarter less) and break a tip off (Chip<n>Left, Chip<n>Right)."""
    with open(os.path.join(HERE, "orc_tusks.json"), encoding="utf-8") as f:
        spec = json.load(f)
    men, out = spec["men"], []
    t = np.linspace(0, 1, rows)
    a = np.linspace(0, 2 * np.pi, around, endpoint=False)
    for kind, thick, seed in (("line", "r", 4), ("small", "rs", 7)):
        have = [m for m in men if kind in m]
        middle = np.mean([m[kind] for m in have], 0)
        hidden = np.tile(middle[0], (len(middle), 1)) * 0.98 + middle * 0.02        # a man without the small ones: all of it behind the lip
        for at, side in enumerate((1.0, -1.0)):
            flip, root = np.array([side, 1, 1]), spec["lip"][at]
            short = 1.0 if side > 0 else 0.94       # no two teeth alike

            def shape(line, radius, longer=0.0, broken=None):
                q = np.array(line, float) * 0.001
                q = q[0] + (q - q[0]) * np.array([1, short, 1])
                path = bezier(q, rows) * flip
                path = path + step(0.25, 1.0, t)[:, None] * (path[-1] - path[rows // 3]) * 0.40 * longer
                size = radius * 0.001 * np.clip(1 - t ** 2.1, 0, 1) ** 0.62 * (1 + 0.03 * wobble(t * 12, seed + at)) + 0.0004
                p, faces, uv, _ = tube(path, np.tile([side, 0, 0], (rows, 1)), size[:, None] * (1 + 0.03 * np.cos(3 * a)), size * 1.12, around)
                if broken is not None:              # everything past a rough, leaning cut lies on it
                    k = int(rows * broken)
                    d = unit(path[k + 1] - path[k - 1])
                    lean = unit(d + np.array([0.35 * side, -0.25, 0]))
                    far = (p - path[k]) @ lean
                    rough = 0.0006 * wobble(np.arange(len(p)) * 0.7, seed + 40 + at)
                    past = far > rough
                    p[past] = p[past] - ((far - rough)[past] / (d @ lean))[:, None] * d
                return p, faces, uv
            r = float(np.mean([m[thick] for m in have]))
            p, faces, uv = shape(middle, r)
            moves = {"Tusk" + ("Left" if side > 0 else "Right"): shape(middle, r, 1.0)[0] - p}
            for n, m in enumerate(men):
                own = (m[kind], m[thick]) if kind in m else (hidden, 0.0)
                moves[f"Face{n}"] = shape(*own)[0] - p
                if kind == "line":
                    moves[f"Chip{n}" + ("Left" if side > 0 else "Right")] = shape(*own, broken=0.70 if side > 0 else 0.78)[0] - shape(*own)[0]
            stain = 1 - step(0.12, 0.62, t + 0.06 * wobble(t * 20, seed + at))
            tone = np.array([1.0, 0.92, 0.80]) * (1 - stain[:, None]) + np.array([0.56, 0.41, 0.25]) * stain[:, None]
            tone = tone * (0.92 + 0.12 * wobble(t * 32, seed + 9 + at))[:, None] + step(0.75, 1, t)[:, None] * [0.12, 0.15, 0.17]
            col = np.repeat(tone, around, 0).reshape(rows, around, 3) * (1 + 0.12 * wobble(np.add.outer(t * 3, np.arange(around) * 1.7), seed + 5))[..., None]
            col = np.r_[col.reshape(-1, 3), tone[-1:]]
            out.append(piece(p + skin.p[root], faces if side > 0 else [f[::-1] for f in faces], uv if side > 0 else turned(uv, faces), col, root, "tusk", "head", moves=moves))
    return out


def claws(skin, group, out_by, thick, taper, curl, wide=1.0, seed=8, rows=16, around=12, tone=(1.0, 1.0, 1.0), first=1.0):
    """Horn on every nail's own bed. out_by: metres past the fingertip; taper: how much of the width is gone at the end; curl: how far
    the end bends down, of what stands out; first: how much bigger on the thumb or the big toe."""
    pieces = []
    for k, ids in enumerate(skin.nails(group)):
        q = skin.p[ids]
        centre, up = q.mean(0), unit(skin.n[ids].mean(0))
        side_name = "l" if centre[0] > 0 else "r"
        limb = skin.joint[("hand_" if group == "fingernails" else "foot_") + side_name]
        if group == "fingernails":        # along the finger's last bone
            bones = [b for b in skin.joint if b.endswith("_03_" + side_name)]
            b = min(bones, key=lambda x: np.linalg.norm(skin.joint[x] - centre))
            along = skin.joint[b] - skin.joint[b.replace("_03_", "_02_")]
            big = b.startswith("thumb")
        else:
            along = centre - limb
            along[2] = 0
            big = len(ids) > 30 or abs(abs(centre[0]) - abs(limb[0])) > 0.02 and abs(centre[0]) < abs(limb[0])
        along = unit(along - (along @ up) * up)
        side = np.cross(up, along)
        x, y, z = (q - centre) @ along, (q - centre) @ side, (q - centre) @ up
        half, back, front = np.ptp(y) / 2 * wide, x.min(), x.max()
        centre = centre + side * (y.max() + y.min()) / 2
        grow = out_by * (first if big else 1.0) * (0.9 + 0.2 * ((k * 0.618) % 1))
        t = np.linspace(0, 1, rows)
        far = back + (front + grow - back) * t
        past = np.clip((far - front * 0.6) / (front * 0.4 + grow), 0, 1)
        bed = np.interp(far, np.linspace(back, front, 7), [z[np.abs(x - c) < (front - back) / 5].max() if (np.abs(x - c) < (front - back) / 5).any() else z.max() for c in np.linspace(back, front, 7)])
        line = centre + far[:, None] * along + (bed - 0.0002 - curl * grow * past ** 2)[:, None] * up
        w = half * (1 - taper * past ** 1.15) * (0.80 + 0.20 * step(0, 0.18, t)) + 0.0002
        h = thick * (0.35 + 0.65 * step(0, 0.35, t)) * (1 - min(taper, 0.9) * past ** 1.5) + 0.0002
        a = np.linspace(0, 2 * np.pi, around, endpoint=False)
        # an arch above, nearly flat beneath
        high = np.where(np.sin(a) >= 0, 1.0, 0.45)
        ridges = 1 + 0.10 * wobble(np.add.outer(t * 2.0, a * 5), seed + k)
        # tube's second axis is along x side = up or down: ask for up
        s = np.tile(side, (rows, 1))
        if np.cross(along, side) @ up < 0:
            s = -s
        p, faces, uv, _ = tube(line, s, w[:, None], h[:, None] * high * ridges, around)
        shade = (0.72 + 0.40 * t + 0.12 * wobble(t * 7, seed + 20 + k))[:, None] * np.asarray(tone, float)
        root = ids[np.linalg.norm(q - centre, axis=1).argmin()]
        pieces.append(piece(p, faces, uv, np.r_[np.repeat(shade, around, 0), shade[-1:]], root, "claw", "hands" if group == "fingernails" else "feet"))
    return pieces


def tail(skin, line, spec, rows=96, around=16):
    """Along the tail's bones (line: their joints on the body, root first): thick where it leaves the back, dry and ringed further out,
    ending in a flat barb. Weighted to the bones by the build step."""
    n = len(line)
    s = np.linspace(0, n - 1, rows)
    i = np.minimum(s.astype(int), n - 2)
    path = line[i] * (1 - (s - i))[:, None] + line[i + 1] * (s - i)[:, None]
    for _ in range(12):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    path[0] = line[0]
    t = np.linspace(0, 1, rows)
    r = spec["radius"] * (0.30 + 0.70 * (1 - t) ** 1.25) * (1 + 0.55 * (1 - step(0, 0.09, t)))
    barb = np.interp(t, [0, 0.865, 0.885, 0.93, 1.0], [0, 0, 1.0, 0.72, 0.02])
    neck = 1 - 0.25 * np.exp(-((t - 0.865) / 0.02) ** 2)
    rings = 1 + 0.035 * np.sin(t * 2 * np.pi * 58) * step(0.12, 0.3, t) * (1 - step(0.84, 0.87, t))
    wide = np.where(barb > 0.02, np.maximum(barb * spec["barb"], 0.0012), r) * neck * rings
    deep = np.where(barb > 0.02, np.maximum(r * 0.62 * (1 - step(0.93, 1.0, t)), 0.0010), r * 1.06) * neck * rings
    a = np.linspace(0, 2 * np.pi, around, endpoint=False)
    crest = 1 + (0.20 * np.maximum(0, np.sin(t * 2 * np.pi * 26)) * step(0.02, 0.1, t) * (1 - step(0.55, 0.8, t)))[:, None] * np.exp(-((a - spec.get("up", np.pi / 2)) / 0.35) ** 2)
    p, faces, uv, _ = tube(path, np.tile([1.0, 0, 0], (rows, 1)), wide[:, None], deep[:, None] * crest, around)
    dark = step(0.25, 0.80, t + 0.03 * wobble(t * 40, 3))
    col = np.stack([1 - dark, dark, 0.5 + 0.5 * wobble(t * 50, 5)], -1)
    return piece(p, faces, uv, np.r_[np.repeat(col, around, 0), col[-1:]], 0, "tail", "tail", along=np.r_[np.repeat(t, around), 1.0])


# ---------------------------------------------------------------- by race and sex
def make(human, race, sex):
    man = sex == "m"
    skin = Skin(human, race, sex)
    if race == "orc":
        nails = claws(skin, "fingernails", 0.0022, 0.0022, 0.10, 0.25, 1.04) + claws(skin, "toenails", 0.002, 0.0026, 0.10, 0.3, 1.04)
        return (orc_tusks(skin) if man else []) + nails
    if race == "imp":
        horn = dict(line=[(-0.2, 0.9, -0.9), (0.7, -0.5, 3.6), (2.6, 2.2, 6.6), (3.4, 6.4, 7.4), (3.0, 9.6, 9.6)], radius=1.42, rings=17) if man else \
            dict(line=[(-0.2, 0.8, -0.8), (0.7, -0.6, 3.6), (2.2, 1.8, 6.2), (3.0, 5.2, 6.8), (2.7, 8.0, 8.8)], radius=1.12, rings=15)
        return horns(skin, (3.5, 2.4, 7.0), **horn) + claws(skin, "fingernails", 0.0085, 0.0021, 0.97, 0.55, 0.95) + \
            claws(skin, "toenails", 0.0050, 0.0020, 0.95, 0.6, 0.95, first=1.35)
    if race == "drow":
        return claws(skin, "fingernails", 0.0045 if man else 0.0065, 0.0008, 0.70, 0.15, 0.98) + claws(skin, "toenails", 0.0012, 0.0008, 0.30, 0.2, 0.98)
    if race == "delver":
        return claws(skin, "fingernails", 0.0095, 0.0030, 0.42, 0.40, 1.06, first=1.2) + claws(skin, "toenails", 0.0045, 0.0026, 0.35, 0.4, 1.02)
    if race == "ash":
        return claws(skin, "fingernails", 0.0020, 0.0011, 0.35, 0.3) + claws(skin, "toenails", 0.0016, 0.0012, 0.2, 0.3)
    if race == "frost":
        return claws(skin, "fingernails", 0.0030, 0.0018, 0.40, 0.45) + claws(skin, "toenails", 0.0035, 0.0022, 0.45, 0.5)
    return []


TAILS = {"imp": dict(radius=0.021, barb=0.026)}


def main(data, only=()):
    human = mh_builds.Human(data)
    for race in only or mh_races.RACES:
        for sex in "fm":
            pieces = make(human, race, sex)
            if not pieces:
                continue
            skin = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))[:mh_builds.SKIN]
            shift = mh_races.usual(mh_races.shapes(human, race, sex))
            at, p, col, root, kind, place, size, corner, uv = 0, [], [], [], [], [], [], [], []
            names = sorted({name for q in pieces for name in q.get("moves", ())})
            moves = {name: [] for name in names}
            for q in pieces:
                for name in names:
                    moves[name].append(q.get("moves", {}).get(name, np.zeros((len(q["p"]), 3))))
                p.append(q["p"] - shift[q["root"]])           # as it lies on the plain body: the race's shape carries it back
                col.append(q["col"])
                root.append(skin[q["root"]])
                kind.append(np.full(len(q["p"]), KINDS.index(q["kind"])))
                place.append(np.full(len(q["p"]), ("head", "hands", "feet", "tail").index(q["place"])))
                size += [len(f) for f in q["faces"]]
                corner += [i + at for f in q["faces"] for i in f]
                uv.append(q["uv"])
                at += len(q["p"])
            path = os.path.join(mh_races.OUT, f"parts_{race}_{sex}.npz")
            np.savez_compressed(path, p=np.concatenate(p).astype("f4"), col=np.concatenate(col).astype("f2"), root=np.concatenate(root).astype("f4"),
                                kind=np.concatenate(kind).astype("u1"), place=np.concatenate(place).astype("u1"), size=np.array(size, "u1"),
                                corner=np.array(corner, "u2"), uv=np.concatenate(uv).astype("f4"), box=np.array([skin.min(0), skin.max(0)], "f4"),
                                **{"move_" + name: np.concatenate(m).astype("f4") for name, m in moves.items()})
            print(os.path.basename(path), at, "points,", os.path.getsize(path) // 1024, "KB")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
