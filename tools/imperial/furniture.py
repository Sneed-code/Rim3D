"""What stands in the imperial ship's rooms: the command cradle, desks, crew seats, chart table, columns, racks, cloth panels.

Spacer work, no palace: everything has a job, is bolted down, is fed by a cable and can be opened to be mended. All in metres,
standing on z = 0, facing -y. Screens take their picture from the shared sheet of make_screens.py (slot IS_Display).
"""
import math

import ornaments as orn
from islib import TILE, R, S, T, basis
from make_screens import CELLS, place
from mathutils import Vector


def uv_of(name):
    """The corners of a screen picture on the sheet, from the lower left anticlockwise."""
    x, y, n = (1024, 1024, 1024) if name == "table" else (*place(name), 512)
    x0, x1, y0, y1 = (x + 2) / 2048, (x + n - 2) / 2048, 1 - (y + n - 2) / 2048, 1 - (y + 2) / 2048
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def display(k, w, h, name=None, frame="IS_Dark", depth=.035, crop=None):
    """A screen on z = 0, centred, up along y: bezel with cut corners, picture, screws, a status lamp and a row of keys."""
    name = name or k.rng.choice(CELLS)
    c = min(w, h) * .09
    P = [(-w / 2 + c, -h / 2), (w / 2 - c, -h / 2), (w / 2, -h / 2 + c), (w / 2, h / 2 - c), (w / 2 - c, h / 2), (-w / 2 + c, h / 2), (-w / 2, h / 2 - c), (-w / 2, -h / 2 + c)]
    k.prism(P, 0, depth, frame, .008)
    b = min(w, h) * .055
    x, y = w / 2 - b, h / 2 - b
    q = uv_of(name)
    if crop:                                                                            # the middle strip of a picture for a long narrow screen
        a, e = crop
        q = [(q[0][0], q[0][1] + (q[3][1] - q[0][1]) * a), (q[1][0], q[0][1] + (q[3][1] - q[0][1]) * a), (q[1][0], q[0][1] + (q[3][1] - q[0][1]) * e), (q[0][0], q[0][1] + (q[3][1] - q[0][1]) * e)]
    k.add([(-x, -y, depth + .002), (x, -y, depth + .002), (x, y, depth + .002), (-x, y, depth + .002)], [(0, 1, 2, 3)], "IS_Display", .5, uvs=[q])
    k.ring([(-x - .006, -y - .006, depth - .002), (x + .006, -y - .006, depth - .002), (x + .006, y + .006, depth - .002), (-x - .006, y + .006, depth - .002)], .008, .010, "IS_Steel", .003)
    for i in (-1, 1):
        for j in (-1, 1):
            with k.at(T(i * (w / 2 - c * .75), j * (h / 2 - b * .5), depth)):
                k.bolt(.006)
    k.box((w * .36, -h / 2 + b * .45, depth + .001), (.018, .007, .006), "IS_Cyan", 0)


def keys(k, w, h, nx, ny, lit=.10, gap=.22):
    """A bank of small keys on z = 0, centred: caps with cut tops in rows, a few lit, some wide, sunk in a dark tray."""
    k.box((0, 0, .002), (w + .02, h + .02, .012), "IS_Dark", .004, .3)
    dx, dy = w / nx, h / ny
    for j in range(ny):
        i = 0
        while i < nx:
            n = 2 if k.rng.random() < .10 and i < nx - 1 else 1
            r = k.rng.random()
            m = "IS_Lit" if r < lit * .5 else "IS_Cyan" if r < lit else "IS_Red" if r < lit * 1.12 else k.rng.choice(("IS_Grey", "IS_Grey", "IS_White", "IS_Dark", "IS_Steel"))
            a, b = dx * (n - gap) / 2, dy * (1 - gap) / 2
            x, y = -w / 2 + dx * (i + n / 2), -h / 2 + dy * (j + .5)
            t = min(a, b) * .34
            with k.at(T(x, y, .008)):
                k.prism([(-a, -b), (a, -b), (a, b), (-a, b)], 0, .012, m, 0, k.rng.uniform(.4, .6), [(-a + t, -b + t), (a - t, -b + t), (a - t, b - t), (-a + t, b - t)])
            i += n


def label(k, w, h):
    """A thin engraved plate with lines of the empire's writing."""
    with k.at(S(1, 1, .10)):
        orn.nameplate(k, w, h, 1)


def panel(k, x, y, w, h, z=.0, mat="IS_Grey", t=.03):
    """A wall panel on z = 0 round (x, y): a real plate (so it gets seams, runs and chips of its own) with bolts and now and then a fitting."""
    P = [(x - w / 2, y - h / 2, z), (x + w / 2, y - h / 2, z), (x + w / 2, y + h / 2, z), (x - w / 2, y + h / 2, z)]
    k.plate(P, t, mat, .010, .5 + k.rng.uniform(-.08, .06))
    for i in (-1, 1):
        for j in (-1, 1):
            with k.at(T(x + i * (w / 2 - .045), y + j * (h / 2 - .045), z + t)):
                k.bolt(.011)
    q = k.rng.random()
    with k.at(T(x, y, z + t)):
        if q < .22 and h > .4:                                                          # vent
            k.box((0, -h * .1, .004), (w * .6, h * .5, .012), "IS_Dark", .004)
            for i in range(7):
                k.box((0, -h * .1 + (i - 3) * h * .062, .012), (w * .54, h * .030, .014), "IS_Steel", .002, rot=(28, 0, 0))
        elif q < .42 and h > .4:                                                        # box with a conduit up
            k.box((w * .2, 0, .04), (.20, .26, .09), "IS_Dark", .012)
            k.box((w * .2, .05, .088), (.10, .05, .008), "IS_Bronze", .002)
            k.box((w * .2, -.05, .088), (.03, .03, .008), "IS_Cyan", 0)
            k.cyl((w * .2, .12, .03), (w * .2, h / 2, .03), .016, "IS_Steel", 8, ch=0)
        elif q < .60 and h > .4:                                                        # valve wheel on two pipes
            for e in (-.05, .05):
                k.cyl((-w / 2, e * 2.4, .035), (w / 2, e * 2.4, .035), .020, "IS_Steel" if e > 0 else "IS_Bronze", 8, ch=0)
            k.cyl((0, .12, .03), (0, .12, .09), .012, "IS_Steel", 8, ch=0)
            k.tube([(.055 * math.cos(math.tau * i / 16), .12 + .055 * math.sin(math.tau * i / 16), .09) for i in range(17)], .008, "IS_Cloth" if q < .50 else "IS_Dark", 6)
            for i in range(3):
                a = math.tau * i / 3
                k.bar((0, .12, .09), (.052 * math.cos(a), .12 + .052 * math.sin(a), .09), .010, .008, "IS_Steel", 0)
        elif q < .72:
            with k.at(T(0, h * .22, 0)):
                label(k, min(.32, w * .5), min(.07, h * .2))


def knob(k, r=.022, h=.022):
    k.lathe([(r * 1.35, 0), (r * 1.35, .004), (r, .006), (r * .92, h), (r * .7, h + .003), (.001, h + .003)], "IS_Dark", 14, None, .4, False)
    k.box((0, r * .5, h + .004), (.004, r * .9, .003), "IS_White", 0)


def switches(k, w, n):
    """A row of toggle switches under a guard rail."""
    k.box((0, 0, .003), (w, .05, .010), "IS_Steel", .003)
    for i in range(n):
        x = -w / 2 + w * (i + .5) / n
        k.cyl((x, 0, .006), (x, 0, .012), .008, "IS_Bronze", 8, ch=.001)
        k.cyl((x, 0, .010), (x, k.rng.choice((-.012, .012)), .036), .0035, "IS_Steel", 6, r2=.0055, ch=0)
    for s in (-1, 1):
        k.box((s * w / 2, 0, .022), (.006, .05, .044), "IS_Steel", .002)
    k.cyl((-w / 2, .022, .044), (w / 2, .022, .044), .004, "IS_Steel", 6, ch=0)


def sliders(k, w, h, n):
    k.box((0, 0, .003), (w, h, .010), "IS_Grey", .003)
    for i in range(n):
        x = -w / 2 + w * (i + .5) / n
        k.box((x, 0, .0085), (.006, h * .82, .002), "IS_Dark", 0, .15)
        k.box((x, h * k.rng.uniform(-.34, .34), .016), (w / n * .55, .02, .016), k.rng.choice(("IS_White", "IS_Bronze", "IS_White")), .003)


def slate(k):
    """A hand-held slate somebody left lying."""
    k.box((0, 0, .006), (.17, .24, .012), "IS_Dark", .004)
    q = uv_of(k.rng.choice(("log", "waves", "ship")))
    k.add([(-.075, -.108, .0128), (.075, -.108, .0128), (.075, .108, .0128), (-.075, .108, .0128)], [(0, 1, 2, 3)], "IS_Display", .4, uvs=[q])


def cup(k):
    k.lathe([(.030, 0), (.036, .004), (.040, .09), (.037, .09), (.034, .012), (.001, .010)], "IS_Steel", 16, None, .55, False)
    k.tube([(.038, 0, .075), (.062, 0, .068), (.064, 0, .035), (.037, 0, .024)], .005, "IS_Steel", 6)
    k.lathe([(.0365, .072), (.001, .072)], "IS_Leather", 14, None, .15, False)


def loft(k, rows, mat, tone=None, close=False, caps=False):
    """A skin over rows of points (each row the same number); normals by the order: row direction x along the row."""
    n = len(rows[0])
    V = [p for r in rows for p in r]
    m = n if close else n - 1
    F = [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for j in range(len(rows) - 1) for i in range(m)]
    if caps:
        F += [tuple(range(n))[::-1], tuple((len(rows) - 1) * n + i for i in range(n))]
    # the sheet runs on over the whole skin, so its weave or grain has no jumps from face to face: measured along the middle row and edge
    s, a, b = k.fine / TILE.get(mat, 6.0), [0.0], [0.0]
    mid = rows[len(rows) // 2]
    for i in range(m):
        a.append(a[-1] + (Vector(mid[(i + 1) % n]) - Vector(mid[i])).length * s)
    for q, r in zip(rows, rows[1:]):
        b.append(b[-1] + max((Vector(q[i]) - Vector(r[i])).length for i in (0, n // 2, n - 1)) * s)
    ou, ov = k.own.random(), k.own.random()
    uvs = [[(ou + a[i], ov + b[j]), (ou + a[i + 1], ov + b[j]), (ou + a[i + 1], ov + b[j + 1]), (ou + a[i], ov + b[j + 1])] for j in range(len(rows) - 1) for i in range(m)]
    k.add(V, F, mat, tone, None, True, uvs=uvs + [None] * (len(F) - len(uvs)))


def pad(k, at, u0, u1, v0, v1, mat, puff=.045, nu=6, nv=12, tone=None, seam=.006):
    """A stuffed cushion on a skin: at(u, v, out) gives the skin; the cushion bulges by `puff` and is drawn in at its rim by piping."""
    def bulge(a):
        return (1 - abs(2 * a - 1) ** 3.2) ** .5
    rows = []
    for i in range(nu + 1):
        a = i / nu
        rows.append([at(u0 + (u1 - u0) * a, v0 + (v1 - v0) * j / nv, seam + puff * bulge(a) * bulge(j / nv)) for j in range(nv + 1)])
    loft(k, rows, mat, tone)
    rim = [at(u0, v0 + (v1 - v0) * j / nv, seam) for j in range(nv + 1)] + [at(u0 + (u1 - u0) * i / nu, v1, seam) for i in range(1, nu + 1)] + \
          [at(u1, v1 - (v1 - v0) * j / nv, seam) for j in range(1, nv + 1)] + [at(u1 - (u1 - u0) * i / nu, v0, seam) for i in range(1, nu + 1)]
    k.tube(rim, .0055, "IS_Dark", 5, .25)


def curve(P, t):
    """Smooth way through the points (Catmull-Rom), t 0 to 1."""
    P = [Vector(p) for p in P]
    n = len(P) - 1
    x = min(max(t, 0), 1) * n
    i = min(int(x), n - 1)
    f = x - i
    a, b, c, d = P[max(i - 1, 0)], P[i], P[i + 1], P[min(i + 2, n)]
    return .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3)


def shell(path, half, wing, name=None):
    """A seat skin: `path` (y, z) from the knees to the head, `half` its half width and `wing` how far its sides come forward, each a list over the path."""
    P = [(0, y, z) for y, z in path]
    along = lambda L, u: curve([(v, 0, 0) for v in L], u).x                             # noqa: E731

    def at(u, v, out=0.0):
        """u 0 knees to 1 head, v -1 to 1 across, out towards whoever sits there."""
        p, d = curve(P, u), (curve(P, min(1, u + .02)) - curve(P, max(0, u - .02))).normalized()
        n = Vector((0, d.z, -d.y))                                                      # out of the seat: up in the pan, forward (-y) in the back
        n = -n if n.y > 0 or (abs(n.y) < .3 and n.z < 0) else n
        w, g = along(half, u), along(wing, u)
        lift = g * abs(v) ** 2.6
        slope = 2.6 * g * abs(v) ** 1.6 / max(w, .01)
        x = Vector((math.copysign(1, v) if v else 1, 0, 0))
        m = (n - x * slope).normalized()
        return p + Vector((w * v, 0, 0)) + n * lift + m * out
    return at


def hull_shell(k, at, mat, thick=.035, nu=26, nv=16, u0=0.0, u1=1.0, rim="IS_Bronze"):
    """The hard shell behind the cushions: inner skin, outer skin, metal rim all round."""
    U, W = [u0 + (u1 - u0) * i / nu for i in range(nu + 1)], [-1 + 2 * j / nv for j in range(nv + 1)]
    loft(k, [[at(u, v, 0) for v in W] for u in U], "IS_Dark", .3)
    loft(k, [[at(u, v, -thick) for v in W[::-1]] for u in U], mat, .55)
    edge = [at(u0, v, -thick / 2) for v in W] + [at(u, 1, -thick / 2) for u in U[1:]] + [at(u1, v, -thick / 2) for v in W[::-1][1:]] + [at(u, -1, -thick / 2) for u in U[::-1][1:]]
    k.tube(edge, thick * .55, rim, 8, .4)
    for i in range(7):                                                                  # its back: shields with open joints between them, bolts at their corners
        a, b = u0 + (u1 - u0) * (.02 + i * .137), u0 + (u1 - u0) * (.02 + (i + 1) * .137 - .012)
        for v0, v1 in ((-.93, -.40), (-.36, .36), (.40, .93)):
            mid = v0 > -.4 and v0 < .3
            o = -thick - (.020 if mid else .012)
            m = ("IS_Dark" if i % 2 else "IS_Grey") if mid else mat
            u_, v_ = [a + (b - a) * q / 3 for q in range(4)], [v1 + (v0 - v1) * q / 5 for q in range(6)]
            tone = .5 + k.rng.uniform(-.07, .07)
            loft(k, [[at(u, v, o) for v in v_] for u in u_], m, tone)
            rim_ = [(u_[0], v) for v in v_] + [(u, v0) for u in u_[1:]] + [(u_[-1], v) for v in v_[::-1][1:]] + [(u, v1) for u in u_[::-1][1:]]
            loft(k, [[at(u, v, -thick + .004) for u, v in rim_], [at(u, v, o) for u, v in rim_]], m, tone - .08)
            for u, v in ((a + .012, v0 + .06), (a + .012, v1 - .06), (b - .012, v0 + .06), (b - .012, v1 - .06)):
                n = at(u, v, -.3) - at(u, v, 0)
                with k.at(basis(at(u, v, o), n)):
                    k.bolt(.007)


def hose(k, P, r, mat="IS_Dark", seg=8, n=14, rings=0):
    Q = [curve(P, i / n) for i in range(n + 1)]
    k.tube(Q, r, mat, seg)
    for i in range(rings):
        t = (i + .5) / rings
        a, b = curve(P, t - .008), curve(P, t + .008)
        k.cyl(a, b, r * 1.28, "IS_Steel", seg, ch=.002)


def piston(k, a, b, r=.028):
    a, b = Vector(a), Vector(b)
    m = a.lerp(b, .56)
    k.cyl(a, m, r, "IS_Dark", 12, ch=.004)
    k.cyl(m, a.lerp(b, .60), r * 1.18, "IS_Bronze", 12, ch=.003)
    k.cyl(m, b, r * .55, "IS_Steel", 10, ch=0)
    for p in (a, b):
        k.ball(p, r * 1.15, "IS_Steel", 10)


def cradle(k):
    """The command cradle. No chair stands here: a jointed spine grows out of the deck, arches over and carries a reclining shell in
    the air. The ring behind the head is the mind link, open at the foot like the empire's star ring, with probes pointing in.
    Whoever lies in it is the ship's; three metres high, the seat 0.75 above its platform."""
    # platform: three low rings with a lit gap, wedge-shaped plates, a service hatch, cable ducts in
    k.lathe([(2.02, 0), (2.02, .05), (1.94, .07), (1.94, .10)], "IS_Dark", 48, None, .35, False)
    k.lathe([(1.90, .055), (1.90, .095)], "IS_Cyan", 48, None, .5, False)
    k.lathe([(1.90, .095), (2.10, .10), (2.12, .125), (2.10, .16), (1.98, .175), (1.94, .165)], "IS_Bronze", 48, None, .5, False)
    k.lathe([(1.95, .150), (.01, .150)], "IS_Dark", 48, None, .25, False)
    n = 12
    for i in range(n):
        for r0, r1, m, t in ((1.34, 1.92, "IS_Floor", .03), (.62, 1.31, "IS_Deck" if i % 3 else "IS_Floor", .022)):
            g = .012
            P = []
            for r, way in ((r1, 1), (r0, -1)):
                a0, a1 = math.tau * i / n + g / r, math.tau * (i + 1) / n - g / r
                P += [(r * math.cos(a0 + (a1 - a0) * j / 4), r * math.sin(a0 + (a1 - a0) * j / 4)) for j in range(5)][::way]
            k.prism(P, .150, .150 + t, m, .007, .5 + k.rng.uniform(-.07, .07))
        a = math.tau * (i + .5) / n
        k.box((1.62 * math.cos(a), 1.62 * math.sin(a), .184), (.10, .02, .006), "IS_Cyan" if i % 2 else "IS_Steel", 0, rot=(0, 0, math.degrees(a)))
        for q in (-.17, .17):
            for r in (1.42, 1.84):
                with k.at(T(r * math.cos(a + q), r * math.sin(a + q), .18)):
                    k.bolt(.014)
    # root of the spine: a heavy foot behind the seat
    with k.at(T(0, 1.02, .16)):
        k.solid([(x * a, y, z) for x in (-1, 1) for a, y, z in ((.42, -.36, 0), (.42, .56, 0), (.34, -.26, .20), (.34, .50, .24), (.20, -.06, .44), (.20, .44, .48))], "IS_Dark", .03)
        for s in (-1, 1):
            k.solid([(s * a, y, z) for a, y, z in ((.44, -.30, .02), (.44, .50, .02), (.37, -.22, .20), (.37, .46, .22), (.47, -.28, .02), (.47, .48, .02), (.40, -.2, .20), (.40, .44, .22))], "IS_White", .01, .55)
            for y in (-.2, .05, .3):
                k.cyl((s * .47, y, .06), (s * .50, y, .055), .022, "IS_Steel", 6, ch=.004)
            for i in range(5):
                k.box((s * .43, -.12 + i * .08, .15), (.05, .03, .06), "IS_Dark", .004)
    # the spine: vertebrae along a curve, each a dark core with a white shield on its back and gold at its lips
    way = [(0, 1.34, .42), (0, 1.52, .95), (0, 1.46, 1.55), (0, 1.18, 2.12), (0, .74, 2.50), (0, .26, 2.62)]
    n = 13
    for i in range(n):
        t = (i + .5) / n
        p, d = curve(way, t), (curve(way, t + .03) - curve(way, t - .03)).normalized()
        L = (curve(way, (i + 1) / n) - curve(way, i / n)).length
        g = 1 - .56 * t
        with k.at(basis(p, d, (0, 1, 0))):                                              # z along the spine, y out of its back, x across
            k.prism([(-.15 * g, -.13 * g), (.15 * g, -.13 * g), (.19 * g, 0), (.13 * g, .13 * g), (-.13 * g, .13 * g), (-.19 * g, 0)], -L * .43, L * .43, "IS_Dark", .012, .4)
            k.prism([(-.10 * g, -.1 * g), (.10 * g, -.1 * g), (.10 * g, .1 * g), (-.10 * g, .1 * g)], L * .40, L * .62, "IS_Steel", .006)
            k.solid([(x * a * g, y * g, z * L) for x in (-1, 1) for a, y, z in ((.21, .03, -.36), (.21, .03, .30), (.10, .19, -.40), (.10, .19, .44), (.15, .11, -.40), (.15, .11, .42), (.19, .02, -.34), (.10, .14, .40))], "IS_White", .012, .5 + k.rng.uniform(-.06, .06))
            k.box((0, .195 * g, L * .0), (.07 * g, .022, L * .66), "IS_Bronze", .006)
            k.box((0, .208 * g, L * .0), (.022, .008, L * .44), "IS_Cyan", 0)
            for s in (-1, 1):
                k.box((s * .198 * g, .0, 0), (.026, .10 * g, L * .52), "IS_Bronze", .006)
                k.cyl((s * .21 * g, 0, -.02), (s * .21 * g, 0, .02), .03 * g, "IS_Steel", 10, ch=.004)
                with k.at(T(s * .1 * g, .165 * g, L * .28)):
                    k.bolt(.009)
    for s in (-1, 1):                                                                   # muscles: rods and hoses either side of it
        for a, b in ((.02, .27), (.30, .52), (.55, .78)):
            p, q = curve(way, a), curve(way, b)
            piston(k, p + Vector((s * .22, -.10, 0)) * (1 - a * .4), q + Vector((s * .20, -.10, 0)) * (1 - b * .45), .030 * (1.1 - b * .5))
        hose(k, [curve(way, t) + Vector((s * (.16 - .07 * t), -.17 + .06 * t, -.05 * t)) for t in (0, .2, .4, .6, .8, .97)], .021, "IS_Dark", 8, 22, 9)
        hose(k, [curve(way, t) + Vector((s * (.08 - .03 * t), -.20 + .06 * t, -.07 * t)) for t in (0, .2, .4, .6, .8, .95)], .013, "IS_Bronze", 6, 22)
        hose(k, [(s * .30, 1.55, .36), (s * .46, 1.74, .22), (s * .62, 1.90, .05), (s * .70, 2.30, .02), (s * .66, 2.85, .02)], .035, "IS_Dark", 8, 14, 7)
        hose(k, [(s * .22, 1.58, .40), (s * .30, 1.85, .20), (s * .40, 2.05, .04), (s * .48, 2.5, .02), (s * .46, 2.85, .02)], .022, "IS_Dark", 8, 14)
    # the reclining shell
    at = shell([(-.86, .78), (-.60, .88), (-.18, .80), (.18, .86), (.40, 1.16), (.52, 1.52), (.60, 1.86), (.63, 2.08)],
               [.24, .30, .33, .36, .38, .39, .25, .17], [.03, .07, .13, .17, .15, .16, .08, .03])
    hull_shell(k, at, "IS_White", .04, 34, 18)
    for u0, u1, v, m, p_ in ((.03, .15, .80, "IS_Leather", .035), (.165, .275, .82, "IS_Leather", .04), (.29, .395, .82, "IS_Leather", .04), (.41, .505, .74, "IS_Leather", .04),
                            (.52, .60, .68, "IS_Leather", .04), (.615, .695, .68, "IS_Leather", .04), (.71, .785, .68, "IS_Leather", .04)):
        pad(k, at, u0, u1, -v * .52, v * .52, m, p_, 6, 10)
        for s in (-1, 1):
            a, b = sorted((s * v * .56, s * v * 1.12))
            pad(k, at, u0, u1, max(a, -.93), min(b, .93), "IS_LeatherRed", p_ * .8, 6, 6)
    pad(k, at, .84, .95, -.72, .72, "IS_LeatherRed", .06, 7, 12)
    for u in (.12, .24, .36):                                                           # hard ribs under the seat, seen from the front and side
        a, b, c = at(u, -.86, -.05), at(u, 0, -.085), at(u, .86, -.05)
        k.tube([curve([a, at(u, -.45, -.075), b, at(u, .45, -.075), c], i / 12) for i in range(13)], .017, "IS_Bronze", 8)
    for v in (-.5, .5):                                                                 # and two long runners
        k.tube([at(i / 20, v, -.075) for i in range(1, 17)], .02, "IS_Dark", 8)
    # carried by the spine: a yoke under the hips and one at the shoulders
    for u, t, w, r in ((.50, .16, .26, .045), (.72, .40, .27, .040)):
        j = curve(way, t) + Vector((0, -.10, 0))
        for s in (-1, 1):
            e = at(u, s * .62, -.06)
            m = (e + j) / 2 + Vector((s * .06, .05, -.05))
            pts = [e, m, j + Vector((s * w * .45, 0, 0))]
            k.tube([curve(pts, i / 10) for i in range(11)], [r * (1.15 - .3 * math.sin(math.pi * i / 10)) for i in range(11)], "IS_White", 10, .5)
            for p in (pts[0], pts[2]):
                k.ball(p, r * 1.35, "IS_Bronze", 12)
            piston(k, e + Vector((0, .02, -.10)), j + Vector((s * w * .4, .02, -.16)), .022)
    # foot plate, folded out from under the knees
    for s in (-1, 1):
        k.bar((s * .17, -.82, .74), (s * .15, -1.10, .36), .035, .05, "IS_Steel", .008, (0, 1, 0))
        k.box((s * .115, -1.17, .325), (.19, .30, .03), "IS_Deck", .008, rot=(-16, 0, 0))
        k.box((s * .115, -1.03, .375), (.19, .02, .06), "IS_Bronze", .006, rot=(-16, 0, 0))
    k.cyl((-.21, -.84, .73), (.21, -.84, .73), .026, "IS_Bronze", 12, ch=.004)
    # arms: padded troughs with a control grip and a small tilted screen, each on its own bent strut
    for s in (-1, 1):
        with k.at(S(s, 1, 1)):
            root = at(.47, .97, -.03)
            k.tube([curve([root, (.50, .22, .98), (.545, .06, 1.02)], i / 8) for i in range(9)], [.038 - .001 * i for i in range(9)], "IS_White", 10, .5)
            k.ball(root, .05, "IS_Bronze", 12)
            with k.at(T(.565, -.12, 1.06) @ R(-6, 0, -3)):                             # x across, -y forward
                k.solid([(x * a, y, z) for x in (-1, 1) for a, y, z in ((.055, .28, -.05), (.075, .28, .0), (.085, -.12, .0), (.06, -.12, -.06), (.105, -.24, .0), (.105, -.46, -.01), (.07, -.24, -.07), (.07, -.44, -.06), (.05, -.50, -.03))], "IS_White", .012, .55)
                k.box((0, .08, .006), (.115, .36, .02), "IS_Dark", .008)
                arm = lambda u, v, o: Vector((.052 * v, .25 - .34 * u, .014 + o))       # noqa: E731
                pad(k, arm, 0, .48, -1, 1, "IS_Leather", .024, 6, 8)
                pad(k, arm, .52, 1, -1, 1, "IS_Leather", .024, 6, 8)
                k.ring([(-.1, -.47, .002), (.1, -.47, .002), (.1, -.13, .002), (-.1, -.13, .002)], .012, .012, "IS_Gold", .004)
                with k.at(T(-.02, -.21, .006)):
                    keys(k, .13, .09, 6, 4, .3)
                with k.at(T(-.045, -.33, .006)):
                    k.lathe([(.05, 0), (.052, .012), (.044, .02), (.036, .012), (.001, .008)], "IS_Bronze", 20, None, .5, False)
                    k.ball((0, 0, .022), .030, "IS_Glass", 16)
                with k.at(T(.055, -.33, .004)):                                         # the grip, shaped for a hand
                    k.lathe([(.026, 0), (.024, .012), (.014, .02), (.014, .04), (.021, .06), (.022, .085), (.019, .11), (.024, .125), (.020, .145), (.001, .15)], "IS_Dark", 14, R(10, 0, 0), .35, False)
                    k.box((0, -.022, .13), (.012, .012, .02), "IS_Red", .003, rot=(10, 0, 0))
                with k.at(T(0, -.425, .004)):
                    switches(k, .16, 6)
            # screen on a two-joint arm
            a, b, c = Vector((.66, -.02, .98)), Vector((.90, -.34, 1.12)), Vector((.80, -.72, 1.26))
            for p, q in ((a, b), (b, c)):
                k.bar(p, q, .028, .042, "IS_Dark", .008)
                k.bar(p.lerp(q, .15) + Vector((0, 0, .024)), p.lerp(q, .85) + Vector((0, 0, .024)), .014, .01, "IS_Bronze", .002)
            for p in (a, b, c):
                k.cyl(p - Vector((0, 0, .035)), p + Vector((0, 0, .035)), .03, "IS_Steel", 14, ch=.005)
            k.bar((.55, .02, .98), a, .035, .04, "IS_Steel", .008)
            look = (Vector((.0, .5, 1.75)) - c).normalized()
            with k.at(basis(c + look * .03, look) @ S(s, 1, 1)):
                display(k, .40, .27, "radar" if s > 0 else "orbit")
                k.box((0, 0, -.018), (.30, .19, .036), "IS_White", .012)
                k.box((0, 0, -.042), (.12, .10, .03), "IS_Bronze", .008)
                for i in range(6):
                    k.box((-.10 + i * .04, .065, -.038), (.018, .035, .008), "IS_Dark", 0)
    # the mind link: an open ring round the head, probes pointing in, hung from the end of the spine
    mid, face = Vector((0, .47, 2.10)), Vector((0, -1, -.16))
    with k.at(basis(mid, face)):
        a0, a1 = math.radians(-90 + 40), math.radians(270 - 40)
        big = [(.545, -.035), (.560, -.01), (.555, .035), (.505, .05), (.470, .035), (.465, -.02), (.49, -.04)]
        k.lathe([*big, big[0]], "IS_White", 60, None, .52, False, a0, a1)
        for r, z, q, m in ((.562, .012, .011, "IS_Gold"), (.468, .012, .010, "IS_Gold"), (.512, .052, .006, "IS_Cyan"), (.520, -.055, .020, "IS_Dark")):
            k.tube([(r * math.cos(a0 + (a1 - a0) * i / 56), r * math.sin(a0 + (a1 - a0) * i / 56), z) for i in range(57)], q, m, 8)
        for a in (a0, a1):                                                              # its two ends: capped, with a bolt
            with k.at(R(0, 0, math.degrees(a)) @ T(.513, 0, .005)):
                k.box((0, 0, 0), (.13, .05, .12), "IS_Bronze", .014)
                k.box((0, 0, .066), (.05, .025, .012), "IS_Cyan", 0)
        for i in range(11):
            a = math.radians(-18 + 21.6 * i)
            with k.at(R(0, 0, math.degrees(a)) @ T(.513, 0, 0)):                         # x points out of the ring
                k.solid([(x, y, z) for y in (-.034, .034) for x, z in ((-.066, -.045), (.062, -.045), (.062, .058), (-.035, .068), (-.066, .04))], "IS_Dark", .008, .4)
                k.box((.066, 0, .0), (.012, .045, .07), "IS_Bronze", .004)
                k.cyl((-.05, 0, .01), (-.13, 0, .022), .016, "IS_Steel", 10, r2=.011, ch=.002)
                k.cyl((-.13, 0, .022), (-.20 if i % 2 else -.235, 0, .032), .006, "IS_Bronze", 8, r2=.0025, ch=0)
                k.ball((-.13, 0, .022), .0125, "IS_Cyan", 8)
                for q in (-.022, .022):
                    with k.at(T(.03, q, .064)):
                        k.bolt(.006)
        for i in range(10):                                                             # wires from block to block, sagging behind the ring
            a, b = math.radians(-18 + 21.6 * i), math.radians(3.6 + 21.6 * i)
            hose(k, [((.545 + .03 * math.sin(math.pi * j / 4)) * math.cos(a + (b - a) * j / 4), (.545 + .03 * math.sin(math.pi * j / 4)) * math.sin(a + (b - a) * j / 4), -.045 - .02 * math.sin(math.pi * j / 4)) for j in range(5)], .007, "IS_Dark", 5, 8)
    e = curve(way, .985)
    up = basis(mid, face)
    top = up @ Vector((0, .53, -.03))
    k.solid([(x * a, y, z) for x in (-1, 1) for a, y, z in ((.09, e.y + .10, e.z + .07), (.09, e.y + .10, e.z - .09), (.05, e.y - .12, e.z + .02), (.05, e.y - .12, e.z - .08))], "IS_White", .014)
    for s in (-1, 1):
        k.bar((s * .06, e.y, e.z - .05), top + Vector((s * .10, 0, 0)), .035, .05, "IS_Steel", .008)
        hose(k, [(s * .05, e.y + .12, e.z - .08), (s * .16, e.y + .22, e.z - .20), up @ Vector((s * .36, .42, -.10))], .015, "IS_Dark", 8, 10, 4)
    with k.at(basis((0, 1.02 - .345, .30), (0, -1, .5))):                                # the star, small, on the foot
        orn.orbit_star(k, .085, .2, tris=2500)


def desk(k, w=1.7, shows=("coast", "log"), hood=True):
    """Crew desk, the person at -y: legs with room for knees, a slanted board of keys, two pictures under a hood, works behind."""
    # two end frames, white shields bolted on their outsides
    for s in (-1, 1):
        x = s * (w / 2 - .035)
        k.solid([(x + e * .035, y, z) for e in (-1, 1) for y, z in ((-.02, 0), (.60, 0), (-.16, .80), (-.12, .88), (.60, 1.24), (.44, 1.30), (.06, .14))], "IS_Dark", .012, .4)
        o = s * (w / 2)
        k.solid([(o + s * e, y, z) for e in (0, .018) for y, z in ((.09, .08), (.57, .08), (-.125, .77), (-.095, .85), (.57, 1.19), (.45, 1.235), (.11, .17))], "IS_White", .006, .5)
        k.solid([(o + s * e, y, z) for e in (.018, .030) for y, z in ((.18, .18), (.48, .18), (.12, .46), (.48, .46))], "IS_Grey", .005, .45)
        for i in range(5):
            k.box((o + s * .031, .32, .235 + i * .045), (.010, .24, .018), "IS_Dark", .002)
        k.box((o + s * .024, .30, .62), (.012, .30, .045), "IS_Bronze", .004)
        k.box((o + s * .028, .46, .80), (.012, .05, .05), "IS_Cyan" if s > 0 else "IS_Lit", .002)
        k.bar((o + s * .022, -.06, .835), (o + s * .022, .42, 1.19), .012, .022, "IS_Bronze", .003)
        for y, z in ((.13, .13), (.53, .13), (.53, 1.13), (-.06, .77), (.02, .62)):
            with k.at(basis((o + s * .018, y, z), (s, 0, 0))):
                k.bolt(.011)
        k.box((x, .28, .02), (.13, .74, .04), "IS_Steel", .01)
    k.box((0, .50, .40), (w - .14, .10, .62), "IS_Grey", .02)                             # back of the knee room
    for i in range(3):
        k.box((-w * .28 + i * w * .28, .445, .44), (w * .22, .02, .34), "IS_Dark", .008)
        k.box((-w * .28 + i * w * .28 + w * .07, .432, .56), (.05, .012, .016), "IS_Steel", .003)
    k.cyl((-w / 2 + .07, .16, .17), (w / 2 - .07, .16, .17), .020, "IS_Steel", 10, ch=.003)  # foot rail, rubbed bright
    # the board: lower part with keys, upper part with the pictures
    lo0, lo1, hi1 = Vector((0, -.16, .855)), Vector((0, .20, .955)), Vector((0, .47, 1.27))
    d = (lo1 - lo0).normalized()
    L = (lo1 - lo0).length
    with k.at(basis((lo0 + lo1) / 2, Vector((0, -d.z, d.y)), d)):
        k.box((0, 0, -.02), (w - .06, L + .02, .055), "IS_Grey", .010, .5)
        k.box((0, -L / 2 - .012, -.012), (w - .02, .05, .06), "IS_Leather", .02)           # padded front edge for the wrists
        k.box((0, L / 2 - .012, .012), (w - .10, .010, .008), "IS_Cyan", 0)
        x = -w * .30
        for i, u in enumerate((-.31, 0, .31)):
            with k.at(T(w * u, -.03, .008)):
                keys(k, w * .25, .15, 13 if i != 1 else 11, 6)
        with k.at(T(-w * .31, .10, .008)):
            switches(k, w * .22, 8)
        for i in range(5):
            with k.at(T(-w * .11 + i * w * .055, .10, .008)):
                knob(k, .015)
        with k.at(T(w * .31, .105, .008)):
            sliders(k, w * .22, .075, 7)
        for s in (-1, 1):
            k.box((s * w * .155, .02, .009), (.006, L * .8, .006), "IS_Bronze", 0)
    d = (hi1 - lo1).normalized()
    L = (hi1 - lo1).length
    with k.at(basis((lo1 + hi1) / 2, Vector((0, -d.z, d.y)), d)):
        k.box((0, 0, -.03), (w - .06, L + .01, .05), "IS_Dark", .010, .35)
        n = len(shows)
        for i, q in enumerate(shows):
            with k.at(T((i - (n - 1) / 2) * (w - .10) / n, 0, -.004)):
                display(k, (w - .16) / n, L - .05, q, crop=(.06, .06 + .9 * min(1, (L - .05) * n / (w - .16) * 1.25)))
    # hood, lamp under it, hand rail
    if hood:
        k.solid([(x * (w / 2 - .01), y, z) for x in (-1, 1) for y, z in ((.28, 1.335), (.30, 1.31), (.62, 1.27), (.62, 1.33), (.34, 1.37))], "IS_White", .008, .52)
        k.box((0, .46, 1.362), (w - .3, .09, .012), "IS_Dark", .004)
        k.box((0, .315, 1.312), (w * .72, .02, .012), "IS_Lit", 0, .7)
        k.box((0, .272, 1.340), (w - .02, .014, .020), "IS_Gold", .004)
        for i in range(4):
            k.box((-w * .36 + i * w * .24, .52, 1.345), (w * .15, .07, .03), "IS_Grey", .006)
    else:                                                                               # a low lid: whoever stands behind can look over it
        k.solid([(x * (w / 2 - .01), y, z) for x in (-1, 1) for y, z in ((.44, 1.265), (.46, 1.24), (.62, 1.20), (.62, 1.262), (.48, 1.295))], "IS_White", .006, .52)
        k.box((0, .545, 1.284), (w - .3, .05, .010), "IS_Dark", .003, rot=(-13, 0, 0))
    for s in (-1, 1):
        k.bar((s * (w / 2 + .01), -.10, .80), (s * (w / 2 + .01), -.22, .84), .02, .03, "IS_Steel", .004)
    k.cyl((-w / 2 - .02, -.22, .84), (w / 2 + .02, -.22, .84), .014, "IS_Bronze", 10, ch=.003)
    # behind: open works, seen from the front row's other side
    k.box((0, .585, .66), (w - .10, .05, 1.10), "IS_Dark", .012, .35)
    m = max(2, round(w / .55))
    for i in range(m):
        x, g = (i - (m - 1) / 2) * (w - .16) / m, (w - .16) / m - .03
        k.box((x, .618, .84), (g, .03, .52), k.rng.choice(("IS_Grey", "IS_White", "IS_Grey")), .008)
        k.box((x, .618, .30), (g, .03, .42), "IS_Grey", .008, .42)
        for j in range(6):
            k.box((x, .636, .16 + j * .05), (g * .7, .012, .020), "IS_Dark", .002)
        r = k.rng.randrange(3)
        if r == 0:
            with k.at(basis((x, .634, .92), (0, 1, 0))):
                label(k, g * .6, .07)
        elif r == 1:
            k.box((x, .637, .88), (g * .5, .014, .16), "IS_Dark", .004)
            for j in range(4):
                k.cyl((x - g * .18 + j * g * .12, .640, .88), (x - g * .18 + j * g * .12, .655, .88), .014, "IS_Steel", 10, ch=.003)
        else:
            k.box((x + g * .3, .642, .76), (.02, .02, .14), "IS_Steel", .005)
        for e in (-1, 1):
            for z in (.62, 1.06):
                with k.at(basis((x + e * (g / 2 - .025), .634, z), (0, 1, 0))):
                    k.bolt(.009)
    for s in (-1, 1):
        hose(k, [(s * w * .22, .63, .50), (s * w * .24, .71, .30), (s * w * .28, .72, .06), (s * w * .20, .86, .02)], .020, "IS_Dark", 7, 10, 5)
    if hood and k.rng.random() < .6:
        with k.at(T(k.rng.uniform(-.3, .3) * w, .43, 1.366) @ R(0, 0, k.rng.uniform(-30, 30))):
            slate(k)
    if hood and k.rng.random() < .6:
        with k.at(T(k.rng.choice((-.42, .42)) * w, .44, 1.37) @ R(0, 0, k.rng.uniform(0, 360))):
            cup(k)


def crew_seat(k):
    """Crew seat on a floor rail: shell, ribbed cushions, neck roll, straps, arm pads."""
    for s in (-1, 1):
        k.box((s * .16, .02, .018), (.05, .80, .036), "IS_Steel", .006)
        k.box((s * .16, .02, .038), (.018, .74, .008), "IS_Dark", 0)
    k.solid([(x * a, y * b, z) for x in (-1, 1) for y in (-1, 1) for a, b, z in ((.25, .24, .04), (.25, .24, .08), (.12, .12, .15))], "IS_Dark", .012)
    k.cyl((0, 0, .13), (0, 0, .30), .062, "IS_Steel", 16, ch=.004)
    k.cyl((0, 0, .25), (0, 0, .40), .085, "IS_Dark", 16, r2=.11, ch=.006)
    k.lathe([(.088, .28), (.094, .285), (.094, .30), (.088, .305)], "IS_Bronze", 18, None, .5, False)
    k.bar((.10, 0, .36), (.27, -.10, .35), .018, .012, "IS_Steel", .003)
    at = shell([(-.30, .47), (-.18, .50), (.06, .47), (.22, .55), (.31, .82), (.36, 1.10), (.40, 1.34)], [.22, .25, .26, .26, .25, .23, .14], [.02, .05, .07, .08, .09, .07, .03])
    hull_shell(k, at, "IS_Grey", .028, 22, 12, rim="IS_Steel")
    for u0, u1, m in ((.03, .13, "IS_Leather"), (.145, .245, "IS_Leather"), (.26, .355, "IS_Leather"), (.45, .53, "IS_Leather"), (.545, .625, "IS_Leather"), (.64, .72, "IS_Leather"), (.735, .81, "IS_Leather")):
        pad(k, at, u0, u1, -.62, .62, m, .034, 5, 10)
        for s in (-1, 1):
            a, b = sorted((s * .66, s * .92))
            pad(k, at, u0, u1, a, b, "IS_LeatherRed", .024, 5, 4)
    pad(k, at, .87, .97, -.8, .8, "IS_LeatherRed", .045, 6, 10)
    for s in (-1, 1):                                                                   # straps hanging loose
        P = [at(.80, s * .30, .05), at(.68, s * .32, .058), at(.55, s * .36, .058), at(.44, s * .42, .056), at(.36, s * .50, .06), at(.26, s * .62, .052)]
        k.tube([curve(P, i / 16) for i in range(17)], .021, "IS_Cloth", 6, .35, True, .16, (0, -1, .5))
        k.box(P[3], (.05, .02, .06), "IS_Steel", .005)
        j = at(.42, s * .95, -.02)
        k.bar(j, (s * .325, .10, .70), .03, .045, "IS_Dark", .008)
        k.solid([(s * .325 + x * .038, y, z) for x in (-1, 1) for y, z in ((.17, .70), (.17, .725), (-.20, .69), (-.22, .72), (-.14, .665))], "IS_Grey", .006)
        arm = lambda u, v, o, s=s: Vector((s * .325 + .034 * v, .16 - .24 * u, .727 - .004 * u + o))  # noqa: E731
        pad(k, arm, 0, 1, -1, 1, "IS_Leather", .02, 6, 6)
        k.box((s * .325, -.14, .728), (.05, .05, .010), "IS_Dark", .003)
        k.box((s * .325, -.14, .735), (.024, .024, .008), "IS_Cyan", 0)
    for u in (.62, .74):
        k.tube([at(u, v / 5 * .8, -.05) for v in range(-5, 6)], .013, "IS_Bronze", 7)
    for i in range(4):
        with k.at(basis(at(.68, 0, -.028), at(.68, 0, -.2) - at(.68, 0, 0))):
            k.box((0, -.045 + i * .03, .004), (.16, .012, .010), "IS_Dark", .002)


def chart_table(k, r=1.38):
    """Chart table: the city under the ship on glass, over it the world, its orbits and the ships there drawn in light."""
    # foot: a drum with cooling ribs, eight bent legs with rods, hoses down into the deck
    k.lathe([(.80, 0), (.80, .05), (.74, .07), (.60, .09), (.55, .14), (.55, .56), (.62, .64), (.98, .74), (1.02, .77)], "IS_Dark", 32, None, .38, False)
    k.lathe([(.785, .052), (.805, .06), (.785, .068)], "IS_Bronze", 32, None, .5, False)
    k.lathe([(.565, .30), (.565, .335)], "IS_Cyan", 32, None, .5, False)
    for i in range(48):
        a = math.tau * i / 48
        k.box((.56 * math.cos(a), .56 * math.sin(a), .44), (.05, .016, .16), "IS_Steel", .003, rot=(0, 0, math.degrees(a)))
        if i % 6 != 3:
            k.box((.56 * math.cos(a), .56 * math.sin(a), .22), (.03, .035, .10), "IS_Grey", .004, rot=(0, 0, math.degrees(a)))
    for i in range(8):
        with k.at(R(0, 0, 45 * i + 22.5)):                                              # x points outwards
            P = [(.90, .0), (.99, .30), (.92, .52), (1.12, .76)]
            for (x0, z0), (x1, z1), w in zip(P, P[1:], (.16, .14, .13)):
                k.bar((x0, 0, z0), (x1, 0, z1), w, .10, "IS_Dark", .014, (1, 0, 0), .4)
                q = Vector((z1 - z0, 0, x0 - x1)).normalized() * .056
                k.bar(Vector((x0, 0, z0)).lerp(Vector((x1, 0, z1)), .1) + q, Vector((x0, 0, z0)).lerp(Vector((x1, 0, z1)), .9) + q, w * .74, .022, "IS_White", .006, (1, 0, 0), .53)
            for x, z in P[1:3]:
                k.cyl((x, -.095, z), (x, .095, z), .045, "IS_Bronze", 14, ch=.006)
                k.cyl((x, -.105, z), (x, .105, z), .018, "IS_Steel", 6, ch=.003)
            k.box((.92, 0, .02), (.30, .24, .04), "IS_Steel", .010)
            for e in (-1, 1):
                for x in (.82, 1.02):
                    with k.at(T(x, e * .09, .04)):
                        k.bolt(.014)
            piston(k, (.66, 0, .16), (1.02, 0, .68), .024)
            hose(k, [(.60, .12, .50), (.76, .17, .40), (.86, .20, .16), (.98, .26, .02)], .016, "IS_Dark", 7, 10, 4)
    # rim: sixteen boards, every other one with keys, a padded lip and a hand rail
    k.lathe([(r * .70, .77), (r * .98, .77), (r * 1.02, .80), (r * 1.02, .90), (r * .97, .925)], "IS_Dark", 64, None, .4, False)
    n = 16
    for i in range(n):
        a0, a1 = math.tau * i / n + .008, math.tau * (i + 1) / n - .008
        P = [(r * .985 * math.cos(a0 + (a1 - a0) * j / 4), r * .985 * math.sin(a0 + (a1 - a0) * j / 4)) for j in range(5)] + [(r * .80 * math.cos(a1 + (a0 - a1) * j / 4), r * .80 * math.sin(a1 + (a0 - a1) * j / 4)) for j in range(5)]
        k.prism(P, .915, .945, "IS_White" if i % 2 else "IS_Grey", .006, .5 + k.rng.uniform(-.05, .05))
        a = (a0 + a1) / 2
        with k.at(R(0, 0, math.degrees(a) + 90) @ T(0, -r * .895, .945)):                # x along the rim, -y outwards
            if i % 2 == 0:
                keys(k, .36, .13, 12, 4, .16)
            elif i % 4 == 1:
                with k.at(T(-.08, 0, 0)):
                    sliders(k, .20, .12, 6)
                for j in range(3):
                    with k.at(T(.07 + j * .055, .02, 0)):
                        knob(k, .016)
            else:
                with k.at(T(0, 0, .0)):
                    display(k, .30, .17, k.rng.choice(("waves", "radar", "guns", "hull")), depth=.014, crop=(.1, .75))
        with k.at(R(0, 0, math.degrees(a)) @ T(r * 1.022, 0, .85)):
            k.box((0, 0, 0), (.02, .30, .07), "IS_Grey", .005)
            k.box((.012, .08, 0), (.008, .06, .012), "IS_Lit" if i % 3 else "IS_Cyan", 0)
        k.bar((r * 1.0 * math.cos(a0), r * 1.0 * math.sin(a0), .86), (r * 1.07 * math.cos(a0), r * 1.07 * math.sin(a0), .885), .022, .03, "IS_Steel", .004)
    ring = [(r * 1.075 * math.cos(math.tau * i / 64), r * 1.075 * math.sin(math.tau * i / 64), .89) for i in range(65)]
    k.tube(ring, .017, "IS_Bronze", 10)
    k.lathe([(r * .80, .955), (r * .79, .962), (r * .765, .958), (r * .76, .94)], "IS_Gold", 64, None, .5, False)
    # the picture and its glass edge
    q = uv_of("table")
    u0, v0, u1, v1 = *q[0], *q[2]
    m, c = 64, r * .76
    P = [(c * math.cos(math.tau * i / m), c * math.sin(math.tau * i / m)) for i in range(m)]
    k.add([(x, y, .945) for x, y in P], [tuple(range(m))], "IS_Display", .5, uvs=[[(u0 + (u1 - u0) * (.5 + .5 * x / c), v0 + (v1 - v0) * (.5 + .5 * y / c)) for x, y in P]])
    for i in range(6):                                                                  # projectors round the picture
        with k.at(R(0, 0, 60 * i + 30) @ T(c * .955, 0, .945)):
            k.lathe([(.045, 0), (.045, .012), (.034, .02), (.026, .012), (.001, .010)], "IS_Dark", 16, None, .4, False)
            k.lathe([(.024, .0125), (.001, .0125)], "IS_Cyan", 12, None, .5, False)
    # light: a world with its lines of latitude, three orbits, markers, and the ship itself at the centre of a small ring
    mid, big = Vector((0, 0, 1.60)), .40
    def loop(o, ax, ay, w, n=64, a0=0.0, a1=math.tau):
        P = [o + ax * math.cos(a0 + (a1 - a0) * i / n) + ay * math.sin(a0 + (a1 - a0) * i / n) for i in range(n + 1)]
        k.tube(P, w, "IS_Cyan", 4)
    tilt = R(18, -14, 0).to_3x3()
    for i in range(-5, 6):
        z = big * math.sin(math.radians(i * 15))
        q = math.sqrt(big ** 2 - z ** 2)
        loop(mid + tilt @ Vector((0, 0, z)), tilt @ Vector((q, 0, 0)), tilt @ Vector((0, q, 0)), .0012 if i else .0022)
    for i in range(9):
        a = math.pi * i / 9
        loop(mid, tilt @ Vector((big * math.cos(a), big * math.sin(a), 0)), tilt @ Vector((0, 0, big)), .0011)
    for t, q, a in ((R(18, 8, 0), .56, 40), (R(-26, 12, 0), .66, 165), (R(8, -30, 0), .74, 280)):
        t = t.to_3x3()
        loop(mid, t @ Vector((q, 0, 0)), t @ Vector((0, q, 0)), .0014, 72)
        a = math.radians(a)
        p = mid + t @ Vector((q * math.cos(a), q * math.sin(a), 0))
        k.ball(p, .017, "IS_Lit", 8)
        loop(p, Vector((.05, 0, 0)), Vector((0, 0, .05)), .0014, 24)
        k.tube([p + Vector((.035, 0, .035)), p + Vector((.09, 0, .09)), p + Vector((.21, 0, .09))], .0013, "IS_Cyan", 4)
        for j in range(3):
            k.box(p + Vector((.15, 0, .115 + j * .018)), (.10 - j * .02, .002, .007), "IS_Cyan", 0)
    for i in range(170):                                                                # lights of its cities: coasts as strings of points
        a, b = math.radians(k.rng.gauss(200, 46)), math.radians(k.rng.gauss(12, 24) + 14 * math.sin(i * .3))
        p = mid + tilt @ (Vector((math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b))) * big)
        k.box(p, (.008, .008, .008), "IS_Lit" if i % 5 == 0 else "IS_Cyan", 0)
    with k.at(T(.95, -.62, .957) @ R(0, 0, 25)):
        slate(k)


def column(k, h=3.5, face=0.0):
    """Column that carries the deck above: dark core, bolted shields with gaps, conduits, a slim lamp, collar and foot of steel."""
    with k.at(R(0, 0, face)):
        P = lambda q: [(q * math.cos(math.radians(a)), q * math.sin(math.radians(a))) for a in range(22, 382, 45)]  # noqa: E731
        k.prism(P(.20), 0, h, "IS_Dark", .01, .35)
        z = .42
        while z < h - .62:
            e = min(z + k.rng.choice((.62, .82, 1.02)), h - .5)
            for i in range(8):
                if i % 4 == 1:
                    continue                                                            # two open strips: lamp in one, pipes in the other
                a = math.radians(45 * i + 45)
                with k.at(T(.187 * math.cos(a), .187 * math.sin(a), 0) @ R(0, 0, math.degrees(a))):
                    k.box((.012, 0, (z + e) / 2), (.03, .145, e - z - .02), "IS_White" if i % 2 == 0 else "IS_Grey", .007, .5 + k.rng.uniform(-.06, .06))
                    for q in (z + .05, e - .05):
                        for s in (-1, 1):
                            with k.at(basis((.027, s * .052, q), (1, 0, 0))):
                                k.bolt(.007)
                    if k.rng.random() < .16:
                        k.box((.034, 0, (z + e) / 2), (.02, .09, .13), "IS_Dark", .006)
                        k.box((.046, 0, (z + e) / 2 + .03), (.006, .05, .012), "IS_Cyan", 0)
            k.prism(P(.222), e - .012, e + .010, "IS_Bronze", .004)
            z = e
        a = math.radians(90)
        k.box((.0, .200, h / 2), (.05, .03, h - 1.2), "IS_Steel", .006)
        k.box((.0, .217, h / 2), (.022, .008, h - 1.3), "IS_Lit", 0, .75)
        for x, q, m in ((-.045, .017, "IS_Steel"), (0, .024, "IS_Dark"), (.045, .013, "IS_Bronze")):
            k.cyl((x, -.205, .3), (x, -.205, h - .3), q, m, 8, ch=0)
        for i in range(6):
            k.box((0, -.208, .5 + i * (h - 1.0) / 5), (.14, .05, .03), "IS_Steel", .005)
        for z0, z1, s in ((0, .40, 1), (h, h - .46, -1)):                                # foot and head: stepped, ribbed, bolted down
            k.prism(P(.40), min(z0, z0 + s * .05), max(z0, z0 + s * .05), "IS_Steel", .012)
            k.prism(P(.31), min(z0 + s * .05, z1 - s * .1), max(z0 + s * .05, z1 - s * .1), "IS_Dark", .014, .4)
            k.prism(P(.265), min(z1 - s * .1, z1), max(z1 - s * .1, z1), "IS_Bronze", .012)
            for i in range(8):
                a = math.radians(45 * i + 45)
                with k.at(R(0, 0, math.degrees(a))):
                    m = z0 + s * .17
                    k.solid([(x, y, m + s * q) for y in (-.022, .022) for x, q in ((.27, -.12), (.385, -.12), (.27, .15), (.295, .15))], "IS_Grey", .006)
                    with k.at(T(.345, .075, z0 + s * .05) @ (S(1, 1, 1) if s > 0 else R(180, 0, 0))):
                        k.bolt(.017)
                    with k.at(T(.345, -.075, z0 + s * .05) @ (S(1, 1, 1) if s > 0 else R(180, 0, 0))):
                        k.bolt(.017)


def cloth_panel(k, w=1.0, h=2.2, star=True):
    """Crimson cloth stretched between two metal rails, the star woven in; hung from y = 0 down to -h, on z = 0. Not a flag: it takes
    the echo out of steel rooms."""
    nx, ny, ph = 34, 26, k.rng.uniform(0, 6)

    def at(u, v, o=0.0):
        a = math.sin(math.pi * v)
        z = .050 - .012 * math.sin(math.pi * u) * a + a * (.0040 * math.sin(u * 19 + ph + 2 * v) + .0028 * math.sin(u * 37 + v * 5 + ph) + .0011 * math.sin(u * 71 - v * 9 + ph))
        return Vector(((u - .5) * w * (1 - .030 * a), -.05 - v * (h - .10), z + o))

    def sheet(u0, u1, v0, v1, mat, o, tone):
        n, m = max(2, round(nx * (u1 - u0))), max(2, round(ny * (v1 - v0)))
        loft(k, [[at(u0 + (u1 - u0) * i / n, v0 + (v1 - v0) * j / m, o) for i in range(n + 1)][::-1] for j in range(m + 1)], mat, tone)

    sheet(0, 1, 0, 1, "IS_Cloth", 0, .5)
    for u in (.07, .905):
        sheet(u, u + .025, 0, 1, "IS_ClothGold", .0025, .5)
    for v in (.80, .825, .85):
        sheet(.12, .88, v, v + .010, "IS_ClothGold", .0025, .5)
    e, was = .022 / w, k.rng.getstate()
    for u in (0, 1 - e):                                                                # the edges folded over ...
        sheet(u, u + e, 0, 1, "IS_Cloth", .0016, .44)

    def seam(u, mat, tone, off=.0022):
        """... and sewn: one short raised thread after the other, each a little out of line."""
        n, V, F = round((h - .1) / .0085), [], []
        for i in range(n):
            a, b = (i + .14) / n, (i + .86) / n
            du = k.rng.uniform(-.0003, .0003) / w
            t = .0009 / w
            m, j = (a + b) / 2, len(V)
            V += [at(u + du, a, off - .001), at(u + du + t, m, off - .0004), at(u + du, b, off - .001), at(u + du - t, m, off - .0004), at(u + du, m, off + .0012)]
            F += [(j + q, j + (q + 1) % 4, j + 4) for q in range(4)]
        k.add(V, F, mat, tone, None, True)
    for u in (e * .82, 1 - e * .82):
        seam(u, "IS_Cloth", .72)
    for u in (.07, .905):                                                               # the gold bands are sewn on along both edges
        seam(u + .0025, "IS_ClothGold", .78, .0034)
        seam(u + .0225, "IS_ClothGold", .78, .0034)
    k.rng.setstate(was)
    for y in (0, -h):                                                                   # the rails, with clamps and brackets to the wall
        k.box((0, y, .045), (w + .12, .10, .055), "IS_Dark", .012)
        k.box((0, y, .076), (w + .10, .034, .010), "IS_Bronze", .004)
        for s in (-1, 1):
            k.box((s * (w / 2 + .03), y, .02), (.09, .15, .06), "IS_Steel", .010)
            with k.at(T(s * (w / 2 + .03), y + .052, .05)):
                k.bolt(.010)
            with k.at(T(s * (w / 2 + .03), y - .052, .05)):
                k.bolt(.010)
        n = max(3, round(w / .16))
        for i in range(n):
            k.box(((i + .5) / n * w - w / 2, y - (.045 if y == 0 else -.045), .062), (.045, .03, .026), "IS_Steel", .005)
    if star:
        def ground(x, y):
            u, v = .5 + x / w, .43 - y / (h - .10)
            p = at(u, v, .0015)
            return p, (at(u + .01, v) - at(u - .01, v)).cross(at(u, v - .01) - at(u, v + .01)).normalized()
        orn.orbit_star(k, w * .27, .035, "cloth", 9000, ground)


def rack(k, shows, w=1.08, h=2.45):
    """Instrument rack on a wall, facing -y: drawers of different height in a frame, two pictures, a cable tray on top."""
    k.box((0, .02, h / 2), (w, .60, h), "IS_Dark", .02, .32)
    for s in (-1, 1):
        k.box((s * (w / 2 - .035), -.30, h / 2), (.07, .06, h - .06), "IS_Grey", .010)
        for i in range(12):
            k.box((s * (w / 2 - .035), -.332, .16 + i * (h - .32) / 11), (.018, .006, .030), "IS_Dark", 0)
    W = w - .16
    z = .10
    rows = [("vent", .24), ("drawer", .20), ("keys", .20), ("plugs", .17), ("show", .52), ("switches", .10), ("show", .50), ("lamps", .16)]
    shows = list(shows)
    for kind, e in rows:
        c = z + e / 2
        with k.at(basis((0, -.285, c), (0, -1, 0))):
            if kind != "show":
                k.box((0, 0, .005), (W, e - .012, .03), k.rng.choice(("IS_Grey", "IS_Steel", "IS_Grey", "IS_White")), .006, .46)
                for s in (-1, 1):
                    for y in (-1, 1):
                        with k.at(T(s * (W / 2 - .018), y * (e / 2 - .025), .02)):
                            k.bolt(.007)
            if kind == "vent":
                for i in range(5):
                    k.box((0, -e * .32 + i * e * .16, .021), (W * .8, .014, .012), "IS_Dark", .002)
            elif kind == "drawer":
                for s in (-1, 1):
                    k.tube([(s * W * .30 - .06, 0, .02), (s * W * .30 - .06, 0, .055), (s * W * .30 + .06, 0, .055), (s * W * .30 + .06, 0, .02)], .008, "IS_Steel", 7)
                label(k, W * .22, .05)
            elif kind == "keys":
                with k.at(T(0, 0, .02)):
                    keys(k, W * .86, e * .7, 16, 5, .28)
            elif kind == "plugs":
                for i in range(9):
                    for j in range(2):
                        x, y = -W * .42 + i * W * .105, -.03 + j * .06
                        k.cyl((x, y, .018), (x, y, .034), .015, "IS_Steel", 10, ch=.003)
                        if k.rng.random() < .45:
                            x2 = -W * .42 + min(8, max(0, i + k.rng.randint(-3, 3))) * W * .105
                            hose(k, [(x, y, .03), (x, y - .01, .075), ((x + x2) / 2, y - .10 - .05 * k.rng.random(), .085), (x2, -.04, .075), (x2, -.03, .03)], .0055, k.rng.choice(("IS_Dark", "IS_Cloth", "IS_Bronze")), 5, 10)
            elif kind == "show":
                with k.at(T(0, 0, -.005)):
                    display(k, W, e - .02, shows.pop(0) if shows else None, crop=(.03, .60) if e / W < .7 else None)
            elif kind == "switches":
                with k.at(T(0, 0, .018)):
                    switches(k, W * .8, 14)
            else:
                for i in range(10):
                    k.cyl((-W * .40 + i * W * .089, .02, .018), (-W * .40 + i * W * .089, .02, .030), .013, k.rng.choice(("IS_Cyan", "IS_Lit", "IS_Dark", "IS_Cyan", "IS_Red", "IS_Dark")), 10, ch=.003)
                    k.box((-W * .40 + i * W * .089, -.035, .021), (.05, .018, .004), "IS_White", 0)
        z += e
    k.box((0, -.02, h + .03), (w + .04, .66, .05), "IS_Bronze", .010)
    k.box((0, -.02, h + .10), (w * .9, .36, .10), "IS_Steel", .008)
    for i in range(5):
        k.cyl((-.44 * w, -.14 + i * .06, h + .165), (.44 * w, -.14 + i * .06, h + .165), .020, k.rng.choice(("IS_Dark", "IS_Dark", "IS_Bronze")), 7, ch=0)


def locker(k):
    """Emergency locker on z = 0, up y, 0.62 x 1.5: breathing masks and tools behind a window, a red pull."""
    k.box((0, 0, .06), (.62, 1.50, .16), "IS_White", .018, .5)
    k.box((0, .25, .142), (.46, .78, .012), "IS_Dark", .006)
    k.ring([(-.25, -.16, .145), (.25, -.16, .145), (.25, .66, .145), (-.25, .66, .145)], .024, .020, "IS_Bronze", .006)
    for x in (-.11, .11):                                                               # two tanks with their masks
        k.cyl((x, -.06, .19), (x, .30, .19), .062, "IS_Steel", 16, ch=.02)
        k.cyl((x, .30, .19), (x, .35, .19), .022, "IS_Bronze", 10, ch=.004)
        k.cyl((x - .064, .10, .19), (x + .064, .10, .19), .010, "IS_Dark", 6, ch=0)
        k.ball((x, .50, .165), .072, "IS_Dark", 14, (1, 1.15, .7))
        k.box((x, .52, .215), (.10, .045, .012), "IS_Glass", .005)
        hose(k, [(x, .43, .20), (x + .05, .39, .24), (x + .02, .35, .20)], .014, "IS_Dark", 7, 8)
    k.box((0, -.42, .150), (.46, .42, .024), "IS_Grey", .008)
    k.tube([(-.10, -.34, .16), (-.10, -.34, .215), (.10, -.34, .215), (.10, -.34, .16)], .014, "IS_Red", 8)
    with k.at(T(0, -.52, .162)):
        label(k, .30, .08)
    for x in (-1, 1):
        for y in (-1, 1):
            with k.at(T(x * .27, y * .70, .14)):
                k.bolt(.012)
    k.box((0, .70, .15), (.30, .03, .02), "IS_Lit", 0, .8)


def sensor_ring(k):
    """Middle of the ceiling, hanging down along +z from z = 0: a ring of lamps and projectors round a dark glass dome, fed by cable looms."""
    k.lathe([(1.45, 0), (1.45, .10), (1.38, .16), (1.18, .16), (1.10, .10), (1.10, .02)], "IS_Dark", 48, None, .4, False)
    k.lathe([(1.30, .165), (1.27, .175), (1.24, .165)], "IS_Bronze", 48, None, .5, False)
    k.lathe([(1.10, .05), (.52, .05)], "IS_Dark", 48, None, .28, False)
    k.lathe([(.56, .02), (.56, .13), (.50, .17), (.43, .17), (.42, .13)], "IS_White", 40, None, .52, False)
    k.lathe([(.425, .135), (.40, .24), (.32, .32), (.18, .375), (.001, .39)], "IS_Glass", 36, None, .5, False)
    k.lathe([(.44, .172), (.435, .180), (.43, .172)], "IS_Cyan", 40, None, .5, False)
    for i in range(12):
        with k.at(R(0, 0, 30 * i)):
            k.box((1.28, 0, .17), (.20, .14, .04), "IS_Grey", .008)
            if i % 2 == 0:
                k.cyl((1.28, 0, .18), (1.28, 0, .25), .055, "IS_Steel", 16, r2=.065, ch=.006)
                k.cyl((1.28, 0, .249), (1.28, 0, .252), .048, "IS_LitBig", 16, ch=0)
            else:
                k.solid([(1.28 + x * .05, y * .04, z) for x in (-1, 1) for y in (-1, 1) for z in (.18, .26)], "IS_Dark", .010)
                k.cyl((1.24, 0, .235), (1.205, 0, .262), .020, "IS_Cyan", 10, ch=.003)
            k.bar((.55, 0, .09), (1.12, 0, .09), .05, .06, "IS_Steel", .008)
            hose(k, [(.56, .10, .07), (.75, .14, .11), (.95, .10, .06), (1.10, .13, .09)], .017, "IS_Dark", 7, 10, 3)
            hose(k, [(.56, -.09, .07), (.80, -.12, .09), (1.10, -.08, .08)], .011, "IS_Bronze", 6, 8)
            for q in (-.055, .055):
                with k.at(T(1.36, q, .165)):
                    k.bolt(.010)
