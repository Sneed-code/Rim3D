"""Oil works: the one steel pipe kit (docs/design/oil.md "Pipes"). Every piece is one metre and meets its neighbours at the
cell's edge, 0.30 m over the ground, whatever flows in it. UOilSubsystem puts them together from the sim's joins."""
from kit import *  # noqa: F403


@piece("OI_P_Straight")
def _(p):
    pipe(p, [(-.5, 0, ZP), (.5, 0, ZP)])
    weld(p, (-.31, 0, ZP), (1, 0, 0))
    p.box((.12, -RP - .001, ZP + .02), (.16, .004, .05), "RF_Steel", 0.001)


@piece("OI_P_Flange")
def _(p):
    pipe(p, [(-.5, 0, ZP), (-.13, 0, ZP)])
    pipe(p, [(.13, 0, ZP), (.5, 0, ZP)])
    joint(p, (0, 0, ZP), (1, 0, 0))
    pipe(p, [(-.14, 0, ZP), (-.05, 0, ZP)])
    pipe(p, [(.05, 0, ZP), (.14, 0, ZP)])
    # bonding strap over the gasket
    p.tube([(-.20, -.053, ZP + .121), (-.13, -.078, ZP + .175), (-.05, -.097, ZP + .213), (.05, -.097, ZP + .213), (.13, -.078, ZP + .175),
            (.20, -.053, ZP + .121)], .006, "RF_Copper", 6)
    for x in (-.20, .20):
        p.cyl((x, -.048, ZP + .110), (x, -.060, ZP + .137), .013, "RF_Steel", 6, ch=0.002)


@piece("OI_P_Cradle")
def _(p):
    pipe(p, [(-.5, 0, ZP), (.5, 0, ZP)])
    weld(p, (.33, 0, ZP), (1, 0, 0))
    sleeper(p, 0, 0, 0)
    saddle(p, (0, 0, ZP), base=.11)
    p.lathe([(.36, -.02), (.30, .012), (.20, .02)], "OI_Crust", 14, cap=(False, True))


@piece("OI_P_Elbow")
def _(p):
    # joins +X and the sim's +Y (Blender's -Y)
    pipe(p, [(.5, 0, ZP), (0, 0, ZP), (0, -.5, ZP)], bend=.36)
    sleeper(p, .06, -.06, 45, .5)
    saddle(p, (.085, -.085, ZP), (1, 1, 0), base=.11)


def hub(p):
    c = (0, 0, ZP)
    p.lathe([(.178 * math.cos(math.radians(a)), .178 * math.sin(math.radians(a))) for a in range(-84, 61, 8)] + [(.088, .165), (.085, .20)], "RF_Dark", 36, m=T(*c))
    for ax in ((1, 0, 0), (0, 1, 0)):
        ring(p, c, ax, .172, .010, "RF_Dark", 32, 8)
    flange(p, (0, 0, ZP + .215), (0, 0, 1), .12, n=6, blind=True)


@piece("OI_P_Hub")
def _(p):
    # a forged fitting: tees, crossings, uneven ground
    hub(p)
    p.cyl((0, 0, 0), (0, 0, .12), .05, "OI_Oxide", 14)
    p.box((0, 0, .012), (.26, .26, .024), "OI_Oxide", 0.004)
    p.bolts([(x, y, .024) for x in (-.1, .1) for y in (-.1, .1)], (0, 0, 1), .014, "RF_Steel")


@piece("OI_P_HubTop")
def _(p):
    # the same on top of a support, where the pipe comes up from the ground
    hub(p)


@piece("OI_P_Arm")
def _(p):
    pipe(p, [(0, 0, ZP), (.5, 0, ZP)])
    p.cyl((.155, 0, ZP), (.235, 0, ZP), RP * 1.2, "RF_Dark", 24, r2=RP * 1.05)
    weld(p, (.24, 0, ZP), (1, 0, 0))


@piece("OI_P_Cap")
def _(p):
    # a dead end: the blind lid of a run that comes in from +X
    neck(p, (.03, 0, ZP), (-1, 0, 0))
    flange(p, (0, 0, ZP), (-1, 0, 0), blind=True)
    p.box((-.075, 0, ZP), (.035, .10, .02), "RF_Dark", 0.004)
    sleeper(p, .2, 0, 0, .5)
    saddle(p, (.2, 0, ZP), base=.11)


@piece("OI_P_Valve")
def _(p):
    # both ends open pipe, so the one that joins nothing is a mouth
    c = (0, 0, ZP)
    valve(p, c, (1, 0, 0), wheel_part="Wheel")
    for s in (-1, 1):
        pipe(p, [(s * .32, 0, ZP), (s * .48, 0, ZP)])
        bore(p, (s * .5, 0, ZP), (s, 0, 0))
        sleeper(p, s * .40, 0, 0, .5)
        saddle(p, (s * .40, 0, ZP), base=.11)
    p.box((0, 0, .02), (.34, .30, .04), "RF_Concrete", 0.01)
    p.cyl((0, 0, .03), (0, 0, .13), .05, "OI_Oxide", 12)


@piece("OI_P_Mouth")
def _(p):
    # comes in from the back (+Y) and dives under its front (-Y)
    pipe(p, [(0, .5, ZP), (0, .02, ZP), (0, -.40, -.55)], bend=.26)
    flange(p, (0, .28, ZP), (0, 1, 0))
    # the hole's steel ring in a poured collar, spoil round it
    for i in range(12):
        a = 2 * math.pi * i / 12
        with p.at(T(.31 * math.cos(a), -.12 + .33 * math.sin(a), 0) @ R(0, 0, math.degrees(a))):
            p.box((0, 0, .03), (.15, .175, .14 + .02 * (i % 3)), "RF_Concrete", 0.018)
    ring(p, (0, -.13, .085), (0, 0, 1), .235, .016, "OI_Oxide", 30, 8)
    p.cyl((0, -.13, -.30), (0, -.13, .02), .232, "RF_Dark", 24, cap=(True, False))
    p.lathe([(.70, -.05), (.60, .012), (.48, .045), (.40, .03), (.36, -.02)], "OI_Crust", 26, m=T(0, -.12, 0) @ Matrix.Diagonal((.72, .72, 1, 1)), cap=(False, False))
    for i in range(9):
        a = p.rng.uniform(0, 6.28)
        r = p.rng.uniform(.38, .46)
        s = p.rng.uniform(.04, .09)
        p.box((r * math.cos(a), -.08 + r * .9 * math.sin(a), .03), (s, s * 1.3, s * .8), "RF_Concrete", 0.012, rot=(p.rng.uniform(-30, 30), 20, p.rng.uniform(0, 90)))


@piece("OI_P_Post")
def _(p):
    # the pipe on top runs along Y; the trestle stands across it, its ties either side of a riser
    top = ZT - RP - .02
    for s in (-1, 1):
        p.box((s * .40, 0, .03), (.30, .42, .16), "RF_Concrete", 0.02)
        p.box((s * .40, 0, .12), (.22, .26, .02), "OI_Oxide", 0.003)
        p.bolts([(s * .40 + x, y, .13) for x in (-.08, .08) for y in (-.10, .10)], (0, 0, 1), .015, "RF_Steel")
        with p.structure():
            p.ibeam((s * .40, 0, .13), (s * .27, 0, top - .16), .13, .13, "OI_Oxide", up=(1, 0, 0))
        for y in (-1, 1):
            p.prism([(0, 0), (.13, 0), (0, .20)], .010, "OI_Oxide", T(s * .335, y * .06, .13) @ R(0, 0, 90 if s < 0 else 90))
        p.tube([(s * .31, 0, top - .70), (s * .02, 0, top - .17)], .022, "OI_Oxide", 8)
    for z in (1.25, 2.55):
        w = .74 - z * .068
        for y in (-1, 1):
            p.box((0, y * .175, z), (w + .12, .008, .09), "OI_Oxide", 0.002)
            p.box((0, y * .190, z + .041), (w + .12, .034, .008), "OI_Oxide", 0.002)
            for s in (-1, 1):
                p.box((s * w * .5, y * .12, z), (.07, .11, .012), "OI_Oxide", 0.002)
                p.bolts([(s * w * .5 + d, y * .180, z) for d in (-.03, .03)], (0, y, 0), .013, "RF_Steel")
    p.ibeam((-.42, 0, top - .085), (.42, 0, top - .085), .14, .15, "OI_Oxide")
    for s in (-1, 1):
        for y in (-.045, .045):
            p.box((s * .29, y, top - .085), (.008, .06, .12), "OI_Oxide", 0.001)
    saddle(p, (0, 0, ZT), (0, 1, 0), base=top - .01)


@piece("OI_P_Riser")
def _(p):
    pipe(p, [(0, 0, ZP), (0, 0, ZT)])
    joint(p, (0, 0, 1.75), (0, 0, 1))
    weld(p, (0, 0, .72), (0, 0, 1))
    weld(p, (0, 0, 3.3), (0, 0, 1))
    for z in (1.25, 2.55):
        ring(p, (0, 0, z), (0, 0, 1), RP + .012, .012, "RF_Steel", 24, 6)


@piece("OI_TarBubble")
def _(p):
    p.lathe([(.16, 0), (.145, .045), (.105, .085), (.055, .108), (.01, .115)], "OI_Tar", 24, cap=(False, True))


@piece("OI_TarLumps")
def _(p):
    # hardened tar, a drowned branch and stones at a pool's rim
    r = p.rng
    for i in range(7):
        a, q = r.uniform(0, 6.28), r.uniform(.05, .42)
        s = r.uniform(.06, .17)
        prof = [(s * 1.15, -.03), (s, s * .22), (s * .7, s * .45), (s * .2, s * .55)]
        p.lathe([(x * r.uniform(.9, 1.1), z) for x, z in prof], "OI_Crust" if i % 3 else "OI_Tar", 11, m=T(q * math.cos(a), q * math.sin(a), 0) @ R(r.uniform(-9, 9), r.uniform(-9, 9), r.uniform(0, 360)), cap=(False, True))
    p.tube([(-.45, .10, .02), (-.15, .05, .10), (.12, -.04, .13), (.40, -.02, .06)], .022, "OI_Crust", 8)
    p.tube([(.10, -.04, .13), (.22, -.16, .20), (.26, -.26, .19)], .012, "OI_Crust", 7)
