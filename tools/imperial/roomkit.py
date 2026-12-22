"""What every room of the imperial ship is lined with: walls, ribs, doors, floors, ceilings, crates, and its list of lamps."""

import furniture as fur
from islib import R, T, basis
from mathutils import Vector
import ornaments as orn
from ship import under

LAMPS = []                                                                              # (place, size x, size y, facing, watts, colour)
WARM, COOL, SCREEN = (1.0, .80, .58), (.70, .85, 1.0), (.25, .75, 1.0)


def lamp(k, p, sx, sy, face, watts, colour=WARM):
    LAMPS.append((k.M @ Vector(p), sx, sy, (k.M.to_3x3() @ Vector(face)).normalized(), watts, colour))


def wall(k, a, b, h, mat="IS_Grey", base=.9, z0=0.0, size=(1.3, 2.4), ribs=0.0):
    """A lined wall from a to b (the room on the right hand), h tall: dark kick, bronze rail, plates, gold cornice."""
    a, b = Vector((*a[:2], z0)), Vector((*b[:2], z0))
    d = (b - a).normalized()
    up = Vector((0, 0, 1))
    n = d.cross(up)
    L = (b - a).length
    q = lambda x0, x1, y0, y1, o=0.0: [a + d * x0 + up * y0 + n * o, a + d * x1 + up * y0 + n * o, a + d * x1 + up * y1 + n * o, a + d * x0 + up * y1 + n * o]  # noqa: E731
    under(k, q(0, L, 0, h))
    k.plates(q(0, L, .12, base), "IS_Dark", (.9, 1.6), t=(.05, .09), detail=.3)
    k.plates(q(0, L, base + .1, h - .3), mat, size, t=(.03, .06), detail=.15, mats=[("IS_White", .12)] if mat == "IS_Grey" else [("IS_Grey", .1)])
    f = basis(a, n)
    f = f if f.col[0].to_3d().dot(d) > 0 else f @ R(0, 0, 180)
    with k.at(f):
        k.box((L / 2, .06, .07), (L, .12, .14), "IS_Steel", .02)
        k.box((L / 2, base + .05, .07), (L, .1, .13), "IS_Bronze", .025)
        k.box((L / 2, h - .24, .09), (L, .1, .18), "IS_Gold", .03)
        k.box((L / 2, h - .08, .12), (L, .16, .24), "IS_Dark", .03)
        if ribs:
            m = max(1, round(L / ribs))
            for i in range(m + 1):
                rib(k, min(L - .16, max(.16, L * i / m)), h)


def rib(k, x, h, w=.3, out=.26):
    """Upright pillar on a wall (x along, y up, z out): dark core, white face, gold cap and foot, slim lamp."""
    k.box((x, h / 2, out / 2), (w, h, out), "IS_Dark", .04)
    k.box((x, h / 2 + .05, out + .02), (w * .62, h - .9, .06), "IS_White", .02)
    for y, s in ((.22, .44), (h - .24, .4)):
        k.box((x, y, out / 2 + .03), (w + .1, s, out + .1), "IS_Gold" if y > 1 else "IS_Bronze", .04)
    k.box((x, h * .56, out + .06), (.06, h * .3, .03), "IS_Lit", 0, .8)


def door(k, w=1.7, h=2.35):
    """Two sliding leaves in a gold frame, name board and lamp over it. Drawn in the wall's frame: x along, y up, z out."""
    for s in (-1, 1):
        k.box((s * w / 4, h / 2, .05), (w / 2 - .02, h, .1), "IS_Grey", .03)
        k.box((s * w / 4, h * .7, .11), (w / 2 - .22, h * .42, .05), "IS_White", .025)
        k.box((s * w / 4, h * .24, .11), (w / 2 - .22, h * .3, .05), "IS_Dark", .025)
        k.box((s * .09, h * .47, .15), (.05, .42, .08), "IS_Bronze", .015)
        k.box((s * (w / 2 + .11), h / 2, .15), (.22, h + .1, .34), "IS_Bronze", .04)
        k.box((s * (w / 2 + .11), h / 2, .33), (.07, h, .03), "IS_Gold", .01)
        k.box((s * (w / 2 + .3), h / 2, .1), (.18, h + .3, .22), "IS_Dark", .04)
        with k.at(T(s * (w / 2 + .3), h * .58, .20)):
            fur.display(k, .14, .22, "log", crop=(.2, .75))
        for i in range(6):
            k.cyl((s * (w / 2 + .11), .2 + i * (h - .4) / 5, .32), (s * (w / 2 + .11), .2 + i * (h - .4) / 5, .345), .028, "IS_Steel", 8, ch=.006)
    k.box((0, h + .14, .17), (w + .66, .28, .38), "IS_Bronze", .05)
    k.box((0, h + .14, .37), (w + .5, .08, .03), "IS_Gold", .01)
    k.box((0, .04, .3), (w + .5, .05, .6), "IS_Deck", .01)
    with k.at(T(0, h + .47, .08)):
        orn.nameplate(k, w, .3, 1)
    k.box((0, h - .02, .3), (w * .7, .05, .06), "IS_Lit", 0, .9)
    lamp(k, (0, h - .08, .5), w * .7, .1, (0, -1, .3), 14)


def crate(k, x, y, w=1.1, d=.8, h=.7, z=0.0, a=0.0, mat="IS_Dark"):
    with k.at(T(x, y, z) @ R(0, 0, a)):
        k.box((0, 0, h / 2), (w, d, h), mat, .04)
        for s in (-1, 1):
            k.box((s * w * .34, 0, h / 2), (.09, d + .05, h + .04), "IS_Steel", .02)
            k.box((s * (w / 2 + .01), 0, h * .62), (.04, .3, .06), "IS_Bronze", .01)
        k.box((0, -d / 2 - .012, h * .55), (w * .3, .02, h * .3), "IS_White", .004)
        for sx in (-1, 1):
            for sy in (-1, 1):
                k.box((sx * (w / 2 - .06), sy * (d / 2 - .06), h), (.12, .12, .05), "IS_Bronze", .012)


def floor(k, P, mat="IS_Floor", size=(1.1, 2.0), mats=None):
    k.add([(x, y, -.03) for x, y in P], [tuple(range(len(P)))], "IS_Dark", .25)
    k.plates([(x, y, -.03) for x, y in P], mat, size, t=(.025, .035), gap=.025, ch=.008, detail=0, spread=.12, mats=mats)


def ceiling(k, P, z, mat="IS_Dark"):
    k.add([(x, y, z + .12) for x, y in P][::-1], [tuple(range(len(P)))], "IS_Dark", .2)
    k.plates([(x, y, z + .12) for x, y in P][::-1], mat, (1.2, 2.4), t=(.05, .1), detail=.2, mats=[("IS_Grey", .35)])
