"""Eyelashes that look like single hairs, one asset for everybody (docs/design/eyes.md "Lashes"): three thin curved bands on the lids' own edge (two on the upper lid,
one on the lower), and one picture of hairs drawn by rule: thick at the root, fine at the tip, leaning in small bundles, longest towards the outer corner. The bands hang on the
lids' edge as the eye pieces do (eye_pieces.py), so they fit any head and go along when the lids close.

    python3 tools/makehuman/lash_cards.py <MakeHuman data>      writes assets/eye_lashes/ (obj, mhclo, mhmat)
    python3 tools/makehuman/lash_cards.py picture <out.png>     draws the picture (art step eye-life)

In the texture: across: along the lid from the nose; down: three bands, root at each band's top."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
OUT = os.path.join(HERE, "..", "..", "assets", "eye_lashes")
NAME = "eyelash_life"       # "eyelash": every rule in the game that leaves lashes alone leaves these alone too
ALONG, ACROSS = 30, 8
W, H = 2048, 1536           # the picture; each band a third of its height
MM = 0.001
# Each band: which lid, how far it reaches (mm) at the longest place, how it leaves the lid and where it ends (degrees over straight ahead), hairs
BANDS = [dict(up=True, reach=9.0, start=-14, end=66, hairs=84, seed=3), dict(up=True, reach=7.8, start=6, end=52, hairs=60, seed=8), dict(up=False, reach=4.4, start=6, end=-48, hairs=52, seed=5)]


def long(t, up):
    """How long the hairs are along the lid (0 by the nose), as a share of the longest."""
    return np.interp(t, [0, 0.10, 0.35, 0.72, 0.90, 1.0], [0.30, 0.48, 0.80, 1.0, 0.92, 0.62] if up else [0.25, 0.45, 0.75, 1.0, 0.85, 0.5])


def pieces(p):
    import eye_pieces as EP
    pts, faces, uv = [], [], []
    for k, b in enumerate(BANDS):
        line, t = EP.along(p, EP.UPPER if b["up"] else EP.LOWER, ALONG)
        base, s = len(pts), np.linspace(0, 1, ACROSS)
        angle = np.radians(b["start"] + (b["end"] - b["start"]) * s ** 0.85)
        ahead, rise = (np.r_[0, np.cumsum((f(angle)[1:] + f(angle)[:-1]) / 2 / (ACROSS - 1))] for f in (np.cos, np.sin))
        for j in range(ACROSS):
            for i, (a, c, share) in enumerate(line):
                reach = b["reach"] * long(t[i], b["up"])
                turn = np.radians(-22 + 74 * t[i])            # they fan out: a little to the nose at the inner end, well outwards at the outer one
                go = ahead[j] * reach
                off = np.array([np.sin(turn) * go, -np.cos(turn) * go - (0.75 if b["up"] else 0.55), rise[j] * reach + (0.35 if b["up"] else -0.25)]) * MM
                pts.append(((a, c, c), (1 - share, share, 0.0), off))
                uv.append(((i + 0.5) / ALONG, (k + 0.01 + 0.98 * j / (ACROSS - 1)) / 3))
        for j in range(ACROSS - 1):
            for i in range(ALONG - 1):
                a = base + j * ALONG + i
                faces.append((a, a + 1, a + ALONG + 1, a + ALONG))
    return pts, faces, uv


def both(p):
    import eye_pieces as EP
    left, faces, uv = pieces(p)
    m, k = EP.mirror(p), len(left)
    right = [(tuple(int(m[i]) for i in ids), w, off * [-1, 1, 1]) for ids, w, off in left]
    return left + right, faces + [tuple(i + k for i in f[::-1]) for f in faces], uv + uv


def picture():
    """(H, W, 2): how light a hair is, how much of the texel it covers."""
    import cv2
    big, k3 = 2, H // 3
    cover, light = np.zeros((H * big, W * big), "f4"), np.zeros((H * big, W * big), "f4")
    for k, b in enumerate(BANDS):
        rng = np.random.default_rng(b["seed"])
        one, lit = np.zeros((k3 * big, W * big), "f4"), np.zeros((k3 * big, W * big), "f4")
        n = b["hairs"]
        root = np.sort(np.clip(0.035 + 0.93 * (np.arange(n) + rng.uniform(-0.55, 0.55, n)) / n, 0.03, 0.97))
        bundle = np.cumsum(rng.random(n) < 0.48)
        to = np.array([root[bundle == j].mean() + rng.normal(0, 0.004) for j in bundle])       # the tips of a bundle lean together
        for i in np.argsort(rng.random(n)):
            reach = (rng.uniform(0.74, 0.97) if rng.random() < 0.62 else rng.uniform(0.42, 0.74)) * (0.6 if rng.random() < 0.10 else 1)   # long ones with shorter ones between
            pull = rng.uniform(0.45, 0.95)
            s = np.linspace(0, 1, 26)
            x = root[i] + (to[i] - root[i]) * pull * s ** 1.4 + rng.normal(0, 0.004) * s ** 2
            y = 0.012 + reach * s
            wide = (7.0 if b["up"] else 5.2) * rng.uniform(0.8, 1.15) * (1 - s ** 1.6 * 0.86) * big
            shade = rng.uniform(0.55, 1.0)
            q = np.stack([x * W * big, y * k3 * big], 1)
            for a in range(25):
                c0, c1 = (tuple(int(v * 16) for v in q[j]) for j in (a, a + 1))
                cv2.line(one, c0, c1, 1.0, max(1, int(round((wide[a] + wide[a + 1]) / 2))), cv2.LINE_AA, 4)
                cv2.line(lit, c0, c1, float(shade), max(1, int(round((wide[a] + wide[a + 1]) / 2))), cv2.LINE_AA, 4)
        cover[k * k3 * big:(k + 1) * k3 * big], light[k * k3 * big:(k + 1) * k3 * big] = one, lit
    cover, light = (cv2.resize(a, (W, H), interpolation=cv2.INTER_AREA) for a in (cover, light))
    return np.dstack([np.where(cover > 0.02, light / np.maximum(cover, 0.02), 0.8), cover])


def write(plain):
    import eye_pieces as EP
    pts, faces, uv = both(plain)
    ids, w, off = (np.array([q[i] for q in pts]) for i in range(3))
    where = ((plain[ids] * w[..., None]).sum(1) + off) * 10       # MakeHuman's tenths of a metre, y up, z forward
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, NAME + ".obj"), "w", newline="\n") as f:
        f.write("# tools/makehuman/lash_cards.py\n" + "".join("v %.5f %.5f %.5f\n" % (x, z, -y) for x, y, z in where) + "".join("vt %.4f %.4f\n" % t for t in uv)
                + f"g {NAME}\n" + "".join("f " + " ".join("%d/%d" % (i + 1, i + 1) for i in q) + "\n" for q in faces))
    with open(os.path.join(OUT, NAME + ".mhclo"), "w", newline="\n") as f:
        f.write(f"# tools/makehuman/lash_cards.py\nbasemesh hm08\nmaterial {NAME}.mhmat\nname {NAME}\nobj_file {NAME}.obj\n")
        for k, (a, b, ax) in EP.SCALES.items():
            f.write("%s %d %d %.4f\n" % (k, a, b, abs(plain[a][ax] - plain[b][ax]) * 10))
        f.write("z_depth 7\n\nverts 0\n")
        for i, s, o in pts:
            f.write("%5d %5d %5d %.5f %.5f %.5f %.5f %.5f %.5f\n" % (*i, *s, o[0] * 10, o[2] * 10, -o[1] * 10))
    with open(os.path.join(OUT, NAME + ".mhmat"), "w", newline="\n") as f:
        f.write(f"# tools/makehuman/lash_cards.py; the game's own material: M_MH_LashLife (EyeLifeCommandlet.cpp)\nname {NAME}\n\n"
                "diffuseColor 0.03 0.02 0.02\nspecularColor 0.3 0.3 0.3\nshininess 0.4\nopacity 1.0\ntransparent True\n")
    print(len(pts), "points", len(faces), "faces")


if __name__ == "__main__":
    if sys.argv[1] == "picture":
        import cv2
        a = picture()
        os.makedirs(os.path.dirname(os.path.abspath(sys.argv[2])), exist_ok=True)
        cv2.imwrite(sys.argv[2], (np.dstack([a[..., :1]] * 3 + [a[..., 1:]]) * 255 + 0.5).astype("u1"))
    else:
        import mh_builds
        human = mh_builds.Human(sys.argv[1])
        write(mh_builds.metres(human.rest + human.macro(**mh_builds.BASE["f"])))
