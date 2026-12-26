"""Does a hairstyle stay out of the skin on every person the creator can make? (docs/design/no-clipping.md: measured, never by eye)

The game moves the hair with the head by one scale per axis, a move and a lift (StrandHairHeadShapeOf in StrandHair.cpp, from the
numbers grow_hair.head_axes measures). This does the same for a cast of heads and bodies, small to huge, and measures how deep any
hair is in that person's own skin. loosen_hair.py runs it on every style it makes and moves what still goes in back out."""
import numpy as np

# Sliders that move the head, neck and shoulders, each as far as the creator lets it go, and the builds that go with them.
CAST = {
    "as made": {},
    "small": {"Thin": 0.8, "ShapeHeadWidthLo": 1, "ShapeHeadHeightLo": 1, "ShapeNeckLo": 1, "ShapeShouldersLo": 1, "ShapeEarsLo": 1},
    "huge": {"Heavy": 1, "Muscular": 0.7, "ShapeHeadWidthHi": 1, "ShapeHeadHeightHi": 1, "ShapeNeckHi": 1, "ShapeShouldersHi": 1, "ShapeEarsHi": 1},
    "heavy, small head": {"Heavy": 1, "Soft": 1, "ShapeHeadWidthLo": 1, "ShapeNeckHi": 1, "ShapeCheeksHi": 1, "ShapeChestHi": 1},
    "ears out": {"ShapeEarsHi": 1, "ShapeEarsOutHi": 1, "ShapeCheekbonesHi": 1},
    "high forehead": {"ShapeForeheadHi": 1, "ShapeBrowHi": 1, "ShapeBrowRidgeHi": 1, "ShapeHeadHeightHi": 1},
    "wide jaw": {"ShapeJawHi": 1, "ShapeJawJutHi": 1, "ShapeCheeksHi": 1, "ShapeHeadWidthHi": 1},
    "old, thin": {"Older": 1, "Thin": 1, "ShapeCheeksLo": 1, "ShapeForeheadLo": 1},
    "African": {"EthAfrican": 1, "ShapeLipsHi": 1},
    "Asian": {"EthAsian": 1, "ShapeHeadWidthHi": 0.5},
}
SKIN_UNDER_HAIR = 0.0010      # HairOffScalpMm: the game leaves this much of a leftover to the hair's own distance off the scalp


def cast(names, rng, real=6):
    """Every body of CAST with the shapes this base has, and some people with random real faces (Real00..)."""
    out = {who: {k: w for k, w in mix.items() if k in names} for who, mix in CAST.items()}
    ways = [n for n in names if n.startswith("Real") and n[4:].isdigit()]
    for i in range(real if ways else 0):
        w = rng.normal(size=len(ways))
        w *= 3.2 / max(3.2, float(np.linalg.norm(w)))
        out["real face %d" % (i + 1)] = dict(zip(ways, w))
    return out


def head_fit(verts, scalp, normals, skull, moved):
    """The game's own fit of the hair to a person whose skin is `moved`: a function on points."""
    p, d = verts[scalp], moved[scalp] - verts[scalp]
    scale, move = np.zeros(3), np.zeros(3)
    for a in range(3):
        scale[a], move[a] = np.linalg.lstsq(np.c_[p[:, a] - skull[a], np.ones(len(p))], d[:, a], rcond=None)[0]
    left = np.einsum("ij,ij->i", d - ((p - skull) * scale + move), normals) - SKIN_UNDER_HAIR
    out = p - skull
    radius = np.maximum(np.linalg.norm(out, axis=1), 0.01)
    facing = np.maximum(0.3, np.einsum("ij,ij->i", normals, out / radius[:, None]))
    lift = min(0.12, max(0.0, float((left / (radius * facing)).max())))
    grow = (1 + np.clip(scale, -0.4, 0.7)) * (1 + lift)
    return lambda q: skull + (q - skull) * grow + move, grow


def depth(bvh, points, reach=0.03):
    """How deep each point is in the skin, metres (0 outside), and the way out."""
    from mathutils import Vector
    deep, out = np.zeros(len(points)), np.zeros((len(points), 3))
    for i, q in enumerate(points):
        hit, normal, _, dist = bvh.find_nearest(Vector(q), reach)
        if hit is not None:
            side = (q - np.array(hit)) @ np.array(normal)
            if side < 0:
                deep[i], out[i] = dist, np.array(normal)
    return deep, out


class People:
    """The cast on one base, each with their skin and the hair's fit, made once for all styles."""

    def __init__(self, verts, tris, keys, scalp, normals, skull, low, rng):
        from mathutils.bvhtree import BVHTree
        shapes = {name: moved - verts for name, moved in keys if not name.startswith("Face_")}
        near = verts[tris].min(1)[:, 2] > low
        self.all = {}
        for who, mix in cast(list(shapes), rng).items():
            skin = verts + sum((w * shapes[k] for k, w in mix.items()), np.zeros_like(verts))
            fit, grow = head_fit(verts, scalp, normals, skull, skin)
            self.all[who] = (BVHTree.FromPolygons(skin.tolist(), tris[near].tolist()), fit, grow)

    def measure(self, pts, rng, most=40000, near=0.004):
        """{who: (share of the hair more than half a millimetre in the skin, deepest in mm)}; the first 4 mm of a strand belong in it."""
        along = np.cumsum(np.linalg.norm(np.diff(pts, axis=1), axis=2), axis=1)
        free = pts[:, 1:][along > near]
        some = free[rng.choice(len(free), min(most, len(free)), replace=False)]
        table = {}
        for who, (bvh, fit, _) in self.all.items():
            deep, _ = depth(bvh, fit(some))
            table[who] = (float((deep > 0.0005).mean()), float(deep.max() * 1000))
        return table
