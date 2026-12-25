"""The frill of a lizard-kin woman (docs/design/kin.md, "Frill"): one webbed fan from jaw corner over the crown to the other jaw corner,
thin skin held by bony spines. Made by rule from her own head: every spine starts where a line towards the skull's middle meets the skin.
Four poses of the same points: folded flat along the skin (as made), half spread, right out, and pressed under a hat."""
import numpy as np
from embreex import rtcore_scene as rs
from embreex.mesh_construction import TriangleMesh
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree

# Degrees from straight up on one side (0 the middle), and how long each spine is, cm.
SPINES = ((0, 6.4), (15, 4.7), (31, 5.8), (49, 4.9), (67, 5.9), (86, 5.3), (104, 4.7), (120, 3.5))
BETWEEN = 6             # columns of web from one spine to the next
ROWS = 13
LEAN = 24.0             # degrees a spread spine leans back from straight out
SCALLOP = 0.40          # how far the web's edge hangs in between two spines, of its length
PAST = 1.16             # a spine's bare tip reaches this far past the web
MIDDLE = np.array([0.0, 6.0, -1.6])     # cm in the head's own frame (y back, z up): the fan's middle, and where it lies on the skull
PLANE = ((0, 5.2), (60, 6.6), (100, 6.9), (125, 6.0))
HIGH_MIDDLE = np.array([0.0, 6.0, 0.4])
HIGH_PLANE = ((0, 3.2), (45, 4.6), (75, 5.8), (100, 6.4), (125, 5.8))


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def ease(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Skin:
    """The skin's nearest spot and way out, from points strewn densely over it."""

    def __init__(self, p, t, near, each=24):
        t = t[near[t].all(1)]
        self.p, self.t = p, t
        rng = np.random.default_rng(1)
        u = rng.random((len(t), each, 2))
        u = np.where(u.sum(2, keepdims=True) > 1, 1 - u, u)
        w = np.concatenate([1 - u.sum(2, keepdims=True), u], 2)
        a = p[t]
        n = np.zeros_like(p)
        for i in range(3):
            np.add.at(n, t[:, i], np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]))
        n = unit(n)
        self.at = np.einsum("nek,nkc->nec", w, a).reshape(-1, 3)
        self.out = unit(np.einsum("nek,nkc->nec", w, n[t]).reshape(-1, 3))
        self.tree = cKDTree(self.at)
        self.scene = rs.EmbreeScene()
        TriangleMesh(self.scene, a.astype("f4"))

    def nearest(self, q, k=6):
        """The skin's height function round q: foot, way out, height."""
        shape = q.shape
        q = q.reshape(-1, 3)
        d, j = self.tree.query(q, k=k)
        w = 1 / (d + 0.02) ** 2
        w /= w.sum(1, keepdims=True)
        n = unit((self.out[j] * w[..., None]).sum(1))
        high = (((q[:, None] - self.at[j]) * n[:, None]).sum(2) * w).sum(1)
        return (q - n * high[:, None]).reshape(shape), n.reshape(shape), high.reshape(shape[:-1])

    def shoot(self, start, way):
        hit = self.scene.run(start.astype("f4"), way.astype("f4"), output=1)
        if (hit["primID"] < 0).any():
            raise SystemExit("frill: a spine misses the skin")
        return start + way * hit["tfar"][:, None]


def march(skin, root, way, length, lift, rows):
    """A line of its own length laid along the skin from each root, `lift` over it."""
    out = [root]
    p, d = root.copy(), way
    for i in range(1, rows):
        foot, n, _ = skin.nearest(p)
        d = unit(d - (d * n).sum(1, keepdims=True) * n)
        step = (length / (rows - 1))[:, None]
        q = p + d * step
        foot, n, _ = skin.nearest(q)
        q = foot + n * lift[:, i:i + 1]
        q = p + unit(q - p) * step
        d = unit(0.75 * unit(q - p) + 0.25 * way)
        out.append(q)
        p = q
    return np.stack(out, 1)


def between(a, b, share):
    """Half way from one pose to the other: every step of a line turned, none shortened."""
    da, db = np.diff(a, axis=1), np.diff(b, axis=1)
    size = np.linalg.norm(da, axis=2, keepdims=True) * (1 - share) + np.linalg.norm(db, axis=2, keepdims=True) * share
    d = unit(unit(da) * (1 - share) + unit(db) * share) * size
    first = a[:, :1] * (1 - share) + b[:, :1] * share
    return np.concatenate([first, first + np.cumsum(d, 1)], 1)


def roots(skin, turn):
    """Where the fan stands on the skull, by the angle from straight up (radians), and the way out from there."""
    high = getattr(skin, "high", False)            # a person's tall skull (lizh.py), not a lizard's low one
    depth = np.interp(np.abs(np.degrees(turn)), *np.array(HIGH_PLANE if high else PLANE).T)
    middle = HIGH_MIDDLE if high else MIDDLE
    radial = np.c_[np.sin(turn), np.zeros(len(turn)), np.cos(turn)]
    start = middle * [1, 0, 1] + np.c_[np.zeros(len(turn)), depth, np.zeros(len(turn))]
    return skin.shoot(start + radial * (16 if high else 11), -radial), radial       # from outside: there are lids and a mouth inside


def ridges(skin, step=0.05):
    """The raised lines over the forehead, from between and above the eyes up to where the fan's middle spines stand (men have the
    lines too). Points close together, five lines."""
    out = []
    for turn, x, y in ((0, 0.0, -1.2), (15, 1.25, 0.2), (-15, -1.25, 0.2), (31, 2.7, 1.6), (-31, -2.7, 1.6)):
        end = roots(skin, np.radians([float(turn)]))[0][0]
        s = np.linspace(0, 1, 12)[:, None]
        if getattr(skin, "high", False):        # up a steep forehead: rays towards the skull's middle, from the brow round to the crown
            heart = np.array([end[0] * 0.5, 6.0, 2.0])
            low = skin.shoot(np.array([[x * 0.75, -12.0, 0.5 + 0.75 * abs(x)]]), np.array([[0, 1.0, 0]]))[0]
            way = unit(unit(low - heart) * (1 - s) + unit(end - heart) * s)
            q = skin.shoot(heart + way * 18, -way)
            far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
            at = np.arange(0, far[-1], step)
            out.append(gaussian_filter1d(np.stack([np.interp(at, far, q[:, k]) for k in range(3)], 1), 5, axis=0, mode="nearest"))
            continue
        q = np.array([x, y, 9.0]) * (1 - s) + np.array([end[0], end[1], 9.0]) * s
        q[:, 0] += np.sign(x) * 0.25 * np.sin(np.pi * s[:, 0])
        q = skin.shoot(q, np.tile([0, 0, -1.0], (len(q), 1)))
        q = gaussian_filter1d(q, 1.0, axis=0, mode="nearest")
        far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
        at = np.arange(0, far[-1], step)
        out.append(np.stack([np.interp(at, far, q[:, k]) for k in range(3)], 1))
    return out


def frill(p, t, near, colour, long=1.0, skin=None):
    """p the shaped body in the head's own frame (cm), colour the coat's masks a point."""
    skin = skin or Skin(p, t, near)
    deg = np.array([s[0] for s in SPINES], float)
    size = np.array([s[1] for s in SPINES], float) * long
    spines = np.r_[-deg[:0:-1], deg]
    long_ = np.r_[size[:0:-1], size]
    count = len(spines)
    u = np.linspace(0, count - 1, (count - 1) * BETWEEN + 1)
    turn = np.radians(PchipInterpolator(np.arange(count), spines)(u))
    part = u - np.floor(u)                          # 0 on a spine, on to 1 at the next
    sag = np.sin(np.pi * part)
    whole = PchipInterpolator(np.arange(count), long_)(u)
    length = whole * (1 - SCALLOP * sag ** 0.75)
    root, radial = roots(skin, turn)
    root = gaussian_filter1d(root, 2.2, axis=0, mode="nearest")
    foot, n, _ = skin.nearest(root)
    root = foot - n * 0.10
    along = np.linspace(0, 1, ROWS)
    # Folded: back along the head and down the nape, the spines highest, the web tucked in between them.
    back = unit(np.c_[-0.10 * np.sin(turn), np.ones(len(turn)), -0.25 - 0.30 * np.cos(turn).clip(0)])
    lift = np.outer(0.34 - 0.20 * sag, ease(0, 0.18, along)) + np.outer(0.16 + 0.10 * (1 - sag), ease(0.3, 1, along))
    lift = lift + 0.28 * np.outer(ease(80, 105, np.degrees(np.abs(turn))), ease(0.2, 0.7, along))      # clear of the neck when the head turns
    flat = march(skin, root, back, length, lift, ROWS)
    hat = march(skin, root, back, length, np.outer(0.09 - 0.05 * sag, ease(0, 0.1, along)), ROWS)
    # Spread: straight out, leaning back, the web slack between the spines, the tips bent back a little.
    lean = np.radians(LEAN)
    way = unit(radial * np.cos(lean) + np.array([0, 1, 0]) * np.sin(lean) + 0.18 * n)
    rows = along[None, :, None]
    bend = 0.10 * length[:, None, None] * rows ** 2 * np.array([0, 1.0, 0])
    slack = 0.30 * (sag[:, None, None] * np.sin(np.pi * rows * 0.62)) * np.array([0, 1.0, 0])
    wide = root[:, None] + way[:, None] * length[:, None, None] * rows + bend + slack
    half = between(flat, wide, 0.5)
    half[..., 1] += 0.35 * np.outer(sag, np.sin(np.pi * along * 0.7))        # the web hangs in folds
    poses = {"flat": flat, "half": half, "open": wide, "hat": hat}
    columns = len(u)
    seat = cKDTree(p[near]).query(root)[1]
    seat = np.flatnonzero(near)[seat]
    grid = np.arange(columns * ROWS).reshape(columns, ROWS)
    faces = np.stack([grid[:-1, :-1], grid[1:, :-1], grid[1:, 1:], grid[:-1, 1:]], -1).reshape(-1, 4)
    gap = np.minimum(np.floor(u), count - 2)
    across = u - gap
    fold = np.where(gap % 2 == 0, across, 1 - across)       # mirrored from gap to gap, so it runs on over a spine
    strip = np.where(gap % 2 == 0, 0, 1)
    uv = np.stack(np.broadcast_arrays((strip * 0.5 + 0.004 + 0.492 * fold)[:, None], np.outer(length, along) / whole.max()), -1)
    masks = np.repeat(colour[seat][:, None], ROWS, 1)
    masks = gaussian_filter1d(masks, 1.5, axis=0, mode="nearest")
    out = dict(web_f=faces, web_uv=uv.reshape(-1, 2), web_t=np.tile(along, columns), web_c=masks.reshape(-1, 4), web_skin=np.repeat(seat, ROWS), web_shape=np.array([columns, ROWS]))
    for name, q in poses.items():
        out["web_" + name] = q.reshape(-1, 3)
    # The spines: round bone inside the web's edge, thick where they leave the skull, a bare sharp tip.
    ring, steps = 8, ROWS + 4
    turns = np.linspace(0, 2 * np.pi, ring, endpoint=False)
    s = np.r_[along, 1 + (PAST - 1) * np.linspace(0.25, 1, 4)] / PAST
    thick = (0.27 * (1 - s) ** 0.75 + 0.018) * (1 + 0.25 * ease(0.16, 0, s))
    bone = {k: [] for k in poses}
    for k in range(count):
        c = k * BETWEEN
        for name, q in poses.items():
            line = q[c].copy()
            line[0] -= n[c] * 0.35      # its root well under the skin
            tip = unit(line[-1] - line[-2] + 0.25 * (line[-1] - line[-2] - line[-2] + line[-3]))
            line = np.r_[line, line[-1] + tip * (length[c] * (PAST - 1) * np.linspace(0.25, 1, 4))[:, None]]
            d = unit(np.gradient(line, axis=0))
            a = q[min(c + 1, columns - 1)] - q[max(c - 1, 0)]
            a = np.r_[a, np.repeat(a[-1:], 4, 0)]
            side = unit(a - (a * d).sum(1, keepdims=True) * d)
            up = np.cross(side, d)
            r = thick * long_[k] / 5.5 * (0.45 if name == "hat" else 1.0)
            bone[name].append((line[:, None] + (side[:, None] * np.cos(turns)[None, :, None] + up[:, None] * np.sin(turns)[None, :, None] * (0.6 if name == "hat" else 1.0)) * r[:, None, None]).reshape(-1, 3))
    one = np.array([(i * ring + j, i * ring + (j + 1) % ring, (i + 1) * ring + (j + 1) % ring, (i + 1) * ring + j) for i in range(steps - 1) for j in range(ring)])
    each = steps * ring
    out.update(rib_f=np.concatenate([one + k * each for k in range(count)]), rib_t=np.tile(np.repeat(s, ring), count), rib_skin=np.repeat(seat[::BETWEEN], each),
               rib_c=np.repeat(colour[seat[::BETWEEN]], each, 0), rib_each=np.array(each), rib_root=root[::BETWEEN])
    for name in poses:
        out["rib_" + name] = np.concatenate(bone[name])
    return out


def web(path, size=1024, seed=4):
    """The thin skin's picture, two gaps side by side (U from one spine to the next, V from the skull to the tips), all of it linear:
    R the veins, G its creases and grain (height), B how thick it is, for the light that comes through."""
    from PIL import Image
    from scipy.ndimage import gaussian_filter
    rng = np.random.default_rng(seed)
    n = size // 2
    sheets = []
    for _ in range(2):
        vein = np.zeros((size, n), "f4")

        def branch(x, y, ax, ay, r, left, own=vein):
            while left > 0 and r > 0.35 and -4 < x < n + 4 and -4 < y < size + 4:
                R = int(np.ceil(r + 1.5))
                i0, j0 = int(y), int(x)
                i1, i2, j1, j2 = max(i0 - R, 0), min(i0 + R + 1, size), max(j0 - R, 0), min(j0 + R + 1, n)
                if i2 > i1 and j2 > j1:
                    ii, jj = np.mgrid[i1:i2, j1:j2]
                    cover = np.clip(r + 0.5 - np.hypot(ii - y, jj - x), 0, 1) * min(1, 0.45 + r / 5.0)
                    own[ii, jj] = np.maximum(own[ii, jj], cover)
                x, y = x + ax, y + ay
                a = np.arctan2(ay, ax) + rng.normal(0, 0.07)
                ax, ay = np.cos(a), np.sin(a)
                left -= 1
                r *= 0.9975
                if rng.random() < 0.015:
                    s = rng.choice((-1, 1)) * rng.uniform(0.45, 0.95)
                    branch(x, y, np.cos(a + s), np.sin(a + s), r * rng.uniform(0.5, 0.75), left * 0.6)

        for side in (0, 1):
            for v in np.linspace(0.02, 0.86, 9) + rng.normal(0, 0.015, 9):
                a = rng.uniform(0.75, 1.15)
                branch(side * (n - 1.0), v * size, np.cos(a) * (1 - 2 * side), np.sin(a), rng.uniform(4.5, 7.5), 420)
        for x in rng.uniform(0.2, 0.8, 5):
            branch(x * n, 0, rng.normal(0, 0.2), 1, rng.uniform(5.0, 8.0), 620)
        y, x = np.mgrid[0:size, 0:n].astype("f4")
        crease = np.zeros((size, n), "f4")
        for _k in range(46):      # fine wrinkles along the web, as in a folded fan
            c, w, bend, ph = rng.uniform(0, n), rng.uniform(1.5, 4), rng.uniform(3, 16), rng.uniform(0, 6)
            crease = np.maximum(crease, np.exp(-((x - c - bend * np.sin(y / size * rng.uniform(3, 8) + ph)) / w) ** 2) * rng.uniform(0.3, 1) * np.clip(np.sin(y / size * np.pi * rng.uniform(1, 2) + ph), 0, 1))
        pebble = gaussian_filter(rng.normal(size=(size, n)), 2.2)
        pebble = pebble / pebble.std()
        mottled = gaussian_filter(rng.normal(size=(size, n)), 28)
        mottled = mottled / mottled.std()
        # Fine scales, larger towards the skull: a net of creases over the skin.
        seeds = rng.random((2600, 2)) * [n + 40, size + 40] - 20
        seeds = seeds[rng.random(len(seeds)) < np.clip(0.35 + seeds[:, 1] / size, 0, 1)]
        far = cKDTree(seeds * [1, 0.62]).query(np.stack([x, y * 0.62], -1).reshape(-1, 2), k=2)[0].reshape(size, n, 2)
        cell = ease(0.5, 6.0, far[..., 1] - far[..., 0]).astype("f4")
        vein = np.maximum(vein, 0.30 * (1 - cell))
        high = np.clip(0.30 + 0.34 * cell + 0.30 * gaussian_filter(vein, 1.2) - 0.22 * crease + 0.07 * pebble, 0, 1)
        edge = np.exp(-np.minimum(x, n - 1 - x) / (0.07 * n))
        thick = np.clip(0.22 + 0.14 * cell + 0.45 * edge + 0.5 * np.exp(-y / size / 0.14) + 0.35 * gaussian_filter(vein, 0.8) + 0.13 * mottled, 0, 1)
        sheets.append(np.stack([vein, high, thick], -1))
    im = np.concatenate(sheets, 1)
    Image.fromarray((np.clip(im[::-1], 0, 1) * 255 + 0.5).astype("u1")).save(path)
