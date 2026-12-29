"""The small wet things round every eye, one asset for all people and races (docs/design/eyes.md "Eye pieces"): a thin wet line where the lower lid meets the
eyeball, a soft shadow under the upper lid, and the pink corner by the nose. Every point hangs on two or three points of the lids' own edge, so the pieces fit
any head, race, uneven face and body build, and go along when the lids close.

`python3 tools/makehuman/eye_pieces.py <MakeHuman data>` writes assets/eye_pieces/ (MakeHuman clothes: obj, mhclo, mhmat). Which piece a point belongs to is
in its texture place: u 0..1 the wet line, 1..2 the shadow, 2..3 the corner, 3..4 the lining behind it and at
the outer corner (u along the lid from the nose, v from the lid's edge inwards)."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_builds   # noqa: E402
import mh_eyes     # noqa: E402

OUT = os.path.join(HERE, "..", "..", "assets", "eye_pieces")
NAME = "eyelash_pieces"       # "eyelash": every rule in the game that leaves lashes alone (blood, gore, fur, cut-off heads) leaves these alone too
# The lids' edge from the corner by the nose to the outer one, the person's left eye.
UPPER = [13365, 13363, 13364, 13369, 13371, 13359, 13352, 13353, 13358, 13357, 13356, 13355, 13354, 13377]
LOWER = [13365, 13360, 13361, 13362, 13378, 13367, 13368, 13370, 13372, 13373, 13374, 13366, 13379, 13375, 13376, 13377]
ALONG = 28          # places along a lid
SCALES = {"x_scale": (5399, 11998, 0), "z_scale": (962, 5320, 1), "y_scale": (791, 881, 2)}      # MakeHuman's own: the head's width, depth (its z) and height (its y); last: our axis
MM = 0.001


def mirror(p):
    from scipy.spatial import cKDTree
    n = mh_builds.SKIN
    return cKDTree(p[:n]).query(p[:n] * [-1, 1, 1])[1]


def along(p, line, n=ALONG):
    """n places evenly along a lid's edge: [(a, b, share of b)] and how far along (0..1)."""
    w = p[line]
    at = np.r_[0, np.cumsum(np.linalg.norm(np.diff(w, axis=0), axis=1))]
    out = []
    for t in np.linspace(0, 1, n):
        i = min(np.searchsorted(at, t * at[-1], "right") - 1, len(line) - 2)
        out.append((line[i], line[i + 1], float((t * at[-1] - at[i]) / (at[i + 1] - at[i]))))
    return out, np.linspace(0, 1, n)


def pieces(p):
    """Points [(three of MakeHuman's points, their shares, offset in metres (x away from the nose, y back, z up))], faces, texture places: one eye."""
    pts, faces, uv = [], [], []

    def grid(rows, across, first):
        n = len(rows[0])
        base = len(pts)
        for j, row in enumerate(rows):
            for i, one in enumerate(row):
                pts.append(one)
                uv.append((first + 0.01 + 0.98 * i / (n - 1), across[j]))
        for j in range(len(rows) - 1):
            for i in range(n - 1):
                a = base + j * n + i
                faces.append((a, a + 1, a + n + 1, a + n))

    low, t = along(p, LOWER)
    thin = np.clip(np.minimum(t, 1 - t) / 0.10, 0, 1) ** 0.5       # runs out at both corners
    # The wet line: from the lid's edge up on to the ball in a hollow curve, its last row inside the ball so that no gap shows.
    curve = [(0.10, 0.0), (0.45, 0.22), (0.95, 0.60), (1.6, 1.15), (2.6, 1.55)]       # mm back, mm up
    grid([[((a, b, b), (1 - s, s, 0.0), (0, back * MM, up * MM * (0.35 + 0.65 * k))) for (a, b, s), k in zip(low, thin)] for back, up in curve],
         np.linspace(0, 1, len(curve)), 0.0)
    # The shadow: from just inside the upper lid's edge down the front of the ball, a share of the way to the lower lid, so it closes up with the eye.
    up, t = along(p, UPPER)
    low, _ = along(p, LOWER)
    thin = np.clip(np.minimum(t, 1 - t) / 0.16, 0, 1) ** 0.7
    middle, radius = mh_eyes.ball(p, 1)
    rows = [[((a, b, b), (1 - s, s, 0.0), (0, 0.45 * MM, 0.35 * MM)) for a, b, s in up]]
    for share in (0.05, 0.13, 0.24, 0.38):
        row = []
        for (a, b, s), (c, d, r), k in zip(up, low, thin):
            w = share * (0.3 + 0.7 * k)
            hang = np.array([(1 - w) * (1 - s), (1 - w) * s, w])
            on = c if r < 0.5 else d
            place = (1 - w) * (p[a] * (1 - s) + p[b] * s) + w * (p[c] * (1 - r) + p[d] * r)
            deep = radius ** 2 - (place[0] - middle[0]) ** 2 - (place[2] - middle[2]) ** 2
            place[1] = min(place[1] + 0.2 * MM, middle[1] - np.sqrt(max(deep, 0)) - 0.25 * MM)       # a quarter of a millimetre in front of the ball
            row.append(((a, b, on), hang, place - hang @ p[[a, b, on]]))
        rows.append(row)
    grid(rows, np.linspace(0, 1, len(rows)), 1.0)
    # The corner by the nose: between the two lids, a little cushion that bulges forward.
    n, m = 9, 7
    share = np.linspace(0, 0.19, n)

    def spot(line, f):
        w = p[line]
        at = np.r_[0, np.cumsum(np.linalg.norm(np.diff(w, axis=0), axis=1))]
        i = min(np.searchsorted(at, f * at[-1], "right") - 1, len(line) - 2)
        return line[i], line[i + 1], float((f * at[-1] - at[i]) / (at[i + 1] - at[i]))
    base = len(pts)
    for i, f in enumerate(share):
        (a, b, s), (c, d, r) = spot(UPPER, f), spot(LOWER, f)
        for j in range(m):
            v = j / (m - 1)
            bulge = np.sin(np.pi * v) * np.sin(np.pi * min(i / (n - 1) * 1.15, 1.0)) ** 0.7
            back = 0.55 + 1.6 * (i / (n - 1)) ** 2 - 0.55 * bulge
            pts.append(((a, b, c, d), ((1 - v) * (1 - s), (1 - v) * s, v * (1 - r), v * r), (0, back * MM, 0)))
            uv.append((2.01 + 0.98 * i / (n - 1), v))
    for i in range(n - 1):
        for j in range(m - 1):
            a = base + i * m + j
            faces.append((a, a + 1, a + m + 1, a + m))
    # The lining: at both corners the opening is wider than the eyeball on wide eyes; pink, wet, and running in behind the ball, so skin never shows there.
    for ends in (np.linspace(0.02, 0.30, n), np.linspace(0.99, 0.72, n)):
        base = len(pts)
        for i, f in enumerate(ends):
            (a, b, s), (c, d, r) = spot(UPPER, f), spot(LOWER, f)
            for j in range(m):
                v = j / (m - 1)
                pts.append(((a, b, c, d), ((1 - v) * (1 - s), (1 - v) * s, v * (1 - r), v * r), (0, (0.9 + 3.6 * i / (n - 1)) * MM, 0)))
                uv.append((3.01 + 0.98 * i / (n - 1), v))
        for i in range(n - 1):
            for j in range(m - 1):
                a = base + i * m + j
                q = (a, a + 1, a + m + 1, a + m)
                faces.append(q if ends[0] < 0.5 else q[::-1])
    return pts, faces, uv


def three(point):
    """MakeHuman's clothes hang a point on three points: of four, the two lightest neighbours are laid on the nearer end."""
    ids, w, off = point
    if len(ids) == 3:
        return ids, w, off
    a, b, c, d = ids
    up, low = w[0] + w[1], w[2] + w[3]
    if up >= low:
        return (a, b, c if w[2] >= w[3] else d), (w[0], w[1], low), off
    return (a if w[0] >= w[1] else b, c, d), (up, w[2], w[3]), off


def both(p):
    """The two eyes: points (ids, shares, offset), faces, texture places."""
    pts, faces, uv = pieces(p)
    # what laying on three points shifts goes into the offset, so the shape on the plain head is the one meant
    left = []
    for pt in pts:
        want = sum(s * p[i] for i, s in zip(pt[0], pt[1])) + np.array(pt[2])
        ids, w, _ = three(pt)
        left.append((ids, w, want - sum(s * p[i] for i, s in zip(ids, w))))
    m = mirror(p)
    right = [(tuple(int(m[i]) for i in ids), w, off * [-1, 1, 1]) for ids, w, off in left]
    k = len(left)
    return left + right, faces + [tuple(i + k for i in f[::-1]) for f in faces], uv + uv


def size(p, plain):
    """How the offsets grow with a head, x, y, z, as MakeHuman does it."""
    span = {k: abs(p[a][ax] - p[b][ax]) / abs(plain[a][ax] - plain[b][ax]) for k, (a, b, ax) in SCALES.items()}
    return np.array([span["x_scale"], span["z_scale"], span["y_scale"]])


def on(p, plain, made=None):
    """The pieces on any body: (points, faces, texture places)."""
    pts, faces, uv = made or both(plain)
    ids, w, off = (np.array([q[i] for q in pts]) for i in range(3))
    return (p[ids] * w[..., None]).sum(1) + off * size(p, plain), faces, np.array(uv)


def look(uv):
    """What M_MH_EyePieces (MakeHumanArtCommandlet.cpp) draws at a texture place: colour (linear), how much it covers, how much it shines. Change both."""
    u, v = np.asarray(uv)[:, 0], np.asarray(uv)[:, 1]
    st = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))      # noqa: E731
    which = np.floor(u)
    out = np.zeros((len(u), 5))
    wet, shade, corner, lining = (which == i for i in range(4))
    out[wet] = np.c_[np.tile([0.46, 0.22, 0.18], (wet.sum(), 1)), 0.88 * (1 - st(0.25, 0.90, v[wet])), np.ones(wet.sum())]
    out[shade] = np.c_[np.tile([0.020, 0.010, 0.007], (shade.sum(), 1)), 0.72 * (1 - v[shade]) ** 1.4, np.zeros(shade.sum())]
    k = u[corner] - 2
    out[corner] = np.c_[np.array([0.50, 0.21, 0.18]) * (0.45 + 0.55 * np.sin(np.pi * v[corner]) ** 0.7)[:, None], 1 - st(0.45, 1.0, k), 1 - st(0.6, 1.0, k)]
    out[lining] = np.c_[np.tile([0.30, 0.13, 0.11], (lining.sum(), 1)), np.ones(lining.sum()), np.full(lining.sum(), 0.6)]
    return out


def write(plain):
    pts, faces, uv = both(plain)
    where, _, _ = on(plain, plain, (pts, faces, uv))
    os.makedirs(OUT, exist_ok=True)
    unit = where * 10       # MakeHuman's tenths of a metre, y up, z forward
    with open(os.path.join(OUT, NAME + ".obj"), "w", newline="\n") as f:
        f.write("# tools/makehuman/eye_pieces.py\n" + "".join("v %.5f %.5f %.5f\n" % (x, z, -y) for x, y, z in unit) + "".join("vt %.4f %.4f\n" % t for t in uv)
                + "g eyelash_pieces\n" + "".join("f " + " ".join("%d/%d" % (i + 1, i + 1) for i in q) + "\n" for q in faces))
    with open(os.path.join(OUT, NAME + ".mhclo"), "w", newline="\n") as f:
        f.write(f"# tools/makehuman/eye_pieces.py\nbasemesh hm08\nmaterial {NAME}.mhmat\nname {NAME}\nobj_file {NAME}.obj\n")
        for k, (a, b, ax) in SCALES.items():
            f.write("%s %d %d %.4f\n" % (k, a, b, abs(plain[a][ax] - plain[b][ax]) * 10))
        f.write("z_depth 6\n\nverts 0\n")
        for ids, w, off in pts:
            f.write("%5d %5d %5d %.5f %.5f %.5f %.5f %.5f %.5f\n" % (*ids, *w, off[0] * 10, off[2] * 10, -off[1] * 10))
    with open(os.path.join(OUT, NAME + ".mhmat"), "w", newline="\n") as f:
        f.write(f"# tools/makehuman/eye_pieces.py; the game's own material: M_MH_EyePieces (MakeHumanArtCommandlet.cpp)\nname {NAME}\n\n"
                "diffuseColor 0.80 0.55 0.50\nspecularColor 1 1 1\nshininess 0.9\nopacity 0.5\ntransparent True\n")
    print(len(pts), "points", len(faces), "faces")


if __name__ == "__main__":
    human = mh_builds.Human(sys.argv[1])
    write(mh_builds.metres(human.rest + human.macro(**mh_builds.BASE["f"])))
