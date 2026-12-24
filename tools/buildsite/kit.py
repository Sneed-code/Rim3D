"""Building site kit: the shared pieces every building site is dressed with (docs/design/build-stages.md).

Sizes and origins are those of ColonySim/BuildStages.h `Piece`. Same modelling library as the robotics facility
(tools/robotics/rflib.py): metres, z up, x along the piece, real chamfers, scanned materials.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
import rflib  # noqa: E402
from rflib import Piece, R, T  # noqa: E402

rflib.MATS.update({"BS_Timber": (1, 1, "grain"), "BS_Ply": (2, 2, "box"), "BS_Tube": (1, 1, "grain"), "BS_Stone": (1, 1, "box"),
                   "BS_Dust": (1, 1, "box")})
OWN = ["BS_Timber", "BS_Ply", "BS_Tube", "BS_Stone", "BS_Dust"]
SHARED = ["RF_Galv", "RF_Steel", "RF_Dark", "RF_Rubber", "RF_Olive", "RF_OliveEdge", "RF_Fabric", "RF_Copper"]
KIT = {}
WOOD, TUBE = "BS_Timber", "BS_Tube"


def piece(fn):
    KIT[fn.__name__] = fn
    return fn


def new(name):
    p = Piece("BuildSite_" + name, seed="BuildSite_" + name)
    p.scatter = 0.0
    return p


def lumber(p, c, s, rot=None, wane=0.004):
    """A sawn member: never quite straight or square."""
    j = p.rng.uniform
    p.box((c[0] + j(-.002, .002), c[1] + j(-.002, .002), c[2]), s, WOOD, wane, rot=rot or (j(-.35, .35), j(-.35, .35), j(-.35, .35)))


def nails(p, pts, n):
    p.bolts(pts, n, 0.0045, "RF_Dark")


def channel(p, a, b, w, d, mat="RF_Galv", t=0.004, up=(0, 0, 1), lip=0.012):
    """A cold-formed C section from a to b, web d wide, flanges w, open towards 'up x along'."""
    from mathutils import Matrix, Vector
    a, b = Vector(a), Vector(b)
    x = (b - a).normalized()
    z = Vector(up)
    z = (z - x * z.dot(x)).normalized()
    y = z.cross(x)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = (a + b) / 2
    L = (b - a).length
    with p.at(m):
        p.box((0, -w / 2 + t / 2, 0), (L, t, d), mat, 0.0012)
        for s in (-1, 1):
            p.box((0, 0, s * (d / 2 - t / 2)), (L, w, t), mat, 0.0012)
            p.box((0, w / 2 - t / 2, s * (d / 2 - lip / 2)), (L, t, lip), mat, 0.001)


# ---- 1. marked out
@piece
def Stake():
    p = new("Stake")
    prof = [(-.02, 0), (.02, 0), (.021, .43), (.012, .45), (-.013, .447), (-.021, .425)]
    p.prism(prof, .022, WOOD, ch=.002)
    p.lathe([(.0245, .325), (.027, .33), (.027, .345), (.0245, .35)], "RF_Fabric", 10)
    p.tube([(.02, .013, .338), (.035, .03, .31), (.03, .035, .27)], .0016, "RF_Fabric", 5)
    p.lathe([(.075, 0), (.05, .018), (.02, .026)], "BS_Dust", 11)      # earth thrown up where it was driven in
    return p


@piece
def Line():
    p = new("Line")
    pts = [(-.5 + i / 8, 0, .338 - .012 * math.sin(math.pi * i / 8)) for i in range(9)]
    p.tube(pts, .0020, "RF_Fabric", 5)
    p.box((.11, 0, .30), (.045, .0015, .055), "RF_Fabric", 0, rot=(4, 0, 7))
    return p


@piece
def PileTimber():
    p = new("PileTimber")
    for x in (-.3, .3):
        lumber(p, (x, 0, .025), (.07, .42, .05))
    z = .05
    for row, n in enumerate((4, 4, 4, 3, 2)):
        for i in range(n):
            y = (i - (n - 1) / 2) * .098 + p.rng.uniform(-.004, .004)
            L = p.rng.uniform(.84, .95)
            lumber(p, (p.rng.uniform(-.02, .02), y, z + .0225), (L, .09, .043), (0, 0, p.rng.uniform(-1.2, 1.2) * (1 + row * .5)))
        z += .046
    for x in (-.22, .25):
        p.tube([(x, -.205, .05), (x, -.20, .19), (x, -.10, .285), (x + .01, .10, .285), (x, .20, .19), (x, .205, .05)], .005, "RF_Dark", 6, bend=.03)
    return p


@piece
def PileSteel():
    p = new("PileSteel")
    for x in (-.28, .28):
        lumber(p, (x, 0, .035), (.08, .42, .07))
    for i, y in enumerate((-.125, .0, .125)):
        p.ibeam((-.44, y, .07 + .05), (.45 - i * .02, y, .07 + .05), .09, .10, "RF_Galv", .006, .008)
    for i in range(5):
        p.box((p.rng.uniform(-.02, .02), p.rng.uniform(-.012, .012), .176 + i * .0068), (.80, .36, .006), "RF_Steel", .001, rot=(0, 0, p.rng.uniform(-1.5, 1.5)))
    for i in range(7):
        y = -.13 + i * .043
        p.cyl((-.42, y, .223), (.41 + p.rng.uniform(-.03, .03), y + p.rng.uniform(-.008, .008), .223), .012, "RF_Dark", 9)
    for x in (-.2, .2):
        p.box((x, 0, .237), (.022, .30, .0016), "RF_Galv", 0)
        for s in (-1, 1):
            p.box((x, s * .15, .206), (.022, .0016, .062), "RF_Galv", 0)
    return p


@piece
def PileStone():
    p = new("PileStone")
    for x in (-.3, 0, .3):
        lumber(p, (x, 0, .02), (.07, .40, .04))
    for y in (-.15, -.05, .05, .15):
        lumber(p, (0, y, .049), (.88, .085, .018))
    z = .058
    for row, cells in enumerate(((3, 2), (3, 2), (2, 1))):
        for i in range(cells[0]):
            for j in range(cells[1]):
                h = .115
                c = ((i - (cells[0] - 1) / 2) * .285, (j - (cells[1] - 1) / 2) * .19, z + h / 2)
                p.box(c, (.272 + p.rng.uniform(-.01, .006), .178 + p.rng.uniform(-.008, .004), h), "BS_Stone", p.rng.uniform(.006, .014),
                      rot=(0, 0, p.rng.uniform(-3, 3)))
        z += .117
    p.lathe([(.12, 0), (.11, .10), (.085, .19), (.03, .20)], "RF_Fabric", 14, T(.50, .02, 0))        # a cement bag slumped at its end
    return p


@piece
def PileParts():
    p = new("PileParts")
    with p.at(T(-.16, 0, 0) @ R(0, 0, 4)):                                    # a slatted crate
        for z in (.03, .125, .22, .315):
            for s in (-1, 1):
                lumber(p, (0, s * .19, z), (.50, .016, .075))
                lumber(p, (s * .245, 0, z), (.016, .36, .075))
        for sx in (-1, 1):
            for sy in (-1, 1):
                lumber(p, (sx * .225, sy * .17, .175), (.035, .035, .35))
        p.box((0, 0, .27), (.44, .34, .02), "RF_Dark", .002)
        for i in range(5):
            x = -.16 + i * .08
            p.cyl((x, -.09, .28), (x, -.09, .345), .028, "RF_Galv", 14)
            p.box((x, .08, .305), (.06, .12, .05), "RF_Dark", .004)
            p.tube([(x, -.05, .33), (x + .01, .0, .355), (x, .05, .32)], .005, "RF_Copper", 6)
        nails(p, [(sx * .225, -.199, z) for sx in (-1, 1) for z in (.03, .125, .22, .315)], (0, -1, 0))
    with p.at(T(.30, .02, 0) @ R(0, 0, 20)):                                  # a wooden reel of cable on its side
        for z in (.012, .238):
            p.lathe([(.05, -.011), (.165, -.011), (.17, -.006), (.17, .006), (.165, .011), (.05, .011)], WOOD, 26, T(0, 0, z), cap=(False, False))
        prof = [(.05, .02)]
        for i in range(9):
            z = .034 + i * .0235
            prof += [(.128, z - .0117), (.137, z - .006), (.140, z), (.137, z + .006)]
        p.lathe(prof + [(.05, .23)], "RF_Rubber", 22, cap=(False, False))
        p.bolts([(.10 * math.cos(a), .10 * math.sin(a), .249) for a in (0, 1.57, 3.14, 4.71)], (0, 0, 1), .011)
        p.tube([(.13, .0, .20), (.18, .05, .12), (.24, .02, .015), (.20, -.10, .012), (.10, -.20, .012)], .012, "RF_Rubber", 7)
    return p


# ---- 2. the bare frame of a wall: half a cell, x 0 to 0.5

def _timber(name, full):
    p = new(name)
    d = .14
    lumber(p, (.25, 0, .024), (.5, d, .045))
    top = 2.91 if full else None
    for i, x in enumerate((.024, .40)):
        h = (top - .048) if full else (.56 if i == 0 else .34)
        if full or i == 0:
            lumber(p, (x, 0, .048 + h / 2), (.045, d, h), (0, 0, 0))
    if full:
        lumber(p, (.25, 0, 2.932), (.5, d, .045))
        lumber(p, (.25, 0, 2.978), (.5, d, .043))
        for z in (1.02, 2.02):
            lumber(p, (.212, 0, z), (.328, d - .004, .045))
        p.box((.25, -.077, 1.5), (.60, .018, .09), WOOD, .003, rot=(0, -66, 0))      # let-in brace
        nails(p, [(x, -.0715, z) for x in (.018, .03, .394, .406) for z in (.03, 2.93, 2.975)], (0, -1, 0))
        nails(p, [(x, -.0715, z) for x in (.05, .375) for z in (1.012, 1.03, 2.012, 2.03)], (0, -1, 0))
    else:
        p.box((.30, .02, .057), (.30, .06, .020), WOOD, .003, rot=(0, 0, 24))
        nails(p, [(x, -.04, .047) for x in (.12, .3, .45)], (0, 0, 1))
    return p


def _steel(name, full):
    p = new(name)
    w = .10
    channel(p, (0, 0, .025), (.5, 0, .025), .05, w, up=(0, 1, 0))
    if full:
        channel(p, (0, 0, 2.975), (.5, 0, 2.975), .05, w, up=(0, 1, 0))
        for x in (.028, .40):
            channel(p, (x, 0, .01), (x, 0, 2.99), .05, w - .008, up=(0, 1, 0))
            p.bolts([(x + .012, s * .0505, z) for s in (-1, 1) for z in (.022, 2.978)], (0, 1, 0), .005)
        for z in (1.0, 2.0):
            channel(p, (0, .0, z), (.5, .0, z), .025, .038, up=(0, 1, 0), t=.003, lip=.006)
        p.box((.21, -.053, 1.5), (3.02, .0022, .05), "RF_Galv", 0, rot=(0, -80.5, 0))     # a flat strap brace
        p.box((.05, -.055, .10), (.09, .003, .15), "RF_Galv", .001)
        p.bolts([(.03 + .025 * i, -.0565, .05 + .04 * j) for i in range(3) for j in range(3)], (0, -1, 0), .005)
        p.tube([(.0, .012, 1.35), (.12, .02, 1.33), (.25, .018, 1.36), (.40, .015, 1.34), (.5, .012, 1.35)], .009, "RF_Rubber", 7)
    else:
        channel(p, (.028, 0, .01), (.028, 0, .60), .05, w - .008, up=(0, 1, 0))
        p.cyl((.25, 0, .004), (.25, 0, .055), .007, "RF_Steel", 8)
        p.lathe([(.011, 0), (.011, .008)], "RF_Galv", 6, T(.25, 0, .012))
    return p


def _form(name, full):
    p = new(name)
    H = 2.95 if full else .50
    lumber(p, (.25, 0, .02), (.5, .30, .04))
    for s in (-1, 1):
        p.box((.25, s * .134, .04 + H / 2 - .02), (.5, .018, H - .04), "BS_Ply", .0015)
        zs = [.22 + .55 * i for i in range(5)] if full else [.24]
        for z in zs:
            lumber(p, (.25, s * .166, z), (.5, .045, .09), (0, 0, 0))
        lumber(p, (.12, s * .212, .04 + H / 2), (.075, .045, H - .10), (0, 0, 0))
        for z in zs:                                                                   # tie rods with their wing nuts
            p.cyl((.12, s * .234, z), (.12, s * .285, z), .008, "RF_Dark", 8)
            p.box((.12, s * .246, z), (.09, .008, .07), "RF_Dark", .002)
            p.box((.12, s * .262, z), (.075, .012, .018), "RF_Galv", .003, rot=(0, p.rng.uniform(0, 80), 0))
        nails(p, [(x, s * .144, z) for x in (.05, .30, .45) for z in (.10, H - .06)], (0, s, 0))
    for i, x in enumerate((.10, .27, .44)):                                            # rebar standing in it
        p.cyl((x, (-1) ** i * .05, .03), (x + .004, (-1) ** i * .05, H + (.05 if full else .32) + .05 * (i % 2)), .006, "RF_Dark", 7)
    for z in ([.5, 1.2, 1.9, 2.6] if full else [.35]):
        p.cyl((0, .056, z), (.5, .056, z), .005, "RF_Dark", 7)
    return p


@piece
def SillTimber():
    return _timber("SillTimber", False)


@piece
def ArmTimber():
    return _timber("ArmTimber", True)


@piece
def SillSteel():
    return _steel("SillSteel", False)


@piece
def ArmSteel():
    return _steel("ArmSteel", True)


@piece
def SillMasonry():
    return _form("SillMasonry", False)


@piece
def ArmMasonry():
    return _form("ArmMasonry", True)


# ---- 2. floors, roofs, machines
@piece
def JoistTimber():
    p = new("JoistTimber")
    for y in (-.375, 0, .375):
        lumber(p, (0, y, -.075), (1.0, .045, .145), (0, 0, 0))
    for x in (-.477, .477):
        lumber(p, (x, 0, -.075), (.043, .70, .14), (0, 0, 0))
    for y, x in ((-.19, .08), (.19, -.06)):
        lumber(p, (x, y, -.075), (.045, .33, .12), (0, 0, 0))
    nails(p, [(s * .5, y + d, z) for s in (-1, 1) for y in (-.375, 0, .375) for d in (-.01, .01) for z in (-.11, -.04)], (1, 0, 0))
    return p


@piece
def JoistSteel():
    p = new("JoistSteel")
    for y in (-.45, .45):
        p.ibeam((-.5, y, -.07), (.5, y, -.07), .075, .14, "RF_Galv", .006, .008)
    for x in (-.25, .25):
        channel(p, (x, -.41, -.06), (x, .41, -.06), .045, .10, t=.004)
        p.bolts([(x + .01, s * .41, -.06 + d) for s in (-1, 1) for d in (-.025, .025)], (0, 1, 0), .008)
    for a, b in (((-.5, -.40, -.02), (.5, .40, -.02)),):
        p.cyl(a, b, .006, "RF_Dark", 7)
    return p


def member(name, wood):
    p = new(name)
    if wood:
        lumber(p, (0, 0, .5), (.09, .09, 1.0), (0, 0, 0), .006)
    else:
        p.box((0, 0, .5), (.07, .07, 1.0), "RF_Galv", .006)
        p.box((0, 0, .008), (.15, .15, .014), "RF_Dark", .002)
        p.bolts([(sx * .055, sy * .055, .015) for sx in (-1, 1) for sy in (-1, 1)], (0, 0, 1), .009)
    return p


@piece
def PostTimber():
    return member("PostTimber", True)


@piece
def PostSteel():
    return member("PostSteel", False)


@piece
def RailTimber():
    p = new("RailTimber")
    lumber(p, (0, 0, .045), (1.0, .045, .09), (0, 0, 0), .005)
    return p


@piece
def RailSteel():
    p = new("RailSteel")
    channel(p, (-.5, 0, .045), (.5, 0, .045), .045, .085, t=.005)
    p.bolts([(s * .46, -.0235, .045 + d) for s in (-1, 1) for d in (-.02, .02)], (0, -1, 0), .007)
    return p


@piece
def Base():
    p = new("Base")
    for y in (-.44, .44):
        channel(p, (-.5, y, .045), (.5, y, .045), .06, .09, t=.006)
    for x in (-.35, .0, .35):
        channel(p, (x, -.41, .045), (x, .41, .045), .05, .08, t=.005)
    p.box((0, 0, .094), (.985, .94, .008), "RF_Steel", .002)
    p.bolts([(sx * .44, sy * .42, .098) for sx in (-1, 1) for sy in (-1, 1)], (0, 0, 1), .013, "RF_Galv")
    p.bolts([(sx * .44, 0, .098) for sx in (-1, 1)], (0, 0, 1), .009, "RF_Galv")
    p.cyl((.18, .16, .09), (.18, .16, .135), .035, "RF_Dark", 16)              # a capped cable stub
    p.tube([(.18, .16, .13), (.19, .13, .20), (.24, .08, .16), (.28, .05, .105)], .011, "RF_Rubber", 7)
    return p


# ---- 3. to reach it
@piece
def Scaffold():
    """One bay, x -0.5 to 0.5, from the wall (y 0) out to y 0.8; a person stands under its platform."""
    p = new("Scaffold")
    r = .021
    for x in (-.5, .5):
        for y in (.03, .78):
            p.cyl((x, y, .012), (x, y, 2.05 if y < .1 else 3.05), r, TUBE, 12)
            p.box((x, y, .006), (.13, .13, .010), TUBE, .002)
        for z in (1.92,):
            p.cyl((x, -.03, z), (x, .85, z), r, TUBE, 12)
    for y in (.03, .78):
        p.cyl((-.56, y, 1.965), (.56, y, 1.965), r, TUBE, 12)
    for z in (2.52, 2.98):
        p.cyl((-.55, .78, z), (.55, .78, z), r * .9, TUBE, 12)
    p.cyl((-.5, .815, 1.88), (.5, .815, .28), r * .85, TUBE, 10)               # brace on the outside
    for x in (-.5, .5):                                                         # couplers
        for y in (.03, .78):
            for z in (1.92, 1.965) + ((2.52, 2.98) if y > .1 else ()):
                p.box((x, y, z), (.062, .062, .05), "RF_Dark", .006)
                p.bolt((x + .031, y + .012, z), (1, 0, 0), .008)
    for i, y in enumerate((.10, .245, .39, .535, .68)):
        lumber(p, (p.rng.uniform(-.03, .03), y, 2.006), (1.08, .138, .038), (0, 0, p.rng.uniform(-.6, .6)))
    lumber(p, (0, .755, 2.09), (1.0, .022, .13), (0, 0, 0))                     # toe board
    with p.at(T(.26, .36, 2.026)):                                              # a bucket up there
        p.lathe([(.085, 0), (.108, .20), (.114, .205), (.108, .21), (.10, .20), (.080, .012)], "RF_Dark", 20, cap=(True, True))
        p.tube([(-.108, 0, .195), (-.10, .05, .29), (0, .07, .33), (.10, .05, .29), (.108, 0, .195)], .003, "RF_Galv", 6)
    return p


@piece
def Ladder():
    """3.2 m, leaning towards -y: its foot at y 0."""
    p = new("Ladder")
    with p.at(R(14, 0, 0)):
        for x in (-.20, .20):
            lumber(p, (x, 0, 1.6), (.032, .075, 3.2), (0, 0, 0), .007)
        for i in range(10):
            z = .28 + i * .30
            p.cyl((-.215, 0, z), (.215, 0, z), .016, WOOD, 10)
            for s in (-1, 1):
                p.bolt((s * .217, 0, z), (s, 0, 0), .006, "RF_Dark")
        for x in (-.20, .20):
            p.box((x, 0, .02), (.04, .083, .05), "RF_Rubber", .005)
    return p


@piece
def CableCoil():
    p = new("CableCoil")
    n = 90
    pts = []
    for i in range(n + 1):
        a = 2 * math.pi * i / 18
        r = .21 + .035 * math.sin(i * .37) + .012 * math.sin(i * 1.9)
        pts.append((r * math.cos(a), r * math.sin(a), .013 + .055 * i / n + .004 * math.sin(i * 1.3)))
    pts += [(.30, .05, .02), (.42, .10, .013), (.55, .04, .013), (.68, .09, .013)]
    p.tube(pts, .012, "RF_Rubber", 6)
    p.cyl((.67, .086, .013), (.74, .11, .015), .017, "RF_Dark", 10)
    for a in (40, 215):
        with p.at(R(0, 0, a) @ T(.21, 0, .045)):
            p.box((0, 0, 0), (.13, .02, .11), "RF_Fabric", .004)
    return p


@piece
def Toolbox():
    p = new("Toolbox")
    p.box((0, 0, .10), (.46, .21, .19), "RF_Olive", .008)
    p.box((0, 0, .200), (.47, .22, .018), "RF_Olive", .005)
    with p.at(T(0, .115, .205) @ R(-72, 0, 0)):                                 # its lid stands open
        p.box((0, .10, .02), (.47, .21, .035), "RF_Olive", .008)
    p.tube([(-.13, .20, .30), (-.13, .235, .30), (.13, .235, .30), (.13, .20, .30)], .009, "RF_Dark", 8, bend=.02)
    for x in (-.14, .14):
        p.box((x, -.110, .165), (.035, .008, .06), "RF_Galv", .002)
    p.cyl((-.16, .03, .222), (.13, .05, .226), .013, WOOD, 10)                  # hammer
    p.box((.145, .051, .228), (.032, .11, .032), "RF_Steel", .005)
    p.cyl((-.05, -.05, .218), (.16, -.06, .218), .008, "RF_Steel", 8)           # spanner
    p.lathe([(.022, -.006), (.022, .006)], "RF_Steel", 6, T(.17, -.06, .218))
    p.box((-.36, -.02, .032), (.30, .055, .062), WOOD, .004, rot=(0, 0, 38))    # level
    p.box((-.36, -.02, .064), (.06, .02, .003), "RF_Galv", 0, rot=(0, 0, 38))
    return p


# ---- 4. what is left lying
@piece
def OffcutsTimber():
    p = new("OffcutsTimber")
    for i in range(9):
        a, r = p.rng.uniform(0, 6.28), p.rng.uniform(.02, .26)
        L = p.rng.uniform(.05, .22)
        h = p.rng.choice((.018, .022, .043))
        p.box((r * math.cos(a), r * math.sin(a), h / 2 + .002), (L, p.rng.choice((.045, .09)), h), WOOD, .003,
              rot=(p.rng.uniform(-4, 4), p.rng.uniform(-3, 3), p.rng.uniform(0, 180)))
    for i in range(26):                                                         # shavings
        a, r = p.rng.uniform(0, 6.28), p.rng.uniform(.03, .33)
        with p.at(T(r * math.cos(a), r * math.sin(a), .012) @ R(p.rng.uniform(-30, 30), 0, p.rng.uniform(0, 360))):
            n, R0 = 9, p.rng.uniform(.008, .014)
            v, f = [], []
            for k in range(n):
                t = k * .75
                v += [(-.009, R0 * math.cos(t) * (1 + k * .08), R0 * math.sin(t)), (.009 + k * .001, R0 * math.cos(t) * (1 + k * .08), R0 * math.sin(t))]
            for k in range(n - 1):
                f += [(2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2), (2 * k + 2, 2 * k + 3, 2 * k + 1, 2 * k)]
            p.add(v, f, WOOD, grain=(0, 1, 0))
    nails(p, [(p.rng.uniform(-.25, .25), p.rng.uniform(-.25, .25), .003) for _ in range(8)], (.4, .8, .3))
    return p


@piece
def OffcutsSteel():
    p = new("OffcutsSteel")
    for i in range(7):
        a, r = p.rng.uniform(0, 6.28), p.rng.uniform(.02, .24)
        with p.at(T(r * math.cos(a), r * math.sin(a), 0) @ R(0, 0, p.rng.uniform(0, 360))):
            k = i % 3
            if k == 0:
                L = p.rng.uniform(.06, .14)
                channel(p, (-L, 0, .025), (L, 0, .025), .05, .05, t=.004)
            elif k == 1:
                w = p.rng.uniform(.05, .11)
                p.prism([(-w, 0), (w, 0), (w * .4, w * 1.1), (-w * .7, w * .8)], .004, "RF_Steel", T(0, 0, .004) @ R(90, 0, 0), ch=.0006)
            else:
                L = p.rng.uniform(.05, .15)
                p.cyl((-L, 0, .012), (L, .01, .012), .011, "RF_Dark", 9)
    for i in range(16):                                                         # swarf and spent rods
        a, r = p.rng.uniform(0, 6.28), p.rng.uniform(.03, .32)
        x, y = r * math.cos(a), r * math.sin(a)
        p.tube([(x + .012 * math.cos(k * 1.4) + k * .003, y + .012 * math.sin(k * 1.4), .006 + .003 * k) for k in range(6)], .0016, "RF_Steel", 4)
    p.bolts([(p.rng.uniform(-.25, .25), p.rng.uniform(-.25, .25), .001) for _ in range(9)], (0, 0, 1), .009)
    return p


@piece
def OffcutsStone():
    p = new("OffcutsStone")
    for i in range(24):
        a, r = p.rng.uniform(0, 6.28), p.rng.uniform(.0, .32) ** .9
        s = p.rng.uniform(.012, .05) * (1.6 if i < 5 else 1)
        with p.at(T(r * math.cos(a), r * math.sin(a), s * .45) @ R(p.rng.uniform(0, 360), p.rng.uniform(0, 360), 0)):
            n = 6
            rs = [[(q * s * p.rng.uniform(.75, 1.1) * math.cos(6.283 * k / n), q * s * p.rng.uniform(.75, 1.1) * math.sin(6.283 * k / n), z * s) for k in range(n)]
                  for q, z in ((.55, -.6), (1.0, -.15), (.85, .35), (.4, .6))]
            p.rings(rs, "BS_Stone")
    return p


@piece
def Dust():
    """A low drift of sawdust and grit, thinning to nothing at a ragged edge."""
    p = new("Dust")
    n = 40
    prof = ((.0, .014), (.10, .013), (.20, .010), (.30, .006), (.38, .002), (.43, -.006))
    edge = [1 + .16 * math.sin(3 * a + 1) + .10 * math.sin(7 * a) + .07 * math.sin(13 * a + 2) for a in (6.283 * k / n for k in range(n))]
    rs = [[(max(r, .002) * edge[k] ** (r / .43) * math.cos(6.283 * k / n), max(r, .002) * edge[k] ** (r / .43) * math.sin(6.283 * k / n),
            z + (.0025 * math.sin(k * 2.1 + r * 40) if 0 < r < .4 else 0)) for k in range(n)] for r, z in prof]
    p.rings(rs[::-1], "BS_Dust", cap=(False, True))
    for i in range(30):
        a, r = p.rng.uniform(0, 6.28), p.rng.uniform(.05, .42)
        s = p.rng.uniform(.003, .008)
        p.box((r * math.cos(a), r * math.sin(a), .010 * (1 - r / .5) + s * .3), (s * 2.4, s, s), WOOD if i % 2 else "BS_Stone", 0, rot=(0, 0, p.rng.uniform(0, 180)))
    return p
