"""Do the eyes of a race look straight ahead? Any race, any face (docs/design/eyes.md "Eyes that sit right").

From the front, as a person who stands before it sees it: which part of the eyeball shows between the lids (skin that hangs over it counts), and where in
that part the iris sits. The ball itself points straight ahead and the game turns only the picture on it, so an eye looks crossed when the ball sits too far
towards the nose for its lids. `python3 tools/makehuman/mh_eyes.py <MakeHuman data> [race ...]` prints a table; tools/tests/test_races.py holds the limits.
`python3 tools/makehuman/mh_eyes.py <MakeHuman data> set` writes the shape that sets a plain person's eyes right (assets/mh_races/*_human_eyes)."""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_builds   # noqa: E402
import mh_races    # noqa: E402

BALL = {1: np.arange(14598, 14670), -1: np.arange(14670, 14742)}       # MakeHuman's own marks of the eyeballs (helper-l-eye, helper-r-eye)
RIM = {1: np.arange(13352, 13380), -1: np.arange(6756, 6784)}                 # the edge of the lids, all round the eye
IRIS = 0.0059        # metres: how wide the iris is from its middle (MhEye: .111 of the texture on a ball of 1.44 cm)
STEP = 0.0002
OFF = 0.0010         # metres the iris may stand off the middle of what shows of the eye


def triangles(human):
    f = np.asarray(human.faces)[:, :4]
    return np.concatenate([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])


def ball(p, side):
    """(middle, radius) of the eyeball."""
    e = p[BALL[side]]
    return (e.max(0) + e.min(0)) / 2, np.ptp(e[:, 0]) / 2


def shows(p, tri, centre, radius, reach=0.024):
    """What of the ball is seen from the front: (x, z of the grid, seen or not)."""
    n = int(reach / STEP)
    gx, gz = centre[0] + np.arange(-n, n + 1) * STEP, centre[2] + np.arange(-n, n + 1) * STEP
    depth = np.full((len(gz), len(gx)), 1e9)
    q = p[tri]
    lo, hi = q.min(1), q.max(1)
    near = (hi[:, 0] > gx[0]) & (lo[:, 0] < gx[-1]) & (hi[:, 2] > gz[0]) & (lo[:, 2] < gz[-1]) & (lo[:, 1] < centre[1])
    for a, b, c in q[near]:
        i0, i1 = np.searchsorted(gx, [min(a[0], b[0], c[0]), max(a[0], b[0], c[0])])
        j0, j1 = np.searchsorted(gz, [min(a[2], b[2], c[2]), max(a[2], b[2], c[2])])
        if i0 == i1 or j0 == j1:
            continue
        x, z = np.meshgrid(gx[i0:i1], gz[j0:j1])
        d = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])
        if abs(d) < 1e-14:
            continue
        u = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / d
        v = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / d
        y = np.where((u >= 0) & (v >= 0) & (u + v <= 1), a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]), 1e9)
        depth[j0:j1, i0:i1] = np.minimum(depth[j0:j1, i0:i1], y)
    x, z = np.meshgrid(gx, gz)
    r2 = (x - centre[0]) ** 2 + (z - centre[2]) ** 2
    front = centre[1] - np.sqrt(np.maximum(radius ** 2 - r2, 0))
    return x, z, (r2 < radius ** 2) & (front < depth)


def middle(x, z, seen, side):
    """(inner end, outer end, middle, foot, top) of the part that shows, x counted away from the nose. The last thin bit of each corner, where the eye
    is under 1.2 mm open, is left out: nobody sees white there."""
    high = seen.sum(0) * STEP
    cols = np.nonzero(high > 0.0012)[0]
    if len(cols) < 5:
        return None
    out = np.sort(x[0, cols] * side)
    rows = z[:, 0][seen.any(1)]
    return out[0], out[-1], (out[0] + out[-1]) / 2, rows.min(), rows.max()


def measure(p, tri, side=1):
    """{off, inner, outer, up}: metres the iris stands outward of the middle, white on the nose's side and on the outer side, iris over the middle."""
    c, r = ball(p, side)
    m = middle(*shows(p, tri, c, r), side)
    if m is None:
        return None
    at = c[0] * side
    return {"off": at - m[2], "inner": at - IRIS - m[0], "outer": m[1] - at - IRIS, "up": c[2] - (m[3] + m[4]) / 2, "wide": m[1] - m[0], "open": m[4] - m[3]}


def apart(human):
    """How far a plain person's lids stand off the ball, all round (metres, by RIM): the corner by the nose 3 mm, the rest 1 to 2."""
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE["f"]))
    c, r = ball(p, 1)
    return {1: np.linalg.norm(p[RIM[1]] - c, axis=1) - r, -1: np.linalg.norm(p[RIM[-1]] - ball(p, -1)[0], axis=1) - r}


def where(p, tri, gap, first, rise=0.0004):
    """{side: the ball's middle} that the lids of `p` ask for: the iris in the middle of what shows of the eye (at `first`, before the lids lie round it: in
    the middle of their rim) and a hair above its half, the ball as deep as the outer half of the lids has it. The two sides alike."""
    out, up, at, deep = [], [], {}, []
    for side in (1, -1):
        c, r = ball(p, side)
        w = p[RIM[side]]
        m = None if first else measure(p, tri, side)
        out.append(m["off"] if m else c[0] * side - (w[:, 0].max() + w[:, 0].min()) / 2 * side)
        up.append(m["up"] - rise if m else c[2] - (w[:, 2].max() + w[:, 2].min()) / 2)
    for side in (1, -1):
        c, r = ball(p, side)
        w = p[RIM[side]]
        c = c - [np.mean(out) * side, 0, np.mean(up)]
        d2 = ((w - c)[:, [0, 2]] ** 2).sum(1)
        outer = w[:, 0] * side > c[0] * side
        deep.append(np.median((w[:, 1] + np.sqrt(np.maximum((r + gap[side]) ** 2 - d2, 1e-6)))[outer]))
        at[side] = c
    for side in (1, -1):
        at[side][1] = np.mean(deep)
    return at


def seated(human, p, reach=0.020, rounds=8, rise=0.0004):
    """A reshaped head with its eyes set right: lids that lie round the ball, as a plain person's do (only their depth changes, so the face looks the same from
    the front), the skin about them following smoothly, and the ball in the middle. A head fitted to pictures has no measure for how deep the corner by
    the nose lies; left too far forward the inner half of the eye sinks into a dark hole and the person looks crossed."""
    from scipy.sparse import coo_matrix, diags
    from scipy.sparse.linalg import spsolve
    from scipy.spatial import cKDTree
    n, tri, gap, q = mh_builds.SKIN, triangles(human), apart(human), p.copy()
    rim = np.concatenate([RIM[1], RIM[-1]])
    far = cKDTree(p[rim]).query(p[:n])[0]
    free = np.nonzero((far < reach) & (np.abs(p[:n, 0]) > 0.005))[0]
    e = human.edges
    link = coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(n, n)).tocsr()
    lap = diags(np.ones(n)) - diags(1.0 / human.degree[:, 0]) @ link
    stiff = (lap.T @ lap).tocsr()
    inner = np.setdiff1d(free, rim)
    for i in range(rounds):
        at = where(q, tri, gap, i == 0, rise)
        dy = np.zeros(n)
        for side in (1, -1):
            r = ball(q, side)[1]
            q[BALL[side]] += at[side] - ball(q, side)[0]
            w = q[RIM[side]]
            d2 = ((w - at[side])[:, [0, 2]] ** 2).sum(1)
            dy[RIM[side]] = at[side][1] - np.sqrt(np.maximum((r + gap[side]) ** 2 - d2, 1e-6)) - w[:, 1]
        dy[inner] = spsolve(stiff[inner][:, inner].tocsc(), -(stiff[inner][:, rim] @ dy[rim]))
        dy[inner] = np.clip(dy[inner], min(dy[rim].min(), 0), max(dy[rim].max(), 0))
        q[:n, 1] += dy
        if i and np.abs(dy).max() < 2e-4:
            break
    return q


# A person's lids, mm: how far over the lid's edge the fold lies (in the middle), how deep, how much the skin above hangs over it, how much the upper
# lid is lowered and its highest place moved towards the nose, how far the lower one sinks at its outer third.
LIDS = {"f": dict(at=3.6, deep=1.5, hood=0.55, down=0.45, peak=0.35, sink=0.35), "m": dict(at=2.8, deep=1.4, hood=0.95, down=0.65, peak=0.20, sink=0.25)}


def folded(human, p, at, deep, hood, down, peak, sink):
    """The lids as skin that folds: a crease above the upper lid's edge that runs out at both corners, the lid's own soft roll under it, the skin above
    hanging a little over it. MakeHuman's lids are smooth, so its people stare. Species with other lids give other numbers."""
    import eye_pieces as EP
    n, q, mir = mh_builds.SKIN, p.copy(), EP.mirror(p)
    e, rim = human.edges, set(EP.UPPER) | set(EP.LOWER)
    near = [[] for _ in range(n)]
    for a, b in e:
        near[a].append(b)
        near[b].append(a)
    start = int(np.argmin(np.linalg.norm(p[:n] - (p[EP.UPPER[0]] + [0, -0.02, 0.03]), axis=1)))
    face, todo = {start}, [start]            # the outside of the face: everything reached without stepping over the lids' edge
    while todo:
        for b in near[todo.pop()]:
            if b not in face and b not in rim:
                face.add(b)
                todo.append(b)
    ids = np.array(sorted(i for i in face | rim if abs(p[i, 0] - p[EP.UPPER, 0].mean()) < 0.028 and abs(p[i, 2] - p[EP.UPPER, 2].mean()) < 0.024))
    w, mm = p[ids], 1000.0
    up, low = p[EP.UPPER], p[EP.LOWER]
    t = np.clip((w[:, 0] - up[0, 0]) / (up[-1, 0] - up[0, 0]), -0.25, 1.25)
    h = (w[:, 2] - np.interp(w[:, 0], up[:, 0], up[:, 2])) * mm
    k = (np.interp(w[:, 0], low[:, 0], low[:, 2]) - w[:, 2]) * mm
    along = np.interp(t, [-0.05, 0.12, 0.35, 0.75, 1.0, 1.12], [0.0, 0.55, 1.0, 1.0, 0.70, 0.0])
    line = at * np.interp(t, [0.0, 0.15, 0.45, 0.8, 1.05], [0.55, 0.80, 1.0, 0.95, 0.70])
    bell = lambda x, s: np.exp(-(x / s) ** 2)      # noqa: E731
    fall = lambda x, s: np.where(x <= 0, 1.0, np.exp(-(np.maximum(x, 0) / s) ** 2))      # noqa: E731
    outside = np.array([i not in rim for i in ids])
    d = np.zeros((len(ids), 3))
    d[:, 1] += outside * (h > 0.2) * along * (deep * bell(h - line, 0.85) - 0.35 * bell(h - line * 0.42, line * 0.40) - 0.9 * hood * bell(h - line - 2.3, 1.7))
    d[:, 2] += outside * -along * hood * bell(h - line - 1.7, 1.5)
    lift = (peak * bell(t - 0.40, 0.22) - down * np.sin(np.pi * np.clip(t, 0, 1)) ** 0.7) * fall(h, 2.6)
    d[:, 2] += np.where(h > -0.9, lift, 0)
    d[:, 2] -= np.where(k > -0.9, sink * bell(t - 0.66, 0.20) * fall(k, 3.0), 0)
    d[:, 1] += outside * 0.45 * np.sin(np.pi * np.clip(t, 0, 1)) * bell(k - 5.2, 1.3) * (k > 1)          # the soft furrow under the lower lid
    q[ids] += d / mm
    q[mir[ids]] += d / mm * [-1, 1, 1]
    return q


def people(human, race, sex):
    """(name, all of MakeHuman's points) of every face a race has, uneven sides not counted. race None: plain people."""
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    if race is None:
        yield "plain", p
        return
    made = mh_races.shapes(human, race, sex)
    base = p + mh_races.usual(made)
    faces = sorted(k for k in made if k.startswith("face"))
    if not faces:
        yield "all", base
    for f in faces:
        yield f, base + made[f]


def main(data, races):
    human, bad = mh_builds.Human(data), 0
    tri = triangles(human)
    for race in races or [None] + list(mh_races.RACES):
        for sex in "fm":
            for name, p in people(human, race, sex):
                for side in (1, -1):
                    m = measure(p, tri, side)
                    wrong = m is None or abs(m["off"]) > OFF
                    bad += wrong
                    print(f"{race or 'human':8} {sex} {name:6} {'left ' if side > 0 else 'right'} ",
                          "shut" if m is None else " ".join(f"{k} {v * 1000:5.1f}" for k, v in m.items()), "  CROSSED OR WALL-EYED" if wrong else "")
    return bad


# What a face needs to read as bone under skin and not as a balloon: the groove over the lip, the edge of the lips, cheekbones, the bridge of the nose, the jaw. MakeHuman's
# own shapes, a little of each, the same for everybody of a sex: whose face it is stays with the real faces and the sliders. "x-" names a pair.
FORM = {
    "f": {"mouth-philtrum-volume-incr": 0.55, "mouth-cupidsbow-incr": 0.50, "mouth-lowerlip-volume-incr": 0.15, "x-cheek-bones-incr": 0.35, "x-cheek-inner-decr": 0.20,
          "nose-width1-decr": 0.40, "nose-width2-decr": 0.35, "nose-point-width-decr": 0.25, "nose-scale-vert-decr": 0.18, "chin-width-decr": 0.12, "chin-bones-incr": 0.10},
    "m": {"mouth-philtrum-volume-incr": 0.28, "mouth-cupidsbow-incr": 0.35, "x-cheek-bones-incr": 0.45, "x-cheek-volume-decr": 0.25, "x-cheek-inner-decr": 0.15,
          "nose-width1-decr": 0.40, "nose-width2-decr": 0.30, "nose-point-width-decr": 0.20, "nose-scale-vert-decr": 0.18, "chin-bones-incr": 0.35, "chin-prominent-incr": 0.15},
}


def form(human, p, sex):
    """How far FORM moves each point (metres). The eyes keep out of it: seated() has set them to the tenth of a millimetre."""
    d = np.zeros_like(p)
    for name, much in FORM[sex].items():
        for n in ([name.replace("x-", s + "-", 1) for s in "lr"] if name.startswith("x-") else [name]):
            d += mh_builds.metres(human.target(n, much))
    for s in (1, -1):
        d *= np.interp(np.linalg.norm(p - ball(p, s)[0], axis=1), [0.021, 0.032], [0.0, 1.0])[:, None]
    return d


def set_right(data):
    """The plain man's and woman's own shape "EyesSet" (creator.json): seated() on MakeHuman's own faces and their form(), worn while "Lifelike people" is ticked."""
    import gzip
    human = mh_builds.Human(data)
    tri = triangles(human)
    for sex in "fm":
        p = next(people(human, None, sex))[1]
        q = seated(human, folded(human, p, **LIDS[sex]), rise=0.0010)
        q = q + form(human, q, sex)
        u = mh_builds.units(q - p)
        at = np.nonzero(np.abs(u).max(1) > 5e-4)[0]
        with gzip.GzipFile(os.path.join(mh_races.OUT, f"{sex}_human_eyes.target.gz"), "wb", mtime=0) as f:
            f.write(("# Rim3D: a plain person's eyes in the middle of their lids, tools/makehuman/mh_eyes.py\n" + "".join("%d %.4g %.4g %.4g\n" % (i, *u[i]) for i in at)).encode())
        m = measure(q, tri)
        print(sex, len(at), "points, up to %.1f mm;" % (np.linalg.norm(q - p, axis=1).max() * 1000), "the iris now stands %.2f mm off" % (m["off"] * 1000))


if __name__ == "__main__":
    if sys.argv[2:] == ["set"]:
        sys.exit(set_right(sys.argv[1]))
    sys.exit(1 if main(sys.argv[1], sys.argv[2:]) else 0)
