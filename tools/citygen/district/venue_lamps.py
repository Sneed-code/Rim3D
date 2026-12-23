"""Every lamp of the stadium and the garrison comes from here: a housing, a silver reflector, a bulb one can see, glass, a guard.

Slots, so that another lamp kit can take their place without touching a model: VN_MIRROR the reflector, VN_BULB what is hot (a small
bulb or a thin tube, nothing else glows), VN_LENS the clear glass. The housing is ordinary VN_DARKM, VN_STEEL and VN_GREY.
Switched off a lamp must still read as a lamp: bright metal bowl, dead bulb, reflections in the glass.
"""
import math

from venue_shapes import cross, unit
from landmarks import lathe

TAU = 2 * math.pi


def aim(pos, d, up=(0, 0, 1)):
    """Turns local points (z is where the lamp shines) to the place pos, shining along d."""
    d = unit(d)
    a = cross(up, d)
    a = unit(a) if math.hypot(*a) > 1e-3 else (1.0, 0.0, 0.0)
    b = cross(d, a)
    return lambda x, y, z: tuple(pos[i] + a[i] * x + b[i] * y + d[i] * z for i in range(3))


def put(m, start, fn):
    m.v[start:] = [fn(*p) for p in m.v[start:]]


def lens(m, R, z, bulge=.06, flutes=9, n=36):
    """Pressed glass: a shallow dome with upright flutes on it."""
    def p(u, v):
        x, y = R * v * math.cos(TAU * u), R * v * math.sin(TAU * u)
        return x, y, z + bulge * R * (1 - v * v) + .012 * R * math.cos(x / R * math.pi * flutes) * (1 - v ** 6)
    m.grid(p, n, 9, "VN_LENS")


def bulb(m, z, s, mat="VN_BULB"):
    """A screw base with a small pear on it, standing up from the reflector's bottom."""
    lathe(m, 0, 0, z, [(.0, 0), (.42 * s, 0), (.42 * s, .5 * s), (.36 * s, .55 * s), (.42 * s, .6 * s), (.36 * s, .7 * s), (.3 * s, .8 * s)], "VN_STEEL", 10)
    lathe(m, 0, 0, z + .8 * s, [(.28 * s, 0), (.36 * s, .3 * s), (.5 * s, .75 * s), (.5 * s, 1.05 * s), (.36 * s, 1.35 * s), (.0, 1.5 * s)], mat, 12)


def beam(m, pos, d, R, deep=None, guard=2, cap=True, glass=True, body="VN_DARKM", fins=5, on=True):
    """A headlamp or floodlight, R across its bowl's half, shining along d: ribbed back, bezel with screws, parabolic mirror, bulb behind a cup."""
    k0 = len(m.v)
    D = deep or 1.05 * R
    n = 28
    lathe(m, 0, 0, 0, [(.0, -D * 1.18), (.22 * R, -D * 1.18), (.26 * R, -D * 1.12), (.3 * R, -D), (.62 * R, -D * .72), (.9 * R, -D * .3), (1.02 * R, -.02 * R), (1.02 * R, .05 * R)], body, n)
    for i in range(fins):  # rings that shed its heat
        t = (i + .6) / (fins + .6)
        q = R * (.40 + .60 * t ** .75)
        lathe(m, 0, 0, -D * (.94 - .84 * t), [(q * .9, 0), (q * 1.13, .02 * R), (q * 1.13, .055 * R), (q * .9, .075 * R)], body, n)
    lathe(m, 0, 0, 0, [(1.0 * R, .0), (1.13 * R, .01 * R), (1.15 * R, .05 * R), (1.15 * R, .13 * R), (1.1 * R, .18 * R), (1.0 * R, .18 * R), (.96 * R, .13 * R), (.96 * R, .02 * R)], "VN_STEEL", n)
    for i in range(6):
        a = TAU * (i + .5) / 6
        lathe(m, 1.06 * R * math.cos(a), 1.06 * R * math.sin(a), .17 * R, [(.05 * R, 0), (.05 * R, .035 * R), (.0, .045 * R)], "VN_STEEL", 6)
    # The mirror, seen from inside: a parabola with a step near its rim, as they are pressed.
    mirror = [(.0, -.80 * D), (.16 * R, -.79 * D), (.34 * R, -.72 * D), (.55 * R, -.55 * D), (.74 * R, -.32 * D), (.86 * R, -.12 * D), (.9 * R, -.1 * D), (.96 * R, .04 * R)]
    lathe(m, 0, 0, 0, mirror[::-1], "VN_MIRROR", n)
    bulb(m, -.80 * D, .26 * R, "VN_BULB" if on else "VN_LENS")
    if cap:  # the little cup that hides the filament from the front, on two legs
        zc = -.80 * D + .26 * R * 2.75
        lathe(m, 0, 0, zc, [(.17 * R, -.10 * R), (.17 * R, .0), (.12 * R, .05 * R), (.0, .06 * R)], "VN_STEEL", 12)
        for s in (-1, 1):
            m.tube([(s * .17 * R, 0, zc - .04 * R), (s * .5 * R, 0, zc - .12 * R), (s * .72 * R, 0, -.34 * D)], .012 * R + .001, "VN_STEEL", 4)
    if glass:
        lens(m, .955 * R, .09 * R)
    for g in range(guard):  # bars over the glass, bowed out
        t = (g - (guard - 1) / 2) * (1.9 / max(guard, 2)) * R * .55
        w = math.sqrt(max(.02, (1.1 * R) ** 2 - t * t))
        for turn in (0, 1):
            pts = [(t, w, .08 * R), (t, w * .86, .27 * R), (t, 0, .33 * R), (t, -w * .86, .27 * R), (t, -w, .08 * R)]
            m.tube([(y, x, z + .02 * R) if turn else (x, y, z) for x, y, z in pts], .022 * R + .0015, "VN_STEEL", 5)
    put(m, k0, aim(pos, d))


def yoke(m, pos, d, R, foot):
    """The fork a lamp hangs in: two arms from its flanks to a foot plate at a point behind or below it."""
    fn = aim(pos, d)
    for s in (-1, 1):
        m.tube([fn(s * 1.16 * R, 0, -.3 * R), fn(s * 1.34 * R, 0, -.34 * R), tuple(foot[i] * .7 + fn(s * 1.1 * R, 0, -.4 * R)[i] * .3 for i in range(3)), foot], .055 * R + .003, "VN_STEEL", 6)
        k0 = len(m.v)
        lathe(m, 0, 0, 0, [(.13 * R, 0), (.13 * R, .09 * R), (.06 * R, .1 * R), (.0, .1 * R)], "VN_GREY", 8)
        put(m, k0, aim(fn(s * 1.3 * R, 0, -.34 * R), tuple(fn(s, 0, 0)[i] - fn(0, 0, 0)[i] for i in range(3))))


def pendant(m, x, y, top, s=1.0, drop=.5, shade=True):
    """A yard lantern on a stem: enamelled shade, white inside, a fluted glass jar with a bulb in it, four guard rods. Its glass ends .55 s below the shade."""
    z = top - drop
    m.tube([(x, y, top), (x, y, z + .2 * s)], .011 + .004 * s, "VN_STEEL", 6)
    m.tube([(x + .035 * s, y, top), (x + .05 * s, y + .02 * s, (top + z) / 2), (x + .03 * s, y, z + .2 * s)], .006 * s + .001, "CABLE", 4)
    lathe(m, x, y, z, [(.05 * s, .22 * s), (.08 * s, .2 * s), (.085 * s, .1 * s), (.12 * s, .08 * s), (.12 * s, .04 * s), (.1 * s, .02 * s)][::-1], "VN_DARKM", 16)
    if shade:
        lathe(m, x, y, z, [(.34 * s, -.13 * s), (.35 * s, -.125 * s), (.33 * s, -.09 * s), (.22 * s, .0), (.11 * s, .05 * s)], "VN_NAVY", 28)
        lathe(m, x, y, z, [(.1 * s, .035 * s), (.21 * s, -.012 * s), (.32 * s, -.1 * s), (.34 * s, -.13 * s)], "VN_MIRROR", 28)
    lathe(m, x, y, z, [(.125 * s, -.04 * s), (.14 * s, -.03 * s), (.14 * s, .025 * s), (.1 * s, .03 * s)], "VN_STEEL", 18)
    jar = [(.0, -.47), (.05, -.465), (.095, -.43), (.115, -.36), (.12, -.2), (.115, -.05), (.1, -.02)]

    def p(u, v):
        q, h = jar[round(v * (len(jar) - 1))]
        q *= 1 + (.045 * math.cos(TAU * 14 * u) if .02 < v < .95 else 0)
        return x + q * s * math.cos(TAU * u), y + q * s * math.sin(TAU * u), z + h * s
    m.grid(p, 56, len(jar) - 1, "VN_LENS")
    k0 = len(m.v)
    bulb(m, 0, .095 * s)
    put(m, k0, lambda a, b, c: (x + a, y - b, z - .03 * s - c))
    for i in range(4):
        a = TAU * (i + .5) / 4
        c, q = math.cos(a), math.sin(a)
        m.tube([(x + .14 * s * c, y + .14 * s * q, z - .02 * s), (x + .155 * s * c, y + .155 * s * q, z - .3 * s), (x + .12 * s * c, y + .12 * s * q, z - .46 * s), (x + .02 * s * c, y + .02 * s * q, z - .52 * s)], .007 * s + .001, "VN_STEEL", 5)
    for q, h in ((.157, -.17), (.157, -.33)):
        m.tube([(x + q * s * math.cos(TAU * i / 20), y + q * s * math.sin(TAU * i / 20), z + h * s) for i in range(21)], .006 * s + .001, "VN_STEEL", 4)
    lathe(m, x, y, z - .56 * s, [(.0, 0), (.02 * s, .01 * s), (.025 * s, .04 * s), (.0, .05 * s)], "VN_STEEL", 8)


def bulkhead(m, fr, a, b, d, s=1.0):
    """The oval ship's lamp: cast foot with four bolts, gasket, mirror dish, a short tube, ribbed glass, a two-bar guard, its cable gland."""
    o, X, Y = fr
    N = cross(X, Y)
    fn = lambda x, y, z: tuple(o[i] + X[i] * (a + x * s) + Y[i] * (b + y * s) + N[i] * (d + z * s) for i in range(3))

    def oval(rows, mat, n=28):
        m.grid(lambda u, v: (lambda q, h: fn(q * .62 * math.cos(TAU * u), q * math.sin(TAU * u), h))(*rows[round(v * (len(rows) - 1))]), n, len(rows) - 1, mat)
    oval([(.2, 0), (.2, .022), (.185, .03), (.165, .03), (.165, .058), (.155, .064), (.14, .064), (.14, .05)], "VN_DARKM")
    oval([(.14, .052), (.12, .032), (.08, .022), (.0, .02)], "VN_MIRROR")
    oval([(.143, .05), (.138, .085), (.115, .118), (.07, .136), (.0, .142)], "VN_LENS")
    for h in (-.055, .055):  # sockets, and the tube between them
        m.tube([fn(0, h, .02), fn(0, h, .062)], .018 * s, "VN_GREY", 7)
    m.tube([fn(0, -.055, .062), fn(0, -.03, .07), fn(0, .03, .07), fn(0, .055, .062)], .0125 * s, "VN_BULB", 8)
    for i in range(4):
        g = TAU * (i + .5) / 4
        p, q = fn(.112 * math.cos(g), .178 * math.sin(g), .022), fn(.112 * math.cos(g), .178 * math.sin(g), .04)
        m.tube([p, q], .013 * s, "VN_STEEL", 6)
    for x in (-.034, .034):
        m.tube([fn(x, -.158, .045), fn(x, -.135, .12), fn(x, -.06, .162), fn(x, .06, .162), fn(x, .135, .12), fn(x, .158, .045)], .0075 * s, "VN_DARKM", 6)
    for y in (-.05, .05):
        m.tube([fn(-.095, y, .045), fn(-.08, y, .115), fn(0, y, .158), fn(.08, y, .115), fn(.095, y, .045)], .0065 * s, "VN_DARKM", 6)
    m.tube([fn(0, .19, .024), fn(0, .25, .024)], .02 * s, "VN_STEEL", 7)
    m.tube([fn(0, .25, .024), fn(0, .34, .02), fn(0, .42, .012)], .012 * s, "CABLE", 6)


def tube(m, fr, x0, x1, z, d=0.0, h=.07, clip=.7):
    """A tube light: a folded trough with a mirror back, end caps, the thin tube itself, wire clips over it."""
    o, X, Y = fr
    N = cross(X, Y)
    fn = lambda x, y, q: tuple(o[i] + X[i] * x + Y[i] * (z + y) + N[i] * (d + q) for i in range(3))
    L = [(-h, 0), (-h, .3 * h), (-.92 * h, .85 * h), (-.8 * h, .85 * h), (-.45 * h, .28 * h), (.45 * h, .28 * h), (.8 * h, .85 * h), (.92 * h, .85 * h), (h, .3 * h), (h, 0)]
    for i in range(len(L) - 1):
        (a, p), (b, q) = L[i], L[i + 1]
        m.face([fn(x0, b, q), fn(x0, a, p), fn(x1, a, p), fn(x1, b, q)], "VN_MIRROR" if 3 <= i <= 5 else "VN_GREY")
    for x, s in ((x0, -1), (x1, 1)):
        c = [fn(x, a, p) for a, p in L]
        m.face(c if s > 0 else c[::-1], "VN_DARKM")
        m.tube([fn(x - s * .01, 0, .72 * h), fn(x - s * .09, 0, .72 * h)], .34 * h, "VN_STEEL", 8)
    m.tube([fn(x0 + .09, 0, .72 * h), fn(x1 - .09, 0, .72 * h)], .24 * h, "VN_BULB", 8, (.45, .45, .45))
    n = max(1, round((x1 - x0) / clip))
    for i in range(n):
        x = x0 + (x1 - x0) * (i + .5) / n
        m.tube([fn(x, -.86 * h, .84 * h), fn(x, -.35 * h, 1.12 * h), fn(x, .35 * h, 1.12 * h), fn(x, .86 * h, .84 * h)], .0035, "VN_STEEL", 4)


def down(z):
    """The frame for tube() under a ceiling at height z: x along, the second number is -y."""
    return (0, 0, z), (1, 0, 0), (0, -1, 0)


def beacon(m, x, y, z, s=1.0):
    """A small mast light: foot, fluted glass over a bulb, a cap, three rods."""
    lathe(m, x, y, z, [(.0, 0), (.09 * s, 0), (.1 * s, .02 * s), (.1 * s, .05 * s), (.075 * s, .06 * s)], "VN_DARKM", 16)
    m.grid(lambda u, v: (x + .075 * s * (1 + .05 * math.cos(TAU * 12 * u)) * math.cos(TAU * u), y + .075 * s * (1 + .05 * math.cos(TAU * 12 * u)) * math.sin(TAU * u), z + (.05 + .15 * v) * s), 48, 1, "VN_LENS")
    k0 = len(m.v)
    bulb(m, 0, .065 * s)
    put(m, k0, lambda a, b, c: (x + a, y + b, z + .05 * s + c))
    lathe(m, x, y, z + .2 * s, [(.105 * s, 0), (.105 * s, .02 * s), (.05 * s, .055 * s), (.0, .06 * s)], "VN_DARKM", 16)
    for i in range(3):
        a = TAU * i / 3
        m.tube([(x + .095 * s * math.cos(a), y + .095 * s * math.sin(a), z + h * s) for h in (.04, .21)], .007 * s, "VN_STEEL", 5)


def turned(fr):
    """The same wall with its drawing on end: tube() then runs up it, its height being the place across, counted the other way."""
    o, a, b = fr
    return o, b, tuple(-q for q in a)


def marker(m, fr, a, b, d, w, h, col=(1, 1, 1)):
    """A vehicle's small lamp, w x h: a box with a silver back, two little bulbs, ribbed glass, a lip round it."""
    o, X, Y = fr
    N = cross(X, Y)
    fn = lambda x, y, z: tuple(o[i] + X[i] * (a + x) + Y[i] * (b + y) + N[i] * (d + z) for i in range(3))
    W, H = w / 2, h / 2
    m.face([fn(-W, -H, .003), fn(W, -H, .003), fn(W, H, .003), fn(-W, H, .003)], "VN_MIRROR")
    for x0, x1, y0, y1 in ((-W - .008, W + .008, -H - .008, -H), (-W - .008, W + .008, H, H + .008), (-W - .008, -W, -H, H), (W, W + .008, -H, H)):
        p = [fn(x, y, z) for z in (0, .024) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
        for f in ((4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            m.face([p[k] for k in f], "VN_STEEL")
    long = W > H
    for s in (-1, 1):
        x, y = (s * W * .5, 0) if long else (0, s * H * .5)
        m.tube([fn(x, y, .003), fn(x, y, .011), fn(x, y, .016)], [.005, .007, .003], "VN_BULB", 6, col)
    m.grid(lambda u, v: fn(W * (2 * u - 1), H * (2 * v - 1), .02 + .0025 * math.cos(TAU * u * w / .012)), max(8, int(w / .003)), 1, "VN_LENS")
