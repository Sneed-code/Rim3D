"""A goblin's hide: the masks the skin material reads (dark, blood, pale, shade in the creases) and a relief of its own, by rule from where on the body a texel lies.

    python3 tools/races/goblin/hide.py <MakeHuman data folder>          writes T_RaceGoblin.png and T_RaceGoblinRelief.png beside the shapes; about a minute

The same layout, sums and material as every race's (tools/races/skin.py, RaceMaterials.h); one sheet for women and men. Colours are KINDS below: every goblin is one of
them with some of another. What is drawn is skin: creases, grain, pores, warts, veins. Dirt, scars and paint are not in it (docs/design/skin-rules.md)."""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..")]
import skin as K     # noqa: E402
from skin import bump, noise, step     # noqa: E402

COLOURS = dict(skin=(0.415, 0.43, 0.205), dark=(0.175, 0.185, 0.085), pale=(0.62, 0.60, 0.40), blood=(1.42, 0.78, 0.74), relief=1.0, rough=1.12)
# skins: how often, the usual colour as seen. Green most, then yellow, ashen green, rust.
KINDS = [(38, (0.415, 0.43, 0.205)), (24, (0.53, 0.475, 0.235)), (22, (0.37, 0.395, 0.285)), (16, (0.49, 0.335, 0.215))]

# Creases in the head's centimetres on the average head: (line, depth, width in centimetres)
R = np.random.default_rng(8)


def lines():
    out = []
    for k in range(5):      # the forehead: long, wavering, broken
        z = 3.1 + 0.95 * k
        out.append(([(0.0, -0.6, z + 0.25), (1.6, -0.3, z + 0.05 + 0.15 * (k % 2)), (3.3, 0.5, z + 0.30), (5.0, 2.2, z - 0.25)], 0.9 - 0.10 * k, 0.15))
    out += [([(0.75, -0.9, 0.6), (1.05, -0.9, 1.8), (0.85, -0.7, 3.0)], 1.25, 0.17), ([(0.20, -1.0, 1.3), (0.28, -1.0, 2.6)], 0.8, 0.13), ([(1.5, -0.6, 1.4), (1.75, -0.5, 2.5)], 0.6, 0.13)]
    for k in range(4):      # wrinkled over the bridge of the nose, as when one sniffs
        out.append(([(0, -1.2, -0.15 - 0.55 * k), (0.8, -0.8, 0.15 - 0.55 * k), (1.5, 0.0, 0.25 - 0.60 * k)], 0.85, 0.12))
    out += [([(1.75, -0.7, -3.0), (2.7, 0.0, -4.3), (3.5, 0.9, -6.0), (3.5, 1.5, -7.6)], 1.7, 0.22), ([(2.9, 0.3, -5.6), (4.3, 1.6, -6.2), (4.5, 2.2, -7.9)], 0.9, 0.17),
            ([(4.4, 1.8, -4.3), (4.9, 2.6, -6.2), (4.5, 2.8, -8.0)], 0.8, 0.18)]
    for k in range(5):      # crow's feet
        out.append(([(4.7, 1.9, 0.2 - 0.35 * k), (5.5, 2.8, 0.75 - 0.60 * k), (6.3, 4.0, 1.15 - 0.95 * k)], 0.85, 0.11))
    out += [([(1.5, 0.0, -1.15), (3.1, -0.2, -1.75), (4.7, 1.3, -1.05)], 1.2, 0.15), ([(1.8, 0.1, -1.9), (3.3, 0.1, -2.5), (4.9, 1.9, -1.7)], 0.9, 0.16), ([(1.6, 0.3, 0.9), (3.1, 0.0, 1.35), (4.7, 1.5, 1.0)], 0.9, 0.12)]
    for x in np.arange(0.35, 3.4, 0.42):        # short ones across the lips' borders
        out.append(([(x, -0.9 + 0.12 * x * x, -4.6 - 0.10 * x), (x * 1.06, -0.9 + 0.12 * x * x, -5.5)], 0.45, 0.07))
        out.append(([(x, -0.7 + 0.12 * x * x, -7.4), (x * 1.04, -0.7 + 0.12 * x * x, -8.3)], 0.45, 0.07))
    out += [([(0, -0.5, -8.7), (1.3, -0.2, -8.9), (2.4, 0.5, -9.5)], 1.1, 0.20), ([(0.4, -0.5, -9.6), (0.7, -0.4, -10.6)], 0.5, 0.12), ([(1.3, -0.1, -9.7), (1.6, 0.0, -10.7)], 0.5, 0.12)]
    for k in range(5):      # rings round the neck
        z = -12.6 - 1.25 * k
        out.append(([(0, 4.3, z - 0.2), (2.4, 4.6, z + 0.15), (4.6, 6.0, z + 0.2), (6.2, 9.0, z + 0.7)], 1.0, 0.20))
    return out


def creases(s):
    """(groove 0..1, the soft rolls beside them 0..1), each line wandering a little and dying out in places, the two sides not alike."""
    groove, roll = np.zeros(len(s.p), "f4"), np.zeros(len(s.p), "f4")
    warp, rough = 0.16 * noise(s.p, 0.009, 501, 2), 0.72 + 0.42 * noise(s.p, 0.014, 502, 2)
    side = 1 + 0.25 * np.sign(s.p[:, 0]) * noise(np.c_[s.p[:, 2], s.p[:, 1], 0 * s.x], 0.03, 503)
    from scipy.spatial import cKDTree
    from scipy.interpolate import PchipInterpolator
    face = s.q[(s.on_head > 0.5) | (s.on_face > 0.3)][::3]
    tree = cKDTree(face)
    for line, deep, wide in lines():
        # a bent line through its points, laid down on the skin: a straight one dives under a cheek and leaves pits where it comes up
        a = np.array(line, float)
        t = np.linspace(0, len(a) - 1, 3 * (len(a) - 1) + 1)
        a = face[tree.query(PchipInterpolator(np.arange(len(a)), a)(t))[1]]
        d = s.near([tuple(q) for q in a])
        if (d < 2).any():
            d = np.abs(d + warp * np.clip(d / 0.2, 0, 1) - 0.0)
            groove = np.maximum(groove, deep * bump(d, wide) * rough * side)
            roll = np.maximum(roll, deep * bump(d - wide * 2.4, wide * 1.4) * rough)
    return groove, roll


def grain(s):
    """The fine net of old skin: short ridges that bend, fork and stop. -1 in the groove .. 1 on the ridge."""
    w = np.c_[noise(s.p, 0.006, 541, 1), noise(s.p, 0.006, 542, 1), noise(s.p, 0.006, 543, 1)] * 0.0012
    a = step(-0.3, 0.3, noise(s.p, 0.025, 544, 1))
    q = s.p + w
    return np.tanh(2.4 * (a * noise(q * [1, 1, 0.55], 0.0023, 545, 1) + (1 - a) * noise(q * [0.55, 1, 1], 0.0023, 546, 1)))


def warts(s, count=52):
    """Few, where goblins have them: round the nose, on cheeks, brow, chin, ears, neck and shoulders; never two the same size."""
    r = np.random.default_rng(88)
    like = 0.02 + 1.0 * bump(s.near([(0, -2.3, -3.0), (1.3, -1.0, -3.4)]), 1.6) + 0.5 * bump(s.near([(4.8, 2.4, -2.6), (5.6, 4.0, -4.6)]), 1.8) + 0.35 * bump(s.near([(0, 0, -9.8), (2.5, 0.8, -9.8)]), 1.6)
    like = np.where(s.on_head > 0.5, like, 0.05 * step(s.joint["upperarm_l"][2] - 0.12, s.joint["upperarm_l"][2] + 0.03, s.p[:, 2]) + 0.006) * (1 - s.lips) * (1 - s.palm) * (1 - s.sole)
    at = s.p[r.choice(len(s.p), count, p=like / like.sum(), replace=False)]
    size = r.uniform(0.0009, 0.0026, count) * (1 + 0.6 * (r.random(count) > 0.9))
    from scipy.spatial import cKDTree
    d, i = cKDTree(at).query(s.p, workers=-1)
    far = d / size[i] * (1 + 0.18 * noise(s.p, 0.0015, 551))
    k = np.clip(1 - far * far, 0, 1)        # a low round swelling, no edge to it
    return step(0.05, 0.6, k), k ** 1.3 * size[i] * 0.42


def drawn(s):
    s.race = "goblin"
    K.EVEN["goblin"] = 0.0
    groove, roll = creases(s)
    net = grain(s)
    pore, _ = s.cells(0.0019, 12)
    plate, own = s.cells(0.0052, 11)
    wart, high = warts(s)
    hand = np.maximum(s.palm, s.sole)
    limb = np.clip(step(0.15, 0.7, s.arm) + 0.7 * step(0.4, 0.9, s.leg), 0, 1)
    back = step(0.1, 0.7, -s.front) * (1 - s.on_head)
    vein = np.abs(noise(s.p * [1, 1, 0.6] + 0.008 * np.c_[noise(s.p, 0.03, 81), noise(s.p, 0.03, 82), noise(s.p, 0.03, 83)], 0.055, 74, 1))
    vein = step(0.06, 0.0, vein) * np.clip(step(0.15, 0.5, s.arm) * (1 - s.palm) + 0.4 * step(0.4, 0.9, s.leg), 0, 1) * step(-0.3, 0.2, noise(s.p, 0.09, 75))
    ear = s.ears
    ribs = bump(np.sin((s.q[:, 2] * 0.9 - s.q[:, 1] * 0.5 + 0.5 * noise(s.p, 0.02, 76)) * 1.5), 0.25) * ear
    h = -0.00060 * groove + 0.00028 * roll + 0.000085 * net * (1 - 0.6 * s.lips) * (1 - 0.6 * hand) - 0.00009 * step(0.3, 0, pore) * (1 - s.lips) + high + 0.0011 * vein
    h += -0.00030 * step(0.18, 0, plate) * np.clip(0.25 + 0.6 * limb + 0.6 * s.knuckle + 0.4 * back, 0, 1) * (1 - s.on_head * 0.8) + 0.00022 * noise(s.p, 0.011, 77, 3) + 0.0003 * ribs
    # colour: olive that breaks up into darker and paler patches, freckles over the top, dark round the eyes and at every end
    cloud, spot = 0.5 + 0.5 * noise(s.p, 0.050, 21, 4, 0.6), 0.5 + 0.5 * noise(s.p, 0.009, 22, 3, 0.6)
    socket = bump(s.near([(1.5, 0.3, 0.3), (3.1, 0.0, 0.8), (4.8, 1.4, 0.5)]), 0.8) + 0.9 * bump(s.near([(1.6, 0.2, -0.8), (3.2, 0.0, -1.15), (4.7, 1.3, -0.6)]), 0.7)
    mottle = step(0.10, 0.20, cloud * 0.5 + spot * 0.35 - 0.34)
    freckle = step(0.60, 0.72, 0.5 + 0.5 * noise(s.p, 0.0048, 24, 2)) * np.clip(0.35 * s.on_head * step(-1, 3, s.q[:, 2]) + 0.5 * back + 0.35 * limb, 0, 1)
    ends = np.clip(step(1.15, 1.85, s.arm) * (1 - 0.6 * s.palm) + step(0.4, 1, s.toes) + ear * step(8, 16, np.abs(s.q[:, 0]) * 0.3 + s.q[:, 1] * 0.5 + s.q[:, 2] + 2), 0, 1)
    dark = np.clip(0.30 * mottle + 0.34 * freckle + 0.55 * np.clip(socket, 0, 1) + 0.42 * ends * (0.7 + 0.3 * spot) + 0.30 * np.clip(groove, 0, 1) + 0.25 * step(0.3, 0.9, back * cloud) + 0.10 * np.clip(-net, 0, 1)
                   + 0.30 * s.lips + 0.10 * wart * (own > 0.5), 0, 1)
    belly = step(0.2, 0.9, s.front) * (1 - s.on_head) * (1 - s.on_arm) * step(0.9, 0.3, s.leg)
    throat = s.on_face * step(-10.5, -13.5, s.q[:, 2])
    bone = bump(s.near([(0, -1.6, -0.6), (0, -2.4, -2.8)]), 0.6) + bump(s.near([(4.3, 1.8, -1.9), (5.9, 3.6, -1.3)]), 0.9) + 0.8 * bump(s.near([(0, -0.5, -9.9), (0.8, -0.4, -10.0)]), 1.1) + 0.7 * bump(s.near([(1.5, -0.6, 2.0), (4.2, 0.9, 2.2)]), 0.6)
    pale = np.clip(0.40 * np.maximum(belly, 0.8 * throat) * (0.6 + 0.4 * cloud) + 0.30 * np.clip(bone, 0, 1) + 0.55 * hand + 0.20 * step(0.55, 0.9, 1 - cloud) + 0.22 * roll + 0.10 * np.clip(net, 0, 1) + 0.30 * wart * (own <= 0.5), 0, 1)
    nose = bump(s.near([(0, -2.3, -3.1), (1.3, -1.0, -3.5)]), 1.2)
    blood = np.clip(0.62 * s.lips + 0.60 * ear * (0.35 + 0.65 * step(-0.2, 0.5, s.front)) + 0.50 * nose + 0.65 * s.knuckle + 0.28 * bump(s.near([(3.9, 1.2, -3.0), (5.2, 2.6, -3.0)]), 1.5) + 0.35 * np.clip(socket, 0, 1) + 0.30 * hand + 0.25 * limb * spot * 0.5 + 0.35 * wart, 0, 1)
    shade = 0.5 - 0.20 * np.clip(groove, 0, 1.2) + 0.05 * roll + 0.035 * net - 0.05 * step(0.3, 0, pore)
    rough = np.clip(0.55 + 0.06 * noise(s.p, 0.02, 31, 2) - 0.10 * s.lips - 0.08 * nose - 0.05 * net + 0.06 * limb, 0.3, 0.8)
    return np.stack([dark, blood, pale, shade], 1).astype("f4"), h, rough


def normals(s, h):
    """The relief as a picture of its own, green down as Unreal has it: slopes along the skin's own run over the sheet."""
    n = s.size
    im, P = np.zeros((n, n)), np.full((n, n, 3), 1e3)
    im[s.have], P[s.have] = h, s.p
    out = []
    for ax in (1, 0):
        a, b = np.roll(im, -1, ax), np.roll(im, 1, ax)
        d = np.linalg.norm(np.roll(P, -1, ax) - np.roll(P, 1, ax), axis=2)
        ok = s.have & np.roll(s.have, -1, ax) & np.roll(s.have, 1, ax) & (d < 0.02) & (d > 1e-7)
        out.append(np.where(ok, (a - b) / np.where(ok, d, 1), 0))
    x, y = -out[0], -out[1]
    k = np.sqrt(x * x + y * y + 1)
    v = np.stack([x / k, y / k, 1 / k], -1) * 0.5 + 0.5
    return s.paint(v[s.have].astype("f4"))


def main(data):
    import pickle
    import mh_builds
    from PIL import Image
    from goblin import OUT
    os.makedirs(OUT, exist_ok=True)
    kept = os.path.join(os.path.dirname(os.path.abspath(data)), "sheet2048.pkl")       # where each texel lies: the same every time
    if os.path.exists(kept):
        s = pickle.load(open(kept, "rb"))
    else:
        s = K.Sheet(mh_builds.Human(data))
        s.human = None
        pickle.dump(s, open(kept, "wb"))
    masks, h, rough = drawn(s)
    levels = np.array([63, 31, 63, 63], "f4")
    im = (np.round(np.clip(s.paint(masks), 0, 1) * levels) / levels * 255 + 0.5).astype("u1")
    Image.fromarray(im, "RGBA").save(os.path.join(OUT, "T_RaceGoblin.png"), compress_level=9)
    n = normals(s, h)
    Image.fromarray((np.round(n * 127) / 127 * 255 + 0.5).astype("u1"), "RGB").save(os.path.join(OUT, "T_RaceGoblinRelief.png"), compress_level=9)
    Image.fromarray((s.paint(rough[:, None].astype("f4"))[..., 0] * 255 + 0.5).astype("u1"), "L").save(os.path.join(os.path.dirname(os.path.abspath(data)), "goblin_rough.png"))
    print("masks, mean", masks.mean(0).round(3), "relief mm", (h.min() * 1000).round(2), (h.max() * 1000).round(2))


if __name__ == "__main__":
    main(sys.argv[1])
