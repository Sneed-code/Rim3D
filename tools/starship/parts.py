"""Small working parts for the starship's skin, and the marks they leave on it.

Every part takes a kit whose frame lies on the skin: x along, y up, z out, real metres. A part that leaks, breathes, burns or
gets touched lays its own mark (hull.Kit.mark), so dirt always has a cause. `scatter` puts a few on one plate.
"""
import math

from mathutils import Vector

import islib
from islib import R, T

DARK, STEEL, RAW, CU, PRIMER, PALE, RUBBER, SCORCH = "SS_Dark", "SS_Steel", "SS_Raw", "SS_Bronze", "SS_Primer", "SS_Pale", "SS_Rubber", "SS_Scorch"


def screws(k, pts, r=.012, z=0.0):
    for x, y in pts:
        with k.at(T(x, y, z)):
            k.bolt(r)


def round_box(w, h, r, n=3):
    """Outline with round corners, anticlockwise."""
    out = []
    for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            out.append((cx + r * math.cos(a), cy + r * math.sin(a), 0))
    return out


def around(w, h, step):
    """Points along the border of a rectangle, even steps."""
    nx, ny = max(1, round(w / step)), max(1, round(h / step))
    return [(-w / 2 + w * i / nx, s * h / 2) for i in range(nx + 1) for s in (-1, 1)] + [(s * w / 2, -h / 2 + h * i / ny) for i in range(1, ny) for s in (-1, 1)]


def panel(k, mat, tone):
    """Access cover: a doubler frame, the cover a finger lower, quarter-turn screws all round, a latch or two."""
    g = k.rng
    w, h = g.uniform(.35, .85), g.uniform(.28, .6)
    k.plate(round_box(w + .09, h + .09, .06), .022, mat, .006, tone + g.uniform(-.05, .05), -.03)
    k.plate(round_box(w, h, .04), .030, g.choice((mat, mat, mat, RAW, PRIMER)), .005, tone + g.uniform(-.12, .08), -.03)
    screws(k, around(w - .05, h - .05, .14), .010, .029)
    for s in ((-1, 1) if w > .55 else (0,)):
        k.box((s * w * .25, -h / 2 + .055, .034), (.09, .032, .014), STEEL, .004)
        k.box((s * w * .25, -h / 2 + .055, .044), (.05, .012, .010), DARK, .002)
    if g.random() < .45:
        k.mark("scuffs", (0, -h * .35), (w * .9, w * .7), .55)


def hatch(k, mat, tone):
    """Oval service hatch: rim, dished lid on two hinges, hand wheel."""
    r = k.rng.uniform(.24, .34)
    k.lathe([(r * 1.32, -.03), (r * 1.32, .03), (r * 1.26, .045), (r * 1.10, .045), (r * 1.08, .02)], RAW, 28, None, .5, False)
    k.lathe([(r * 1.06, .02), (r * 1.03, .05), (r * .7, .075), (.01, .082)], mat, 28, None, tone, False)
    for i in range(12):
        a = math.tau * (i + .5) / 12
        screws(k, [(r * 1.19 * math.cos(a), r * 1.19 * math.sin(a))], .013, .045)
    for y in (-.45, .45):
        k.box((r * 1.12, y * r, .065), (r * .5, .05, .04), STEEL, .008)
        k.cyl((r * 1.34, y * r - .05, .06), (r * 1.34, y * r + .05, .06), .022, STEEL, 8, ch=0)
    k.cyl((0, 0, .07), (0, 0, .15), .022, STEEL, 8, ch=0)
    q = r * .5
    k.tube([(q * math.cos(math.tau * i / 14), q * math.sin(math.tau * i / 14), .145) for i in range(15)], .013, STEEL, 6)
    for i in range(3):
        a = math.tau * i / 3 + .4
        k.bar((0, 0, .145), (q * math.cos(a), q * math.sin(a), .145), .014, .014, STEEL, 0)
    k.mark("grease", (r * 1.3, 0), (r * 1.5, r * 1.8), .6)
    k.mark("scuffs", (0, -r * .9), (r * 3, r * 2.4), .8)
    if k.wall:
        k.mark("water", (0, -r * 1.15), (r * 2.2, r * k.rng.uniform(2.5, 4.5)), .8, top=True)


def louvre(k, mat, tone):
    """Air grille: frame, slanted slats with dark behind; soot or dust where it blows out."""
    g = k.rng
    w, h = g.uniform(.45, .95), g.uniform(.28, .5)
    k.plate([(-w / 2, -h / 2, 0), (w / 2, -h / 2, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)], .012, DARK, .003, .25)
    k.ring([(-w / 2 - .05, -h / 2 - .05, 0), (w / 2 + .05, -h / 2 - .05, 0), (w / 2 + .05, h / 2 + .05, 0), (-w / 2 - .05, h / 2 + .05, 0)], .06, .055, mat, .010, -.02, tone)
    n = max(3, int(h / .055))
    for i in range(n):
        k.box((0, -h / 2 + (i + .5) * h / n, .028), (w, .045, .006), STEEL if mat == RAW else mat, 0, tone - .05, rot=(-38, 0, 0))
    k.box((0, 0, .046), (.016, h, .008), STEEL, .002)
    screws(k, around(w + .04, h + .04, .22), .011, .054)
    if k.wall:
        k.mark("soot", (0, h * .35), (w * 1.5, g.uniform(.7, 1.5)), g.uniform(.5, .95), bottom=True)
    else:
        k.mark("grease", (0, 0), (w * 1.8, w * 1.8), .5)


def fan(k, mat, tone):
    """Round blower behind a wire guard."""
    r = k.rng.uniform(.17, .27)
    k.lathe([(r * 1.25, -.02), (r * 1.25, .04), (r * 1.15, .055), (r, .055), (r * .97, -.01)], RAW, 26, None, .5, False)
    k.cyl((0, 0, -.02), (0, 0, .004), r, DARK, 22, ch=0)
    for i in range(7):
        with k.at(R(0, 0, i * 360 / 7)):
            k.box((r * .55, 0, .018), (r * .8, r * .34, .004), STEEL, 0, rot=(24, 0, 0))
    k.cyl((0, 0, 0), (0, 0, .036), r * .24, STEEL, 12)
    for q in (.45, .72):
        k.tube([(r * q * math.cos(math.tau * i / 16), r * q * math.sin(math.tau * i / 16), .06) for i in range(17)], .004, STEEL, 4)
    for i in range(4):
        with k.at(R(0, 0, 45 * i)):
            k.box((0, 0, .058), (r * 2.1, .008, .006), STEEL, 0)
    k.mark("grease", (0, 0), (r * 4, r * 4), .75)
    if k.wall:
        k.mark("oil_thin", (0, -r * 1.1), (r * 1.6, r * 4), .7, top=True)


def handhold(k, mat, tone):
    """Bent tube on two feet, with the paint rubbed off behind it."""
    L = k.rng.uniform(.28, .55)
    up = k.rng.random() < .4
    with k.at(R(0, 0, 90 if up else 0)):
        for s in (-1, 1):
            k.cyl((s * L / 2, 0, -.02), (s * L / 2, 0, .012), .036, STEEL, 10, ch=.003)
        k.tube([(-L / 2, 0, 0), (-L / 2, 0, .06), (-L / 2 + .03, 0, .085), (L / 2 - .03, 0, .085), (L / 2, 0, .06), (L / 2, 0, 0)], .014, STEEL, 8)
    k.mark("scuffs", (0, 0), (L * 1.8, L * 1.5), .9)


def step_in(k, mat, tone):
    """Foot hole with a spring flap and a tread."""
    k.ring([(-.17, -.10, 0), (.17, -.10, 0), (.17, .10, 0), (-.17, .10, 0)], .03, .02, RAW, .005, -.01)
    k.plate([(-.14, -.07, 0), (.14, -.07, 0), (.14, .07, 0), (-.14, .07, 0)], .004, DARK, .001, .16)
    k.box((0, -.055, .02), (.26, .03, .03), STEEL, .004)
    k.mark("scuffs", (0, -.12), (.75, .6), 1.0)


def sockets(k, mat, tone):
    """Service sockets in a row, caps on short chains, a tag plate above."""
    n = k.rng.randint(2, 5)
    k.plate(round_box(n * .13 + .05, .20, .03), .014, RAW, .004, tone, -.01)
    for i in range(n):
        x = (i - (n - 1) / 2) * .13
        k.lathe([(.050, .010), (.050, .035), (.040, .040), (.034, .036)], STEEL, 14, None, None, False) if not x else k.cyl((x, 0, .01), (x, 0, .038), .048, STEEL, 14, ch=.005)
        k.cyl((x, 0, .034), (x, 0, .052), .034, k.rng.choice((CU, PRIMER, DARK, DARK, PALE)), 8, ch=.004)
        k.tube([(x + .04, -.03, .02), (x + .055, -.075, .022), (x + .03, -.085, .016)], .003, STEEL, 4)
    k.box((0, .135, .004), (.16, .045, .008), PALE, .002)
    if k.wall and k.rng.random() < .6:
        k.mark(k.rng.choice(("oil", "oil_thin")), (0, -.03), (n * .13 + .1, k.rng.uniform(.6, 1.6)), .9, top=True)


def filler(k, mat, tone):
    """Fuel or water filler with a hinged cap and spill marks."""
    k.lathe([(.17, -.02), (.17, .012), (.155, .022), (.115, .022)], RAW, 22, None, None, False)
    k.lathe([(.11, .0), (.11, .045), (.095, .055), (.01, .058)], k.rng.choice((STEEL, PRIMER, CU)), 20, None, None, False)
    k.box((0, 0, .066), (.15, .024, .022), STEEL, .005, rot=(0, 0, k.rng.uniform(0, 90)))
    k.box((.13, 0, .03), (.05, .05, .03), STEEL, .005)
    for i in range(8):
        a = math.tau * i / 8
        screws(k, [(.142 * math.cos(a), .142 * math.sin(a))], .009, .022)
    if k.wall:
        k.mark("oil", (0, -.02), (.7, k.rng.uniform(1.1, 2.2)), .95, top=True)
        k.mark("text", (0, .47), (.62, .62), .9)
    else:
        k.mark("grease", (0, 0), (.9, .9), .8)


def drain(k, mat, tone):
    """Two bent drain pipes and what ran out of them."""
    for i in range(k.rng.randint(1, 3)):
        x = i * .09
        k.cyl((x, 0, -.01), (x, 0, .014), .038, STEEL, 10, ch=.003)
        k.tube([(x, 0, 0), (x, 0, .05), (x, -.02, .07), (x, -.09, .072)], .017, k.rng.choice((CU, STEEL, DARK)), 8)
    if k.wall:
        k.mark(k.rng.choice(("rust", "oil_thin", "water", "oil")), (.05, -.05), (.55, k.rng.uniform(1.0, 2.4)), 1.0, top=True)


def conduit(k, mat, tone, w=1.0):
    """Cables from a junction box, in saddles, down through glands into the hull."""
    g = k.rng
    n, L = g.randint(1, 4), min(2.2, max(.7, w * g.uniform(1.0, 1.7)))
    a, b = -L / 2, L / 2
    k.box((a, 0, .055), (.24, .30, .13), g.choice((DARK, RAW, mat)), .012, tone)
    k.box((a, 0, .124), (.19, .25, .012), RAW, .004)
    screws(k, around(.15, .21, .16), .008, .128) if not a else [screws(k, [(a + x * .075, y * .105)], .009, .13) for x in (-1, 1) for y in (-1, 1)]
    for i in range(n):
        y, r = (i - (n - 1) / 2) * .062, g.uniform(.014, .023)
        m = g.choice((RUBBER, RUBBER, DARK, STEEL, CU))
        e = b - i * .07
        k.cyl((a + .11, y, .045), (a + .17, y, .045), r * 1.5, STEEL, 8, ch=0)
        sag = [(a + .12 + (e - a - .12) * t / 6, y + g.uniform(-.007, .007), .045 + (.012 if t % 2 else 0)) for t in range(7)]
        k.tube(sag + [(e + .05, y, .03), (e + .07, y, -.03)], r, m, 7)
        k.cyl((e + .068, y, -.02), (e + .068, y, .016), r * 1.9, STEEL, 8, ch=0)
    for j in range(1, max(2, int(L / .42))):
        x = a + .12 + (L - .2) * j / max(2, int(L / .42))
        k.box((x, 0, .05), (.035, n * .062 + .05, .055), STEEL, .006)
    if k.wall and g.random() < .5:
        k.mark("rust", (a, -.12), (.4, g.uniform(.5, 1.1)), .9, top=True)


def strap(k, mat, tone, x, h):
    """Riveted strip along the joint to the next plate."""
    h = min(h * 1.45, 2.6)
    k.box((x, 0, -.006), (.15, h, .05), k.rng.choice((RAW, STEEL, mat, mat)), .006, tone - .06)
    n = max(2, int(h / .16))
    screws(k, [(x + s * .05, -h / 2 + (i + .5) * h / n) for i in range(n) for s in (-1, 1)], .011, .018)
    if k.wall and k.rng.random() < .4:
        k.mark("rust", (x, -h / 2), (.35, .8), .8, top=True)


def eye(k, mat, tone):
    """Tie-down ring in its cup."""
    k.lathe([(.11, -.02), (.11, .012), (.10, .018), (.085, .014), (.06, -.004)], STEEL, 18, None, None, False)
    k.tube([(.05 * math.cos(math.tau * i / 10), .05 * math.sin(math.tau * i / 10) - .02, .03 + .012 * math.cos(math.tau * i / 10)) for i in range(11)], .010, STEEL, 6)
    if k.wall:
        k.mark("rust", (0, -.05), (.3, .8), .9, top=True)


def camera(k, mat, tone):
    """Small dome camera or proximity feeler."""
    k.cyl((0, 0, -.02), (0, 0, .03), .085, DARK, 16, ch=.008)
    k.ball((0, 0, .03), .06, "IS_Glass", 12)
    k.tube([(.07, 0, .015), (.14, 0, .02), (.2, -.03, .015), (.24, -.03, -.02)], .010, RUBBER, 6)


def exchanger(k, mat, tone):
    """Finned cooler with its two pipes."""
    w, h = k.rng.uniform(.4, .75), k.rng.uniform(.25, .4)
    k.box((0, 0, .02), (w + .06, h + .04, .05), RAW, .008, tone)
    for i in range(int(w / .032)):
        k.box((-w / 2 + .02 + i * .032, 0, .065), (.008, h, .055), STEEL, 0, .45)
    for y in (-h * .32, h * .32):
        k.tube([(-w / 2 - .02, y, .06), (-w / 2 - .11, y, .06), (-w / 2 - .14, y, .03), (-w / 2 - .14, y, -.03)], .018, CU, 8)
    if k.wall:
        k.mark("water", (0, -h / 2), (w * 1.1, k.rng.uniform(.6, 1.4)), .9, top=True)


def mend(k, mat, tone):
    """A plate welded over a hole, the paint round it burnt off by the torch."""
    w, h = k.rng.uniform(.3, .8), k.rng.uniform(.25, .55)
    with k.at(R(0, 0, k.rng.uniform(-7, 7))):
        P = [(-w / 2, -h / 2, 0), (w / 2, -h / 2 + k.rng.uniform(-.05, .05), 0), (w / 2, h / 2, 0), (-w / 2 + k.rng.uniform(0, .1), h / 2, 0)]
        k.plate(P, .018, k.rng.choice((RAW, STEEL, PRIMER)), .004, tone, -.004)
        for i in range(4):
            a, b = Vector(P[i]), Vector(P[(i + 1) % 4])
            n = max(3, int((b - a).length / .035))
            k.tube([a.lerp(b, q / n) + Vector((k.rng.uniform(-.004, .004), k.rng.uniform(-.004, .004), .008 + .005 * (q % 2))) for q in range(n + 1)], .012, SCORCH, 5)
    k.mark("burn", (0, 0), (w * 1.75, h * 2.0), .75)
    if k.wall:
        k.mark("rust", (0, -h / 2), (w, k.rng.uniform(.5, 1.3)), .9, top=True)


def vane(k, mat, tone):
    """Blade aerial on a footplate."""
    k.plate(round_box(.30, .12, .05), .012, RAW, .003, tone, -.006)
    islib_blade = [(-.11, 0, 0), (.10, 0, 0), (.02, 0, .26), (-.05, 0, .26)]
    k.solid([(x, y, z) for x, _, z in islib_blade for y in (-.009, .009)], k.rng.choice((PALE, DARK)), .003, .5)
    screws(k, [(-.12, .035), (-.12, -.035), (.12, .035), (.12, -.035)], .009, .012)


ALL = ((panel, 26), (louvre, 11), (handhold, 9), (conduit, 15), (sockets, 7), (filler, 4), (drain, 8), (eye, 6), (hatch, 5), (fan, 4), (step_in, 4), (exchanger, 5), (mend, 9), (camera, 3), (vane, 2))

OUTSIDE = (filler, drain, eye, step_in, vane)
INDOORS = tuple((p, w) for p, w in ALL if p not in OUTSIDE)


def scatter(k, w, h, mat, tone):
    """A few parts on one plate; w and h are half its size. They gather in one or two places instead of filling it evenly."""
    g = k.rng
    n = 1 + (w * h > .45 and g.random() < .7) + (w * h > .8) + (w * h > 1.4) + (w * h > 2.4)
    if k.wall and g.random() < .30 and h > .45:
        strap(k, mat, tone, (w - .09) * g.choice((-1, 1)), h)
    cx, cy = g.uniform(-.35, .35) * w, g.uniform(-.35, .35) * h
    used = []
    for _ in range(n):
        for _ in range(8):
            x, y = cx + g.gauss(0, .38) * w, cy + g.gauss(0, .38) * h
            if abs(x) < w * .55 and abs(y) < h * .6 and all(abs(x - a) > .75 or abs(y - b) > .55 for a, b in used):
                break
        else:
            continue
        used.append((x, y))
        f = g.choices(*zip(*(INDOORS if k.indoors else ALL)))[0]
        with k.at(T(x, y, 0)):
            f(k, mat, tone, w) if f is conduit else f(k, mat, tone)


def headlamp(k, r, dark=DARK, guard=True):
    """Round lamp facing +z from its foot at z 0: cup with cooling ribs, silver bowl, a bulb on a stalk, clear ribbed glass, clamp and guard.

    Switched off one sees the bowl and the bulb through the glass; switched on only the bulb is bright."""
    d = r * 1.15                                                                          # how deep it is
    k.lathe([(.001, 0), (r * .45, 0), (r * .62, d * .18), (r * .98, d * .72), (r * 1.10, d * .78), (r * 1.10, d), (r * .97, d * 1.02), (r * .94, d * .94)], dark, 28, None, .4, False)
    for i in range(3):
        z = d * (.26 + .13 * i)
        q = r * (.70 + .085 * i)
        k.lathe([(q * .9, z), (q * 1.16, z + .002), (q * 1.16, z + d * .035), (q * .9, z + d * .04)], dark, 24, None, .5, False)
    k.lathe([(r * .94, d * .93)] + [(r * .94 * math.sqrt(1 - t), d * (.93 - .66 * t)) for t in (.15, .35, .55, .75, .9)] + [(r * .16, d * .20)], RAW, 28, None, .99, False)
    k.cyl((0, 0, d * .18), (0, 0, d * .40), r * .17, RAW, 14, ch=.003)                    # the bulb in its socket
    k.lathe([(r * .10, d * .40), (r * .19, d * .50), (r * .20, d * .60), (r * .12, d * .69), (.001, d * .71)], "IS_Lit", 16, None, .95, False)
    k.cyl((0, 0, d * .74), (0, 0, d * .77), r * .20, STEEL, 14, ch=.002)                  # a cap before it, on three wires
    for i in range(3):
        a = math.tau * (i + .25) / 3
        k.tube([(r * .18 * math.cos(a), r * .18 * math.sin(a), d * .755), (r * .90 * math.cos(a), r * .90 * math.sin(a), d * .90)], r * .018, STEEL, 5)
    n, rings = 28, 4
    V, F, uv = [(0, 0, d * 1.10)], [], []
    for j in range(1, rings + 1):                                                         # the glass, a little domed
        q = r * .96 * j / rings
        V += [(q * math.cos(math.tau * i / n), q * math.sin(math.tau * i / n), d * (1.10 - .10 * (j / rings) ** 2)) for i in range(n)]
    for j in range(rings):
        for i in range(n):
            f = (0, 1 + i, 1 + (i + 1) % n) if j == 0 else (1 + (j - 1) * n + i, 1 + j * n + i, 1 + j * n + (i + 1) % n, 1 + (j - 1) * n + (i + 1) % n)
            F.append(f)
            uv.append([(.5 + V[p][0] / r * .43, .5 + V[p][1] / r * .43) for p in f])
    k.add(V, F, "IS_GlassClear", .30, smooth=True, uvs=uv)
    k.lathe([(r * .94, d), (r * 1.02, d * 1.07), (r * 1.13, d * 1.03), (r * 1.13, d * .84), (r * 1.08, d * .82)], STEEL, 28, None, .6, False)      # clamp ring with its screw
    k.box((0, -r * 1.18, d * .93), (r * .30, r * .16, d * .13), STEEL, .004)
    k.cyl((-r * .24, -r * 1.18, d * .93), (r * .24, -r * 1.18, d * .93), r * .04, RAW, 8, ch=.002)
    if not guard:
        return
    for x in (-.42, 0, .42):                                                              # wire guard
        y = math.sqrt(1 - x * x) * 1.06
        k.tube([(r * x, -r * y, d * 1.0), (r * x, -r * y * .86, d * 1.22), (r * x, r * y * .86, d * 1.22), (r * x, r * y, d * 1.0)], r * .026, STEEL, 6)
    k.tube([(-r * 1.0, 0, d * 1.02), (-r * .84, 0, d * 1.235), (r * .84, 0, d * 1.235), (r * 1.0, 0, d * 1.02)], r * .026, STEEL, 6)


def tube_lamp(k, length, glow=.8, caged=False):
    """Two tubes in a silvered trough, along x, facing +z from its back at z 0; the tubes alone shine."""
    h = length / 2
    k.box((0, 0, .02), (length, .17, .04), DARK, .008, .4)
    for s in (-1, 1):
        k.bar((-h + .05, s * .068, .062), (h - .05, s * .068, .062), .006, .075, STEEL, .002, Vector((0, s * .45, 1)))      # its bright sides
        for x in (-h + .03, h - .03):
            k.box((x, s * .032, .062), (.05, .046, .05), RAW, .006)
        k.cyl((-h + .055, s * .032, .065), (h - .055, s * .032, .065), .0155, "IS_Lit", 12, ch=.002, tone=glow)
        for x in (-h + .07, h - .07):
            k.cyl((x - .015, s * .032, .065), (x + .015, s * .032, .065), .0165, STEEL, 12, ch=.002)
    k.bar((-h + .05, 0, .046), (h - .05, 0, .046), .02, .02, STEEL, .004)
    for x in (-h - .012, h + .012):
        k.box((x, 0, .04), (.03, .19, .085), DARK, .010, .5)
        for y in (-.06, .06):
            k.cyl((x, y, .08), (x, y, .088), .009, RAW, 6, ch=.002)
    if caged:
        for i in range(max(2, int(length / .22))):
            x = -h + length * (i + .5) / max(2, int(length / .22))
            k.tube([(x, -.09, .03), (x, -.075, .115), (x, .075, .115), (x, .09, .03)], .005, STEEL, 6)
        for y in (-.045, .045):
            k.tube([(-h, y, .118), (h, y, .118)], .005, STEEL, 6)


def level_glass(k, h, full, fill="SS_Linen"):
    """Upright glass tube on a tank, z outward: how far it is filled, a scale beside it, two guard rods. Nothing in it shines."""
    k.box((0, 0, -.006), (.10, h + .05, .012), DARK, .004, .3)
    for s in (-1, 1):
        k.cyl((0, s * (h / 2 - .012), .024), (0, s * (h / 2 + .016), .024), .018, STEEL, 14, ch=.003)
        k.cyl((0, s * (h / 2 + .002), -.002), (0, s * (h / 2 + .002), .024), .010, CU, 8, ch=.002)
        k.tube([(s * .030, -h / 2, .004), (s * .030, -h / 2 + .01, .046), (s * .030, h / 2 - .01, .046), (s * .030, h / 2, .004)], .0035, STEEL, 6)
    top = -h / 2 + .012 + (h - .024) * full
    k.cyl((0, -h / 2 + .012, .024), (0, top, .024), .0105, fill, 12, ch=0, tone=.5)
    k.cyl((0, top, .024), (0, h / 2 - .012, .024), .0105, DARK, 12, ch=0, tone=.15)
    for i in range(9):
        k.box((.0445, -h / 2 + .025 + (h - .05) * i / 8, .002), (.009 if i % 4 else .016, .002, .002), PALE, 0, .9)
