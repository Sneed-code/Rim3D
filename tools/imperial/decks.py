"""The rooms below the bridge: engine room, crew quarters, mess, armoury. Same kit, sheets and rules as the others (inside.py).

Each stands on z = 0 with its middle at x = 0, y running from the door wall (y = 0) inwards.
"""
import math

import furniture as fur
import ornaments as orn
from islib import R, S, T, Kit, basis
from mathutils import Vector
from roomkit import ceiling, crate, floor, lamp, wall


def shellroom(k, w, d, h, mat="IS_Grey", deck="IS_Floor", ribs=2.2, exits=("near",), mix=None):
    """Four lined walls, deck and ceiling of a plain room w wide, d deep; doorways in the near and far wall as asked."""
    P = [(-w / 2, 0), (w / 2, 0), (w / 2, d), (-w / 2, d)]
    floor(k, P, deck, (1.2, 2.2), mix or [("IS_Deck", .14), ("IS_Dark", .14)])
    ceiling(k, P, h)
    for a, b, way in ((P[3], P[0], ""), (P[2], P[3], "far"), (P[1], P[2], ""), (P[0], P[1], "near")):
        wall(k, b, a, h, mat, .9, ribs=ribs if abs(a[0] - b[0]) < .1 else 0, doors=(w / 2,) if way in exits else ())


def beams(k, w, d, h, step=2.2, n=5):
    """Ceiling beams across the room with clamps, cable trays and pipes running the length of it."""
    m = max(1, round(d / step))
    for i in range(m + 1):
        y = min(d - .15, max(.15, d * i / m))
        k.bar((-w / 2, y, h - .12), (w / 2, y, h - .12), .24, .28, "IS_Dark", .03)
        k.bar((-w / 2, y, h - .275), (w / 2, y, h - .275), .10, .04, "IS_Bronze", .008)
        for s in (-1, 1):
            k.solid([(s * x, y + e * .10, z) for e in (-1, 1) for x, z in ((w / 2, h - .30), (w / 2, h - .95), (w / 2 - .12, h - .95), (w / 2 - .62, h - .30))], "IS_Grey", .02)
            for z in (.42, .62, .82):
                with k.at(basis((s * (w / 2 - .14 - (.82 - z) * .7), y - .10, h - z), (0, -1, 0))):
                    k.bolt(.016)
    for s in (-1, 1):
        for j in range(n):
            x = s * (w / 2 - .34 - j * .105)
            r = (.045, .028, .036, .020, .032)[j % 5]
            k.cyl((x, 0, h - .35 - r), (x, d, h - .35 - r), r, ("IS_Steel", "IS_Bronze", "IS_Dark", "IS_Cloth", "IS_Dark")[j % 5], 9, ch=0)
        for i in range(2 * m):
            k.box((s * (w / 2 - .55), d * (i + .5) / (2 * m), h - .335), (.62, .05, .03), "IS_Steel", .005)


def strip(k, p, L, watts, along=True, w=.34):
    """Ceiling lamp: tray, two tubes behind a grille."""
    a, b = (w, L) if along else (L, w)
    k.box(p, (a, b, .09), "IS_Bronze", .02)
    k.box((p[0], p[1], p[2] - .050), (a - .08, b - .08, .012), "IS_LitBig", 0, .95)
    n = round(L / .16)
    for i in range(n):
        q = -L / 2 + L * (i + .5) / n
        k.box((p[0] + (0 if along else q), p[1] + (q if along else 0), p[2] - .064), (a - .04 if along else .014, .014 if along else b - .04, .020), "IS_Steel", 0)
    for s in (-1, 1):                                                                   # a slit on each side lights the ceiling
        k.box((p[0] + (s * (a / 2 + .012) if along else 0), p[1] + (0 if along else s * (b / 2 + .012)), p[2] + .01), (.012 if along else a - .1, b - .1 if along else .012, .03), "IS_Lit", 0, .9)
    lamp(k, (p[0], p[1], p[2] - .10), a, b, (0, 0, -1), watts)
    lamp(k, (p[0], p[1], p[2] - .16), a * 1.4, b * 1.4, (0, 0, 1), watts * .22)


def stool(k, z=.46):
    k.cyl((0, 0, 0), (0, 0, .02), .15, "IS_Dark", 16, ch=.004)
    k.cyl((0, 0, .02), (0, 0, z - .06), .03, "IS_Steel", 12, ch=0)
    k.lathe([(.05, z - .10), (.17, z - .05), (.18, z - .03)], "IS_Dark", 20, None, .4, False)
    k.lathe([(.18, z - .03), (.185, z), (.16, z + .022), (.08, z + .03), (.001, z + .028)], "IS_Leather", 20, None, .5, False)


# ---------------------------------------------------------------- engine room

def coil(k, r, z, n=18):
    """One magnet ring round the reactor: core, wound segments, clamps with lamps."""
    k.lathe([(r, z - .16), (r + .34, z - .16), (r + .40, z - .10), (r + .40, z + .10), (r + .34, z + .16), (r, z + .16)], "IS_Dark", 40, None, .38, False)
    k.lathe([(r + .405, z - .03), (r + .415, z), (r + .405, z + .03)], "IS_Cyan", 40, None, .5, False)
    for i in range(n):
        with k.at(R(0, 0, 360 * i / n)):
            if i % 3 == 0:
                k.solid([(x, y, zz) for y in (-.13, .13) for x, zz in ((r - .04, z - .25), (r + .50, z - .25), (r + .56, z - .12), (r + .56, z + .12), (r + .50, z + .25), (r - .04, z + .25))], "IS_White", .02)
                k.box((r + .565, 0, z), (.02, .14, .16), "IS_Bronze", .005)
                for q in (-.18, .18):
                    with k.at(basis((r + .53, 0, z + q), (1, 0, .0))):
                        k.bolt(.022)
            else:
                for q in range(5):
                    k.box((r + .22, -.12 + q * .06, z), (.44, .030, .39), "IS_Bronze", .008, .42 + .04 * (q % 2))


def engine():
    """Engine room, two decks high: the reactor in the middle in its magnet rings, feed pipes to the four engines aft, a gallery round it."""
    W, D, H = 17.0, 15.0, 7.6
    k = Kit("IS_EngineRoom")
    k.fine = 2.2
    P = [(-W / 2, 0), (W / 2, 0), (W / 2, D), (-W / 2, D)]
    floor(k, P, "IS_Deck", (1.4, 2.6), [("IS_Dark", .3), ("IS_Floor", .2)])
    ceiling(k, P, H, "IS_Dark")
    for a, b in ((P[0], P[3]), (P[3], P[2]), (P[2], P[1]), (P[1], P[0])):
        wall(k, a, b, H, "IS_Grey", 1.1, size=(1.6, 3.0), doors=(W / 2,) if a[1] == b[1] == 0 else ())
    c = Vector((0, 7.4))
    # the reactor: foot, glass with the burning gas in it, magnet rings, a head that hangs from the ceiling
    with k.at(T(c.x, c.y, 0)):
        k.lathe([(2.9, 0), (2.9, .14), (2.75, .20), (2.2, .24), (2.1, .55), (1.7, .75), (1.55, 1.15), (1.15, 1.35)], "IS_Dark", 48, None, .36, False)
        k.lathe([(2.92, .05), (2.96, .10), (2.92, .15)], "IS_Bronze", 48, None, .5, False)
        k.lathe([(1.15, 5.75), (1.55, 5.95), (1.8, 6.4), (2.3, 6.7), (2.4, H)], "IS_Dark", 48, None, .34, False)
        core = [(.42, 1.35), (.52, 1.7), (.40, 2.3), (.55, 2.9), (.62, 3.55), (.55, 4.2), (.40, 4.8), (.52, 5.4), (.42, 5.75)]
        k.lathe(core, "IS_Plasma", 28, None, .5, False)
        for a in range(6):                                                              # threads of gas wound round the bright core
            k.tube([((.60 + .10 * math.sin(t * .6 + a)) * math.cos(t * .42 + a * 1.05), (.60 + .10 * math.sin(t * .6 + a)) * math.sin(t * .42 + a * 1.05), 1.4 + 4.3 * t / 30) for t in range(31)], .018, "IS_JetRim", 5)
        for i in range(12):                                                             # bars of the cage, between them one sees in
            a = math.tau * i / 12
            k.bar((1.08 * math.cos(a), 1.08 * math.sin(a), 1.3), (1.08 * math.cos(a), 1.08 * math.sin(a), 5.8), .09, .07, "IS_Steel", .012, (math.cos(a), math.sin(a), 0))
        for z in (1.75, 2.95, 4.15, 5.35):
            coil(k, 1.12, z)
        for i in range(16):
            a = math.tau * i / 16
            with k.at(R(0, 0, math.degrees(a))):
                k.solid([(x, y, z) for y in (-.09, .09) for x, z in ((2.15, .22), (2.8, .2), (2.8, .34), (2.0, .95), (1.75, .95))], "IS_White" if i % 2 else "IS_Grey", .02)
                k.box((2.5, 0, .52), (.05, .04, .16), "IS_Lit" if i % 4 else "IS_Red", 0, .8)
                fur.hose(k, [(1.6, .22, .9), (1.95, .26, 1.0), (2.35, .30, .75), (2.6, .30, .3), (3.3, .32, .06), (3.9, .30, .05)], .05 if i % 2 else .032, "IS_Dark", 8, 14, 6)
                k.solid([(x, y, z) for y in (-.07, .07) for x, z in ((1.7, 6.05), (2.3, 6.55), (2.3, 6.75), (1.6, 6.45))], "IS_Grey", .015)
        k.lathe([(3.95, .012), (3.80, .012)], "IS_Hazard", 48, None, .5, False)
        for i in range(24):
            a = math.tau * i / 24
            if i not in (17, 18, 19):
                k.bar((3.45 * math.cos(a), 3.45 * math.sin(a), 0), (3.45 * math.cos(a), 3.45 * math.sin(a), 1.05), .05, .05, "IS_Bronze", .008)
                b = math.tau * (i + 1) / 24
                if i != 16:
                    for z in (1.05, .58):
                        k.bar((3.45 * math.cos(a), 3.45 * math.sin(a), z), (3.45 * math.cos(b), 3.45 * math.sin(b), z), .045, .045, "IS_Bronze", .008)
    for z, w_ in ((2.0, 300), (3.6, 420), (5.2, 300)):
        for i in range(6):
            a = math.tau * (i + .5) / 6
            lamp(k, (c.x + 1.25 * math.cos(a), c.y + 1.25 * math.sin(a), z), .7, 1.0, (math.cos(a), math.sin(a), -.1), w_ / 6, (.45, .72, 1.0))
    # aft: four big feeds that go through the wall to the engines, with valves and pumps
    for s in (-1, 1):
        for x, z, r in ((2.6, 2.3, .72), (6.1, 1.75, .56)):
            y0 = 11.0
            k.cyl((s * x, y0, z), (s * x, D, z), r, "IS_White", 32, ch=.03)
            for y in (y0 + .1, 12.4, 13.7, 14.7):
                k.cyl((s * x, y - .10, z), (s * x, y + .10, z), r + .12, "IS_Dark", 32, ch=.03)
                for i in range(14):
                    a = math.tau * i / 14
                    k.cyl((s * x + (r + .07) * math.cos(a), y - .13, z + (r + .07) * math.sin(a)), (s * x + (r + .07) * math.cos(a), y + .13, z + (r + .07) * math.sin(a)), .024, "IS_Steel", 6, ch=.004)
            k.lathe([(r + .02, 0), (r + .05, .04), (r + .02, .08)], "IS_Cyan", 32, basis((s * x, 13.0, z), (0, 1, 0)), .5, False)
            k.lathe([(r, 0), (r * .92, -.12), (r * .55, -.30), (r * .5, -.42)], "IS_Bronze", 32, basis((s * x, y0, z), (0, 1, 0)), .5, False)
            fur.hose(k, [(s * x, y0 - .35, z), (s * x * .92, y0 - 1.0, z + .1), (s * x * .7, 9.9, z * .8 + .5), (s * 1.7, 9.1, 1.6 if x < 4 else 5.0), (s * 1.0, 8.6, 1.5 if x < 4 else 5.2)], r * .42, "IS_Dark", 14, 26, 12)
            for y in (11.7, 14.2):                                                      # cradles under the pipe
                k.solid([(s * x + e, y + q, zz) for q in (-.12, .12) for e, zz in ((-r - .1, 0), (r + .1, 0), (-r * .75, z - r * .5), (r * .75, z - r * .5))], "IS_Grey", .02)
            with k.at(basis((s * x, 12.4, z + r + .1), (0, 0, 1))):                      # hand wheel
                k.cyl((0, 0, 0), (0, 0, .34), .05, "IS_Steel", 10, ch=0)
                k.tube([(.26 * math.cos(math.tau * i / 24), .26 * math.sin(math.tau * i / 24), .34) for i in range(25)], .022, "IS_Cloth", 8)
                for i in range(4):
                    a = math.tau * i / 4
                    k.bar((0, 0, .34), (.25 * math.cos(a), .25 * math.sin(a), .34), .03, .02, "IS_Steel", .004)
    # gallery 3.4 m up along both sides and the near wall, stairs, lamps under it
    G = 3.4
    def deckrun(x0, x1, y0, y1):
        k.plates([(x0, y0, G), (x1, y0, G), (x1, y1, G), (x0, y1, G)], "IS_Deck", (1.0, 1.8), t=(.03, .04), gap=.02, ch=.008, detail=0)
        k.box(((x0 + x1) / 2, (y0 + y1) / 2, G - .06), (x1 - x0, y1 - y0, .10), "IS_Dark", .02)
    for s in (-1, 1):
        a, b = sorted((s * (W / 2 - 1.9), s * (W / 2 - .1)))
        deckrun(a, b, .1, D - .1)
        e = s * (W / 2 - 1.9)
        k.bar((e, .1, G - .10), (e, D - .1, G - .10), .16, .26, "IS_Grey", .02)
        k.bar((e - s * .085, .1, G - .10), (e - s * .085, D - .1, G - .10), .012, .08, "IS_Hazard", 0)
        k.rail([(e, 1.9, G), (e, D - .1, G)], 1.05, 1.5)
        for y in (1.9, 4.6, 7.4, 10.2, 13.0):
            k.bar((e, y, 0), (e, y, G - .2), .20, .20, "IS_Dark", .02, (1, 0, 0))
            for x in (-.07, .07):
                k.cyl((e + x - s * .13, y, .2), (e + x - s * .13, y, G - .25), .022, "IS_Steel" if x > 0 else "IS_Bronze", 8, ch=0)
            k.box((e, y, .12), (.36, .36, .24), "IS_Steel", .02)
            k.solid([(x, y + q, z) for q in (-.08, .08) for x, z in ((e + s * .1, G - .2), (e + s * 1.1, G - .15), (e + s * .1, G - 1.0), (e + s * .24, G - 1.0))], "IS_Grey", .015)
            strip(k, (e + s * .95, min(D - 1.2, y + 1.35), G - .16), 1.2, 80)
        for i, y in enumerate((3.2, 5.6, 8.0)):
            with k.at(T(s * (W / 2 - .75), y, 0) @ R(0, 0, -90 * s)):
                if i != 1:
                    fur.rack(k, (("reactor", "waves"), ("guns", "log"), ("alarm", "hull"), ("ship", "reactor"))[i + (s > 0)], 1.08)
                else:
                    fur.desk(k, 1.8, ("reactor", "alarm") if s > 0 else ("waves", "hull"), hood=False)
        for i, y in enumerate((2.6, 5.2, 8.6, 11.6)):                                     # on the gallery wall: panels, pipes, lockers
            with k.at(basis((s * (W / 2 - .12), y, G + 1.35), (-s, 0, 0))):
                if i == 1:
                    fur.locker(k)
                else:
                    for q in range(3):
                        fur.panel(k, -.75 + q * .75, 0, .70, 1.3, .02, k.rng.choice(("IS_White", "IS_Grey", "IS_Dark")))
            strip(k, (s * (W / 2 - 1.0), y + .6, H - .35), 1.4, 170)
    deckrun(-W / 2 + 1.9, W / 2 - 1.9, .1, 1.9)
    k.bar((-W / 2 + 1.9, 1.9, G - .10), (W / 2 - 1.9, 1.9, G - .10), .16, .26, "IS_Grey", .02)
    k.rail([(-W / 2 + 1.9, 1.9, G), (3.0, 1.9, G)], 1.05, 1.5)
    k.rail([(4.3, 1.9, G), (W / 2 - 1.9, 1.9, G)], 1.05, 1.5)
    n = 15                                                                              # stairs from the gallery down
    for i in range(n):
        z, y = G - (i + 1) * G / (n + 1), 2.05 + i * .24
        k.box((3.65, y, z), (1.15, .27, .04), "IS_Deck", .008)
        k.box((3.65, y - .125, z), (1.15, .02, .055), "IS_Bronze", .004)
    for s in (-1, 1):
        k.bar((3.65 + s * .62, 1.95, G - .12), (3.65 + s * .62, 2.05 + n * .24, .05), .06, .26, "IS_Grey", .012)
        k.bar((3.65 + s * .62, 1.95, G + 1.0), (3.65 + s * .62, 2.05 + n * .24, 1.05), .045, .045, "IS_Bronze", .008)
        for i in range(0, n + 1, 4):
            y = 1.95 + i * .245
            z = G - i * G / (n + .3)
            k.bar((3.65 + s * .62, y, max(0, z - .1)), (3.65 + s * .62, y, z + 1.0), .04, .04, "IS_Bronze", .006)
    # overhead: beams, a crane, cable looms to the head of the reactor
    for y in (1.4, 4.2, 10.6, 13.4):
        k.bar((-W / 2, y, H - .2), (W / 2, y, H - .2), .34, .42, "IS_Dark", .04)
        k.bar((-W / 2, y, H - .43), (W / 2, y, H - .43), .14, .05, "IS_Bronze", .01)
        for x in (-4.2, 4.2):
            strip(k, (x, y + .75, H - .30), 1.5, 260, False)
    for i in range(10):
        a = math.tau * (i + .5) / 10
        d = Vector((math.cos(a), math.sin(a)))
        fur.hose(k, [(*(c + d * 2.2), 6.9), (*(c + d * 3.0), 6.6), (*(c + d * 4.2), 6.75), (*(c + d * 5.4), 7.3)], .07 if i % 2 else .045, "IS_Dark", 9, 12, 5)
    crate(k, -4.4, 2.9, a=12)
    crate(k, -4.5, 2.95, .8, .6, .5, .7, -8, "IS_Grey")
    crate(k, -5.7, 2.6, .9, .8, .8, 0, 4, "IS_White")
    with k.at(T(-2.6, 3.2, 0) @ R(0, 0, 200)):
        toolcart(k)
    return k


def toolcart(k):
    for z in (.18, .52, .88):
        k.box((0, 0, z), (.95, .55, .035), "IS_Steel", .008)
        k.ring([(-.475, -.275, z + .0175), (.475, -.275, z + .0175), (.475, .275, z + .0175), (-.475, .275, z + .0175)], .015, .035, "IS_Dark", .004)
    for x in (-.45, .45):
        for y in (-.25, .25):
            k.bar((x, y, .09), (x, y, .95), .03, .03, "IS_Dark", .005)
            k.cyl((x, y - .02, .065), (x, y + .02, .065), .065, "IS_Leather", 14, ch=.008)
    k.cyl((-.52, -.25, .95), (-.52, .25, .95), .015, "IS_Bronze", 8, ch=0)
    for i in range(9):                                                                  # spanners, a driver, a meter
        with k.at(T(-.38 + i * .085, k.rng.uniform(-.08, .08), .91) @ R(0, 0, 90 + k.rng.uniform(-16, 16))):
            L = k.rng.uniform(.16, .30)
            k.box((0, 0, 0), (L, .018, .010), "IS_Steel", .003)
            k.cyl((L / 2, 0, -.007), (L / 2, 0, .007), .022, "IS_Steel", 6, ch=.002)
            k.cyl((-L / 2, 0, -.007), (-L / 2, 0, .007), .017, "IS_Bronze" if i % 3 == 0 else "IS_Steel", 6, ch=.002)
    for x in (-.2, .22):
        k.box((x, 0, .65), (.34, .40, .22), "IS_White" if x < 0 else "IS_Grey", .015)
        k.box((x, -.205, .68), (.12, .02, .03), "IS_Dark", .004)
    k.box((.05, 0, .31), (.7, .42, .22), "IS_Dark", .02)


# ---------------------------------------------------------------- crew quarters

def bunk(k, W=2.15, D=.95):
    """Two berths over each other in one steel frame, front towards -y: padded nook, curtain, reading lamp, net, drawers, ladder."""
    H = 2.42
    for s in (-1, 1):
        k.solid([(s * (W / 2 - x), y, z) for x in (0, .07) for y, z in ((-D / 2, 0), (D / 2, 0), (-D / 2, H - .15), (-D / 2 + .15, H), (D / 2, H))], "IS_White", .015)
        k.box((s * (W / 2 - .035), -D / 2 - .006, 1.2), (.075, .02, 2.1), "IS_Bronze", .005)
        for z in (.3, .9, 1.5, 2.1):
            with k.at(basis((s * (W / 2 - .035), -D / 2 - .016, z), (0, -1, 0))):
                k.bolt(.010)
    k.box((0, D / 2 - .02, H / 2), (W - .1, .04, H - .02), "IS_Grey", .01)
    k.box((0, 0, H - .03), (W, D, .06), "IS_White", .012)
    for f, z0 in enumerate((.42, 1.46)):
        k.box((0, 0, z0 - .05), (W - .12, D - .02, .09), "IS_Dark", .012)
        k.box((0, -D / 2 + .012, z0 + .01), (W - .14, .035, .15), "IS_Bronze", .010)
        flat = lambda u, v, o, z0=z0: Vector((-(W / 2 - .11) + (W - .22) * u, -.40 + .80 * (v + 1) / 2, z0 + .06 + o))  # noqa: E731
        for i in range(6):                                                              # mattress in six stuffed parts, cover thrown back
            fur.pad(k, flat, i / 6 + .003, (i + 1) / 6 - .003, -.98, .98, "IS_Leather", .075, 5, 10)
        cx = [(.34 + .60 * i / 22) for i in range(23)]
        ph = k.rng.uniform(0, 6)
        rows = [[Vector((-(W / 2 - .11) + (W - .22) * u, -.44 + .86 * j / 14, z0 + .155 + .020 * math.sin(u * 21 + ph + j * .5) + .014 * math.sin(j * 1.3 + u * 9 + ph) + (.03 if i < 3 else 0)
                         - (.05 if j == 0 else 0))) for i, u in enumerate(cx)] for j in range(15)]
        fur.loft(k, rows, "IS_Cloth" if (f + int(ph * 9)) % 2 else "IS_Dark", .5)
        pil = lambda u, v, o, z0=z0: Vector((-(W / 2 - .14) + .36 * u, -.30 + .60 * (v + 1) / 2, z0 + .14 + o))  # noqa: E731
        fur.pad(k, pil, 0, 1, -1, 1, "IS_White", .085, 8, 10, .6)
        for i in range(4):                                                              # padded back wall
            nook = lambda u, v, o, z0=z0: Vector((-(W / 2 - .11) + (W - .22) * u, D / 2 - .05 - o, z0 + .52 + .30 * v))  # noqa: E731
            fur.pad(k, nook, i / 4 + .005, (i + 1) / 4 - .005, 1, -1, "IS_LeatherRed" if i == 0 else "IS_Leather", .035, 5, 7)
        k.box((-W / 2 + .30, D / 2 - .11, z0 + .90), (.26, .05, .035), "IS_Lit", .006, .9)
        lamp(k, (-W / 2 + .34, D / 2 - .20, z0 + .86), .2, .1, (.3, -.4, -1), 5)
        with k.at(basis((W / 2 - .42, D / 2 - .07, z0 + .60), (0, -1, 0))):
            fur.display(k, .34, .24)
        k.cyl((-W / 2 + .08, -D / 2 + .05, z0 + .965), (W / 2 - .08, -D / 2 + .05, z0 + .965), .010, "IS_Steel", 8, ch=0)
        n, x0, w = 40, W / 2 - .09, k.rng.uniform(.42, .72)                                # curtain pushed aside, in deep folds
        rr = [[Vector((x0 - w * i / n, -D / 2 + .05 + .034 * math.sin(i * 1.25 + ph) * (1 - .25 * (j == 0)), z0 + .955 - .86 * j / 8)) for i in range(n + 1)] for j in range(9)]
        fur.loft(k, rr, "IS_Cloth", .5)
        for i in range(0, n + 1, 4):
            k.tube([(x0 - w * i / n + .016 * math.cos(a), -D / 2 + .05, z0 + .965 + .016 * math.sin(a)) for a in [math.tau * q / 10 for q in range(11)]], .003, "IS_Bronze", 5)
    for z0 in (.42, 1.46):
        for s in (-1, 1):
            for i in range(2):
                end = lambda u, v, o, s=s, i=i, z0=z0: Vector((s * (W / 2 - .075 - o), -D / 2 + .10 + (D - .2) * (i + u) / 2, z0 + .52 + .30 * v))  # noqa: E731
                fur.pad(k, end, .01, .99, *((1, -1) if s < 0 else (-1, 1)), "IS_Leather", .030, 6, 7)
        k.box((.10, D / 2 - .13, z0 + .30), (.9, .16, .018), "IS_Steel", .004)
        k.box((.10, D / 2 - .212, z0 + .325), (.9, .008, .035), "IS_Bronze", .002)
        x = -.28
        while x < .46:
            w, h = k.rng.uniform(.03, .10), k.rng.uniform(.07, .17)
            k.box((x + w / 2, D / 2 - .13, z0 + .31 + h / 2), (w * .9, .11, h), k.rng.choice(("IS_White", "IS_Cloth", "IS_Dark", "IS_Bronze", "IS_LeatherRed")), .004)
            x += w + k.rng.choice((.004, .004, .06))
    for i in range(3):                                                                  # drawers under the lower berth
        x = (i - 1) * (W - .16) / 3
        k.box((x, -D / 2 + .02, .185), ((W - .16) / 3 - .02, .05, .26), ("IS_Grey", "IS_White", "IS_Grey")[i], .012)
        k.tube([(x - .08, -D / 2 - .005, .22), (x - .08, -D / 2 - .035, .22), (x + .08, -D / 2 - .035, .22), (x + .08, -D / 2 - .005, .22)], .008, "IS_Steel", 7)
        with k.at(basis((x, -D / 2 - .006, .13), (0, -1, 0))):
            fur.label(k, .22, .045)
    for x in (-.17, .17):                                                               # ladder
        k.cyl((W * .20 + x, -D / 2 - .07, .04), (W * .20 + x, -D / 2 - .07, 1.85), .016, "IS_Steel", 9, ch=0)
        k.bar((W * .20 + x, -D / 2 - .07, 1.52), (W * .20 + x, -D / 2 + .02, 1.52), .03, .03, "IS_Steel", .004)
    for i in range(5):
        k.box((W * .20, -D / 2 - .07, .32 + i * .29), (.34, .05, .022), "IS_Steel", .005)


def tall_locker(k, lit=True):
    """A crew locker 0.56 wide, front towards -y; some stand open a little."""
    k.box((0, .02, 1.05), (.56, .54, 2.1), "IS_Dark", .012)
    k.box((0, -.262, 1.05), (.52, .03, 2.02), k.rng.choice(("IS_White", "IS_White", "IS_Grey")), .010, .5 + k.rng.uniform(-.06, .06))
    for i in range(6):
        k.box((0, -.279, 1.72 + i * .035), (.30, .010, .016), "IS_Dark", .002)
    k.box((.20, -.283, 1.02), (.035, .02, .20), "IS_Bronze", .005)
    k.box((.20, -.283, 1.20), (.03, .012, .03), "IS_Cyan" if k.rng.random() < .7 else "IS_Red", 0)
    with k.at(basis((0, -.279, 1.56), (0, -1, 0))):
        fur.label(k, .26, .07)
    for x in (-.225, .225):
        for z in (.09, 2.0):
            with k.at(basis((x, -.277, z), (0, -1, 0))):
                k.bolt(.008)
    k.box((0, -.02, .03), (.56, .54, .06), "IS_Steel", .008)


def quarters():
    """Crew quarters for sixteen: four pairs of double berths, lockers, a table bolted to the deck, wash place at the end."""
    W, D, H = 7.0, 11.0, 3.1
    k = Kit("IS_Quarters")
    k.fine = 2.6
    shellroom(k, W, D, H, "IS_Grey", "IS_Floor", 0, ("near", ))
    beams(k, W, D, H, 2.6, 4)
    for i in range(4):
        y = 2.05 + i * 2.32
        for s in (-1, 1):
            with k.at(T(s * (W / 2 - .60), y, 0) @ R(0, 0, -90 * s)):
                bunk(k)
        strip(k, (0, y + .1, H - .36), 1.3, 125)
    for s in (-1, 1):
        for i in range(2):
            with k.at(T(s * (1.75 + i * .60), .52, 0) @ R(0, 0, 180)):
                tall_locker(k)
    # table with stools, the way people leave it
    with k.at(T(0, 5.4, 0)):
        k.box((0, 0, .74), (.82, 2.3, .045), "IS_Steel", .012)
        k.box((0, 0, .765), (.74, 2.22, .012), "IS_Dark", .004)
        k.ring([(-.41, -1.15, .762), (.41, -1.15, .762), (.41, 1.15, .762), (-.41, 1.15, .762)], .022, .022, "IS_Bronze", .005)
        for y in (-.75, .75):
            k.solid([(x * a, y + b * q, z) for x in (-1, 1) for q in (-1, 1) for a, b, z in ((.26, .10, 0), (.26, .10, .05), (.08, .06, .12), (.08, .06, .60), (.30, .06, .71))], "IS_Dark", .012)
        for x, y in ((-.72, -.7), (-.70, .15), (.74, -.25), (.70, .75)):
            with k.at(T(x + k.rng.uniform(-.06, .06), y, 0)):
                stool(k)
        for x, y in ((-.2, -.6), (.22, .1), (-.15, .85)):
            with k.at(T(x, y, .772)):
                fur.cup(k)
        with k.at(T(.12, -.35, .772) @ R(0, 0, 24)):
            fur.slate(k)
        with k.at(T(-.2, .3, .772) @ R(0, 0, -70)):
            fur.slate(k)
        for i in range(9):                                                              # a game of tiles somebody left
            with k.at(T(.05 + (i % 3) * .05 + k.rng.uniform(-.01, .01), .52 + i // 3 * .06, .772) @ R(0, 0, k.rng.uniform(-14, 14))):
                k.box((0, 0, .006), (.032, .045, .012), "IS_White" if i % 2 else "IS_Bronze", .003)
    # wash place across the far end
    with k.at(T(0, D - .42, 0)):
        k.box((0, .05, .44), (3.1, .55, .88), "IS_White", .02)
        k.box((0, .0, .90), (3.2, .66, .05), "IS_Steel", .012)
        for x in (-1.0, 0, 1.0):
            with k.at(T(x, -.03, .925)):
                k.lathe([(.23, 0), (.235, .012), (.21, .014), (.18, -.004), (.10, -.03), (.001, -.034)], "IS_Steel", 28, None, .6, False)
                k.tube([(0, .24, 0), (0, .24, .17), (0, .20, .22), (0, .10, .21), (0, .08, .16)], .014, "IS_Bronze", 9)
                for q in (-.09, .09):
                    k.cyl((q, .24, 0), (q, .24, .05), .018, "IS_Bronze", 10, ch=.004)
            with k.at(basis((x, .30, 1.62), (0, -1, 0))):                                  # mirrors of polished steel with a lamp
                k.box((0, 0, .02), (.62, .86, .05), "IS_Dark", .012)
                k.box((0, 0, .05), (.54, .78, .008), "IS_Glass", 0)
                k.box((0, .47, .06), (.5, .05, .05), "IS_LitBig", .008, .95)
            lamp(k, (x, .12, 2.02), .5, .08, (0, -.8, -.7), 13)
            k.box((x, -.24, .50), (.86, .03, .62), "IS_Grey", .010)
            k.box((x + .32, -.262, .72), (.05, .02, .12), "IS_Bronze", .004)
        for i, m in enumerate(("IS_Cloth", "IS_White", "IS_Dark")):                       # towels
            x = 1.75 + i * .28
            k.cyl((x - .10, .22, 1.5), (x + .10, .22, 1.5), .010, "IS_Steel", 8, ch=0) if x < 2.9 else None
            fur.loft(k, [[Vector((x - .10 + .2 * a / 8, .20 + .012 * math.sin(a * 1.7 + j), 1.505 - .55 * j / 6)) for a in range(9)] for j in range(7)], m, .5)
    with k.at(basis((-1.95, D - .12, 1.5), (0, -1, 0))):
        fur.locker(k)
    return k


# ---------------------------------------------------------------- mess

def paste_machine(k, w=1.7, screen="faces", gauge=None):
    """Nutrient paste dispenser, front towards -y: hoppers on top, a lit bay with the nozzle, tray slide, chooser. `gauge(k)` draws a
    level glass on each hopper instead of the lit window, in the frame of its middle, z outward."""
    k.box((0, .05, 1.1), (w, .85, 2.2), "IS_Dark", .02)
    k.box((-w * .16, -.385, 1.20), (w * .58, .03, .78), "IS_Grey", .010)
    k.box((-w * .16, -.375, 1.24), (w * .50, .10, .56), "IS_Dark", .01, .2)
    k.box((-w * .16, -.405, 1.50), (w * .46, .03, .03), "IS_LitBig", .004, .95)
    lamp(k, (-w * .16, -.55, 1.46), .5, .06, (0, -.2, -1), 7)
    for i in (-1, 0, 1):
        x = -w * .16 + i * w * .15
        k.lathe([(.055, .18), (.055, .06), (.028, .02), (.022, -.03), (.016, -.03)], "IS_Steel", 16, T(x, -.47, 1.30), .5, False)
        k.cyl((x, -.47, 1.48), (x, -.47, 1.52), .062, "IS_Bronze", 16, ch=.005)
    for i in range(16):
        k.box((-w * .16, -.42 - i * .018, .905), (w * .5, .008, .012), "IS_Steel", 0)
    with k.at(T(-w * .16, -.55, .915)):
        tray(k)
    with k.at(basis((w * .34, -.38, 1.42), (0, -1, 0))):
        fur.display(k, w * .26, .36, screen)
    with k.at(basis((w * .34, -.375, 1.08), (0, -1, 0))):
        k.box((0, 0, .004), (w * .26, .22, .02), "IS_Steel", .004)
        with k.at(T(0, 0, .015)):
            fur.keys(k, w * .2, .16, 5, 4, .3)
    for x, m in ((-w * .28, "IS_White"), (0, "IS_White"), (w * .28, "IS_White")):          # hoppers
        k.cyl((x, .05, 2.2), (x, .05, 2.78), .22, m, 24, ch=.03)
        k.cyl((x, .05, 2.40), (x, .05, 2.44), .235, "IS_Bronze", 24, ch=.006)
        if gauge:
            with k.at(basis((x, -.170, 2.60), (0, -1, 0))):
                gauge(k)
        else:
            k.box((x, -.175, 2.58), (.09, .02, .26), "IS_Cyan", .004)
        fur.hose(k, [(x, -.12, 2.24), (x, -.30, 2.18), (x * .6 - w * .06, -.40, 2.0), (x * .6 - w * .10, -.42, 1.72)], .028, "IS_Dark", 8, 10, 5)
    for i in range(3):
        fur_x = -w * .30 + i * w * .30
        k.box((fur_x, -.385, .45), (w * .28, .03, .72), ("IS_White", "IS_Grey", "IS_White")[i], .012)
        for j in range(5):
            k.box((fur_x, -.402, .22 + j * .04), (w * .18, .012, .018), "IS_Dark", .002)


def tray(k):
    """Meal tray: paste, bread, a cup and a spoon."""
    k.box((0, 0, .008), (.40, .28, .014), "IS_Steel", .005)
    k.ring([(-.20, -.14, .014), (.20, -.14, .014), (.20, .14, .014), (-.20, .14, .014)], .012, .014, "IS_Steel", .004)
    k.lathe([(.05, .002), (.078, .03), (.082, .032), (.076, .034), (.05, .010), (.001, .008)], "IS_White", 20, T(-.09, .02, .014), .55, False)
    k.lathe([(.070, .030), (.04, .044), (.001, .050)], "IS_Bronze", 14, T(-.09, .02, .014), .42, False)
    k.ball((.06, -.06, .034), .034, "IS_Bronze", 12, (1.5, .9, .7), .62)
    with k.at(T(.12, .06, .014)):
        fur.cup(k)
    k.bar((.02, .08, .02), (-.02, -.05, .02), .012, .004, "IS_Steel", .001)


def mess():
    """Mess: three long tables with benches, the paste machines along one side, wide panes on the other, the star at the end."""
    W, D, H = 9.6, 11.0, 3.3
    k = Kit("IS_Mess")
    k.fine = 2.6
    P = [(-W / 2, 0), (W / 2, 0), (W / 2, D), (-W / 2, D)]
    floor(k, P, "IS_Floor", (1.2, 2.2), [("IS_Dark", .2)])
    ceiling(k, P, H)
    for a, b in ((P[3], P[2]), (P[2], P[1]), (P[1], P[0])):
        wall(k, a, b, H, ribs=3.2 if a[1] == b[1] == 0 else 0, doors=(W / 2,) if a[1] == b[1] == 0 else ())
    beams(k, W, D, H, 2.2, 4)
    # outer side: sill, posts, open panes to the sky, bench along it
    f = basis((-W / 2, 0, 0), (1, 0, 0))
    f = f if f.col[0].to_3d().y > 0 else f @ R(0, 0, 180)
    x = -W / 2
    k.box((x, D / 2, .50), (.30, D, 1.0), "IS_Dark", .02)
    k.box((x + .04, D / 2, 1.0), (.46, D, .07), "IS_Bronze", .02)
    k.box((x, D / 2, H - .35), (.30, D, .70), "IS_Grey", .02)
    k.box((x + .10, D / 2, H - .74), (.20, D, .09), "IS_Gold", .02)
    n = 5
    for i in range(n + 1):
        y = min(D - .15, max(.15, D * i / n))
        k.box((x + .02, y, 1.75), (.36, .26, 1.7), "IS_Bronze", .03)
        k.box((x + .205, y, 1.75), (.02, .08, 1.5), "IS_Gold", .006)
        if i < n:
            m = D * (i + .5) / n
            k.box((x + .22, m, H - .78), (.08, 1.6, .04), "IS_Lit", 0, .85)
            lamp(k, (x + .35, m, H - .84), .1, 1.5, (.6, 0, -1), 16)
            with k.at(basis((x + .15, m, .50), (1, 0, 0))):
                for q in (-.52, .52):
                    fur.panel(k, q, 0, .98, .78, 0, k.rng.choice(("IS_White", "IS_Grey")))
    for y in (1.7, 4.2, 6.8, 9.3):                                                       # over the serving side
        strip(k, (2.6, y, H - .36), 1.4, 110)
    # tables
    for i, y in enumerate((2.9, 5.5, 8.1)):
        with k.at(T(-1.35, y, 0)):
            L = 4.6
            k.box((0, 0, .745), (L, .84, .05), "IS_Steel", .014)
            for j in range(5):
                k.box((-L / 2 + L * (j + .5) / 5, 0, .772), (L / 5 - .02, .76, .012), "IS_White" if j % 2 else "IS_Grey", .004, .5 + k.rng.uniform(-.05, .05))
            k.ring([(-L / 2, -.42, .768), (L / 2, -.42, .768), (L / 2, .42, .768), (-L / 2, .42, .768)], .024, .022, "IS_Bronze", .006)
            for q in (-1.6, 0, 1.6):
                k.solid([(q + a * e, c * d, z) for e in (-1, 1) for d in (-1, 1) for a, c, z in ((.07, .32, 0), (.07, .32, .06), (.05, .10, .16), (.05, .10, .62), (.05, .32, .72))], "IS_Dark", .012)
                k.box((q, 0, .04), (.05, 1.75, .05), "IS_Steel", .008)
            for s in (-1, 1):
                k.box((0, s * .80, .40), (L, .32, .04), "IS_Dark", .012)
                for j in range(6):
                    seatpad = lambda u, v, o, s=s, j=j: Vector((-L / 2 + L * (j + u) / 6, s * .80 + .15 * v, .42 + o))  # noqa: E731
                    fur.pad(k, seatpad, .02, .98, -1, 1, "IS_LeatherRed" if j in (0, 5) else "IS_Leather", .04, 6, 6)
                for q in (-1.6, 0, 1.6):
                    k.box((q, s * .80, .20), (.06, .10, .38), "IS_Steel", .008)
            for j in range(5):
                if k.rng.random() < .62:
                    with k.at(T(-L / 2 + .45 + j * .9 + k.rng.uniform(-.1, .1), k.rng.choice((-.20, .20)), .782) @ R(0, 0, k.rng.uniform(-14, 14) + (180 if k.rng.random() < .5 else 0))):
                        tray(k)
                elif k.rng.random() < .7:
                    with k.at(T(-L / 2 + .45 + j * .9, k.rng.uniform(-.2, .2), .782)):
                        fur.cup(k)
            for q in (-.8, .8):                                                         # salt, sauce, a rack of spoons
                k.box((q, 0, .80), (.16, .10, .03), "IS_Dark", .006)
                for e in (-.045, 0, .045):
                    k.cyl((q + e, 0, .81), (q + e, 0, .81 + (.12, .09, .14)[round(e / .045) + 1]), .017, ("IS_White", "IS_Cloth", "IS_Steel")[round(e / .045) + 1], 12, ch=.004)
            for q in (-1.15, 1.15):                                                     # hanging lamps over it
                k.cyl((q, 0, H), (q, 0, 2.28), .012, "IS_Dark", 8, ch=0)
                k.lathe([(.05, 2.30), (.07, 2.26), (.30, 2.08), (.31, 2.05), (.29, 2.05), (.06, 2.22)], "IS_Bronze", 28, T(q, 0, 0), .5, False)
                k.ball((q, 0, 2.12), .075, "IS_LitBig", 12, (1, 1, 1), .95)
                lamp(k, (q, 0, 2.03), .4, .4, (0, 0, -1), 78)
    # serving side
    for y in (2.5, 4.5):
        with k.at(T(W / 2 - .58, y, 0) @ R(0, 0, -90)):
            paste_machine(k)
    with k.at(T(W / 2 - .50, 7.6, 0) @ R(0, 0, -90)):                                    # counter with an urn, trays, cups
        k.box((0, .05, .44), (3.4, .70, .88), "IS_White", .02)
        k.box((0, 0, .90), (3.5, .84, .05), "IS_Steel", .014)
        k.box((0, -.40, .84), (3.44, .03, .06), "IS_Bronze", .006)
        for i in range(4):
            with k.at(basis((-1.26 + i * .84, -.30, .46), (0, -1, 0))):
                fur.panel(k, 0, 0, .80, .66, 0, "IS_Grey" if i % 2 else "IS_White")
        for i in range(9):
            k.box((-1.35, -.05, .935 + i * .016), (.42, .30, .011), "IS_Steel", .003, rot=(0, 0, k.rng.uniform(-3, 3)))
        for i in range(12):
            with k.at(T(-.80 + i % 4 * .105, -.18 + i // 4 * .11, .925)):
                fur.cup(k)
        for x in (.45, .95):
            k.lathe([(.17, 0), (.18, .03), (.18, .46), (.15, .54), (.05, .58), (.03, .64), (.001, .65)], "IS_Steel" if x < .6 else "IS_Bronze", 28, T(x, .08, .93), .55, False)
            k.lathe([(.184, .10), (.19, .115), (.184, .13)], "IS_Bronze", 28, T(x, .08, .93), .5, False)
            k.tube([(x, -.10, 1.02), (x, -.17, 1.02), (x, -.19, .99)], .012, "IS_Bronze", 8)
            k.box((x, -.105, 1.24), (.06, .012, .05), "IS_Cyan", .003)
        with k.at(basis((0, .37, 1.95), (0, -1, 0))):                                   # shelves over it
            for z in (-.35, .10):
                k.box((0, z, .16), (3.2, .03, .32), "IS_Steel", .006)
                k.box((0, z + .02, .33), (3.2, .05, .012), "IS_Bronze", .003)
                for i in range(15):
                    x = -1.48 + i * .21 + k.rng.uniform(-.02, .02)
                    h = k.rng.uniform(.14, .28)
                    m = k.rng.choice(("IS_White", "IS_Grey", "IS_Steel", "IS_Bronze", "IS_Cloth"))
                    if k.rng.random() < .55:
                        k.cyl((x, z + .016, .16), (x, z + .016 + h, .16), k.rng.uniform(.05, .08), m, 16, ch=.012)
                    else:
                        k.box((x, z + .016 + h / 2, .16), (.16, h, .2), m, .010)
        lamp(k, (0, -.2, 2.5), 2.6, .1, (0, .3, -1), 34)
    with k.at(basis((0, D - .13, 0), (0, -1, 0))):
        with k.at(T(0, 1.95, .02)):
            k.cyl((0, 0, 0), (0, 0, .05), .98, "IS_Dark", 48, ch=.02)
            with k.at(T(0, .07, .05)):
                orn.orbit_star(k, .66, .14)
        lamp(k, (0, 2.95, .7), 1.2, .1, (0, -.8, -1), 26)
        for s in (-1, 1):
            with k.at(T(s * 2.0, 2.75, .02)):
                fur.cloth_panel(k, .9, 1.75)
            with k.at(T(s * 3.6, 1.55, .02)):
                fur.locker(k) if s < 0 else fur.display(k, 1.3, .95, "orbit")
    return k


# ---------------------------------------------------------------- armoury

def carbine(k, L=.86):
    """A guard's gun lying along x, muzzle to +x, on its side in the plane y up, z out."""
    k.solid([(x, y, z) for z in (-.020, .020) for x, y in ((-.16, .055), (.24, .055), (.26, .035), (.26, -.02), (-.10, -.045), (-.17, -.02))], "IS_White", .006)
    k.solid([(x, y, z) for z in (-.016, .016) for x, y in ((-.17, .045), (-.17, -.015), (-.40, .035), (-.42, -.10), (-.36, -.10))], "IS_Dark", .006)
    k.box((.36, .018, 0), (.24, .050, .036), "IS_Dark", .008)
    for i in range(5):
        k.box((.28 + i * .038, .018, 0), (.014, .058, .042), "IS_Steel", .003)
    k.cyl((.24, .020, 0), (L - .40, .020, 0), .011, "IS_Steel", 12, ch=.002)
    k.cyl((L - .47, .020, 0), (L - .39, .020, 0), .018, "IS_Bronze", 12, ch=.003)
    k.solid([(x, y, z) for z in (-.014, .014) for x, y in ((-.08, -.04), (-.03, -.04), (-.10, -.16), (-.06, -.165))], "IS_Leather", .005)
    k.solid([(x, y, z) for z in (-.013, .013) for x, y in ((.08, -.03), (.15, -.03), (.10, -.19), (.17, -.175))], "IS_Bronze", .005)
    k.box((.04, .075, 0), (.18, .018, .020), "IS_Steel", .004)
    k.cyl((-.03, .102, 0), (.11, .102, 0), .018, "IS_Dark", 12, ch=.003)
    k.cyl((.108, .102, 0), (.112, .102, 0), .014, "IS_Cyan", 10, ch=0)
    k.box((-.02, .02, .021), (.06, .008, .004), "IS_Cyan", 0)
    k.tube([(-.38, -.02, .02), (-.25, -.10, .035), (0, -.13, .04), (.25, -.07, .035), (.38, -.005, .02)], .007, "IS_Leather", 6)


def gunrack(k, w=2.2, n=6):
    """Upright rack on a wall, front towards -y: guns muzzle up behind a locked bar, magazines and a register below."""
    k.box((0, .05, 1.15), (w, .10, 2.3), "IS_Dark", .015)
    for s in (-1, 1):
        k.box((s * (w / 2 - .03), -.10, 1.15), (.07, .34, 2.3), "IS_White", .012)
    k.box((0, -.10, 2.32), (w + .06, .40, .07), "IS_Bronze", .012)
    k.box((0, -.18, 2.27), (w * .9, .03, .02), "IS_Lit", 0, .9)
    lamp(k, (0, -.42, 2.22), w * .85, .06, (0, .55, -1), 15)
    for i in range(n):
        x = -w / 2 + w * (i + .5) / n
        gone = k.rng.random() < .12
        fur.loft(k, [[Vector((x - .13 + .26 * a / 4, -.005, z)) for a in range(5)] for z in (2.1, .82)], "IS_LeatherRed", .45)
        if not gone:
            with k.at(basis((x, -.10, 1.42), (1 if i % 2 else 1, 0, 0), (0, 0, 1)) @ R(0, 0, 90)):
                carbine(k)
        k.box((x, -.09, .90), (.12, .16, .07), "IS_Steel", .010)
        k.box((x, -.06, 1.72), (.10, .11, .035), "IS_Leather", .008)
        with k.at(basis((x, -.19, .82), (0, -1, 0))):
            fur.label(k, .16, .04)
        k.box((x + .07, -.185, .90), (.02, .012, .02), "IS_Red" if gone else "IS_Cyan", 0)
    k.cyl((-w / 2, -.235, 1.60), (w / 2, -.235, 1.60), .016, "IS_Steel", 10, ch=0)
    k.box((0, -.235, 1.60), (.13, .06, .10), "IS_Bronze", .012)
    k.box((0, -.27, 1.61), (.03, .01, .03), "IS_Red", 0)
    for r_ in range(2):                                                                 # magazine shelves
        z = .14 + r_ * .32
        k.box((0, -.12, z), (w - .1, .30, .025), "IS_Steel", .005)
        k.box((0, -.265, z + .03), (w - .1, .012, .05), "IS_Bronze", .003)
        for i in range(int(w / .075) - 1):
            if k.rng.random() < .86:
                k.solid([(-w / 2 + .09 + i * .075 + e * .017, y, zz) for e in (-1, 1) for y, zz in ((-.22, z + .015), (-.06, z + .015), (-.20, z + .21), (-.05, z + .20))], "IS_Bronze" if r_ else "IS_Dark", .005)


def armour_stand(k, full=True):
    """Stand for a suit, front towards -y; the suits themselves are the janissaries' own models, the game hangs them here."""
    k.lathe([(.42, 0), (.42, .05), (.36, .08), (.10, .10)], "IS_Dark", 28, None, .4, False)
    k.lathe([(.365, .082), (.35, .086), (.335, .082)], "IS_Cyan", 28, None, .5, False)
    k.cyl((0, .05, .08), (0, .05, 1.62), .032, "IS_Steel", 12, ch=0)
    k.solid([(x * a, .05 + y, z) for x in (-1, 1) for y in (-.05, .05) for a, z in ((.24, 1.40), (.25, 1.46), (.05, 1.56), (.10, 1.30))], "IS_Leather", .012)
    k.ball((0, .05, 1.74), .095, "IS_Leather", 14, (1, 1.1, 1.2))
    k.solid([(x * a, .05 + y, z) for x in (-1, 1) for y in (-.05, .05) for a, z in ((.15, .98), (.18, 1.04), (.04, 1.10), (.10, .92))], "IS_Leather", .012)
    for s in (-1, 1):
        k.tube([(s * .24, .05, 1.42), (s * .33, .03, 1.25), (s * .34, -.02, 1.02)], .018, "IS_Steel", 8)
        k.box((s * .15, -.02, .12), (.11, .28, .05), "IS_Steel", .012)
        fur.hose(k, [(s * .06, .10, 1.2), (s * .16, .24, .9), (s * .14, .26, .3), (s * .2, .34, .06)], .012, "IS_Dark", 6, 10, 4)


def armoury():
    """Armoury: racks down both sides, a mending bench in the middle, stands for suits at the far end behind a cage."""
    W, D, H = 7.4, 10.0, 3.3
    k = Kit("IS_Armoury")
    k.fine = 2.6
    shellroom(k, W, D, H, "IS_Grey", "IS_Deck", 0, ("near",), [("IS_Dark", .35), ("IS_Floor", .15)])
    beams(k, W, D, H, 2.5, 3)
    for i, y in enumerate((1.55, 3.95, 6.35)):
        for s in (-1, 1):
            with k.at(T(s * (W / 2 - .20), y, 0) @ R(0, 0, -90 * s)):
                gunrack(k)
            k.box((s * (W / 2 - .18), y + 1.2, 1.3), (.24, .12, 2.6), "IS_Bronze", .02)
        strip(k, (0, y + .4, H - .40), 1.5, 170)
    # bench: vice, a gun in pieces, tools, magnifying lamp
    with k.at(T(0, 3.9, 0)):
        L, B = 1.05, 3.3
        k.box((0, 0, .93), (L, B, .07), "IS_Steel", .014)
        k.box((0, 0, .97), (L - .1, B - .1, .014), "IS_Leather", .005)
        for x in (-1, 1):
            for y in (-1, 1):
                k.box((x * (L / 2 - .08), y * (B / 2 - .10), .45), (.09, .09, .90), "IS_Dark", .012)
        for i in range(3):
            y = -1.0 + i
            k.box((0, y, .56), (L - .14, .94, .62), ("IS_White", "IS_Grey", "IS_White")[i], .014)
            for s in (-1, 1):
                for j in range(3):
                    k.box((s * (L / 2 - .062), y, .36 + j * .20), (.025, .86, .18), "IS_Grey" if (i + j) % 2 else "IS_Dark", .008)
                    k.tube([(s * (L / 2 - .05), y - .12, .38 + j * .20), (s * (L / 2 - .015), y - .12, .38 + j * .20), (s * (L / 2 - .015), y + .12, .38 + j * .20), (s * (L / 2 - .05), y + .12, .38 + j * .20)], .008, "IS_Bronze", 7)
        with k.at(T(-.12, -.75, 1.0) @ R(0, 0, 78)):
            carbine(k)
        with k.at(T(.22, .65, 1.0) @ R(0, 0, 100)):
            carbine(k)
        for i in range(16):                                                             # parts laid out in rows
            with k.at(T(-.32 + (i % 4) * .075, .15 + i // 4 * .10, .985) @ R(0, 0, k.rng.uniform(-12, 12))):
                q = k.rng.randrange(3)
                if q == 0:
                    k.cyl((0, -.03, .008), (0, .03, .008), .008, "IS_Steel", 9, ch=.002)
                elif q == 1:
                    k.box((0, 0, .008), (.045, .03, .016), k.rng.choice(("IS_Steel", "IS_Bronze", "IS_Dark")), .003)
                else:
                    k.lathe([(.018, 0), (.018, .008), (.010, .008), (.010, 0)], "IS_Bronze", 12, None, .5, False)
        k.solid([(x, y, z) for x in (-.07, .07) for y in (1.18, 1.42) for z in (.97, 1.05)], "IS_Dark", .012)
        for y in (1.22, 1.36):
            k.box((0, y, 1.10), (.16, .05, .14), "IS_Steel", .010)
        k.cyl((0, 1.38, 1.08), (0, 1.62, 1.08), .014, "IS_Steel", 10, ch=0)
        k.cyl((-.10, 1.58, 1.08), (.10, 1.58, 1.08), .009, "IS_Bronze", 8, ch=0)
        a, b, c = Vector((.40, -.15, .97)), Vector((.42, -.35, 1.42)), Vector((.05, -.62, 1.62))
        for p, q in ((a, b), (b, c)):
            k.bar(p, q, .022, .022, "IS_Dark", .004)
        for p in (a, b, c):
            k.ball(p, .026, "IS_Bronze", 10)
        k.lathe([(.10, .02), (.12, 0), (.12, -.03), (.10, -.03)], "IS_White", 24, T(*(c - Vector((0, 0, .04)))), .5, False)
        k.lathe([(.10, -.028), (.075, -.028)], "IS_LitBig", 24, T(*(c - Vector((0, 0, .04)))), .95, False)
        lamp(k, c - Vector((0, 0, .1)), .2, .2, (0, 0, -1), 9)
        with k.at(T(.25, -1.35, .978) @ R(0, 0, 60)):
            fur.slate(k)
        with k.at(T(-.38, 1.35, .978)):
            fur.cup(k)
    for x, y in ((-1.1, 3.3), (1.1, 4.6)):
        with k.at(T(x, y, 0)):
            stool(k, .62)
    # far end: cage and suits
    yc = 7.75
    for s in (-1, 1):
        for i in range(17):
            x = s * (.75 + i * (W / 2 - .85) / 16)
            k.cyl((x, yc, .10), (x, yc, H - .35), .011, "IS_Steel", 7, ch=0)
        for z in (.10, 1.10, 2.15, H - .38):
            k.box((s * (.75 + (W / 2 - .85) / 2), yc, z), (W / 2 - .80, .05, .05), "IS_Dark", .008)
        k.box((s * .70, yc, (H - .3) / 2), (.12, .14, H - .3), "IS_Bronze", .02)
        k.box((s * .70, yc - .08, 1.30), (.09, .03, .20), "IS_Dark", .008)
        k.box((s * .70, yc - .10, 1.33), (.05, .01, .05), "IS_Cyan", 0)
    with k.at(T(.75, yc, 0) @ R(0, 0, -68)):                                             # its gate stands open
        for i in range(9):
            k.cyl((-.04 - i * .155, 0, .10), (-.04 - i * .155, 0, 2.25), .011, "IS_Steel", 7, ch=0)
        for z in (.10, 1.10, 2.25):
            k.box((-.67, 0, z), (1.36, .05, .05), "IS_Dark", .008)
        k.box((-1.30, 0, 1.12), (.10, .09, .22), "IS_Bronze", .012)
    SUITS.clear()
    for i in range(5):
        x = -2.7 + i * 1.35
        SUITS.append((round(x, 2), D - .75, .09))
        with k.at(T(x, D - .75, 0)):
            armour_stand(k)
        lamp(k, (x, D - 1.35, 2.85), .3, .2, (0, .5, -1), 24)
        k.box((x + .675, D - .20, 1.4), (.08, .22, 2.4), "IS_White", .015) if i < 4 else None
    with k.at(basis((0, D - .13, 2.62), (0, -1, 0))):
        with k.at(S(1, 1, .5)):
            orn.nameplate(k, 2.6, .34, 1)
    for x, y, a, z, m in ((2.95, 7.25, 0, 0, "IS_Dark"), (-2.9, 7.25, 4, 0, "IS_Grey"), (-2.95, 7.25, -5, .7, "IS_Dark")):
        crate(k, x, y, 1.0, .6, .7 if z == 0 else .42, z, a, m)
    return k


SUITS = []                                                                               # where the game stands the janissaries' own suits (x, y, z)
ROOMS = {"engine": engine, "quarters": quarters, "mess": mess, "armoury": armoury}
VIEWS = {"engine": [((-5.6, 1.35, 5.1), (.9, 8.6, 2.7), 78), ((-5.7, 3.4, 1.7), (1.2, 8.6, 2.9), 78)],
         "quarters": [((.55, 1.25, 1.68), (-.35, 8.0, 1.15), 74), ((-.9, 8.9, 1.68), (.7, 2, 1.2), 74)],
         "mess": [((3.0, .9, 1.68), (-1.6, 7.6, 1.2), 74), ((-3.4, 9.9, 1.68), (2.6, 3.4, 1.2), 74)],
         "armoury": [((1.0, .75, 1.68), (-.6, 7.2, 1.25), 74), ((-1.5, 7.2, 1.68), (2.4, 2.4, 1.2), 74)]}
