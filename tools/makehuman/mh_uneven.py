"""No face is the same left and right (sneed 2026-12-29: "every face has perfect symetry can proc gen add facial variety with tight
constraints"). A few small ways in which one side differs from the other, as MakeHuman target files, assets/mh_uneven/<way>.target.gz; the
creator's bodies get them as the morphs `Uneven<Way>`. Each goes from -1 to 1 and says which side it is; at 1 it is the most anybody has.

One rule for any head on this mesh: the ways are MakeHuman's own one-sided shapes, made truly one-sided (what both sides share is
taken out, so a face never gets wider or older by it) and brought to a size in millimetres. `roll(seed)` is what a person has of each: a
bell curve, mostly well under the most, and never everything at once. The game's half is ColonySim/RaceFaces.h unevenFace, with the same
numbers (tools/tests/test_uneven.py compares them); data/defs/Rules/RaceFaces.json `uneven` says how much of it a race wears (0: none).

    python tools/makehuman/mh_uneven.py <MakeHuman data folder>"""
import gzip
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_builds

OUT = os.path.join(HERE, "..", "..", "assets", "mh_uneven")

# way: (the shapes on one side, their opposites on the other; the most any spot moves, millimetres)
WAYS = {
    "Brow": ({"l-eye-trans-up": 0.35, "l-eye-eyefold-angle-up": 0.6}, {"r-eye-trans-down": 0.35, "r-eye-eyefold-angle-down": 0.6}, 1.8),
    "Lid": ({"l-eye-height2-decr": 0.7, "l-eye-corner2-down": 0.3}, {"r-eye-height2-incr": 0.2}, 1.1),
    "Nose": ({}, {}, 1.8),
    "Cheek": ({"l-cheek-bones-incr": 0.7, "l-cheek-volume-incr": 0.5}, {"r-cheek-bones-decr": 0.7, "r-cheek-volume-decr": 0.5}, 1.8),
    "Jaw": ({}, {}, 2.4),
    "Mouth": ({}, {}, 1.6),
    "Ear": ({"l-ear-rot-forward": 0.6, "l-ear-trans-up": 0.35}, {"r-ear-rot-backward": 0.6, "r-ear-trans-down": 0.35}, 4.0),
}
# The nose, the jaw and the mouth lean as a whole: a soft push to the side (or up on one side), by place on the average
# head in centimetres from between the eyes (mh_races.Head): (middle, size, move; "up" turns about the middle instead).
LEANS = {
    "Nose": [((0, -1.5, -4.0), (3.0, 4.5, 3.2), (1.0, 0, 0)), ((0, -0.5, -1.0), (2.2, 3.5, 2.0), (-0.45, 0, 0))],
    "Jaw": [((0, 2.0, -10.5), (7.5, 7.5, 3.6), (1.0, 0, 0))],
    "Mouth": [((2.6, 0.0, -7.6), (2.0, 3.0, 1.7), (0, 0, 0.8)), ((-2.6, 0.0, -7.6), (2.0, 3.0, 1.7), (0, 0, -0.8))],
    "Brow": [((3.4, 0.2, 2.2), (3.0, 3.0, 1.6), (0, 0, 0.8)), ((-3.4, 0.2, 2.2), (3.0, 3.0, 1.6), (0, 0, -0.8))],
}
SPREAD = 0.42     # the usual size of a way, of the most
MOST = 1.5        # all ways of one face together (root of the sum of squares)


def mirror(p):
    """Each point's partner on the other side."""
    from scipy.spatial import cKDTree
    return cKDTree(p).query(p * [-1, 1, 1])[1]


def shapes(human, sex="f"):
    """{way: how far each of MakeHuman's points moves at 1, metres, z up}."""
    import mh_races
    p = mh_builds.metres(human.rest + human.macro(**mh_builds.BASE[sex]))
    partner, head = mirror(p), mh_races.Head(human, p)
    q, out = head.to(p), {}
    for way, (one, other, most) in WAYS.items():
        d = np.zeros_like(human.rest)
        for name, w in {**one, **other}.items():
            if w:
                d += human.target(name, w)
        d = mh_builds.metres(d)
        for at, size, move in LEANS.get(way, ()):
            w = np.exp(-(((q - np.array(at)) / size) ** 2).sum(1))
            d += w[:, None] * np.array(move) * 0.001
        d = 0.5 * (d - d[partner] * [-1, 1, 1])      # only what the two sides don't share
        # Eyeballs stay round: each goes along as one piece.
        for centre, radius in head.balls:
            inside = np.linalg.norm(p - centre, axis=1) < radius * 1.02
            if inside.any():
                d[inside] = d[inside].mean(0)
        size = np.linalg.norm(d[:mh_builds.SKIN], axis=1).max()
        out[way] = d * (most / 1000 / size)
    return out


def mix(x):
    """The game's own scrambling of a number (RaceFaces.cpp unevenMix), so both roll the same face."""
    x &= 0xFFFFFFFF
    x = ((x ^ (x >> 16)) * 0x45D9F3B) & 0xFFFFFFFF
    x = ((x ^ (x >> 16)) * 0x45D9F3B) & 0xFFFFFFFF
    return x ^ (x >> 16)


def roll(seed, much=1.0):
    """What a person has of each way, -1 to 1."""
    out = {}
    for i, way in enumerate(WAYS):
        total = sum(mix(seed * 31 + i * 101 + k * 7919 + 17) / 4294967295.0 for k in range(4))    # four together: nearly a bell curve
        out[way] = max(-1.0, min(1.0, (total - 2.0) / 0.5774 * SPREAD))
    size = sum(v * v for v in out.values()) ** 0.5
    k = much * min(1.0, MOST / size) if size else 0.0
    return {way: v * k for way, v in out.items()}


def main(data):
    human = mh_builds.Human(data)
    os.makedirs(OUT, exist_ok=True)
    for way, d in shapes(human).items():
        u = mh_builds.units(d)
        at = np.nonzero(np.abs(u).max(1) > 2e-4)[0]
        text = "".join("%d %.4g %.4g %.4g\n" % (i, *u[i]) for i in at)
        with gzip.GzipFile(os.path.join(OUT, way.lower() + ".target.gz"), "wb", mtime=0) as f:
            f.write(("# Rim3D uneven face, tools/makehuman/mh_uneven.py\n" + text).encode())
        print(way, len(at), "points, up to %.1f mm" % (np.linalg.norm(d, axis=1).max() * 1000))


if __name__ == "__main__":
    main(sys.argv[1])
