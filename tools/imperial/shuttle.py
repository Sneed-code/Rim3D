"""The Concord's shuttle: one hull, three fittings (lander with guns and troop seats, envoy's boat, cargo carrier).

Frame as the cruiser's: metres, x to port, bow along -y, z up; the origin lies on the ground under the middle of its 9 x 16 m
place. Everything that moves is its own piece with its turning point in PIVOT. Same kit, sheets and rules as the cruiser, but
`pfine` and `fine` make rivets, seams and runs the size they have on a craft one stands beside.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import furniture as fur  # noqa: E402
import ornaments as orn  # noqa: E402
from islib import Kit, R, S, T, basis, inset, newell  # noqa: E402
from mathutils import Vector  # noqa: E402

FLOOR, CEIL = 1.0, 3.32                                                                  # cabin floor and ceiling
IN, W = 1.6, 2.15                                                                        # half width inside and outside
FRONT, HINGE, TAIL = -2.6, 4.65, 6.9                                                     # bulkhead, ramp hinge, end of the roof
RAMP = 3.22
OPEN = math.degrees(math.asin(FLOOR / RAMP))                                             # the ramp dips this far when down ...
SHUT = math.degrees(math.atan2(CEIL - FLOOR, TAIL - HINGE))                              # ... and stands this steep when shut
POD = (3.42, 2.8, 3.0)
LIFTS = [(s * 2.47, y, 1.02) for s in (1, -1) for y in (-2.02, -.42)]
LEGS = [(s * 1.12, y, .72) for y in (-3.75, 3.55) for s in (1, -1)]
CHIN = (0, -5.75, .88)
WINDOWS = (-1.05, -.15, .75)
PIVOT = {"Ramp": (0, HINGE, FLOOR), "PodPort": POD, "PodStarboard": (-POD[0], *POD[1:]), "ChinYaw": CHIN, "ChinPitch": (0, CHIN[1], CHIN[2] - .26)}


def kit(name):
    k = Kit("CS_" + name)
    k.fine, k.pfine, k.boltr = 2.6, 2.7, .011
    k.swap = {"IS_White": "CS_White", "IS_Grey": "CS_Grey", "IS_Dark": "CS_Dark"}         # hull paint at 4K, 4 m a repeat
    return k


def wind(P, c):
    """P turned round so that it faces away from c."""
    P = [Vector(p) for p in P]
    return P if newell(P).dot(sum(P, Vector()) / len(P) - Vector(c)) > 0 else P[::-1]


def skin(k, P, c, mat="IS_White", size=(.55, 1.15), t=(.018, .045), mats=(("IS_Grey", .16),), under="IS_Dark", **kw):
    """Small armour plates over a flat face, a dark core below them."""
    P = wind(P, c)
    k.add(P, [tuple(range(len(P)))], under, .3)
    n = newell(P)
    k.plates([p + n * .004 for p in P], mat, size, t=t, gap=.014, ch=.007, detail=0, mats=mats, **kw)


def holed(y0, y1, z0, z1, holes):
    """The rectangle without its windows, as rectangles."""
    out, y = [], y0
    for a, b, lo, hi in sorted(holes):
        out += [(y, a, z0, z1), (a, b, z0, lo), (a, b, hi, z1)]
        y = b
    out.append((y, y1, z0, z1))
    return [q for q in out if q[1] - q[0] > .02 and q[3] - q[2] > .02]


# ---- curved things
def grid(f, nu, nv):
    return [[Vector(f(i / nu, j / nv)) for j in range(nv + 1)] for i in range(nu + 1)]


def normal(f, u, v, e=.004):
    a, b = Vector(f(min(1, u + e), v)) - Vector(f(max(0, u - e), v)), Vector(f(u, min(1, v + e))) - Vector(f(u, max(0, v - e)))
    return a.cross(b).normalized()


def pane(k, f, nu=16, nv=10, thick=.022, puff=.012, mat="IS_GlassClear"):
    """A curved pane of real glass: f(u, v) its outer face, slightly domed by itself, with an inner face and a ground rim."""
    N = {}
    P = []
    for i in range(nu + 1):
        row = []
        for j in range(nv + 1):
            u, v = i / nu, j / nv
            n = N[i, j] = normal(f, u, v)
            row.append(Vector(f(u, v)) + n * puff * (1 - (2 * u - 1) ** 4) * (1 - (2 * v - 1) ** 4))
        P.append(row)
    V = [p for r in P for p in r] + [P[i][j] - N[i, j] * thick for i in range(nu + 1) for j in range(nv + 1)]
    m = (nu + 1) * (nv + 1)
    at = lambda i, j: i * (nv + 1) + j                                                  # noqa: E731
    uv = [(i / nu, j / nv) for i in range(nu + 1) for j in range(nv + 1)] * 2           # one glass sheet laid once over the pane (tools/starship/marks.py)
    F = [(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)) for i in range(nu) for j in range(nv)]
    F += [tuple(m + x for x in f[::-1]) for f in F]
    k.add(V, F, mat, .5, None, True, uvs=[[uv[x] for x in f] for f in F])
    ring = [at(i, 0) for i in range(nu)] + [at(nu, j) for j in range(nv)] + [at(i, nv) for i in range(nu, 0, -1)] + [at(0, j) for j in range(nv, 0, -1)]
    E = [(a, m + a, m + b, b) for a, b in zip(ring, ring[1:] + ring[:1])]
    k.add(V, E, mat, .5, None, False, uvs=[[uv[x] for x in f] for f in E])


def rib(k, P, N, w, out, mat, inside=.05, inmat=None, bolts=0.0, ch=.012):
    """A frame that follows a curve: w wide, standing `out` proud of the skin and `inside` behind it."""
    n = len(P)
    prof = [(-w / 2, -inside), (-w / 2, out - ch), (-w / 2 + ch, out), (w / 2 - ch, out), (w / 2, out - ch), (w / 2, -inside)]
    rows = []
    for i in range(n):
        t = (P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()
        s = t.cross(N[i]).normalized()
        rows.append([P[i] + s * a + N[i] * b for a, b in prof])
    m = len(prof)
    V = [p for r in rows for p in r]
    F = [(i * m + j, (i + 1) * m + j, (i + 1) * m + (j + 1) % m, i * m + (j + 1) % m) for i in range(n - 1) for j in range(m)]
    F += [tuple(range(m)), tuple((n - 1) * m + j for j in range(m))[::-1]]
    e = [(1.0 if j in (1, 3) else .15) for i in range(n - 1) for j in range(m)] + [0, 0]
    k.add(V, F, [(inmat or mat) if j == m - 1 else mat for i in range(n - 1) for j in range(m)] + [mat, mat], .5, e)
    if bolts:
        d, left = 0.0, bolts / 2
        for i in range(n - 1):
            L = (P[i + 1] - P[i]).length
            while left <= L:
                q, nn = P[i].lerp(P[i + 1], left / L), N[i].lerp(N[i + 1], left / L).normalized()
                with k.at(basis(q + nn * out, nn)):
                    k.bolt(.009)
                left += bolts
            left -= L
            d += L


# ---- the canopy: a wraparound greenhouse, th -90 (starboard) to 90 (port), v 0 sill to 1 top ring
def deck_z(y):
    return 2.38 + (y + 6.45) / 3.45 * .17


def sgn(x, p):
    return math.copysign(abs(x) ** p, x)


def canopy(th, v):
    a = math.radians(th)
    sx, cy = sgn(math.sin(a), .80), max(0, math.cos(a)) ** .80
    y0 = -2.98 - 3.22 * cy
    lo = Vector((1.74 * sx, y0, deck_z(y0) + .03))
    hi = Vector((1.06 * sx, -2.98 - 1.30 * cy, 4.03))
    b = math.sin(math.pi * v ** .9)
    return lo.lerp(hi, v) + Vector((sx * .17, -cy * .26, .12)) * b


TH = (-90, -52, -17, 17, 52, 90)
VS = (0, .64, 1)


def can_n(th, v):
    e = 1.0
    a = canopy(min(90, th + e), v) - canopy(max(-90, th - e), v)
    b = canopy(th, min(1, v + .01)) - canopy(th, max(0, v - .01))
    return a.cross(b).normalized()


def glass():
    """All see-through panes: canopy and portholes."""
    k = kit("Glass")
    for i in range(5):
        for j in range(2):
            t0, t1, v0, v1 = TH[i], TH[i + 1], VS[j], VS[j + 1]
            pane(k, lambda u, v: canopy(t0 + (t1 - t0) * u, v0 + (v1 - v0) * v), 16, 12 if j == 0 else 8)
    for s in (1, -1):
        for y in WINDOWS:
            # a little barrel shaped: the pane bows outwards, as pressure windows do
            f = lambda u, v, s=s, y=y: (s * (W - .055 + .075 * (1 - (2 * u - 1) ** 2) * (1 - (2 * v - 1) ** 2)), y + s * (u - .5) * .46, 2.36 + v * .46)  # noqa: E731
            pane(k, f, 12, 12, .03, 0)
    return k


def canopy_frame(k):
    arc = [-90 + 180 * i / 60 for i in range(61)]
    for v, w, out, m, b in ((0, .11, .045, "IS_Gold", .12), (.64, .055, .030, "IS_Steel", .10), (1, .12, .050, "IS_Gold", .12)):
        rib(k, [canopy(t, v) for t in arc], [can_n(t, v) for t in arc], w, out, m, .05, "IS_Dark", b)
    for t in TH:
        vs = [i / 20 for i in range(21)]
        big = abs(t) > 80
        rib(k, [canopy(t, v) for v in vs], [can_n(t, v) for v in vs], .13 if big else .07, .04, "IS_Steel" if not big else "IS_Gold", .06, "IS_Dark", .10)
    # rubber seals beside every bar, and what sits on the glass
    for i in range(5):
        for j in range(2):
            t0, t1, v0, v1 = TH[i] + 2.6, TH[i + 1] - 2.6, VS[j] + .035, VS[j + 1] - .035
            P = [canopy(t0 + (t1 - t0) * q / 12, v0) for q in range(13)] + [canopy(t1, v0 + (v1 - v0) * q / 10) for q in range(1, 11)] + \
                [canopy(t1 - (t1 - t0) * q / 12, v1) for q in range(1, 13)] + [canopy(t0, v1 - (v1 - v0) * q / 10) for q in range(1, 11)]
            k.tube([p + can_n(0, .3) * 0 for p in P], .014, "IS_Rubber", 6, .3)
    for s in (-1, 1):                                                                   # wipers, parked slanting over the two middle side panes
        a, b = canopy(s * 26, .02), canopy(s * 45, .50)
        na, nb = can_n(s * 26, .02), can_n(s * 45, .50)
        k.cyl(a - na * .02, a + na * .07, .028, "IS_Steel", 12, ch=.005)
        k.tube([a + na * .06, a.lerp(b, .5) + (na + nb) * .055, b + nb * .035], .009, "IS_Dark", 6)
        bl = [canopy(s * (45 + (q - 3) * 1.4), .50 + (q - 3) * .085) for q in range(7)]
        k.tube([p + nb * .018 for p in bl], .010, "IS_Rubber", 5)
        k.tube([p + nb * .030 for p in bl], .006, "IS_Steel", 5)


def emblem(k, m, r, tris=3000):
    """The Concord's one emblem at frame m, facing along its z, its ring's radius r."""
    with k.at(m):
        orn.orbit_star(k, r, r * .16, "free", tris)


# ---- small fittings, laid by rule on any face
def eye(k):
    k.box((0, 0, .008), (.13, .07, .016), "IS_Steel", .004)
    k.tube([(-.035, 0, .01), (-.035, 0, .05), (-.015, 0, .072), (.015, 0, .072), (.035, 0, .05), (.035, 0, .01)], .010, "IS_Steel", 8)
    for x in (-.05, .05):
        with k.at(T(x, 0, .016)):
            k.bolt(.008)


def cap(k):
    r = k.rng.uniform(.05, .085)
    k.lathe([(r * 1.35, 0), (r * 1.35, .012), (r * 1.2, .018), (r, .018), (r, .030), (r * .9, .036), (.001, .036)], k.rng.choice(("IS_Steel", "IS_Bronze", "IS_Grey")), 22, None, None, False)
    k.box((0, 0, .040), (r * 1.3, .016, .014), "IS_Dark", .003, rot=(0, 0, k.rng.uniform(0, 180)))
    for i in range(6):
        a = math.tau * i / 6
        with k.at(T(r * 1.2 * math.cos(a), r * 1.2 * math.sin(a), .014)):
            k.bolt(.007)


def louvre(k):
    n = k.rng.randrange(4, 8)
    for i in range(n):
        k.solid([(x, i * .032 + y, z) for x in (-.09, .09) for y, z in ((0, 0), (.022, 0), (.004, .016))], "IS_Grey", .002)


def sockets(k):
    n = k.rng.randrange(2, 4)
    k.box((0, 0, .010), (.075 * n + .03, .10, .020), "IS_Dark", .005)
    for i in range(n):
        with k.at(T((i - (n - 1) / 2) * .075, 0, .018)):
            k.lathe([(.026, 0), (.026, .016), (.019, .016), (.019, .004), (.001, .004)], "IS_Bronze" if i % 2 else "IS_Steel", 14, None, .5, False)


def clamp(k):
    L = k.rng.uniform(.25, .5)
    for x in (-L / 2, L / 2):
        k.box((x, 0, .014), (.045, .07, .028), "IS_Steel", .005)
    for y in (-.016, .016):
        k.tube([(-L / 2 - .06, y, .0), (-L / 2, y, .022), (L / 2, y, .022), (L / 2 + .06, y, .0)], .010, "IS_Dark" if y > 0 else "IS_Bronze", 7)


def placard(k):
    fur.label(k, k.rng.uniform(.10, .24), k.rng.uniform(.035, .06))


def lid(k):
    w, h = k.rng.uniform(.14, .26), k.rng.uniform(.10, .18)
    k.plate([(-w / 2, -h / 2, 0), (w / 2, -h / 2, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)], .010, k.rng.choice(("IS_White", "IS_Grey", "IS_White")), .003)
    for x in (-1, 1):
        for y in (-1, 1):
            with k.at(T(x * (w / 2 - .018), y * (h / 2 - .018), .010)):
                k.bolt(.006)
    k.cyl((w * .12, 0, .012), (w * .32, 0, .012), .008, "IS_Steel", 8, ch=0)


SMALL = ((lid, 4), (placard, 3), (cap, 2), (louvre, 2), (sockets, 1.4), (clamp, 1.6), (eye, 1))


def strew(k, P, c, n, up=(0, 0, 1), lift=.045, keep=(), gap=.34, margin=.17):
    """n small fittings over the flat face P: never two alike beside each other, clear of the edge and of the places in `keep` [(point, radius)]."""
    P = wind(P, c)
    nn = newell(P)
    B = basis(P[0], nn, up) if abs(Vector(up).dot(nn)) < .9 else basis(P[0], nn, (0, 1, 0))
    Q = [(B.inverted() @ p).to_2d() for p in P]
    lo, hi = [min(q[i] for q in Q) for i in (0, 1)], [max(q[i] for q in Q) for i in (0, 1)]
    done, last = [], None
    for _ in range(n * 40):
        if len(done) >= n:
            break
        q = Vector((k.rng.uniform(lo[0], hi[0]), k.rng.uniform(lo[1], hi[1])))
        if any((b - a).normalized().cross(q - a) < margin for a, b in zip(Q, Q[1:] + Q[:1])) or any((q - d).length < gap for d in done):
            continue
        w = B @ Vector((*q, lift))
        if any((w - Vector(a)).length < r for a, r in keep):
            continue
        f = k.rng.choices([x for x, _ in SMALL if x is not last], [y for x, y in SMALL if x is not last])[0]
        with k.at(B @ T(*q, lift - .006)):
            f(k)
        done.append(q)
        last = f


def stencil(k, m, text, h):
    """Painted signs: strokes sprayed through a stencil, on z = 0."""
    SEG = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abcdfg", "I": "ef", "V": "fedcb", "-": "g", "C": "afed", "L": "fed", "E": "afged"}
    w, t = h * .52, h * .15
    B = {"a": (0, h, w, t), "d": (0, 0, w, t), "g": (0, h / 2, w, t), "f": (-w / 2, h * .75, t, h / 2), "b": (w / 2, h * .75, t, h / 2), "e": (-w / 2, h * .25, t, h / 2), "c": (w / 2, h * .25, t, h / 2)}
    with k.at(m):
        x = -(len(text) - 1) * h * .39
        for ch in text:
            for q in SEG.get(ch, ""):
                a, b, u, v = B[q]
                u, v = (u - t * .75, v) if q in "adg" else (u, v - t * .75)
                P = [(x + a - u / 2, b - v / 2), (x + a + u / 2, b - v / 2), (x + a + u / 2, b + v / 2), (x + a - u / 2, b + v / 2)]
                k.add([(i, j, .0012) for i, j in P], [(0, 1, 2, 3)], "IS_Dark", .42)
            x += h * .78


def soot(p):
    """What the lift jets and the big engines have blackened."""
    p = Vector(p)
    s = 0.0
    for a in LIFTS:
        d = Vector((p.x - a[0], (p.y - a[1]) * .8, (p.z - .95) * (1.0 if p.z > .95 else .4))).length
        s = max(s, 1 - d / .85)
    d = Vector((abs(p.x) - 2.2, (p.y - 5.9) * .45, p.z - 2.7)).length
    s = max(s, .8 - d / 1.35)
    d = Vector(((abs(p.x) - 2.15) * 1.2, (p.y - 3.0) * .7, (p.z - 1.0))).length
    return min(.72, max(0, s, .62 - d / 1.4)) ** 1.15


# ---- the hull
NOSE = [(-7.72, ((.66, 1.20), (.98, 1.50), (.98, 1.86), (.74, 2.06))),
        (-6.45, ((1.12, .84), (1.60, 1.30), (1.60, 2.16), (1.36, 2.38))),
        (-3.00, ((1.35, .62), (W, 1.15), (W, 2.30), (1.84, 2.55)))]
AX = (0, 0, 2.2)


def both(k, f):
    for s in (1, -1):
        with k.at(S(s, 1, 1)):
            f(s)


def thruster(k, m, n=3):
    """A block of small steering jets."""
    with k.at(m):
        k.box((0, 0, .03), (.34, .24, .10), "IS_Dark", .02)
        for i in range(n):
            with k.at(T((i - (n - 1) / 2) * .10, 0, .08)):
                k.lathe([(.022, -.02), (.026, .0), (.042, .05), (.036, .05), (.020, .0), (.001, -.01)], "IS_Scorch" if False else "IS_Steel", 14, None, .35, False)
        for a in (-1, 1):
            for b in (-1, 1):
                with k.at(T(a * .145, b * .095, .08)):
                    k.bolt(.010)


def hatch(k, m, w=.42, h=.52, mat="IS_White", words=True):
    """Service hatch: raised rim, sunk lid, two latches, hinge, a line of writing."""
    with k.at(m):
        P = [(-w / 2, -h / 2, 0), (w / 2, -h / 2, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)]
        k.ring(P, .035, .026, "IS_Steel", .006)
        k.plate([(x * .84, y * .86, 0) for x, y, _ in P], .018, mat, .006, .46 + k.rng.uniform(-.05, .08))
        for s in (-1, 1):
            k.box((w * .33, s * h * .22, .024), (.05, .022, .018), "IS_Steel", .004)
            k.cyl((-w * .43, s * h * .25 - .045, .028), (-w * .43, s * h * .25 + .045, .028), .012, "IS_Steel", 8, ch=.002)
        if words:
            with k.at(T(-w * .04, h * .16, .018)):
                fur.label(k, w * .42, .045)


def grille(k, m, w, h, n=9, mat="IS_Steel"):
    with k.at(m):
        P = [(-w / 2, -h / 2, 0), (w / 2, -h / 2, 0), (w / 2, h / 2, 0), (-w / 2, h / 2, 0)]
        k.add([(x, y, .004) for x, y, _ in P], [(0, 1, 2, 3)], "IS_Dark", .1)
        k.ring(P, .03, .032, mat, .006)
        for i in range(n):
            k.box((0, -h / 2 + h * (i + .5) / n, .016), (w - .05, h / n * .34, .024), mat, .003, rot=(32, 0, 0))


def foot(k, m, w=.30):
    """A kick-in step with a grip above it."""
    with k.at(m):
        k.box((0, 0, .0), (w, .11, .02), "IS_Dark", .004, .1)
        k.ring([(-w / 2, -.055, 0), (w / 2, -.055, 0), (w / 2, .055, 0), (-w / 2, .055, 0)], .016, .018, "IS_Steel", .004)
        k.tube([(-.13, .24, 0), (-.13, .24, .055), (.13, .24, .055), (.13, .24, 0)], .011, "IS_Steel", 8)


def runs(k, P, n, gap, r, mats=("IS_Steel", "IS_Bronze", "IS_Dark"), side=(0, 0, 1), clamps=.55):
    """n pipes side by side along the way P, clamped down now and then."""
    P, sd = [Vector(p) for p in P], Vector(side)
    for i in range(n):
        o = sd * (i - (n - 1) / 2) * gap
        k.tube([p + o for p in P], r * k.rng.uniform(.75, 1.15), mats[i % len(mats)], 8, None, True)
    for a, b in zip(P, P[1:]):
        L = (b - a).length
        for j in range(int(L / clamps)):
            q = a.lerp(b, (j + .5) / max(1, int(L / clamps)))
            with k.at(basis(q, sd.cross(b - a), b - a)):
                k.box((0, 0, 0), (n * gap + .05, .045, r * 2.9), "IS_Steel", .006)


def hull():
    """Everything of the outside that never moves, except what is over the cabin (roof)."""
    k = kit("Hull")

    def half(s):
        # nose and tub, three stations
        for (ya, A), (yb, B) in zip(NOSE, NOSE[1:]):
            for i in range(3):
                Q = [(*A[i][:1], ya, A[i][1]), (B[i][0], yb, B[i][1]), (B[i + 1][0], yb, B[i + 1][1]), (A[i + 1][0], ya, A[i + 1][1])]
                skin(k, Q, (0, (ya + yb) / 2, 1.7), "IS_Dark" if i == 0 else "IS_White", (.5, 1.0), mats=(("IS_Grey", .22 if i else .3),))
                if i:
                    strew(k, Q, (0, (ya + yb) / 2, 1.7), (5, 9)[yb > -4] if i == 1 else 3, keep=[((W - .2, -4.35, 1.62), .4), ((W - .26, -4.8, 1.98), .42), ((W - .05, -3.42, 1.78), .45), ((W - .43, -5.75, 1.74), .5), ((W - .15, -4.05, 2.14), .62), ((1.02, -7.35, 1.7), .3)])
                else:
                    strew(k, Q, (0, (ya + yb) / 2, 1.7), 4)
            k.bar((A[1][0], ya, A[1][1]), (B[1][0], yb, B[1][1]), .05, .05, "IS_Steel", .012)
            k.bar((A[3][0], ya, A[3][1]), (B[3][0], yb, B[3][1]), .055, .055, "IS_Gold", .014)
        # main sides: lower armour, trench of pipes, upper wall with the portholes
        skin(k, [(1.35, -3, .62), (1.35, 4.7, .62), (W, 4.7, 1.15), (W, -3, 1.15)], (0, 1, 2.2), "IS_Dark", (.6, 1.2), mats=(("IS_Grey", .3),))
        holes = [(y - .23, y + .23, 2.36, 2.82) for y in WINDOWS]
        for y0, y1, z0, z1 in holed(-3, HINGE, 2.18, 3.12, holes):
            skin(k, [(W, y0, z0), (W, y1, z0), (W, y1, z1), (W, y0, z1)], (0, y0, z0), size=(.5, 1.0))
        skin(k, [(W, -3, 1.15), (W, HINGE, 1.15), (W, HINGE, 1.52), (W, -3, 1.52)], (0, 0, 1.3), "IS_White", (.55, 1.3))
        k.add([(W - .13, -3, 1.52), (W - .13, HINGE, 1.52), (W - .13, HINGE, 2.18), (W - .13, -3, 2.18)], [(0, 1, 2, 3)], "IS_Dark", .16)
        for z, n in ((1.52, 1), (2.18, -1)):
            k.add([(W - .13, -3, z), (W, -3, z), (W, HINGE, z), (W - .13, HINGE, z)], [(0, 1, 2, 3) if n < 0 else (3, 2, 1, 0)], "IS_Steel", .4)
            k.box((W + .012, (HINGE - 3) / 2, z), (.05, HINGE + 3, .045), "IS_Bronze", .010)
        runs(k, [(W - .06, .55, 1.70), (W - .06, 1.6, 1.70), (W - .06, 1.9, 1.80), (W - .06, HINGE - .05, 1.80)], 4, .085, .030)
        runs(k, [(W - .07, .55, 2.05), (W - .07, HINGE - .05, 2.05)], 2, .075, .024, ("IS_Dark", "IS_Steel"))
        for y in (.95, 2.35, 3.75):                                                     # boxes the pipes run into
            k.box((W - .02, y, 1.86), (.16, .34, .50), "IS_Grey", .02)
            with k.at(basis((W + .06, y, 1.90), (1, 0, 0))):
                fur.label(k, .20, .05)
                k.box((.10, .13, .004), (.03, .03, .014), "IS_Cyan", 0)
                for a in (-1, 1):
                    for b in (-1, 1):
                        with k.at(T(a * .13, b * .19 - .04, .0)):
                            k.bolt(.010)
        strew(k, [(1.35, -3, .62), (1.35, 4.7, .62), (W, 4.7, 1.15), (W, -3, 1.15)], (0, 1, 2.2), 9, keep=[(q, .55) for q in LIFTS])
        strew(k, [(W, -3, 1.15), (W, HINGE, 1.15), (W, HINGE, 1.60), (W, -3, 1.60)], (0, 0, 1.3), 6, keep=[((W, y, 1.4), .8) for y in (-2.4, -1.2, 0)], margin=.10)
        strew(k, [(W, 1.1, 2.18), (W, HINGE, 2.18), (W, HINGE, 3.12), (W, 1.1, 3.12)], (0, 2, 2.6), 9, keep=[((W, y, 3.0), .75) for y in (1.6, 2.2, 2.8, 3.4, 4.0)])
        strew(k, [(W, HINGE, 1.3), (W, TAIL - .05, 3.12), (W, HINGE, 3.12)], (0, 4, 2), 6, keep=[((W, y, 2.86), .40) for y in (4.95, 5.45, 5.95)])
        stencil(k, basis((W + .054, 5.45, 2.86), (1, 0, 0)) @ S(s, 1, 1), "C-214", .20)
        runs(k, [(W + .03, -2.95, 2.245), (W + .03, 1.2, 2.245)], 2, .034, .011, ("IS_Dark", "IS_Bronze"), clamps=.42)
        # portholes: heavy frame with bolts, reveal to the inside
        for y in WINDOWS:
            c = .10
            O = [(-.23 + c, -.23), (.23 - c, -.23), (.23, -.23 + c), (.23, .23 - c), (.23 - c, .23), (-.23 + c, .23), (-.23, .23 - c), (-.23, -.23 + c)]
            B = basis((W - .01, y, 2.59), (1, 0, 0))
            with k.at(B):
                k.ring([(x * 1.34, z * 1.34, 0) for x, z in O], .085, .062, "IS_Gold", .014)
                for i in range(8):
                    a = math.tau * (i + .5) / 8
                    q = [(x * 1.17, z * 1.17) for x, z in O]
                    p = q[i]
                    with k.at(T(p[0], p[1], .060)):
                        k.bolt(.013, "IS_Steel")
                for i in range(8):
                    a, b = O[i], O[(i + 1) % 8]
                    k.add([(*a, .03), (*b, .03), (*b, -(W - IN) - .02), (*a, -(W - IN) - .02)], [(3, 2, 1, 0)], "IS_Steel", .45)
                for x, z in ((1, 1), (-1, 1), (1, -1), (-1, -1)):                       # the square hole's corners outside the eight-sided glass
                    k.add([(x * .235, z * .235, .004), (x * (.23 - c), z * .235, .004), (x * .235, z * (.23 - c), .004)], [(0, 1, 2) if x * z > 0 else (2, 1, 0)], "IS_Steel", .4)
                k.box((0, .345, .03), (.62, .045, .11), "IS_Bronze", .012)              # a brow against the rain
        # tail cheek over the ramp, and the thickness of the wall one sees when the ramp is down
        skin(k, [(W, HINGE, 1.15), (W, TAIL - .05, 3.12), (W, HINGE, 3.12)], (0, 4, 2), size=(.5, .9))
        J = [(W, HINGE - .02, 1.10), (W, TAIL - .05, 3.12), (IN, TAIL - .05, 3.12), (IN, HINGE - .02, FLOOR)]
        skin(k, J, (0, 4, 4), "IS_Steel", (.4, .8), mats=(("IS_Dark", .3),))
        k.bar((W - .02, HINGE, 1.13), (W - .02, TAIL - .05, 3.13), .07, .08, "IS_Gold", .016)
        for i in range(4):                                                              # locking claws
            t = (i + .6) / 4.4
            p = Vector(J[0]).lerp(Vector(J[1]), t) + Vector((-.30, 0, 0))
            n = wind(J, (0, 4, 4))
            with k.at(basis(p, newell(n), (0, 1, 1))):
                k.box((0, 0, .02), (.13, .20, .07), "IS_Dark", .012)
                k.box((0, .03, .06), (.05, .12, .06), "IS_Steel", .01)
        # sponson with the two lift jets
        SP = [(x, y, z) for x, y, z in ((2.05, -2.95, 1.12), (2.05, .45, 1.12), (2.80, -2.62, 1.18), (2.80, .16, 1.18), (2.86, -2.50, 1.36), (2.86, .05, 1.36), (2.86, -2.50, 1.80), (2.86, .05, 1.80),
                                        (2.62, -2.50, 2.10), (2.62, .05, 2.10), (2.05, -2.85, 2.16), (2.05, .38, 2.16))]
        k.armour(SP, "IS_White", (.5, .95), t=(.02, .045), gap=.014, ch=.007, detail=0, mats=(("IS_Grey", .2),), skip=lambda n, c: n.x < -.9 or n.z < -.9)
        k.bar((2.875, -2.5, 1.58), (2.875, .05, 1.58), .05, .09, "IS_Gold", .014)
        for y in (-2.02, -.42):
            grille(k, basis((2.36, y, 2.17), (.105, 0, 1), (0, 1, 0)), .46, .78, 11)
            with k.at(T(2.47, y, 1.14)):
                k.lathe([(.345, .02), (.345, -.08), (.31, -.12), (.285, -.12), (.27, -.02), (.25, .16), (.001, .18)], "IS_Steel", 32, None, .35, False)
                k.lathe([(.36, .0), (.39, -.01), (.39, -.05), (.36, -.06)], "IS_Bronze", 32, None, .5, False)
                k.cyl((0, 0, .16), (0, 0, .02), .07, "IS_Dark", 14, ch=.01)
                for i in range(12):
                    with k.at(R(0, 0, 30 * i)):
                        k.box((.165, 0, .06), (.19, .015, .07), "IS_Steel", .003, rot=(35, 0, 0))
        thruster(k, basis((2.86, -2.28, 1.62), (1, 0, 0)))
        foot(k, basis((2.86, -1.2, 1.30), (1, 0, 0)))
        hatch(k, basis((2.895, -.62, 1.66), (1, 0, 0)), .34, .30)
        # pylon to the big engine: a short thick wing with its pipes showing
        k.armour([(2.05, y, z) for y, z in ((1.35, 2.62), (4.25, 2.62), (1.45, 3.36), (4.15, 3.36))] + [(2.70, y, z) for y, z in ((1.85, 2.76), (3.75, 2.76), (1.95, 3.24), (3.65, 3.24))],
                 "IS_White", (.45, .8), t=(.02, .04), gap=.014, ch=.007, detail=0, mats=(("IS_Grey", .25),), skip=lambda n, c: abs(n.x) > .9)
        k.bar((2.08, 1.33, 2.99), (2.72, 1.84, 3.0), .09, .10, "IS_Gold", .02, (1, 0, 0))
        with k.at(T(2.66, POD[1], POD[2]) @ R(0, 90, 0)):                               # the turning joint
            k.lathe([(.46, -.05), (.46, .03), (.40, .06), (.34, .06), (.34, .12), (.001, .12)], "IS_Steel", 40, None, .42, False)
            for i in range(16):
                a = math.tau * i / 16
                with k.at(T(.42 * math.cos(a), .42 * math.sin(a), .045)):
                    k.bolt(.017)
        for y in (2.1, 2.3, 3.3):
            fur.hose(k, [(2.10, y, 2.56), (2.35, y + .02, 2.46), (2.62, y + .10, 2.70), (2.74, y + .2, 2.86)], .028, "IS_Rubber", 8, 12, 3)
        # nose fittings
        with k.at(basis((1.02, -7.35, 1.70), (.89, -.46, 0))):                          # landing lamps behind a bowed cover
            k.lathe([(.13, 0), (.13, .05), (.112, .055), (.105, .02), (.001, -.03)], "IS_Steel", 24, None, .5, False)
            k.lathe([(.10, .016), (.07, .03), (.001, .036)], "IS_Lit", 20, None, .75, False)
        k.tube([(.62, -7.55, 1.98), (.62, -8.05, 2.02)], .012, "IS_Steel", 6)            # air data probe
        k.cyl((.62, -7.6, 1.985), (.62, -7.72, 1.995), .024, "IS_Bronze", 10, ch=.004)
        foot(k, basis((W - .20, -4.35, 1.62), (1, -.153, 0)))
        foot(k, basis((W - .26, -4.80, 1.98), (1, -.153, 0)))
        hatch(k, basis((W - .055, -3.42, 1.78), (1, -.153, 0)), .36, .46, "IS_Grey")
        grille(k, basis((W - .43, -5.75, 1.74), (1, -.153, 0)), .52, .30, 6)
        with k.at(basis((W - .155, -4.05, 2.14), (1, -.153, 0)) @ S(1, 1, .4)):
            orn.nameplate(k, 1.0, .17, 1, 3)

    both(k, half)
    # bottom, bow face, nose deck, coaming round the glass
    B = lambda i: [(NOSE[i][1][0][0], NOSE[i][0], NOSE[i][1][0][1]), (-NOSE[i][1][0][0], NOSE[i][0], NOSE[i][1][0][1])]  # noqa: E731
    for i in (0, 1):
        skin(k, B(i) + B(i + 1)[::-1], AX, "IS_Dark", (.6, 1.1), mats=(("IS_Grey", .2),))
    skin(k, [(1.35, -3, .62), (-1.35, -3, .62), (-1.35, HINGE, .62), (1.35, HINGE, .62)], AX, "IS_Dark", (.6, 1.3), mats=(("IS_Grey", .2),))
    y, A = NOSE[0]
    face = [(A[0][0], y, A[0][1]), (A[1][0], y, A[1][1]), (A[2][0], y, A[2][1]), (A[3][0], y, A[3][1])]
    F = face + [(-a, b, c) for a, b, c in face[::-1]]
    skin(k, F, (0, 0, 1.6), "IS_White", (.4, .8))
    k.ring(wind([(a * .97, b - .03, 1.63 + (c - 1.63) * .97) for a, b, c in F], (0, 0, 1.6)), .065, .05, "IS_Gold", .015)
    emblem(k, basis((0, y - .045, 1.64), (0, -1, 0)), .20)
    (ya, A), (yb, C) = NOSE[0], NOSE[1]
    skin(k, [(-A[3][0], ya, A[3][1]), (A[3][0], ya, A[3][1]), (C[3][0], yb, C[3][1]), (-C[3][0], yb, C[3][1])], (0, -6.5, 0), "IS_White", (.45, .9))
    hatch(k, basis((-.42, -7.08, 2.26), (0, -.244, 1)), .5, .4)
    strew(k, [(-A[3][0], ya, A[3][1]), (A[3][0], ya, A[3][1]), (C[3][0], yb, C[3][1]), (-C[3][0], yb, C[3][1])], (0, -6.5, 0), 4, (0, 1, 0), keep=[((-.42, -7.08, 2.24), .42), ((.4, -7.0, 2.24), .36)], margin=.12)
    for s in (-1, 1):                                                                   # rough walkway strips up to the glass
        k.box((s * .20, -6.62, 2.395), (.14, .5, .012), "IS_Rubber", .003, rot=(14, 0, 0))
    k.box((.40, -7.0, 2.29), (.26, .42, .10), "IS_Dark", .03, rot=(14, 0, 0))            # sensor head under its lid
    k.lathe([(.075, 0), (.085, .02), (.085, .06), (.06, .09), (.001, .10)], "IS_Glass", 20, basis((.40, -7.215, 2.24), (0, -1, .2)), .5, False)
    rows = []
    for i in range(49):
        th = -90 + 180 * i / 48
        p = canopy(th, 0)
        d = Vector((p.x, p.y + 3.0, 0))
        t = 1.0
        for _ in range(300):
            q = Vector((d.x * t, -3.0 + d.y * t, 0))
            if abs(q.x) > 1.36 + (q.y + 6.45) / 3.45 * .48 or q.y < -6.45:
                break
            t += .004
        rows.append([Vector((q.x, q.y, deck_z(q.y))), p - Vector((0, 0, .02))])
    k.add([p for r in rows for p in r], [(2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1) for i in range(48)], "IS_Dark", .4)
    # shoulder ring between the glass and the main hull
    outer = [(W, 2.30), (W, 3.12), (1.40, 4.10), (0, 4.10)]
    inner = [(1.80, 2.52), (1.62, 3.22), (1.12, 4.05), (0, 4.08)]

    def collar(s):
        for i in range(3):
            q = [(outer[i][0], -3.0, outer[i][1]), (outer[i + 1][0], -3.0, outer[i + 1][1]), (inner[i + 1][0], -3.10, inner[i + 1][1]), (inner[i][0], -3.10, inner[i][1])]
            skin(k, q, (0, 0, 2.6), "IS_Dark" if i == 2 else "IS_White", (.4, .8))
            k.bar((outer[i][0], -3.01, outer[i][1]), (outer[i + 1][0], -3.01, outer[i + 1][1]), .07, .08, "IS_Gold", .016, (0, 1, 0))
        emblem(k, basis((W + .05, -2.18, 2.72), (1, 0, 0)), .235)
        stencil(k, basis((W + .054, -2.55, 2.92), (1, 0, 0)) @ S(s, 1, 1), "214", .11)

    both(k, collar)
    canopy_frame(k)
    strew(k, [(1.35, -3, .62), (-1.35, -3, .62), (-1.35, HINGE, .62), (1.35, HINGE, .62)], AX, 10, keep=[(q, .6) for q in LEGS] + [((.45, -1.6, .6), .6), ((-.45, .4, .6), .6), ((.4, 2.2, .6), .6)])
    k.soot = soot
    # belly fittings
    for x, y_ in ((.45, -1.6), (-.45, .4), (.4, 2.2)):
        hatch(k, basis((x, y_, .60), (0, 0, -1), (0, 1, 0)), .6, .8, "IS_Dark")
    k.lathe([(.12, 0), (.12, .06), (.10, .06), (.001, .03)], "IS_Lit", 20, basis((0, 3.9, .60), (0, 0, -1)), .6, False)
    for x, y_, _ in LEGS:                                                                # leg wells
        with k.at(basis((x, y_, .625), (0, 0, -1), (0, 1, 0))):
            k.add([(-.24, -.36, .0), (.24, -.36, .0), (.24, .36, .0), (-.24, .36, .0)], [(0, 1, 2, 3)], "IS_Dark", .05)
            k.ring([(-.28, -.40, 0), (.28, -.40, 0), (.28, .40, 0), (-.28, .40, 0)], .06, .04, "IS_Steel", .01)
    return k


def roof():
    """What lies over the cabin: shoulders, roof, tail fins, the spine with its fittings, the ceiling with its lamps."""
    k = kit("Roof")

    def half(s):
        skin(k, [(W, -3, 3.12), (W, TAIL, 3.12), (1.40, TAIL, 4.10), (1.40, -3, 4.10)], (0, 2, 2.6), size=(.55, 1.15))
        k.box((W + .015, (TAIL - 3) / 2, 3.12), (.07, TAIL + 3, .075), "IS_Gold", .016)
        # fin: a slab leaning out, gold on its leading edge
        with k.at(T(1.18, 0, 4.08) @ R(0, 11, 0)):
            P = [(3.95, 0), (6.78, 0), (6.98, 1.22), (6.28, 1.30), (5.6, 1.12)]
            for sx in (1, -1):
                skin(k, [(sx * .07, a, b) for a, b in P], (0, 5.5, .6), size=(.4, .8), t=(.012, .025))
            k.tube([(0, 3.86, -.02), (0, 5.55, 1.16), (0, 6.26, 1.36), (0, 7.0, 1.28), (0, 6.84, 0)], .072, "IS_Gold", 8, None, False)
            k.box((0, 6.82, .9), (.09, .12, .16), "IS_Red", .02, .8)
            for i in range(3):
                k.box((0, 4.7 + i * .55, .02), (.30, .2, .08), "IS_Steel", .015)
        strew(k, [(W, -3, 3.12), (W, TAIL, 3.12), (1.40, TAIL, 4.10), (1.40, -3, 4.10)], (0, 2, 2.6), 16, keep=[((1.78, .55, 3.62), .5), ((1.78, 3.05, 3.62), .8), ((1.78, -1.55, 3.62), .75), ((1.62, 5.9, 3.84), .4), ((1.9, 1.8, 3.6), .45), ((1.9, -.6, 3.5), .8), ((2.1, 5.95, 3.45), .25)])
        # grab rail and foot rail along the shoulder edge
        for y0, y1 in ((-2.5, -.2), (.2, 3.4)):
            k.tube([(1.36, y0, 4.11), (1.36, y0 + .02, 4.23), (1.36, y1 - .02, 4.23), (1.36, y1, 4.11)], .014, "IS_Steel", 8)
            for i in range(1, 4):
                q = y0 + (y1 - y0) * i / 4
                k.cyl((1.36, q, 4.10), (1.36, q, 4.23), .011, "IS_Steel", 8, ch=0)
        n = (.98, 0, .75)
        hatch(k, basis((1.78, .55, 3.62), n), .46, .54)
        grille(k, basis((1.78, 3.05, 3.62), n), 1.2, .55, 9)
        grille(k, basis((1.78, -1.55, 3.62), n), .7, .42, 7)
        thruster(k, basis((1.62, 5.9, 3.84), n))
        with k.at(basis((W + .05, 5.95, 3.45), (.98, 0, .75))):
            k.box((0, 0, 0), (.16, .10, .05), "IS_Dark", .01)
            k.box((0, 0, .03), (.10, .05, .03), "IS_Red" if s > 0 else "IS_Cyan", .01, .8)
        # ceiling side strips
        skin(k, [(IN, FRONT, 3.12), (IN, TAIL, 3.12), (1.15, TAIL, CEIL + .06), (1.15, FRONT, CEIL + .06)], (0, 2, 9), "IS_Grey", (.4, .8), mats=(("IS_White", .2),))
        k.add([(W, TAIL, 3.12), (W, -3, 3.12), (IN, -3, 3.12), (IN, TAIL, 3.12)], [(0, 1, 2, 3) if s > 0 else (0, 1, 2, 3)], "IS_Dark", .3)
        k.box((1.28, (FRONT + TAIL) / 2 - .3, CEIL - .02), (.05, TAIL - FRONT - 1.0, .045), "IS_Bronze", .01)
        for i in range(6):
            y = FRONT + .75 + i * 1.32
            k.box((1.12, y, CEIL - .005), (.13, .80, .05), "IS_Dark", .012)
            k.box((1.12, y, CEIL - .032), (.075, .70, .02), "IS_Lit", .006, .55)
        runs(k, [(.80, FRONT + .05, CEIL - .03), (.80, TAIL - .5, CEIL - .03)], 3, .06, .020, ("IS_Dark", "IS_Steel", "IS_Bronze"), (1, 0, 0), .8)
        k.tube([(.52, FRONT + .5, CEIL + .02), (.52, FRONT + .5, CEIL - .24), (.52, 4.3, CEIL - .24), (.52, 4.3, CEIL + .02)], .017, "IS_Bronze", 10)     # hand rail
        for i in range(1, 6):
            q = FRONT + .5 + i * (4.3 - FRONT - .5) / 6
            k.cyl((.52, q, CEIL + .02), (.52, q, CEIL - .24), .012, "IS_Steel", 8, ch=0)
            if i % 2:
                k.tube([(.52, q + .3, CEIL - .25), (.50, q + .3, CEIL - .42), (.52, q + .22, CEIL - .50), (.54, q + .38, CEIL - .50), (.52, q + .3, CEIL - .42)], .010, "IS_Leather", 6, flat=.5, nrm=(0, 1, 0))

    both(k, half)
    skin(k, [(1.40, -3, 4.10), (1.40, TAIL, 4.10), (-1.40, TAIL, 4.10), (-1.40, -3, 4.10)], (0, 0, 0), size=(.6, 1.2))
    skin(k, [(W, TAIL, 3.12), (1.40, TAIL, 4.10), (-1.40, TAIL, 4.10), (-W, TAIL, 3.12)], (0, 0, 3), "IS_Dark", (.5, 1.0))
    skin(k, [(1.15, FRONT, CEIL + .06), (1.15, TAIL, CEIL + .06), (-1.15, TAIL, CEIL + .06), (-1.15, FRONT, CEIL + .06)], (0, 0, 9), "IS_Dark", (.5, 1.1), mats=(("IS_Grey", .4),))
    strew(k, [(1.40, -3, 4.10), (1.40, TAIL, 4.10), (-1.40, TAIL, 4.10), (-1.40, -3, 4.10)], (0, 0, 0), 14, (0, 1, 0), keep=[((0, y, 4.1), .85) for y in (-2.4, -1.6, -.8, 0, .8, 1.6, 2.4, 3.2)] + [((.95, -.9, 4.13), .5), ((-.95, 1.6, 4.13), .5), ((-.95, -1.4, 4.1), .4)])
    k.soot = soot
    k.bar((-W, TAIL + .02, 3.13), (W, TAIL + .02, 3.13), .09, .09, "IS_Gold", .02)
    with k.at(basis((0, TAIL + .04, 3.62), (0, 1, 0))):
        emblem(k, T(0, 0, .03), .19)
        for s in (-1, 1):
            k.box((s * .95, 0, .02), (.50, .16, .07), "IS_Dark", .02)
            k.box((s * .95, 0, .06), (.42, .09, .03), "IS_Red", .012, .7)
    # canopy cap
    ring = [canopy(-90 + 180 * i / 24, 1) for i in range(25)]
    k.armour([p + Vector((0, 0, -.03)) for p in ring] + [Vector((p.x * .86, -2.98 + (p.y + 2.98) * .84, 4.15)) for p in ring], "IS_White", (.45, .9), t=(.015, .03), gap=.012, ch=.006, detail=0,
             skip=lambda n, c: n.z < .2)
    # spine
    k.armour([(x, y, 4.08) for x in (-.52, .52) for y in (-2.55, 3.7)] + [(x, y, 4.38) for x in (-.36, .36) for y in (-2.1, 3.35)], "IS_Grey", (.45, .95), t=(.015, .035), gap=.014, ch=.007, detail=0,
             mats=(("IS_White", .4),), skip=lambda n, c: n.z < -.5)
    for y in (-.9, .1, 1.1):
        grille(k, basis((0, y, 4.405), (0, 0, 1), (0, 1, 0)), .5, .72, 9)
    k.box((0, -1.75, 4.44), (.5, .55, .14), "IS_Dark", .03)
    with k.at(T(0, -1.75, 4.5)):                                                         # flat dish under a dome
        k.lathe([(.20, 0), (.20, .05), (.17, .08), (.15, .16), (.09, .23), (.001, .25)], "IS_White", 28, None, .55, False)
        k.lathe([(.215, .0), (.215, .03), (.20, .035)], "IS_Bronze", 28, None, .5, False)
    for x, y, h in ((.25, 2.3, 1.0), (-.25, 2.75, .75)):
        k.cyl((x, y, 4.38), (x, y, 4.50), .035, "IS_Dark", 12, ch=.008)
        k.tube([(x, y, 4.5), (x, y + .03, 4.5 + h * .5), (x, y + .12, 4.5 + h)], [.011, .008, .004], "IS_Steel", 6)
    hatch(k, basis((.95, -.9, 4.13), (0, 0, 1), (0, 1, 0)), .56, .70)
    hatch(k, basis((-.95, 1.6, 4.13), (0, 0, 1), (0, 1, 0)), .56, .70, "IS_Grey")
    foot(k, basis((-.95, -1.4, 4.14), (0, 0, 1), (0, 1, 0)))
    for s in (-1, 1):
        runs(k, [(s * .72, -2.6, 4.13), (s * .72, 1.9, 4.13), (s * .62, 2.4, 4.13), (s * .62, 3.9, 4.13)], 2, .06, .020, ("IS_Steel", "IS_Dark"), (1, 0, 0), .7)
    return k


def cabin():
    """The lined inside every fitting shares: floor, walls between ribs, bulkhead with its door, cockpit."""
    k = kit("Cabin")
    k.add([(-IN, FRONT, FLOOR - .03), (IN, FRONT, FLOOR - .03), (IN, HINGE, FLOOR - .03), (-IN, HINGE, FLOOR - .03)], [(0, 1, 2, 3)], "IS_Dark", .25)
    k.plates([(-IN, FRONT, FLOOR - .03), (IN, FRONT, FLOOR - .03), (IN, HINGE, FLOOR - .03), (-IN, HINGE, FLOOR - .03)], "IS_Floor", (.6, 1.1), t=(.024, .03), gap=.012, ch=.005, detail=0)
    for s in (-1, 1):                                                                   # cargo rails let into the floor
        k.box((s * .78, (FRONT + HINGE) / 2, FLOOR + .004), (.07, HINGE - FRONT - .1, .014), "IS_Steel", .004)
        k.box((s * .78, (FRONT + HINGE) / 2, FLOOR + .0125), (.022, HINGE - FRONT - .1, .002), "IS_Dark", 0, .05)
        for i in range(7):
            y = FRONT + .5 + i * 1.05
            with k.at(T(s * 1.22, y, FLOOR + .002)):
                k.lathe([(.055, 0), (.055, .006), (.042, .007), (.040, -.004), (.001, -.004)], "IS_Steel", 18, None, .4, False)
                k.tube([(.028 * math.cos(math.tau * j / 14), .028 * math.sin(math.tau * j / 14), .006) for j in range(15)], .006, "IS_Bronze", 6)

    def half(s):
        holes = [(y - .23, y + .23, 2.36, 2.82) for y in WINDOWS]
        c = (9, 1, 2)
        for q in holed(FRONT, HINGE, 1.92, 3.12, holes):
            skin(k, [(IN, q[0], q[2]), (IN, q[1], q[2]), (IN, q[1], q[3]), (IN, q[0], q[3])], c, "IS_Grey", (.45, .9), mats=(("IS_White", .25),))
        skin(k, [(IN, FRONT, FLOOR), (IN, HINGE, FLOOR), (IN, HINGE, 1.92), (IN, FRONT, 1.92)], c, "IS_Dark", (.5, .9), mats=(("IS_Grey", .25),))
        skin(k, [(IN, HINGE, FLOOR), (IN, TAIL, 3.32), (IN, TAIL, 3.12), (IN, HINGE, 3.12)][:2] and [(IN, HINGE, FLOOR), (IN, TAIL - .25, 3.10), (IN, HINGE, 3.12)], c, "IS_Grey", (.45, .9))
        for i in range(7):                                                              # ribs: dark core, white face, gold cap, bronze foot
            y = FRONT + .16 + i * (HINGE - FRONT - .32) / 6
            if any(abs(y - q) < .3 for q in WINDOWS):
                y += .42 if y > WINDOWS[1] else -.0
            k.box((IN - .045, y, (FLOOR + 3.12) / 2), (.09, .13, 3.12 - FLOOR), "IS_Dark", .014)
            k.box((IN - .096, y, 2.14), (.018, .085, 1.5), "IS_White", .006)
            k.box((IN - .055, y, 3.02), (.13, .17, .14), "IS_Gold", .016)
            k.box((IN - .055, y, FLOOR + .10), (.13, .17, .20), "IS_Bronze", .016)
        k.box((IN - .03, (FRONT + HINGE) / 2, 1.92), (.07, HINGE - FRONT, .05), "IS_Bronze", .012)
        for y in WINDOWS:                                                               # inner porthole frame
            C = .10
            O = [(-.23 + C, -.23), (.23 - C, -.23), (.23, -.23 + C), (.23, .23 - C), (.23 - C, .23), (-.23 + C, .23), (-.23, .23 - C), (-.23, -.23 + C)]
            with k.at(basis((IN, y, 2.59), (-1, 0, 0))):
                k.ring([(a * 1.24, b * 1.24, .02) for a, b in O], .06, .035, "IS_Bronze", .010)
                for x, z in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
                    k.add([(x * .235, z * .235, .006), (x * (.23 - C), z * .235, .006), (x * .235, z * (.23 - C), .006)], [(0, 1, 2) if x * z > 0 else (2, 1, 0)], "IS_Steel", .4)
        strew(k, [(IN, FRONT, 1.95), (IN, HINGE, 1.95), (IN, HINGE, 3.08), (IN, FRONT, 3.08)], c, 12, keep=[((IN, y, 2.59), .55) for y in WINDOWS] + [((IN, 3.55, 2.4), .45), ((IN, 4.12, 2.42), .35)], lift=.04, margin=.12)
        strew(k, [(IN, HINGE, 1.4), (IN, TAIL - .25, 3.10), (IN, HINGE, 3.12)], c, 4)
        with k.at(basis((IN, 3.55, 2.52), (-1, 0, 0))):                                 # jump controls by the ramp
            fur.display(k, .34, .26, "ship")
        with k.at(basis((IN - .01, 3.55, 2.26), (-1, 0, 0))):
            fur.keys(k, .30, .13, 8, 3)
        with k.at(basis((IN, 4.12, 2.42), (-1, 0, 0))):                                 # the ramp's big lever in its box
            k.box((0, 0, .03), (.20, .36, .06), "IS_Hazard", .01)
            k.box((0, 0, .065), (.12, .26, .02), "IS_Dark", .004)
            k.bar((0, -.07, .07), (0, .05, .17), .022, .03, "IS_Steel", .005)
            k.cyl((-.05, .055, .17), (.05, .055, .17), .018, "IS_Red", 12, ch=.003)
        for z in (1.62, 1.72):
            k.cyl((IN - .035, FRONT + .1, z), (IN - .035, HINGE - .1, z), .018, "IS_Steel" if z > 1.7 else "IS_Bronze", 8, ch=0)

    both(k, half)
    # extinguisher and medicine box near the ramp
    k.cyl((1.44, 4.38, FLOOR + .22), (1.44, 4.38, FLOOR + .66), .075, "IS_Cloth", 18, ch=.02)
    k.cyl((1.44, 4.38, FLOOR + .66), (1.44, 4.38, FLOOR + .74), .03, "IS_Steel", 12, ch=.005)
    k.box((1.53, 4.38, FLOOR + .45), (.06, .20, .04), "IS_Steel", .006)
    k.box((-1.50, 4.36, FLOOR + .55), (.18, .36, .28), "IS_White", .02)
    # bulkhead with an open doorway into the cockpit
    c = (0, -9, 2)
    for P in ([(-IN, FRONT, FLOOR), (-.42, FRONT, FLOOR), (-.42, FRONT, 3.0), (-IN, FRONT, 3.0)], [(.42, FRONT, FLOOR), (IN, FRONT, FLOOR), (IN, FRONT, 3.0), (.42, FRONT, 3.0)],
              [(-IN, FRONT, 3.0), (IN, FRONT, 3.0), (IN, FRONT, CEIL + .06), (-IN, FRONT, CEIL + .06)]):
        skin(k, P, c, "IS_White", (.5, .9))
        skin(k, [(x, FRONT - .10, z) for x, _, z in P], (0, 9, 2), "IS_Grey", (.5, .9))
    D = [(-.42, FLOOR), (.42, FLOOR), (.42, 2.86), (.28, 3.0), (-.28, 3.0), (-.42, 2.86)]
    with k.at(basis((0, FRONT, 0), (0, 1, 0))):
        Q = [(x, z, .02) for x, z in D]
        k.ring([(x * 1.2, z + (.07 if z > 2 else 0), 0) for x, z in D], .09, .06, "IS_Gold", .015)
        for i in range(1, 6):
            a, b = Q[i], Q[(i + 1) % 6]
            k.add([(*a[:2], .02), (*b[:2], .02), (*b[:2], -.12), (*a[:2], -.12)], [(3, 2, 1, 0)], "IS_Steel", .45)
        k.box((0, 3.17, .02), (.62, .09, .05), "IS_Dark", .01)
        with k.at(T(0, 3.17, .04)):
            fur.label(k, .5, .07)
        for s in (-1, 1):
            with k.at(T(s * 1.02, 2.40, .03)):
                fur.display(k, .52, .36, ("orbit", "log")[s > 0])
            with k.at(T(s * 1.02, 2.10, .03)):
                fur.switches(k, .44, 9)
            k.box((s * 1.02, 1.55, .03), (.70, .72, .05), "IS_Dark", .012)
            with k.at(T(s * 1.02, 1.55, .055)):
                hatch(k, T(0, 0, 0), .5, .55, "IS_Grey")
    cockpit(k)
    return k


def cockpit(k):
    """Two seats under the glass, a curved board of screens, side consoles, switches overhead."""
    z0 = 1.30
    P = [(-1.45, -3.0 + .3, z0), (1.45, -3.0 + .3, z0), (1.45, -5.2, z0), (.95, -6.2, z0), (-.95, -6.2, z0), (-1.45, -5.2, z0)][::-1]
    P = P if newell([Vector(p) for p in P]).z > 0 else P[::-1]
    k.add(P, [tuple(range(6))], "IS_Dark", .25)
    k.plates(P, "IS_Floor", (.5, .9), t=(.02, .028), gap=.012, ch=.005, detail=0)
    k.box((0, FRONT - .22, FLOOR + .15), (.84, .24, .30), "IS_Floor", .01)               # the step up
    for s in (-1, 1):
        k.add([(s * 1.45, -5.2, z0), (s * 1.45, -2.7, z0), (s * 1.70, -2.98, 2.55), (s * 1.62, -4.6, 2.45)], [(0, 1, 2, 3) if s < 0 else (3, 2, 1, 0)], "IS_Dark", .35)
        k.add([(s * .95, -6.2, z0), (s * 1.45, -5.2, z0), (s * 1.62, -4.6, 2.45), (s * 1.18, -5.9, 2.38)], [(0, 1, 2, 3) if s < 0 else (3, 2, 1, 0)], "IS_Dark", .35)
        with k.at(T(s * .66, -4.05, z0 + .02)):                                          # they face the bow, as crew_seat does
            fur.crew_seat(k)
        # side console
        k.solid([(s * x, y, z) for y in (-4.9, -3.3) for x, z in ((1.42, z0), (1.12, z0), (1.12, 1.86), (1.18, 1.96), (1.52, 2.04))], "IS_Grey", .012)
        with k.at(basis((s * 1.33, -4.55, 2.012), (-s * .22, 0, 1), (0, -1, 0))):
            fur.display(k, .26, .34, ("radar", "reactor")[s > 0])
        with k.at(basis((s * 1.33, -4.15, 2.012), (-s * .22, 0, 1), (0, -1, 0))):
            fur.keys(k, .26, .26, 6, 6)
        with k.at(basis((s * 1.33, -3.80, 2.012), (-s * .22, 0, 1), (0, -1, 0))):
            fur.sliders(k, .26, .24, 5)
        with k.at(basis((s * 1.33, -3.50, 2.012), (-s * .22, 0, 1), (0, -1, 0))):
            fur.switches(k, .26, 6)
        # stick and pedals
        k.lathe([(.05, 0), (.05, .02), (.035, .06), (.018, .10)], "IS_Rubber", 14, T(s * .66, -4.75, z0 + .02), .3, False)
        k.tube([(s * .66, -4.75, z0 + .10), (s * .66, -4.70, z0 + .42), (s * .66, -4.62, z0 + .60)], .015, "IS_Steel", 8)
        k.tube([(s * .66, -4.62, z0 + .58), (s * .66, -4.61, z0 + .66), (s * .66, -4.63, z0 + .73)], [.022, .026, .020], "IS_Rubber", 10)
        k.box((s * .66, -4.645, z0 + .715), (.012, .012, .012), "IS_Red", 0)
        for e in (-.11, .11):
            k.box((s * .66 + e, -5.42, z0 + .20), (.10, .03, .16), "IS_Steel", .006, rot=(-28, 0, 0))
    # main board: five leaves round the two seats, hood over them
    for i in range(5):
        a = (i - 2) * 17
        r = 2.05
        p = Vector((r * math.sin(math.radians(a)) * 1.02, -3.45 - r * math.cos(math.radians(a)), 2.02))
        f = basis(p, (-math.sin(math.radians(a)) * .9, math.cos(math.radians(a)), .42))
        with k.at(f):
            k.box((0, -.02, -.06), (.62, .56, .10), "IS_Grey", .014)
            with k.at(T(0, .06, -.008)):
                fur.display(k, .56, .36, ("hull", "radar", "coast", "stars", "waves")[i])
            with k.at(T(0, -.20, -.006)):
                (fur.keys(k, .52, .10, 13, 3) if i % 2 else fur.switches(k, .5, 11))
            k.box((0, .30, .06), (.66, .05, .26), "IS_Leather", .014)                    # glare hood
        k.solid([(p.x + x, p.y - y, z) for x in (-.28, .28) for y, z in ((.0, 1.32), (.18, 1.32), (.10, 1.85), (.22, 1.9))], "IS_Dark", .012)
    # middle console with the engine levers
    k.solid([(x, y, z) for x in (-.17, .17) for y, z in ((-5.15, z0), (-3.95, z0), (-5.15, 1.88), (-3.95, 1.76))], "IS_Grey", .014)
    f = basis((0, -4.55, 1.825), (0, .1, 1), (0, -1, 0))
    with k.at(f):
        for y, h in ((.38, .3),):
            with k.at(T(0, y, 0)):
                fur.display(k, .28, .30, "guns")
        with k.at(T(0, -.36, 0)):
            fur.keys(k, .26, .28, 6, 7)
        k.box((0, .04, .006), (.28, .30, .014), "IS_Dark", .004)
        for i in range(4):
            x = -.09 + i * .06
            q = -.06 if i < 2 else -.02
            k.bar((x, .04, .0), (x, .04 + q, .15), .008, .022, "IS_Steel", .002)
            k.box((x, .04 + q, .16), (.042, .03, .035), "IS_Red" if i == 3 else "IS_Rubber", .008)
    # overhead
    with k.at(basis((0, -3.55, 3.86), (0, -.28, -1), (0, 1, 0))):
        k.box((0, 0, -.05), (1.1, .74, .10), "IS_Grey", .016)
        for i in range(4):
            for s in (-1, 1):
                with k.at(T(s * .27, -.26 + i * .15, 0)):
                    fur.switches(k, .44, 10) if (i + (s > 0)) % 3 else fur.keys(k, .44, .09, 12, 2, .25)
        with k.at(T(0, .32, 0)):
            fur.label(k, .5, .05)


def ramp():
    """The tail door, lying as it does when shut is not needed: modelled flat along +y from its hinge, walking side up."""
    k = kit("Ramp")
    w, L = IN - .02, RAMP - .04
    k.box((0, L / 2, -.075), (2 * w, L, .11), "IS_Dark", .02)
    k.plates([(-w + .1, .05, -.022), (w - .1, .05, -.022), (w - .1, L - .12, -.022), (-w + .1, L - .12, -.022)], "IS_Floor", (.7, 1.2), t=(.012, .016), gap=.012, ch=.004, detail=0)
    i, y = 0, .22
    while y < L - .1:                                                                   # tread bars
        k.box((0, y, .004), (2 * w - .42, .035, .022), "IS_Steel", .005)
        y += .26
        i += 1
    for s in (-1, 1):
        k.box((s * (w - .06), L / 2, .0), (.12, L, .07), "IS_White", .014)
        k.box((s * (w - .06), L / 2, .037), (.045, L * .96, .008), "IS_Hazard", .002)
        for j in range(6):
            k.box((s * (w - .16), .3 + j * .5, .0), (.045, .16, .02), "IS_Lit", .004, .6)
        fur.piston(k, (s * (w - .02), .10, .03), (s * (w - .02), 1.0, .05), .030)
    # outer armour (below when it is down)
    skin(k, [(-w, .02, -.13), (w, .02, -.13), (w, L, -.13), (-w, L, -.13)], (0, 1, 2), "IS_White", (.55, 1.1))
    emblem(k, basis((0, L * .5, -.18), (0, 0, -1), (0, 1, 0)), .42)
    k.box((0, L - .02, -.05), (2 * w, .06, .15), "IS_Gold", .014)
    k.solid([(x, y, z) for x in (-w + .06, w - .06) for y, z in ((L, -.02), (L, -.11), (L + .16, -.085), (L + .16, -.07))], "IS_Steel", .008)
    for j in range(7):
        x = -w + .2 + j * (2 * w - .4) / 6
        k.cyl((x - .09, 0, -.03), (x + .09, 0, -.03), .045, "IS_Steel", 12, ch=.006)
    return k


def pod():
    """A swinging engine round its joint: bow end -y, fire out of +y. Eight-sided armour with cut corners, a fan, a bare middle."""
    k = kit("Pod")
    k.up = Vector((0, -1, 0))                                                           # it stands on its fire when the shuttle is down
    oct_ = lambda y, q: [(q * math.cos(math.tau * (i + .5) / 8), y, q * math.sin(math.tau * (i + .5) / 8)) for i in range(8)]  # noqa: E731
    ap = math.cos(math.pi / 8)
    r = .72 / ap
    with k.at(T(0, -2.08, 0) @ R(90, 0, 0)):                                             # intake lip, fan, spinner (z looks out of the bow)
        k.lathe([(.50, -.55), (.52, -.15), (.56, .02), (.62, .08), (.68, .05), (.71, -.06), (.70, -.16)], "IS_Gold", 48, None, .5, False)
        k.lathe([(.505, -.40), (.001, -.42)], "IS_Dark", 40, None, .1, False)
        for i in range(24):
            with k.at(R(0, 0, 15 * i) @ T(0, 0, -.26)):
                V = [Vector((x, w_, z)) for x, w_, z in ((.13, -.030, -.05), (.13, .030, .05), (.31, -.052, -.035), (.31, .052, .035), (.49, -.062, -.018), (.49, .062, .018))]
                k.add(V, [(0, 2, 3, 1), (2, 4, 5, 3), (1, 3, 2, 0), (3, 5, 4, 2)], "IS_Steel", .55, [.3] * 4)
        k.lathe([(.15, -.32), (.145, -.18), (.11, -.02), (.055, .10), (.001, .14)], "IS_Steel", 30, None, .6, False)
        k.tube([(.03 + .10 * t / 20 * 1, 0, 0) for t in range(2)], .001, "IS_White", 3)
    skip = lambda n, c: abs(n.y) > .85                                                  # noqa: E731
    P = dict(size=(.42, .85), t=(.018, .04), gap=.014, ch=.007, detail=0, skip=skip)
    k.armour(oct_(-2.0, .655 / ap) + oct_(-1.62, r), "IS_White", mats=(("IS_Grey", .2),), **P)
    k.armour(oct_(-1.60, r) + oct_(-.42, r), "IS_White", mats=(("IS_Grey", .2),), **P)
    # bare middle: tubes, boxes, rings; a cowl over the top of it
    k.cyl((0, -.45, 0), (0, .55, 0), .53, "IS_Dark", 32)
    for i in range(26):
        a = math.tau * i / 26
        q = k.rng.uniform(.555, .625)
        k.cyl((q * math.cos(a), -.42, q * math.sin(a)), (q * math.cos(a), .52, q * math.sin(a)), k.rng.uniform(.016, .036), k.rng.choice(("IS_Steel", "IS_Bronze", "IS_Bronze", "IS_Dark")), 8, ch=0)
        if k.rng.random() < .55:
            y = k.rng.uniform(-.28, .38)
            with k.at(T(0, y, 0) @ R(0, -math.degrees(a + .12), 0)):
                k.box((.60, 0, 0), (.13, k.rng.uniform(.14, .34), .15), k.rng.choice(("IS_Dark", "IS_Steel", "IS_Grey")), .014)
                k.box((.67, 0, 0), (.012, .06, .03), k.rng.choice(("IS_Bronze", "IS_Cyan", "IS_White")), .002)
    for y in (-.32, .05, .42):
        with k.at(T(0, y, 0) @ R(-90, 0, 0)):
            k.lathe([(.55, -.035), (.68, -.03), (.68, .03), (.55, .035)], "IS_Bronze", 48, None, .45, False)
        for i in range(16):
            a = math.tau * i / 16
            with k.at(basis((.68 * math.cos(a), y, .68 * math.sin(a)), (math.cos(a), 0, math.sin(a)))):
                k.bolt(.013)
    O = oct_(0, r)
    for i in (1, 2, 7):                                                                 # cowl leaves over part of the middle
        a, b = O[i], O[(i + 1) % 8]
        skin(k, [(a[0], -.38, a[2]), (a[0], .50, a[2]), (b[0], .50, b[2]), (b[0], -.38, b[2])], (0, 0, 0), size=(.4, .8))
    k.armour(oct_(.56, r) + oct_(1.18, r * .96), "IS_White", mats=(("IS_Grey", .3),), **P)
    for y, q in ((-1.61, r * 1.012), (-.43, r * 1.012), (.57, r * 1.012), (1.18, r * .975)):
        for i in range(8):
            a, b = oct_(y, q)[i], oct_(y, q)[(i + 1) % 8]
            k.bar(a, b, .06, .06, "IS_Gold", .013, (0, 1, 0))
    k.heat = lambda p: max(0, min(1, (p.y - 1.86) / .60)) ** 2 * .72
    with k.at(T(0, 1.16, 0) @ R(-90, 0, 0)):                                             # nozzle of overlapping leaves
        prof = [(.60, 0), (.615, .18), (.585, .50), (.50, .92), (.475, 1.04)]
        k.lathe([(x * .95, z) for x, z in prof][::-1], "IS_Steel", 40, None, .3, False)
        for i in range(20):
            a0, a1 = math.tau * i / 20, math.tau * (i + 1.12) / 20
            up = .012 if i % 2 else 0
            V = []
            for x, z in prof:
                for a in (a0, (a0 + a1) / 2, a1):
                    V.append(((x + up) * math.cos(a), (x + up) * math.sin(a), z))
            Fc = [(j * 3 + q, j * 3 + q + 1, j * 3 + q + 4, j * 3 + q + 3) for j in range(4) for q in range(2)]
            k.add(V, Fc, "IS_Steel" if i % 2 else "IS_Dark", k.rng.uniform(.4, .6), [.12] * 8)
            am = (a0 + a1) / 2
            k.tube([((x + .02) * math.cos(am), (x + .02) * math.sin(am), z) for x, z in prof[1:]], .010, "IS_Steel", 5)
            if i % 2:
                k.box(((.60) * math.cos(am), .60 * math.sin(am), .22), (.06, .06, .10), "IS_Dark", .01)
        k.lathe([(.63, -.03), (.655, -.02), (.655, .10), (.625, .12)], "IS_Bronze", 44, None, .5, False)
        k.lathe([(.44, .12), (.001, .10)], "IS_Dark", 32, None, .1, False)
        for i in range(16):
            with k.at(R(0, 0, 22.5 * i)):
                k.box((.30, 0, .15), (.30, .018, .12), "IS_Steel", .003, rot=(30, 0, 0))
        k.lathe([(.14, .1), (.13, .30), (.06, .50), (.001, .56)], "IS_Steel", 24, None, .35, False)
    k.heat = None
    for i in (0, 3, 4, 5):
        a, b = oct_(-1.60, r)[i], oct_(-1.60, r)[(i + 1) % 8]
        strew(k, [a, b, (b[0], -.45, b[2]), (a[0], -.45, a[2])], (0, -1, 0), 2, (0, 1, 0), .04, margin=.11)
        a, b = oct_(.6, r)[i], oct_(.6, r)[(i + 1) % 8]
        strew(k, [a, b, (b[0], 1.14, b[2]), (a[0], 1.14, a[2])], (0, 1, 0), 1, (0, 1, 0), .03, margin=.10)
    k.soot = lambda p: min(.7, max(0, (p[1] - .75) / 2.0))
    # details on the armour: hatches, writing, lamps, the joint's socket on the hull's side (-x on the port pod)
    q = .72 + .035
    hatch(k, basis((0, -1.02, q), (0, 0, 1), (0, 1, 0)), .36, .46)
    hatch(k, basis((q, -1.05, 0), (1, 0, 0)), .44, .34)
    with k.at(basis((q, -.62, .0), (1, 0, 0)) @ R(0, 0, 90)):
        fur.label(k, .34, .07)
    hatch(k, basis((0, -1.0, -q), (0, 0, -1), (0, 1, 0)), .36, .4, "IS_Grey")
    k.box((q + .01, -1.42, .0), (.04, .12, .06), "IS_Red", .012, .8)
    with k.at(R(0, -90, 0)):
        k.lathe([(.36, .50), (.36, .72), (.30, .74), (.001, .74)], "IS_Steel", 32, None, .4, False)
    return k


def vane():
    """Three slats under a lift jet that steer its blast (turn about x)."""
    k = kit("Vane")
    for i in (-1, 0, 1):
        w = .27 if i == 0 else .235
        k.box((0, i * .15, -.10), (2 * w, .014, .10), "IS_Steel", .004)
        for s in (-1, 1):
            k.cyl((s * w, i * .15, -.07), (s * (w + .03), i * .15, -.07), .012, "IS_Bronze", 8, ch=.002)
    return k


def leg():
    """One landing leg under its well: the pivot is where it leaves the belly, .72 m over the ground; it slides up when stowed."""
    k = kit("Leg")
    h = LEGS[0][2]
    k.cyl((0, 0, .30), (0, 0, -.24), .085, "IS_White", 24, ch=.01)
    k.cyl((0, 0, -.22), (0, 0, -.27), .10, "IS_Bronze", 24, ch=.008)
    k.cyl((0, 0, -.25), (0, 0, -h + .13), .058, "IS_Steel", 24, ch=.004)
    k.bar((0, .11, -.16), (0, .20, -.40), .05, .03, "IS_Dark", .008, (1, 0, 0))           # scissor link
    k.bar((0, .20, -.40), (0, .08, -h + .15), .05, .03, "IS_Dark", .008, (1, 0, 0))
    k.cyl((-.045, .20, -.40), (.045, .20, -.40), .022, "IS_Steel", 12, ch=.004)
    fur.hose(k, [(.09, 0, -.10), (.13, .05, -.30), (.09, .03, -h + .17)], .012, "IS_Rubber", 8, 12)
    k.ball((0, 0, -h + .13), .085, "IS_Steel", 16)
    k.solid([(x * a, y * b, z) for x in (-1, 1) for y in (-1, 1) for a, b, z in ((.14, .20, -h + .13), (.25, .36, -h + .075), (.25, .36, -h + .03), (.22, .33, -h))], "IS_Dark", .012)
    for s in (-1, 1):
        k.bar((s * .17, -.24, -h + .10), (s * .17, .24, -h + .10), .04, .035, "IS_Steel", .008)
        for e in (-1, 1):
            with k.at(T(s * .20, e * .29, -h + .077)):
                k.bolt(.016)
    return k


def chin_yaw():
    k = kit("ChinYaw")
    k.lathe([(.30, .06), (.30, -.05), (.26, -.10), (.001, -.10)][::-1], "IS_Steel", 36, None, .45, False)
    k.lathe([(.32, .03), (.335, .01), (.335, -.03), (.32, -.05)][::-1], "IS_Gold", 36, None, .5, False)
    for s in (-1, 1):
        k.solid([(s * x, y, z) for x in (.17, .27) for y, z in ((-.17, -.08), (.17, -.08), (-.12, -.36), (.10, -.36))], "IS_White", .014)
        k.cyl((s * .26, 0, -.26), (s * .295, 0, -.26), .07, "IS_Bronze", 20, ch=.01)
    fur.hose(k, [(.10, .14, -.08), (.14, .26, -.18), (.08, .17, -.28)], .018, "IS_Rubber", 8, 10, 3)
    return k


def chin_pitch():
    """Twin guns, muzzles to -y."""
    k = kit("ChinPitch")
    k.solid([(x, y, z) for x in (-.16, .16) for y, z in ((-.28, .08), (.22, .10), (-.30, -.06), (.20, -.10), (-.18, -.13))], "IS_Grey", .018)
    for s in (-1, 1):
        x = s * .085
        k.cyl((x, -.26, 0), (x, -.62, 0), .046, "IS_Dark", 20, ch=.006)
        for i in range(6):
            k.cyl((x, -.31 - i * .05, 0), (x, -.33 - i * .05, 0), .054, "IS_Steel", 20, ch=.003)
        k.cyl((x, -.60, 0), (x, -1.42, 0), .026, "IS_Steel", 18, ch=.002)
        k.cyl((x, -1.36, 0), (x, -1.54, 0), .040, "IS_Bronze", 18, ch=.006)
        for i in range(3):
            k.box((x, -1.40 - i * .045, 0), (.09, .012, .02), "IS_Dark", .002)
    k.box((0, -.30, .10), (.12, .16, .09), "IS_Dark", .014)
    k.lathe([(.034, 0), (.034, .02), (.001, .024)], "IS_Cyan", 16, basis((0, -.38, .10), (0, -1, 0)), .6, False)
    return k


# ---- fittings
def jumpseat(k):
    """Folding troop seat on a wall (y = 0 its back, front to -y): frame, sling cushions, harness over the shoulders."""
    for s in (-1, 1):
        k.tube([(s * .235, -.03, .30), (s * .235, -.03, 1.32), (s * .20, -.03, 1.42), (0, -.03, 1.45)], .015, "IS_Steel", 8)
        k.bar((s * .235, -.03, .44), (s * .225, -.42, .47), .022, .034, "IS_Steel", .005)
        k.bar((s * .235, -.03, .16), (s * .225, -.33, .45), .018, .018, "IS_Dark", .004)
    back = lambda u, v, o=0.0: Vector((.205 * v, -.045 - o - .02 * math.sin(math.pi * u), .52 + .66 * u))       # noqa: E731
    seat = lambda u, v, o=0.0: Vector((.205 * v, -.05 - .385 * (1 - u), .475 + o - .012 * math.sin(math.pi * u)))  # noqa: E731
    head = lambda u, v, o=0.0: Vector((.13 * v, -.045 - o, 1.24 + .17 * u))                                   # noqa: E731
    for f, m in ((back, "IS_Leather"), (seat, "IS_Leather"), (head, "IS_LeatherRed")):
        n = 3 if f is not head else 1
        for i in range(n):
            fur.pad(k, f, i / n + .01, (i + 1) / n - .01, -1, 1, m, .035, 5, 8)
    k.box((0, -.02, .85), (.40, .02, .72), "IS_Dark", .004)
    k.box((0, -.25, .455), (.40, .36, .015), "IS_Dark", .004)
    for s in (-1, 1):                                                                   # harness, hanging open
        k.tube([(s * .11, -.05, 1.24), (s * .13, -.11, 1.14), (s * .13, -.115, .86), (s * .15, -.13, .62), (s * .20, -.20, .53)], .022, "IS_Cloth", 6, .4, True, .16, (0, -1, .1))
        k.box((s * .13, -.12, .92), (.055, .018, .06), "IS_Steel", .005)
        k.box((s * .20, -.21, .535), (.05, .06, .016), "IS_Steel", .004)
    k.box((0, -.03, 1.50), (.22, .03, .05), "IS_Dark", .006)
    with k.at(basis((0, -.046, 1.50), (0, -1, 0))):
        fur.label(k, .16, .035)


def troop():
    """Lander: five folding seats a side, guns on the bulkhead's side, ammunition, a net of kit."""
    k = kit("Troop")
    for s in (-1, 1):
        for i in range(8):
            y = -1.95 + i * .74
            with k.at(T(s * (IN - .10), y, FLOOR) @ R(0, 0, -90 * s)):
                jumpseat(k)
    for i, y in enumerate((-2.2, -1.9)):                                                 # boxes strapped down beside the bulkhead door
        pass
    for s in (-1, 1):
        for i in range(3):
            y = 3.62 + i * .0
        k.box((s * (IN - .20), 4.05, FLOOR + .17), (.36, .62, .30), "IS_Dark", .02)
        for a in (-.2, .2):
            k.box((s * (IN - .20), 4.05 + a, FLOOR + .17), (.38, .045, .32), "IS_Steel", .008)
        with k.at(basis((s * (IN - .385), 4.05, FLOOR + .2), (-s, 0, 0))):
            fur.label(k, .24, .07)
    return k


def arms():
    """Lander's outside: extra armour cheeks and rocket boxes on the shoulders."""
    k = kit("Arms")

    def half(s):
        k.armour([(2.10, y, z) for y, z in ((-5.35, 1.36), (-3.2, 1.30), (-5.05, 2.02), (-3.2, 2.20))] + [(2.30, y, z) for y, z in ((-4.7, 1.46), (-3.3, 1.40), (-4.5, 1.92), (-3.3, 2.08))],
                 "IS_White", (.5, 1.0), t=(.02, .045), gap=.014, ch=.007, detail=0, mats=(("IS_Grey", .3),), skip=lambda n, c: n.x < -.5) if False else None
        with k.at(T(1.92, -1.05, 3.80) @ R(0, 0, 0)):                                     # rocket box
            k.box((0, 0, -.27), (.16, .5, .26), "IS_Steel", .02)
            k.armour([(x, y, z) for x in (-.26, .26) for y in (-.62, .52) for z in (-.17, .21)], "IS_White", (.4, .8), t=(.012, .026), gap=.012, ch=.006, detail=0, mats=(("IS_Grey", .3),),
                     skip=lambda n, c: n.y < -.9)
            k.ring([(-.27, -.63, -.18), (.27, -.63, -.18), (.27, -.63, .22), (-.27, -.63, .22)], .035, .03, "IS_Gold", .008)
            for i in range(4):
                for j in range(3):
                    with k.at(basis((-.18 + i * .12, -.625, -.10 + j * .12), (0, -1, 0))):
                        k.lathe([(.048, -.01), (.050, .012), (.040, .012), (.040, -.10), (.001, -.10)], "IS_Dark", 18, None, .3, False)
                        k.lathe([(.034, -.08), (.030, -.03), (.001, .0)], "IS_Bronze" if (i + j) % 5 else "IS_Steel", 14, None, .5, False)
            fur.hose(k, [(0, .52, 0), (0, .72, -.05), (-.1, .78, -.22), (-.25, .7, -.1)], .022, "IS_Rubber", 8, 12, 4)

    both(k, half)
    return k


def envoy():
    """Envoy's cabin: four deep seats, a table with a map, carpet, woven panels, warm lamps; gold bands outside."""
    k = kit("Envoy")
    k.box((0, 1.0, FLOOR + .010), (1.34, 6.6, .016), "IS_Cloth", .004)
    for s in (-1, 1):
        k.box((s * .655, 1.0, FLOOR + .014), (.035, 6.6, .018), "IS_Gold", .004)
        for i, y in enumerate((-1.55, .15, 1.85)):
            with k.at(T(s * 1.15, y, FLOOR) @ R(0, 0, 0 if i == 0 else 0)):
                fur.crew_seat(k)
        k.solid([(s * x, y, z) for x in (.92, 1.5) for y, z in ((2.55, FLOOR), (4.05, FLOOR), (2.55, FLOOR + .84), (4.05, FLOOR + .84))], "IS_Grey", .018)  # sideboard
        k.box((s * 1.2, 3.3, FLOOR + .86), (.66, 1.56, .045), "IS_Bronze", .012)
        for i in range(3):
            with k.at(basis((s * .915, 2.82 + i * .48, FLOOR + .46), (-s, 0, 0))):
                hatch(k, T(0, 0, 0), .42, .62, "IS_White", False)
        with k.at(T(s * 1.2, 2.9, FLOOR + .885)):
            fur.slate(k)
        with k.at(T(s * 1.1, 3.4, FLOOR + .885)):
            fur.cup(k)
    return k


def gild():
    """What an envoy's boat wears outside: gold bands and the big emblem on its shoulders."""
    k = kit("Gild")

    def half(s):
        for y in (-2.86, 1.12, 4.55):
            k.bar((W + .045, y, 2.20), (W + .045, y, 3.14), .10, .06, "IS_Gold", .016, (0, 1, 0))
            k.bar((W + .045, y, 3.12), (1.42, y, 4.14), .10, .06, "IS_Gold", .016, (0, 1, 0))
        with k.at(basis((1.815, 1.82, 3.655), (.98, 0, .75))):
            emblem(k, T(0, 0, .02), .30)
        with k.at(basis((W + .03, 2.8, 2.30), (1, 0, 0)) @ S(1, 1, .5)):
            orn.scroll_run(k, 1.5, .20, 1)

    both(k, half)
    return k


def crates():
    """Cargo: strapped crates and drums on the rails, a net over the tall stack."""
    k = kit("Cargo")
    rng = k.rng
    from roomkit import crate
    y = -1.95
    rows = [(1.30, .95, .80), (1.30, .95, .62), (1.10, 1.05, .95), (1.30, .95, .50)]
    for i, (w, d, h) in enumerate(rows):
        for s in (-1, 1):
            if i == 2 and s > 0:
                for a, b in ((.12, -.28), (.12, .28)):        # drums
                    with k.at(T(s * 1.06 + a, y + d / 2 + b, FLOOR + .01)):
                        k.lathe([(.25, 0), (.26, .02), (.26, .27), (.275, .29), (.275, .31), (.26, .33), (.26, .57), (.275, .59), (.275, .61), (.26, .63), (.26, .87), (.25, .89), (.23, .87), (.001, .87)],
                                rng.choice(("IS_Bronze", "IS_Dark", "IS_Steel")), 28, None, rng.uniform(.35, .6), False)
                        k.cyl((.12, 0, .87), (.12, 0, .895), .035, "IS_Steel", 12, ch=.004)
                continue
            crate(k, s * 1.06, y + d / 2, w * .72, d * .92, h, FLOOR + .012, 0, ("IS_Grey", "IS_Dark", "IS_White")[(i + (s > 0)) % 3])
            if i in (0, 1):
                crate(k, s * 1.06, y + d / 2, w * .6, d * .72, .46, FLOOR + .012 + h, rng.uniform(-4, 4), "IS_Dark" if i else "IS_White")
            for e in (-.22, .22):                                                       # straps
                top = FLOOR + .02 + h + (.47 if i in (0, 1) else 0)
                k.tube([(s * 1.50, y + d / 2 + e, FLOOR + .02), (s * 1.42, y + d / 2 + e, top), (s * .60, y + d / 2 + e, top), (s * .54, y + d / 2 + e, FLOOR + .02)], .022, "IS_Cloth", 6, None, False, .16, (0, 0, 1))
                k.box((s * .55, y + d / 2 + e, FLOOR + .42), (.05, .06, .11), "IS_Steel", .008)
        y += d + .22
    return k


def tanks():
    """Cargo carrier's outside: long side tanks on the shoulders."""
    k = kit("Tanks")

    def half(s):
        k.cyl((1.98, -2.3, 3.86), (1.98, .95, 3.86), .27, "IS_Grey", 36, ch=.07)
        for y in (-1.95, -1.05, -.15, .65):
            k.cyl((1.98, y - .05, 3.86), (1.98, y + .05, 3.86), .287, "IS_Steel", 36, ch=.008)
            k.bar((1.98, y, 3.62), (1.76, y, 3.45), .09, .09, "IS_Dark", .014)
        with k.at(basis((2.25, -.60, 3.86), (1, 0, 0))):
            fur.label(k, .5, .10)
        fur.hose(k, [(1.98, .98, 3.86), (1.95, 1.2, 3.84), (1.80, 1.32, 3.70), (1.72, 1.35, 3.60)], .035, "IS_Rubber", 10, 14, 4)

    both(k, half)
    return k


PIECES = dict(Hull=hull, Roof=roof, Glass=glass, Cabin=cabin, Ramp=ramp, Pod=pod, Vane=vane, Leg=leg, ChinYaw=chin_yaw, ChinPitch=chin_pitch,
              Troop=troop, Arms=arms, Envoy=envoy, Gild=gild, Cargo=crates, Tanks=tanks)
SHARED = ("Hull", "Roof", "Glass", "Cabin")
FIT = {"Lander": ("Troop", "Arms"), "Envoy": ("Envoy", "Gild"), "Cargo": ("Cargo", "Tanks")}


def layout(fit="Lander", ramp=1.0, hover=1.0, gear=1.0, chin=(0, 0), vanes=0.0):
    """[(piece, frame)] of one shuttle: ramp 0 shut to 1 down, hover 0 fire aft to 1 fire down, gear 0 stowed to 1 down."""
    out = [(n, T()) for n in SHARED + FIT[fit]]
    out.append(("Ramp", T(*PIVOT["Ramp"]) @ R(SHUT + (-OPEN - SHUT) * ramp, 0, 0)))
    out += [("Pod", T(*PIVOT["PodPort"]) @ R(-90 * hover, 0, 0)), ("Pod", T(*PIVOT["PodStarboard"]) @ R(-90 * hover, 0, 0) @ S(-1, 1, 1))]
    out += [("Vane", T(*p) @ R(vanes, 0, 0)) for p in LIFTS]
    out += [("Leg", T(p[0], p[1], p[2] + .60 * (1 - gear))) for p in LEGS]
    if fit == "Lander":
        out += [("ChinYaw", T(*CHIN) @ R(0, 0, chin[0])), ("ChinPitch", T(*CHIN) @ R(0, 0, chin[0]) @ T(0, 0, -.26) @ R(-chin[1], 0, 0))]
    return out


def wreck(fit="Lander"):
    """The same list for one that was shot down: belly in the ground, an engine torn off, the roof sprung. None: the piece is gone."""
    base = T(.12, 0, -.84) @ R(1.8, 4.0, 0)
    n, out = {}, []
    for name, m in layout(fit, ramp=.52, hover=.82, gear=0):
        i = n[name] = n.get(name, -1) + 1
        w = base @ m
        if name == "Glass":
            w = None
        elif name == "Roof":
            w = base @ T(0, 5.5, 3.6) @ R(1.7, -1.6, .8) @ T(0, -5.5, -3.52)
        elif name == "Pod" and i == 1:
            w = T(-3.35, 4.9, .52) @ R(5, 24, 31) @ S(-1, 1, 1)
        elif name == "Vane":
            w = [base @ m @ R(38, 0, 0), T(3.75, -4.9, .05) @ R(6, 3, 35), base @ m @ R(-52, 0, 0), T(-3.3, -5.6, .05) @ R(-5, 4, 110)][i]
        elif name == "Leg":
            w = [w, T(-3.2, -3.6, .12) @ R(84, 0, 62), w, w][i]
        elif name in ("ChinYaw", "ChinPitch"):
            w = T(2.35, -6.7, .22) @ R(20, 65, 130) @ (R(-14, 0, 0) @ T(0, 0, -.26) if name == "ChinPitch" else T())
        out.append((name, w))
    return out
