"""What every room of the imperial ship is lined with: walls with doorways, ribs, floors, ceilings, crates, and its list of lamps."""

from islib import R, T, basis
from mathutils import Vector
from ship import under

LAMPS = []                                                                              # (place, size x, size y, facing, watts, colour)
WARM, COOL, SCREEN = (1.0, .80, .58), (.70, .85, 1.0), (.25, .75, 1.0)


def lamp(k, p, sx, sy, face, watts, colour=WARM):
    LAMPS.append((k.M @ Vector(p), sx, sy, (k.M.to_3x3() @ Vector(face)).normalized(), watts, colour))


DOOR_W, DOOR_H = 2.0, 2.3                                                               # every way through on board: two metre cells wide


def wall(k, a, b, h, mat="IS_Grey", base=.9, z0=0.0, size=(1.3, 2.4), ribs=0.0, doors=()):
    """A lined wall from a to b (the room on the right hand), h tall: dark kick, bronze rail, plates, gold cornice.

    doors: how far along it a doorway stands (its middle); the wall is left open there, passages.doorway() fills the hole."""
    a, b = Vector((*a[:2], z0)), Vector((*b[:2], z0))
    d = (b - a).normalized()
    up = Vector((0, 0, 1))
    n = d.cross(up)
    L = (b - a).length
    q = lambda x0, x1, y0, y1, o=0.0: [a + d * x0 + up * y0 + n * o, a + d * x1 + up * y0 + n * o, a + d * x1 + up * y1 + n * o, a + d * x0 + up * y1 + n * o]  # noqa: E731
    runs, x = [], 0.0
    for m in sorted(doors):
        runs.append((x, m - DOOR_W / 2))
        x = m + DOOR_W / 2
        under(k, q(m - DOOR_W / 2, x, DOOR_H, h))
        k.plates(q(m - DOOR_W / 2, x, DOOR_H + .02, h - .3), mat, size, t=(.03, .06), detail=0)
    runs.append((x, L))
    for x0, x1 in runs:
        under(k, q(x0, x1, 0, h))
        k.plates(q(x0, x1, .12, base), "IS_Dark", (.9, 1.6), t=(.05, .09), detail=.3)
        k.plates(q(x0, x1, base + .1, h - .3), mat, size, t=(.03, .06), detail=.15, mats=[("IS_White", .12)] if mat == "IS_Grey" else [("IS_Grey", .1)])
    f = basis(a, n)
    f = f if f.col[0].to_3d().dot(d) > 0 else f @ R(0, 0, 180)
    with k.at(f):
        for x0, x1 in runs:
            k.box(((x0 + x1) / 2, .06, .07), (x1 - x0, .12, .14), "IS_Steel", .02)
            k.box(((x0 + x1) / 2, base + .05, .07), (x1 - x0, .1, .13), "IS_Bronze", .025)
        k.box((L / 2, h - .24, .09), (L, .1, .18), "IS_Gold", .03)
        k.box((L / 2, h - .08, .12), (L, .16, .24), "IS_Dark", .03)
        if ribs:
            m = max(1, round(L / ribs))
            for i in range(m + 1):
                x = min(L - .16, max(.16, L * i / m))
                if all(abs(x - o) > DOOR_W / 2 + .6 for o in doors):
                    rib(k, x, h)


def rib(k, x, h, w=.3, out=.26):
    """Upright pillar on a wall (x along, y up, z out): dark core, white face, gold cap and foot, slim lamp."""
    k.box((x, h / 2, out / 2), (w, h, out), "IS_Dark", .04)
    k.box((x, h / 2 + .05, out + .02), (w * .62, h - .9, .06), "IS_White", .02)
    for y, s in ((.22, .44), (h - .24, .4)):
        k.box((x, y, out / 2 + .03), (w + .1, s, out + .1), "IS_Gold" if y > 1 else "IS_Bronze", .04)
    k.box((x, h * .56, out + .06), (.06, h * .3, .03), "IS_Lit", 0, .8)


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
