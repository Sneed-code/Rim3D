# The large end of the creator's breast slider (sneed 2027-01-02: "increase alot further ... smooth and naturally uniformly increase
# without extrusion"; docs/design/body-builds.md "Breasts"). MakeHuman's own largest cup is the slider's 1; this is its 2, written as an
# ordinary target file, assets/mh_builds/f_breasts_full.target.gz, which creator.json's BreastsFull names. It is added on top of 1.
#
# Stretching MakeHuman's own change further pulls the front out like a cone, because the same few points make all of the way. So
# the shape is not drawn but worked out as what it is: a soft skin filled further. The skin of the breast grows evenly in every direction (each side
# between two points asks for the same share more), the filling presses on it, more the lower it lies, so it hangs by its own weight, the skin
# round it holds on to the chest, and the two lie against each other and on the ribs without going in. What comes out is round, and its points are as
# evenly spread as before. Only the smooth part of the move is kept, so the skin's own detail rides on it unchanged.
#
#   python tools/makehuman/mh_breasts.py <MakeHuman data folder> [out.target.gz]     (as mh_builds.py; numpy, half a minute)
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_builds as builds

OUT = os.path.join(HERE, "..", "..", "assets", "mh_builds", "f_breasts_full.target.gz")
LITRES = 3.0         # of each side, more than at the slider's 1 (the smoothing afterwards leaves about 2.7; 1 is about 0.9 more than the smallest)
WEIGHT = 1.0         # how much harder the filling presses at the bottom than in the middle: how far it hangs
GROWTH = 0.55        # the skin's own share longer, in the middle of the breast
GAP = 0.004          # metres each side keeps from the middle line
RIBS = 0.004         # metres the skin keeps off the chest under it
WIDER = 22           # rounds of smoothing that carry the edge of the breast out over the chest (each about half a face)
STEPS = 6000


def smoothstep(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


class Skin:
    """The woman's trunk round the breasts at the slider's ends, left and right, in metres."""

    def __init__(self, human):
        base = builds.BASE["f"]
        at = lambda cup: builds.metres(human.rest + human.macro(**{**base, "cup": cup}))[:builds.SKIN]
        self.small, self.large = at(0.0), at(1.0)
        grown = np.linalg.norm(self.large - self.small, axis=1)
        # How much each point belongs to a breast: 1 on it, easing to 0 over the chest round it, a little wider than MakeHuman's own.
        # (A bigger breast also stands on more of the chest: up towards the collarbone, round towards the armpit.)
        share = smoothstep(grown / (0.20 * grown.max()))
        self.share = np.clip(human.smooth(share, WIDER) * 1.15, 0, 1)
        self.share = smoothstep((self.share - 0.02) / 0.9)
        self.share[self.share < 0.004] = 0
        faces = np.concatenate([human.faces[:, [0, 1, 2]], human.faces[:, [0, 2, 3]]])
        self.faces = faces[(self.share[faces] > 0).any(1)]
        # (both ways across a quad, so it isn't stiffer one way than the other)
        quads = human.faces[(self.share[human.faces] > 0).any(1)]
        pairs = np.concatenate([quads[:, [i, j]] for i, j in ((0, 1), (1, 2), (2, 3), (3, 0), (0, 2), (1, 3))])
        pairs = np.unique(np.sort(pairs[pairs[:, 0] != pairs[:, 1]], 1), axis=0)
        self.pairs = pairs
        self.human = human


def volume(points, faces):
    return np.einsum("ij,ij->i", points[faces[:, 0]], np.cross(points[faces[:, 1]], points[faces[:, 2]])).sum() / 6


def normals(points, faces):
    face = np.cross(points[faces[:, 1]] - points[faces[:, 0]], points[faces[:, 2]] - points[faces[:, 0]]) / 2
    out = np.zeros_like(points)
    for i in range(3):
        np.add.at(out, faces[:, i], face / 3)
    return out          # (as long as the area each point carries)


def fill(skin, litres=LITRES, weight=WEIGHT, growth=GROWTH, steps=STEPS, log=print):
    """Where the skin comes to rest when each side holds `litres` more."""
    x0, share, faces, (a, b) = skin.large, skin.share, skin.faces, skin.pairs.T
    use = np.flatnonzero(share > 0)
    x, v = x0.copy(), np.zeros_like(x0)
    long = np.linalg.norm(x0[a] - x0[b], axis=1)
    rest = long * (1 + growth * (share[a] + share[b]) / 2)
    want, start = 2 * litres * 1e-3, volume(x0, faces)
    top, low = x0[share > 0.5][:, 2].max(), x0[share > 0.5][:, 2].min()
    hold = (1 - share) ** 2 * 1.2                          # to the chest
    count = np.maximum(np.bincount(np.r_[a, b], minlength=len(x)), 1)
    chest = np.flatnonzero((np.abs(skin.small[:, 0]) < 0.24) & (skin.small[:, 2] > low - 0.25) & (skin.small[:, 2] < top + 0.1) & (skin.small[:, 1] < 0.05))
    chest_n = skin.human.normals(skin.small)[chest]
    near, press, side = None, 0.0, np.sign(x0[:, 0])
    middle = np.abs(x0[:, 0]) < 1e-4
    for i in range(steps):
        d = x[b] - x[a]
        l = np.maximum(np.linalg.norm(d, axis=1), 1e-9)
        pull = d * ((l - rest) / l)[:, None] * 0.5
        f = np.zeros_like(x)
        np.add.at(f, a, pull)
        np.add.at(f, b, -pull)
        f /= count[:, None] / 4
        f += (x0 - x) * hold[:, None]
        gone = (volume(x, faces) - start) / want
        slip = min(1.0, i / (0.4 * steps)) - gone
        press += slip * 0.004
        now = press + slip * 0.6
        n = normals(x, faces)
        high = (x[:, 2] - low) / (top - low)
        n /= np.linalg.norm(n[use], axis=1).mean()
        f += n * (now * share * np.clip(1 + weight * (0.5 - high), 0.15, 3))[:, None] * 0.01
        v = (v + f * 0.05) * 0.93
        v[share == 0] = 0
        x = x + v
        # Each side stays on its own side, and the skin out of the chest.
        x[:, 0] = np.where(middle, 0, np.where(share > 0, side * np.maximum(np.abs(x[:, 0]), np.minimum(GAP, np.abs(x0[:, 0]))), x[:, 0]))
        if i % 20 == 0:
            p = x[use]
            near = np.concatenate([((q[:, None] - skin.small[chest][None]) ** 2).sum(2).argmin(1) for q in np.array_split(p, 8)])
        deep = ((x[use] - skin.small[chest][near]) * chest_n[near]).sum(1)
        least = np.minimum(RIBS, ((x0[use] - skin.small[chest][near]) * chest_n[near]).sum(1))
        out = np.clip(least - deep, 0, 0.01) * (deep > -0.05)
        x[use] += chest_n[near] * out[:, None]
    log(f"filled to {gone * litres:.2f} litres a side, still moving {np.abs(v).max() * 1000:.3f} mm a step")
    return x


def even(skin, x, rounds=3):
    """The move with its roughness taken out and both sides alike."""
    human = skin.human
    move = x - skin.large
    move = human.smooth(move, rounds) * np.minimum(1, skin.share * 8)[:, None]
    p = skin.large
    mirror = np.arange(len(p))
    flip = p * [-1, 1, 1]
    use = np.flatnonzero(skin.share > 0)
    mirror[use] = [use[((p[use] - q) ** 2).sum(1).argmin()] for q in flip[use]]
    return (move + move[mirror] * [-1, 1, 1]) / 2


def numbers(skin, move):
    """What the shape is judged by (also tools/tests/test_mh_breasts.py): how evenly the skin is spread, how round, how far it hangs."""
    x = skin.large + move
    a, b = skin.pairs.T
    inside = skin.share[a] + skin.share[b] > 1.6
    grew = (np.linalg.norm(x[a] - x[b], axis=1) / np.linalg.norm(skin.large[a] - skin.large[b], axis=1))[inside]
    left = (skin.share > 0.5) & (x[:, 0] > 0)
    box = np.ptp(x[left], axis=0)
    tip = lambda p: p[left][p[left][:, 1].argmin()]
    return dict(litres=(volume(x, skin.faces) - volume(skin.large, skin.faces)) * 500, spread=tuple(np.percentile(grew, (5, 50, 95)).round(2)),
                wide_deep_high_cm=tuple((box * 100).round(1)), forward_cm=float((tip(skin.large)[1] - tip(x)[1]) * 100), lower_cm=float((tip(skin.large)[2] - tip(x)[2]) * 100),
                lowest_cm=float((skin.large[left][:, 2].min() - x[left][:, 2].min()) * 100), largest_cm=float(np.linalg.norm(move, axis=1).max() * 100))


def make(human, log=print):
    skin = Skin(human)
    move = even(skin, fill(skin, log=log))
    log(numbers(skin, move))
    return skin, move


def whole(human, skin, move):
    """Also for the helper points clothes are fitted by: each goes with the skin nearest to it."""
    base = builds.metres(human.rest + human.macro(**{**builds.BASE["f"], "cup": 1.0}))
    out = np.zeros_like(human.rest)
    out[:builds.SKIN] = builds.units(move)
    for i in range(builds.SKIN, len(base)):
        d = ((skin.large - base[i]) ** 2).sum(1)
        near = np.argpartition(d, 4)[:4]
        w = 1 / (d[near] + 1e-6)
        out[i] = (out[near] * w[:, None]).sum(0) / w.sum()
    return out


def main():
    human = builds.Human(sys.argv[1])
    skin, move = make(human)
    out = sys.argv[2] if len(sys.argv) > 2 else OUT
    print(builds.write(out, whole(human, skin, move)), "points in", out)


if __name__ == "__main__":
    main()
