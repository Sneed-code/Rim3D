"""Pieces for the commons under the ringway: checkpoint, light panels, lanterns, cook's fire, fruit baskets, mist."""
import math
import random

import detail
from kit import Mesh
from landmarks import lathe

TAU = 2 * math.pi


def bevel_box(m, x0, x1, y0, y1, z0, z1, mat, b=.02):
    """A box with its vertical and top edges broken, so light catches them."""
    p = lambda o, z: [(x0 + o, y0, z), (x1 - o, y0, z), (x1, y0 + o, z), (x1, y1 - o, z), (x1 - o, y1, z), (x0 + o, y1, z), (x0, y1 - o, z), (x0, y0 + o, z)]
    lo, hi = p(b, z0), p(b, z1 - b)
    q = [(x + (b if x < (x0 + x1) / 2 else -b), y + (b if y < (y0 + y1) / 2 else -b), z1) for x, y, _ in hi]
    for a, c in ((lo, hi), (hi, q)):
        for k in range(8):
            m.face([a[k], a[(k + 1) % 8], c[(k + 1) % 8], c[k]], mat)
    m.face(q, mat)


def lantern_post():
    """Hip-high guard post: a stump of cast concrete, a dark weathered head with a small lit panel sunk into two of its
    faces, a steel cap, a cable pipe down its back (concept A2, right foreground). Slim on purpose: it stands near the eye."""
    r = random.Random(8)
    m = Mesh()
    bevel_box(m, -.17, .17, -.17, .17, 0, .05, "CONCFINE", .02)
    bevel_box(m, -.15, .15, -.15, .15, .05, .53, "CONCFINE", .022)
    m.box(-.125, .125, -.125, .125, .53, .55, "DARK")  # shadow gap
    m.box(-.118, .118, -.118, .118, .55, .9, "CONCDARK")
    for sx in (-1, 1):  # corner posts of the head, so the panels lie deep
        for sy in (-1, 1):
            bevel_box(m, sx * .13 - .022, sx * .13 + .022, sy * .13 - .022, sy * .13 + .022, .55, .9, "CONCDARK", .006)
    for z0, z1 in ((.55, .6), (.86, .9)):
        bevel_box(m, -.148, .148, -.148, .148, z0, z1, "CONCDARK", .006)
    bevel_box(m, -.162, .162, -.162, .162, .9, .922, "STEEL", .006)
    for turn in range(4):
        c, sn = (1, 0, -1, 0)[turn], (0, 1, 0, -1)[turn]

        def at(x, y, z):
            return (x * c - y * sn, x * sn + y * c, z)

        def put(x0, x1, y0, y1, z0, z1, mat):
            p, q = at(x0, y0, 0), at(x1, y1, 0)
            m.box(min(p[0], q[0]), max(p[0], q[0]), min(p[1], q[1]), max(p[1], q[1]), z0, z1, mat)
        if turn in (0, 3):  # lit: seeded glass in a thin brass frame with a screw at each corner
            # Seeded glass, bellied outwards, in a rounded brass frame; two guard bars with a boss where they cross it.
            part = Mesh()
            pts = detail.outline(-.1, .1, .605, .855, .035, 0, 4)
            detail.sweep(part, pts, [(-.004, 0), (-.004, .01), (.002, .016), (.01, .016), (.016, .006)], -.121, "RAILBRASS")
            inner = detail.inset(pts, .013)
            rings = [[(x * q, z_ * q) for x, z_ in [(x, z - .73) for x, z in inner]] for q in (1, .8, .5, .2)]
            for (ra, oa), (rb, ob_) in zip(zip(rings, (0, .012, .02, .023)), list(zip(rings, (0, .012, .02, .023)))[1:]):
                for i in range(len(ra)):
                    j = (i + 1) % len(ra)
                    q = [(ra[i], oa), (ra[j], oa), (rb[j], ob_), (rb[i], ob_)]
                    part.face([(p[0], -.123 - o, p[1] + .73) for p, o in q], "PANELGLASS", uv=[(p[0] / .2 + .5, p[1] / .25 + .5) for p, _ in q])
            part.face([(p[0], -.146, p[1] + .73) for p in rings[-1]], "PANELGLASS",
                      uv=[(p[0] / .2 + .5, p[1] / .25 + .5) for p in rings[-1]])
            for z in (.685, .775):
                part.tube([(-.108, -.124, z), (-.09, -.143, z), (-.04, -.156, z), (.04, -.156, z), (.09, -.143, z), (.108, -.124, z)], .0045, "RAILBRASS", 6)
            for x in (-.094, .094):
                for z in (.61, .85):
                    part.ball(x, -.13, z, .006, .005, .006, "IRON", 7, 4)
            m.add(part, at)
        else:  # a steel hatch with a pull and rivets
            put(-.098, .098, -.13, -.118, .608, .852, "IRON")
            m.tube([at(-.03, -.13, .74), at(-.03, -.148, .74), at(.03, -.148, .74), at(.03, -.13, .74)], .005, "IRON", 5)
    m.tube([(.06, .16, 0), (.06, .162, .3), (.06, .158, .6), (.05, .14, .64)], .011, "IRON", 7)
    for z in (.12, .42):
        m.box(.04, .08, .148, .176, z, z + .018, "IRON")
    for _ in range(7):  # bits broken off the stump's foot
        g = r.uniform(0, TAU)
        m.ball(.21 * math.cos(g), .21 * math.sin(g), .006, r.uniform(.006, .016), r.uniform(.006, .014), .008, "CONCFINE", 6, 4)
    return m


def cage_lantern():
    """Storm lantern hung from a stall's pole: a small glass drum in a wire cage under a tin hood (concept A2, over the cook)."""
    m = Mesh()
    m.tube([(0, 0, 0), (.004, 0, -.07), (0, 0, -.13)], .004, "ROPE", 5)
    m.tube([(.022 * math.cos(TAU * k / 12), 0, -.15 + .022 * math.sin(TAU * k / 12)) for k in range(13)], .003, "IRON", 5)
    lathe(m, 0, 0, -.215, [(.1, 0), (.104, .006), (.07, .028), (.03, .04), (.016, .055), (.0, .056)], "IRON", 18)
    lathe(m, 0, 0, -.41, [(.03, 0), (.068, .008), (.082, .05), (.084, .11), (.076, .165), (.06, .195)], "LANTERNGLASS", 18)
    lathe(m, 0, 0, -.435, [(.0, 0), (.05, .002), (.062, .014), (.05, .026), (.0, .027)], "IRON", 14)
    for k in range(8):
        g = TAU * k / 8
        c, sn = math.cos(g), math.sin(g)
        m.tube([(.088 * c, .088 * sn, -.212), (.099 * c, .099 * sn, -.27), (.099 * c, .099 * sn, -.35), (.058 * c, .058 * sn, -.425)], .0028, "IRON", 5)
    for z, q in ((-.25, .097), (-.31, .101), (-.37, .094)):
        m.tube([(q * math.cos(TAU * k / 24), q * math.sin(TAU * k / 24), z) for k in range(25)], .0028, "IRON", 5)
    return m


def hanging_meat():
    """A pole of cured strips, sausages and roast ducks under a stall's roof."""
    r = random.Random(12)
    m = Mesh()
    m.tube([(-.75, 0, 0), (.75, 0, 0)], .014, "WOODPOLE", 7)
    for i in range(13):
        x = -.68 + 1.36 * i / 12
        kind = i % 4
        z = -r.uniform(.05, .1)
        m.tube([(x, 0, 0), (x, .005, z)], .003, "IRON", 4)
        red = r.choice(((.26, .05, .025), (.32, .08, .03), (.2, .045, .025)))
        if kind == 0:  # duck: body, neck, legs
            m.ball(x, 0, z - .2, .055, .06, .11, "GOODS", 12, 9, (.11, .035, .012))
            m.ball(x, -.01, z - .06, .02, .02, .07, "GOODS", 8, 6, (.1, .03, .01))
            for sx in (-1, 1):
                m.ball(x + sx * .03, 0, z - .32, .015, .017, .055, "GOODS", 7, 5, (.09, .028, .01))
        elif kind == 1:  # string of sausages
            for k in range(4):
                m.ball(x + r.uniform(-.008, .008), 0, z - .05 - .1 * k, .018, .018, .052, "GOODS", 8, 6, red)
        else:  # flat strips, ribbed with fat
            h = r.uniform(.25, .42)
            for k in range(9):
                c = red if k % 3 else (.45, .22, .12)
                m.ball(x + .008 * math.sin(k * 1.3 + i), 0, z - h * (k + .5) / 9, .026 + .008 * math.sin(k * 2.1 + i), .011, h / 14, "GOODS", 8, 5, c)
    return m


def rail_run():
    """2.04 m of guard rail between two lantern posts: one heavy worn tube, square uprights, a foot rail, clamps and end sleeves."""
    m = Mesh()
    L = 1.02
    m.tube([(-L, 0, .86), (0, 0, .857), (L, 0, .86)], .032, "RAILBRASS", 14)
    m.tube([(-L, 0, .16), (L, 0, .16)], .018, "RAILBRASS", 10)
    for x in (-L + .06, L - .06):
        m.tube([(x - .035, 0, .86), (x + .035, 0, .86)], .039, "IRON", 14)
        m.ball(x, -.038, .86, .008, .006, .008, "IRON", 6, 4)
    for x in (-L + .14, -.34, .34, L - .14):
        bevel_box(m, x - .019, x + .019, -.019, .019, .012, .83, "RAILBRASS", .004)
        bevel_box(m, x - .055, x + .055, -.055, .055, 0, .014, "IRON", .004)
        for sx in (-1, 1):
            for sy in (-1, 1):
                m.ball(x + .04 * sx, .04 * sy, .016, .008, .008, .006, "IRON", 6, 4)
        bevel_box(m, x - .024, x + .024, -.024, .024, .142, .178, "IRON", .004)
    return m


def planter_box():
    m = Mesh()
    for x0, x1, y0, y1 in ((-1.2, 1.2, -.4, -.3), (-1.2, 1.2, .3, .4), (-1.2, -1.1, -.3, .3), (1.1, 1.2, -.3, .3)):
        bevel_box(m, x0, x1, y0, y1, 0, .7, "CONCFINE", .02)
    m.box(-1.1, 1.1, -.3, .3, .0, .6, "SOIL")
    m.box(-.45, .45, -.42, -.4, .2, .5, "BRONZE")
    return m


def planter_ring():
    m = Mesh()
    lathe(m, 0, 0, 0, [(1.02, 0), (1.05, .05), (1.05, .4), (1.0, .46), (.86, .46), (.84, .4), (.84, .3)], "CONCFINE", 28)
    m.tube([(0, 0, .25), (0, 0, .38)], .85, "SOIL", 20)
    return m


# The leaning trunks of the plant library's two grown coconut palms: height, middle x and y, radius (measured from the models).
TRUNKS = (((.5, .0, .0, .27), (1.5, -.17, -.12, .17), (2.5, -.42, -.33, .15), (4.0, -.93, -.6, .13), (5.5, -1.22, -.71, .13), (7.0, -1.64, -.84, .13), (8.5, -1.8, -.86, .12)),
          ((.5, -.05, .1, .27), (1.5, .01, .21, .17), (2.5, .02, .52, .15), (4.0, .05, 1.03, .13), (5.5, .06, 1.47, .13), (7.0, .1, 1.83, .13), (8.5, .05, 2.0, .12)))


def trunk_lamps(kind):
    """A chain of warm bulbs wound up one of those trunks. Stands where the palm stands, with the same turn and size."""
    m = Mesh()
    line, pts, n = TRUNKS[kind], [], 260
    for i in range(n):
        z = .55 + 6.6 * i / n
        k = max(q for q in range(len(line) - 1) if line[q][0] <= z)
        t = (z - line[k][0]) / (line[k + 1][0] - line[k][0])
        cx, cy, rad = (a + (b - a) * t for a, b in zip(line[k][1:], line[k + 1][1:]))
        g = i * .5
        x, y = cx + (rad + .03) * math.cos(g), cy + (rad + .03) * math.sin(g)
        pts.append((x, y, z))
        if i % 2 == 0:
            m.ball(cx + (rad + .055) * math.cos(g), cy + (rad + .055) * math.sin(g), z, .034, .034, .044, "GLOW", 5, 4)
    m.tube(pts, .01, "CABLE", 3)
    return m


def light_panel():
    """7 m display that only ever shows slow light."""
    m = Mesh()
    bevel_box(m, -1.5, 1.5, -.4, .4, 0, .35, "CONCFINE", .03)
    bevel_box(m, -1.3, 1.3, -.2, .2, .35, 7.2, "BRONZE", .03)
    for s in (-1, 1):
        y = s * .215
        q = [(-1.18, y, .6), (1.18, y, .6), (1.18, y, 7.0), (-1.18, y, 7.0)]
        uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
        m.face(q if s < 0 else q[::-1], "LIGHTPANEL", uv=uv if s < 0 else uv[::-1])
    return m


def deck_lantern():
    """Caged lantern under the road: seen from below, two feet across."""
    m = Mesh()
    m.bar((0, 0, 0), (0, 0, -.62), .025, "RUST")
    m.box(-.3, .3, -.05, .05, -.03, .04, "RUST")
    lathe(m, 0, 0, -.8, [(.34, 0), (.36, .012), (.355, .035), (.29, .09), (.2, .145), (.12, .18), (.07, .2)], "RUST", 24)
    detail.turned(m, 0, 0, -1.32, [(0, 0), (.1, .008), (.165, .04), (.195, .1), (.205, .18), (.198, .25), (.206, .3), (.198, .35), (.206, .4), (.198, .45), (.18, .52)], "LAMPGLASS", 22)
    detail.ring(m, 0, 0, -.8, .35, .014, "RUST", 28)
    for k in range(5):  # cooling ribs on the cap
        detail.turned(m, 0, 0, -.6 + .028 * k, [(.07, 0), (.1, .004), (.1, .01), (.07, .014)], "RUST", 14)
    for k in range(10):
        g = TAU * k / 10
        c, s = math.cos(g), math.sin(g)
        m.tube([(.33 * c, .33 * s, -.79), (.31 * c, .31 * s, -1.2), (.2 * c, .2 * s, -1.38), (0, 0, -1.42)], .011, "RUST", 4)
    for z, r in ((-.95, .325), (-1.15, .31), (-1.33, .24)):
        m.tube([(r * math.cos(TAU * k / 18), r * math.sin(TAU * k / 18), z) for k in range(19)], .011, "RUST", 4)
    return m


def string_bulb():
    m = Mesh()
    detail.bulb(m, 0, 0, -.045, .032, .088, 10, cap="DARK")
    return m


def wok_range():
    """Brick range with an open fire, a wide wok full of food, skewers over coals and a tray of greens. Front at -y."""
    r = random.Random(3)
    m = Mesh()
    m.box(-1.08, 1.08, -.33, .4, 0, .78, "DARKWOOD")
    for i in range(11):  # front of old painted boards, each a little off
        x = -1.1 + .2 * i
        d = r.uniform(0, .012)
        bevel_box(m, x + .004, x + .196, -.36 - d, -.33, r.uniform(.03, .07), .78, "PLANKS", .006)
    for z in (.14, .62):
        bevel_box(m, -1.12, 1.12, -.395, -.36, z, z + .07, "WOOD", .008)
    for i in range(4):  # worktop: four thick boards
        bevel_box(m, -1.17, 1.17, -.44 + .225 * i, -.222 + .225 * i, .775 + r.uniform(0, .004), .835, "WOOD", .008)
    lathe(m, -.35, .02, .835, [(.3, 0), (.32, .02), (.33, .12), (.3, .13), (.28, .03)], "IRON", 24)  # fire ring the wok stands in
    for i in range(70):  # small tongues of flame round the wok, curling as they rise
        g = r.uniform(0, TAU)
        d = r.uniform(.2, .34)
        x, y = -.35 + d * math.cos(g), .02 + d * math.sin(g)
        h = r.uniform(.04, .125)
        w = r.uniform(.014, .032)
        t = g + r.uniform(.6, 2.4)
        c, s = math.cos(t), math.sin(t)
        curl = r.uniform(-.025, .025)
        prev = None
        for k in range(6):
            v = k / 5
            q = w * (1 - v) ** .7 * (1 + .9 * math.sin(math.pi * min(1, v * 1.7)))
            o = curl * v * v
            row = ((x + (o - q) * c, y + (o - q) * s, .94 + h * v), (x + (o + q) * c, y + (o + q) * s, .94 + h * v))
            if prev:
                m.face([prev[0], prev[1], row[1], row[0]], "FLAME", uv=[(0, v - .2), (1, v - .2), (1, v), (0, v)])
            prev = row
    wok = [(.02, .95), (.16, .97), (.28, 1.03), (.35, 1.1), (.36, 1.11), (.345, 1.105), (.27, 1.04), (.15, .99), (.02, .975)]
    lathe(m, -.35, .02, 0, wok, "IRON", 28)
    for i in range(150):
        g, d = r.uniform(0, TAU), .27 * math.sqrt(r.random())
        c = r.choice(((.25, .1, .025), (.33, .19, .06), (.08, .12, .025), (.3, .06, .025), (.42, .3, .15)))
        m.ball(-.35 + d * math.cos(g), .02 + d * math.sin(g), 1.045 + .03 * r.random() - .01 * (d / .27), r.uniform(.009, .024), r.uniform(.006, .015), r.uniform(.005, .01), "GOODS", 6, 4, c)
    m.tube([(-.7, -.2, 1.12), (-.45, -.02, 1.02)], .012, "WOOD", 6)
    # coals and skewers
    m.box(.15, 1.05, -.36, .08, .84, .9, "IRON")
    m.box(.19, 1.01, -.32, .04, .872, .876, "COALS")
    for i in range(330):  # charcoal: lumps grey with ash, the glow only in the gaps between them
        a = r.uniform(.014, .026)
        shade = r.choice((.02, .035, .06, .14, .22))
        m.ball(r.uniform(.2, 1.0), r.uniform(-.31, .03), .878 + r.uniform(0, .012), a, a * r.uniform(.7, 1.1), a * .7, "GOODS", 6, 4, (shade, shade * .92, shade * .86))
    for i in range(16):
        x = .2 + .8 * i / 15
        m.bar((x, -.42, .955), (x + .01, .1, .955), .003, "WOOD")
        y = -.29
        while y < .02:  # chunks of meat pushed close together, no two alike, charred at the edges
            long = r.uniform(.011, .024)
            c = r.choice(((.2, .06, .02), (.27, .09, .028), (.13, .04, .016), (.3, .13, .04), (.07, .03, .015)))
            for _ in range(2):
                m.ball(x + r.uniform(-.007, .007), y + long + r.uniform(-.004, .004), .957 + r.uniform(-.005, .006), r.uniform(.013, .021), long * r.uniform(.8, 1.25), r.uniform(.01, .017), "GOODS", 7, 5, c)
            y += 2 * long * .92
    for side in (-1, 1):  # the ends are boarded too: one of them faces whoever walks past
        for i in range(4):
            y0 = -.35 + .19 * i
            bevel_box(m, min(side * 1.08, side * (1.1 + .004 * i)), max(side * 1.08, side * (1.1 + .004 * i)), y0 + .003, y0 + .187, r.uniform(.03, .07), .78, "PLANKS", .005)
        m.box(min(side * 1.1, side * 1.13), max(side * 1.1, side * 1.13), -.36, .4, .6, .66, "WOOD")

    def tray(x0, x1, y0, y1, z):
        m.box(x0, x1, y0, y1, z, z + .006, "IRON")
        m.tube([(x0, y0, z + .012), (x1, y0, z + .012), (x1, y1, z + .012), (x0, y1, z + .012), (x0, y0, z + .012)], .006, "IRON", 5)

    def parcel(x, y, z, turn, long):
        """Rice in a folded banana leaf, tied with a strip."""
        c, sn = math.cos(turn), math.sin(turn)
        shade = r.uniform(.8, 1.25)
        w, h = r.uniform(.034, .042), r.uniform(.017, .022)

        def put(u, v, up):  # u along the parcel, v across it
            return x + u * c - v * sn, y + u * sn + v * c, z + up
        col = (.05 * shade, .085 * shade, .022 * shade)
        old = (.12 * shade, .12 * shade, .035 * shade)

        def skin(u, v):  # a pillow with squared ends, creased along the leaf's ribs
            a = TAU * v
            t = 2 * u - 1
            end = max(0.0, 1 - abs(t) ** 7) ** .5
            sq = (abs(math.cos(a)) ** 4 + abs(math.sin(a)) ** 4) ** -.25
            ridge = 1 + .035 * math.sin(a * 13)
            return put(t * long / 2, w * end * sq * math.cos(a) * ridge, h + h * end * sq * math.sin(a) * ridge)
        m.grid(skin, 10, 26, "GOODS", col)
        for s in (-1, 1):  # the leaf's ends folded over the top, a paler shade
            q = [(s * long * .49, -w * .9, h * 1.2), (s * long * .49, w * .9, h * 1.2), (s * long * r.uniform(.1, .2), r.uniform(-.3, .3) * w, h * 2.18), (s * long * .4, -w * .7, h * 2.1)]
            m.face([put(*p) for p in (q if s > 0 else q[::-1])], "GOODS", old)
        for u in (-long * .22, long * .22):  # tied with strips of the stalk
            m.tube([put(u, -w * 1.04, .002), put(u, -w * 1.02, h * 1.7), put(u, 0, h * 2.12), put(u, w * 1.02, h * 1.7), put(u, w * 1.04, .002)], .0022, "GOODS", 4, (.32, .27, .1))
    tray(.18, 1.08, .13, .42, .84)
    tray(-1.12, -.76, -.4, .06, .84)
    for i in range(18):
        parcel(r.uniform(.26, 1.0), r.uniform(.18, .37), .846 + .028 * (i // 9), r.uniform(-.35, .35), r.uniform(.12, .16))
    for i in range(12):
        parcel(-.94 + r.uniform(-.1, .1), -.34 + .066 * (i % 6) + r.uniform(-.01, .01), .846 + .03 * (i // 6), r.uniform(-.25, .25), r.uniform(.15, .19))
    lathe(m, -.98, .24, .836, [(.09, 0), (.096, .01), (.096, .15), (.102, .155), (.09, .155), (.088, .06), (0, .06)], "IRON", 20)  # pot of ladles
    for i in range(4):
        g = 1.1 + i * 1.3
        m.tube([(-.98 + .03 * math.cos(g), .24 + .03 * math.sin(g), .9), (-.98 + .09 * math.cos(g), .24 + .09 * math.sin(g), 1.13)], .005, "IRON", 5)
    return m


def basket(kind):
    """Woven basket, .5 m, heaped with fruit."""
    r = random.Random({"bananas": 1, "pineapple": 2, "mango": 3}[kind])
    m = Mesh()
    R, H = .27, .34
    for k in range(11):  # weave: rings that go in and out of the ribs
        z = .02 + H * k / 10
        rr = R * (.78 + .22 * k / 10)
        m.tube([((rr + .008 * (-1) ** (q + k)) * math.cos(TAU * q / 28), (rr + .008 * (-1) ** (q + k)) * math.sin(TAU * q / 28), z) for q in range(29)], .015, "WICKER", 5)
    for q in range(28):
        g = TAU * q / 28
        m.tube([(R * .78 * math.cos(g), R * .78 * math.sin(g), 0), (R * math.cos(g), R * math.sin(g), H)], .008, "WICKER", 4)
    m.tube([(R * 1.02 * math.cos(TAU * q / 28), R * 1.02 * math.sin(TAU * q / 28), H + .015) for q in range(29)], .022, "WICKER", 6)
    m.tube([(0, 0, .02), (0, 0, H - .06)], R * .86, "DARK", 16)
    if kind == "bananas":
        for b in range(6):
            g, d = TAU * b / 6 + r.uniform(-.2, .2), .12
            cx, cy, cz = d * math.cos(g), d * math.sin(g), H + .06 + .04 * (b % 2)
            turn = r.uniform(0, TAU)
            for f in range(6):
                a = turn + (f - 2.5) * .2
                pts = [(cx + (.17 * t) * math.cos(a), cy + (.17 * t) * math.sin(a), cz + .07 * math.sin(math.pi * t * .9) - .02 * t) for t in [i / 6 for i in range(7)]]
                m.tube(pts, [.008, .015, .019, .02, .018, .013, .006], "GOODS", 7, r.choice(((.6, .4, .045), (.55, .33, .04), (.42, .4, .06))))
                for end in (pts[0], pts[-1]):  # stalk and tip
                    m.ball(*end, .009, .009, .009, "GOODS", 6, 4, (.06, .04, .015))
    elif kind == "pineapple":
        for b in range(4):
            g = TAU * b / 4 + .3
            cx, cy = (.13 * math.cos(g), .13 * math.sin(g)) if b else (0, 0)
            tx, ty = r.uniform(-.3, .3), r.uniform(-.3, .3)
            for row in range(9):
                for q in range(9):
                    v = row / 8
                    rr = .075 * math.sin(math.pi * (.14 + .75 * v)) ** .6
                    a = TAU * (q + row * .5) / 9
                    h = v * .2
                    m.ball(cx + rr * math.cos(a) + tx * h, cy + rr * math.sin(a) + ty * h, H + .03 + h, .017, .017, .015, "GOODS", 5, 4, (r.uniform(.42, .58), .24, .04))
            for q in range(22):
                a, up = q * 2.4, .4 + q * .045
                l = .13
                bx, by, bz = cx + tx * .21, cy + ty * .21, H + .24
                e = (bx + l * math.cos(a) * math.cos(up), by + l * math.sin(a) * math.cos(up), bz + l * math.sin(up))
                w = (-.012 * math.sin(a), .012 * math.cos(a))
                m.face([(bx - w[0], by - w[1], bz), (bx + w[0], by + w[1], bz), e], "LEAF", (.9, 1.2, .8))
    else:
        for b in range(26):
            g, d = b * 2.4, .23 * math.sqrt((b % 18) / 18)
            z = H + (.02 if b < 18 else .09) + .02 * (1 - d / .23)
            c = r.choice(((.5, .28, .045), (.42, .13, .035), (.2, .26, .05), (.5, .34, .06), (.17, .22, .05)))
            m.ball(d * math.cos(g), d * math.sin(g), z, .058, .044, .04, "GOODS", 14, 10, c)
            m.ball(d * math.cos(g) + .055, d * math.sin(g), z + .008, .007, .007, .007, "GOODS", 5, 4, (.05, .03, .012))
    return m


def ring_pier():
    """Pier of the ringway where people walk: a blunt slab that flares into the deck, 13.8 m high, pipes strapped to its sides.
    Across the road is y."""
    m = Mesh()
    N = 40

    def ring(z, a, b, power=3.2):
        out = []
        for k in range(N):
            g = TAU * k / N
            c, s = math.cos(g), math.sin(g)
            out.append((math.copysign(abs(c) ** (2 / power), c) * a, math.copysign(abs(s) ** (2 / power), s) * b, z))
        return out
    prof = [(0, 1.62, 2.35), (.5, 1.62, 2.35), (.62, 1.5, 2.2), (4, 1.45, 2.1), (8, 1.45, 2.15), (9.6, 1.48, 2.5), (10.8, 1.55, 3.3), (11.8, 1.68, 4.6), (12.6, 1.85, 6.2), (13.3, 2.0, 7.7), (13.8, 2.05, 8.5)]
    fine = []
    for (z0, a0, b0), (z1, a1, b1) in zip(prof, prof[1:]):
        steps = max(1, int((z1 - z0) / .6))
        fine += [(z0 + (z1 - z0) * i / steps, a0 + (a1 - a0) * i / steps, b0 + (b1 - b0) * i / steps) for i in range(steps)]
    fine.append(prof[-1])
    rings = [ring(*q) for q in fine]
    for lo, hi in zip(rings, rings[1:]):
        for k in range(N):
            m.face([lo[k], lo[(k + 1) % N], hi[(k + 1) % N], hi[k]], "PIERCONC", smooth=True)
    r = random.Random(8)
    for side in (-1, 1):  # service pipes up one flank, with straps, boxes and a valve
        for i, (off, rad) in enumerate(((-.62, .13), (-.28, .08), (-.02, .11), (.26, .06), (.5, .09))):
            x = side * (1.5 + rad + .06)
            top = 13.2
            m.tube([(x, off, 0), (x, off, 9.6), (x + side * .1, off, 11.0), (x + side * .4, off * 1.3, top)], rad, "PIPE" if i % 2 else "IRON", 10)
            for z in (1.2, 3.1, 5.0, 6.9, 8.8):
                m.tube([(x, off, z), (x, off, z + .12)], rad * 1.25, "BRONZE", 10)
        for z in (1.25, 3.15, 5.05, 6.95, 8.85):
            m.box(min(side * 1.42, side * 1.62), max(side * 1.42, side * 1.62), -.85, .72, z - .06, z + .1, "IRON")
        bevel_box(m, side * 1.75 - .16, side * 1.75 + .16, .75, 1.3, 1.4, 2.3, "IRON", .02)
        for _ in range(4):
            y0 = r.uniform(-1.6, 1.6)
            m.tube([(side * 1.5, y0, 13), (side * 1.55, y0 + r.uniform(-.2, .2), 9), (side * 1.52, y0 + r.uniform(-.5, .5), r.uniform(2, 7))], .018, "DARK", 4)
    return m


def deck_ribs():
    """Cross beams under 8 m of deck, deep in the middle and shallow at the edge, with a drip-stained fascia. Origin: road surface."""
    m = Mesh()
    B = 8.95
    ys = [-B + 2 * B * i / 24 for i in range(25)]
    depth = lambda y: -1.25 - 1.55 * max(0, 1 - (abs(y) / B) ** 2.2)
    for x in (-3, -1, 1, 3):
        for y0, y1 in zip(ys, ys[1:]):
            q = lambda y, dx, z: (x + dx, y, z)
            z0, z1 = depth(y0), depth(y1)
            m.face([q(y0, -.24, -.9), q(y1, -.24, -.9), q(y1, -.2, z1), q(y0, -.2, z0)][::-1], "PIERCONC")
            m.face([q(y0, .24, -.9), q(y1, .24, -.9), q(y1, .2, z1), q(y0, .2, z0)], "PIERCONC")
            m.face([q(y0, -.2, z0), q(y1, -.2, z1), q(y1, .2, z1), q(y0, .2, z0)], "PIERCONC")
    for s in (-1, 1):
        for (d0, z0), (d1, z1) in zip(((0, -1.32), (.28, -1.32), (.42, -1.1), (.42, .55), (.3, .75), (.05, .75)), ((.28, -1.32), (.42, -1.1), (.42, .55), (.3, .75), (.05, .75), (.05, .2))):
            q = [(-4.15, s * (B + d0), z0), (4.15, s * (B + d0), z0), (4.15, s * (B + d1), z1), (-4.15, s * (B + d1), z1)]
            m.face(q if s > 0 else q[::-1], "PIERCONC")
        m.tube([(-4.15, s * (B - .5), -1.45), (4.15, s * (B - .5), -1.45)], .11, "PIPE", 10)
        m.tube([(-4.15, s * (B - .85), -1.4), (4.15, s * (B - .85), -1.4)], .06, "IRON", 8)
    return m


def cards(n, w, h, mat, seed, lean=0.0):
    r = random.Random(seed)
    m = Mesh()
    for i in range(n):
        a = math.pi * i / n + r.uniform(-.2, .2)
        c, s = math.cos(a), math.sin(a)
        m.face([(-w * c, -w * s, 0), (w * c, w * s, 0), (w * c * 1.5 + lean, w * s * 1.5, h), (-w * c * 1.5 + lean, -w * s * 1.5, h)], mat)
    return m


def mist_bank():
    """A bank of mist 260 m wide and 60 m high that faces the commons, bent a little so it never shows an edge."""
    m = Mesh()
    m.grid(lambda u, v: (260 * (u - .5), 30 * math.sin(math.pi * u), 60 * v), 12, 1, "MISTBANK")
    return m


def light_trail():
    """8 m of head and tail lights drawn out by speed, on the outer lanes of the raised road."""
    m = Mesh()
    r = random.Random(12)
    for i in range(22):
        side = -1 if i % 2 else 1
        y, z, h = side * r.uniform(7.2, 8.4), r.uniform(1.0, 2.7), r.uniform(.02, .055)
        for d in (-1, 1):
            q = [(-4.0, y + .03 * d, z), (4.0, y + .03 * d, z), (4.0, y + .03 * d, z + h), (-4.0, y + .03 * d, z + h)]
            m.face(q if d < 0 else q[::-1], "TRAILWHITE" if i % 5 < 3 else "TRAILRED" if i % 5 == 3 else "TRAILBLUE")
    return m


PIECES = {
    "DX_LightTrail": light_trail,
    "DX_RingPier": ring_pier, "DX_DeckRibs": deck_ribs,
    "DX_LanternPost": lantern_post, "DX_RailRun": rail_run, "DX_PlanterBox": planter_box, "DX_PlanterRing": planter_ring, "DX_TrunkLamps0": lambda: trunk_lamps(0), "DX_TrunkLamps1": lambda: trunk_lamps(1),
    "DX_LightPanel": light_panel, "DX_DeckLantern": deck_lantern, "DX_StringBulb": string_bulb, "DX_WokRange": wok_range, "DX_CageLantern": cage_lantern, "DX_HangingMeat": hanging_meat,
    "DX_BasketBananas": lambda: basket("bananas"), "DX_BasketPineapple": lambda: basket("pineapple"), "DX_BasketMango": lambda: basket("mango"),
    "DX_VentSteam": lambda: cards(3, .55, 3.4, "STEAM", 5, .5), "DX_MistBank": mist_bank,
}
