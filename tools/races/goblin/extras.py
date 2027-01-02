"""What a goblin has beside its skin: small sharp lower teeth, dark nails, eyes of its own colours. By rule on any goblin's own head and hands."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, ".."), os.path.join(HERE, "..", "..", "makehuman")]
import mh_builds     # noqa: E402
import mh_eyes       # noqa: E402
import mh_races      # noqa: E402
import parts         # noqa: E402

# Irises: yellow most, then amber, ember red, a pale green (linear)
IRISES = [(40, (0.62, 0.42, 0.035)), (28, (0.50, 0.19, 0.022)), (16, (0.42, 0.055, 0.018)), (16, (0.34, 0.42, 0.10))]
# Lower teeth that stand over the upper lip, each side: how far from the middle of the mouth (share of its half width), length and thickness in metres
TEETH = {"m": [(0.50, 0.0125, 0.0027), (0.31, 0.0060, 0.0019)], "f": [(0.50, 0.0078, 0.0021)]}


class Skin(parts.Skin):
    """parts.py's view of a skin, for a figure that is no race of the list yet."""

    def __init__(self, human, sex, p):
        self.plain = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
        self.p, f = p, human.faces
        c = p[:mh_builds.SKIN]
        n = np.cross(c[f[:, 2]] - c[f[:, 0]], c[f[:, 3]] - c[f[:, 1]])
        self.n = np.zeros_like(c)
        for i in range(4):
            np.add.at(self.n, f[:, i], n)
        self.n = parts.unit(self.n)
        self.head = mh_races.Head(human, self.plain)
        self.joint = {b: p[v].mean(0) for b, v in human.joint_verts.items()}
        self.faces = f


def seam(human, skin):
    """Where the lips meet, from one corner to the other: [(x share -1..1, point)], on this head."""
    lips = np.load(os.path.join(HERE, "..", "..", "makehuman", "skin_rules_mesh.npz"))["lips"].astype(int)
    q = skin.head.to(skin.plain[:mh_builds.SKIN])[lips]
    out = []
    half = np.abs(q[:, 0]).max()
    for x in np.linspace(-0.9, 0.9, 19):
        near = np.abs(q[:, 0] / half - x) < 0.10
        front = q[near, 1].min()
        low = near & (q[:, 1] < front + 0.9)
        up, down = low & (q[:, 2] > np.median(q[low, 2])), low & (q[:, 2] <= np.median(q[low, 2]))
        out.append((x, (skin.p[lips[up]].mean(0) + skin.p[lips[down]].mean(0)) / 2, lips[low][skin.p[lips[low]][:, 1].argmin()]))
    return out


def teeth(human, skin, sex, rows=20, around=12):
    line, out = seam(human, skin), []
    for share, tall, thick in TEETH[sex]:
        for side in (1, -1):
            x, at, root = min(line, key=lambda q: abs(q[0] - share * side))
            tall_ = tall * (1.0 if side > 0 else 0.82)        # no two alike
            a = at + np.array([0, 0.0030, -0.0050])
            way = np.array([side * 0.16, -0.18, 1.0])
            path = parts.bezier([a, a + way * tall_ * 0.5 + [0, -0.0042, 0], a + way * (tall_ + 0.005) + [0, -0.0030, 0]], rows)
            t = np.linspace(0, 1, rows)
            size = thick * np.clip(1 - t ** 2.0, 0, 1) ** 0.7 * (1 + 0.05 * parts.wobble(t * 9, 5 + side)) + 0.00025
            p, f, uv, _ = parts.tube(path, np.tile([1.0, 0, 0], (rows, 1)), size, size * 0.9, around)
            tone = np.array([0.62, 0.50, 0.30]) * (1 - 0.55 * parts.step(0.75, 0.25, t))[:, None] * (0.95 + 0.1 * parts.wobble(t * 14, 9 + side))[:, None]
            out.append(parts.piece(p, f, uv, np.r_[np.repeat(tone, around, 0), tone[-1:]], int(root), "tusk", "head"))
    return out


def nails(skin):
    dark = (0.055, 0.042, 0.030)
    return parts.claws(skin, "fingernails", 0.0042, 0.0017, 0.55, 0.45, 1.0, tone=dark) + parts.claws(skin, "toenails", 0.0030, 0.0020, 0.40, 0.45, 1.0, tone=dark)


def eyes(p, iris, wide=0.50, pupil=0.17, white=(0.50, 0.42, 0.27)):
    """The ball with a dished iris and the clear skin over it, as the game's eye is built (docs/design/eyes.md)."""
    n1, n2, st = 150, 160, parts.step
    u = np.r_[np.linspace(0, wide * 1.15, 70), np.linspace(wide * 1.15, 2.2, n1 - 69)[1:]]
    a, th = np.meshgrid(u, np.linspace(0, 2 * np.pi, n2, endpoint=False), indexing="ij")
    g = np.stack([np.sin(a) * np.cos(th), -np.cos(a), np.sin(a) * np.sin(th)], -1)
    faces = [(i * n2 + j, i * n2 + (j + 1) % n2, (i + 1) * n2 + (j + 1) % n2, (i + 1) * n2 + j) for i in range(n1 - 1) for j in range(n2)]

    def rays(k, seed):
        r = np.random.default_rng(seed).random(k)
        return np.interp(th, np.linspace(0, 2 * np.pi, k + 1), np.r_[r, r[0]])
    r = a / wide
    ray = 0.45 * rays(170, 1) + 0.35 * rays(61, 2) + 0.2 * rays(23, 3)
    col = np.array(iris) * (0.45 + 1.25 * ray * st(0.25, 0.75, r))[..., None]
    col = col * (1 - 0.35 * st(0.5, 0.35, r))[..., None] * (1 - 0.85 * st(0.78, 1.02, r))[..., None]
    red = np.clip(st(0.5, 0.95, np.abs(np.cos(th))) * st(wide + 0.1, 1.0, a), 0, 1) * (0.35 + 0.65 * rays(90, 5) ** 3)
    ball = np.array(white) * (1 - 0.3 * st(0.7, 1.2, a))[..., None] * (1 - red[..., None] * [0.10, 0.40, 0.45])
    k = st(0.97, 1.08, r)[..., None]
    col = (col * (1 - k) + ball * k) * st(pupil / wide - 0.05, pupil / wide + 0.03, r)[..., None]
    inner, outer = [], []
    for side in (1, -1):
        c, R = mh_eyes.ball(p, side)
        dish = np.where(a < wide, (np.cos(wide) - 0.030 - 0.055 * np.clip(1 - r, 0, 1)) / np.cos(a), 1)
        inner.append((c + g * (R * 0.992 * dish)[..., None]).reshape(-1, 3))
        outer.append((c + g * (R * (1 + 0.05 * np.clip(1 - (a / (wide * 1.12)) ** 2, 0, 1)))[..., None]).reshape(-1, 3))
    n = len(inner[0])
    both = faces + [tuple(i + n for i in f) for f in faces]
    c = np.clip(col.reshape(-1, 3), 0.001, 1)
    return np.concatenate(inner), np.concatenate(outer), both, np.r_[c, c]


def lashes(p, plain, up=110, low=45, length=0.0075, seed=3):
    """Single hairs along the lids' edges: (points of each, points)."""
    import eye_pieces
    r, out = np.random.default_rng(seed), []
    flip = eye_pieces.mirror(plain)
    for side in (1, -1):
        for line, n, tall, dz in ((eye_pieces.UPPER, up, length, 1.0), (eye_pieces.LOWER, low, length * 0.5, -0.55)):
            e = p[line if side > 0 else flip[line]]
            far = np.r_[0, np.cumsum(np.linalg.norm(np.diff(e, axis=0), axis=1))]
            t = np.sort(r.random(n) * 0.93 + 0.05)
            at = np.stack([np.interp(t * far[-1], far, e[:, k]) for k in range(3)], 1) - [0, 0.0005, 0]
            d = np.c_[side * 0.75 * np.clip((t - 0.25) / 0.75, -0.3, 1), -0.85 * np.ones(n), 0.18 * dz * np.ones(n)] + r.normal(0, 0.09, (n, 3))
            d /= np.linalg.norm(d, axis=1)[:, None]
            much = (tall * (0.55 + 0.55 * np.clip(t * 1.25, 0, 1)) * r.uniform(0.8, 1.1, n))[:, None, None]
            u = np.linspace(0, 1, 8)[None, :, None]
            out.append(at[:, None] + d[:, None] * much * u + np.array([0, 0, dz]) * much * 0.62 * u ** 2.2)
    out = np.concatenate(out)
    return np.full(len(out), 8), out.reshape(-1, 3)
